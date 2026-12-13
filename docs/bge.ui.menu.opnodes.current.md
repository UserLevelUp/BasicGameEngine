# Active OpNode contributions

Trace-id: consumer bge.ui.menu.opnodes

[Issue #24](https://github.com/UserLevelUp/BasicGameEngine/issues/24) builds on the retained process roots in #16. The consumer is the editor menu in #25. The warp is `bge.ui.menu.opnodes`.

## Contributions

A loaded module adds an action beneath its owning node on the window thread. Each action has a unique session ID, group and label. Supply a callback for the action and an optional description callback to derive current visibility, enablement, checkmarks or a target identity. Description callbacks must be read-only and keep the ID stable. Use a weak reference for any back-reference to the owner. There is no purchase or license logic in the menu.

```cpp
auto tool = BgeNodeMenu::Group(root, "Grid tool");
BgeNodeMenu::Add(nodes, tool, {"grid.snap", "Edit", "Snap to grid"},
    [] { return SnapCurrentSelection(); },
    [](BgeNodeMenu::Item& view) {
        view.enabled = CanSnap();
        view.target = SelectedObjectGeneration();
    });
```

The example assumes application functions returning OpNode::Result, bool and std::string, respectively. [BgeNodeMenu.h](../BasicGameEngine/include/BgeNodeMenu.h) contains the contract. The renderer receives values. Dispatch uses the role registry and rechecks the binding before running the action.

## Lifecycle and selection evidence

[Native tests](../BasicGameEngine_UnitTest/NodeMenuTests.inl) exercise late addition, duplicate refusal, inactive ancestors, reactivation, detaching a subtree while retaining a reference, disabled actions and slot reuse with a new generation. Both LatePluginRegistrationAndRemoval and SelectionAndEnablementRevalidatedAtDispatch passed in the Debug x64 solution build and in the separate source checkout. An ID remains reserved for that session after removal. Deactivate with the owner's active attribute set to false when later reactivation is needed. Detach before unloading plugin code.

Run `vstest.console.exe x64\Debug\BasicGameEngine_UnitTest.dll /Platform:x64 /TestCaseFilter:FullyQualifiedName~NodeMenus` and inspect `recur warp slices bge.ui.menu.opnodes`. This bubble covers the portable behavior. Windows integration and renderer checks belong to the editor bubble.
