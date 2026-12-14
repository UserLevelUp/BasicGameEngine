# Edit an object and choose project tools

Trace-id: consumer bge.ui.panels
Trace-id: consumer bge.ui.workspace
Trace-id: consumer bge.ui.panels.inspector
Trace-id: consumer bge.ui.panels.projects

[Issue #47](https://github.com/UserLevelUp/BasicGameEngine/issues/47) · [PR #48](https://github.com/UserLevelUp/BasicGameEngine/pull/48)

## Try a color change

1. In the [workspace](bge.ui.workspace.current.md), launch **Game Loop** if it is stopped. Open **Inspector**. It can float or sit beside the scene.
2. Choose **Add ball**. If the scene is already moving, choose **Stop** before editing.
3. Type `4DE2C9` in **Color**. The square beside the field previews the draft. The square in the object list shows the last applied color.
4. Press **Enter** in the field or choose **Apply**. Try **Step frame** to see how the velocity moves the ball. Position and radius use pixels. Velocity uses pixels per second.

![Object 3 selected with a green original color, teal preview and Apply available](bge.ui.panels.inspector.png)

**Show command** reveals the [OpNode operation](bge.ui.menu.designer.current.md) for the current edit. **Hide command** brings the shortcuts back. Use **Alt+X** to focus position, **Alt+V** for the velocity arrow and **Alt+P** to apply.

## When Apply is unavailable

- Try a radius of `1`. The Inspector explains the allowed range. Correct it or choose **Reload** to discard all pending changes.
- If the object changes elsewhere, your draft remains visible. Copy any values you need, then choose **Reload** to inspect the current selection. Changes to a previous selection cannot be applied to a replacement object.
- Press **Esc** or close the Inspector with an edit pending. Choose **Discard** to close without applying, keep typing to continue editing, or **Apply** a valid draft. Drafts live in the editor process. Disabling the Inspector or exiting the worker ends that session.

## Select a project

| Goal | Start here | Next action |
| --- | --- | --- |
| [Make a pressure puzzle](bge.ui.menu.level.current.md) | **New level game** | Select **Pressure plate**. Set the same circuit as the door, choose a pressure region and place it on the map. Select **Wall** to put the circuit settings away. |
| [Design a first wave](create-a-space-game.md) | **New Space Rocks** | Choose **Edit layout**. Aim with **A/D**, change range with **W/S** and toggle a rock with **Space**. |

Both editors offer **Save** to write the project and **Save & Play** to launch a separate player. Use **Tab** to reach a button and **Enter** to activate it. An invalid title returns focus to the title field and keeps the layout intact.

## Verification

Build the Debug x64 solution on Windows and run `julia tests/panels-live.jl`. The [panel tests](../tests/panels-live.jl) passed 138 checks across the default DX12 renderer and the DX11 override.

- **inspector** covers the command toggle, validation, keyboard apply, stale drafts, explicit discard and reopening the same worker's Inspector. It uses the existing OpNode validation and checks the selected object under the object lock before publication.
- **projects** covers all nine placement tools, invalid title focus and keyboard saves without player launches. The game and level suites also exercise the playable project workflow.

The x64 Debug run passed 75 native tests and 1,344 checks in 12 live suites, including the 138 above. The other suites covered the workspace, design keys, kinematics, Designer, docking, OpNode menus, velocity arrows, Space Rocks, levels, Fuzzball and Footfall. Dialog captures came from an isolated Windows desktop.

Use `recur warp slices bge.ui.panels` to review the two results.
