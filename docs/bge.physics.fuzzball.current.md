# Fuzzball collision and response

Trace-id: consumer bge.physics.fuzzball
Trace-id: trigger bge.physics.fuzzball.demo

## Run

From the solution directory in PowerShell, launch the bouncing-ball worker with a dedicated session.

```powershell
.\BasicGameEngine\x64\Debug\BasicGameEngine.exe --fuzzball-demo --session marble
.\BasicGameEngine\x64\Debug\BasicGameEngine.exe --fuzzball-demo --session marble11 --renderer dx11
```

DX12 is the default. The demo creates a new group with a marble, four neighbors and a thin wall. Time runs at 1% of real time. Stop, Start and `animation step` operate on the same simulation. Select another ball to change the local origin.

![DX12 marble and contact normal](bge.physics.fuzzball.preview.png)

| Command in the game-loop window | Effect |
| --- | --- |
| `fuzzball on` | Opt the current generic ball group into physical response at normal speed |
| `fuzzball wall 490 275 5 270 0.6` | Set one static rectangle by left, top, width, height in client pixels and restitution |
| `fuzzball wall off` | Remove that rectangle |
| `fuzzball demo` | Start a fresh slow-motion group |
| `fuzzball debug on` or `off` | Toggle the inspection overlay |
| `fuzzball cell 64` | Change spatial width independently of the timestep |
| `fuzzball status` | Check the active group and width |
| `fuzzball off` | Return integration to the renderer and clear the barrier |

## Baseline and ownership

The source checkout started on bge.ui at 94b7e90 with unpublished UI changes. The review branch stacks on dfb2e0d to include the Studio runtime without publishing those local edits. Ten slots give 45 legacy endpoint comparisons. Both renderers used to integrate velocities and copy slots back, then run game callbacks. The existing BgeUpdateCollisionFlags still reports endpoint radius overlaps independently of physical responses.

The game-loop owner captures live visible balls and generations under ballConfigMutex, also exposed as runtime.objectMutex. The original host takes gameLoopMutex first, including during explicit stepping, and releases it before frame pacing. The Studio branch already queues steps to the frame owner. Neither host reacquires a frame mutex in the solver. A group refresh invalidates handles. Deletion and reuse advance slot generations. Publishing checks the revision, stop flag, group, run state, edge policy and original motion values under one object lock. Only accepted results update slots. The engine skips renderer integration and readback for that tick. Logs, rendering and component ticks run after the object lock is released. Active game modules, ships, UFOs and non-ball scenes keep their owners. Named instance mutexes and IPC layouts are unchanged.

## Geometry and response

[BgeFuzzball.h](../BasicGameEngine/include/BgeFuzzball.h) accepts a snapshot, seconds, Config and caller-owned Scratch. A positive radius is a sphere. Radius zero uses box half-extents. Dimension 2 ignores Z. Zero inverse mass permits fixed or prescribed motion. Solid is independent of enabled, bilateral layer masks and group. A non-solid pair emits a contact without an impulse. The host converts milliseconds once and applies the existing Bounce, Clamp or Wrap endpoint policy. A wrap never creates a sweep across the interior.

Full signed cell tuples cover inclusive swept bounds. Oversized sweeps switch to exhaustive comparison. The hybrid cache retains stationary buckets while their cell memberships remain unchanged. The k-d tree splits on the widest axis and prunes with subtree bounds. Canonical ID ordering fixes the tie order. Config.workers above one allows parallel exact checks from 1,024 indexed pairs, with at most 16 jobs. Each job returns a private hit list. Only the owner joins results and advances or changes bodies. The ten-slot host stays serial.

Graph2 references under research were read-only. ribbon-fuzzball/neighborhood.py supplied local colors, moving.py informed stationary caching, comparison/pairs.jl informed the tree and ribbon-barrier/contact.py supplied the interval split for rounded surfaces. Sphere-box distance is solved between slab crossings. The solver advances to the first actionable time, applies inverse-mass impulses to approaching contacts and separates penetration. It queries again over the remaining time. Exhausting 64 rounds freezes the remainder and reports unconsumed seconds. Use conservative caller-supplied bounds or subdivide curved motion. There is no rotational dynamics solver.

[BgeFuzzballHost.inl](../BasicGameEngine/include/BgeFuzzballHost.inl) keeps the rectangle and debug state outside serialized slots. Positive Y is up for the four colors. Green, blue, violet and amber show quadrants I through IV. Coincident projections are neutral. Brightness uses clamped distance falloff. Teal shows occupied cells and swept bounds, pale lines mark candidate pairs, yellow shows direction of motion and red retains the latest hit and normal. The drawing budget can omit cell outlines. It never changes physical candidates.

## Regression and renderer evidence

Build with Visual Studio 2026 x64 developer tools. Standard library module generation is disabled because the baseline compiler failed in the unused STL module build.

```powershell
MSBuild.exe BasicGameEngine.sln /m /p:Configuration=Debug /p:Platform=x64
vstest.console.exe x64\Debug\BasicGameEngine_UnitTest.dll /Platform:x64
julia tests/fuzzball-live.jl
pwsh -File tests/fuzzball-bench.ps1
```

[FuzzballTests.inl](../BasicGameEngine_UnitTest/FuzzballTests.inl) checks both dimensions, 120 seeded scenes of 40 bodies against all pairs, reversed replay, parallel contact order, masks, deletion, edit rejection, shutdown, repeated hits, corner misses and safe fallback. Zero missing or extra exact contacts. Both unchecked endpoints miss the wall. At 10 ms the center is (−5, 0) cm. After 20 ms it reaches (−29, 10) cm with velocity (−2400, 1000) cm/s and a single response. The 3D variant retains z = 5 cm.

The source checkout passed 59 of 59 native tests. The Studio stack passed 61 of 61, including its additional OpNode tests. Both builds passed all 32 checks in [the live smoke test](../tests/fuzzball-live.jl). Each run started the native worker without a renderer argument, verified a DX12 rebound, then repeated with explicit DX11. The test exercises pause, step, debug toggling, width validation, wall editing and clean shutdown. The Studio stack also passed 133 existing live checks. A [DX12 capture](bge.physics.fuzzball.preview.png) shows the rebound with all four relative quadrants. The native C++ engine has no runtime dependency on Julia or Graph2.

## Timing

[Release x64 samples](bge.physics.fuzzball.csv) from [the isolated native benchmark](../tests/fuzzball-bench.cpp) on a Core i9-13900K use MSVC /O2 /DNDEBUG /fp:precise, seed 217, four warmups and 31 measured runs per row. Units in the CSV are microseconds. The grid width is 8 and dt is 1/60 s. Sparse and clustered scenes move every tenth body. The moving workload moves every body. Every index is checked against exhaustive exact pair IDs and times. At 20,001 bodies the exhaustive pass runs once as an oracle. Legacy radius flags are a separate endpoint-only baseline.

| Scene | Brute | Grid | Hybrid | K-d tree |
| --- | ---: | ---: | ---: | ---: |
| Sparse 10 | 0.9 | 2.9 | 0.9 | 0.9 |
| Sparse 32 | 9.5 | 7.5 | 2.5 | 4.0 |
| Clustered 512 | 2598.4 | 169.1 | 84.2 | 202.4 |
| Moving 128 | 203.5 | 40.8 | 42.0 | 27.3 |
| Sparse 20,001 | oracle only | 8405.2 | 2013.9 | 13819.3 |

Values are median microseconds for one warmed update, candidate search, exact tests and first response batch. Initial build and uncontended mutex acquisition are reported separately. These figures exclude repeated solver rounds, contention, thread launch, render work and IPC. They measure a different workload from the Graph2 point benchmark. All three indexes found 73 contacts in the largest scene with zero fallbacks. The hybrid median and p95 were 2.014 and 3.063 ms. The grid measured 8.405 and 10.656 ms. The tree measured 13.819 and 19.326 ms. Auto uses brute through 16 bodies and hybrid above that, a heuristic between the 10 and 32 samples. The demo forces hybrid to exercise the grid.

## Recur and Eventness

The six gates link the baseline, geometry, owner, regression, timing and renderer evidence. Use `recur reveal -d .`, `recur tree bge.physics.fuzzball`, `recur files "bge.physics.fuzzball.**"`, `recur trace-id bge.physics.fuzzball --scope "**" --format full` and `recur warp slices bge.physics.fuzzball` to inspect the evidence and source roles. Tooling is separate from the runtime.
