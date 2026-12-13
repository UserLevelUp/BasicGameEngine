# Steer a ball with its velocity arrow

Trace-id: consumer bge.ui.menu.velocity

## Try it in Basic Balls

1. Choose **Scene → Add ball** or click an existing ball. The green ring marks your selection.
2. Hold the **left mouse button** on the white arrowhead. You can grab it inside the ball. If the ball is at rest and the arrow is invisible, start at its center.
3. Sweep around the ball to turn. Pull farther from its center to speed up or closer to slow down. Keep holding to steer again. **VX** and **VY** show the changing velocity.
4. Release to keep the last velocity. Click **Start** and try it while the ball moves. The moving center is your reference point. You can stay in **Translate** throughout.

For a short target, enter **40** in **VX** and **0** in **VY**, then press **Set Vector**. The tip is 14 pixels to the right of the center. Try dragging it straight down, then left, in one motion. A plain click still selects the ball.

## Edit with the keyboard

Stop playback, then click the ball or press its slot key (**1–9**, **0** for slot 10) to give it keyboard focus. **↑/↓** cycle modes and **←/→** adjust the step size.

| Mode | A / D | W / S |
| --- | --- | --- |
| Translate | Move left / right | Move up / down |
| Resize | Shrink / grow | Grow / shrink |
| Rotate | Turn the velocity left / right | Increase / decrease speed |

Open **Help → Keyboard controls** or **Mapping** for a reminder.

## Choose how a game uses the mouse

Select the object in the editor and open **Edit → Velocity arrow**. Each object has its own setting. A new object starts in **Editor only**. Starting a Basic Balls animation previews the scene with editing available. The published player and the built-in games give input to the game, including while paused.

| Choice | Command after selecting the object | During play |
| --- | --- | --- |
| Off | `velocity-arrow off` | Hides the arrow and disables dragging in both editor and game. |
| Editor only | `velocity-arrow editor` | Leaves the game in control. The arrow is available in the editor. |
| Play - direction only | `velocity-arrow steer` | Turns the velocity while preserving speed. Give the object a nonzero initial speed. |
| Play - direction and speed | `velocity-arrow play` | Lets the player turn and change speed with the arrow. |

The setting follows the live object in its group. To reproduce it in a game recipe, put the command after creating and selecting the object. For example, these commands create a ball whose direction the player can change at a fixed speed.

```text
add ball 1
vector 1 200 0
velocity-arrow steer
animation run
```

The same options are available as `menu run object.arrow.off`, `object.arrow.editor`, `object.arrow.steer` and `object.arrow.play` with the same prefix. These menu actions check the selection and slot generation. In play, the scene editor does not handle object shortcuts or invisible arrow hits. Space Rocks keeps its ship controls. The Inti courier opts in to its bounded pull control.

Game module developers should rebuild DLLs with the shared version 4 header. It adds the per-object `BgeVelocityArrow` mode to the slot state. The solution rebuilds the bundled Inti module.

## Regression check

[Issue #37](https://github.com/UserLevelUp/BasicGameEngine/issues/37) reproduced on `ae5dad1` with both renderers. The body consumed mouse-down at the 14-pixel tip. The velocity stayed at (40, 0) through two moves and release. Dragging from rest also failed. Run `julia tests/velocity-arrow-live.jl` after an x64 Debug build.

The x64 Debug build passed 168 arrow, input ownership and menu checks across DX12 and DX11. The worker tests exercise two turns under one press, clicking without a drag, starting from rest, cancellation, replacement, live animation, stale menu selections, hidden arrows in player mode and real ship input. All 670 existing checks passed after the Space Rocks dialog test waited for its initial title to be populated.
