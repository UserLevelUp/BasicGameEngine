#include "pch.h"

#include "OpNode.h"
#include "IOperate.h"
#include <stdexcept>
#include <algorithm> // For std::remove
#include <string>
#include "NameSpace.h"


// Constructors
OpNode::OpNode() : name_(""), text_(""), tag_("") {}
OpNode::OpNode(const std::string& name) : name_(name), text_(""), tag_("") {}
OpNode::OpNode(const std::string & name, const std::any & tag) : name_(name), tag_(tag) {}
OpNode::OpNode(const std::string& name, int img1, int img2) : name_(name), text_(""), tag_("") {}

// Destructor
OpNode::~OpNode() {}

// Add a child node
void OpNode::AddChild(const std::shared_ptr<OpNode>& child) {
    InsertChildAt(children_.size(), child);
}

// Remove a child node
void OpNode::RemoveChild(const std::shared_ptr<OpNode>& child) {
    if (!child || child->GetParent().get() != this) return;
    child->parent_.reset();
    children_.remove(child);
}

const std::list<std::shared_ptr<OpNode>>& OpNode::GetChildren() const {
    return children_;
}

std::shared_ptr<OpNode> OpNode::GetParent() const {
    return parent_.lock();
}

size_t OpNode::GetChildIndex(const std::shared_ptr<OpNode>& child) const {
    size_t index = 0;
    for (const auto& c : children_) {
        if (c == child) {
            return index;
        }
        ++index;
    }
    return -1;  // Return -1 if the child is not found
}

void OpNode::InsertChildAt(size_t index, const std::shared_ptr<OpNode>& child) {
    if (index > children_.size()) throw std::out_of_range("child index");
    if (!child || child->GetParent()) throw std::invalid_argument("child must be detached");
    auto parent = shared_from_this();
    for (auto ancestor = parent; ancestor; ancestor = ancestor->GetParent()) {
        if (ancestor == child) throw std::invalid_argument("cycle in OpNode hierarchy");
    }
    auto it = children_.begin();
    std::advance(it, index);
    children_.insert(it, child);
    child->parent_ = parent;
}


// Add an operation to the node
void OpNode::AddOperation(const std::shared_ptr<IOperate>& operation) {
    operations_.push_back(operation);
}

void OpNode::AddAttribute(const std::string& key, const std::string& value) {
    attributes_[key] = value; // Correct map usage
}

// Remove an operation from the node
void OpNode::RemoveOperation(const std::shared_ptr<IOperate>& operation) {
    operations_.remove_if([&](const std::shared_ptr<IOperate>& op) { return op == operation; });
}

void OpNode::ClearOperations() {
    operations_.clear();
}

int OpNode::OperationsCount() const {
    return static_cast<int>(operations_.size());
}

std::list<std::string> OpNode::GetKeys() const {
    std::list<std::string> keys;
    for (const auto& attribute : attributes_) {
        keys.push_back(attribute.first);
    }
    return keys;
}

std::list<std::shared_ptr<OpNode>> OpNode::Find(const std::string& searchText, int index) {
    std::list<std::shared_ptr<OpNode>> matches;
    if (index < 0) {
        return matches;
    }
    if (name_.find(searchText, static_cast<size_t>(index)) != std::string::npos) {
        matches.push_back(shared_from_this());
    }
    for (const auto& child : children_) {
        auto childMatches = child->Find(searchText, index);
        matches.splice(matches.end(), childMatches);
    }
    return matches;
}

void OpNode::SetAttribute(const std::string& key, const std::string& value) {
    attributes_[key] = value;
}

std::string OpNode::GetAttribute(const std::string& key) const {
    auto it = attributes_.find(key);
    if (it != attributes_.end()) {
        return it->second;
    }
    return "";  // Return empty string if the attribute is not found
}

// Getters and setters for properties
const std::string& OpNode::GetName() const {
    return name_;
}

void OpNode::SetName(const std::string& name) {
    name_ = name;
}

const std::string& OpNode::GetText() const {
    return text_;
}

void OpNode::SetText(const std::string& text) {
    text_ = text;
}

const std::any& OpNode::GetTag() const {
    return tag_;
}

void OpNode::SetTag(const std::any& tag) {
    tag_ = tag;
}

std::string OpNode::GetValue(const std::string& key) const {
    auto it = attributes_.find(key);
    if (it != attributes_.end()) {
        return it->second;
    }
    return "";
}

const std::map<std::string, std::string>& OpNode::GetAttributes() const {
	return attributes_;
}

const std::shared_ptr<NameSpace>& OpNode::GetNamespace() const {
    return namespace_;
}

void OpNode::SetNamespace(const std::shared_ptr<NameSpace>& ns) {
    namespace_ = ns;
}

void OpNode::DeleteAttribute(const std::string& key) {
    auto it = attributes_.find(key);
    if (it != attributes_.end()) {
        attributes_.erase(it);
    }
}

std::list<std::string> OpNode::OperationIcons() const {
    std::list<std::string> icons;
    for (const auto& op : operations_) {
        if (op) {
            icons.push_back(op->Symbol());
        }
    }
    return icons;
}

void OpNode::PerformOperations() {
    const auto snapshot = operations_; // callbacks can edit the operation list
    for (const auto& op : snapshot) {
        if (op) {
            op->Operate(shared_from_this());
        }
    }
}

bool OpNode::BindAction(const std::string& symbol, Action action) {
    return !symbol.empty() && action && actions_.emplace(symbol, std::move(action)).second;
}

OpNode::Result OpNode::Invoke(const std::string& symbol, const Arguments& args) {
    auto it = actions_.find(symbol);
    if (it == actions_.end()) return {false, "Unknown action: " + symbol};
    return it->second(*this, args);
}
