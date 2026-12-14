// defines: bge.ui.workspace.controller
// consumer: bge.ui.menu.editor.controller
// Included by BasicGameEngine.cpp. Only the window thread owns HWNDs.
// Menu IDs are resolved at activation so a disabled feature or a departed
// worker cannot redirect a button to another command.
namespace Workspace {
constexpr int base = 56000, project = base + 10, role = base + 20, docking = base + 30, tab = base + 40,
              inspector = base + 44, pose = base + 45, step = base + 46, object = base + 47, sound = base + 48,
              game = base + 50;
static HWND title, subtitle, commandLabel, windowTitle, sessionHint, details, objectList, soundList;
static std::array<HWND, 4> projects{}, tabs{};
static std::array<HWND, 3> sceneTools{};
static std::array<HWND, 5> gameTools{};
static std::array<HWND, BGE_CONTROLLER_ARTIFACT_COUNT> open{}, dock{};
static std::array<HWND, 8> labels{};
static std::array<WorkerSnapshot, BGE_CONTROLLER_ARTIFACT_COUNT> workers{};
static const wchar_t* projectsIds[] = {L"project.level.new", L"project.level.open", L"project.new",
                                       L"project.open"};
static const wchar_t* gameIds[] = {L"play.exit", L"rocks.pause", L"rocks.resume", L"rocks.title", L"inti.title"};
static int page = 0;
static bool ready = false;
static constexpr COLORREF background = RGB(19, 28, 40), ink = RGB(237, 244, 251), muted = RGB(174, 196, 216),
                          accent = RGB(95, 226, 201), face = RGB(40, 58, 79), selected = RGB(29, 101, 103);
struct Resources {
    HFONT normal, strong, heading;
    HBRUSH backdrop;
    Resources() {
        auto font = [](int size, int weight) {
            return CreateFontW(-size, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                               L"Segoe UI");
        };
        normal = font(15, FW_NORMAL);
        strong = font(15, FW_SEMIBOLD);
        heading = font(23, FW_SEMIBOLD);
        backdrop = CreateSolidBrush(background);
    }
    ~Resources() {
        DeleteObject(normal);
        DeleteObject(strong);
        DeleteObject(heading);
        DeleteObject(backdrop);
    }
};
static Resources& theme() {
    static Resources t;
    return t;
}
static void caption(HWND h, const std::wstring& text) {
    if (!h)
        return;
    wchar_t old[300]{};
    GetWindowTextW(h, old, int(std::size(old)));
    if (text != old)
        SetWindowTextW(h, text.c_str());
}
static HWND make(const wchar_t* kind, const wchar_t* text, int id, DWORD style, HFONT font = nullptr) {
    auto h = CreateControl(g_hWnd, kind, text, style, id, 0, 0, 1, 1);
    SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font ? font : theme().normal), FALSE);
    return h;
}
static HWND label(const wchar_t* text, int id = 0, HFONT font = nullptr) {
    return make(L"STATIC", text, id, SS_LEFT | SS_CENTERIMAGE | SS_ENDELLIPSIS | SS_NOPREFIX, font);
}
static HWND button(const wchar_t* text, int id) {
    return make(L"BUTTON", text, id, BS_OWNERDRAW | WS_TABSTOP, theme().strong);
}
static HWND combo(int id) {
    return make(L"COMBOBOX", L"", id, CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL);
}
static HWND field(int id) {
    return make(L"EDIT", L"", id, WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP);
}
static void enable(HWND h, bool yes) {
    if (h && bool(IsWindowEnabled(h)) != yes)
        EnableWindow(h, yes);
}
static void place(HWND h, int x, int y, int w, int height = 28, bool show = true) {
    if (!h)
        return;
    if (!show || w < 1) {
        if (GetFocus() == h)
            SetFocus(g_hWnd);
        if (GetWindowLongPtrW(h, GWL_STYLE) & WS_VISIBLE)
            ShowWindow(h, SW_HIDE);
        return;
    }
    SetWindowPos(h, nullptr, x, y, w, height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}
static void hide(HWND h) {
    place(h, 0, 0, 0);
}
static LRESULT tint(HDC dc, HWND h) {
    if (!ready || GetParent(h) != g_hWnd)
        return 0;
    SetBkColor(dc, background);
    SetTextColor(dc, h == title || h == windowTitle || h == commandLabel       ? ink
                     : h == g_editModeStatus || h == g_controllerRuntimeStatus ? accent
                                                                               : muted);
    return reinterpret_cast<LRESULT>(theme().backdrop);
}
static bool draw(const DRAWITEMSTRUCT& d) {
    if (d.CtlType != ODT_BUTTON || GetParent(d.hwndItem) != g_hWnd)
        return false;
    int id = d.CtlID;
    bool chosen = id == tab + page || id == IDC_BGE_CONTROLLER_TARGET_BASE + g_selectedControllerArtifact;
    bool primary =
        id == project || id == IDC_BGE_ADD_BALL || id == IDC_BGE_APPLY_VECTOR || id == IDC_BGE_APPLY_COLOR;
    bool disabled = d.itemState & ODS_DISABLED;
    auto dc = d.hDC;
    int saved = SaveDC(dc);
    auto r = d.rcItem;
    auto fill = [&](RECT box, COLORREF c) {
        SetDCBrushColor(dc, c);
        FillRect(dc, &box, (HBRUSH)GetStockObject(DC_BRUSH));
    };
    fill(r, disabled                       ? RGB(30, 42, 56)
            : (d.itemState & ODS_SELECTED) ? RGB(45, 122, 126)
            : primary                      ? accent
            : chosen                       ? selected
                                           : face);
    if (chosen)
        fill({r.left, r.top, r.left + 4, r.bottom}, accent);
    wchar_t text[128]{};
    GetWindowTextW(d.hwndItem, text, int(std::size(text)));
    SelectObject(dc, theme().strong);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, disabled ? RGB(137, 156, 175) : primary && !(d.itemState & ODS_SELECTED) ? background : ink);
    InflateRect(&r, -4, -1);
    DrawTextW(dc, text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    if (d.itemState & ODS_FOCUS)
        DrawFocusRect(dc, &r);
    RestoreDC(dc, saved);
    return true;
}
static void command() {
    commandLabel = label(L"Command", 0, theme().strong);
    g_commandEdit = field(IDC_BGE_COMMAND_EDIT);
    SendMessageW(g_commandEdit, EM_SETCUEBANNER, TRUE, (LPARAM)L"Enter a command or type help");
    g_commandEditOriginalProc =
        reinterpret_cast<WNDPROC>(SetWindowLongPtrW(g_commandEdit, GWLP_WNDPROC, (LONG_PTR)CommandEditProc));
    g_runCommandButton = button(L"Run", IDC_BGE_RUN_COMMAND);
    g_commandStatus = label(L"Ready", IDC_BGE_COMMAND_STATUS);
}
static void run(const std::wstring& id) {
    std::wstring status;
    const auto cmd = L"menu run " + id;
    const bool ok = g_isController ? ExecuteControllerCommandText(cmd, status) : ExecuteCommandText(cmd, status);
    if (!ok)
        ActiveMenu::Report(false, status);
    if (ok && !g_isController && !id.starts_with(L"project."))
        RecordWorkerCommandHistory(cmd);
    SetCommandStatus(status);
}
static void controller() {
    title = label(L"Game workspace", 0, theme().heading);
    g_controllerRuntimeStatus = label(L"", IDC_BGE_CONTROLLER_RUNTIME_STATUS, theme().strong);
    subtitle = label(L"");
    const wchar_t* names[] = {L"New level game", L"Open level game", L"New Space Rocks", L"Open Space Rocks"};
    for (int i = 0; i < 4; i++)
        projects[i] = button(names[i], project + i);
    windowTitle = label(L"Session windows", 0, theme().heading);
    sessionHint =
        label(L"Choose a command target below. Dock a window to work with it here. More tools are in Window.");
    sceneTools[1] = button(L"Inspector", inspector);
    sceneTools[2] = button(L"3D Kinematics", pose);
    for (int i = 0; i < BGE_CONTROLLER_ARTIFACT_COUNT; i++) {
        g_controllerTargetButtons[i] =
            button(kControllerArtifacts[i].displayName, IDC_BGE_CONTROLLER_TARGET_BASE + i);
        g_controllerStatusLabels[i] = label(L"", IDC_BGE_CONTROLLER_STATUS_BASE + i);
        open[i] = button(L"Launch", role + i);
        dock[i] = button(L"Dock", docking + i);
    }
    command();
    g_controllerTargetLabel = label(L"", IDC_BGE_CONTROLLER_TARGET_LABEL, theme().strong);
    g_openHistoryButton = button(L"History", IDC_BGE_OPEN_HISTORY);
    ready = true;
}
static void dashboard(int width, int height) {
    if (ActiveMenu::Dock::active != ActiveMenu::Dock::home)
        return;
    const int margin = width >= 780 ? 26 : 12, w = width - 2 * margin;
    const bool tight = height < 605;
    int y = tight ? 7 : 20;
    place(title, margin, y, w - 165, 32);
    place(g_controllerRuntimeStatus, width - margin - 164, y + 3, 164, 26);
    y += tight ? 36 : 38;
    std::vector<HWND> available;
    for (int i = 0; i < 4; i++) {
        if (MenuFeatures::allows(Narrow(projectsIds[i])))
            available.push_back(projects[i]);
        else
            hide(projects[i]);
    }
    caption(subtitle, available.empty() ? L"Enable project tools in Tools > Features to create a game."
                      : available.size() < 4
                          ? L"Create a project or open a saved game. More options are in Tools > Features."
                          : L"Choose a level for rooms and physics, or Space Rocks for arcade play.");
    place(subtitle, margin, y, w, 24, !tight || available.empty());
    if (!tight || available.empty())
        y += 30;
    const int cols = (std::min)(w < 620 ? 2 : 4, int(available.size()));
    for (int i = 0; i < int(available.size()); i++) {
        int a = (w + 8) * (i % cols) / cols, b = (w + 8) * (i % cols + 1) / cols;
        place(available[i], margin + a, y, b - a - 8, tight ? 30 : 41);
        if (i % cols == cols - 1)
            y += tight ? 36 : 49;
    }
    y += tight ? 3 : 14;
    place(windowTitle, margin, y, w - 269, 31);
    place(sceneTools[1], width - margin - 254, y, 112, 31, MenuFeatures::allows("designer.open"));
    place(sceneTools[2], width - margin - 134, y, 134, 31, MenuFeatures::allows("kinematics.open"));
    const auto& scene = workers[0];
    enable(sceneTools[1], scene.running && scene.window && scene.heartbeatAgeMs < 5000);
    enable(sceneTools[2], scene.running && scene.window && scene.heartbeatAgeMs < 5000);
    y += 33;
    place(sessionHint, margin, y, w, 22, !tight);
    y += tight ? 4 : 30;
    int row = std::clamp((height - y - 126) / BGE_CONTROLLER_ARTIFACT_COUNT, 32, 50);
    for (int i = 0; i < BGE_CONTROLLER_ARTIFACT_COUNT; i++) {
        const bool live = workers[i].running, attached = ActiveMenu::Dock::Live(i);
        // Sample plug-ins remain launchable under Window. They join the
        // dashboard when running or explicitly targeted through automation.
        auto roleName = std::wstring_view(kControllerArtifacts[i].role);
        if (roleName.starts_with(L"bge.sample-game-") && !live && i != g_selectedControllerArtifact) {
            hide(g_controllerTargetButtons[i]);
            hide(g_controllerStatusLabels[i]);
            hide(open[i]);
            hide(dock[i]);
            continue;
        }
        bool canDock = attached || MenuFeatures::allows("dock.attach");
        int action = w < 605 ? 74 : 103;
        const int target = w < 605 ? 142 : 174;
        int left = width - margin - action - (canDock ? action + 8 : 0);
        place(g_controllerTargetButtons[i], margin, y, target, row - 5);
        place(g_controllerStatusLabels[i], margin + target + 14, y, left - margin - target - 20, row - 5);
        caption(open[i], !live ? L"Launch" : attached ? L"Focus" : workers[i].windowVisible ? L"Hide" : L"Show");
        enable(open[i], !live || workers[i].window);
        place(open[i], left, y, action, row - 5);
        caption(dock[i], attached ? L"Undock" : L"Dock");
        enable(dock[i], attached || (live && workers[i].window));
        place(dock[i], width - margin - action, y, action, row - 5, canDock);
        y += row;
    }
    y += tight ? 5 : 19;
    place(commandLabel, margin, y, 90, 22);
    place(g_controllerTargetLabel, margin + 92, y, w - 92, 22);
    y += 25;
    place(g_commandEdit, margin, y + 2, w - 177, 26);
    place(g_runCommandButton, width - margin - 169, y, 68, 30);
    place(g_openHistoryButton, width - margin - 93, y, 93, 30);
    place(g_commandStatus, margin, y + 34, w, 23);
}

// defines: bge.ui.workspace.tools
// consumer: bge.ui.menu.velocity
// Four short rows preserve the fixed playfield origin in existing levels.
static void worker() {
    if (CurrentProcessOwnsGameLoop()) {
        const wchar_t* names[] = {L"Scene", L"Motion", L"Color", L"Groups"};
        for (int i = 0; i < 4; ++i)
            tabs[i] = button(names[i], tab + i);
        details = label(L"");
        sessionHint = label(L"");
        g_editModeStatus = label(L"Translate 1x", IDC_BGE_EDIT_MODE_STATUS, theme().strong);
        g_addBallButton = button(L"Add ball", IDC_BGE_ADD_BALL);
        g_startAnimationButton = button(L"Play", IDC_BGE_START_ANIMATION);
        g_stopAnimationButton = button(L"Stop", IDC_BGE_STOP_ANIMATION);
        sceneTools[0] = button(L"Step", step);
        sceneTools[1] = button(L"Inspector", inspector);
        sceneTools[2] = button(L"3D pose", pose);
        g_loadBackgroundButton = button(L"Background", IDC_BGE_LOAD_BACKGROUND);
        g_openSpriteManagerButton = button(L"Sprites", IDC_BGE_OPEN_SPRITE_MANAGER);
        objectList = combo(object);
        const wchar_t* tags[] = {L"Velocity X", L"Velocity Y", L"Red",     L"Green",
                                 L"Blue",       L"Group",      L"Overlay", L"Object"};
        for (int i = 0; i < 8; i++)
            labels[i] = label(tags[i]);
        g_velocityXEdit = field(IDC_BGE_VELOCITY_X);
        g_velocityYEdit = field(IDC_BGE_VELOCITY_Y);
        g_applyVectorButton = button(L"Apply velocity", IDC_BGE_APPLY_VECTOR);
        g_colorREdit = field(IDC_BGE_COLOR_R);
        g_colorGEdit = field(IDC_BGE_COLOR_G);
        g_colorBEdit = field(IDC_BGE_COLOR_B);
        g_applyColorButton = button(L"Apply color", IDC_BGE_APPLY_COLOR);
        g_objectGroupCombo = combo(IDC_BGE_OBJECT_GROUP_COMBO);
        g_addObjectGroupButton = button(L"New group", IDC_BGE_ADD_OBJECT_GROUP);
        g_ghostGroupCombo = combo(IDC_BGE_GHOST_GROUP_COMBO);
        g_toggleGhostButton = button(L"Ghost off", IDC_BGE_TOGGLE_GHOST);
        g_setPlayerButton = button(L"Set player", IDC_BGE_SET_PLAYER);
        g_playerStatus = label(L"Player: none", IDC_BGE_PLAYER_STATUS);
        const wchar_t* games[] = {L"Exit game", L"Pause", L"Resume", L"Title", L"Title"};
        for (int i = 0; i < 5; i++)
            gameTools[i] = button(games[i], game + i);
        g_gameHudStatus = label(L"", IDC_BGE_GAME_HUD_STATUS);
        UpdateEditModeStatus();
    } else {
        int i = ArtifactIndexForRole(g_workerName);
        title = label(i < 0 ? g_workerName.c_str() : kControllerArtifacts[i].displayName, 0, theme().heading);
        subtitle = label(i < 0 ? L"Session worker" : kControllerArtifacts[i].summary);
        if (CurrentProcessOwnsSoundLoop()) {
            soundList = combo(sound);
            for (int n = 1; n <= BGE_OBJECT_SLOT_COUNT; n++)
                SendMessageW(soundList, CB_ADDSTRING, 0, (LPARAM)(L"Sound slot " + std::to_wstring(n)).c_str());
        }
    }
    command();
    ready = true;
}
struct View {
    bool editing = false, playing = false, any = false, selected = false;
    BgeActiveGameModule module = BgeActiveGameModule::None;
    int slot = -1;
    int group = -1;
    unsigned generation = 0;
    bool operator==(const View&) const = default;
};
static View model;
static bool visible(const char* id) {
    return MenuFeatures::allows(id);
}
static void tools(int width) {
    const int w = width - 20;
    const bool wide = w >= 710;
    const bool scene = CurrentProcessOwnsGameLoop();
    const bool canRun = scene || CurrentProcessOwnsSoundLoop();
    int y = scene ? 105 : 98;
    place(commandLabel, 10, y, 80, 26, canRun && w >= 510);
    int x = w >= 510 ? 94 : 10;
    const bool narrowGroups = scene && model.editing && page == 3 && !wide;
    int feedback = narrowGroups ? 106 : w >= 630 ? w / 3 : 0;
    int runX = width - 70 - feedback;
    place(g_commandEdit, x, y + 1, runX - x - 7, 25, canRun);
    place(g_runCommandButton, runX, y, 60, 27, canRun);
    place(g_commandStatus, runX + 68, y, feedback - 8, 27, canRun && feedback > 0 && !narrowGroups);
    if (!scene) {
        place(title, 12, 10, w, 30);
        place(subtitle, 12, 42, w, 22);
        place(soundList, 12, 68, (std::min)(260, w), 220);
        return;
    }
    const bool edit = model.editing;
    const bool home = edit && page == 0, motion = edit && page == 1, color = edit && page == 2,
               groups = edit && page == 3;
    int nav = (std::min)(w, 408);
    for (int i = 0; i < 4; ++i)
        place(tabs[i], 10 + nav * i / 4, 6, nav / 4 - 4, 28, edit);
    place(g_editModeStatus, width - 126, 6, 118, 28, edit && w >= 540);
    place(details, nav + 20, 6, w - nav - 142, 28, edit && wide);
    int k = 0;
    auto slot = [&](HWND h, bool show, int count, int limit = 0) {
        if (!show) {
            hide(h);
            return;
        }
        int span = limit ? (std::min)(limit, w) : w;
        int l = (span + 6) * (k % count) / count, r = (span + 6) * (k % count + 1) / count;
        place(h, 10 + l, 39 + (k / count) * 32, r - l - 6, 27);
        ++k;
    };
    int cols = wide ? 7 : 4;
    slot(g_addBallButton, home, cols);
    slot(g_startAnimationButton, home && !model.playing, cols);
    slot(g_stopAnimationButton, home && model.playing, cols);
    slot(sceneTools[0], home, cols);
    slot(sceneTools[1], home && visible("designer.open"), cols);
    slot(sceneTools[2], home && visible("kinematics.open"), cols);
    slot(g_loadBackgroundButton, home, cols);
    slot(g_openSpriteManagerButton, home && visible("ui.sprite.manager"), cols);
    enable(g_startAnimationButton, model.any);
    enable(sceneTools[0], model.any && !model.playing);
    const bool properties = motion || color;
    place(labels[7], 10, 39, 54, 26, properties);
    place(objectList, 68, 39, (std::min)(195, w - 58), 237, properties);
    int xx = wide ? 278 : 10;
    int yy = wide ? 39 : 71;
    int space = (std::min)(575, width - xx - 10);
    int apply = wide ? 124 : 94;
    int pair = (space - apply) / 2;
    for (int i = 0; i < 2; i++) {
        int a = xx + pair * i, l = wide ? 78 : 24;
        caption(labels[i], wide ? (i ? L"Velocity Y" : L"Velocity X") : (i ? L"Y" : L"X"));
        place(labels[i], a, yy, l, 26, motion);
        place(i ? g_velocityYEdit : g_velocityXEdit, a + l, yy, pair - l - 10, 25, motion);
    }
    HWND rgb[] = {g_colorREdit, g_colorGEdit, g_colorBEdit};
    for (int i = 0; i < 3; i++) {
        int b = (space - apply) / 3, l = wide ? 48 : 18;
        caption(labels[2 + i], wide ? (i == 0   ? L"Red"
                                       : i == 1 ? L"Green"
                                                : L"Blue")
                                    : (i == 0   ? L"R"
                                       : i == 1 ? L"G"
                                                : L"B"));
        place(labels[2 + i], xx + b * i, yy, l, 26, color);
        place(rgb[i], xx + b * i + l, yy, b - l - 7, 25, color);
    }
    caption(g_applyVectorButton, wide ? L"Apply velocity" : L"Apply");
    place(g_applyVectorButton, xx + space - apply, yy, apply, 27, motion);
    place(g_applyColorButton, xx + space - apply, yy, apply, 27, color);
    enable(g_applyVectorButton, edit && model.selected);
    enable(g_applyColorButton, edit && model.selected);
    int line = wide ? (std::min)(360, (w - 117) / 2) : w;
    place(labels[5], 10, 39, 59, 26, groups);
    place(g_objectGroupCombo, 70, 39, line - 164, 200, groups);
    place(g_addObjectGroupButton, 10 + line - 98, 39, 94, 27, groups);
    int g = wide ? line + 13 : 10;
    place(labels[6], g, yy, 59, 26, groups);
    place(g_ghostGroupCombo, g + 60, yy, line - 164, 200, groups);
    place(g_toggleGhostButton, g + line - 98, yy, 94, 27, groups);
    place(g_setPlayerButton, wide ? g + line + 5 : runX + 68, wide ? 39 : y, 98, 27, groups);
    enable(g_setPlayerButton, model.selected);
    place(g_playerStatus, width - 319, 70, 309, 26, groups && wide);
    const bool rocks = model.module == BgeActiveGameModule::Asteroid;
    const bool inti = model.module == BgeActiveGameModule::Inti;
    k = 0;
    for (int i = 0; i < 5; i++) {
        bool show = i == 0 ? (rocks || inti) : visible("games.rocks") && (i == 4 ? inti : rocks);
        slot(gameTools[i], show, 4, 460);
    }
    place(g_gameHudStatus, 10, 70, w, 25, !edit);
    place(sessionHint, 10, 70, groups ? w - 320 : w, 25, wide && edit);
    if (wide && edit) {
        const wchar_t* hints[] = {
            L"Click a ball or press 1-9 or 0. Use Up / Down to change modes and W A S D to edit.",
            L"Drag the arrow tip to change direction and speed. Velocity is measured in pixels per second.",
            L"Enter red, green and blue values from 0 to 255.", L"Choose a group, then select another to overlay."};
        caption(sessionHint,
                home && !model.any
                    ? L"Add a ball, then drag its arrow to set direction and speed. Press Play to preview."
                : properties && !model.selected ? L"Choose a visible object first."
                                                : hints[page]);
    }
    if (!edit) {
        caption(details, rocks  ? L"Space Rocks    /    Arrows to steer    Space to fire    H for hyperspace"
                         : inti ? L"Inti    /    Arrow keys to move    Space to pause"
                                : L"Game controls active");
        place(details, 10, 5, w, 28);
    } else
        caption(details, model.selected ? L"Object " + std::to_wstring(model.slot + 1) : L"No selection");
}
static void layout() {
    if (!ready || g_studioVisible || g_playerRuntimeMode || !g_hWnd)
        return;
    RECT rc{};
    GetClientRect(g_hWnd, &rc);
    int width = (std::max)(BGE_MIN_WORKER_CLIENT_WIDTH, int(rc.right));
    if (g_isController)
        dashboard(width, rc.bottom - (ActiveMenu::Dock::Count() ? 34 : 0));
    else
        tools(width);
}
static void refresh(bool force = false) {
    if (!ready || g_studioVisible || g_isController || !CurrentProcessOwnsGameLoop())
        return;
    View next;
    {
        std::lock_guard<std::mutex> lock(ballConfigMutex);
        next.editing = !GameplayOwnsInputLocked();
        next.module = g_activeGameModule;
        next.playing = g_ballAnimationRunning;
        next.any = AnyObjectSlotVisibleLocked();
        next.slot = g_selectedObjectSlot;
        next.group = g_activeObjectGroupIndex;
        next.generation = g_fuzzRevision.generation[next.slot];
        next.selected =
            g_objectSelectionActive && g_objectSlots[next.slot].visible && !g_objectSlots[next.slot].isDeleted;
    }
    if (force || !(next == model)) {
        model = next;
        layout();
    }
}
// Keep the live editing path available during preview, as for the arrow drag.
// Read the fields as one change. Invalid input must not silently change a channel.
static void apply(bool color) {
    auto report = [](bool ok, const std::wstring& message) {
        SetCommandStatus(message);
        ActiveMenu::Report(ok, message);
    };
    if (!model.editing || !model.selected || page != (color ? 2 : 1))
        return;
    HWND fields[] = {g_velocityXEdit, g_velocityYEdit, g_colorREdit, g_colorGEdit, g_colorBEdit};
    float values[3]{};
    for (int i = 0; i < (color ? 3 : 2); ++i) {
        auto field = fields[i + (color ? 2 : 0)];
        wchar_t text[64]{};
        GetWindowTextW(field, text, 64);
        wchar_t* end = nullptr;
        auto value = std::wcstof(text, &end);
        if (end == text || *end || !std::isfinite(value) || GetWindowTextLengthW(field) >= 64 ||
            (color && (value < 0 || value > 255 || std::floor(value) != value))) {
            SetFocus(field);
            SendMessageW(field, EM_SETSEL, 0, -1);
            report(false, color ? L"Use whole numbers from 0 to 255" : L"Enter a number for each velocity");
            return;
        }
        values[i] = value;
    }
    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(ballConfigMutex);
        if (EditorSelectionAvailableLocked() && g_objectSelectionActive && g_selectedObjectSlot == model.slot &&
            g_activeObjectGroupIndex == model.group && g_fuzzRevision.generation[model.slot] == model.generation &&
            g_objectSlots[model.slot].visible && !g_objectSlots[model.slot].isDeleted) {
            if (color)
                ApplyObjectColorStateLocked(values[0] / 255.f, values[1] / 255.f, values[2] / 255.f);
            else
                ApplyObjectVectorStateLocked(values[0], values[1]);
            changed = true;
        }
    }
    report(changed,
           changed ? (color ? L"Color applied" : L"Velocity applied") : L"Select an editable object first");
    if (changed)
        SetFocus(g_hWnd);
}
static void selectPage(int i) {
    if (!model.editing || i == page)
        return;
    page = i;
    layout();
    for (auto h : tabs)
        InvalidateRect(h, nullptr, TRUE);
}
bool route(const MSG& msg) {
    if (!ready || g_studioVisible || msg.message != WM_KEYDOWN ||
        (msg.hwnd != g_hWnd && GetParent(msg.hwnd) != g_hWnd))
        return false;
    if (msg.wParam == VK_TAB && !(GetKeyState(VK_CONTROL) & 0x8000)) {
        auto next = GetNextDlgTabItem(g_hWnd, msg.hwnd == g_hWnd ? nullptr : msg.hwnd,
                                      (GetKeyState(VK_SHIFT) & 0x8000) != 0);
        if (next)
            SetFocus(next);
        return next != nullptr;
    }
    if (msg.hwnd == g_hWnd)
        return false;
    if (msg.wParam == VK_RETURN &&
        (msg.hwnd == g_velocityXEdit || msg.hwnd == g_velocityYEdit || msg.hwnd == g_colorREdit ||
         msg.hwnd == g_colorGEdit || msg.hwnd == g_colorBEdit)) {
        if (!(msg.lParam & (1LL << 30)))
            apply(page == 2);
        return true;
    }
    wchar_t cls[32]{};
    GetClassNameW(msg.hwnd, cls, 32);
    if (!_wcsicmp(cls, L"ComboBox")) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        return true;
    }
    if (!_wcsicmp(cls, L"Button") && (msg.wParam == VK_SPACE || msg.wParam == VK_RETURN)) {
        if (!(msg.lParam & (1LL << 30)))
            SendMessageW(msg.hwnd, BM_CLICK, 0, 0);
        return true;
    }
    if (msg.wParam == VK_ESCAPE) {
        SetFocus(g_hWnd);
        return true;
    }
    return false;
}
static bool click(int id, int notification) {
    if (!ready || id < base || id >= base + 100)
        return false;
    if (g_isController) {
        if (id >= project && id < project + 4)
            run(projectsIds[id - project]);
        else if (id == inspector || id == pose) {
            if (!ActiveMenu::Dock::Focus(0, true) && !workers[0].windowVisible)
                run(L"bge.game-loop.open");
            run(id == inspector ? L"remote.designer.open" : L"remote.kinematics.open");
        } else if (id >= role && id < role + BGE_CONTROLLER_ARTIFACT_COUNT) {
            int i = id - role;
            SelectControllerArtifact(i);
            auto name = std::wstring(kControllerArtifacts[i].role);
            auto action = !workers[i].running         ? name + L".launch"
                          : ActiveMenu::Dock::Live(i) ? L"dock.focus." + name
                          : workers[i].windowVisible  ? name + L".hide"
                                                      : name + L".open";
            run(action);
        } else if (id >= docking && id < docking + BGE_CONTROLLER_ARTIFACT_COUNT) {
            int i = id - docking;
            run((ActiveMenu::Dock::Live(i) ? L"dock.detach." : L"dock.attach.") +
                std::wstring(kControllerArtifacts[i].role));
        }
        SyncControllerControls();
        return true;
    }
    if (id == sound && notification == CBN_SELCHANGE) {
        int index = int(SendMessageW(soundList, CB_GETCURSEL, 0, 0));
        if (index >= 0)
            run(L"sound." + std::to_wstring(index + 1));
    } else if (id >= game && id < game + 5)
        run(gameIds[id - game]);
    else if (model.editing) {
        if (id >= tab && id < tab + 4)
            selectPage(id - tab);
        else if (id == inspector)
            run(L"designer.open");
        else if (id == pose)
            run(L"kinematics.open");
        else if (id == step)
            run(L"scene.step");
        else if (id == object && notification == CBN_SELCHANGE) {
            auto row = SendMessageW(objectList, CB_GETCURSEL, 0, 0);
            if (row != CB_ERR)
                SelectObjectSlotFromControls(int(SendMessageW(objectList, CB_GETITEMDATA, row, 0)));
        }
    }
    refresh(true);
    return true;
}
} // namespace Workspace
