# Design keys

Trace-id: defines bge.ui.shortcuts
Trace-id: consumer bge.studio.kinematics.workspace
Trace-id: consumer bge.ui.menu.velocity

[Issue #43](https://github.com/UserLevelUp/BasicGameEngine/issues/43) adds a separate Windows process that shows the last editor action. It starts on demand. It has its own window and does not take keyboard focus.

![The floating window shows Ctrl+S, Save, and the Studio context](bge.ui.shortcuts.png)

## Try it

1. Start `BasicGameEngine.exe --studio`. Press **P**, click the map to add a point, then press **Ctrl+S**. A click-through overlay shows **Save** for about two seconds. The action reflects the accepted command. A rejected save cannot produce a Save card.
2. Press **F9** to float the window. Drag its title bar to place it beside your editor. The last action stays visible. Press **F9** again to hide it and once more to restore the overlay. Use **F9** outside text entry fields.
3. With the initial Studio toolbar showing, press **K** for [3D Kinematics](bge.studio.kinematics.current.md). In the panel, **F6** plays or pauses and **F7** steps a pose. Drag the gold ankle ring or orbit the view to see the applied gesture. In the Studio toolbar itself **F6** still opens the animation example.
4. In a Basic Balls design session, select a ball with **1**, cycle modes with **Up** or **Down**, and adjust it with **W A S D**. The same **D** key can move, grow or turn the object. **Left** and **Right** change step size. Drag the vector tip to change direction and speed. The window reports the gesture on release.

In the standard Game Loop editor use **View → Shortcut overlay**, **Float shortcut window** or **Hide shortcuts**. The equivalent menu commands below are available to automation. Prefix each with `game-loop: ` in the controller.

```text
menu run shortcuts.overlay
menu run shortcuts.float
menu run shortcuts.off
```

## What crosses the process boundary

The editor selects a label for a handled design action, including Studio tools, selected-object edits, deletion and undo, animation transport and the 3D preview. This is a per-worker display of the latest action. It has no history, raw key hook, typed content, file names or command arguments. Player controls and gameplay steering arrows do not publish actions. Switching to gameplay hides the display on the worker's next status tick. Display mode lasts for that worker session.

The helper opens a read-only mapping keyed by the session and worker PID and watches the owner process handle. A named mutex guards the copy between two fixed-size slots. The writer updates the inactive slot before publishing its index. A sequence number distinguishes changes within one clock tick. The editor releases the object lock before publication and uses a zero-timeout mutex attempt. If the reader is busy the newest notice replaces any older pending update. A close event lets the editor reopen the tool immediately. The helper owns no game state or rendering device.

## Verification

Run `julia tests/design-keys-live.jl` after building the Debug x64 solution. Set `BGE_GUIDE_DIR` to an existing output directory to capture the floating Save card. Inspect the two evidence records with `recur warp slices bge.ui.shortcuts`.

- **channel** covers a separate process and window, nonactivation, click-through overlay styles, timeout, two simultaneous sessions, close and reopen, and cleanup when the game worker stops.
- **actions** covers the editor's map save, object selection, vector drag, mode changes, 3D camera and transport keys, text entry, mode cycling and transition to gameplay.

The Windows Debug x64 run passed **115 of 115** design key assertions on the default DX12 renderer and the explicit DX11 override combined. The test checked that **Ctrl+S** created one map in an isolated working directory and that the floating window showed the fixed action label. The [kinematics suite](../tests/kinematics-live.jl) passed **158 of 158** assertions, including opening the 3D editor with **K** and dragging the ankle.
