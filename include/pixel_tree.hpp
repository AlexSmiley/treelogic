#pragma once
// PixelTree: an image stored in two trees.
//
// 1. Colour octree (8-ary). An RGB colour is 8 bit-planes; at depth d the branch
//    is the 3-bit number (r_bit, g_bit, b_bit) of plane 7-d. A colour is thus a
//    path of 8 branches. The octree is *sparse*: each node keeps an 8-bit mask
//    of which children exist, and the existing children are stored next to each
//    other, so child b sits at  first + popcount(mask bits below b).
//    Leaves point into Postings, which list the pixels with that colour.
//
// 2. Spatial quadtree (4-ary). The image is split into quarters until a region
//    has one colour. Lookup by (x, y) descends through the quarters.
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <vector>

#include "core.hpp"
#include "postings.hpp"

namespace treelogic {

class PixelTree {
public:
    PixelTree(std::size_t width, std::size_t height, std::span<const RGB> pixels)
        : width_(width), height_(height) {
        if (!width || !height || width > std::numeric_limits<std::size_t>::max() / height ||
            pixels.size() != width * height)
            throw std::invalid_argument("image dimensions");

        build_octree(pixels);

        regions_.resize(1);  // root region
        build_region(pixels, 0, {0, 0, width, height});
        regions_.shrink_to_fit();
        region_count_ = count_regions(0, {0, 0, width, height});
    }

    // All coordinates with colour c, in row-major order.
    std::vector<Point> find(RGB c) const {
        std::uint32_t code = color_code(c);
        std::uint32_t node = 0;
        for (int depth = 0; depth < 8; ++depth) {
            unsigned branch = (code >> (3 * (7 - depth))) & 7u;
            std::uint8_t mask = octree_[node].child_mask;
            if (!((mask >> branch) & 1u)) return {};
            unsigned earlier_siblings = std::popcount(static_cast<unsigned>(mask & ((1u << branch) - 1)));
            node = octree_[node].first_child + earlier_siblings;
        }
        // At a leaf, first_child holds the colour's position in the postings.
        auto pixels = postings_.group(octree_[node].first_child);

        std::vector<Point> points;
        points.reserve(pixels.size());
        // Indices are ascending, so the row only moves forward: no division per point.
        std::size_t y = 0, row_start = 0;
        for (std::size_t i : pixels) {
            while (i >= row_start + width_) {
                row_start += width_;
                ++y;
            }
            points.push_back({i - row_start, y});
        }
        return points;
    }

    RGB at(std::size_t x, std::size_t y) const {
        if (x >= width_ || y >= height_) throw std::out_of_range("pixel");
        std::uint32_t node = 0;
        Rect r{0, 0, width_, height_};
        // Branch-free descent (random coordinates would mispredict branches).
        while (std::uint32_t first = regions_[node].first_child) {
            std::size_t half_w = r.w / 2, half_h = r.h / 2;
            std::size_t right = x >= r.x + half_w, bottom = y >= r.y + half_h;
            r.x += half_w * right;
            r.y += half_h * bottom;
            r.w = half_w + ((r.w & 1) & right);  // right half is w - w/2 wide
            r.h = half_h + ((r.h & 1) & bottom);
            node = first + static_cast<std::uint32_t>(bottom * 2 + right);
        }
        return regions_[node].color;
    }

    std::vector<RGB> reconstruct() const {
        std::vector<RGB> image(width_ * height_);
        paint(image, 0, {0, 0, width_, height_});
        return image;
    }

    // Calls f(x, y, w, h, color) for every leaf (single-colour) region of the quadtree.
    template <class F>
    void for_each_region(F&& f) const {
        visit_leaves(0, {0, 0, width_, height_}, f);
    }

    std::size_t spatial_nodes() const { return region_count_; }
    std::size_t color_nodes() const { return octree_.size(); }

private:
    struct OctreeNode {
        std::uint32_t first_child = 0;  // for leaves: index into postings
        std::uint8_t child_mask = 0;    // bit b set = child b exists
    };

    // first_child == 0 means leaf (the root, index 0, is never anyone's child).
    // Children are four consecutive slots: top-left, top-right, bottom-left, bottom-right.
    struct Region {
        RGB color{};
        std::uint32_t first_child = 0;
    };

    struct Rect {
        std::size_t x, y, w, h;
    };

    // Splits r into up to four quarters. A quarter is empty when r is 1 wide or 1 tall.
    static std::array<Rect, 4> quarters(Rect r) {
        std::size_t left_w = r.w / 2, top_h = r.h / 2;
        return {{{r.x, r.y, left_w, top_h},
                 {r.x + left_w, r.y, r.w - left_w, top_h},
                 {r.x, r.y + top_h, left_w, r.h - top_h},
                 {r.x + left_w, r.y + top_h, r.w - left_w, r.h - top_h}}};
    }
    static bool empty(Rect r) { return r.w == 0 || r.h == 0; }

    // Interleaves the bits of r, g, b so each 3-bit group is one octree branch:
    // bits 3i+2, 3i+1, 3i hold r_i, g_i, b_i.
    static std::uint32_t color_code(RGB c) {
        static const auto spread = [] {
            std::array<std::uint32_t, 256> table{};
            for (unsigned v = 0; v < 256; ++v)
                for (unsigned bit = 0; bit < 8; ++bit) table[v] |= ((v >> bit) & 1u) << (3 * bit);
            return table;
        }();
        return (spread[c.r] << 2) | (spread[c.g] << 1) | spread[c.b];
    }

    void build_octree(std::span<const RGB> pixels) {
        postings_.build(pixels.size(), [&](std::size_t i) { return color_code(pixels[i]); });

        // level[d] = sorted distinct colour prefixes of d branches (level[8] = full colours).
        std::array<std::vector<std::uint32_t>, 9> level;
        level[8] = postings_.keys;
        for (int d = 7; d >= 0; --d)
            for (std::uint32_t code : level[d + 1])
                if (level[d].empty() || level[d].back() != (code >> 3)) level[d].push_back(code >> 3);

        // Breadth-first layout: all depth-d nodes, then all depth-(d+1) nodes, ...
        std::array<std::size_t, 10> level_start{};
        for (int d = 0; d < 9; ++d) level_start[d + 1] = level_start[d] + level[d].size();
        octree_.assign(level_start[9], {});

        for (int d = 0; d < 8; ++d) {
            std::size_t parent = 0;
            for (std::size_t c = 0; c < level[d + 1].size(); ++c) {
                std::uint32_t code = level[d + 1][c];
                while (level[d][parent] != (code >> 3)) ++parent;  // both lists are sorted
                OctreeNode& node = octree_[level_start[d] + parent];
                if (node.child_mask == 0) node.first_child = static_cast<std::uint32_t>(level_start[d + 1] + c);
                node.child_mask |= static_cast<std::uint8_t>(1u << (code & 7));
            }
        }
        for (std::size_t k = 0; k < level[8].size(); ++k)
            octree_[level_start[8] + k].first_child = static_cast<std::uint32_t>(k);
    }

    // Bottom-up build, O(pixels): build the four quarters first; if they are all
    // leaves of the same colour, drop them and make this region a leaf.
    void build_region(std::span<const RGB> pixels, std::uint32_t id, Rect r) {
        if (r.w == 1 && r.h == 1) {
            regions_[id].color = pixels[r.y * width_ + r.x];
            return;
        }
        std::size_t first = regions_.size();
        if (first + 4 > std::numeric_limits<std::uint32_t>::max()) throw std::length_error("quadtree node limit");
        regions_.resize(first + 4);

        bool all_leaves = true, all_same = true, have_color = false;
        RGB color{};
        auto parts = quarters(r);
        for (unsigned q = 0; q < 4; ++q) {
            if (empty(parts[q])) continue;
            auto child = static_cast<std::uint32_t>(first + q);
            build_region(pixels, child, parts[q]);
            const Region& built = regions_[child];  // read after recursion (vector may have grown)
            if (built.first_child) all_leaves = false;
            else if (!have_color) color = built.color, have_color = true;
            else if (built.color != color) all_same = false;
        }

        if (all_leaves && all_same) {
            regions_.resize(first);  // the four slots are the last ones allocated
            regions_[id] = {color, 0};
        } else {
            regions_[id] = {pixels[r.y * width_ + r.x], static_cast<std::uint32_t>(first)};
        }
    }

    void paint(std::vector<RGB>& image, std::uint32_t id, Rect r) const {
        const Region& region = regions_[id];
        if (!region.first_child) {
            for (std::size_t y = r.y; y < r.y + r.h; ++y)
                std::fill_n(image.begin() + static_cast<std::ptrdiff_t>(y * width_ + r.x), r.w, region.color);
            return;
        }
        auto parts = quarters(r);
        for (unsigned q = 0; q < 4; ++q)
            if (!empty(parts[q])) paint(image, region.first_child + q, parts[q]);
    }

    template <class F>
    void visit_leaves(std::uint32_t id, Rect r, F& f) const {
        const Region& region = regions_[id];
        if (!region.first_child) {
            f(r.x, r.y, r.w, r.h, region.color);
            return;
        }
        auto parts = quarters(r);
        for (unsigned q = 0; q < 4; ++q)
            if (!empty(parts[q])) visit_leaves(region.first_child + q, parts[q], f);
    }

    std::size_t count_regions(std::uint32_t id, Rect r) const {
        const Region& region = regions_[id];
        if (!region.first_child) return 1;
        std::size_t count = 1;
        auto parts = quarters(r);
        for (unsigned q = 0; q < 4; ++q)
            if (!empty(parts[q])) count += count_regions(region.first_child + q, parts[q]);
        return count;
    }

    std::vector<OctreeNode> octree_;
    detail::Postings postings_;
    std::vector<Region> regions_;
    std::size_t region_count_ = 0;
    std::size_t width_, height_;
};

}  // namespace treelogic
