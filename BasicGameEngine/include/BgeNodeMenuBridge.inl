// defines: bge.ui.menu.editor.controller
// Included in ActiveMenu. Copy labels and opaque tickets to the controller.
// Commands, object identities and callbacks stay on the worker window thread.
constexpr UINT queryMenu = WM_APP + 84;
constexpr ULONG_PTR menuResponse = 0xB6E00003;
struct WireItem {
    unsigned ticket, enabled, checked;
    char id[96], group[80], label[160];
};
static std::map<unsigned,Item> published;
static HWND expecting = nullptr;
static std::vector<Item> received;
static constexpr size_t maxActions = lastId - firstId + 1;

bool Publish(HWND controller) {
    if (!bar || !CurrentProcessOwnsGameLoop() || !controller || !g_sharedData) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(controller,&pid);
    if (!pid || !EnsureCoordMutex()) return false;
    {
        CoordLock guard(g_coordMutex, 10);
        if (!guard.locked() || pid != g_sharedData->controllerPid) return false;
    }
    Refresh();
    const auto list = Snapshot(BgeRoleNodes(),root);
    static unsigned serial = 0;
    std::vector<WireItem> wire;
    published.clear();
    for (const auto& item : list) {
        if (item.id.rfind("features.",0)==0 || item.id.rfind("project.",0)==0 || item.id=="physics.footfall") continue; // Modal editors belong to the local window.
        if (wire.size() == maxActions) break;
        WireItem row{};
        if (item.id.size() >= sizeof(row.id) || item.group.size() >= sizeof(row.group) ||
            item.label.size() >= sizeof(row.label)) continue;
        std::copy(item.id.begin(),item.id.end(),row.id);
        std::copy(item.group.begin(),item.group.end(),row.group);
        std::copy(item.label.begin(),item.label.end(),row.label);
        row.ticket = ++serial;
        row.enabled = item.enabled;
        row.checked = item.checked;
        published.emplace(row.ticket,item);
        wire.push_back(row);
    }
    if (wire.empty()) return false;
    COPYDATASTRUCT data{menuResponse,static_cast<DWORD>(wire.size()*sizeof(WireItem)),wire.data()};
    DWORD_PTR result = 0;
    return SendMessageTimeoutW(controller,WM_COPYDATA,reinterpret_cast<WPARAM>(g_hWnd),
        reinterpret_cast<LPARAM>(&data),SMTO_ABORTIFHUNG,150,&result) && result;
}

bool Receive(HWND worker,const COPYDATASTRUCT& data) {
    if (!g_isController || !expecting || worker != expecting || !data.lpData || !data.cbData ||
        data.cbData % sizeof(WireItem) || data.cbData > sizeof(WireItem)*maxActions) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(worker,&pid);
    if (!pid) return false;
    std::vector<Item> batch;
    const auto* rows = static_cast<const WireItem*>(data.lpData);
    for (size_t i=0; i<data.cbData/sizeof(WireItem); ++i) {
        const auto& row = rows[i];
        if (row.id[sizeof(row.id)-1] || row.group[sizeof(row.group)-1] || row.label[sizeof(row.label)-1])
            return false;
        batch.push_back({"remote."+std::string(row.id), row.group, row.label, row.enabled!=0,
            row.checked!=0,true,std::to_string(pid)+" "+std::to_string(row.ticket)});
    }
    received.swap(batch);
    return true;
}

void AppendWorker(std::vector<Item>& list) {
    if (!g_isController || expecting) return;
    const auto worker = Worker(L"bge.game-loop");
    if (!worker.running || !worker.window || worker.heartbeatAgeMs >= 5000) return;
    received.clear();
    expecting = worker.window;
    DWORD_PTR result = 0;
    bool ok = SendMessageTimeoutW(worker.window,queryMenu,reinterpret_cast<WPARAM>(g_hWnd),0,
                                  SMTO_ABORTIFHUNG,250,&result) && result;
    expecting = nullptr;
    if (ok) list.insert(list.end(),received.begin(),received.end());
}
