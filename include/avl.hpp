#pragma once
// AVL tree: a self-balancing binary search tree over whole keys. After each
// insert, subtrees whose heights differ by more than 1 are rotated back into
// balance, so depth stays O(log n). Each level compares a full key.
#include <algorithm>
#include <memory>

#include "core.hpp"

namespace treelogic {

class AVL {
public:
    void insert(const Bytes& key) { root_ = insert(std::move(root_), key); }

    bool contains(const Bytes& key) const {
        const Node* node = root_.get();
        while (node) {
            if (key == node->key) return true;
            node = key < node->key ? node->left.get() : node->right.get();
        }
        return false;
    }

private:
    struct Node {
        explicit Node(const Bytes& k) : key(k) {}
        Bytes key;
        int height = 1;
        std::unique_ptr<Node> left, right;
    };
    using NodePtr = std::unique_ptr<Node>;

    static int height(const NodePtr& n) { return n ? n->height : 0; }
    static int balance(const NodePtr& n) { return height(n->left) - height(n->right); }
    static void update_height(NodePtr& n) { n->height = 1 + std::max(height(n->left), height(n->right)); }

    static NodePtr rotate_left(NodePtr n) {
        NodePtr pivot = std::move(n->right);
        n->right = std::move(pivot->left);
        update_height(n);
        pivot->left = std::move(n);
        update_height(pivot);
        return pivot;
    }

    static NodePtr rotate_right(NodePtr n) {
        NodePtr pivot = std::move(n->left);
        n->left = std::move(pivot->right);
        update_height(n);
        pivot->right = std::move(n);
        update_height(pivot);
        return pivot;
    }

    static NodePtr insert(NodePtr n, const Bytes& key) {
        if (!n) return std::make_unique<Node>(key);
        if (key < n->key) n->left = insert(std::move(n->left), key);
        else if (n->key < key) n->right = insert(std::move(n->right), key);
        else return n;  // duplicate

        update_height(n);
        if (balance(n) > 1) {  // left-heavy
            if (balance(n->left) < 0) n->left = rotate_left(std::move(n->left));
            return rotate_right(std::move(n));
        }
        if (balance(n) < -1) {  // right-heavy
            if (balance(n->right) > 0) n->right = rotate_right(std::move(n->right));
            return rotate_left(std::move(n));
        }
        return n;
    }

    NodePtr root_;
};

}  // namespace treelogic
