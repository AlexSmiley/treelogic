#pragma once
// ChunkStore (experimental): content-defined chunking with deduplication.
// Data is cut where a rolling fingerprint hits a pattern, so an insertion in a
// file only changes nearby chunks. Identical chunks are stored once; chunks are
// matched by their exact bytes, so a fingerprint collision cannot lose data.
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <stdexcept>
#include <vector>

#include "core.hpp"

namespace treelogic {

class ChunkStore {
public:
    // Stores `data` and returns the chunk ids needed to restore it. A chunk ends
    // when it reaches max_size, or is at least min_size and (fingerprint & mask) == 0.
    std::vector<std::size_t> insert(std::span<const std::uint8_t> data, std::size_t min_size = 16384,
                                    std::size_t max_size = 262144, unsigned mask = 65535) {
        if (!min_size || max_size < min_size) throw std::invalid_argument("chunk limits");
        std::vector<std::size_t> refs;
        std::size_t start = 0;
        std::uint64_t fingerprint = 0;

        for (std::size_t i = 0; i < data.size(); ++i) {
            fingerprint = (fingerprint << 1) + (std::uint64_t(data[i]) + 1) * 0x9e3779b97f4a7c15ULL;
            std::size_t length = i - start + 1;
            bool cut = length >= max_size || (length >= min_size && !(fingerprint & mask)) || i + 1 == data.size();
            if (!cut) continue;

            Bytes chunk(data.begin() + static_cast<std::ptrdiff_t>(start), data.begin() + static_cast<std::ptrdiff_t>(i + 1));
            auto [it, is_new] = index_.emplace(chunk, blocks_.size());
            if (is_new) blocks_.push_back(std::move(chunk));
            refs.push_back(it->second);
            start = i + 1;
            fingerprint = 0;
        }
        return refs;
    }

    Bytes restore(std::span<const std::size_t> refs) const {
        Bytes out;
        for (std::size_t id : refs) {
            const Bytes& block = blocks_.at(id);
            out.insert(out.end(), block.begin(), block.end());
        }
        return out;
    }

    std::size_t unique_blocks() const { return blocks_.size(); }

private:
    std::map<Bytes, std::size_t> index_;  // chunk bytes -> id
    std::vector<Bytes> blocks_;           // id -> chunk bytes
};

}  // namespace treelogic
