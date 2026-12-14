// defines: bge.ui.panels.projects
// defines: bge.ui.menu.level
#include "../LevelIds.h"
namespace LevelDesigner {
using namespace bge::level;
using bge::fuzz::Vec;
using Path=std::filesystem::path;
struct Document { Project data; Path path; };
static Document current;
static constexpr const wchar_t* tools[]={L"Stone floor / erase",L"Player with foot sensors",L"Wall",
    L"Pressure plate",L"Door",L"Gold shard",L"Spike trap",L"Exit",L"Moving plate"};

struct Preview {
    HDC dc;
    double sx,sy;
    int x(double a) const {return int(std::round(a*sx));}
    int y(double a) const {return int(std::round(a*sy));}
    COLORREF color(Vec c) {return RGB(int(c.x*255),int(c.y*255),int(c.z*255));}
    void rect(double a,double b,double w,double h,Vec c) {
        RECT rr{x(a),y(b),x(a+w),y(b+h)};
        SetDCBrushColor(dc,color(c));FillRect(dc,&rr,(HBRUSH)GetStockObject(DC_BRUSH));
    }
    void dotAt(Vec p,double w,double h,Vec c,int) {
        SetDCBrushColor(dc,color(c));Ellipse(dc,x(p.x-w),y(p.y-h),x(p.x+w),y(p.y+h));
    }
    void line(Vec a,Vec b,double size,Vec c) {
        HPEN pen=CreatePen(PS_SOLID,(std::max)(1,x(size)),color(c));
        auto old=SelectObject(dc,pen);
        MoveToEx(dc,x(a.x),y(a.y),nullptr);LineTo(dc,x(b.x),y(b.y));
        SelectObject(dc,old);DeleteObject(pen);
    }
    void text(double a,double b,double,Vec c,const std::wstring& value) {
        SetTextColor(dc,color(c));TextOutW(dc,x(a),y(b),value.c_str(),int(value.size()));
    }
};
struct Editor {
    Document doc;
    std::vector<Edit> edits;
    int index=0;
    Kind initial=Plate;
    WNDPROC prior=nullptr;
    bool error=false;
    Kind lastTool=KindCount;
    Edit& here() {return edits[index];}
};
static Editor& state(HWND h) {return *reinterpret_cast<Editor*>(GetWindowLongPtrW(h,DWLP_USER));}
static void showTool(HWND h,Kind kind) {
    auto& e=state(h);
    if(e.lastTool==kind) return;
    e.lastTool=kind;
    static constexpr const wchar_t* help[]={
        L"Paint over a tile to clear it. Delete also clears the selected tile.",
        L"Place the starting point. Each room has one player.",
        L"Block movement. Leave a path to the gold and the exit.",
        L"Match the door's circuit. Choose heel, toes or any pad to open it.",
        L"Use the same circuit as a pressure plate to unlock this door.",
        L"Collect every gold shard in the room to use the exit.",
        L"Stepping on a spike ends the run. Leave a safe path around it.",
        L"Place one exit per room. Collect all the gold before leaving.",
        L"Match the door's circuit. The pressure pad moves during play."
    };
    static_assert(std::size(help)==KindCount);
    const bool plate=kind==Plate || kind==Lift;
    const bool circuit=plate || kind==Door;
    auto show=[&](int id,bool visible){
        auto item=GetDlgItem(h,id);
        EnableWindow(item,visible);
        ShowWindow(item,visible?SW_SHOWNA:SW_HIDE);
    };
    show(IDC_LEVEL_CIRCUIT_LABEL,circuit);
    show(IDC_LEVEL_CHANNEL,circuit);
    show(IDC_LEVEL_PRESSURE_LABEL,plate);
    show(IDC_LEVEL_REGION,plate);
    show(IDC_LEVEL_TIMED,plate);
    // Fill the space left by hidden controls without moving the map or save row.
    int top=plate?137:circuit?115:78;
    auto move=[&](int id,int x,int y) {
        RECT r{x,y,x,y};
        MapDialogRect(h,&r);
        SetWindowPos(GetDlgItem(h,id),nullptr,r.left,r.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    };
    move(IDC_LEVEL_PLACE,386,top);move(IDC_LEVEL_PICK,463,top);
    move(IDC_LEVEL_UNDO,386,top+22);move(IDC_LEVEL_REDO,463,top+22);
    move(IDC_LEVEL_HELP,386,top+48);
    SetDlgItemTextW(h,IDC_LEVEL_HELP,help[kind]);
}
static void update(HWND h,const std::wstring& note=L"") {
    auto& e=state(h);auto& edit=e.here();
    auto brush=edit.brush;
    e.error=!note.empty();
    showTool(h,brush.kind);
    auto enabled=[&](int id,bool yes){EnableWindow(GetDlgItem(h,id),yes);};
    enabled(IDC_LEVEL_UNDO,!edit.undo.empty());enabled(IDC_LEVEL_REDO,!edit.redo.empty());
    enabled(IDC_LEVEL_PREV,e.index>0);enabled(IDC_LEVEL_NEXT,e.index+1<int(e.edits.size()));
    enabled(IDC_LEVEL_NEWROOM,e.edits.size()<limit);enabled(IDC_LEVEL_DUP,e.edits.size()<limit);
    enabled(IDC_LEVEL_DELROOM,e.edits.size()>1);
    auto set=[&](int id,int value){SendDlgItemMessageW(h,id,CB_SETCURSEL,value,0);};
    set(IDC_LEVEL_TOOL,brush.kind);set(IDC_LEVEL_CHANNEL,brush.channel);set(IDC_LEVEL_REGION,brush.region);
    CheckDlgButton(h,IDC_LEVEL_TIMED,brush.pulse?BST_CHECKED:BST_UNCHECKED);
    auto room=L"Room "+std::to_wstring(e.index+1)+L" / "+std::to_wstring(e.edits.size());
    SetDlgItemTextW(h,IDC_LEVEL_ROOM,room.c_str());
    auto t=edit.room.tiles[edit.cursor];
    auto status=L"Tile "+std::to_wstring(edit.cursor%cols+1)+L", "+std::to_wstring(edit.cursor/cols+1)+
        L"   "+tools[t.kind];
    if(t.kind==Plate||t.kind==Lift||t.kind==Door) {
        status+=L"  /  ";status+=wchar_t(L'A'+t.channel);
        if(t.kind!=Door) {
            status+=t.region==Heel?L" heel":t.region==Toe?L" toes":L" any";
            status+=t.pulse?L" timed":L" latched";
        }
    }
    if(note.empty()) status+=L"      |      WASD / arrows   Move     Space   Place     0-8   Tools     Del   Erase";
    SetDlgItemTextW(h,IDC_LEVEL_STATUS,note.empty()?status.c_str():note.c_str());
    InvalidateRect(GetDlgItem(h,IDC_LEVEL_GRID),nullptr,FALSE);
}
static void operate(HWND h,int id) {
    auto& e=state(h);
    auto& edit=e.here();
    if(id>=IDC_LEVEL_ADD && id<IDC_LEVEL_ADD+KindCount) edit.brush.kind=Kind(id-IDC_LEVEL_ADD);
    else switch(id) {
    case IDC_LEVEL_PLACE:edit.paint();break;
    case IDC_LEVEL_PICK:edit.brush=edit.room.tiles[edit.cursor];break;
    case IDC_LEVEL_UNDO:case IDC_LEVEL_REDO:edit.history(id==IDC_LEVEL_UNDO);break;
    case IDC_LEVEL_PREV:if(e.index>0)--e.index;break;
    case IDC_LEVEL_NEXT:if(e.index+1<int(e.edits.size()))++e.index;break;
    case IDC_LEVEL_NEWROOM:case IDC_LEVEL_DUP:
        if(e.edits.size()<limit) {
            Edit next{id==IDC_LEVEL_DUP?edit.room:blank()};next.brush=edit.brush;
            ++e.index;e.edits.insert(e.edits.begin()+e.index,next);
        }
        break;
    case IDC_LEVEL_DELROOM:
        if(e.edits.size()>1 && MessageBoxW(h,L"Remove this room from the project?",L"Remove room",
           MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES) {
            e.edits.erase(e.edits.begin()+e.index);
            e.index=(std::min)(e.index,int(e.edits.size())-1);
        }
        break;
    case IDC_LEVEL_BLANK:case IDC_LEVEL_EXAMPLE:
        edit.remember(edit.room);
        edit.room=id==IDC_LEVEL_BLANK?blank():example();break;
    }
    SetFocus(GetDlgItem(h,IDC_LEVEL_GRID));update(h);
}
static LRESULT CALLBACK grid(HWND map,UINT msg,WPARAM key,LPARAM lp) {
    HWND h=GetParent(map);auto& e=state(h);auto& edit=e.here();
    if(msg==WM_GETDLGCODE && key!=VK_TAB && key!=VK_ESCAPE && key!=VK_RETURN)
        return DLGC_WANTMESSAGE;
    if(msg==WM_LBUTTONDOWN || msg==WM_RBUTTONDOWN) {
        RECT r{};GetClientRect(map,&r);
        if(r.right && r.bottom) {
            edit.cursor=std::clamp(GET_X_LPARAM(lp)*cols/int(r.right),0,cols-1)+
                cols*std::clamp(GET_Y_LPARAM(lp)*rows/int(r.bottom),0,rows-1);
            operate(h,msg==WM_RBUTTONDOWN?IDC_LEVEL_PICK:IDC_LEVEL_PLACE);
        }
        return 0;
    }
    if(msg==WM_KEYDOWN) {
        int dx=(key=='D'||key==VK_RIGHT)-(key=='A'||key==VK_LEFT);
        int dy=(key=='S'||key==VK_DOWN)-(key=='W'||key==VK_UP);
        if(dx||dy) {edit.cursor=neighbor(edit.cursor,dx,dy);update(h);return 0;}
        if(key>='0'&&key<='8') {operate(h,IDC_LEVEL_ADD+int(key-'0'));return 0;}
        if(key==VK_DELETE) {auto b=edit.brush;edit.brush={};edit.paint();edit.brush=b;update(h);return 0;}
        if(key==VK_SPACE) {operate(h,IDC_LEVEL_PLACE);return 0;}
        if((key=='Z'||key=='Y') && (GetKeyState(VK_CONTROL)&0x8000)) {
            operate(h,key=='Z'?IDC_LEVEL_UNDO:IDC_LEVEL_REDO);return 0;
        }
    }
    if(msg==WM_CHAR || (msg==WM_KEYUP && key==VK_SPACE)) return 0;
    return CallWindowProcW(e.prior,map,msg,key,lp);
}
static INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM w,LPARAM lp) {
    if(msg==WM_INITDIALOG) {
        SetWindowLongPtrW(h,DWLP_USER,lp);
        auto& e=state(h);
        for(auto& r:e.doc.data.rooms) {
            e.edits.push_back({r});e.edits.back().brush.kind=e.initial;
        }
        auto menu=CreateMenu(),add=CreatePopupMenu();
        for(int i=0;i<KindCount;++i)
            AppendMenuW(add,MF_STRING,IDC_LEVEL_ADD+i,(std::wstring(tools[i])+L"\t"+std::to_wstring(i)).c_str());
        AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(add),L"&Add");
        SetMenu(h,menu);
        RECT frame{};GetWindowRect(h,&frame);
        SetWindowPos(h,nullptr,0,0,frame.right-frame.left,frame.bottom-frame.top+GetSystemMetrics(SM_CYMENU),
                     SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
        auto append=[&](int id,const wchar_t* name){SendDlgItemMessageW(h,id,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));};
        for(auto s:tools) append(IDC_LEVEL_TOOL,s);
        for(auto s:{L"A / Cyan",L"B / Violet",L"C / Gold",L"D / Lime"}) append(IDC_LEVEL_CHANNEL,s);
        for(auto s:{L"Any pad",L"Heel",L"Toes"}) append(IDC_LEVEL_REGION,s);
        SendDlgItemMessageW(h,IDC_LEVEL_TITLE,EM_SETLIMITTEXT,24,0);
        SetDlgItemTextW(h,IDC_LEVEL_TITLE,WidenUtf8(e.doc.data.name).c_str());
        SetDlgItemTextW(h,IDC_LEVEL_FILE,(e.doc.path.empty()?GameCreator::Directory():e.doc.path).c_str());
        auto map=GetDlgItem(h,IDC_LEVEL_GRID);
        e.prior=(WNDPROC)SetWindowLongPtrW(map,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(grid));
        SetFocus(map);update(h);return FALSE;
    }
    if(!GetWindowLongPtrW(h,DWLP_USER)) return FALSE;
    auto& e=state(h);
    if(msg==WM_DESTROY) {
        SetWindowLongPtrW(GetDlgItem(h,IDC_LEVEL_GRID),GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(e.prior));
        return FALSE;
    }
    if(msg==WM_DRAWITEM && w==IDC_LEVEL_GRID) {
        auto& item=*reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        int sw=item.rcItem.right,sh=item.rcItem.bottom;
        auto dc=CreateCompatibleDC(item.hDC);
        auto bmp=CreateCompatibleBitmap(item.hDC,sw,sh);
        auto old=SelectObject(dc,bmp);
        SelectObject(dc,GetStockObject(DC_BRUSH));SelectObject(dc,GetStockObject(NULL_PEN));
        SelectObject(dc,(HFONT)SendMessageW(h,WM_GETFONT,0,0));SetBkMode(dc,TRANSPARENT);
        Preview v{dc,sw/720.,sh/480.};
        LevelArt::room(v,e.here().room,nullptr,e.here().cursor);
        BitBlt(item.hDC,0,0,sw,sh,dc,0,0,SRCCOPY);
        SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(w)==IDCANCEL)) {EndDialog(h,IDCANCEL);return TRUE;}
    if(msg!=WM_COMMAND)
        return PanelStyle::dialogMessage(h,msg,w,lp,IDC_LEVEL_ROOM,IDC_LEVEL_STATUS,e.error,IDC_LEVEL_GRID);
    int id=LOWORD(w);
    if(id==IDC_LEVEL_TITLE) return FALSE;
    if(id==IDOK||id==IDC_LEVEL_SAVE||id==IDC_LEVEL_COPY) {
        Project next;next.rooms.clear();
        for(auto& edit:e.edits) next.rooms.push_back(edit.room);
        wchar_t title[40]{};GetDlgItemTextW(h,IDC_LEVEL_TITLE,title,40);next.name=Narrow(TrimText(title));
        std::wstring error=WidenUtf8(next.error());
        auto doc=e.doc;
        if(id==IDC_LEVEL_COPY) doc.path.clear();
        if(!error.empty()||!GameCreator::SaveProject(doc,next,L".bgelevel",error)) {
            update(h,error);
            if(!next.ValidName()) PanelStyle::selectText(h,IDC_LEVEL_TITLE);
            return TRUE;
        }
        current=std::move(doc);
        EndDialog(h,id);return TRUE;
    }
    if(id==IDC_LEVEL_TOOL||id==IDC_LEVEL_CHANNEL||id==IDC_LEVEL_REGION||id==IDC_LEVEL_TIMED) {
        if(id!=IDC_LEVEL_TIMED && HIWORD(w)!=CBN_SELCHANGE) return FALSE;
        auto get=[&](int field){return int(SendDlgItemMessageW(h,field,CB_GETCURSEL,0,0));};
        auto& b=e.here().brush;
        int tool=get(IDC_LEVEL_TOOL);
        if(tool<0 || tool>=KindCount) return TRUE;
        b.kind=Kind(tool);b.channel=get(IDC_LEVEL_CHANNEL);b.region=Region(get(IDC_LEVEL_REGION));
        b.pulse=IsDlgButtonChecked(h,IDC_LEVEL_TIMED)==BST_CHECKED;
        update(h);return TRUE;
    }
    operate(h,id);return TRUE;
}

static OpNode::Result play() {
    Project saved;
    if(!GameCreator::Load(current.path,saved) || saved.Script()!=current.data.Script())
        return {false,"Level changed. Open it again before playing."};
    auto command=QuoteArg(ExePath())+L" --level-file "+QuoteArg(current.path.wstring())+
        L" --renderer "+RendererApiArg()+L" --session level-"+std::to_wstring(g_currentPid)+
        L"-"+std::to_wstring(GetTickCount64());
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    if(!CreateProcessW(ExePath().c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&process))
        return {false,"Could not launch the level player"};
    CloseHandle(process.hThread);
    GameCreator::players.push_back({std::shared_ptr<void>(process.hProcess,CloseHandle),WidenUtf8(saved.name)});
    LogRendererMessage("[bge.ui.menu.level] player pid="+std::to_string(process.dwProcessId));
    return {true,saved.name+" opened | Enter to play"};
}
static OpNode::Result edit(Document doc,Kind brush=Plate) {
    ClearBgeVectorShipInputState();
    Editor e;
    e.doc=std::move(doc);e.initial=brush;
    auto id=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_LEVEL),g_hWnd,dialog,
                            reinterpret_cast<LPARAM>(&e));
    if(id==IDOK) return play();
    if(id==IDC_LEVEL_COPY||id==IDC_LEVEL_SAVE) return {true,"Saved "+Narrow(current.path.filename().wstring())};
    if(id==IDCANCEL) return {true,"Canceled"};
    return {false,"Unable to open the level designer"};
}
static OpNode::Result openLevel() {
    auto folder=GameCreator::Directory();
    wchar_t path[MAX_PATH]{};
    OPENFILENAMEW f{sizeof(f)};
    f.hwndOwner=g_hWnd;f.lpstrFile=path;f.nMaxFile=MAX_PATH;
    f.lpstrFilter=L"BGE levels (*.bgelevel)\0*.bgelevel\0";f.lpstrTitle=L"Open Level Game";
    f.lpstrInitialDir=folder.c_str();f.Flags=OFN_NOCHANGEDIR|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST;
    ClearBgeVectorShipInputState();
    if(!GetOpenFileNameW(&f)) {
        if(CommDlgExtendedError()) return {false,"Could not open the level picker"};
        return {true,"Canceled"};
    }
    Document doc;
    doc.path=path;
    if(_wcsicmp(doc.path.extension().c_str(),L".bgelevel")!=0 || !GameCreator::Load(doc.path,doc.data)) return {false,"Invalid BGE level file"};
    return edit(std::move(doc));
}
static void Register(const BgeNodeMenu::Node& root) {
    using namespace BgeNodeMenu;
    auto group=Group(root,"Level designer");
    auto& nodes=BgeRoleNodes();
    Add(nodes,group,{"project.level.new","File","New Level Game..."},[]{return edit({});});
    Add(nodes,group,{"project.level.open","File","Open Level Game..."},openLevel);
    auto target=[](Item& i){i.target=Narrow(current.path.wstring());};
    Add(nodes,group,{"project.level.edit","Level","Level Designer..."},[]{return edit(current);},target);
    Add(nodes,group,{"project.level.play","Level","Play"},play,[target](Item& i){
        target(i);i.enabled=!current.path.empty();
        i.label+=i.enabled?" "+current.data.name:" saved game";
    });
    const char* ids[]={"stone","player","wall","plate","door","shard","trap","exit","moving"};
    for(int i=0;i<KindCount;++i) {
        Add(nodes,group,{"project.level."+std::string(ids[i]),"Level","Place "+Narrow(tools[i])+"..."},
            [i]{return edit(current,Kind(i));},target);
    }
}
} // namespace LevelDesigner
