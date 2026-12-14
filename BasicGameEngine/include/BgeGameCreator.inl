// consumer: bge.ui.panels.projects
// defines: bge.ui.menu.new-game
// consumer: bge.ui.menu.new-game.recipe
#include "../NewGameIds.h"
#include <shlobj.h>

namespace GameCreator {
using namespace BgeOrbit;
using Path=std::filesystem::path;
struct Document {
    Project data;
    Path path;
};
static Document current;
// UI thread owns process observations. Closing the editor never stops a player.
struct Player {
    std::shared_ptr<void> process;
    std::wstring name;
};
static std::vector<Player> players;
static Path Directory() {
    wchar_t value[MAX_PATH]{};
    auto n=GetEnvironmentVariableW(L"BGE_GAMES_DIR",value,MAX_PATH);
    if (n && n<MAX_PATH) return value;
    if (FAILED(SHGetFolderPathW(nullptr,CSIDL_PERSONAL,nullptr,SHGFP_TYPE_CURRENT,value))) return {};
    return Path(value)/L"BasicGameEngine"/L"Games";
}
template<class Recipe> static bool Load(const Path& path,Recipe& project) {
    std::error_code ec;
    if (std::filesystem::file_size(path,ec)>32768 || ec) return false;
    std::ifstream input(path,std::ios::binary);
    if (!input) return false;
    std::string text((std::istreambuf_iterator<char>(input)),std::istreambuf_iterator<char>());
    if (text.find('\r')!=std::string::npos) {
        std::string lf;
        for (size_t i=0;i<text.size();++i) {
            if (text[i]=='\r' && i+1<text.size() && text[i+1]=='\n') continue;
            lf+=text[i];
        }
        text.swap(lf);
    }
    return Recipe::Parse(text,project);
}
// Serialize competing BGE saves across editor processes. Never wait on the
// simulation or hold this lock during a dialog, file picker or player launch.
struct SaveGuard {
    HANDLE handle=CreateMutexW(nullptr,FALSE,L"Local\\BGE.Orbit.Save.v1");
    DWORD result=handle?WaitForSingleObject(handle,0):WAIT_FAILED;
    bool Locked() const { return result==WAIT_OBJECT_0 || result==WAIT_ABANDONED; }
    ~SaveGuard() {
        if (Locked()) ReleaseMutex(handle);
        if (handle) CloseHandle(handle);
    }
};
template<class Doc,class Recipe>
static bool SaveProject(Doc& doc,const Recipe& updated,const wchar_t* extension,std::wstring& error) {
    if (!updated.Valid()) { error=L"Use a title of 1-24 letters, numbers, spaces or hyphens."; return false; }
    SaveGuard guard;
    if (!guard.Locked()) { error=L"Another editor is saving. Try again."; return false; }
    const bool creating=doc.path.empty();
    Path folder=creating?Directory():doc.path.parent_path();
    std::error_code ec;
    std::filesystem::create_directories(folder,ec);
    if (folder.empty() || ec) { error=L"Cannot create the games folder."; return false; }
    auto stem=L"Game-"+WidenUtf8(updated.name);
    std::replace(stem.begin(),stem.end(),L' ',L'-');
    Path destination=doc.path;
    if (!creating) {
        Recipe prior;
        if (!Load(destination,prior) || prior.Script()!=doc.data.Script()) {
            error=L"File changed on disk. Open it again before editing."; return false;
        }
    }
    wchar_t tmp[MAX_PATH]{};
    if (!GetTempFileNameW(folder.c_str(),L"bge",0,tmp)) {
        error=L"Cannot write to this folder."; return false;
    }
    std::ofstream stream(Path(tmp),std::ios::binary);
    stream<<updated.Script();
    stream.close();
    bool saved=false;
    if (stream) {
        if (creating) {
            for (int i=1;i<=999;++i) {
                destination=folder/(stem+(i==1?L"":L"-"+std::to_wstring(i))+extension);
                saved=MoveFileExW(tmp,destination.c_str(),MOVEFILE_WRITE_THROUGH)!=FALSE;
                if (saved || (GetLastError()!=ERROR_ALREADY_EXISTS && GetLastError()!=ERROR_FILE_EXISTS)) break;
            }
        } else saved=ReplaceFileW(destination.c_str(),tmp,nullptr,0,nullptr,nullptr)!=FALSE;
    }
    if (!saved) { DeleteFileW(tmp); error=L"Save failed. Check the folder and file permissions."; return false; }
    doc={updated,destination};
    return true;
}
static bool Save(Document& doc,const Project& updated,std::wstring& error) {
    if (!SaveProject(doc,updated,L".commands",error)) return false;
    LogRendererMessage("[bge.ui.menu.new-game] saved layout="+updated.cells+" file="+Narrow(doc.path.wstring()));
    return true;
}

static OpNode::Result Play() {
    Project saved;
    if (!Load(current.path,saved) || saved.Script()!=current.data.Script())
        return {false,"Project changed. Reopen it before playing."};
    auto command=QuoteArg(ExePath())+L" --player --renderer "+RendererApiArg()+L" --game-title "+
        QuoteArg(WidenUtf8(saved.name))+L" --session orbit-"+std::to_wstring(g_currentPid)+L"-"+
        std::to_wstring(GetTickCount64())+L" --game-file "+QuoteArg(current.path.wstring());
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(ExePath().c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&process))
        return {false,"Project saved. Could not start the player."};
    LogRendererMessage("[bge.ui.menu.new-game] player pid="+std::to_string(process.dwProcessId)+" layout="+saved.cells);
    CloseHandle(process.hThread);
    players.push_back({std::shared_ptr<void>(process.hProcess,CloseHandle),WidenUtf8(saved.name)});
    return {true,saved.name+" opened | Enter to play"};
}

struct Editor {
    Document doc;
    Layout layout;
    bool focusMap=false;
    WNDPROC button=nullptr;
    HFONT heading=nullptr;
    bool error=false;
};
static Editor& State(HWND h) {
    return *reinterpret_cast<Editor*>(GetWindowLongPtrW(h,DWLP_USER));
}
static void Draw(const DRAWITEMSTRUCT& item,Editor& editor) {
    HDC dc=item.hDC;
    const int original=SaveDC(dc);
    RECT rect=item.rcItem;
    int w=rect.right, h=rect.bottom;
    const auto cyan=RGB(84,225,220), soft=RGB(179,207,233), gold=RGB(255,198,88);
    SelectObject(dc,GetStockObject(DC_BRUSH));
    SelectObject(dc,GetStockObject(DC_PEN));
    SetDCBrushColor(dc,RGB(12,21,40));
    SetDCPenColor(dc,(item.itemState&ODS_FOCUS)?cyan:RGB(34,53,81));
    Rectangle(dc,0,0,w,h);
    SelectObject(dc,GetStockObject(NULL_BRUSH));
    for(int i=1;i<100;++i) SetPixelV(dc,3+i*109%(w-6),3+i*i*19%(h-6),RGB(77,101,141));
    auto point=[&](char cell) {
        Point p=Position(cell);
        return POINT{LONG(w*p.x),LONG(h*p.y)};
    };
    auto circle=[&](POINT p,int r,COLORREF color) {
        SetDCPenColor(dc,color); Ellipse(dc,p.x-r,p.y-r,p.x+r+1,p.y+r+1);
    };
    for (char cell='A';cell<='X';++cell) circle(point(cell),2,RGB(88,113,140));
    auto cursor=point(editor.layout.Cursor());
    auto line=[&](int x,int y,int u,int v,COLORREF c){
        SetDCPenColor(dc,c);MoveToEx(dc,x,y,nullptr);LineTo(dc,u,v);
    };
    line(w/2,h/2,cursor.x,cursor.y,RGB(54,104,135));
    const int radius=(std::max)(8,h/19);
    const bool filled=IsDlgButtonChecked(GetParent(item.hwndItem),IDC_GAME_FILLED)==BST_CHECKED;
    for (char cell:editor.layout.cells) {
        POINT rock[10]{};
        auto p=point(cell);
        for(int i=0;i<10;++i) {
            float a=.6283185f*i;
            float r=radius*(.74f+.08f*((cell+i*7)%5));
            rock[i]={p.x+LONG(r*std::cos(a)),p.y+LONG(r*std::sin(a))};
        }
        SelectObject(dc,GetStockObject(filled?DC_BRUSH:NULL_BRUSH));
        SetDCBrushColor(dc,RGB(66,104,150));SetDCPenColor(dc,soft);
        Polygon(dc,rock,10);
    }
    double angle=std::atan2(cursor.y-h/2,cursor.x-w/2);
    auto vertex=[&](double a,double r) {
        return POINT{w/2+LONG(std::cos(angle+a)*r), h/2+LONG(std::sin(angle+a)*r)};
    };
    POINT ship[]={vertex(0,radius),vertex(2.45,radius*.85),vertex(3.14,radius*.34),vertex(-2.45,radius*.85)};
    SetDCPenColor(dc,cyan);SetDCBrushColor(dc,cyan);Polygon(dc,ship,4);
    SelectObject(dc,GetStockObject(NULL_BRUSH));
    circle(cursor,radius+4,gold);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,cyan);
    auto text=std::to_wstring(editor.layout.cells.size())+L" ROCKS";
    TextOutW(dc,10,7,text.c_str(),int(text.size()));
    RestoreDC(dc,original);
}
static void Toggle(HWND button,Editor& e) {
    const bool ok=e.layout.Toggle();
    e.error=!ok;
    SetDlgItemTextW(GetParent(button),IDC_GAME_NOTE,ok ?
        L"Layout updated. Press Space again to undo, or Enter to save and play." :
        L"Keep 2 to 6 rocks and leave space between neighboring rocks.");
    InvalidateRect(button,nullptr,FALSE);
}
static LRESULT CALLBACK MapProc(HWND h,UINT msg,WPARAM key,LPARAM param) {
    HWND dialog=GetParent(h);
    auto& e=State(dialog);
    if (msg==WM_GETDLGCODE && (key==VK_SPACE || key==VK_RETURN || key==VK_LEFT || key==VK_RIGHT ||
        key==VK_UP || key==VK_DOWN || key=='W' || key=='A' || key=='S' || key=='D')) return DLGC_WANTMESSAGE;
    if (msg==WM_LBUTTONDOWN) {
        SetFocus(h);
        RECT r{};GetClientRect(h,&r);
        double best=1e9;
        for (char c='A';c<='X';++c) {
            auto p=Position(c);
            double d=std::hypot(p.x*r.right-GET_X_LPARAM(param),p.y*r.bottom-GET_Y_LPARAM(param));
            if (d<best) {best=d;e.layout.spoke=(c-'A')%12;e.layout.outer=c>='M';}
        }
        if (best<r.bottom*.09) Toggle(h,e);
        InvalidateRect(h,nullptr,FALSE);
        return 0;
    }
    if (msg==WM_KEYDOWN) {
        switch (key) {
        case 'A': case VK_LEFT: e.layout.Turn(-1); break;
        case 'D': case VK_RIGHT: e.layout.Turn(1); break;
        case 'W': case VK_UP: e.layout.outer=true; break;
        case 'S': case VK_DOWN: e.layout.outer=false; break;
        case VK_SPACE: if (!(param&(1LL<<30))) Toggle(h,e); return 0;
        case VK_RETURN: if (!(param&(1LL<<30))) PostMessageW(dialog,WM_COMMAND,IDOK,0); return 0;
        default: return CallWindowProcW(e.button,h,msg,key,param);
        }
        InvalidateRect(h,nullptr,FALSE);
        return 0;
    }
    if (msg==WM_CHAR || (msg==WM_KEYUP && key==VK_SPACE)) return 0;
    return CallWindowProcW(e.button,h,msg,key,param);
}

static INT_PTR CALLBACK Dialog(HWND h, UINT msg, WPARAM w, LPARAM param) {
    if (msg==WM_INITDIALOG) {
        SetWindowLongPtrW(h,DWLP_USER,param);
        auto& e=State(h);
        const auto& project=e.doc.data;
        e.layout.cells=project.cells;
        if (!e.doc.path.empty()) SetWindowTextW(h,e.focusMap?L"Edit Layout":L"Game Settings");
        auto title=GetDlgItem(h,IDC_GAME_TITLE);
        SendMessageW(title,EM_SETLIMITTEXT,24,0);
        SetWindowTextW(title,WidenUtf8(project.name).c_str());
        auto speed=GetDlgItem(h,IDC_GAME_SPEED);
        for (auto label : {L"Relaxed",L"Classic",L"Fast"})
            SendMessageW(speed,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label));
        SendMessageW(speed,CB_SETCURSEL,project.speed,0);
        CheckDlgButton(h,IDC_GAME_FILLED,project.filled);
        CheckDlgButton(h,IDC_GAME_SAUCER,project.saucer);
        const auto location=e.doc.path.empty()?L"Save folder    "+Directory().wstring():e.doc.path.wstring();
        SetDlgItemTextW(h,IDC_GAME_FOLDER,location.c_str());
        LOGFONTW font{};
        GetObjectW(reinterpret_cast<HFONT>(SendMessageW(title,WM_GETFONT,0,0)),sizeof(font),&font);
        font.lfHeight=font.lfHeight*3/2;
        font.lfWeight=FW_SEMIBOLD;
        e.heading=CreateFontIndirectW(&font);
        SendDlgItemMessageW(h,IDC_GAME_HEADING,WM_SETFONT,reinterpret_cast<WPARAM>(e.heading),TRUE);
        HWND map=GetDlgItem(h,IDC_GAME_LAYOUT);
        e.button=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(map,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(MapProc)));
        SetFocus(e.focusMap?map:title);
        if (!e.focusMap) SendMessageW(title,EM_SETSEL,0,-1);
        return FALSE;
    }
    if (!GetWindowLongPtrW(h,DWLP_USER)) return FALSE;
    auto& e=State(h);
    HWND map=GetDlgItem(h,IDC_GAME_LAYOUT);
    if (msg==WM_DRAWITEM && w==IDC_GAME_LAYOUT) {
        Draw(*reinterpret_cast<DRAWITEMSTRUCT*>(param),e);
        return TRUE;
    }
    if (msg==WM_DESTROY) {
        SetWindowLongPtrW(map,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(e.button));
        DeleteObject(e.heading);
        return FALSE;
    }
    if (msg==WM_CLOSE) { EndDialog(h,IDCANCEL); return TRUE; }
    if (msg!=WM_COMMAND)
        return PanelStyle::dialogMessage(h,msg,w,param,IDC_GAME_HEADING,IDC_GAME_NOTE,e.error,IDC_GAME_LAYOUT);
    const int id=LOWORD(w);
    if (id==IDCANCEL) { EndDialog(h,id); return TRUE; }
    if (id==IDC_GAME_FOCUS) {
        e.error=false;
        SetFocus(map);
        SetDlgItemTextW(h,IDC_GAME_NOTE,L"Use A/D or Left/Right to aim. W selects the outer ring, S the inner ring.");
        return TRUE;
    }
    if (id==IDC_GAME_RESET || id==IDC_GAME_FILLED) {
        if (id==IDC_GAME_RESET) {
            e.error=false;
            e.layout=Layout{Project{}.cells};
            SetDlgItemTextW(h,IDC_GAME_NOTE,L"Default layout restored.");
            SetFocus(map);
        }
        InvalidateRect(map,nullptr,FALSE);
        return TRUE;
    }
    if (id!=IDOK && id!=IDC_GAME_SAVE) return FALSE;
    wchar_t name[64]{};
    GetDlgItemTextW(h,IDC_GAME_TITLE,name,64);
    Project next;
    next.name=Narrow(TrimText(name));
    next.speed=int(SendDlgItemMessageW(h,IDC_GAME_SPEED,CB_GETCURSEL,0,0));
    next.filled=IsDlgButtonChecked(h,IDC_GAME_FILLED);
    next.saucer=IsDlgButtonChecked(h,IDC_GAME_SAUCER);
    next.cells=e.layout.cells;
    std::wstring error;
    if (!Save(e.doc,next,error)) {
        e.error=true;
        SetDlgItemTextW(h,IDC_GAME_NOTE,error.c_str());
        if (!next.Valid()) PanelStyle::selectText(h,IDC_GAME_TITLE);
        return TRUE;
    }
    current=e.doc;
    EndDialog(h,id);
    return TRUE;
}

static OpNode::Result Edit(Document doc,bool focus) {
    ClearBgeVectorShipInputState();
    Editor e{std::move(doc),{},focus};
    INT_PTR id=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_GAME_CREATOR),
                                g_hWnd,Dialog,reinterpret_cast<LPARAM>(&e));
    if (id==IDOK) return Play();
    if (id==IDC_GAME_SAVE) return {true,"Saved "+Narrow(current.path.wstring())};
    if (id==IDCANCEL) return {true,"Canceled"};
    return {false,"Could not open game editor"};
}
static OpNode::Result Open() {
    wchar_t path[MAX_PATH]{};
    auto dir=Directory();
    OPENFILENAMEW file{sizeof(file)};
    file.hwndOwner=g_hWnd;
    file.lpstrFile=path;
    file.nMaxFile=MAX_PATH;
    file.lpstrTitle=L"Open Game";
    file.lpstrInitialDir=dir.c_str();
    file.lpstrFilter=L"Space Rocks projects (*.commands)\0*.commands\0";
    file.Flags=OFN_NOCHANGEDIR|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST;
    ClearBgeVectorShipInputState();
    if (!GetOpenFileNameW(&file)) {
        if (CommDlgExtendedError()) return {false,"Could not open the file picker"};
        return {true,"Canceled"};
    }
    Document doc;
    doc.path=path;
    if (!Load(doc.path,doc.data)) return {false,"Open a project saved by New Game without custom commands."};
    return Edit(std::move(doc),false);
}
static void Register(const BgeNodeMenu::Node& root) {
    auto owner=BgeNodeMenu::Group(root,"Game projects");
    auto& nodes=BgeRoleNodes();
    BgeNodeMenu::Add(nodes,owner,{"project.new","File","New Game..."},[]{return Edit({},false);});
    BgeNodeMenu::Add(nodes,owner,{"project.open","File","Open Game..."},Open);
    auto active=[](BgeNodeMenu::Item& item) {
        item.visible=!current.path.empty();
        item.target=Narrow(current.path.wstring());
        if (item.id=="project.play") item.label+=" "+current.data.name;
    };
    BgeNodeMenu::Add(nodes,owner,{"project.settings","Game","Game Settings..."},[]{return Edit(current,false);},active);
    BgeNodeMenu::Add(nodes,owner,{"project.layout","Game","Edit Layout..."},[]{return Edit(current,true);},active);
    BgeNodeMenu::Add(nodes,owner,{"project.play","Game","Play"},Play,active);
}
} // namespace GameCreator
