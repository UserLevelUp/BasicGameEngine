# Controller workspace and game authoring

Trace-id: consumer bge.ui.menu.designer

[Issue #39](https://github.com/UserLevelUp/BasicGameEngine/issues/39) builds on the [velocity arrow and gameplay controls](bge.ui.menu.velocity.current.md).

## Try it

Start the x64 Debug controller from the repository root. It uses DirectX 12 by default. The inspector and docking switches are under **Tools → Features**.

```powershell
.\BasicGameEngine\x64\Debug\BasicGameEngine.exe --session panels --launch-worker bge.game-loop --show-workers
```

1. In the controller, launch **Sound** from its row or **Window → Sound → Launch**. Wait until both workers show as running.
2. Select **Window → Dock running panels**. Each worker keeps its process, scene data, input and status. The strip above the controller status bar switches between the dashboard and individual panels. **Tile** shows the docked workers together. **Undock all** restores their standalone windows and menus.
3. Select **Game Loop** on the strip. Choose **View → Scene and Inspector**. The Inspector sits beside the game in a wide workspace. It floats when it cannot fit, or when the worker is standalone.
4. Click **Add ball**. Set X and Y to 240, radius to 28, velocity X to 40 and velocity Y to 0. Enter `36B6A8` in Color. Leave **Velocity arrow** on **Editor only**. Choose **Show command** if you want to review the generated command, then **Apply**.
5. Try **Step frame**, then **Start**. Drag the short white tip to steer. Stop to edit the fields again. **Reload** discards an unapplied draft. Closing the Inspector with [unsaved changes](bge.ui.panels.current.md) lets you keep editing or choose **Discard** to close.

**Window** also has a submenu for each running worker. Use **Dock** or **Undock** to move it independently. Docking works with the six registered controller roles in the same session. A different DPI awareness context, an unavailable window or a nonresponsive process may prevent docking. Regular controller shutdown still closes its managed workers.

## Status and ownership

The controller reports its own operation, docked count and session information. Game Loop shows the renderer, mode and selected object. Sound shows the active sound slot and whether a WAV buffer is loaded. Other workers identify their role. The Inspector shows the active group and object count, draft conflicts and validation results.

The Inspector edits the active Basic Balls group. Live preview updates the values but keeps the form read-only. Game-owned scenes and specialized tools can be inspected without exposing object edits. Published players do not register the designer. Changing a feature setting applies to both UI and command access. Existing panels can always be undocked.

## Control the same OpNodes from automation

Send the following commands to the game-loop worker. The controller accepts the same commands prefixed with `game-loop: `. The worker writes OpNode results to `BasicGameEngine.log` under `[BgeOpNode]`. The success or failure acknowledgement uses the existing worker message protocol.

```text
menu run scene.add
opnode designer describe
opnode designer inspect
```

The inspection result is a JSON object with `mode`, `group` and `objects`. Copy the current object's `id` and `rev` values from that result. Replace the placeholders below. Select a different object first if needed.

```text
opnode designer select <id>
opnode designer set <id> <rev> x=240 y=240 radius=28 vx=40 vy=0 rgb=36B6A8 arrow=editor
opnode designer inspect
menu run scene.step
menu run scene.play
menu run scene.stop
```

Each edit names only the fields it changes. A stale ID, changed selection, outdated revision, invalid field or out-of-bounds placement rejects the whole edit. Inspect again before retrying. IDs belong to one running worker and one slot lifetime. This edits the live scene. Save or package games through their existing project tools.

The controller command bar accepts `menu run dock.all`, `menu run dock.tile`, `menu run dock.home` and `menu run dock.detach-all`. For a single worker use `menu run dock.attach.bge.game-loop`, `menu run dock.focus.bge.game-loop` or `menu run dock.detach.bge.game-loop`. Use `menu list` to discover the available actions.

## Verification

The Debug x64 run passed 89 controller checks and 78 Inspector checks. The six-worker test used DX12. Game Loop and Sound ran together on both DX12 and DX11. The checks verified window parents, menu restoration, independent status bars, stale target rejection, live input, feature settings and automatic Inspector layout at two window sizes.

The [docking checks](../tests/dock-live.jl) exercise process ownership, menu forwarding, independent status bars, workspace resizing, detaching, feature flags and recovery after a worker exits. The [designer checks](../tests/designer-live.jl) cover the UI, command preview, snapshot revisions, stale selection, invalid multi-field edits and gameplay isolation.

```powershell
julia tests/dock-live.jl
julia tests/designer-live.jl
julia tests/velocity-arrow-live.jl
```
