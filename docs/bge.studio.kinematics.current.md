# 3D kinematics alongside a 2D map

Trace-id: defines bge.studio.kinematics
Trace-id: consumer bge.physics.fuzzball.footfall
Trace-id: consumer bge.ui.menu.designer.dock

[Issue #41](https://github.com/UserLevelUp/BasicGameEngine/issues/41) adds a single leg preview to the game worker. Opening an editor must preserve the map, simulation settings and input bindings. The game loop publishes one pose for all views. A camera move has no authority over playback or pose edits.

## Verification plan

1. **rig** Verify the projection of map coordinates onto XZ, bone lengths, joint limits, FK to IK round trips, projected drag constraints and the recorded contact sequence against the existing Footfall solver.
2. **owner** Validate single-writer publication, route identity, stale edits and frame stepping. Preserve the Inti map and the existing DLL contract.
3. **workspace** Exercise menu and command access, camera changes, playback, dock/float transitions and disabling the tool on both renderers. Check existing 2D functionality.

Use `recur warp slices bge.studio.kinematics` for recorded progress and `recur trace-id bge.studio.kinematics --format full` for source and test links.
