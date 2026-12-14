#pragma once
// Postings: for every distinct 24-bit key (e.g. a colour), the list of pixel
// indices that have it. Stored in CSR form (compressed sparse rows):
//
//   keys    = sorted distinct keys
//   index   = all pixel indices, grouped by key
//   offsets = where each key's group starts in `index` (plus one end marker)
//
// Built with a stable radix sort, so it is O(pixels) and indices inside each
// group stay in ascending (row-major) order.
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <vector>

namespace treelogic::detail {

struct Postings {
    std::vector<std::uint32_t> keys;
    std::vector<std::uint32_t> offsets;
    std::vector<std::uint32_t> index;

    // key_of(i) must return the 24-bit key of item i.
    template <class KeyOf>
    void build(std::size_t count, KeyOf key_of) {
        if (count > std::numeric_limits<std::uint32_t>::max())
            throw std::length_error("image too large for 32-bit postings");

        std::vector<std::uint32_t> key_at(count), scratch(count);
        index.resize(count);
        for (std::size_t i = 0; i < count; ++i) {
            key_at[i] = key_of(i);
            index[i] = static_cast<std::uint32_t>(i);
        }

        // LSD radix sort: three stable counting-sort passes, 8 bits each.
        for (unsigned shift = 0; shift < 24; shift += 8) {
            auto digit = [&](std::uint32_t item) { return (key_at[item] >> shift) & 255u; };
            std::array<std::uint32_t, 257> start{};
            for (auto item : index) ++start[digit(item) + 1];
            for (unsigned d = 0; d < 256; ++d) start[d + 1] += start[d];
            for (auto item : index) scratch[start[digit(item)]++] = item;
            index.swap(scratch);
        }

        keys.clear();
        offsets.clear();
        for (std::uint32_t pos = 0; pos < count; ++pos) {
            std::uint32_t key = key_at[index[pos]];
            if (keys.empty() || keys.back() != key) {
                keys.push_back(key);
                offsets.push_back(pos);
            }
        }
        offsets.push_back(static_cast<std::uint32_t>(count));
        keys.shrink_to_fit();
        offsets.shrink_to_fit();
    }

    // Pixel indices of the k-th distinct key.
    std::span<const std::uint32_t> group(std::size_t k) const {
        return {index.data() + offsets[k], index.data() + offsets[k + 1]};
    }
};

}  // namespace treelogic::detail
