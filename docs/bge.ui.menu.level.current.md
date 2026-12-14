# Build a pressure puzzle from the main menu

Trace-id: consumer bge.ui.menu.level
Trace-id: consumer bge.physics.fuzzball.footfall

[Issue #35](https://github.com/UserLevelUp/BasicGameEngine/issues/35) · [Draft PR #36](https://github.com/UserLevelUp/BasicGameEngine/pull/36) · [Two-room example](level/Game-Lumen-Vault.bgelevel)

## Choose your tools

Double-click BasicGameEngine.exe. The main menu defaults to all installed tools. Under **Tools → Features**, check the groups you use. Changes apply to the controller and scene editor and persist in the MenuFeatures section of %LOCALAPPDATA%\BasicGameEngine\settings.ini. Each editor keeps its own current project. Changes to these menu preferences leave the simulation and existing game files intact.

| Selection | Where to use it |
| --- | --- |
| Start scene worker on launch | On the next desktop launch a minimized game loop supplies live editing actions. Bring it forward from Window → Game Loop → Show window. With automatic startup off, use File → Start game loop. |
| Level designer | File → New Level Game, File → Open Level Game and the Level menu |
| Space Rocks projects | File → New Game and Open Game, followed by Game → Edit Layout, settings and play for the open project |
| Fuzzball collisions | Physics → New marble demo and collision controls for the basic scene |
| Footfall demo | Physics → Footfall - stone and switch |
| Sample games | Game → Load Space Rocks and the scene worker's sample actions |
| Sprite tools | Tools → Sprites when the sprite animator is active |

**Alt+N** opens the same commands as a compact popup. Active OpNodes determine which actions apply in the current scene. For example, selecting an object adds its transform commands. A named controller session can request desktop startup with `--editor --session my-session`. A bare `--session` keeps manual worker startup for automation. DX12 is the default. Use `--renderer dx11` for DX11.

## Make Lumen Vault

1. Select **New level game** on the controller or **File → New Level Game**. The first room is already playable. Choose **Blank room** to start with just a player and exit, or keep the example for this walkthrough.
2. With the map focused, tap **D** twice to highlight the cyan pressure plate. The dotted line points to the door on circuit A. **Pick tile** copies the tile's settings. Right-clicking a tile does the same.
3. Press **Delete** to remove the plate. Try **Save**. The designer tells you which room has an unmatched door. Press **Undo** or choose **Add → Pressure plate**, set circuit **A** and pressure **Toes**, then click **Place**.
4. For a second room click **Add room**. This creates a clear path for the final sprint. Use **Save & Play** to save the game under Documents\BasicGameEngine\Games and launch a separate player. To edit the included sample, open it with **File → Open Level Game** and use **Save copy** to keep the original intact.
5. Press **Enter**, tap **D** twice, then press **E**. Wait for circuit A to show **OPEN**. Walk right through the door, collect the shard and reach the exit. Press **Enter** again and walk right across the second room. At the victory screen, **Enter** replays the whole game.

![Picking up the toe plate on circuit A](level/level-designer.png)

The placement tool controls which settings appear. **Door** shows the circuit. **Pressure plate** and **Moving plate** also show pressure and timing. Other tiles need no circuit settings.

Use **WASD** or arrows in both windows. In the designer, **0–8** select the tools in Add order, **Space** paints and **Ctrl+Z** or **Ctrl+Y** undo or redo tile edits in the current room. Left-click paints immediately. The Level menu also opens the current project with a placement tool selected.

In the player, **Q** loads the heel, **E** loads the toes and **Space** returns to flat stance. **P** pauses, **R** retries the current room and **Esc** closes the player. A timed plate opens its circuit for 180 simulation ticks (2.88 seconds). A regular plate keeps it open. A moving plate changes its contact height as the player stands on it.

![The toe switch has opened the gate](level/level-play.png)

## Scope and ownership

This editor builds 12 × 8 puzzle rooms, up to eight per game, with four circuits per room. A level contains one player and one exit per room. All shards in a room must be collected before its exit opens. The validator checks structure and circuit connections. Playtest to check reachability and timing. Level files require BGE to play. General 3D scene authoring, custom scripts and standalone level packaging are outside this format.

The controller queries the worker's menu after registration and when opening a menu. Only the worker executes scene edits. The designer and its save guard run outside the simulation. A separate player loads the saved project once, advances a single board on its game loop and exchanges input and title updates under ballConfigMutex. Each planted step uses the existing eight Footfall probes against a local support surface. Movement between cells uses grid rules. Saving another edit does not alter an already running game.

## Warp evidence

| Slice | Verification |
| --- | --- |
| startup | [Desktop tests](../tests/level-live.jl) inspect native menus before opening a popup, toggle features from both processes, and relaunch with selected groups and automatic startup off. |
| compose | The live test removes a required plate, checks the validation message, uses undo and redo, places a toe plate and adds another room. |
| store | The file picker reopens the saved project. A concurrent file change blocks stale overwrites. [Native tests](../BasicGameEngine_UnitTest/LevelTests.inl) cover round trips, malformed data and room limits. |
| play | Both renderers run the authored game. Flat stance leaves the plate inactive, toe pressure opens the door, and both rooms can be completed. Native tests cover heel timing, pause, traps, moving surfaces, locked exits and replay. |
| verify | The sample and screenshots above were captured during the live DX12 run. |

Both Debug x64 solution builds passed. The review branch includes Studio. The original source checkout has separate authoring changes. Native tests passed 75/75 on the review branch and 73/73 in the original checkout. The 38 startup checks and 66 live project checks passed in each. The review branch also passed the menu (102), Space Rocks (84), Footfall (140), Fuzzball (32) and Studio (133) checks.

Run from the repository root in a Visual Studio developer shell on an interactive Windows desktop.

```powershell
msbuild BasicGameEngine.sln /m /p:Configuration=Debug /p:Platform=x64
vstest.console.exe x64\Debug\BasicGameEngine_UnitTest.dll /Platform:x64
julia tests/level-live.jl
julia tests/node-menu-live.jl
julia tests/game-creator-live.jl
julia tests/footfall-live.jl
julia tests/fuzzball-live.jl
julia tests/studio-live.jl
```
