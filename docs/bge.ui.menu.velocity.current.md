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

## Regression check

[Issue #37](https://github.com/UserLevelUp/BasicGameEngine/issues/37) reproduced on `ae5dad1` with both renderers. The body consumed mouse-down at the 14-pixel tip. The velocity stayed at (40, 0) through two moves and release. Dragging from rest also failed. Run `julia tests/velocity-arrow-live.jl` after an x64 Debug build.
