// Owned by the game worker's window thread. The view only sees action descriptors.
#include "BgeMaterialExchange.h"
#include <charconv>
namespace Studio {
    static BgeMaterialExchange exchange;

    OpNode::Result Material(const OpNode::Arguments& args) {
        BgeMaterial value;
        if (!exchange.Read(value)) return {false,"Material busy or unavailable"};
        if (!args.empty()) {
            auto parse = [](const std::string& s, uint32_t& v, int base) {
                auto end = s.data() + s.size();
                auto r = std::from_chars(s.data(),end,v,base);
                return r.ec == std::errc{} && r.ptr == end;
            };
            if (args.size() != 3 || !parse(args[0],value.revision,10) ||
                args[1].size() != 6 || !parse(args[1],value.rgb,16) || !parse(args[2],value.spin,10))
                return {false,"Expected revision, RGB hex and degrees per second"};
            auto result = exchange.Commit(value);
            if (result != BgeMaterialExchange::Update::Ok)
                return {false,result == BgeMaterialExchange::Update::Stale ? "Stale material revision" : "Material update rejected"};
            ++value.revision;
        }
        char text[96];
        sprintf_s(text, "Material %u revision %u #%06x spin %u",value.id,value.revision,value.rgb,value.spin);
        return {true,text};
    }

    static auto panel = std::make_shared<BgeUiWindowMgr>();
    static BgeMaterialPanel materialPanel;
    static HANDLE detached = nullptr;
    static bool panelWanted = false;
    static std::atomic<bool> previewEnabled{false};

    const BgeMeshPreview* Preview(double dt) {
        static BgeMaterial last;
        static float angle = .52f;
        static BgeMeshPreview mesh;
        static unsigned frames = 0;
        static double elapsed = 0;
        // A busy writer never delays rendering. Reuse the previous committed record.
        const bool active = previewEnabled.load();
        if (active || elapsed >= 250) exchange.Read(last);
        elapsed += dt;
        ++frames;
        if (elapsed >= 250) {
            char status[152];
            sprintf_s(status, "%s  |  %.0f fps  |  PID %lu  |  Material r%u  #%06X  |  %s", RendererApiName(),
                1000.*frames/elapsed, g_currentPid, last.revision, last.rgb, active ? "3D" : "Scene");
            panel->SetStudioStatus(status);
            elapsed = 0;
            frames = 0;
        }
        if (!active) return nullptr;
        auto view = CurrentGameViewport();
        angle = std::fmod(angle + DirectX::XMConvertToRadians(float(last.spin)) *
            static_cast<float>(std::clamp(dt,0.,100.)/1000.), DirectX::XM_2PI);
        mesh = BgeMeshPreview::Cube(angle,last.rgb,view.width,view.height);
        return &mesh;
    }

    void DisplayMaterial() {
        if (!materialPanel.window && !materialPanel.Create(g_hWnd,exchange)) return;
        materialPanel.Layout(g_hWnd);
        ShowWindow(materialPanel.window,SW_SHOWNA);
        SetFocus(g_hWnd);
    }

    void CheckPanel() {
        if (!detached || WaitForSingleObject(detached,0) == WAIT_TIMEOUT) return;
        CloseHandle(detached);
        detached = nullptr;
        if (g_studioVisible && panelWanted) {
            DisplayMaterial();
            LogRendererMessage(GetFocus() == g_hWnd ? "[Studio] focus restored" : "[Studio] focus elsewhere");
        }
        LogRendererMessage("[Studio] material docked");
    }

    void Detach() {
        if (!panelWanted || detached || !materialPanel.window) return;
        auto cmd = QuoteArg(ExePath()) + L" --material-panel " + std::to_wstring(g_currentPid)
            + L" --session " + QuoteArg(g_sessionCliName);
        STARTUPINFOW startup{sizeof(startup)};
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(ExePath().c_str(),cmd.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&process)) {
            panel->SetHint("Unable to detach the material editor");
            return;
        }
        detached = process.hProcess;
        CloseHandle(process.hThread);
        ShowWindow(materialPanel.window,SW_HIDE);
        LogRendererMessage("[Studio] material pid=" + std::to_string(process.dwProcessId));
    }

    static bool pathOpen = false;
    static unsigned nextPoint = 1;
    static HMENU menu = nullptr;
    static std::vector<HWND> hidden;

    void Hint(const std::wstring& text) { panel->SetHint(Narrow(text)); }

    void Show(bool compact) {
        if (!g_dearImGuiAdapter || g_studioVisible == compact) return;
        g_studioVisible = compact;
        previewEnabled = compact && panelWanted;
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
            if (panelWanted && !detached) DisplayMaterial();
            g_dearImGuiAdapter->SetWindowManager(panel);
        } else {
            if (materialPanel.window) ShowWindow(materialPanel.window,SW_HIDE);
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
        if (tool == "points" && panelWanted) {
            panelWanted = false;
            previewEnabled = false;
            if (materialPanel.window) ShowWindow(materialPanel.window,SW_HIDE);
        }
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
            for (auto id : {"link","save"}) panel->SetEnabled(id, true);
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

    // Capture only the few values the toolbar needs. UI calls never hold the object lock.
    void UpdateTimeline() {
        std::wstring actor, clip;
        int cursor = 0, count = 0;
        bool paused = false;
        {
            std::lock_guard<std::mutex> lock(ballConfigMutex);
            for (const auto& binding : g_spriteSheetAnimatorState.actorBindings) {
                auto* seq = FindAnimationSequenceMutable(binding.currentSequenceId);
                if (!seq || seq->frames.empty()) continue;
                actor = binding.actorId;
                clip = seq->id;
                count = static_cast<int>(seq->frames.size());
                cursor = std::clamp(binding.frameCursor, 0, count-1);
                paused = binding.previewPaused;
                break;
            }
        }
        static std::tuple<std::wstring,std::wstring,int,int,bool> previous{L"",L"",0,-1,false};
        const auto current = std::make_tuple(actor,clip,cursor,count,paused);
        if (current == previous) return;
        previous = current;
        if (!count) {
            panel->SetStrip({{"sample","Try animation","opnode studio sample","local","strip"}}, -1);
            return;
        }
        const auto target = Narrow(L" --id " + QuoteArg(actor) + L" --sequence " + QuoteArg(clip));
        const int start = (cursor / BgeCellsPerPage) * BgeCellsPerPage;
        std::vector<BgeUiActionViewModel> cells;
        auto seek = [&](std::string caption, int index) {
            const bool enabled = index >= 0 && index < count;
            cells.push_back({"seek." + std::to_string(index+1),caption,
                "actor animation seek" + target + " --frame " + std::to_string(index+1),"local","strip",enabled});
        };
        cells.push_back({"transport", paused ? "Play" : "Stop",
            std::string("actor animation ") + (paused ? "play" : "pause") + target,"local","strip"});
        seek("<",start - BgeCellsPerPage);
        for (int i = start; i < start + BgeCellsPerPage; ++i)
            seek(i < count ? std::to_string(i+1) : "-", i);
        seek(">",start + BgeCellsPerPage);
        panel->SetStrip(std::move(cells), 2 + cursor - start);
    }

    OpNode::Result SampleClip() {
        if (!pathOpen) {
            auto opened = PathTool("points");
            if (!opened.ok) return opened;
        }
        std::wstring status;
        auto image = std::filesystem::path(ExePath()).parent_path()
            / L"../../../exports/sprites/templates/chasqui_base.side.stick-template.bmp";
        std::error_code ec;
        if (!std::filesystem::is_regular_file(image,ec)) return {false,"Sample sprite sheet unavailable"};
        if (!Run(L"plugin import bge.piece.sprite-sheet-animator",status) ||
            !Run(L"sprite-sheet create --id studio-sheet --image " + QuoteArg(image.lexically_normal().wstring())
                + L" --columns 8 --rows 1 --frame-size 128x128",status) ||
            !Run(L"animation-sequence create --id studio-walk --sheet studio-sheet --frames 0|1|2|3|4|5|6|7|6|5|4|3|2|1 --fps 8 --loop",status) ||
            !Run(L"actor animation bind --id studio-runner --map 0:studio-walk",status)) return {false,Narrow(status)};
        return {true,"Click a cell to pause there. Use < and > to change pages."};
    }

    void Initialize() {
        if (!g_studioRequested || !CurrentProcessOwnsGameLoop() || !g_dearImGuiAdapter) return;
        auto& nodes = BgeRoleNodes();
        auto tools = std::make_shared<OpNode>("Studio");
        nodes.Resolve("bge.game-loop")->AddChild(tools);
        nodes.RegisterId("studio",tools);
        if (exchange.Open(g_sessionCliName,true)) {
            auto material = std::make_shared<OpNode>("Preview material");
            tools->AddChild(material);
            nodes.RegisterId("studio.material",material);
            material->BindAction("state",[](OpNode&, const OpNode::Arguments& args) { return Material(args); });
        }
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
        bind("material","3D Material",nodes.Resolve("studio.material") != nullptr,[]() -> OpNode::Result {
            if (detached) {
                panelWanted = !panelWanted;
                previewEnabled = panelWanted;
                return {true,"Use Dock in the material window to return"};
            }
            panelWanted = !panelWanted;
            previewEnabled = panelWanted;
            if (pathOpen && panelWanted) PathTool("cancel");
            if (panelWanted) DisplayMaterial();
            else if (materialPanel.window) ShowWindow(materialPanel.window,SW_HIDE);
            return {true, panelWanted ? "Choose a color or detach the editor. Esc cancels point placement." : "Material panel hidden"};
        });
        tools->BindAction("cancel",[](OpNode&, const OpNode::Arguments&) { return PathTool("cancel"); });
        bind("save","Save map",false,[]{return PathTool("save");});
        bind("rocks","Space Rocks",true,Play);
        bind("advanced","Advanced  F10",true,[]{ Show(false); return OpNode::Result{true,"F10 returns to Studio"}; });
        tools->BindAction("sample",[](OpNode&,const OpNode::Arguments& args) -> OpNode::Result {
            if (!args.empty()) return {false,"Unexpected arguments"};
            return SampleClip();
        });
        UpdateTimeline();
        Show(true);
    }
}
