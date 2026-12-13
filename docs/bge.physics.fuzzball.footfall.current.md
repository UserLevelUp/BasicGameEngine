# Footfall • one foot, two surfaces

Trace-id: consumer bge.physics.fuzzball.footfall
Trace-id: consumer graph.ribbon_fuzzball.footfall_bge
Trace-id: consumer bge.physics.fuzzball

[Issue #33](https://github.com/UserLevelUp/BasicGameEngine/issues/33) and [draft #34](https://github.com/UserLevelUp/BasicGameEngine/pull/34) track the opt-in demo. Open **Physics → Footfall - stone and switch** in the editor or controller. A separate player window uses the selected renderer. DirectX 12 is the default. You can also start a built Debug x64 player from the repository root.

```powershell
.\BasicGameEngine\x64\Debug\BasicGameEngine.exe --footfall-demo --session step
.\BasicGameEngine\x64\Debug\BasicGameEngine.exe --footfall-demo --renderer dx11 --session step11
```

## Try a heel-to-toe transfer

1. Start with the heel on stone. Listen for a single impact. The plate is dark and the door is closed.
2. Tap **S** to plant the foot. The plate lights up. The gold balance point sits between loaded pads.
3. Hold **D** until the heel clears the ground. Release the key. The toes keep the door open while the heel bars read zero. Hold **A** to reverse the roll.
4. Tap **W** to lift clear. The plate releases. **R** returns to the heel and **Space** starts the complete recorded step at one sixth speed. **Esc** closes this window.

![Four loaded front regions holding the plate while the heel is in the air](bge.physics.fuzzball.footfall.toe.png)

| Control | Experiment |
| --- | --- |
| Left / right, down / up | Rock, plant or lift, equivalent to A / D, S / W |
| V | Toggle the four direction colors around the balance point and the upward contact normals |
| 1 / 2 / 6 | Compare the same physical floor with 2, 128 or 512 boxes |
| 3 | Remove the front support and leave a gap |
| 4 | Hold the toes still while the plate moves vertically and laterally. Watch the switch cycle and the relative slip speed change. |
| 5 | Replace the switch with stone. The front still compresses but the door stays closed. |
| Delete | Queue plate removal between the next query and publication. The old generation is rejected. Press 1 to restore the split floor. |

![Planted foot with individual compression readings and a surface-clipped heat map](bge.physics.fuzzball.footfall.flat.png)

The dots show sample locations. Bright centers indicate loaded samples. Longest is the longest continuous loaded contact in simulated milliseconds. Slip is the largest tangential relative speed among loaded contacts. The view zooms out during lift-off. The compression scale and map kernel stay fixed.

![Lift-off with all eight pads unloaded and the plate released](bge.physics.fuzzball.footfall.air.png)

## Reference and event evidence

Graph2 stayed read-only. The native reference ran from a temporary copy of `footfall.cpp`, `step.csv` and `run.ps1` against BGE. The [header hash](bge.physics.fuzzball.footfall.reference.header.sha256) and [50-tick trace](bge.physics.fuzzball.footfall.reference.events.csv) matched the supplied files. [Reference timings](bge.physics.fuzzball.footfall.reference.results.csv) cover the existing simulator alone. The [embedded pose array](../BasicGameEngine/include/BgeFootfallStep.inl) preserves all 408 positions in the supplied CSV. No Graph2 checkout or Python installation is needed to run the player.

| Measured transition | Simulated time | Result |
| --- | ---: | --- |
| Heel down | 128 ms | One synthesized stone sound, door closed |
| Forefoot down | 256 ms | Plate lit and door open |
| Heel up | 496 ms | Door remains open |
| Forefoot up | 768 ms | Plate dark and door closed |

These timestamps are regression expectations. The [detector](../BasicGameEngine/include/BgeFootfall.h) produces edges from two consecutive samples at or above 1 mm to press and two strictly below 0.2 mm to release. Either streak resets on a failed test. A missing contact contributes zero. The heel gate takes the maximum of the two heel depths on stone. The other gate takes the maximum of the two ball and two toe depths on the logical switch.

## Contact model and ownership

Eight component-owned non-solid 9 mm spheres have stable IDs 0–7. Each 16 ms sweep uses Y up, a 24 mm cell width and reciprocal probe/terrain masks. Millimetres are the local simulation units. Only the [view](../BasicGameEngine/include/BgeFootfallView.inl) converts them to screen coordinates. The solver uses relative motion for moving boxes. A first touch may have zero depth. The final overlap test keeps only the deepest upward contact per probe and logical surface. A transient sweep remains available as a separate reading. The optional pitch-arc sampler subdivides a known rotation to bound chord error to 0.05 mm. Recorded playback walks every adjacent pose.

The [host](../BasicGameEngine/include/BgeFootfallHost.inl) snapshots animation state, immutable terrain, the previous frame and revisions under `ballConfigMutex` (runtime.objectMutex). The game-loop owner computes with private scratch after unlocking. It checks both generations, revision and shutdown before publishing one frame. Only an accepted frame can emit telemetry, request audio or supply drawing data. The renderer displays the pose without running another integrator. No serialized object slots, IPC layout, existing ball eligibility checks or ordinary game motion paths changed.

The normalized area fractions are 15%, 15%, 10%, 6%, 16%, 16%, 12% and 10%. If splitting a pad, divide its area among the new samples. The gold point averages contact locations weighted by area times depth. Each region votes once. That point steers the visual shin pivot. A point between supports may be over air, so the raw contacts determine support. The heat map sums Gaussian kernels of 11 mm bandwidth separately on each material. The surface boundary has distinct left and right vertices. No kernel value enters either gate. Depth is a gameplay signal and has no calibrated force or pressure unit.

## Measurements

The [optimized native benchmark](../tests/footfall-check.cpp) runs the complete contact calculation, including the final overlap test, aggregation and gates. It compares swept IDs, points and times to exhaustive Fuzzball queries and final depths to the horizontal plane distance. Each case warms up for 100 ticks and measures 500. These are medians in microseconds on this Windows machine, compiled with MSVC x64 /O2 /fp:precise. [CSV with p95 and combined costs](bge.physics.fuzzball.footfall.bench.csv).

| Boxes | Brute | HashGrid | Kd | Hybrid | Auto | Auto with KDE | Raw hits per step |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 2 | 1.4 | 39.5 | 1.7 | 5.5 | 1.2 | 7.2 | 183 |
| 128 | 34.5 | 79.7 | 31.8 | 14.4 | 14.5 | 20.6 | 351 |
| 512 | 253.6 | 170.9 | 173.8 | 41.0 | 42.8 | 51.4 | 662 |

Keep Auto. With two large floor boxes there are only ten bodies including sensors. Brute force avoids building many empty grid cells. When the same sensors cross hundreds of fixed tiles, Hybrid reuses stationary buckets and was about 6.2 times faster than Brute at 512. The k-d tree beat the rebuilt grid at 128 but did not beat Hybrid. This fixture gives no reason to maintain an additional tree for static terrain. For a known infinite horizontal floor, the direct plane calculation remains a simple depth oracle, with no edge or sweep handling.

The visual KDE alone took 6.0–6.1 microseconds at 650 map vertices. We timed it separately and after each of the five query modes. The combined columns use per-tick totals, so their medians need not add. Blurring dominates the smallest scene's work. Lowering map resolution would save more there than changing the spatial index.

The [live Debug x64 measurements](bge.physics.fuzzball.footfall.live.csv) record CPU time for step calculation and for preparing and handing off a displayed frame. They exclude GPU presentation, pacing, IPC and sound. Slow replay draws several frames per simulated tick. These wall-clock costs are separate from the optimized benchmark above.

| Scene | DX12 sense median / p95, µs | DX12 view median / p95, µs | DX11 sense median / p95, µs | DX11 view median / p95, µs |
| --- | ---: | ---: | ---: | ---: |
| Split | 64 / 93 | 612 / 764 | 67 / 91 | 611 / 745 |
| Dense | 692 / 821 | 612 / 837 | 700 / 858 | 615 / 880 |

The two renderers agreed across all five replay scenes. Zero depth mismatches and zero duplicate edges. Stone-only and the gap retained the heel pair and produced no plate events. The moving plate cycled under a stationary toe pose. Deletion rejected the in-flight generation and released the gate once. The sound check observes one accepted WinMM request per heel-down. It cannot verify speaker output.

## What transfers

The [native application checks](../tests/footfall-check.cpp) use the same per-region outputs with synthetic poses. The following boundaries matter when using the results.

| Application | Demonstrated signal | Next step for a game |
| --- | --- | --- |
| Walking and running | Heel and front contact overlap, then the heel unloads. A crossing can produce only a transient sweep. | Align ankle IK to actual support points and normals. For brief running impacts consider a separate transient effect. A 32 ms latch intentionally misses very short touches. |
| Balance and grip | Contact duration, tangential speed and the weighted location are available. The ledge test places the average over air. | Use the actual support polygon and controller limits. Use material-specific speed and load thresholds for slipping. The controller owns any friction or correction. |
| Hands | Two fingertips in a wall-local frame reported different depths and one slid at 100 mm/s. A world-vertical wall was swept but rejected by the upward load filter. | Supply a contact frame per surface, or generalize the normal filter for an arbitrary grasp. |
| Tires | A one-eighth turn transferred load to a neighboring tread sample. A separate curved-path test caught a hit the straight chord missed. | Compare tread and ground velocity for slip. Wheel torque and rolling resistance remain vehicle responsibilities. |
| Suspension | Two pads per corner measured 1 and 4 mm across a 3 mm step. | Feed axle travel and travel rate to one chassis spring and damper solver. |
| Deformable layers | Lifting one pad released it while the adjacent pad retained compression and dwell. The drawn pads flatten and recover as contact changes. | Add per-material recovery time and lateral coupling for delayed rebound. The current model has no elastic energy or tissue dynamics. |
| Footprints and controls | Material-filtered depths drive a stone strike, one switch and a clipped load map. | Select other sounds or retain the per-surface footprint over time. Read raw contacts for gameplay. |

## Recur and Eventness

The five Warp slices preserve the reference trace, detector, publication contract, interactive demo and measurements. Runtime evidence uses the `[bge.physics.fuzzball.footfall]` log prefix. Event lines include simulated time, pose, door state and support count. `stale-discard` identifies rejected work. The persisted evidence describes this particular run. Re-run the tests after changing the fixture, index or ownership contract.

```powershell
MSBuild.exe BasicGameEngine.sln /m /p:Configuration=Debug /p:Platform=x64
vstest.console.exe x64\Debug\BasicGameEngine_UnitTest.dll /Platform:x64
pwsh -NoProfile -File tests/footfall-check.ps1
julia --startup-file=no tests/footfall-live.jl
julia --startup-file=no tests/fuzzball-live.jl
recur warp slices bge.physics.fuzzball.footfall
recur warp status bge.physics.fuzzball.footfall
recur trace-id bge.physics.fuzzball.footfall
```

Run live tests one at a time on an interactive desktop. The optimized check rewrites its benchmark CSV. The Julia test prints measurements and writes a CSV only if `BGE_FOOTFALL_CSV` names an output file. The review branch passed 70 native checks, 140 live Footfall checks, 32 live marble checks, 102 menu checks, 84 game creation checks and 133 Studio checks. The source workspace with its separate authoring UI passed 68 native and 140 live Footfall checks.
