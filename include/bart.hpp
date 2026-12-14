#pragma once
// BART: adaptive radix tree over bytes (256-ary), the fastest engine here.
//
// - Path compression: a node stores a whole run of bytes (`edge`) instead of
//   one node per byte, so chains without branches cost a single node.
// - Adaptive child containers: a node starts with room for 4 children and grows
//   to 16, 64 and finally a direct 256-slot table as more children appear.
//   Small containers are scanned linearly; the dense one is indexed directly.
// - Leaves have no child container at all (allocated on first child).
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <type_traits>
#include <variant>

#include "core.hpp"

namespace treelogic {

class BART {
public:
    void insert(std::span<const std::uint8_t> key) {
        Node* node = &root_;
        while (!key.empty()) {
            NodePtr& child = child_slot(*node, key.front());
            if (!child) {
                // No child starts with this byte: the rest of the key becomes one leaf.
                child = std::make_unique<Node>();
                child->edge.assign(key.begin(), key.end());
                child->terminal = true;
                return;
            }
            std::size_t matched = common_prefix(key, child->edge);
            if (matched < child->edge.size()) split(child, matched);
            node = child.get();
            key = key.subspan(matched);
        }
        node->terminal = true;
    }

    bool contains(std::span<const std::uint8_t> key) const {
        const Node* node = &root_;
        while (!key.empty()) {
            node = find_child(*node, key.front());
            if (!node || key.size() < node->edge.size() ||
                !std::equal(node->edge.begin(), node->edge.end(), key.begin()))
                return false;
            key = key.subspan(node->edge.size());
        }
        return node->terminal;
    }

private:
    struct Node;
    using NodePtr = std::unique_ptr<Node>;

    template <std::size_t N>
    struct SmallChildren {  // up to N children, unsorted, scanned linearly
        std::array<std::uint8_t, N> bytes{};
        std::array<NodePtr, N> nodes{};
        std::size_t count = 0;
    };
    struct DenseChildren {  // one slot per possible byte
        std::array<NodePtr, 256> nodes{};
    };
    // Each layout is heap-allocated separately so a node only pays for the size it uses.
    using Children = std::variant<std::unique_ptr<SmallChildren<4>>, std::unique_ptr<SmallChildren<16>>,
                                  std::unique_ptr<SmallChildren<64>>, std::unique_ptr<DenseChildren>>;

    struct Node {
        Bytes edge;  // bytes consumed when entering this node
        bool terminal = false;
        Children children;  // starts as an empty SmallChildren<4> pointer
    };

    template <class Layout>
    static constexpr bool is_small = requires(Layout& l) { l.count; };

    static std::size_t common_prefix(std::span<const std::uint8_t> a, const Bytes& b) {
        std::size_t i = 0;
        while (i < a.size() && i < b.size() && a[i] == b[i]) ++i;
        return i;
    }

    // Replaces `child` by a new node holding the first `at` bytes of its edge;
    // the old node keeps the remainder and hangs below the new one.
    static void split(NodePtr& child, std::size_t at) {
        auto middle = std::make_unique<Node>();
        middle->edge.assign(child->edge.begin(), child->edge.begin() + static_cast<std::ptrdiff_t>(at));
        NodePtr old = std::move(child);
        old->edge.erase(old->edge.begin(), old->edge.begin() + static_cast<std::ptrdiff_t>(at));
        std::uint8_t first = old->edge.front();
        child_slot(*middle, first) = std::move(old);
        child = std::move(middle);
    }

    // Looks up the slot for byte b; with `create`, claims a free slot if there is
    // room. Returns nullptr if absent (or if the container is full).
    static NodePtr* slot(Node& node, std::uint8_t b, bool create) {
        return std::visit(
            [&](auto& holder) -> NodePtr* {
                using Layout = typename std::decay_t<decltype(holder)>::element_type;
                if (!holder) {
                    if (!create) return nullptr;
                    holder = std::make_unique<Layout>();
                }
                Layout& layout = *holder;
                if constexpr (is_small<Layout>) {
                    for (std::size_t i = 0; i < layout.count; ++i)
                        if (layout.bytes[i] == b) return &layout.nodes[i];
                    if (create && layout.count < layout.bytes.size()) {
                        std::size_t i = layout.count++;
                        layout.bytes[i] = b;
                        return &layout.nodes[i];
                    }
                    return nullptr;
                } else {
                    return &layout.nodes[b];
                }
            },
            node.children);
    }

    // Moves all children of `from` into the next larger layout `to`.
    template <class From, class To>
    static void move_children(From& from, To& to) {
        for (std::size_t i = 0; i < from.count; ++i) {
            if constexpr (is_small<To>) {
                to.bytes[i] = from.bytes[i];
                to.nodes[i] = std::move(from.nodes[i]);
                ++to.count;
            } else {
                to.nodes[from.bytes[i]] = std::move(from.nodes[i]);
            }
        }
    }

    template <class From, class To>
    static bool try_grow(Node& node) {
        auto* current = std::get_if<std::unique_ptr<From>>(&node.children);
        if (!current) return false;
        auto bigger = std::make_unique<To>();
        move_children(**current, *bigger);
        node.children = std::move(bigger);
        return true;
    }

    // Returns the slot for byte b, growing the container when it is full.
    static NodePtr& child_slot(Node& node, std::uint8_t b) {
        if (NodePtr* existing = slot(node, b, true)) return *existing;
        try_grow<SmallChildren<4>, SmallChildren<16>>(node) || try_grow<SmallChildren<16>, SmallChildren<64>>(node) ||
            try_grow<SmallChildren<64>, DenseChildren>(node);
        return *slot(node, b, true);
    }

    static const Node* find_child(const Node& node, std::uint8_t b) {
        return std::visit(
            [&](const auto& holder) -> const Node* {
                if (!holder) return nullptr;
                const auto& layout = *holder;
                if constexpr (is_small<std::decay_t<decltype(layout)>>) {
                    for (std::size_t i = 0; i < layout.count; ++i)
                        if (layout.bytes[i] == b) return layout.nodes[i].get();
                    return nullptr;
                } else {
                    return layout.nodes[b].get();
                }
            },
            node.children);
    }

    Node root_;
};

}  // namespace treelogic
