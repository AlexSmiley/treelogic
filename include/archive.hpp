#pragma once
// Simple archive for a BinaryTree: stores its unique keys, not its nodes.
//
// Format (all integers 64-bit little-endian):
//   "TLB1" | key count | for each key: length, bytes
#include <cstdint>
#include <istream>
#include <ostream>
#include <stdexcept>
#include <string_view>

#include "binary_tree.hpp"

namespace treelogic {

inline void write_archive(const BinaryTree& tree, std::ostream& out) {
    auto write_u64 = [&](std::uint64_t n) {
        for (unsigned i = 0; i < 8; ++i) out.put(static_cast<char>(n >> (8 * i)));
    };
    out.write("TLB1", 4);
    auto keys = tree.retrieve_all();
    write_u64(keys.size());
    for (const Bytes& key : keys) {
        write_u64(key.size());
        if (!key.empty()) out.write(reinterpret_cast<const char*>(key.data()), static_cast<std::streamsize>(key.size()));
    }
    if (!out) throw std::runtime_error("archive write");
}

// `limit` caps the total bytes read, protecting against corrupt or hostile input.
inline BinaryTree read_archive(std::istream& in, std::size_t limit = 16 * 1024 * 1024) {
    char magic[4];
    if (!in.read(magic, 4) || std::string_view(magic, 4) != "TLB1") throw std::runtime_error("archive magic");

    auto read_u64 = [&] {
        std::uint64_t n = 0;
        for (unsigned i = 0; i < 8; ++i) {
            int c = in.get();
            if (c == EOF) throw std::runtime_error("truncated archive");
            n |= std::uint64_t(c) << (8 * i);
        }
        return n;
    };

    std::uint64_t count = read_u64();
    if (count > limit / 8) throw std::runtime_error("record limit");

    BinaryTree tree;
    for (std::uint64_t i = 0; i < count; ++i) {
        std::uint64_t size = read_u64();
        if (size > limit) throw std::runtime_error("size limit");
        limit -= static_cast<std::size_t>(size);
        Bytes key(static_cast<std::size_t>(size));
        if (size && !in.read(reinterpret_cast<char*>(key.data()), static_cast<std::streamsize>(key.size())))
            throw std::runtime_error("truncated data");
        tree.insert(key);
    }
    if (in.peek() != EOF) throw std::runtime_error("trailing data");
    return tree;
}

}  // namespace treelogic
