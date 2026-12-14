// consumer: bge.ui.menu.opnodes
// defines: bge.ui.menu.editor
// The window thread owns the graph. Copy game state under its existing lock,
// then evaluate contributions and dispatch without holding that lock.
#include "BgeNodeMenu.h"
#include "BgePanelStyle.inl"
#include "BgeGameCreator.inl"
#include "BgeLevelDesigner.inl"
#include "BgeMenuFeatures.inl"
#include "BgeDesigner.inl"
#include "BgeKinematicsPanel.inl"

namespace ActiveMenu {
using namespace BgeNodeMenu;
static HMENU bar = nullptr;
static Node root;
static std::map<HMENU, std::string> sections;
static std::map<UINT, Item> shown;
static std::map<std::string, UINT> identities;
constexpr UINT firstId = 46000, lastId = 46999;

struct Context {
    bool marked = false, undo = false, pending = false;
    bool playing = false, selected = false, any = false, basic = false;
    bool physics = false, debug = false, wall = false;
    bool canEditArrow = false;
    BgeVelocityArrow arrow = BgeVelocityArrow::Editor;
    int slot = -1, group = -1;
    unsigned generation = 0;
    BgeActiveGameModule game = BgeActiveGameModule::None;
    std::string selection;
};
static Context state;

void SyncFeatureMenus() {
    if (!bar || !(g_isController || CurrentProcessOwnsGameLoop())) return;
    using namespace MenuFeatures;
    refresh();
    auto toggle=[](std::string group,const wchar_t* label,const char* before,bool show) {
        for (int n=0;n<GetMenuItemCount(bar);++n) {
            auto it=sections.find(GetSubMenu(bar,n));
            if (it==sections.end()) continue;
            if (it->second==group) {
                if (!show && DeleteMenu(bar,n,MF_BYPOSITION)) sections.erase(it);
                return;
            }
            if (show && it->second==before) {
                auto menu=CreatePopupMenu();
                if (menu && InsertMenuW(bar,n,MF_BYPOSITION|MF_POPUP,reinterpret_cast<UINT_PTR>(menu),label))
                    sections[menu]=group;
                else if (menu) DestroyMenu(menu);
                return;
            }
        }
    };
    toggle("Level",L"&Level","Animation",features[Levels].enabled);
    toggle("Game",L"&Game","View",features[Examples].enabled || features[Orbit].enabled);
    toggle("Physics",L"&Physics",features[Examples].enabled || features[Orbit].enabled?"Game":"View",
           features[Fuzz].enabled || features[Foot].enabled);
}

void Attach(HWND window) {
    if (g_playerRuntimeMode || !GetMenu(window)) return;
    root = BgeRoleNodes().Resolve(g_isController ? "bge.controller" : Narrow(g_workerName));
    if (!root) return;
    bar = GetMenu(window);
    sections[GetSubMenu(bar,0)] = "File";
    sections[GetSubMenu(bar,1)] = "Help";
    auto append = [](const char* name, const wchar_t* title) {
        auto menu = CreatePopupMenu();
        if (!menu) return;
        if (!InsertMenuW(bar, GetMenuItemCount(bar)-1, MF_BYPOSITION | MF_POPUP,
                         reinterpret_cast<UINT_PTR>(menu), title)) {
            DestroyMenu(menu);
            return;
        }
        sections[menu] = name;
    };
    if (CurrentProcessOwnsGameLoop() || g_isController) {
        append("Edit",L"&Edit");
        append("Scene",L"&Scene");
        append("Animation",L"&Animation");
        append("Physics",L"&Physics");
        append("Game",L"&Game");
        append("View",L"&View");
    }
    append("Tools",L"&Tools");
    if (g_isController) append("Window",L"&Window");
    SyncFeatureMenus();
    DrawMenuBar(window);
}

// Take one bounded registry snapshot for the whole controller menu. Never
// call a window or inspect a process with the coordination mutex held.
static std::map<std::wstring,WorkerSnapshot> workers;
static bool registryReady = false;

void RefreshWorkers() {
    registryReady = false;
    workers.clear();
    if (!g_sharedData || !EnsureCoordMutex()) return;
    std::array<SharedWorkerData,BGE_MAX_WORKERS> entries{};
    {
        CoordLock lock(g_coordMutex, 10);
        if (!lock.locked()) return;
        std::copy_n(g_sharedData->workers,entries.size(),entries.begin());
    }
    const auto now = GetTickCount64();
    for (const auto& entry : entries) {
        if (!entry.pid || !IsProcessAlive(entry.pid)) continue;
        auto& value = workers[std::wstring(entry.name, wcsnlen(entry.name, std::size(entry.name)))];
        if (value.running) continue;
        value.running = true;
        value.pid = entry.pid;
        value.heartbeatAgeMs = now >= entry.heartbeatTick ? now - entry.heartbeatTick : 0;
        value.window = FindWindowForProcess(entry.pid);
        value.windowVisible = value.window && IsWindowVisible(value.window);
    }
    registryReady = true;
}

WorkerSnapshot Worker(const std::wstring& role) {
    auto it = workers.find(role);
    return it == workers.end() ? WorkerSnapshot{} : it->second;
}

#include "BgeDock.inl"

void Refresh() {
    if (g_isController) { RefreshWorkers(); return; }
    if (!root || !CurrentProcessOwnsGameLoop()) return;
    Context next;
    {
        std::lock_guard<std::mutex> guard(ballConfigMutex);
        next.game = g_activeGameModule;
        next.playing = g_ballAnimationRunning;
        next.basic = !GameplayOwnsInputLocked() && FuzzHost::eligible();
        next.physics = next.basic && FuzzHost::settings.group == g_activeObjectGroupIndex;
        next.debug = next.physics && FuzzHost::settings.debug;
        next.wall = next.physics && FuzzHost::settings.wall.half.x > 0;
        next.slot = g_selectedObjectSlot;
        next.group = g_activeObjectGroupIndex;
        next.any = AnyObjectSlotVisibleLocked();
        next.undo = !g_deleteHistory.empty();
        for (const auto& o : g_objectSlots) next.pending |= o.deleteMarked && !o.isDeleted;
        if (g_objectSelectionActive && next.slot >= 0 && next.slot < BGE_OBJECT_SLOT_COUNT) {
            const auto& object = g_objectSlots[next.slot];
            next.selected = object.visible && !object.isDeleted;
            next.marked = object.deleteMarked;
            next.canEditArrow = next.selected && EditorSelectionAvailableLocked();
            next.arrow = object.velocityArrow;
            next.generation = g_fuzzRevision.generation[next.slot];
        }
    }
    next.selection = std::to_string(next.group) + "/" + std::to_string(next.slot) +
                     "/" + std::to_string(next.generation);
    state = next;
    const bool dx12 = BgeUsesDx12();
    root->SetAttribute("renderer.api", dx12 ? "directx12" : "directx11");
    root->SetAttribute("plugin.directx12", dx12 ? "enabled" : "available");
    root->SetAttribute("plugin.directx11", dx12 ? "available" : "enabled");
    root->SetAttribute("physics.fuzzball", next.physics ? "enabled" : "available");
}

void Command(const Node& owner, Item item, std::string command, Describe describe = {}) {
    Add(BgeRoleNodes(), owner, std::move(item), [command = std::move(command)] {
        std::wstring status;
        const bool ok = ExecuteCommandText(WidenUtf8(command), status);
        return OpNode::Result{ok, Narrow(status)};
    }, std::move(describe));
}

void Controller() {
    auto windows = Group(root, "Session");
    Dock::Register(windows);
    Command(windows, {"session.launch", "Window", "Launch basic game stack"}, "launch stack");
    Command(windows, {"session.history", "Tools", "Command history"}, "history");
    Command(windows, {"session.rocks", "Game", "Load Space Rocks"}, "asteroids");
    Command(windows, {"session.new", "File", "Start game loop"}, "launch game-loop",
            [](Item& i){ i.visible = registryReady && !Worker(L"bge.game-loop").running; });
    for (const auto& spec : kControllerArtifacts) {
        const std::string role = Narrow(spec.role), label = Narrow(spec.displayName);
        auto worker = Group(windows, role);
        const auto describe = [role](Item& item) {
            auto snapshot = Worker(WidenUtf8(role));
            item.target = std::to_string(snapshot.pid);
            item.enabled = snapshot.running && snapshot.window && snapshot.heartbeatAgeMs < 5000;
        };
        Command(worker, {role+".launch", label, "Launch"}, "launch "+role, [role](Item& i) {
            i.visible = registryReady && !Worker(WidenUtf8(role)).running;
        });
        Command(worker, {role+".open", label, "Show window"}, "inspect "+role, [describe](Item& i) {
            describe(i);
            i.visible = i.target != "0";
        });
        Command(worker, {role+".hide", label, "Hide window"}, "hide "+role, [describe](Item& i) {
            describe(i);
            i.visible = i.target != "0";
        });
        if (role == "bge.game-loop") {
            Command(worker, {"worker.menu", label, "Open active tools"}, role+": menu open",
                    [describe](Item& i) { describe(i); i.visible = i.enabled && Worker(L"bge.game-loop").windowVisible; });
        }
    }
}

void Simulation() {
    Designer::Register(root);
    KinPanel::Register(root);
    DesignKeys::Register(root);
    auto scene = Group(root, "Scene");
    Command(scene, {"file.new","File","Begin authoring session"}, "author start Untitled-"+std::to_string(g_currentPid),
            [](Item& i){ i.enabled = !g_authorSessionActive; });
    auto basic = [](Item& i) { i.visible = state.basic; i.target = std::to_string(state.group); };
    Command(scene, {"scene.add", "Scene", "Add ball"}, "add ball", basic);
    Command(scene, {"scene.group", "Scene", "New group"}, "group add", [basic](Item& i) {
        basic(i); i.enabled = !state.playing;
    });
    Command(scene, {"scene.groups","Scene","List groups"}, "group list", basic);
    Command(scene, {"file.save","File","Save authoring session"}, "author save",
            [](Item& i){ i.enabled = g_authorSessionActive; });
    Command(scene, {"file.package","File","Package authoring session"}, "author package",
            [](Item& i){ i.enabled = g_authorSessionActive; });
    Command(scene, {"help.keys","Help","Keyboard controls"}, "mapping");
    Command(scene, {"help.commands","Help","Command reference"}, "help");
    Command(scene, {"edit.undo","Edit","Undo deletion\tCtrl+Z"}, "undo", [basic](Item& i) {
        basic(i); i.enabled = state.undo && !state.playing;
    });
    Command(scene, {"edit.mark","Edit","Mark for deletion\tDel"}, "delete toggle", [basic](Item& i) {
        basic(i); i.enabled = state.selected && !state.playing;
        i.checked = state.marked; i.target = state.selection;
    });
    Command(scene, {"edit.commit","Edit","Delete marked objects"}, "delete commit", [basic](Item& i) {
        basic(i); i.enabled = state.pending && !state.playing;
    });
    Command(scene, {"edit.clear","Edit","Clear selection"}, "select none", [basic](Item& i) {
        basic(i); i.enabled = state.selected; i.target = state.selection;
    });
    Command(scene, {"scene.play", "Animation", "Start animation"}, "animation run", [basic](Item& i) {
        basic(i); i.enabled = state.any && !state.playing;
    });
    Command(scene, {"scene.stop", "Animation", "Stop animation"}, "animation stop", [basic](Item& i) {
        basic(i); i.enabled = state.playing;
    });
    Command(scene, {"scene.step", "Animation", "Step one frame"}, "animation step", [basic](Item& i) {
        basic(i); i.enabled = state.any && !state.playing;
    });

    auto object = Group(scene, "Selection");
    auto mode = [&](std::string id, std::string label, BgeEditMode value) {
        Command(object, {"object."+id, "Edit", label}, "mode "+id, [value](Item& i) {
            i.label += " object " + std::to_string(state.slot+1);
            i.visible = state.basic && state.selected;
            i.enabled = !state.playing;
            i.checked = g_editMode == value;
            i.target = state.selection;
        });
    };
    mode("translate","Move",BgeEditMode::Translate);
    mode("resize","Resize",BgeEditMode::Resize);
    mode("rotate","Rotate",BgeEditMode::Rotate);

    // consumer: bge.ui.menu.velocity
    auto arrow = [&](std::string key, std::string label, BgeVelocityArrow value) {
        Command(object, {"object.arrow."+key, "Velocity arrow", label}, "velocity-arrow "+key,
            [value](Item& i) {
                i.visible = state.canEditArrow;
                i.checked = state.arrow == value;
                i.target = state.selection;
            });
    };
    arrow("off", "Off", BgeVelocityArrow::Off);
    arrow("editor", "Editor only", BgeVelocityArrow::Editor);
    arrow("steer", "Play - direction only", BgeVelocityArrow::SteerOnly);
    arrow("play", "Play - direction and speed", BgeVelocityArrow::Gameplay);

    auto physics = Group(scene, "Fuzzball");
    Command(physics, {"physics.demo", "Physics", "New marble demo"}, "fuzzball demo", basic);
    Command(physics, {"physics.on", "Physics", "Enable collisions"}, "fuzzball on", [basic](Item& i) {
        basic(i); i.visible = i.visible && !state.physics;
    });
    auto active = [](Item& i) { i.visible = state.physics; i.target = std::to_string(state.group); };
    Command(physics, {"physics.off", "Physics", "Disable collisions"}, "fuzzball off", active);
    Command(physics, {"physics.debug.on", "Physics", "Show collision overlay"}, "fuzzball debug on",
            [active](Item& i) { active(i); i.visible = i.visible && !state.debug; });
    Command(physics, {"physics.debug.off", "Physics", "Hide collision overlay"}, "fuzzball debug off",
            [active](Item& i) { active(i); i.visible = i.visible && state.debug; });
    Command(physics, {"physics.wall.off", "Physics", "Remove wall"}, "fuzzball wall off",
            [active](Item& i) { active(i); i.visible = i.visible && state.wall; });
    Command(physics, {"physics.status", "Physics", "Collision status"}, "fuzzball status", active);

    auto display = Group(root, "View");
    Command(display, {"display.dx12","View","DirectX 12"}, "renderer dx12", [](Item& i){ i.checked = BgeUsesDx12(); });
    Command(display, {"display.dx11","View","DirectX 11"}, "renderer dx11", [](Item& i){ i.checked = !BgeUsesDx12(); });

    Command(display, {"display.next","View","Next resolution"}, "resolution next");
    Command(display, {"display.previous","View","Previous resolution"}, "resolution prev");

    auto games = Group(root, "Games");
    Command(games, {"games.rocks","Game","Space Rocks"}, "asteroid game");
    Command(games, {"games.inti","Game","Inti"}, "inti game");
    auto rocks = [](Item& i) { i.visible = state.game == BgeActiveGameModule::Asteroid; };
    Command(games, {"rocks.pause","Space Rocks","Pause"}, "asteroid pause", rocks);
    Command(games, {"rocks.resume","Space Rocks","Resume"}, "asteroid resume", rocks);
    Command(games, {"rocks.title","Space Rocks","Title screen"}, "asteroid title", rocks);
    Command(games, {"rocks.fire","Space Rocks","Fire"}, "asteroid fire", rocks);
    Command(games, {"rocks.hyper","Space Rocks","Hyperspace"}, "asteroid hyperspace", rocks);
    Command(games, {"rocks.hud","Space Rocks","HUD"}, "asteroid hud", rocks);
    Command(games, {"rocks.help","Space Rocks","Controls"}, "asteroid commands", rocks);
    Add(BgeRoleNodes(),games,{"play.exit","Game","Exit game to editor"},[]()->OpNode::Result{
        ActivateExclusiveGameModule(BgeActiveGameModule::None,true);
        std::wstring status;
        StopAnimationState(status);
        SyncBallControls();
        SetFocus(g_hWnd);
        return {true,"Returned to scene"};
    },[](Item& i){ i.visible=state.game!=BgeActiveGameModule::None; });
    Command(games, {"inti.title","Inti","Title screen"}, "inti title",
            [](Item& i){ i.visible = state.game == BgeActiveGameModule::Inti; });
    Command(root, {"audio.status","Audio","List sounds"}, "sound status", [](Item& i) {
        i.visible = root->GetAttribute("plugin.bge.piece.audio") == "enabled";
    });
}

// Project existing manager-owned bindings, including enabled flags and
// rebindings. The adapter remains a generic view.
void Bindings(const std::shared_ptr<BgeUiWindowMgr>& manager, const Node& owner,
              const std::string& group, const std::string& prefix, const std::string& route) {
    for (const auto& action : manager->Snapshot().actions) {
        const auto id = action.id;
        if (id == "command.run" || id == "dropdown.status") continue;
        auto label = group;
        if (group.empty()) {
            if (id.find("res.") == 0 || id == "button.resolution-status") label = "View";
            else if (id.find("sprite.") == 0) label = "Sprites";
            else label = "Tools";
        }
        Command(owner, {prefix + id, label, action.label}, route + id, [manager,id](Item& i) {
            BgeUiActionViewModel current;
            i.enabled = manager->Resolve(id, current) && current.target == "local";
            if (i.group == "Sprites" && root->GetAttribute("plugin.bge.piece.sprite-sheet-animator") != "enabled")
                i.visible = false;
            if (i.enabled) i.target = current.command;
            else {
                const auto model = manager->Snapshot();
                i.visible = i.visible && std::any_of(model.actions.begin(),model.actions.end(),
                    [&](const auto& action){return action.id==id;});
            }
        });
    }
}

void Initialize() {
    if (!root || !bar) return;
    if (g_isController || CurrentProcessOwnsGameLoop()) {
        GameCreator::Register(root);
        LevelDesigner::Register(root);
        MenuFeatures::registerItems(root);
        Add(BgeRoleNodes(),root,{"physics.footfall","Physics","Footfall - stone and switch"},FootHost::launch);
    }
    if (g_isController) Controller();
    else if (root->GetAttribute("runtime.game-loop") == "enabled") Simulation();
    if (auto studio = BgeRoleNodes().Resolve("studio"))
        Bindings(Studio::panel,studio,"Studio","studio.","opnode studio ");
    if (CurrentProcessOwnsGameLoop()) Bindings(g_uiWindowManager,root,"","ui.","ui-action run ");
    if (CurrentProcessOwnsSoundLoop()) {
        for (int n=1; n<=10; ++n)
            Command(root, {"sound."+std::to_string(n), "Sound", "Slot "+std::to_string(n)},
                    "sound-slot "+std::to_string(n), [n](Item& i) { i.checked = g_activeSoundSlot == n-1; });
    }
    if (!g_isController && !CurrentProcessOwnsGameLoop() && !CurrentProcessOwnsSoundLoop())
        Command(root, {"role.help","Worker","Available commands"}, "help");
    Refresh();
}

#include "BgeNodeMenuBridge.inl"

std::vector<Item> Items() {
    Refresh();
    auto list = Snapshot(BgeRoleNodes(),root);
    AppendWorker(list);
    list.erase(std::remove_if(list.begin(),list.end(),[](const Item& i) {
        return !MenuFeatures::allows(i.id);
    }),list.end());
    return list;
}

static void CompactResult(bool ok,const std::wstring& message) {
    if (g_studioVisible) Studio::Hint(message);
}
#include "BgeWindowStatus.inl"

static bool Invoke(const Item& item, std::wstring& status) {
    if (!MenuFeatures::allows(item.id,true)) {status=L"Feature disabled";return false;}
    static bool busy = false;
    if (busy) { status = L"Menu action already running"; return false; }
    busy = true;
    struct Reset { bool& flag; ~Reset(){ flag=false; } } reset{busy};
    Refresh();
    if (g_isController && item.id.rfind("remote.",0)==0) {
        if (!item.enabled) { status=L"Disabled worker action"; return false; }
        return SendControllerCommandToWorker(L"bge.game-loop", L"menu invoke "+WidenUtf8(item.target),status);
    }
    const auto result = Run(BgeRoleNodes(), item);
    status = WidenUtf8(result.message);
    LogRendererMessage("[bge.ui.menu.opnodes] role="+root->GetName()+" action="+item.id+
                       " result="+(result.ok ? "ok" : "rejected")+" "+result.message);
    return result.ok;
}

bool Execute(const Item& item, std::wstring& status) {
    const bool ok=Invoke(item,status);
    auto text=status.empty()?WidenUtf8(item.label):status;
    if (item.id.rfind("remote.",0)==0 && !status.empty())
        text=WidenUtf8(item.label)+L" | "+status;
    if (ok && (item.id=="project.new" || item.id=="project.settings" ||
               item.id=="project.open" || item.id=="project.layout") && status.rfind(L"Saved ",0)==0)
        text=L"Saved "+GameCreator::current.path.filename().wstring();
    Report(ok,text);
    return ok;
}

bool Choose(UINT id) {
    if (id < firstId || id > lastId || !bar) return false;
    auto it = shown.find(id);
    if (it == shown.end()) return true;
    const auto item = it->second;
    std::wstring status;
    const bool ok = Execute(item,status);
    const auto command = L"menu run " + WidenUtf8(item.id);
    if (!g_isController) {
        if (ok && item.id.rfind("project.",0)!=0) RecordWorkerCommandHistory(command);
        SendWorkerTelemetry(ok ? L"command" : L"command-failed",command,status);
    }
    SetCommandStatus(status);
    return true;
}

// Native handles stay on the UI thread. An ID is never reassigned to a
// different action when the visible tree changes during a menu loop.
std::string Section(const std::string& group) {
    for (const auto& entry : sections) if (entry.second == group) return group;
    if (g_isController) for (const auto& spec : kControllerArtifacts)
        if (group == Narrow(spec.displayName)) return "Window";
    if (group == "Velocity arrow") return "Edit";
    if (group == "Space Rocks" || group == "Inti") return "Game";
    return "Tools";
}

void Fill(HMENU menu, const std::string& section, const std::vector<Item>& items) {
    bool resource = section == "File" || section == "Help";
    // Retain the original Exit and About commands at the bottom.
    while (GetMenuItemCount(menu) > (resource ? 1 : 0))
        if (!DeleteMenu(menu,0,MF_BYPOSITION)) return;
    std::map<std::string,HMENU> branches;
    UINT position = 0;
    for (const auto& item : items) {
        if (Section(item.group) != section) continue;
        HMENU target = menu;
        if (item.group != section) {
            auto& branch = branches[item.group];
            if (!branch) {
                branch = CreatePopupMenu();
                if (!branch) continue;
                if (!InsertMenuW(menu,position,MF_BYPOSITION|MF_POPUP,reinterpret_cast<UINT_PTR>(branch),
                                 WidenUtf8(item.group).c_str())) {
                    DestroyMenu(branch); branch = nullptr; continue;
                }
                ++position;
            }
            target = branch;
        }
        auto it = identities.find(item.id);
        if (it == identities.end()) {
            if (identities.size() > lastId-firstId) continue;
            it = identities.emplace(item.id,firstId+static_cast<UINT>(identities.size())).first;
        }
        shown[it->second] = item;
        const UINT flags = MF_BYPOSITION | MF_STRING | (item.checked ? MF_CHECKED : 0) |
                           (item.enabled ? 0 : MF_GRAYED);
        InsertMenuW(target,target == menu ? position++ : static_cast<UINT>(-1),
                    flags,it->second,WidenUtf8(item.label).c_str());
    }
    if (resource && position) InsertMenuW(menu,position,MF_BYPOSITION|MF_SEPARATOR,0,nullptr);
    if (section=="Game" && !position && MenuFeatures::features[MenuFeatures::Orbit].enabled) {
        auto id=identities.find("project.new");
        if (id!=identities.end()) {
            AppendMenuW(menu,MF_STRING,id->second,L"New Space Rocks game...");
            return;
        }
    }
    if (!resource && !position) AppendMenuW(menu,MF_GRAYED,0,g_isController ?
        L"Open Game Loop from Window" : L"Unavailable in this mode");
}

void Populate(HMENU menu) {
    if (!bar || (menu && !sections.count(menu))) return;
    const auto items = Items();
    for (const auto& section : sections)
        if (!menu || section.first == menu) Fill(section.first,section.second,items);
}

// Populate the native bar once the worker publishes its live OpNodes, even
// before the first menu is opened. Never rebuild an active popup.
void RefreshDesktop() {
    if (!bar || expecting || (!g_isController && !CurrentProcessOwnsGameLoop())) return;
    GUITHREADINFO info{sizeof(info)};
    if (!GetGUIThreadInfo(GetCurrentThreadId(),&info) || (info.flags&GUI_INMENUMODE)) return;
    // The same settings file can be changed by a different editor process.
    if (MenuFeatures::changed()) {
        SyncFeatureMenus();
        Workspace::layout();
        Populate();
        DrawMenuBar(g_hWnd);
    }
    if (!g_isController || !g_desktopLaunch) return;
    static DWORD connected=0;
    RefreshWorkers();
    if (!registryReady) return;
    auto scene=Worker(L"bge.game-loop");
    DWORD pid=scene.running && scene.window && scene.heartbeatAgeMs<5000?scene.pid:0;
    if (pid==connected) return;
    auto items=Items();
    if (pid && std::none_of(items.begin(),items.end(),[](const Item& i){return i.id.rfind("remote.",0)==0;}))
        return;
    for (const auto& section:sections) Fill(section.first,section.second,items);
    connected=pid;
}

constexpr UINT openMessage = WM_APP + 83;
void Open(HWND window) {
    if (!bar) return;
    auto popup = CreatePopupMenu();
    if (!popup) return;
    const auto items = Items();
    for (int k=0; k<GetMenuItemCount(bar); ++k) {
        auto it = sections.find(GetSubMenu(bar,k));
        if (it == sections.end()) continue;
        auto branch = CreatePopupMenu();
        if (!branch) continue;
        Fill(branch,it->second,items);
        if (!GetMenuItemCount(branch) ||
            !AppendMenuW(popup,MF_POPUP,reinterpret_cast<UINT_PTR>(branch),WidenUtf8(it->second).c_str()))
            DestroyMenu(branch);
    }
    POINT pt{12,8};
    ClientToScreen(window,&pt);
    SetForegroundWindow(window);
    UINT selected = TrackPopupMenuEx(popup,TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN,
                                     pt.x,pt.y,window,nullptr);
    DestroyMenu(popup);
    if (selected) Choose(selected);
}

bool Route(const std::vector<std::wstring>& args, std::wstring& status) {
    if (!bar || GetCurrentThreadId()!=GetWindowThreadProcessId(g_hWnd,nullptr)) {
        status = L"Menu unavailable in this window"; return false;
    }
    if (args.size()==1 || (args.size()==2 && args[1]==L"open")) {
        status = L"Active nodes";
        return PostMessageW(g_hWnd,openMessage,0,0)!=0;
    }
    if (args.size()==4 && args[1]==L"invoke" && CurrentProcessOwnsGameLoop()) {
        if (args[2]!=std::to_wstring(g_currentPid)) { status=L"Worker changed"; return false; }
        const auto found = std::find_if(published.begin(),published.end(),[&](const auto& entry){
            return args[3]==std::to_wstring(entry.first);
        });
        if (found==published.end()) { status=L"Menu changed. Reopen it."; return false; }
        const Item item = found->second;
        const bool ok = Execute(item,status);
        if (ok && item.id.rfind("project.",0)!=0) RecordWorkerCommandHistory(L"menu run "+WidenUtf8(item.id));
        return ok;
    }
    auto list = Items();
    if (args.size()==2 && args[1]==L"list") {
        std::string ids;
        for (const auto& item:list)
            ids += " " + item.id + (item.enabled ? (item.checked ? "[checked]" : "") : "[disabled]");
        LogRendererMessage("[bge.ui.menu.opnodes] list"+ids);
        status = std::to_wstring(list.size())+L" actions | Alt+N opens the menu | IDs in BasicGameEngine.log";
        return true;
    }
    if (args.size()==3 && args[1]==L"run") {
        auto id = Narrow(args[2]);
        for (const auto& item:list) if (item.id==id) return Execute(item,status);
        status = L"Inactive or unknown node action"; return false;
    }
    status = L"menu open | menu list | menu run <id>";
    return false;
}
} // namespace ActiveMenu
