#pragma once
// PAQO: tile-based image store.
//
// The image is cut into square tiles (default 32x32). Each distinct tile is
// stored once (identical tiles share one copy) in the cheapest of three forms:
//   uniform - one colour, no payload
//   palette - up to 256 colours plus a packed index per pixel (1-8 bits each)
//   raw     - 3 bytes per pixel, when a palette would not be smaller
// A colour index (Postings) answers "which pixels have colour c?".
#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#include "core.hpp"
#include "postings.hpp"

namespace treelogic {

class PAQO {
public:
    PAQO(std::size_t width, std::size_t height, std::span<const RGB> pixels, std::size_t tile = 32)
        : width_(width), height_(height), side_(tile) {
        if (!width || !height || !tile || width > std::numeric_limits<std::size_t>::max() / height ||
            pixels.size() != width * height)
            throw std::invalid_argument("dimensions");

        TileBuilder builder;
        // Tiles to dedupe against: hash of the raw bytes -> candidate tile ids.
        std::unordered_map<std::uint64_t, std::vector<std::size_t>> by_hash;
        std::vector<Bytes> raw_of_tile;  // raw bytes of each stored tile, for exact comparison

        for (std::size_t y = 0; y < height; y += side_) {
            for (std::size_t x = 0; x < width; x += side_) {
                std::size_t tw = std::min(side_, width - x), th = std::min(side_, height - y);
                builder.scan(pixels, width, x, y, tw, th);

                // Hash collisions are resolved by comparing the actual bytes.
                auto& candidates = by_hash[hash_tile(tw, th, builder.raw)];
                auto same = std::find_if(candidates.begin(), candidates.end(), [&](std::size_t id) {
                    return tiles_[id].w == tw && tiles_[id].h == th && raw_of_tile[id] == builder.raw;
                });
                if (same != candidates.end()) {
                    refs_.push_back(*same);
                    continue;
                }
                candidates.push_back(tiles_.size());
                refs_.push_back(tiles_.size());
                raw_of_tile.push_back(builder.raw);
                tiles_.push_back(builder.encode(tw, th));
            }
        }
        postings_.build(pixels.size(), [&](std::size_t i) { return color_key(pixels[i]); });
    }

    RGB at(std::size_t x, std::size_t y) const {
        if (x >= width_ || y >= height_) throw std::out_of_range("pixel");
        const Tile& t = tiles_[refs_[(y / side_) * tile_columns() + x / side_]];
        return t.pixel((y % side_) * t.w + x % side_);
    }

    std::vector<RGB> reconstruct() const {
        std::vector<RGB> image(width_ * height_);
        for (std::size_t r = 0; r < refs_.size(); ++r) {
            const Tile& t = tiles_[refs_[r]];
            std::size_t x0 = (r % tile_columns()) * side_, y0 = (r / tile_columns()) * side_;
            for (std::size_t j = 0; j < t.h; ++j) {
                RGB* row = image.data() + (y0 + j) * width_ + x0;
                if (t.payload.empty() && !t.raw) {
                    std::fill_n(row, t.w, t.palette[0]);  // uniform tile
                } else {
                    for (std::size_t i = 0; i < t.w; ++i) row[i] = t.pixel(j * t.w + i);
                }
            }
        }
        return image;
    }

    // Row-major pixel indices (y * width + x) with colour p, ascending.
    std::vector<std::size_t> find(RGB p) const {
        std::uint32_t key = color_key(p);
        auto it = std::lower_bound(postings_.keys.begin(), postings_.keys.end(), key);
        if (it == postings_.keys.end() || *it != key) return {};
        auto group = postings_.group(static_cast<std::size_t>(it - postings_.keys.begin()));
        return {group.begin(), group.end()};
    }

    std::size_t unique_tiles() const { return tiles_.size(); }

    // Tile references + palettes + payloads (excludes postings and metadata).
    std::size_t encoded_payload_bytes() const {
        std::size_t bytes = refs_.size() * sizeof(std::size_t);
        for (const Tile& t : tiles_) bytes += t.palette.size() * 3 + t.payload.size();
        return bytes;
    }

private:
    struct Tile {
        std::size_t w, h;
        std::vector<RGB> palette;
        Bytes payload;      // raw RGB bytes, or packed palette indices
        bool raw = false;
        unsigned bits = 8;  // bits per packed palette index

        RGB pixel(std::size_t i) const {
            if (raw) return {payload[3 * i], payload[3 * i + 1], payload[3 * i + 2]};
            if (payload.empty()) return palette[0];
            return palette[read_bits(payload, i, bits)];
        }
    };

    // Collects one tile's raw bytes and palette. Reused across tiles so its
    // buffers and lookup table are allocated only once.
    struct TileBuilder {
        static constexpr unsigned kSlots = 1024;  // open-addressing table, > 256 colours
        static constexpr std::size_t kMaxPalette = 256;

        Bytes raw;
        std::vector<RGB> palette;
        Bytes palette_index;  // one palette index per pixel
        bool too_many_colors = false;

        // Table entries are valid only when stamp == current generation, so
        // starting a new tile clears the table in O(1).
        std::array<std::uint32_t, kSlots> slot_color{}, slot_stamp{};
        std::array<std::uint8_t, kSlots> slot_index{};
        std::uint32_t generation = 0;

        void scan(std::span<const RGB> pixels, std::size_t width, std::size_t x, std::size_t y,
                  std::size_t tw, std::size_t th) {
            raw.clear();
            palette.clear();
            palette_index.clear();
            too_many_colors = false;
            ++generation;
            for (std::size_t j = 0; j < th; ++j) {
                for (RGB p : pixels.subspan((y + j) * width + x, tw)) {
                    raw.insert(raw.end(), {p.r, p.g, p.b});
                    if (!too_many_colors) add_to_palette(p);
                }
            }
        }

        void add_to_palette(RGB p) {
            std::uint32_t color = color_key(p);
            unsigned slot = (color * 2654435761u) >> 22;  // Knuth multiplicative hash -> 10 bits
            while (slot_stamp[slot] == generation && slot_color[slot] != color) slot = (slot + 1) % kSlots;

            if (slot_stamp[slot] != generation) {  // new colour
                if (palette.size() == kMaxPalette) {
                    too_many_colors = true;
                    return;
                }
                slot_stamp[slot] = generation;
                slot_color[slot] = color;
                slot_index[slot] = static_cast<std::uint8_t>(palette.size());
                palette.push_back(p);
            }
            palette_index.push_back(slot_index[slot]);
        }

        Tile encode(std::size_t tw, std::size_t th) const {
            Tile t{tw, th, {}, {}, false};
            if (!too_many_colors && palette.size() == 1) {
                t.palette = palette;  // uniform
                return t;
            }
            unsigned bits = 1;
            while ((1u << bits) < palette.size()) ++bits;
            std::size_t packed_size = (palette_index.size() * bits + 7) / 8;

            if (too_many_colors || palette.size() * 3 + packed_size >= raw.size()) {
                t.raw = true;
                t.payload = raw;
                return t;
            }
            t.palette = palette;
            t.bits = bits;
            t.payload.assign(packed_size, 0);
            for (std::size_t i = 0; i < palette_index.size(); ++i) write_bits(t.payload, i, bits, palette_index[i]);
            return t;
        }
    };

    static std::uint32_t color_key(RGB p) { return (std::uint32_t(p.r) << 16) | (std::uint32_t(p.g) << 8) | p.b; }

    // FNV-1a over tile dimensions and bytes.
    static std::uint64_t hash_tile(std::size_t w, std::size_t h, const Bytes& raw) {
        std::uint64_t hash = 0xcbf29ce484222325ULL;
        auto mix = [&](std::uint64_t v) { hash = (hash ^ v) * 0x100000001b3ULL; };
        mix(w);
        mix(h);
        for (std::uint8_t b : raw) mix(b);
        return hash;
    }

    // Packed values are stored LSB-first: value i occupies bits [i*bits, i*bits + bits).
    // With bits <= 8 a value spans at most two bytes.
    static void write_bits(Bytes& out, std::size_t i, unsigned bits, unsigned value) {
        std::size_t pos = i * bits, byte = pos / 8, offset = pos % 8;
        out[byte] |= static_cast<std::uint8_t>(value << offset);
        if (offset + bits > 8) out[byte + 1] |= static_cast<std::uint8_t>(value >> (8 - offset));
    }
    static unsigned read_bits(const Bytes& in, std::size_t i, unsigned bits) {
        std::size_t pos = i * bits, byte = pos / 8, offset = pos % 8;
        unsigned window = in[byte];
        if (offset + bits > 8) window |= unsigned(in[byte + 1]) << 8;
        return (window >> offset) & ((1u << bits) - 1);
    }

    std::size_t tile_columns() const { return (width_ + side_ - 1) / side_; }

    std::size_t width_, height_, side_;
    std::vector<Tile> tiles_;
    std::vector<std::size_t> refs_;  // tile id for each tile position, row-major
    detail::Postings postings_;
};

}  // namespace treelogic
