# Engine menu

Trace-id: consumer bge.ui.menu.editor
Trace-id: consumer bge.ui.menu.opnodes

[Issue #25](https://github.com/UserLevelUp/BasicGameEngine/issues/25) and [frame-step regression #26](https://github.com/UserLevelUp/BasicGameEngine/issues/26) are tracked by [draft PR #28](https://github.com/UserLevelUp/BasicGameEngine/pull/28). The [OpNode contract in #27](https://github.com/UserLevelUp/BasicGameEngine/pull/27) is the prerequisite. The two warp bubbles carry separate acceptance records.

## Bar

Launch a regular scene editor from the repository root.

```powershell
.\BasicGameEngine\x64\Debug\BasicGameEngine.exe --worker bge.game-loop --session editor
```

Launch a controller and game-loop worker together to use the same commands across windows.

```powershell
.\BasicGameEngine\x64\Debug\BasicGameEngine.exe --launch-worker bge.game-loop --show-workers --session workspace
```

DX12 is the default. Add `--renderer dx11` to exercise DX11. Alt+N opens a temporary menu, including in compact editor layouts. Player mode keeps the game viewport free of editor menus.

![Physics menu in the DX12 worker](bge.ui.menu.editor.preview.png)

| Menu | Contents |
| --- | --- |
| File | Begin an authoring session, save or package it, exit |
| Edit | Undo deletion, mark or delete marked objects, clear selection, edit the selected object's transform |
| Scene | Add a ball, create a group while paused, list groups |
| Animation | Start, stop or advance a single frame |
| Physics | Open a dedicated marble demo, enable collisions, inspect or hide contacts, remove an active wall |
| Game | Launch game examples and access the current module's controls |
| View | Scene and Inspector panels, current DirectX backend and display commands |
| Tools | Active sprite, audio and workspace contributions |
| Window | Controller actions for launching, docking, tiling and detaching workers |
| Help | Keyboard controls, command help and About |

## Controller workspace

Open **Window → Dock running panels** to bring the active workers into the controller. Use **View → Scene and Inspector** to edit the selected object. The [workspace guide](bge.ui.menu.designer.current.md) covers the OpNode commands, feature switches and per-panel status.

## Steer a ball

In **Basic Balls**, click the ball to select it. Hold the left mouse button on the white arrow tip, even inside the ball. Sweep to turn and pull farther out to go faster. You can keep steering during playback. Release to keep the last velocity. **Edit → Velocity arrow** controls whether this gesture is available to a player and whether it can change speed.

For keyboard edits, stop playback and click the ball again. Use **↑/↓** to choose Translate, Resize or Rotate and **←/→** to change the step size. In Rotate, **A/D** turn the vector and **W/S** adjust speed. See [mouse and keyboard controls](bge.ui.menu.velocity.current.md) or open **Help → Keyboard controls**.

## Dispatch

[BgeNodeMenuHost.inl](../BasicGameEngine/include/BgeNodeMenuHost.inl) reads live state as the user opens a menu and rechecks availability and target identity on selection. The native window handler forwards numeric IDs. The owning OpNode dispatches the command. In the command bar, try `menu list`, `menu run scene.add`, `menu run object.resize` and `menu run physics.demo`. The list is written to BasicGameEngine.log. The worker also accepts `opnode menu.scene.step run`. Existing workbench commands respect rebind, removal and disablement. Future loaded modules can register through [the contribution contract](bge.ui.menu.opnodes.current.md). No store, purchasing or plugin loading was added.

## Step

In the older checkout, stepping immediately after stop could block the window thread on the renderer's mutex. The render-thread queue in #15 is also used in the source checkout. The live test sends the command, waits for exactly one completed step in the log and continues issuing other commands. A queued command is acknowledged before its frame completes.

## Controller

[BgeNodeMenuBridge.inl](../BasicGameEngine/include/BgeNodeMenuBridge.inl) requests a fresh game-loop menu over a bounded window-message exchange. The controller copies worker records once per refresh with a 10 ms mutex wait limit. It releases the mutex before process or window calls. Only display values and opaque tickets cross the menu bridge. The worker validates its PID, the current ticket and the target identity before dispatch. The controller never executes a missing worker's command locally. Opening another controller menu invalidates the previous tickets.

The bridge accepts up to 1,000 entries. IDs, groups and labels are limited to 95, 79 and 159 UTF-8 bytes respectively on this transport. Oversized entries are omitted from the remote view. Other workers have window-management actions. The game-loop worker currently supplies the remote editor actions. The existing instance registry, slot layout and game saves are unchanged.

## Renderer and integration evidence

Build the solution using Debug x64 in Visual Studio 2026 or its developer shell.

```powershell
MSBuild.exe BasicGameEngine.sln /m /p:Configuration=Debug /p:Platform=x64
vstest.console.exe x64\Debug\BasicGameEngine_UnitTest.dll /Platform:x64
julia tests/node-menu-live.jl
julia tests/fuzzball-live.jl
recur warp slices bge.ui.menu.opnodes
recur warp slices bge.ui.menu.editor
```

[The menu witness](../tests/node-menu-live.jl) exercises real Win32 menus and messages. In each checkout, 72 worker checks cover the two renderers and command equivalence, 13 checks cover the controller, selection changes and worker exit, and 10 cover compact layouts and the menu-free player. The original checkout uses its existing authoring workspace. The PR stack uses Studio.

All 61 native checks passed in the source checkout. All 63 passed in the review branch, which includes two additional OpNode tests. Both passed 32 Fuzzball live checks. The Studio suite passed 133 checks on an isolated rerun after an initial path-toolbar click missed its target. The separate external coordination suite was outside these gates.
