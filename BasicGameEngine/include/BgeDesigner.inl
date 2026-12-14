// defines: bge.ui.panels.inspector
// defines: bge.ui.menu.designer.actions
// UI-thread OpNodes. Copy the active group once under the simulation lock.
// Selection uses a lifetime key. Edits also check the exact inspected values.
#include "../DesignerIds.h"
namespace Designer {
using Args=OpNode::Arguments;
using Result=OpNode::Result;
constexpr UINT reflow=WM_APP+96;

static void RequestLayout() {
    if(GetWindowLongPtrW(g_hWnd,GWL_STYLE)&WS_CHILD)
        PostMessageW(GetParent(g_hWnd),reflow,0,0);
}

// Each modeless editor remains on the game worker's UI thread.
struct SidePanel {
    HWND window = nullptr, dockParent = nullptr;
    RECT floating{};
    LONG_PTR floatingStyle = 0;
    bool pinned = false;
    void Float() {
        if (!window || !dockParent)
            return;
        ShowWindow(window, SW_HIDE);
        SetParent(window, nullptr);
        SetWindowLongPtrW(window, GWL_STYLE, floatingStyle);
        SetWindowLongPtrW(window, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(GetAncestor(g_hWnd, GA_ROOT)));
        SetWindowPos(window, HWND_TOP, floating.left, floating.top, floating.right - floating.left,
                     floating.bottom - floating.top, SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        dockParent = nullptr;
    }
    int Arrange(HWND host, int x, int y, int width, int height) {
        if (!window)
            return width;
        if (!width || !height) {
            ShowWindow(window, SW_HIDE);
            return width;
        }
        if (!dockParent)
            GetWindowRect(window, &floating);
        const int w = floating.right - floating.left, h = floating.bottom - floating.top;
        if (pinned || width - w < BGE_MIN_WORKER_CLIENT_WIDTH || height < h) {
            Float();
            ShowWindow(window, SW_SHOWNA);
            return width;
        }
        if (!dockParent) {
            floatingStyle = GetWindowLongPtrW(window, GWL_STYLE);
            ShowWindow(window, SW_HIDE);
            SetWindowLongPtrW(window, GWL_STYLE, WS_CHILD | WS_CLIPSIBLINGS | WS_BORDER | WS_CAPTION | WS_SYSMENU);
            SetParent(window, host);
            if (GetParent(window) != host) {
                SetWindowLongPtrW(window, GWL_STYLE, floatingStyle);
                ShowWindow(window, SW_SHOWNA);
                return width;
            }
            dockParent = host;
        }
        SetWindowPos(window, HWND_TOP, x + width - w, y, w, height,
                     SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        return width - w;
    }
};
static SidePanel panel;
static HWND& window=panel.window;
static HWND& dockParent=panel.dockParent;
static constexpr const char* names[]={"x","y","radius","vx","vy","rgb","arrow"};
static constexpr const char* arrows[]={"editor","off","play","steer"};
struct Row {
    int group=0,slot=0;
    unsigned generation=0;
    BgeObjectShape shape{};
    std::array<float,5> numbers{};
    std::array<float,3> color{};
    BgeVelocityArrow arrow{};
    bool operator==(const Row&) const = default;
    std::string key() const {
        return std::to_string(g_currentPid)+"."+std::to_string(group+1)+"."+std::to_string(slot+1)+"."+std::to_string(generation);
    }
};
static Row ReadLocked(int i) {
    const auto& s=g_objectSlots[i];
    return {g_activeObjectGroupIndex,i,g_fuzzRevision.generation[i],s.shape,
        {s.x,s.y,s.radius,s.velocityX,s.velocityY},{s.colorR,s.colorG,s.colorB},s.velocityArrow};
}
struct Scene {
    int group=0, selected=-1;
    bool playing=false, editable=false;
    std::vector<Row> rows;
    const Row* current() const {
        for(const auto& row:rows) if(row.slot==selected) return &row;
        return nullptr;
    }
};
static bool EditableLocked() {
    return EditorSelectionAvailableLocked() && FuzzHost::eligible() && !Studio::previewEnabled.load();
}
static Scene Read() {
    Scene view;
    view.rows.reserve(BGE_OBJECT_SLOT_COUNT);
    std::lock_guard<std::mutex> guard(ballConfigMutex);
    view.group=g_activeObjectGroupIndex;
    view.selected=g_objectSelectionActive?g_selectedObjectSlot:-1;
    view.playing=g_ballAnimationRunning;
    view.editable=EditableLocked();
    for(int i=0;i<BGE_OBJECT_SLOT_COUNT;++i)
        if(g_objectSlots[i].visible && !g_objectSlots[i].isDeleted) view.rows.push_back(ReadLocked(i));
    return view;
}
using Values=std::array<std::string,7>;
static COLORREF Color(const Row& row) {
    auto byte=[](float v){return int(std::clamp(v,0.f,1.f)*255+.5f);};
    return RGB(byte(row.color[0]),byte(row.color[1]),byte(row.color[2]));
}
static Values Fields(const Row& row) {
    Values out;
    char text[64];
    for(int i=0;i<5;++i) {
        auto result=std::to_chars(text,text+sizeof(text),row.numbers[i]);
        out[i].assign(text,result.ptr);
    }
    auto color=Color(row);
    sprintf_s(text,"%02X%02X%02X",GetRValue(color),GetGValue(color),GetBValue(color));
    out[5]=text;
    out[6]=arrows[static_cast<unsigned>(row.arrow)];
    return out;
}
// A token is scoped to the worker and changes only when an editable value
// changes. Renderer refreshes alone do not invalidate a pending edit.
static std::array<Row,BGE_OBJECT_SLOT_COUNT> observed;
static std::array<unsigned long long,BGE_OBJECT_SLOT_COUNT> revisions{};
static unsigned long long nextRevision=0;
static std::string Revision(const Row& row) {
    auto& before=observed[row.slot];
    auto& rev=revisions[row.slot];
    if(!rev || before!=row) {before=row;rev=++nextRevision;}
    return std::to_string(rev);
}
static Result Inspect(OpNode&,const Args& args) {
    if(!args.empty()) return {false,"Use opnode designer inspect"};
    auto scene=Read();
    std::string json="{\"group\":"+std::to_string(scene.group+1)+",\"mode\":\""+
        (!scene.editable?"read-only":scene.playing?"preview":"edit")+"\",\"objects\":[";
    for(const auto& row:scene.rows) {
        if(json.back()!='[') json+=",";
        json+="{\"id\":\""+row.key()+"\",\"rev\":\""+Revision(row)+"\",\"slot\":"+std::to_string(row.slot+1)
            +",\"shape\":\""+Narrow(BgeObjectShapeName(row.shape))+"\",\"selected\":"+(scene.selected==row.slot?"true":"false");
        const auto values=Fields(row);
        for(int i=0;i<7;++i) {
            const std::string quote=i>=5?"\"":"";
            json+=",\""+std::string(names[i])+"\":"+quote+values[i]+quote;
        }
        json+="}";
    }
    return {true,json+"]}"};
}
static Result Select(OpNode&,const Args& args) {
    if(args.size()!=1) return {false,"Expected object id"};
    const auto scene=Read();
    for(const auto& row:scene.rows) if(row.key()==args[0]) {
        {
            std::lock_guard<std::mutex> guard(ballConfigMutex);
            auto& slot=g_objectSlots[row.slot];
            if(!EditableLocked() || !slot.visible || slot.isDeleted || g_activeObjectGroupIndex!=row.group
               || g_fuzzRevision.generation[row.slot]!=row.generation) return {false,"Selection unavailable"};
            SelectObjectSlotStateLocked(row.slot);
        }
        SyncBallControls();
        return {true,"Selected object "+std::to_string(row.slot+1)};
    }
    return {false,"Stale object id"};
}

// Local validation and the authoritative OpNode share the same parser.
// Only Apply can publish a change, after rechecking the live selection.
static Result Validate(Row& edit,const Args& args) {
    bool used[7]{};
    for(size_t k=2;k<args.size();++k) {
        const auto split=args[k].find('=');
        auto field=args[k].substr(0,split);
        int i=0;
        while(i<7 && field!=names[i]) ++i;
        if(split==std::string::npos || i==7 || used[i]) return {false,"Unknown or repeated field"};
        used[i]=true;
        auto v=args[k].substr(split+1);
        const auto end=v.data()+v.size();
        if(i<5) {
            float value=0;
            auto r=std::from_chars(v.data(),end,value);
            if(r.ec!=std::errc{} || r.ptr!=end || !std::isfinite(value) || std::abs(value)>1000000.f)
                return {false,"Invalid number for "+field};
            edit.numbers[i]=value;
        } else if(i==5) {
            unsigned rgb=0;
            auto r=std::from_chars(v.data(),end,rgb,16);
            if(v.size()!=6 || r.ec!=std::errc{} || r.ptr!=end) return {false,"Enter six hex digits for color"};
            edit.color={float(rgb>>16)/255.f,float((rgb>>8)&255)/255.f,float(rgb&255)/255.f};
        } else {
            int n=0;
            while(n<4 && v!=arrows[n]) ++n;
            if(n==4) return {false,"Unknown arrow mode"};
            edit.arrow=static_cast<BgeVelocityArrow>(n);
        }
    }
    auto [x,y,r,vx,vy]=edit.numbers;
    if(used[0] || used[1] || used[2]) {
        const auto view=CurrentGameViewport();
        if(r<BGE_MIN_OBJECT_RADIUS || r>BGE_MAX_OBJECT_RADIUS) return {false,"Radius must be 8 to 160 pixels"};
        if(x<r || y<view.playTop+r || x>view.width-r || y>view.height-r)
            return {false,"Keep the entire ball inside the play area"};
    }
    return {true,{}};
}
static Result Apply(OpNode&,const Args& args) {
    if(args.size()<3 || args.size()>9) return {false,"Expected id, revision and field=value pairs"};
    auto scene=Read();
    auto row=scene.current();
    if(!scene.editable || scene.playing) return {false,"Stop preview or return to the scene editor first"};
    if(!row || args[0]!=row->key() || args[1]!=Revision(*row)) return {false,"Object changed. Reload before editing."};
    Row edit=*row;
    auto valid=Validate(edit,args);
    if(!valid.ok) return valid;
    auto [x,y,r,vx,vy]=edit.numbers;
    {
        std::lock_guard<std::mutex> guard(ballConfigMutex);
        auto& slot=g_objectSlots[row->slot];
        if(!EditableLocked() || g_ballAnimationRunning || !g_objectSelectionActive || g_selectedObjectSlot!=row->slot ||
           !slot.visible || slot.isDeleted || ReadLocked(row->slot)!=*row) return {false,"Object changed. Reload before editing."};
        slot.x=x; slot.y=y; slot.radius=r; slot.velocityX=vx; slot.velocityY=vy;
        slot.colorR=edit.color[0]; slot.colorG=edit.color[1]; slot.colorB=edit.color[2];
        slot.velocityArrow=edit.arrow;
        RefreshSelectedObjectGlobalsLocked();
        PersistActiveObjectGroupLocked();
        g_rendererStateDirty=true;
    }
    SyncBallControls();
    return {true,"Applied to object "+std::to_string(row->slot+1)+" at revision "+Revision(edit)};
}

// The panel is a client of the same operations exposed in the command bar.
static bool syncing=false, dirty=false, stale=false, closing=false, warning=false;
static COLORREF swatch=PanelStyle::face;
static Scene shown;
static Args draft;
static Values base;
static std::string revision;
static std::string DisplayCommand() {
    draft.clear();
    auto* row=shown.current();
    if(!row || !shown.editable || shown.playing) return "opnode designer inspect";
    draft={row->key(),revision};
    for(int i=0;i<7;++i) {
        std::string value;
        if(i==6) {
            const auto n=SendDlgItemMessageW(window,IDC_DESIGN_ARROW,CB_GETCURSEL,0,0);
            if(n<0 || n>=4) continue;
            value=arrows[n];
        } else {
            wchar_t text[64]{};
            GetDlgItemTextW(window,IDC_DESIGN_X+i,text,64);
            value=Narrow(text);
        }
        if(value!=base[i]) draft.push_back(std::string(names[i])+"="+value);
    }
    if(draft.size()==2) return "opnode designer inspect";
    std::string command="opnode designer set";
    for(auto& word:draft) command+=" "+word;
    return command;
}
static void Label(int id,const std::wstring& text) {
    SetDlgItemTextW(window,id,text.c_str());
}
static void Status(const std::wstring& text,bool warn=false) {
    warning=warn;
    Label(IDC_DESIGN_STATUS,text);
}
static void Changed() {
    if(syncing) return;
    Label(IDC_DESIGN_COMMAND,WidenUtf8(DisplayCommand()));
    dirty=draft.size()>2;
    if(!dirty) stale=false;
    const auto* row=shown.current();
    Row edit=row?*row:Row{};
    const auto valid=Validate(edit,draft);
    swatch=row && valid.ok?Color(edit):PanelStyle::face;
    InvalidateRect(GetDlgItem(window,IDC_DESIGN_SWATCH),nullptr,FALSE);

    EnableWindow(GetDlgItem(window,IDOK),dirty && valid.ok && !stale);
    EnableWindow(GetDlgItem(window,IDC_DESIGN_REFRESH),dirty);
    EnableWindow(GetDlgItem(window,IDC_DESIGN_SCENE),!dirty && shown.editable);
    EnableWindow(GetDlgItem(window,IDC_DESIGN_ADD),!dirty && shown.editable && !shown.playing && shown.rows.size()<BGE_OBJECT_SLOT_COUNT);
    EnableWindow(GetDlgItem(window,IDC_DESIGN_RUN),!dirty && shown.editable && !shown.rows.empty());
    EnableWindow(GetDlgItem(window,IDC_DESIGN_STEP),!dirty && shown.editable && !shown.playing && !shown.rows.empty());
    Label(IDC_DESIGN_REFRESH,closing?L"&Discard":L"Re&load");
    if(closing) Status(L"Unsaved changes. Discard closes this panel. Keep editing to stay.",true);
    else if(stale) Status(L"Object changed. Reload to discard this draft and see the current selection.",true);
    else if(!valid.ok) Status(WidenUtf8(valid.message),true);
    else if(dirty) Status(L"Unsaved changes. Apply to update the object or Reload to discard.");
    else if(!shown.editable) Status(L"Read only. The game or another tool controls this scene.");
    else if(shown.playing) Status(L"Preview running. Stop to edit properties.");
    else if(!row) Status(L"Select an object or add a ball to get started.");
    else Status(L"Edit a value, then choose Apply.");
}
static void Refresh(bool force=false) {
    auto next=Read();
    if(!force && dirty) {
        if(!stale && (!next.editable || next.playing || !next.current() || !shown.current() ||
           *next.current()!=*shown.current() || Revision(*next.current())!=revision)) {
            stale=true;
            Changed();
        }
        return;
    }
    if(!force && shown.group==next.group && shown.playing==next.playing && shown.editable==next.editable &&
        shown.selected==next.selected && shown.rows==next.rows) return;
    syncing=true;
    stale=closing=false;
    bool listChanged=force || shown.group!=next.group || shown.rows.size()!=next.rows.size();
    for(size_t i=0;!listChanged && i<next.rows.size();++i)
        listChanged=shown.rows[i].key()!=next.rows[i].key() || shown.rows[i].shape!=next.rows[i].shape ||
            shown.rows[i].color!=next.rows[i].color;
    shown=std::move(next);
    const auto* row=shown.current();
    const bool edit=shown.editable && !shown.playing && row;
    auto list=GetDlgItem(window,IDC_DESIGN_SCENE);
    if(listChanged) SendMessageW(list,LB_RESETCONTENT,0,0);
    int selection=-1;
    for(int i=0;i<int(shown.rows.size());++i) {
        auto& item=shown.rows[i];
        if(item.slot==shown.selected) selection=i;
        if(listChanged) {
            auto label=std::to_wstring(item.slot+1)+L"     "+BgeObjectShapeName(item.shape);
            SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
        }
    }
    SendMessageW(list,LB_SETCURSEL,selection,0);
    Label(IDC_DESIGN_STATE,L"Group "+std::to_wstring(shown.group+1)+L"    /    "+std::to_wstring(shown.rows.size())+
        (shown.rows.size()==1?L" object    /    ":L" objects    /    ")+(!shown.editable?L"Read only":shown.playing?L"Preview":L"Editing"));
    Label(IDC_DESIGN_OBJECT,row?L"Object "+std::to_wstring(row->slot+1)+L"    /    "+BgeObjectShapeName(row->shape):L"Inspector    /    No selection");
    Label(IDC_DESIGN_RUN,shown.playing?L"&Stop":L"&Start");
    if(row) {base=Fields(*row);revision=Revision(*row);}
    for(int i=0;i<6;++i) {
        Label(IDC_DESIGN_X+i,row?WidenUtf8(base[i]):L"");
        EnableWindow(GetDlgItem(window,IDC_DESIGN_X+i),edit);
    }
    SendDlgItemMessageW(window,IDC_DESIGN_ARROW,CB_SETCURSEL,row?int(row->arrow):-1,0);
    EnableWindow(GetDlgItem(window,IDC_DESIGN_ARROW),edit);
    syncing=false;
    Changed();
}
// Keep the selected object legible even while draft changes lock the list.
static void DrawObject(const DRAWITEMSTRUCT& d) {
    if(d.itemID>=shown.rows.size()) return;
    const auto& row=shown.rows[d.itemID];
    const auto dc=d.hDC;
    const int saved=SaveDC(dc);
    RECT r=d.rcItem;
    SetDCBrushColor(dc,(d.itemState&ODS_SELECTED)?PanelStyle::selected:RGB(30,45,62));
    FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
    const int pad=(r.bottom-r.top)/4;
    RECT chip{r.left+pad,r.top+pad,r.left+3*pad,r.bottom-pad};
    SetDCBrushColor(dc,Color(row));
    FillRect(dc,&chip,(HBRUSH)GetStockObject(DC_BRUSH));
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,PanelStyle::ink);
    auto text=L"Object "+std::to_wstring(row.slot+1)+L"    /    "+BgeObjectShapeName(row.shape);
    r.left=chip.right+pad;
    DrawTextW(dc,text.c_str(),-1,&r,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
    if(d.itemState&ODS_FOCUS) DrawFocusRect(dc,&d.rcItem);
    RestoreDC(dc,saved);
}
static INT_PTR CALLBACK Dialog(HWND h,UINT msg,WPARAM w,LPARAM l) {
    const int id=LOWORD(w),event=HIWORD(w);
    if(msg==WM_INITDIALOG) {
        window=h;
        RECT item{0,0,0,13};
        MapDialogRect(h,&item);
        SendDlgItemMessageW(h,IDC_DESIGN_SCENE,LB_SETITEMHEIGHT,0,item.bottom);
        SendDlgItemMessageW(h,IDC_DESIGN_OBJECT,WM_SETFONT,reinterpret_cast<WPARAM>(PanelStyle::theme().strong),FALSE);
        for(auto choice:{L"Editor only",L"Off",L"Play - direction and speed",L"Play - direction only"})
            SendDlgItemMessageW(h,IDC_DESIGN_ARROW,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(choice));
        for(int i=0;i<6;++i) SendDlgItemMessageW(h,IDC_DESIGN_X+i,EM_SETLIMITTEXT,28,0);
        Refresh(true);
        SetTimer(h,1,200,nullptr);
        return TRUE;
    }
    if(msg==WM_DESTROY) {KillTimer(h,1);window=dockParent=nullptr;RequestLayout();return TRUE;}
    if(msg==WM_DRAWITEM && w==IDC_DESIGN_SCENE) {
        DrawObject(*reinterpret_cast<DRAWITEMSTRUCT*>(l));
        return TRUE;
    }
    if(msg==WM_DRAWITEM && w==IDC_DESIGN_SWATCH) {
        auto& d=*reinterpret_cast<DRAWITEMSTRUCT*>(l);
        SetDCBrushColor(d.hDC,swatch);
        FillRect(d.hDC,&d.rcItem,(HBRUSH)GetStockObject(DC_BRUSH));
        return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && id==IDCANCEL)) {
        if(dirty) {closing=true;Changed();}
        else DestroyWindow(h);
        return TRUE;
    }
    if(msg==WM_TIMER) {
        if(!MenuFeatures::allows("designer.open",true)) DestroyWindow(h);
        else Refresh();
        return TRUE;
    }
    if(msg!=WM_COMMAND)
        return PanelStyle::dialogMessage(h,msg,w,l,IDC_DESIGN_OBJECT,IDC_DESIGN_STATUS,warning);
    if(syncing) return FALSE;
    if((id>=IDC_DESIGN_X && id<=IDC_DESIGN_RGB && event==EN_CHANGE) ||
       (id==IDC_DESIGN_ARROW && event==CBN_SELCHANGE)) {
        closing=false;
        Changed();
        if(!dirty) Refresh();
        return TRUE;
    }
    if(id==IDC_DESIGN_DETAILS) {
        auto command=GetDlgItem(h,IDC_DESIGN_COMMAND);
        const bool show=!(GetWindowLongPtrW(command,GWL_STYLE)&WS_VISIBLE);
        ShowWindow(GetDlgItem(h,IDC_DESIGN_HINT),show?SW_HIDE:SW_SHOWNA);
        ShowWindow(command,show?SW_SHOWNA:SW_HIDE);
        Label(id,show?L"Hide c&ommand":L"Show c&ommand");
        return TRUE;
    }
    if(id==IDC_DESIGN_REFRESH) {
        if(closing) DestroyWindow(h);
        else Refresh(true);
        return TRUE;
    }
    if(!MenuFeatures::allows("designer.open",true)) return TRUE;
    Result result;
    if(id==IDC_DESIGN_SCENE && event==LBN_SELCHANGE) {
        auto i=SendDlgItemMessageW(h,id,LB_GETCURSEL,0,0);
        if(i<0 || size_t(i)>=shown.rows.size() || dirty) return TRUE;
        result=BgeRoleNodes().Dispatch("designer","select",{shown.rows[i].key()});
    } else if(id==IDOK && dirty) {
        if(!IsWindowEnabled(GetDlgItem(h,IDOK))) return TRUE;
        result=BgeRoleNodes().Dispatch("designer","set",draft);
    } else if(event==BN_CLICKED && !dirty && (id==IDC_DESIGN_ADD || id==IDC_DESIGN_RUN || id==IDC_DESIGN_STEP)) {
        auto cmd=id==IDC_DESIGN_ADD?L"scene.add":id==IDC_DESIGN_STEP?L"scene.step":shown.playing?L"scene.stop":L"scene.play";
        std::wstring status;
        bool ok=ExecuteCommandText(L"menu run "+std::wstring(cmd),status);
        result={ok,Narrow(status)};
    } else return FALSE;
    if(result.ok) Refresh(true);
    Status(WidenUtf8(result.message),!result.ok);
    return TRUE;
}

bool Route(MSG& msg) {
    return window && (msg.hwnd==window || IsChild(window,msg.hwnd)) && IsDialogMessageW(window,&msg);
}

void Register(const BgeNodeMenu::Node& root) {
    auto owner=BgeNodeMenu::Group(root,"Designer");
    auto& nodes=BgeRoleNodes();
    nodes.RegisterId("designer",owner);
    auto bind=[&](const char* id,OpNode::Action action) {
        owner->BindAction(id,[action](OpNode& node,const Args& args)->Result{
            if(!MenuFeatures::allows("designer.open",true)) return {false,"Designer disabled"};
            return action(node,args);
        });
    };
    bind("inspect",Inspect);
    bind("select",Select);
    bind("set",Apply);
    bind("describe",[](OpNode&,const Args&)->Result{
        return {true,R"({"commands":["inspect","select <id>","set <id> <rev> field=value ..."],"fields":{"x":"px","y":"px","radius":[8,160],"vx":"px/s","vy":"px/s","rgb":"RRGGBB","arrow":["off","editor","steer","play"]},"menu":["scene.add","scene.play","scene.stop","scene.step","designer.open"]})"};
    });
    BgeNodeMenu::Add(nodes,owner,{"designer.open","View","Scene and Inspector..."},[]()->Result{
        if(!window && !CreateDialogParamW(hInst,MAKEINTRESOURCEW(IDD_DESIGNER),g_hWnd,Dialog,0))
            return {false,"Could not open Designer"};
        ShowWindow(window,SW_SHOWNORMAL);
        RequestLayout();
        if(!dockParent) SetForegroundWindow(window);
        return {true,"Scene and Inspector"};
    });
}
}
