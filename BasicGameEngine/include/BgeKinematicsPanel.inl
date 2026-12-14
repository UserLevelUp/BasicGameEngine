// defines: bge.studio.kinematics.workspace
// consumer: bge.studio.kinematics.owner
// consumer: bge.ui.menu.designer.dock
// consumer: bge.ui.shortcuts.actions
#include "../KinematicsIds.h"
#include <commctrl.h>
#pragma comment(lib, "comctl32.lib")
namespace KinPanel {
using namespace bge::kinematics;
using KinHost::Args;
using KinHost::Result;
static Designer::SidePanel panel;
static HWND& window = panel.window;
static Camera camera;
static KinHost::Snapshot shown;
static bool detail = false, syncing = false, draft = false;
static int page = 0;
bool Enabled() {
    return MenuFeatures::allows("kinematics.open");
}
static HWND Control(int id) {
    return GetDlgItem(window, id);
}
static void Label(int id, const std::wstring& text) {
    SetDlgItemTextW(window, id, text.c_str());
}
static std::wstring Fixed(double n, int precision = 1) {
    std::wostringstream s;
    s << std::fixed << std::setprecision(precision) << n;
    return s.str();
}
static const wchar_t* views[] = {L"Orbit", L"Side", L"Front", L"Top"};
static const char* names[] = {"orbit", "side", "front", "top"};
struct Gesture {
    enum Kind { Idle, Turn, Move } kind = Idle;
    Vec start, anchor, target;
    double yaw = 0, pitch = 0;
    KinHost::Version revision = 0;
};
static Gesture drag;
static void StopGesture() {
    drag.kind = Gesture::Idle;
    if (GetCapture() == Control(IDC_KIN_VIEW))
        ReleaseCapture();
}
static void Guide() {
    if (draft) {
        Label(IDC_KIN_HINT, L"Apply your changes or use Reset pose to restore the recording.");
        return;
    }
    if (shown.clip.playing) {
        Label(IDC_KIN_HINT, L"Playing at 1/6 speed. F6 pauses. F7 steps. F9 changes the key display.");
        return;
    }
    const wchar_t* plane[] = {L"Drag the ankle in view space. Drag the background to orbit.",
                              L"Drag the ankle in X and Y. Depth stays fixed.",
                              L"Drag the ankle in Z and Y. X stays fixed.",
                              L"Drag the ankle in X and Z. Height stays fixed."};
    Label(IDC_KIN_HINT, plane[int(camera.view)]);
}

static void Draw(HDC dc, int w, int h) {
    const COLORREF ink = RGB(21, 29, 41), grid = RGB(49, 63, 79), label = RGB(207, 224, 241);
    const COLORREF blue = RGB(114, 185, 247), mint = RGB(90, 229, 189), gold = RGB(255, 185, 85);
    auto brush = [&](COLORREF color) {
        SetDCBrushColor(dc, color);
        return (HBRUSH)GetStockObject(DC_BRUSH);
    };
    RECT r{0, 0, w, h};
    FillRect(dc, &r, brush(ink));
    if (!shown.frame)
        return;
    auto& f = *shown.frame;
    camera.fit(w, h, detail);
    if (detail)
        camera.center = f.leg.ankle + Vec{58, 0, 0};
    auto screen = [&](Vec point) {
        auto p = camera.project(point);
        return POINT{LONG(std::lround(p.x + w * .5)), LONG(std::lround(p.y + h * .5))};
    };
    auto line = [&](Vec a, Vec b, COLORREF color, int width = 1) {
        auto pen = CreatePen(PS_SOLID, width, color);
        auto old = SelectObject(dc, pen);
        auto p = screen(a), q = screen(b);
        MoveToEx(dc, p.x, p.y, nullptr);
        LineTo(dc, q.x, q.y);
        SelectObject(dc, old);
        DeleteObject(pen);
    };
    auto dotAt = [&](Vec a, int size, COLORREF color) {
        auto p = screen(a);
        auto old = SelectObject(dc, brush(color));
        Ellipse(dc, p.x - size, p.y - size, p.x + size + 1, p.y + size + 1);
        SelectObject(dc, old);
    };
    auto text = [&](int x, int y, const std::wstring& value, COLORREF color) {
        SetTextColor(dc, color);
        TextOutW(dc, x, y, value.c_str(), int(value.size()));
    };
    SetBkMode(dc, TRANSPARENT);
    auto oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
    auto oldFont = SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(window, WM_GETFONT, 0, 0)));
    for (int i = 0; i < 2; ++i) {
        double x = -128. + 256 * i;
        POINT floor[] = {screen({x, 0, -128}), screen({x + 256, 0, -128}), screen({x + 256, 0, 128}),
                         screen({x, 0, 128})};
        auto old = SelectObject(dc, brush(i ? RGB(31, 82, 80) : RGB(53, 68, 87)));
        Polygon(dc, floor, 4);
        SelectObject(dc, old);
    }
    for (int i = -2; i <= 2; ++i)
        line({-128, 0, i * 64.}, {384, 0, i * 64.}, grid);
    for (int i = -2; i <= 6; ++i)
        line({i * 64., 0, -128}, {i * 64., 0, 128}, grid);
    line({-128, 0, 0}, {128, 0, 0}, blue, 2);
    line({128, 0, 0}, {384, 0, 0}, mint, 2);
    const auto& leg = f.leg;
    const auto& sample = f.contact.sample;
    line(leg.hip, leg.knee, blue, 7);
    line(leg.knee, leg.ankle, RGB(144, 202, 252), 5);
    for (auto p : {leg.hip, leg.knee}) {
        dotAt(p, 8, blue);
        dotAt(p, 4, ink);
    }
    for (int i = 0; i < 8; ++i) {
        auto p = leg.pads[i];
        if (i == 0 || i == 2)
            line(leg.ankle, p, label, 2);
        if (i)
            line(leg.pads[i - 1], p, label, 2);
    }
    const int radius = std::clamp(int(camera.scale * 9), 4, 13);
    for (int i = 0; i < 8; ++i) {
        auto p = leg.pads[i];
        const int load = int(175 * std::clamp(sample.depth[i] / 8., 0., 1.));
        if (load)
            dotAt(p, radius + 2, ink);
        dotAt(p, radius, load ? RGB(255, 225 - load, 65) : mint);
        for (auto& pad : sample.pads[i])
            if (pad.depth > 0)
                line(pad.point, pad.point + pad.normal * 36, gold, 2);
    }
    if (sample.weight > 0)
        dotAt(sample.center, 4, gold);
    dotAt(leg.ankle, 11, ink);
    dotAt(leg.ankle, 9, gold);
    dotAt(leg.ankle, 5, ink);
    if (drag.kind == Gesture::Move || leg.limited) {
        auto target = drag.kind == Gesture::Move ? drag.target : leg.target;
        line(leg.ankle, target, gold, 2);
        dotAt(target, 6, gold);
    }
    text(10, 8, std::wstring(views[int(camera.view)]) + L"   /   " + (detail ? L"Foot" : L"Leg"), label);
    text(10, h - 26, L"Stone", blue);
    text(w - 64, h - 26, L"Switch", mint);
    SelectObject(dc, oldFont);
    SelectObject(dc, oldPen);
}
static void DrawBuffered(const DRAWITEMSTRUCT& item) {
    int w = item.rcItem.right, h = item.rcItem.bottom;
    HDC dc = CreateCompatibleDC(item.hDC);
    HBITMAP bitmap = CreateCompatibleBitmap(item.hDC, w, h);
    if (dc && bitmap) {
        auto old = SelectObject(dc, bitmap);
        Draw(dc, w, h);
        BitBlt(item.hDC, 0, 0, w, h, dc, 0, 0, SRCCOPY);
        SelectObject(dc, old);
    }
    if (bitmap)
        DeleteObject(bitmap);
    if (dc)
        DeleteDC(dc);
}

static void Fields() {
    if (!shown.frame || draft)
        return;
    syncing = true;
    const bool fk = SendMessageW(Control(IDC_KIN_MODE), CB_GETCURSEL, 0, 0) == 1;
    auto& leg = shown.frame->leg;
    auto v = fk ? leg.angles : leg.target;
    Label(IDC_KIN_LABEL, fk ? L"Hip, knee, tilt (degrees)" : L"Ankle X, Y, Z (mm)");
    for (int i = 0; i < 3; ++i)
        Label(IDC_KIN_A + i, Fixed(v[i], 2));
    syncing = false;
}
static void EnableEditor() {
    bool edit = shown.frame && !shown.clip.playing;
    for (int id : {IDC_KIN_A, IDC_KIN_B, IDC_KIN_C, IDC_KIN_RESET})
        EnableWindow(Control(id), edit);
    EnableWindow(Control(IDC_KIN_MODE), edit && !draft);
    EnableWindow(Control(IDOK), edit && draft);
    for (int id : {IDC_KIN_PLAY, IDC_KIN_STEP})
        EnableWindow(Control(id), !draft);
    EnableWindow(Control(IDC_KIN_EDGE), !draft && shown.route.total > 1);
    EnableWindow(Control(IDC_KIN_PREV), !draft && page > 0);
    EnableWindow(Control(IDC_KIN_NEXT), !draft && page + 10 < frames);
    for (int j = 0; j < 10; ++j)
        EnableWindow(Control(IDC_KIN_FIRST + j), !draft && page + j < frames);
}
static void Refresh(bool force = false) {
    auto next = KinHost::Read();
    if (!force && shown.revision == next.revision)
        return;
    if (draft && next.revision != shown.revision) {
        Label(IDC_KIN_HINT, L"Pose changed. Choose Reload to discard this draft before editing again.");
        EnableWindow(Control(IDOK), FALSE);
        Label(IDC_KIN_RESET, L"Reload");
        return;
    }
    if (drag.kind == Gesture::Move && drag.revision != next.revision)
        StopGesture();
    if (!next.frame && !force)
        return;
    shown = std::move(next);
    int n = shown.clip.frame;
    page = (n / 10) * 10;
    Label(IDC_KIN_ROOT, shown.route.mapped ? L"Path " + std::to_wstring(shown.route.edge + 1) + L" / " +
                                                 std::to_wstring(shown.route.total)
                                           : L"Sample path");
    Label(IDC_KIN_PLAY, shown.clip.playing ? L"&Pause" : L"&Play");
    Label(IDC_KIN_RESET, L"Reset pose");
    for (int i = 0; i < 10; ++i) {
        auto cell = Control(IDC_KIN_FIRST + i);
        auto name = page + i < frames ? std::to_wstring(page + i + 1) : L"";
        if (page + i < frames && shown.clip.poses[page + i].mode != Mode::Recorded)
            name += L"*";
        SetWindowTextW(cell, name.c_str());
        SendMessageW(cell, BM_SETCHECK, n == page + i ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    if (shown.frame) {
        auto& f = *shown.frame;
        auto& sample = f.contact.sample;
        auto& angles = f.leg.angles;
        std::wstring mode = shown.clip.poses[n].mode == Mode::Recorded ? L"Recorded"
                            : shown.clip.poses[n].mode == Mode::FK     ? L"FK"
                                                                       : L"IK";
        Label(IDC_KIN_JOINTS, mode + (f.leg.limited ? L"  /  Target limited" : L"  /  In range") + L"\r\n" +
                                  Fixed(angles.x) + L"    " + Fixed(angles.y) + L"    " + Fixed(angles.z) +
                                  L" deg");
        double slip = 0;
        unsigned ticks = 0;
        for (auto& region : sample.pads)
            for (auto& pad : region) {
                slip = (std::max)(slip, pad.slipSpeed());
                ticks = (std::max)(ticks, pad.ticks);
            }
        std::wstring load = L"Heel " + Fixed(sample.heel) + L"    Toe " + Fixed(sample.plate) + L"\r\n";
        for (unsigned i = 0; i < 8; ++i)
            load += Fixed(sample.depth[i]) + (i % 4 == 3 ? L"\r\n" : L"    ");
        Label(IDC_KIN_LOAD, load + L"Slip " + Fixed(slip, 0) + L" mm/s   " + std::to_wstring(ticks * 16) +
                                L" ms\r\n" + std::to_wstring(sample.supported) + L"/8 pads   " +
                                (f.contact.history.plate.pressed ? L"Switch on" : L"Switch off"));
        Label(IDC_KIN_STATE, L"Walker   /   " + std::to_wstring(n + 1) + L" of " + std::to_wstring(frames) +
                                 L"   /   " + std::to_wstring(n * 16) + L" ms   /   XZ " + Fixed(f.root.x, 0) +
                                 L", " + Fixed(f.root.z, 0) + L" mm");
    }
    Fields();
    EnableEditor();
    Guide();
    InvalidateRect(Control(IDC_KIN_VIEW), nullptr, FALSE);
}
static bool Run(const char* op, Args args) {
    auto r = BgeRoleNodes().Dispatch("kinematics", op, args);
    if (!r.ok)
        Label(IDC_KIN_HINT, WidenUtf8(r.message));
    else {
        draft = false;
        Refresh(true);
    }
    return r.ok;
}
static Args Header(const char* kind) {
    return {shown.id(), std::to_string(shown.revision), kind};
}
static LRESULT CALLBACK Pointer(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    RECT r{};
    GetClientRect(h, &r);
    Vec cursor{GET_X_LPARAM(l) - .5 * r.right, GET_Y_LPARAM(l) - .5 * r.bottom, 0};
    if (msg == WM_LBUTTONDOWN && shown.frame && !draft) {
        auto p = camera.project(shown.frame->leg.ankle);
        bool move = !shown.clip.playing && std::hypot(p.x - cursor.x, p.y - cursor.y) <= 16;
        if (!move && camera.view != View::Orbit)
            return 0;
        const auto ankle = shown.frame->leg.ankle;
        drag = {
            move ? Gesture::Move : Gesture::Turn, cursor, ankle, ankle, camera.yaw, camera.pitch, shown.revision};
        SetCapture(h);
        return 0;
    }
    if ((msg == WM_MOUSEMOVE || msg == WM_LBUTTONUP) && drag.kind != Gesture::Idle) {
        auto delta = cursor - drag.start;
        bool move = drag.kind == Gesture::Move;
        if (move) {
            drag.target = camera.drag(camera.project(drag.anchor) + delta, drag.anchor);
            Label(IDC_KIN_HINT,
                  L"Target (mm)  " + WidenUtf8(KinHost::Triple(drag.target)) + L"   /   Release to apply");
        } else {
            camera.yaw = std::remainder(drag.yaw + delta.x * .5, 360.);
            camera.pitch = std::clamp(drag.pitch + delta.y * .4, -80., 80.);
        }
        if (msg == WM_LBUTTONUP) {
            const auto t = drag.target;
            StopGesture();
            if (move && length(delta) > 1.) {
                auto args = Header("ik");
                for (auto v : {t.x, t.y, t.z})
                    args.push_back(std::to_string(v));
                if (Run("pose", args))
                    DesignKeys::Flash(L"Left drag", L"Move ankle target", L"3D Kinematics", h);
            } else {
                if (!move && length(delta) > 1.)
                    DesignKeys::Flash(L"Left drag", L"Orbit camera", L"3D Kinematics", h);
                Guide();
            }
        }
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    }
    if (msg == WM_CAPTURECHANGED || msg == WM_CANCELMODE) {
        drag.kind = Gesture::Idle;
        Guide();
        InvalidateRect(h, nullptr, FALSE);
    }
    return DefSubclassProc(h, msg, w, l);
}

static Result SetView(const Args& args) {
    if (!window || args.size() != 1)
        return {false, "Use view orbit, side, front or top"};
    for (int i = 0; i < 4; ++i)
        if (args[0] == names[i]) {
            StopGesture();
            camera.view = View(i);
            SendDlgItemMessageW(window, IDC_KIN_CAMERA, CB_SETCURSEL, i, 0);
            Guide();
            InvalidateRect(Control(IDC_KIN_VIEW), nullptr, FALSE);
            return {true, "Camera " + args[0]};
        }
    return {false, "Unknown camera"};
}
static void Pin(bool floating) {
    panel.pinned = floating;
    if (floating)
        panel.Float();
    Designer::RequestLayout();
    Label(IDC_KIN_PANEL, floating ? L"Dock" : L"Float");
    if (!floating)
        Label(IDC_KIN_HINT, L"Automatic docking on. Widen the controller to fit both panels.");
}
static void SyncDockButton() {
    auto button = Control(IDC_KIN_PANEL);
    const bool attached = (GetWindowLongPtrW(g_hWnd, GWL_STYLE) & WS_CHILD) != 0;
    if (attached != bool(GetWindowLongPtrW(button, GWL_STYLE) & WS_VISIBLE))
        ShowWindow(button, attached ? SW_SHOWNA : SW_HIDE);
}
static INT_PTR CALLBACK Dialog(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_INITDIALOG) {
        window = h;
        draft = syncing = false;
        shown = {};
        if (!SetWindowSubclass(Control(IDC_KIN_VIEW), Pointer, 1, 0)) {
            DestroyWindow(h);
            return TRUE;
        }
        for (auto name : views)
            SendDlgItemMessageW(h, IDC_KIN_CAMERA, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name));
        for (auto name : {L"IK  /  Ankle target", L"FK  /  Joint angles"})
            SendDlgItemMessageW(h, IDC_KIN_MODE, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name));
        SendDlgItemMessageW(h, IDC_KIN_CAMERA, CB_SETCURSEL, int(camera.view), 0);
        SendDlgItemMessageW(h, IDC_KIN_MODE, CB_SETCURSEL, 0, 0);
        CheckDlgButton(h, IDC_KIN_DETAIL, detail ? BST_CHECKED : BST_UNCHECKED);
        for (int i = 0; i < 3; ++i)
            SendDlgItemMessageW(h, IDC_KIN_A + i, EM_SETLIMITTEXT, 18, 0);
        KinHost::SetOpen(true);
        SyncDockButton();
        Refresh(true);
        SetTimer(h, 1, 33, nullptr);
        return TRUE;
    }
    if (msg == WM_DRAWITEM && w == IDC_KIN_VIEW) {
        DrawBuffered(*reinterpret_cast<DRAWITEMSTRUCT*>(l));
        return TRUE;
    }
    if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(w) == IDCANCEL)) {
        DestroyWindow(h);
        return TRUE;
    }
    if (msg == WM_DESTROY) {
        KillTimer(h, 1);
        StopGesture();
        KinHost::SetOpen(false);
        panel = {};
        shown = {};
        Designer::RequestLayout();
        return TRUE;
    }
    if (msg == WM_TIMER) {
        if (!Enabled())
            DestroyWindow(h);
        else {
            SyncDockButton();
            Refresh();
        }
        return TRUE;
    }
    if (msg != WM_COMMAND || syncing)
        return FALSE;
    const int id = LOWORD(w), event = HIWORD(w);
    if (id == IDC_KIN_CAMERA && event == CBN_SELCHANGE) {
        int index = int(SendMessageW(Control(id), CB_GETCURSEL, 0, 0));
        if (index >= 0 && index < 4)
            BgeRoleNodes().Dispatch("kinematics", "view", {names[index]});
    } else if (id == IDC_KIN_MODE && event == CBN_SELCHANGE)
        Fields();
    else if (id == IDC_KIN_DETAIL) {
        detail = IsDlgButtonChecked(h, id) == BST_CHECKED;
        InvalidateRect(Control(IDC_KIN_VIEW), nullptr, FALSE);
    } else if (id == IDC_KIN_PANEL)
        Pin(!panel.pinned);
    else if (id >= IDC_KIN_A && id <= IDC_KIN_C && event == EN_CHANGE) {
        draft = true;
        EnableEditor();
        Guide();
    } else if (id == IDOK && draft && IsWindowEnabled(Control(IDOK))) {
        auto args = Header(SendMessageW(Control(IDC_KIN_MODE), CB_GETCURSEL, 0, 0) == 1 ? "fk" : "ik");
        for (int i = 0; i < 3; ++i) {
            wchar_t value[20]{};
            GetDlgItemTextW(h, IDC_KIN_A + i, value, 20);
            args.push_back(Narrow(value));
        }
        Run("pose", args);
    } else if (id == IDC_KIN_RESET) {
        if (draft && KinHost::Read().revision != shown.revision) {
            draft = false;
            Refresh(true);
        } else
            Run("pose", Header("reset"));
    } else if (id == IDC_KIN_PLAY)
        Run("transport", {shown.clip.playing ? "pause" : "play"});
    else if (id == IDC_KIN_STEP)
        Run("transport", {"step"});
    else if (id == IDC_KIN_EDGE && shown.route.total)
        Run("transport", {"edge", std::to_string((shown.route.edge + 1) % shown.route.total + 1)});
    else if (id == IDC_KIN_PREV || id == IDC_KIN_NEXT)
        Run("transport", {"seek", std::to_string(page + (id == IDC_KIN_PREV ? -10 : 10) + 1)});
    else if (id >= IDC_KIN_FIRST && id < IDC_KIN_FIRST + 10)
        Run("transport", {"seek", std::to_string(page + id - IDC_KIN_FIRST + 1)});
    return TRUE;
}
bool RouteMessage(MSG& msg) {
    if (!window || (msg.hwnd != window && !IsChild(window, msg.hwnd)))
        return false;
    if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE && drag.kind != Gesture::Idle) {
        StopGesture();
        DesignKeys::Flash(L"Esc", L"Cancel drag", L"3D Kinematics", window);
        return true;
    }
    if (msg.message == WM_KEYDOWN && !IsEditControl(msg.hwnd) && !draft && shown.frame &&
        (msg.wParam == VK_F6 || msg.wParam == VK_F7)) {
        if (!(msg.lParam & (1LL << 30))) {
            bool step = msg.wParam == VK_F7, play = !shown.clip.playing;
            if (Run("transport", {step ? "step" : play ? "play" : "pause"}))
                DesignKeys::Flash(step ? L"F7" : L"F6",
                                  step   ? L"Step pose"
                                  : play ? L"Play poses"
                                         : L"Pause poses",
                                  L"3D Kinematics", Control(IDC_KIN_VIEW));
        }
        return true;
    }
    return IsDialogMessageW(window, &msg) != FALSE;
}
void Register(const BgeNodeMenu::Node& root) {
    auto owner = BgeNodeMenu::Group(root, "Kinematics");
    auto& nodes = BgeRoleNodes();
    nodes.RegisterId("kinematics", owner);
    auto bind = [&](const char* id, Result (*action)(const Args&)) {
        owner->BindAction(id, [action](OpNode&, const Args& args) -> Result {
            if (!MenuFeatures::allows("kinematics.open", true))
                return {false, "Kinematics disabled"};
            return action(args);
        });
    };
    bind("inspect", KinHost::Inspect);
    bind("pose", KinHost::EditPose);
    bind("transport", KinHost::Transport);
    bind("view", SetView);
    bind("describe", [](const Args&) -> Result {
        return {true, "kinematics.open | inspect | transport play/pause/step/seek N/edge N | pose <actor> <rev> ik "
                      "X Y Z / fk hip knee tilt / reset | view orbit/side/front/top"};
    });
    BgeNodeMenu::Add(nodes, owner, {"kinematics.open", "View", "3D Kinematics..."}, []() -> Result {
        if (!MenuFeatures::allows("kinematics.open", true))
            return {false, "Kinematics disabled"};
        if (!window && !CreateDialogParamW(hInst, MAKEINTRESOURCEW(IDD_KINEMATICS), g_hWnd, Dialog, 0))
            return {false, "Unable to open 3D Kinematics"};
        ShowWindow(window, SW_SHOWNORMAL);
        Designer::RequestLayout();
        if (!panel.dockParent)
            SetForegroundWindow(window);
        return {true, "3D Kinematics"};
    });
}
} // namespace KinPanel
