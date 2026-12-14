#pragma once
// BinaryTree: stores byte sequences bit by bit. Each node is one 0/1 decision,
// read from the most significant bit of each byte downwards, so a key of n bytes
// is a path of 8n nodes. A node is "terminal" when a stored key ends there,
// which also makes the empty key and keys that are prefixes of others work.
#include <cstdint>
#include <span>
#include <vector>

#include "core.hpp"
#include "trie.hpp"

namespace treelogic {

class BinaryTree {
public:
    void insert(std::span<const std::uint8_t> data) {
        std::uint32_t node = 0;
        for (std::uint8_t byte : data)
            for (int bit = 7; bit >= 0; --bit) node = tree_.extend(node, (byte >> bit) & 1u);
        tree_.mark(node);
    }

    bool contains(std::span<const std::uint8_t> data) const {
        std::uint32_t node = 0;
        for (std::uint8_t byte : data) {
            for (int bit = 7; bit >= 0; --bit) {
                node = tree_.next_unchecked(node, (byte >> bit) & 1u);
                if (node == 0) return false;
            }
        }
        return tree_.terminal(node);
    }

    // Returns every stored key in sorted (lexicographic) order.
    // Iterative depth-first walk: branch 0 before branch 1 gives sorted output.
    std::vector<Bytes> retrieve_all() const {
        struct Frame {
            std::size_t node;
            unsigned next_branch;  // 0, 1, or 2 = both branches done
        };
        std::vector<Frame> stack{{0, 0}};
        std::vector<Bytes> keys;
        Bytes path;  // bytes along the current path; the last one may be partial

        while (!stack.empty()) {
            std::size_t depth = stack.size() - 1;  // bits consumed so far
            Frame& frame = stack.back();
            bool at_byte_boundary = depth % 8 == 0;

            if (frame.next_branch == 0 && at_byte_boundary && tree_.terminal(frame.node))
                keys.push_back(path);

            if (frame.next_branch == 2) {
                stack.pop_back();
                if (depth % 8 == 1) path.pop_back();  // leaving the first bit of a byte
                continue;
            }

            unsigned branch = frame.next_branch++;
            std::size_t child = tree_.next(frame.node, branch);
            if (child == 0) continue;

            if (at_byte_boundary) path.push_back(0);  // starting a new byte
            auto mask = static_cast<std::uint8_t>(1u << (7 - depth % 8));
            path.back() = static_cast<std::uint8_t>((path.back() & ~mask) | (branch ? mask : 0));
            stack.push_back({child, 0});
        }
        return keys;
    }

    std::size_t nodes() const { return tree_.size(); }

private:
    Trie<2> tree_;
};

}  // namespace treelogic
