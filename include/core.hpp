#pragma once
// Shared value types used by every TreeLogic engine.
#include <cstddef>
#include <cstdint>
#include <vector>

namespace treelogic {

// Any stored item (file contents, text, serialized data) is a sequence of bytes.
using Bytes = std::vector<std::uint8_t>;

// One 24-bit RGB pixel.
struct RGB {
    std::uint8_t r, g, b;
    bool operator==(const RGB&) const = default;
};

// A pixel coordinate (column x, row y).
struct Point {
    std::size_t x, y;
    bool operator==(const Point&) const = default;
};

}  // namespace treelogic
