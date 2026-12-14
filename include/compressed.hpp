#pragma once
// CompressedTree: radix trie over bytes with path compression and sparse,
// ordered children (std::map). The V0.3 baseline that BART improves on.
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <span>

#include "core.hpp"

namespace treelogic {

class CompressedTree {
public:
    void insert(std::span<const std::uint8_t> key) {
        Node* node = &root_;
        while (!key.empty()) {
            auto it = node->children.find(key.front());
            if (it == node->children.end()) {
                auto leaf = std::make_unique<Node>();
                leaf->edge.assign(key.begin(), key.end());
                leaf->terminal = true;
                node->children.emplace(key.front(), std::move(leaf));
                return;
            }
            Node* child = it->second.get();
            std::size_t matched = common_prefix(key, child->edge);
            if (matched < child->edge.size()) {
                // Split: a new middle node takes the shared part of the edge.
                auto middle = std::make_unique<Node>();
                middle->edge.assign(child->edge.begin(), child->edge.begin() + static_cast<std::ptrdiff_t>(matched));
                auto old = std::move(it->second);
                old->edge.erase(old->edge.begin(), old->edge.begin() + static_cast<std::ptrdiff_t>(matched));
                std::uint8_t first = old->edge.front();
                middle->children.emplace(first, std::move(old));
                it->second = std::move(middle);
                child = it->second.get();
            }
            key = key.subspan(matched);
            node = child;
        }
        node->terminal = true;
    }

    bool contains(std::span<const std::uint8_t> key) const {
        const Node* node = &root_;
        while (!key.empty()) {
            auto it = node->children.find(key.front());
            if (it == node->children.end()) return false;
            node = it->second.get();
            std::size_t matched = common_prefix(key, node->edge);
            if (matched != node->edge.size()) return false;
            key = key.subspan(matched);
        }
        return node->terminal;
    }

private:
    struct Node {
        Bytes edge;
        bool terminal = false;
        std::map<unsigned, std::unique_ptr<Node>> children;
    };

    static std::size_t common_prefix(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b) {
        std::size_t i = 0;
        while (i < a.size() && i < b.size() && a[i] == b[i]) ++i;
        return i;
    }

    Node root_;
};

}  // namespace treelogic
