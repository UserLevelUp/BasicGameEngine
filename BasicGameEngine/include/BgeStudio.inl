// Owned by the game worker's window thread. The view only sees action descriptors.
namespace Studio {
    static auto panel = std::make_shared<BgeUiWindowMgr>();
    static bool pathOpen = false;
    static unsigned nextPoint = 1;
    static HMENU menu = nullptr;
    static std::vector<HWND> hidden;

    void Hint(const std::wstring& text) { panel->SetHint(Narrow(text)); }

    void Show(bool compact) {
        if (!g_dearImGuiAdapter || g_studioVisible == compact) return;
        g_studioVisible = compact;
        if (compact) {
            menu = GetMenu(g_hWnd);
            EnumChildWindows(g_hWnd, [](HWND child, LPARAM) -> BOOL {
                if (IsWindowVisible(child)) {
                    hidden.push_back(child);
                    ShowWindow(child, SW_HIDE);
                }
                return TRUE;
            }, 0);
            SetMenu(g_hWnd, nullptr);
            g_dearImGuiAdapter->SetWindowManager(panel);
        } else {
            g_dearImGuiAdapter->SetVisible(false);
            g_dearImGuiAdapter->SetWindowManager(g_uiWindowManager);
            SetMenu(g_hWnd, menu);
            for (auto child : hidden) if (IsWindow(child)) ShowWindow(child, SW_SHOWNA);
            hidden.clear();
            LayoutBallControls(g_hWnd);
        }
        DrawMenuBar(g_hWnd);
        SetFocus(g_hWnd);
        g_dearImGuiAdapter->SetVisible(compact);
    }

    // The player loads the exported recipe in its own session. Editing state stays live.
    OpNode::Result Play() {
        auto dir = std::filesystem::path(ExePath()).parent_path();
        for (int i = 0; i < 4; ++i, dir = dir.parent_path()) {
            auto recipe = dir / L"exports/space-rocks/space-rocks.commands";
            std::error_code ec;
            if (!std::filesystem::is_regular_file(recipe, ec)) continue;
            auto cmd = QuoteArg(ExePath()) + L" --player --game-title \"Space Rocks\" --session rocks-"
                + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64())
                + L" --game-file " + QuoteArg(recipe.wstring());
            STARTUPINFOW startup{sizeof(startup)};
            PROCESS_INFORMATION process{};
            if (!CreateProcessW(ExePath().c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr,
                                nullptr, &startup, &process)) return {false, "Could not start Space Rocks"};
            LogRendererMessage("[Studio] player pid=" + std::to_string(process.dwProcessId));
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
            return {true, "Space Rocks launched. Press Enter in its window to play."};
        }
        return {false, "Space Rocks recipe missing from exports"};
    }

    bool Run(const std::wstring& command, std::wstring& status) {
        if (!ExecuteCommandText(command, status)) return false;
        RecordWorkerCommandHistory(command);
        return true;
    }

    OpNode::Result PathTool(const std::string& tool) {
        std::wstring status;
        if (!pathOpen && tool != "points") return {false, "Start with Add points"};
        if (!pathOpen) {
            auto dir = std::filesystem::path(ExePath()).parent_path();
            auto bg = dir / L"../../../exports/sprites/templates/User Level Up LLC Logo.png";
            std::error_code ec;
            if (!std::filesystem::is_regular_file(bg, ec)) return {false, "Map background unavailable"};
            if (!Run(L"plugin import-set inti-chasqui", status) ||
                !Run(L"author start studio-path", status) ||
                !Run(L"inti map create studio-path " + QuoteArg(bg.lexically_normal().wstring()), status))
                return {false, Narrow(status)};
            pathOpen = true;
            for (auto id : {"link","cancel","save"}) panel->SetEnabled(id, true);
        }
        if (g_authorPlacement.toolId == L"point") nextPoint = g_authorPlacement.nextOrdinal;
        if (tool == "points") {
            if (!Run(L"author placement arm point point inti map node add {name} {x} {y}",status))
                return {false, Narrow(status)};
            g_authorPlacement.nextOrdinal = nextPoint;
            return {true, "Click the map to place points. Choose Connect for a path."};
        }
        if (tool == "link") {
            if (!Run(L"author placement link path inti map path add {a} {b}",status))
                return {false, Narrow(status)};
            return {true, "Click the first point, then the second."};
        }
        if (tool == "cancel") {
            if (!Run(L"author placement cancel",status)) return {false, Narrow(status)};
            return {true, "Placement stopped. Your points are still on the map."};
        }
        if (tool == "save") {
            std::error_code ec;
            std::filesystem::create_directories(L"authoring", ec);
            if (ec) return {false, "Cannot create authoring folder"};
            const auto path = L"authoring/path-" + std::to_wstring(GetCurrentProcessId()) + L"-"
                + std::to_wstring(GetTickCount64()) + L".intimap";
            if (!Run(L"inti map save " + path,status)) return {false, Narrow(status)};
            return {true, "Saved " + Narrow(path)};
        }
        return {false, "Unavailable tool"};
    }

    void Initialize() {
        if (!g_studioRequested || !CurrentProcessOwnsGameLoop() || !g_dearImGuiAdapter) return;
        auto& nodes = BgeRoleNodes();
        auto tools = std::make_shared<OpNode>("Studio");
        nodes.Resolve("bge.game-loop")->AddChild(tools);
        nodes.RegisterId("studio",tools);
        panel->SetTitle("BGE Studio");
        panel->SetCompact(true);
        auto bind = [&](std::string id, std::string label, bool enabled, std::function<OpNode::Result()> fn) {
            tools->BindAction(id,[fn](OpNode&,const OpNode::Arguments& args) -> OpNode::Result {
                if (!args.empty()) return {false,"Unexpected tool arguments"};
                return fn();
            });
            panel->Register({id,label,"opnode studio " + id,"local","tools",enabled});
        };
        bind("points","Add points",true,[]{return PathTool("points");});
        bind("link","Connect",false,[]{return PathTool("link");});
        bind("cancel","Cancel",false,[]{return PathTool("cancel");});
        bind("save","Save map",false,[]{return PathTool("save");});
        bind("rocks","Space Rocks",true,Play);
        bind("advanced","Advanced  F10",true,[]{ Show(false); return OpNode::Result{true,"F10 returns to Studio"}; });
        Show(true);
    }
}
