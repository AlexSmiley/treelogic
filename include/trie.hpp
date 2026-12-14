#pragma once
// Dense N-ary trie: every node has N child slots and a "terminal" flag.
//
// Nodes live in one vector and refer to each other by 32-bit index, which is
// smaller and more cache friendly than pointers. Index 0 is the root, so a child
// index of 0 means "no child". Terminal flags are kept in a separate bit vector.
// A binary node therefore costs 8 bytes.
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

namespace treelogic {

template <std::size_t N>
class Trie {
public:
    using Index = std::uint32_t;

    // Returns the child of `node` on `branch`, creating it if `create` is true.
    // Returns 0 when the child does not exist and `create` is false.
    std::size_t step(std::size_t node, std::size_t branch, bool create) {
        if (node >= children_.size() || branch >= N) throw std::out_of_range("branch");
        if (create) return extend(static_cast<Index>(node), static_cast<unsigned>(branch));
        return children_[node][branch];
    }

    // Fast insert step without bounds checks: the caller guarantees a valid
    // node and branch < N. Returns the existing or newly created child.
    Index extend(Index node, unsigned branch) {
        if (Index existing = children_[node][branch]) return existing;
        if (children_.size() >= std::numeric_limits<Index>::max())
            throw std::length_error("trie node limit");

        auto created = static_cast<Index>(children_.size());
        children_.emplace_back();  // may reallocate: index again below, never hold references
        terminal_.push_back(false);
        children_[node][branch] = created;
        return created;
    }

    // Bounds-checked child lookup (0 = no child).
    std::size_t next(std::size_t node, std::size_t branch) const {
        return children_.at(node).at(branch);
    }

    // Unchecked child lookup for hot loops (0 = no child).
    Index next_unchecked(Index node, unsigned branch) const noexcept {
        return children_[node][branch];
    }

    void mark(std::size_t node) { terminal_.at(node) = true; }
    bool terminal(std::size_t node) const { return terminal_.at(node); }
    std::size_t size() const { return children_.size(); }

private:
    std::vector<std::array<Index, N>> children_ = std::vector<std::array<Index, N>>(1);
    std::vector<bool> terminal_ = std::vector<bool>(1);
};

}  // namespace treelogic
