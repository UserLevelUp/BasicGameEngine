# Window status for menu-driven games

Trace-id: consumer bge.ui.menu.status
Trace-id: consumer bge.ui.menu.new-game

[Issue #31](https://github.com/UserLevelUp/BasicGameEngine/issues/31) · [Draft PR #32](https://github.com/UserLevelUp/BasicGameEngine/pull/32) · [Try Orbit Rush](create-a-space-game.md)

## What the windows show

- The native editor keeps the last menu result at the bottom next to the renderer, frame rate, instance count and privilege. The controller identifies the action it sent to the game loop. A rejected action gets a failure message. Compact layouts receive a hint in Studio or an action result in the authoring workspace.
- The game editor shows layout changes and validation errors in the dialog. After Save, the status bar names the file. The command label retains the path.
- Save & Play opens a separate player. Its title shows the game, renderer and current state. Ready includes the start key. Playing includes the wave. Paused and Game over have their own labels. The existing score, lives and wave HUD stays on the playfield.
- The launching editor tracks its own players, including if more than one is running. The Players count is separate from the shared session's Instances count. After exit, the editor shows which player closed. Only the latest status is displayed.

![The native worker after saving Orbit Rush](bge.ui.menu.status.preview.png)

## Ownership and verification

The render loop publishes a frame count through an atomic counter. The window thread updates the native status bar on menu actions and a one-second timer. FPS measures the local game loop, so a controller without a render loop can show zero. The timer samples instance count under the coordination mutex and title state under the local simulation mutex. Both reads are nonblocking and release the lock before updating controls. The editor checks process handles without waiting. Closing the editor releases those handles and leaves independent players running.

| Warp slice | Test evidence |
| --- | --- |
| feedback | [Menu tests](../tests/node-menu-live.jl) read the visible controller status after Add ball and check failure feedback for a stale selection. |
| player | [Creation tests](../tests/game-creator-live.jl) read the native window title before and after Enter. The player has no editor menu. |
| lifecycle | The same tests check the saved filename, player count, close notice and the separate replay of a revised wave. |
| renderers | Both Debug x64 builds exercise default DX12 and explicit DX11. The checks read native window text, including FPS, instance and privilege fields. |

On a Windows desktop, follow the [build and test instructions](bge.ui.menu.new-game.current.md#verification) and run `recur warp slices bge.ui.menu.status`. The save checks wait for the modal dialog to finish before opening the replaced file.

Both checkouts passed 102 menu checks, 84 creation and status checks, and 32 live Fuzzball checks. Native tests passed 66/66 in the review branch and 64/64 in the source checkout. The Studio suite passed 133/133 on an isolated rerun after the first simulated toolbar click missed. A separate first-run harness failure came from opening the game file during replacement. The updated check waits for the modal editor to release the parent window before reading.
