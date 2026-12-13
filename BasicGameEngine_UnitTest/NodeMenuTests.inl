// trigger: bge.ui.menu.opnodes
#include "../BasicGameEngine/include/BgeNodeMenu.h"
namespace NodeMenus {
using namespace BgeNodeMenu;
using Microsoft::VisualStudio::CppUnitTestFramework::Assert;
TEST_CLASS(Contributions)
{
public:
    TEST_METHOD(LatePluginRegistrationAndRemoval)
    {
        OpNodeMgr registry;
        auto root = std::make_shared<OpNode>("editor");
        registry.AddRootNode(root);
        auto plugin = Group(root, "Example extension");
        int calls = 0;
        auto run = [&] { ++calls; return OpNode::Result{true, "ok"}; };
        Assert::IsTrue(Snapshot(registry, root).empty());
        Assert::IsTrue(Add(registry, plugin, {"inspect", "Tools", "Inspect"}, run));
        Assert::IsFalse(Add(registry, plugin, {"inspect", "Tools", "Duplicate"}, run));
        auto list = Snapshot(registry, root);
        Assert::IsTrue(list.size() == 1);
        Assert::IsTrue(Run(registry, list[0]).ok);
        plugin->SetAttribute("active","false");
        Assert::IsTrue(Snapshot(registry, root).empty());
        Assert::IsFalse(Run(registry, list[0]).ok);
        plugin->SetAttribute("active","true");
        Assert::IsTrue(Snapshot(registry, root).size() == 1);
        root->RemoveChild(plugin);
        Assert::IsTrue(Snapshot(registry, root).empty());
        Assert::IsFalse(Run(registry, list[0]).ok);
        Assert::AreEqual(1, calls);
    }

    TEST_METHOD(SelectionAndEnablementRevalidatedAtDispatch)
    {
        OpNodeMgr registry;
        auto root = std::make_shared<OpNode>("scene");
        registry.AddRootNode(root);
        bool enabled = true;
        std::string target = "slot.1.generation.4";
        int calls = 0;
        Add(registry, root, {"edit", "Edit", "Edit selected"},
            [&]{ ++calls; return OpNode::Result{true, target}; },
            [&](Item& i){ i.enabled = enabled; i.target = target; i.checked = true; });
        auto first = Snapshot(registry, root).front();
        Assert::IsTrue(first.checked);
        enabled = false;
        Assert::IsFalse(Run(registry, first).ok);
        enabled = true;
        target = "slot.1.generation.5";
        Assert::IsFalse(Run(registry, first).ok);
        Assert::IsTrue(Run(registry, Snapshot(registry, root).front()).ok);
        Assert::AreEqual(1, calls);
    }
};
}
