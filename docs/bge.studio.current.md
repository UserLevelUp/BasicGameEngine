# BGE Studio

Trace-id: defines bge.studio
Trace-id: consumes bge.engine.composition

The first user journey is to open the path tool, place two points, connect them and save. The second is to launch the existing Space Rocks game without learning command syntax. Keep the advanced command surface accessible. Ten cells form a useful view onto a longer sequence.

## Review order

Target the current UI line, `bge.ui`. Each row describes a review boundary. Build with Debug x64 MSBuild and record actual results before accepting any gate. Opening a draft does not complete its slice.

1. **baseline** — Reproduce the Debug x64 build, inventory runtime ownership and record the two game recipes.
2. **runtime** — Keep UI dispatch and frame pacing outside the render lock, queue resize, isolate sessions and retain async sound buffers.
3. **opnode** — Retain a process root. Enforce tree ownership and provide ID-based operation dispatch. Verify detach, invalid moves and destruction.
4. **workspace** — Give the path editor and Space Rocks a compact entry point with focused commands and an escape back to the advanced controls.
5. **timeline** — Show ten cells per page, with arbitrary sequence lengths. Distinguish frame position from sprite ID and object slot. Test 1, 10, 11 and 23 positions.
6. **exchange** — Publish typed, versioned snapshots using IDs and offsets. Reject stale edits and recover after a writer exits mid-update. Test two simultaneous sessions.
7. **panels** — Dock and detach a tool without restarting the worker. Preserve focus, selection, unsaved edits and mixed-DPI resizing.
8. **scene** — Render a depth-tested indexed cube with a camera, transform and editable material. Keep simulation independent of the graphics API.
9. **assets** — Publish immutable mesh and texture revisions, compile shaders off the render thread, retain the last good result and undo a sculpt edit.
10. **playback** — Drive a rigged actor along an editable path. Synchronize animation with simulation and mix multiple sounds. Verify pause, step and replay.
11. **integration** — Run both games and the 3D scene under a standard Windows user. Exercise crash/reconnect, replay hashes and compare frame-time percentiles under active editing.

## Baseline at 94b7e90

The game worker owns rendering and simulation. The controller discovers worker windows through the shared registry. The scene-3d worker has no mesh pipeline yet. OpNode startup installs attributes on a temporary root. Keep UI state in managers, behavior in operations and dense runtime arrays local to their owner.

Existing examples are [Inti map authoring](../recipes/inti-map-placement-author-toolbar.commands) and [Space Rocks](../exports/space-rocks/space-rocks.commands). The separate unpublished workspace edits are outside this base.

The initial MSVC 14.52 Debug x64 build hit C1001 in chrono while building STL modules. A retry with `/p:ForceConformanceInForLoopScope=true /p:UseMultiToolTask=false /p:BuildInParallel=false` built the solution. The compiler still reported the deprecated forScope switch. Causation remains unverified.

## Recur Command Receipts

| Query | Purpose |
| --- | --- |
| `recur files "bge.studio.**"` | Locate the map and this design |
| `recur warp slices bge.studio` | Review gate order and readiness |
| `recur tree bge.studio` | Inspect remaining active records |
| `recur trace-id bge.studio --scope "bge.studio.**" --format full` | Check the product trace |
| `recur warp show bge.studio` | Check recorded coverage separately from runtime behavior |

The external composition principle is documented here for standalone checkouts. Recur is optional tooling and has no runtime role.

## runtime verification

Debug x64 MSBuild passed with unused standard module builds disabled. `julia tests/studio-live.jl` passed 19 checks. Separate DX11 and DX12 worker sessions each reported one instance. Two steps at 60 units/s moved the object by two units. Resizing and three quiet asynchronous PlaySound requests succeeded and both workers exited cleanly. This checks API success and buffer ownership by inspection, not acoustic output or long-running performance.

## opnode verification

Debug x64 built. VSTest filtered to OpNode passed 14/14 including cycle, invalid insert, destruction, duplicate ID, rename and detached dispatch checks. Julia live tests passed 22/22 including inspection of the running worker and refusal of an unavailable target. IDs are process-local and reserved for the session. The hierarchy is owner-thread only.

## Running Studio

From the checkout, build `BasicGameEngine.sln` with Debug x64, then run `BasicGameEngine\x64\Debug\BasicGameEngine.exe --studio`. Keep the IntiGame DLL beside the executable. Launching without the flag preserves the controller.

Choose **Add points** and click twice in the viewport. Choose **Connect** and click those points in order. Escape stops placement. **Save map** writes a new .intimap under the working directory's authoring folder. The starter uses the repository's sample background. **Space Rocks** opens the existing recipe in another process. Press Enter in that window. **F10** switches between Studio and the advanced controls.

After building, run `julia tests/studio-live.jl` on an interactive desktop. The test briefly positions its own windows over the desktop, moves and restores the pointer, and posts input to its own windows. It plays three quiet tones. Use an idle desktop during the test.

## workspace verification

Debug x64 build and 39 Julia checks passed. Posted a click at the rendered Add points bounds, placed two points, linked them and verified saved path endpoints plus a third point after rearming. The separate player consumed the existing recipe and Enter started a wave. Tests used DX11 for the Studio UI and both backends for worker checks.

**Try animation** opens a 14-position sample using the existing eight-frame sprite sheet. The first bound actor occupies the strip. Clicking a position or a page arrow pauses on the chosen position. Play resumes. The command equivalent is `actor animation seek --id studio-runner --frame 11`. Positions start at one in the UI and command. Sheet IDs and legacy trace cursors start at zero. Page size has no effect on sequence length.

For a 3D pose alongside a 2D path, choose **K 3D Kinematics** in the initial Studio strip. See [Kinematics and Footfall](bge.studio.kinematics.current.md) for controls, rig limits and automation.

## timeline verification

MSBuild Debug x64 and 68 Julia checks passed. The live worker resolved position 11 of 14 to sprite 4 and rendered the second page. Tests also bound 1, 10, 11 and 23 positions, rejected stale sequence IDs and out-of-range seeks, then resumed and paused. The strip previews the first bound actor. Sprite texture display remains DX11-specific.

## exchange verification

Debug x64 and 79 Julia checks passed. Two sessions on DX11 and DX12 maintained distinct material revisions. A third process verified the RGB payload and exited while owning the named mutex after partially writing the inactive slot. The next reader retained the committed value and a fresh edit succeeded. The ABI currently covers one preview material per session.

## panels verification

Debug x64 built and 100 Julia checks passed. The editor changed color, detached, committed from another process and docked twice, preserving the revision and returning keyboard focus. Tested Dock and ordinary window close. Per-monitor DPI handlers are in place. Physical mixed-DPI monitor changes have not been verified and remain an integration check. Material replaces Cancel on the toolbar. Escape cancels placement.

## scene verification

Debug x64 and 124 Julia checks passed. Foreground client pixel samples on both backends returned 0x98 red on the near face, exceeding the far-face maximum of 0x57. Verified the procedural checker, a changed color and transform, and a resize. The Studio status line now includes renderer, frame rate, PID and material revision. No throughput target was asserted.
