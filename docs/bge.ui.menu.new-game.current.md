# Menu-driven game creation

Trace-id: consumer bge.ui.menu.new-game
Trace-id: consumer bge.ui.menu.editor

[Issue #29](https://github.com/UserLevelUp/BasicGameEngine/issues/29) · [Draft PR #30](https://github.com/UserLevelUp/BasicGameEngine/pull/30) · [Walkthrough](create-a-space-game.md)

The game-loop editor and controller own separate project selections. Each offers its own File menu. Worker snapshots omit local project dialogs. The active project contributes settings, layout and replay actions under Game. A player starts in a fresh session with the chosen renderer and reads the saved command file at launch. Later edits apply to the next launch.

## Warp evidence

| Slice | Witness |
| --- | --- |
| recipe | [Native tests](../BasicGameEngine_UnitTest/OrbitTests.inl) round-trip all 12 speed, style and saucer combinations. They reject altered scripts and invalid titles, check ring positions, and exercise add/remove and spacing limits. |
| create | [Live test](../tests/game-creator-live.jl) opens File → New Game, rejects a bad title, sets filled shapes, checks Alt+L keyboard focus and sends D D S Space Enter. The saved first wave is NQTWC. A second project with the same name gets a numbered file. |
| play | The spawned player loads the script with no failed commands and no editor menu. Enter spawns five rocks. Ship input logs confirm steering, thrust and firing. The test removes a rock using arrows in Edit Layout and launches the saved game again via Game → Play Orbit Rush. Four rocks spawn. |
| reopen | The test uses the native Open Game picker, verifies the path, removes the saucer, checks the saved command file and verifies an external change blocks a stale save. |
| walkthrough | [The sample](orbit/Game-Orbit-Rush.commands) and [layout](orbit/orbit-layout.png) and [runtime](orbit/orbit-play.png) captures came from the DX12 walkthrough run. |

## Verification

Both Debug x64 solution builds passed. The review branch includes Studio and two more OpNode tests than the original workspace.

| Suite | Review branch | Source checkout |
| --- | ---: | ---: |
| Native | 66/66 | 64/64 |
| Game creation, DX12 and DX11 | 70/70 | 70/70 |
| Worker, controller, compact menus and player isolation | 97/97 | 97/97 |
| Live Fuzzball | 32/32 | 32/32 |
| Studio | 133/133 | Separate authoring workspace |

Run in a Visual Studio developer shell on an interactive Windows desktop.

```powershell
MSBuild.exe BasicGameEngine.sln /m /p:Configuration=Debug /p:Platform=x64
vstest.console.exe x64\Debug\BasicGameEngine_UnitTest.dll /Platform:x64
julia tests/game-creator-live.jl
julia tests/node-menu-live.jl
julia tests/fuzzball-live.jl
julia tests/studio-live.jl
recur warp slices bge.ui.menu.new-game
```

## Boundaries

The first template uses the existing Space Rocks components. The two rings have 24 candidate positions and allow two to six rocks. The preview illustrates spawn positions, with the actual viewport and rock radii applied by the renderer and game loop. Unspecified layouts keep the previous procedural placement.

A short, nonblocking Windows mutex serializes saves between BGE editors in this Windows session. The editor checks the previous recipe before replacing it, writes a same-directory temporary file and uses a non-overwriting move for new projects. External tools do not participate in that lock. Opening a project requires the generated recipe to match, including its command lines. The ordinary engine script loader remains available separately.

The test runs in a temporary working folder with `BGE_GAMES_DIR=Games`. To capture the guide again set `BGE_GUIDE_DIR` to an existing output directory before running the game creation test. This writes two PNGs and the original five-rock project.
