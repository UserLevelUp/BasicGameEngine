// defines: bge.ui.menu.designer.dock
// The controller owns the arrangement. Each worker changes its own window.
// Cross-process requests carry HWNDs and integer coordinates, never pointers.
namespace Dock {
constexpr UINT change = WM_APP+94, arrange = WM_APP+95;
constexpr int home=-1, tile=-2, first=54500, count=BGE_CONTROLLER_ARTIFACT_COUNT;
static HWND host=nullptr;
static HMENU originalMenu=nullptr;
static LONG_PTR originalStyle=0;
static WINDOWPLACEMENT originalPlace{sizeof(WINDOWPLACEMENT)};

bool WorkerChange(HWND owner,bool attach) {
    if (g_isController || g_playerRuntimeMode || !g_sharedData || !owner || !g_coordMutex) return false;
    DWORD pid=0;
    GetWindowThreadProcessId(owner,&pid);
    wchar_t cls[128]{};
    if (!pid || !GetClassNameW(owner,cls,128) || wcscmp(cls,szWindowClass)) return false;
    {
        CoordLock lock(g_coordMutex,20);
        if (!lock.locked() || g_sharedData->controllerPid!=pid) return false;
    }
    if (attach) {
        if (host) return host==owner;
        // Do not let cross-process parenting reset a worker's DPI context.
        if (!AreDpiAwarenessContextsEqual(GetWindowDpiAwarenessContext(owner),
                                          GetWindowDpiAwarenessContext(g_hWnd))) return false;
        if (!GetWindowPlacement(g_hWnd,&originalPlace)) return false;
        originalMenu=GetMenu(g_hWnd);
        originalStyle=GetWindowLongPtrW(g_hWnd,GWL_STYLE);
        ShowWindow(g_hWnd,SW_HIDE);
        SetMenu(g_hWnd,nullptr);
        SetWindowLongPtrW(g_hWnd,GWL_STYLE,WS_CHILD|WS_CLIPSIBLINGS|WS_CLIPCHILDREN);
        SetParent(g_hWnd,owner);
        if (GetParent(g_hWnd)==owner) {
            host=owner;
            SetWindowPos(g_hWnd,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER);
            return true;
        }
        SetWindowLongPtrW(g_hWnd,GWL_STYLE,originalStyle);
        SetMenu(g_hWnd,originalMenu);
        SetWindowPlacement(g_hWnd,&originalPlace);
        return false;
    }
    if (!host || owner!=host) return false;
    ShowWindow(g_hWnd,SW_HIDE);
    SetParent(g_hWnd,nullptr);
    if (GetParent(g_hWnd)==host) return false;
    host=nullptr;
    SetWindowLongPtrW(g_hWnd,GWL_STYLE,originalStyle);
    Designer::panel.Float();
    KinPanel::panel.Float();
    if (KinPanel::panel.window) ShowWindow(KinPanel::panel.window,SW_SHOWNA);
    if (Designer::window) ShowWindow(Designer::window,SW_SHOWNA);
    SetMenu(g_hWnd,originalMenu);
    originalMenu=nullptr;
    if (originalPlace.showCmd!=SW_SHOWMAXIMIZED) originalPlace.showCmd=SW_SHOWNOACTIVATE;
    SetWindowPlacement(g_hWnd,&originalPlace);
    SetWindowPos(g_hWnd,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER);
    DrawMenuBar(g_hWnd);
    return true;
}

struct Pane { HWND window{}; DWORD pid{}; };
static std::array<Pane,count> panes;
static std::array<HWND,count+3> tabs{};
static std::vector<HWND> dashboard;
static int active=home;
static bool changing=false;
bool Live(int i) {
    if (i<0 || i>=count || !panes[i].window) return false;
    DWORD pid=0;
    GetWindowThreadProcessId(panes[i].window,&pid);
    return pid && pid==panes[i].pid && GetParent(panes[i].window)==g_hWnd;
}
int Count() {
    int n=0;
    for(int i=0;i<count;++i) n+=Live(i);
    return n;
}
void Init() {
    // Snapshot just the dashboard, never the status bar or a foreign HWND.
    for(HWND c=GetWindow(g_hWnd,GW_CHILD);c;c=GetWindow(c,GW_HWNDNEXT))
        if (c!=statusBarMgr.GetHandle() && (GetWindowLongPtrW(c,GWL_STYLE)&WS_VISIBLE)) dashboard.push_back(c);
    for(int i=0;i<count+3;++i) {
        auto name=i==0?L"Controller":i<=count?kControllerArtifacts[i-1].displayName:i==count+1?L"Tile":L"Undock all";
        tabs[i]=CreateControl(g_hWnd,L"BUTTON",name,BS_PUSHLIKE|BS_CHECKBOX|WS_TABSTOP,first+i,0,0,0,0);
        ShowWindow(tabs[i],SW_HIDE);
    }
}
void Layout(int show) {
    if (!g_isController || !tabs[0]) return;
    const int n=Count();
    if (n==0 || (show>=0 && !Live(show))) show=home;
    if (active!=show) {
        for (auto w:dashboard) ShowWindow(w,show==home?SW_SHOWNA:SW_HIDE);
        active=show;
    }
    RECT rc{},bar{};
    GetClientRect(g_hWnd,&rc);
    GetWindowRect(statusBarMgr.GetHandle(),&bar);
    const int width=rc.right, line=MulDiv(34,GetDpiForWindow(g_hWnd),96);
    const int h=(std::max)(1,int(rc.bottom-bar.bottom+bar.top)-line);
    int k=0;
    for(int i=0;i<count+3;++i) {
        auto button=tabs[i];
        if (!n || (i>0 && i<=count && !Live(i-1))) {ShowWindow(button,SW_HIDE);continue;}
        const int x=k*width/(n+3), right=(++k)*width/(n+3);
        SendMessageW(button,BM_SETCHECK,((i<=count && i==active+1)||(i==count+1 && active==tile))?BST_CHECKED:BST_UNCHECKED,0);
        SetWindowPos(button,HWND_TOP,x+1,h+2,(std::max)(1,right-x-2),line-4,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    }
    int cols=active!=tile?1:n>4?3:n>1?2:1, rows=active==tile?(n+cols-1)/cols:1;
    int j=0;
    for(int i=0;i<count;++i) if(Live(i)) {
        auto w=panes[i].window;
        if (active!=tile && active!=i) {PostMessageW(w,arrange,0,0);continue;}
        int col=j%cols,row=j/cols;
        int span=active==tile && row==rows-1?n-row*cols:cols;
        int x=col*width/span,y=row*h/rows;
        PostMessageW(w,arrange,MAKELONG(x,y),MAKELONG((col+1)*width/span-x,(row+1)*h/rows-y));
        ++j;
    }
    if(active==home) Workspace::layout();
    InvalidateRect(g_hWnd,nullptr,FALSE);
}
void Prune() {
    if (!g_isController || changing) return;
    bool refresh=false;
    for(int i=0;i<count;++i) if (panes[i].window && !Live(i)) {
        panes[i]={}; refresh=true;
    }
    if (refresh) Layout(active);
}
bool Focus(int i,bool show) {
    if (!Live(i)) return false;
    if (show) {
        SelectControllerArtifact(i,false);
        Layout(i);
    } else if (active==i || active==tile) Layout(home);
    return true;
}
bool Transfer(int i,WorkerSnapshot worker,bool attach) {
    if (changing || !worker.window || !worker.pid || !worker.running) return false;
    DWORD pid=0;
    GetWindowThreadProcessId(worker.window,&pid);
    if (pid!=worker.pid || (!attach && (!Live(i) || panes[i].window!=worker.window))) return false;
    changing=true;
    DWORD_PTR ok=0;
    bool delivered=SendMessageTimeoutW(worker.window,change,reinterpret_cast<WPARAM>(g_hWnd),attach,
                                       SMTO_ABORTIFHUNG|SMTO_ERRORONEXIT,1000,&ok)!=0;
    changing=false;
    if (!delivered || !ok) return false;
    panes[i]=attach?Pane{worker.window,worker.pid}:Pane{};
    AddRevealedWorkerRole(kControllerArtifacts[i].role);
    return true;
}
void Release() {
    for(int i=0;i<count;++i) if (Live(i)) Transfer(i,GetWorkerSnapshot(kControllerArtifacts[i].role),false);
    Layout(home);
}
void Register(const BgeNodeMenu::Node& owner) {
    using namespace BgeNodeMenu;
    auto add=[&](std::string id,std::string group,std::string label,auto fn,Describe describe) {
        Add(BgeRoleNodes(),owner,{"dock."+id,group,label},fn,describe);
    };
    auto any=[](Item& i){i.visible=Count()>0;};
    add("home","Window","Controller workspace",[]()->OpNode::Result{
        Layout(home);return {true,"Controller workspace"};
    },any);
    add("all","Window","Dock running panels",[]()->OpNode::Result{
        int failed=0;
        for(int i=0;i<count;++i) {
            auto worker=GetWorkerSnapshot(kControllerArtifacts[i].role);
            if(worker.running && !Live(i) && !Transfer(i,worker,true)) ++failed;
        }
        Layout(tile);
        return {Count()>0 && !failed, std::to_string(Count())+" docked, "+std::to_string(failed)+" unavailable"};
    },{});
    add("tile","Window","Tile panels",[]()->OpNode::Result{
        Layout(tile);return {true,"Tiled "+std::to_string(Count())+" panels"};
    },any);
    add("detach-all","Window","Undock all panels",[]()->OpNode::Result{
        Release();return {Count()==0,Count()?"Some workers are unavailable":"Panels undocked"};
    },any);
    for(int i=0;i<count;++i) {
        auto role=Narrow(kControllerArtifacts[i].role),label=Narrow(kControllerArtifacts[i].displayName);
        for (bool attach:{true,false}) {
            add((attach?"attach.":"detach.")+role,label,attach?"Dock":"Undock",[i,attach,label]()->OpNode::Result{
                auto w=ActiveMenu::Worker(kControllerArtifacts[i].role);
                if(!Transfer(i,w,attach)) return {false,label+" did not change windows"};
                if(attach) Focus(i,true); else Layout(active);
                return {true,label+(attach?" docked":" undocked")};
            },[i,attach](Item& item){
                auto w=ActiveMenu::Worker(kControllerArtifacts[i].role);
                item.target=std::to_string(w.pid);
                item.visible=w.running && w.window && w.heartbeatAgeMs<5000 && Live(i)!=attach;
            });
        }
        add("focus."+role,label,"Show panel",[i,label]()->OpNode::Result{
            return {Focus(i,true),label};
        },[i](Item& item){item.visible=Live(i); item.target=std::to_string(panes[i].pid);});
    }
}
bool Button(int id) {
    int i=id-first;
    if(!g_isController || i<0 || i>=count+3) return false;
    auto cmd=i==0?L"home":i<=count?L"focus."+std::wstring(kControllerArtifacts[i-1].role):i==count+1?L"tile":L"detach-all";
    std::wstring status;
    ExecuteControllerCommandText(L"menu run dock."+cmd,status);
    SetCommandStatus(status);
    return true;
}
}
