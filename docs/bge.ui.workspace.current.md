# Find your way around the game workspace

Trace-id: defines bge.ui.workspace
Trace-id: consumer bge.ui.menu.editor.controller
Trace-id: consumer bge.ui.menu.velocity

[Issue #45](https://github.com/UserLevelUp/BasicGameEngine/issues/45) covers the default Windows editor. Run `BasicGameEngine.exe` or use `--editor`. The optional compact path editor still launches with `--studio`. Standalone players keep a clean game view.

## Start a project

Choose **New level game** to [design a room with a pressure plate](bge.ui.menu.level.current.md). Choose **New Space Rocks** to [edit a space game](create-a-space-game.md). Each project type has its own Open button. **Tools → Features** changes which choices appear.

![Game workspace with project buttons, a selected Game Loop and a running sound worker](bge.ui.workspace.controller.png)

## Edit a scene

1. Find **Game Loop**. If it is stopped, click **Launch**. Choose **Dock** to bring the editor into the controller. Use the **Controller** tab to return to this page. **Focus** returns to the docked scene.
2. Choose **Scene → Add ball**. Drag the white arrow tip, including when it sits inside the ball. Choose **Play**, **Stop** or **Step** to preview the movement. The first two share a button.
3. Select **Motion**, choose an object, enter 33 for X and -42 for Y, and press **Enter**. The ball will move right and up. **Color** accepts whole RGB values from 0 to 255. If one field is invalid the other values stay unchanged.
4. In **Groups**, create a group, choose another as a ghost overlay or mark the selected object as the player.
5. Open **Inspector** for position, radius, color, velocity and arrow policy. Choose **3D Kinematics** on the controller or **3D pose** in the scene for the [leg and foot editor](bge.studio.kinematics.current.md). Both panels require a running Game Loop.

![Scene tools with a selected ball, its velocity arrow and the active mode](bge.ui.workspace.scene.png)

Use **Tab** and **Shift+Tab** to move between controls. **Enter** or **Space** activates a focused button. **Esc** returns from an edit field to the scene. Click the canvas for object keys. **F9** changes the [shortcut display](bge.ui.shortcuts.current.md) outside text fields.

## Where familiar controls went

| Task | Location |
| --- | --- |
| Choose an object | Motion or Color list, Inspector, or the number keys. **0** selects slot 10. |
| Change renderer | View → DirectX 12 or DirectX 11 |
| Check key bindings | Help → Keyboard controls |
| Choose a sound slot | Sound window or its Tools → Sound menu |
| Run sample workers | Window menu. Running samples also appear on the controller. |
| Play a sample game | Game menu. In the editor, Space Rocks actions appear only while that module is active. **Exit game** returns to the scene. |
| Run a command | Select the target window on the controller, check **Send to**, then enter the command. A worker's own command field stays local. |

The red diagnostic line in non-rendering workers is off by default. To enable it, set `show_mutex_line = true` in `bge.toml`.

## Verification

Build Debug x64 and run `julia tests/workspace-live.jl` on Windows. The [live suite](../tests/workspace-live.jl) passed 118 assertions across the default DX12 renderer and the explicit DX11 override.

- **controller** passed 40 checks for both creation dialogs, target selection, window state, docking, opening the worker Inspector and control bounds at two sizes.
- **tools** passed 78 checks for tab layouts, button and keyboard operations, valid and invalid field edits, OpNode readback, feature changes, preview, game mode isolation and **F10** transitions between compact Studio and the full editor.

The menu dispatcher resolves action IDs at use time. Native motion and color controls validate object group, slot and generation under the existing object lock. The controller sends commands to the game worker. It does not own a second simulation. Use `recur warp slices bge.ui.workspace` to review the evidence.
