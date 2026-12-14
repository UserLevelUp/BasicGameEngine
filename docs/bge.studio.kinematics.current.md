# 3D kinematics alongside a 2D map

Trace-id: defines bge.studio.kinematics
Trace-id: consumer bge.physics.fuzzball.footfall
Trace-id: consumer bge.ui.menu.designer.dock

[Issue #41](https://github.com/UserLevelUp/BasicGameEngine/issues/41) adds a single leg preview to the game worker. Opening an editor must preserve the map, simulation settings and input bindings. The game loop publishes one pose for all views. A camera move has no authority over playback or pose edits.

## Try it

The map stays in 2D by default. This tool is available in the editor with either renderer. Launch Studio from the repository root after building Debug x64.

```powershell
.\BasicGameEngine\x64\Debug\BasicGameEngine.exe --studio
```

1. Click **Add points**, place two points, choose **Connect**, then click the points in travel order. Press **Esc** to finish placing links. Existing Inti maps work too. Without a path, the panel uses a sample route.
2. Click **K 3D Kinematics** beside **Try animation**, or press **K** on that toolbar. In the standard editor or controller, use **View → 3D Kinematics** with Game Loop running. **Tools → Features → 3D Kinematics** controls availability.
3. Choose **Play** and watch the cyan diamond follow the selected path. **Next path** switches edges. The panel reports the root's world X and Z, frame and recording time. The controller keeps its own session status. In the panel, **F6** toggles playback and **F7** advances one pose. Use **F9** to change the [design key display](bge.ui.shortcuts.current.md).
4. Pause. Select frame **25** using the page arrows and numbered cells. Choose **Side** and drag the gold ankle ring upward. The knee bends, the foot lifts and the eight compression readings fall to zero. **Reset pose** restores this frame. A star marks an edited frame.
5. Choose **Orbit** and drag the background. **Foot detail** zooms in. In **Front**, ankle drags hold X constant. **Top** holds height constant. **Side** holds Z constant. In Orbit, the drag plane passes through the ankle at its original view depth.
6. Try **FK / Joint angles**. Enter 25, 48 and 12, then **Apply pose**. Switch to **IK / Ankle target** to see the resulting coordinates. An unreachable goal displays the constrained leg and a separate target.

![The 3D Kinematics panel showing frame 25, the leg, two contact surfaces and the ten-cell timeline](bge.studio.kinematics.png)

With Game Loop docked, the panel fits beside it when space allows. Use **Float** to keep it separate and **Dock** to resume automatic docking. A standalone worker opens a floating tool window. Moving the panel preserves the selection, timeline and pose. Closing it stops the preview and removes the map marker. Pose edits last for this worker session. **Save map** continues to save the original 2D map format.

## Reproduce an edit with OpNodes

In the worker command bar run the following. In the controller, prefix each line with `game-loop: `.

```text
menu run kinematics.open
opnode kinematics view side
opnode kinematics transport seek 25
opnode kinematics inspect
```

Read the JSON logged under `[BgeOpNode]`. Wait for `ready` to be true. Substitute the returned `actor` and `rev` for the placeholders before sending the next command.

```text
opnode kinematics pose <actor> <rev> ik 45 210 20
opnode kinematics inspect
```

Use a fresh inspection for each edit. Other pose forms are `fk 25 48 12` and `reset`. Transport also accepts `step`, `play`, `pause` and `edge N`. Frames and edges start at one. An edge of zero in the response indicates the sample route. Edits during playback, obsolete revisions, previous window lifetimes and replaced map paths are rejected. A conflicting draft stays visible until **Reload**.

## Coordinate and ownership contract

- Each normalized map axis spans 10,000 mm in the preview. Right maps to X and down maps to Z. Y is height. Each of the 51 samples advances the root along one selected edge. World ankle coordinates follow the route heading. The camera follows the leg in its local coordinate system.
- The reference clip supplies eight local foot probes with 16 ms spacing. Playback displays one sample every 96 ms. Stone and switch are the original local Footfall fixture. They do not sample a terrain mesh. The readings are compression in mm, peak tangential speed in mm/s and the longest current contact in ms. Colors visualize compression.
- The demonstration uses two 430 mm segments. Hip flexion ranges from −60 to 115 degrees, knee flexion from 0 to 145 and lateral tilt from −50 to 50. FK sets those angles. IK solves for the ankle in local mm. Editing a pose moves the probes with the ankle while retaining the recorded sole orientation. The tool covers a single chain and one path at a time.
- The optional `BgeReadMapEdgeV1` DLL export copies a resolved pair of endpoints and a generation under the runtime object mutex. Version 4 modules without that export still load and use the sample path. The marker goes into a temporary geometry upload shared by DX11 and DX12. The Windows inspector draws the projected rig with GDI.
- The game loop takes a short locked snapshot, solves outside the lock, checks the route and revision and publishes a complete immutable frame. The dialog timer reads that frame. Scrubbing recomputes dwell from the start of the clip. Sequential playback reuses the prior contact history.

## Verification

1. **rig** · [Native math checks](../tests/kinematics-check.cpp) passed with MSVC and precise floating point. The suite compared 51 recorded frames with exhaustive Footfall contacts, checked 945 FK/IK round trips, four camera projections, limits, seek history, map heading and lifting a loaded foot.
2. **owner** · [Live checks](../tests/kinematics-live.jl) passed 158 assertions across DX12 and DX11 in Debug x64. They exercised two live Inti edges, frame and actor revisions, stale draft recovery, path changes and byte-identical map saves before and after editing.
3. **workspace** · The same live suite opened compact Studio with **K**, dragged the ankle with Windows messages, verified zero remaining contacts and checked that changing cameras preserved the inspected pose. [Controller checks](../tests/dock-live.jl) passed 107 assertions including float, step and reattach on both renderers.

```powershell
.\tests\kinematics-check.ps1
julia tests/kinematics-live.jl
julia tests/dock-live.jl
```

Use `recur warp slices bge.studio.kinematics` for recorded progress and `recur trace-id bge.studio.kinematics --scope "**" --format full` for source and test links.
