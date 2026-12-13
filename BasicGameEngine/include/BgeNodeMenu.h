#pragma once
// defines: bge.ui.menu.opnodes
#include "../../OpNode/OpNodeMgr.h"
#include <algorithm>
#include <functional>
#include <utility>

// Owner-thread traversal. Views get value snapshots, never callbacks, handles
// to game objects or pointers into the hierarchy.
namespace BgeNodeMenu {
struct Item {
    std::string id, group, label;
    bool enabled = true, checked = false, visible = true;
    std::string target; // identity at display time, e.g. worker PID or object generation
};
using Describe = std::function<void(Item&)>;
struct Contribution {
    Item item;
    Describe describe;
};
using Node = std::shared_ptr<OpNode>;

inline Node Group(const Node& parent, const std::string& label) {
    auto group = std::make_shared<OpNode>(label);
    parent->AddChild(group);
    return group;
}

inline bool Active(const Node& node) {
    return node && node->GetAttribute("active") != "false";
}

inline Item Read(const Contribution& source) {
    Item result = source.item;
    if (source.describe) source.describe(result);
    return result;
}

inline bool Add(OpNodeMgr& nodes, const Node& owner, Item item,
                std::function<OpNode::Result()> invoke, Describe describe = {}) {
    if (!owner || !invoke || item.id.empty() || item.label.empty() || item.group.empty()) return false;
    const auto id = "menu." + item.id;
    auto leaf = std::make_shared<OpNode>(id, Contribution{std::move(item), std::move(describe)});
    owner->AddChild(leaf);
    if (!nodes.RegisterId(id, leaf)) {
        owner->RemoveChild(leaf);
        return false;
    }
    leaf->BindAction("run", [invoke = std::move(invoke)](OpNode& node, const OpNode::Arguments& args) -> OpNode::Result {
        if (args.size() > 1) return {false, "Unexpected menu arguments"};
        for (auto p = node.shared_from_this(); p; p = p->GetParent())
            if (!Active(p)) return {false, "Inactive menu owner"};
        const auto* data = std::any_cast<Contribution>(&node.GetTag());
        if (!data) return {false, "Missing menu binding"};
        const auto now = Read(*data);
        if (!now.visible || !now.enabled || (!args.empty() && now.target != args[0]))
            return {false, "Action unavailable or selection changed"};
        return invoke();
    });
    return true;
}

inline std::vector<Item> Snapshot(const OpNodeMgr& nodes, const Node& root) {
    std::vector<Item> result;
    auto visit = [&](auto&& self, const Node& node) -> void {
        if (!Active(node)) return;
        if (const auto* data = std::any_cast<Contribution>(&node->GetTag())) {
            if (nodes.Resolve("menu." + data->item.id) != node) return;
            auto item = Read(*data);
            if (item.visible) result.push_back(std::move(item));
        }
        for (const auto& child : node->GetChildren()) self(self, child);
    };
    visit(visit, root);
    return result;
}

inline OpNode::Result Run(const OpNodeMgr& nodes, const Item& item) {
    if (!item.visible || !item.enabled) return {false, "Unavailable menu item"};
    return nodes.Dispatch("menu." + item.id, "run", {item.target});
}
} // namespace BgeNodeMenu
