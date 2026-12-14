// defines: bge.ui.shortcuts.channel
// Separate non-activating window. No keyboard hook or shared key stream.
// A single editor publishes a bounded description of a handled operation.
#include "BgeNodeMenu.h"
namespace DesignKeys {
enum class Mode : DWORD { Off, Overlay, Floating };
struct Notice {
    ULONGLONG tick = 0;
    DWORD sequence = 0;
    DWORD foregroundPid = 0;
    Mode mode = Mode::Off;
    int x = 0, y = 0, width = 0;
    wchar_t keys[32]{}, action[80]{}, context[84]{};
};
struct Data {
    DWORD version = 1, bytes = sizeof(Data);
    LONG active = 0;
    Notice slots[2]{};
};
static_assert(std::is_trivially_copyable_v<Data>);
struct Channel {
    HANDLE guard = nullptr, mapping = nullptr, closing = nullptr;
    Data* data = nullptr;
    ~Channel() {
        if (data)
            UnmapViewOfFile(data);
        if (mapping)
            CloseHandle(mapping);
        if (guard)
            CloseHandle(guard);
        if (closing)
            CloseHandle(closing);
    }
    bool Open(DWORD owner, bool create) {
        if (data)
            return true;
        const auto name = L"Local\\BGE.DesignKeys.v1." + g_sessionCliName + L"." + std::to_wstring(owner);
        auto mutexName = name + L".Lock";
        auto closingName = name + L".Closing";
        if (!closing)
            closing = create ? CreateEventW(nullptr, TRUE, FALSE, closingName.c_str())
                             : OpenEventW(EVENT_MODIFY_STATE, FALSE, closingName.c_str());
        if (!closing)
            return false;
        if (!guard)
            guard = create ? CreateMutexW(nullptr, FALSE, mutexName.c_str())
                           : OpenMutexW(SYNCHRONIZE | MUTEX_MODIFY_STATE, FALSE, mutexName.c_str());
        CoordLock lock(guard, create ? 0 : 200);
        if (!lock.locked())
            return false;
        mapping = create ? CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Data),
                                              name.c_str())
                         : OpenFileMappingW(FILE_MAP_READ, FALSE, name.c_str());
        if (!mapping)
            return false;
        bool fresh = create && GetLastError() != ERROR_ALREADY_EXISTS;
        data =
            static_cast<Data*>(MapViewOfFile(mapping, create ? FILE_MAP_WRITE : FILE_MAP_READ, 0, 0, sizeof(Data)));
        if (!data) {
            CloseHandle(mapping);
            mapping = nullptr;
            return false;
        }
        if (fresh)
            *data = Data{};
        return Valid();
    }
    bool Valid() const {
        return data && data->version == 1 && data->bytes == sizeof(Data) &&
               (data->active == 0 || data->active == 1);
    }
    bool Publish(const Notice& n) {
        CoordLock lock(guard, 0);
        if (!lock.locked() || !Valid())
            return false;
        const LONG next = 1 - data->active;
        data->slots[next] = n;
        InterlockedExchange(&data->active, next);
        return true;
    }
    bool Read(Notice& n) {
        CoordLock lock(guard, 0);
        if (!lock.locked() || !Valid())
            return false;
        auto& src = data->slots[data->active];
        if (src.keys[31] || src.action[79] || src.context[83] || src.mode > Mode::Floating)
            return false;
        n = src;
        return true;
    }
};
static Channel channel;
static HANDLE parent = nullptr;
static Notice displayed;
static constexpr wchar_t windowClass[] = L"BgeDesignKeys";
static void Paint(HWND window) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(window, &ps);
    RECT rc{};
    GetClientRect(window, &rc);
    auto fill = [&](RECT r, COLORREF color) {
        SetDCBrushColor(dc, color);
        FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
    };
    fill(rc, RGB(22, 31, 43));
    int w = rc.right, h = rc.bottom, chip = (std::min)(106, w / 3);
    fill({10, 11, chip, h - 11}, RGB(50, 75, 97));
    SetBkMode(dc, TRANSPARENT);
    auto text = [&](RECT r, const wchar_t* s, int height, COLORREF color, UINT align) {
        auto font = CreateFontW(-height, 0, 0, 0, height > 14 ? FW_SEMIBOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        auto old = SelectObject(dc, font);
        SetTextColor(dc, color);
        DrawTextW(dc, s, -1, &r, DT_NOPREFIX | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | align);
        SelectObject(dc, old);
        DeleteObject(font);
    };
    text({11, 0, chip, h}, displayed.keys, 17, RGB(144, 242, 227), DT_CENTER);
    text({chip + 12, 5, w - 8, h / 2 + 4}, displayed.action, 17, RGB(246, 248, 253), DT_LEFT);
    text({chip + 12, h / 2 - 2, w - 8, h - 4}, displayed.context, 14, RGB(185, 210, 232), DT_LEFT);
    EndPaint(window, &ps);
}
static LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_PAINT) {
        Paint(h);
        return 0;
    }
    if (msg == WM_ERASEBKGND)
        return 1;
    if (msg == WM_MOUSEACTIVATE)
        return MA_NOACTIVATE;
    if (msg == WM_DESTROY) {
        SetEvent(channel.closing);
        PostQuitMessage(0);
        return 0;
    }
    if (msg != WM_TIMER)
        return DefWindowProcW(h, msg, w, l);
    if (WaitForSingleObject(parent, 0) != WAIT_TIMEOUT) {
        DestroyWindow(h);
        return 0;
    }
    Notice n;
    if (!channel.Read(n))
        return 0;
    if (n.mode == Mode::Off) {
        if (IsWindowVisible(h))
            ShowWindow(h, SW_HIDE);
        return 0;
    }
    bool floating = n.mode == Mode::Floating;
    bool changed = n.mode != displayed.mode;
    bool fresh = changed || n.sequence != displayed.sequence;
    if (fresh) {
        displayed = n;
        auto title = L"BGE Design Keys  |  " + std::wstring(n.keys) + L"  |  " + n.action;
        SetWindowTextW(h, title.c_str());
        InvalidateRect(h, nullptr, FALSE);
    }
    DWORD front = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &front);
    bool show = n.tick && (floating || (front == n.foregroundPid && GetTickCount64() - n.tick < 2100));
    if (changed) {
        SetWindowLongPtrW(h, GWL_STYLE, WS_POPUP | (floating ? WS_CAPTION | WS_SYSMENU : 0));
        SetWindowLongPtrW(h, GWL_EXSTYLE,
                          WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | (floating ? 0 : WS_EX_LAYERED | WS_EX_TRANSPARENT));
        if (!floating)
            SetLayeredWindowAttributes(h, 0, 244, LWA_ALPHA);
    }
    if (!show) {
        if (IsWindowVisible(h))
            ShowWindow(h, SW_HIDE);
        return 0;
    }
    const bool pin = !floating || front == n.foregroundPid;
    HWND order = pin ? HWND_TOPMOST : HWND_NOTOPMOST;
    if (changed || !IsWindowVisible(h) || (!floating && fresh)) {
        RECT r{0, 0, std::clamp(n.width, 220, 400), 68};
        AdjustWindowRectEx(&r, DWORD(GetWindowLongPtrW(h, GWL_STYLE)), FALSE,
                           DWORD(GetWindowLongPtrW(h, GWL_EXSTYLE)));
        SetWindowPos(h, order, n.x, n.y, r.right - r.left, r.bottom - r.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW | SWP_NOACTIVATE);
    } else if (pin != ((GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0)) {
        SetWindowPos(h, order, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    return 0;
}
int Run(DWORD pid) {
    parent = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!parent || !channel.Open(pid, false))
        return 2;
    WNDCLASSW wc{};
    wc.lpfnWndProc = Proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = windowClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassW(&wc))
        return 3;
    HWND h = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, windowClass, L"BGE Design Keys", WS_POPUP, 0, 0,
                             0, 0, nullptr, nullptr, wc.hInstance, nullptr);
    if (!h || !SetTimer(h, 1, 40, nullptr))
        return 4;
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CloseHandle(parent);
    return 0;
}

// defines: bge.ui.shortcuts.actions
// consumer: bge.ui.shortcuts.channel
// Only the editor's UI thread dispatches these named actions. Never forward
// a WM_CHAR value, edit-control content, file path or command argument.
static Mode mode = Mode::Overlay;
static HANDLE child = nullptr;
static Notice pending;
static bool retry = false;
static bool Alive() {
    if (!child)
        return false;
    if (WaitForSingleObject(child, 0) == WAIT_TIMEOUT && WaitForSingleObject(channel.closing, 0) == WAIT_TIMEOUT)
        return true;
    CloseHandle(child);
    child = nullptr;
    return false;
}
static bool Allowed() {
    if (!CurrentProcessOwnsGameLoop() || g_playerRuntimeMode)
        return false;
    std::lock_guard<std::mutex> lock(ballConfigMutex);
    return !GameplayOwnsInputLocked() ||
           (g_activeGameModule == BgeActiveGameModule::Inti && g_studioVisible && g_authorSessionActive);
}
static bool Start() {
    if (Alive())
        return true;
    auto exe = ExePath();
    auto cmd = QuoteArg(exe) + L" --shortcut-panel " + std::to_wstring(g_currentPid);
    if (g_studioRequested)
        cmd += L" --studio";
    if (!g_sessionCliName.empty())
        cmd += L" --session " + QuoteArg(g_sessionCliName);
    PROCESS_INFORMATION pi{};
    STARTUPINFOW startup{sizeof(startup)};
    ResetEvent(channel.closing);
    // Do not hold the project directory open while the worker is shutting down.
    const auto dir = std::filesystem::path(exe).parent_path();
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &startup, &pi))
        return false;
    CloseHandle(pi.hThread);
    child = pi.hProcess;
    LogRendererMessage("[bge.ui.shortcuts] helper=" + std::to_string(pi.dwProcessId));
    return true;
}
static bool Put(Notice notice) {
    notice.sequence = pending.sequence + 1;
    pending = notice;
    retry = !channel.Publish(pending);
    return !retry;
}
bool Flash(const std::wstring& keys, const std::wstring& action, const std::wstring& context, HWND target) {
    if (mode == Mode::Off || !Allowed() || !channel.Open(g_currentPid, true))
        return false;
    if (child && !Alive()) {
        mode = Mode::Off;
        return false;
    }
    if (!target)
        target = g_hWnd;
    RECT r{};
    GetClientRect(target, &r);
    POINT p{10, (std::max)(10L, r.bottom - 110)};
    ClientToScreen(target, &p);
    Notice n{};
    n.x = p.x;
    n.y = p.y;
    n.width = r.right - 20;
    n.mode = mode;
    GetWindowThreadProcessId(GetAncestor(target, GA_ROOT), &n.foregroundPid);
    n.tick = GetTickCount64();
    auto copy = [](auto& dest, const std::wstring& src) {
        std::copy_n(src.data(), (std::min)(src.size(), std::size(dest) - 1), dest);
    };
    copy(n.keys, keys);
    copy(n.action, action);
    copy(n.context, context);
    Put(n);
    return Start();
}
void Tick() {
    if (!child)
        return;
    if (!Alive()) {
        mode = Mode::Off;
        return;
    }
    if (mode != Mode::Off && !Allowed()) {
        if (pending.tick) {
            Notice n{};
            n.mode = mode;
            Put(n);
        }
    }
    if (retry)
        retry = !channel.Publish(pending);
}
static OpNode::Result SetMode(Mode value) {
    if (value == Mode::Off) {
        mode = value;
        if (child)
            Put({});
        return {true, "Design keys hidden"};
    }
    if (!Allowed())
        return {false, "Return to design mode first"};
    Alive(); // Explicit show can reopen a window closed since the last controller tick.
    mode = value;
    bool ok = Flash(L"Design", value == Mode::Overlay ? L"Shortcut overlay" : L"Shortcut window",
                    L"F9   Change key display", g_hWnd);
    return {ok, ok ? "Design keys enabled" : "Could not start shortcut window"};
}
void Cycle() {
    if (Allowed())
        SetMode(mode == Mode::Overlay ? Mode::Floating : mode == Mode::Floating ? Mode::Off : Mode::Overlay);
}
void Register(const BgeNodeMenu::Node& root) {
    auto owner = BgeNodeMenu::Group(root, "Design keys");
    auto bind = [&](const char* id, const char* label, Mode value) {
        BgeNodeMenu::Add(
            BgeRoleNodes(), owner, {id, "View", label}, [value] { return SetMode(value); },
            [value](BgeNodeMenu::Item& i) {
                i.checked = value == mode;
                i.enabled = value == Mode::Off || Allowed();
            });
    };
    bind("shortcuts.overlay", "Shortcut overlay", Mode::Overlay);
    bind("shortcuts.float", "Float shortcut window", Mode::Floating);
    bind("shortcuts.off", "Hide shortcuts", Mode::Off);
}
} // namespace DesignKeys
