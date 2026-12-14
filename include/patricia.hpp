#pragma once
// Patricia trie: a binary (0/1) tree that keeps the bit-level model of
// BinaryTree but skips every node that has only one child. Each internal node
// stores the bit position where keys first differ; leaves store the full key,
// which is compared once at the end of a lookup.
//
// To make prefixes distinguishable, each byte is encoded as 9 bits: a leading
// 1 ("a byte follows") then its 8 bits. Past the end of the key all bits are 0.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

#include "core.hpp"

namespace treelogic {

class Patricia {
public:
    bool contains(std::span<const std::uint8_t> key) const {
        const Node* leaf = descend(root_.get(), key);
        return leaf && std::ranges::equal(leaf->key, key);
    }

    void insert(std::span<const std::uint8_t> key) {
        auto fresh = std::make_unique<Node>();
        fresh->key.assign(key.begin(), key.end());
        if (!root_) {
            root_ = std::move(fresh);
            return;
        }

        // The leaf we would reach shares the longest bit prefix with `key`.
        const Node* closest = descend(root_.get(), key);
        if (std::ranges::equal(closest->key, key)) return;  // already stored

        std::size_t diff = 0;
        while (bit(key, diff) == bit(closest->key, diff)) ++diff;

        // Walk down again to where a branch on bit `diff` belongs.
        std::unique_ptr<Node>* link = &root_;
        while (!(*link)->leaf && (*link)->bit < diff) link = &(*link)->child[bit(key, (*link)->bit)];

        auto branch = std::make_unique<Node>();
        branch->leaf = false;
        branch->bit = diff;
        unsigned side = bit(key, diff);
        branch->child[side] = std::move(fresh);
        branch->child[1 - side] = std::move(*link);
        *link = std::move(branch);
    }

private:
    struct Node {
        Bytes key;              // leaves only
        std::size_t bit = 0;    // internal nodes: bit index tested here
        std::unique_ptr<Node> child[2];
        bool leaf = true;
    };

    // Bit i of the 9-bits-per-byte encoding described above.
    static unsigned bit(std::span<const std::uint8_t> key, std::size_t i) {
        std::size_t byte = i / 9, pos = i % 9;
        if (byte >= key.size()) return 0;  // terminator
        if (pos == 0) return 1;            // "a byte follows" marker
        return (key[byte] >> (8 - pos)) & 1u;
    }

    static const Node* descend(const Node* node, std::span<const std::uint8_t> key) {
        while (node && !node->leaf) node = node->child[bit(key, node->bit)].get();
        return node;
    }

    std::unique_ptr<Node> root_;
};

}  // namespace treelogic
