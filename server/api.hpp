#pragma once
// TreeLogic demo API: turns HTTP requests into calls on the real tree engines.
// No sockets here (see http.hpp), so the whole API can be tested directly.
//
// Data trees (every item is inserted into all byte engines at once):
//   POST /api/data/insert          body = item bytes
//   POST /api/data/contains        body = item bytes
//   GET  /api/data/items           stored items (sorted, from BinaryTree)
//   POST /api/data/reset
//   POST /api/data/benchmark?count=N&length=L
// Images (body = raw RGB, 3 bytes per pixel, row-major):
//   POST /api/image?width=W&height=H&tile=T
//   GET  /api/image/pixel?x=X&y=Y
//   GET  /api/image/find?r=R&g=G&b=B           counts and timings
//   GET  /api/image/find-mask?r=R&g=G&b=B      1 bit per pixel (octet-stream)
//   GET  /api/image/reconstruct?engine=pixeltree|paqo   raw RGB (octet-stream)
//   GET  /api/image/regions?limit=N            quadtree leaves [x,y,w,h,...]
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

#include "avl.hpp"
#include "bart.hpp"
#include "compressed.hpp"
#include "paqo.hpp"
#include "patricia.hpp"
#include "treelogic.hpp"

namespace treelogic::server {

struct Request {
    std::string method;  // "GET" or "POST"
    std::string path;    // without query string
    std::map<std::string, std::string> query;
    std::string body;
};

struct Response {
    int status = 200;
    std::string content_type = "application/json";
    std::string body;
};

// ---------- small helpers ----------

inline std::string json_string(std::string_view s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", c);
                    out += buf;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    return out + "\"";
}

inline Response error(int status, const std::string& message) {
    return {status, "application/json", "{\"error\":" + json_string(message) + "}"};
}

inline Response json(const std::ostringstream& out) { return {200, "application/json", out.str()}; }

inline Bytes to_bytes(const std::string& s) { return Bytes(s.begin(), s.end()); }

// Reads a non-negative integer query parameter, with a default and an upper bound.
inline std::size_t query_number(const Request& req, const std::string& name, std::size_t fallback,
                                std::size_t max) {
    auto it = req.query.find(name);
    if (it == req.query.end() || it->second.empty()) return fallback;
    std::size_t value = 0;
    for (char c : it->second) {
        if (c < '0' || c > '9') throw std::invalid_argument("parameter " + name + " must be a number");
        value = value * 10 + static_cast<std::size_t>(c - '0');
        if (value > max) throw std::invalid_argument("parameter " + name + " is too large");
    }
    return value;
}

template <class F>
double time_us(F&& f) {
    auto start = std::chrono::steady_clock::now();
    f();
    return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
}

// How an item looks in the UI: text if printable, otherwise hex.
inline std::string preview(const Bytes& item, std::size_t max = 80) {
    bool printable = std::all_of(item.begin(), item.end(), [](std::uint8_t c) { return c >= 32 && c < 127; });
    std::size_t shown = std::min(item.size(), printable ? max : max / 3);
    std::string out;
    if (printable) {
        out.assign(item.begin(), item.begin() + static_cast<std::ptrdiff_t>(shown));
    } else {
        static const char* hex = "0123456789abcdef";
        for (std::size_t i = 0; i < shown; ++i) {
            if (i) out += ' ';
            out += hex[item[i] >> 4];
            out += hex[item[i] & 15];
        }
    }
    if (shown < item.size()) out += "…";
    return out;
}

// The BinaryTree path of the first `max_bytes` bytes: one 0/1 node per bit.
inline std::string bit_path(const Bytes& item, std::size_t max_bytes = 6) {
    std::string out;
    for (std::size_t i = 0; i < item.size() && i < max_bytes; ++i) {
        if (i) out += ' ';
        for (int bit = 7; bit >= 0; --bit) out += ((item[i] >> bit) & 1) ? '1' : '0';
    }
    if (item.size() > max_bytes) out += " …";
    return out;
}

// ---------- byte engines behind one interface ----------

struct ByteEngine {
    std::string name;
    std::string shape;  // short description for the UI
    std::function<void(const Bytes&)> insert;
    std::function<bool(const Bytes&)> contains;
};

template <class Tree>
ByteEngine make_engine(std::string name, std::string shape, std::shared_ptr<Tree> tree) {
    return {std::move(name), std::move(shape), [tree](const Bytes& b) { tree->insert(b); },
            [tree](const Bytes& b) { return tree->contains(b); }};
}

struct HashBaseline {  // not a tree: reference point for the benchmark
    std::unordered_set<std::string> set;
    void insert(const Bytes& b) { set.emplace(b.begin(), b.end()); }
    bool contains(const Bytes& b) const { return set.contains(std::string(b.begin(), b.end())); }
};

struct DataTrees {
    std::shared_ptr<BinaryTree> binary = std::make_shared<BinaryTree>();
    std::vector<ByteEngine> engines;
    std::size_t total_bytes = 0;

    DataTrees(bool with_baseline = false) {
        engines.push_back(make_engine("BinaryTree", "binary, 1 bit per node", binary));
        engines.push_back(make_engine("Patricia", "binary, skips single-child chains", std::make_shared<Patricia>()));
        engines.push_back(make_engine("AVL", "balanced binary search tree", std::make_shared<AVL>()));
        engines.push_back(make_engine("CompressedTree", "byte radix tree, std::map children",
                                      std::make_shared<CompressedTree>()));
        engines.push_back(make_engine("BART", "adaptive 256-ary radix tree", std::make_shared<BART>()));
        if (with_baseline) engines.push_back(make_engine("hash set", "baseline, not a tree", std::make_shared<HashBaseline>()));
    }
};

// ---------- the API ----------

class Api {
public:
    Response handle(const Request& req) {
        try {
            if (req.path == "/api/data/insert" && req.method == "POST") return data_insert(req);
            if (req.path == "/api/data/contains" && req.method == "POST") return data_contains(req);
            if (req.path == "/api/data/items" && req.method == "GET") return data_items();
            if (req.path == "/api/data/reset" && req.method == "POST") return data_reset();
            if (req.path == "/api/data/benchmark" && req.method == "POST") return data_benchmark(req);
            if (req.path == "/api/image" && req.method == "POST") return image_load(req);
            if (req.path == "/api/image/pixel" && req.method == "GET") return image_pixel(req);
            if (req.path == "/api/image/find" && req.method == "GET") return image_find(req);
            if (req.path == "/api/image/find-mask" && req.method == "GET") return image_find_mask(req);
            if (req.path == "/api/image/reconstruct" && req.method == "GET") return image_reconstruct(req);
            if (req.path == "/api/image/regions" && req.method == "GET") return image_regions(req);
            return error(404, "unknown endpoint " + req.method + " " + req.path);
        } catch (const std::invalid_argument& e) {
            return error(400, e.what());
        } catch (const std::exception& e) {
            return error(500, e.what());
        }
    }

private:
    // ----- data -----

    Response data_insert(const Request& req) {
        Bytes item = to_bytes(req.body);
        bool existed = data_.binary->contains(item);
        std::ostringstream out;
        out << "{\"size\":" << item.size() << ",\"already_stored\":" << (existed ? "true" : "false")
            << ",\"bit_path\":" << json_string(bit_path(item)) << ",\"engines\":[";
        for (std::size_t i = 0; i < data_.engines.size(); ++i) {
            auto& engine = data_.engines[i];
            double us = time_us([&] { engine.insert(item); });
            out << (i ? "," : "") << "{\"name\":" << json_string(engine.name) << ",\"insert_us\":" << us << "}";
        }
        if (!existed) {
            ++item_count_;
            data_.total_bytes += item.size();
        }
        out << "]," << data_summary() << "}";
        return json(out);
    }

    Response data_contains(const Request& req) {
        Bytes item = to_bytes(req.body);
        std::ostringstream out;
        out << "{\"bit_path\":" << json_string(bit_path(item)) << ",\"engines\":[";
        for (std::size_t i = 0; i < data_.engines.size(); ++i) {
            auto& engine = data_.engines[i];
            bool found = false;
            double us = time_us([&] { found = engine.contains(item); });
            out << (i ? "," : "") << "{\"name\":" << json_string(engine.name)
                << ",\"found\":" << (found ? "true" : "false") << ",\"lookup_us\":" << us << "}";
        }
        out << "]}";
        return json(out);
    }

    Response data_items() {
        auto items = data_.binary->retrieve_all();  // sorted
        std::ostringstream out;
        out << "{" << data_summary() << ",\"items\":[";
        std::size_t shown = std::min<std::size_t>(items.size(), 500);
        for (std::size_t i = 0; i < shown; ++i)
            out << (i ? "," : "") << "{\"size\":" << items[i].size() << ",\"preview\":" << json_string(preview(items[i]))
                << ",\"bit_path\":" << json_string(bit_path(items[i], 3)) << "}";
        out << "],\"truncated\":" << (shown < items.size() ? "true" : "false") << "}";
        return json(out);
    }

    Response data_reset() {
        data_ = DataTrees();
        item_count_ = 0;
        std::ostringstream out;
        out << "{" << data_summary() << "}";
        return json(out);
    }

    std::string data_summary() const {
        std::ostringstream out;
        out << "\"item_count\":" << item_count_ << ",\"total_bytes\":" << data_.total_bytes
            << ",\"binary_tree_nodes\":" << data_.binary->nodes();
        out << ",\"shapes\":{";
        for (std::size_t i = 0; i < data_.engines.size(); ++i)
            out << (i ? "," : "") << json_string(data_.engines[i].name) << ":" << json_string(data_.engines[i].shape);
        out << "}";
        return out.str();
    }

    // Fresh engines, random keys: insert all, look all up, look up keys that are absent.
    Response data_benchmark(const Request& req) {
        std::size_t count = query_number(req, "count", 50000, 500000);
        std::size_t length = query_number(req, "length", 16, 256);
        if (count == 0 || length == 0) throw std::invalid_argument("count and length must be positive");

        std::mt19937 rng(42);
        auto random_key = [&] {
            Bytes k(length);
            for (auto& b : k) b = static_cast<std::uint8_t>(rng());
            return k;
        };
        std::vector<Bytes> keys(count), absent(count / 4 + 1);
        for (auto& k : keys) k = random_key();
        for (auto& k : absent) {
            k = random_key();
            k[0] ^= 0x80;  // tiny chance of collision; only affects the "found" count
        }

        DataTrees trees(true);
        std::ostringstream out;
        out << "{\"count\":" << count << ",\"length\":" << length << ",\"results\":[";
        for (std::size_t i = 0; i < trees.engines.size(); ++i) {
            auto& engine = trees.engines[i];
            double insert_us = time_us([&] {
                for (auto& k : keys) engine.insert(k);
            });
            std::size_t hits = 0;
            double hit_us = time_us([&] {
                for (auto& k : keys) hits += engine.contains(k);
            });
            double miss_us = time_us([&] {
                for (auto& k : absent) engine.contains(k);
            });
            out << (i ? "," : "") << "{\"name\":" << json_string(engine.name)
                << ",\"shape\":" << json_string(engine.shape) << ",\"insert_ms\":" << insert_us / 1000
                << ",\"lookup_ms\":" << hit_us / 1000 << ",\"miss_lookup_ms\":" << miss_us / 1000
                << ",\"all_found\":" << (hits == keys.size() ? "true" : "false") << "}";
        }
        out << "],\"binary_tree_nodes\":" << trees.binary->nodes() << "}";
        return json(out);
    }

    // ----- images -----

    struct ImageState {
        std::size_t width = 0, height = 0, tile = 32;
        std::vector<RGB> pixels;
        std::unique_ptr<PixelTree> pixel_tree;
        std::unique_ptr<PAQO> paqo;
    };

    const ImageState& loaded_image() const {
        if (!image_.pixel_tree) throw std::invalid_argument("no image loaded yet: POST /api/image first");
        return image_;
    }

    static RGB query_color(const Request& req) {
        return {static_cast<std::uint8_t>(query_number(req, "r", 0, 255)),
                static_cast<std::uint8_t>(query_number(req, "g", 0, 255)),
                static_cast<std::uint8_t>(query_number(req, "b", 0, 255))};
    }

    static std::string color_json(RGB c) {
        std::ostringstream out;
        out << "[" << int(c.r) << "," << int(c.g) << "," << int(c.b) << "]";
        return out.str();
    }

    Response image_load(const Request& req) {
        std::size_t width = query_number(req, "width", 0, 8192);
        std::size_t height = query_number(req, "height", 0, 8192);
        std::size_t tile = query_number(req, "tile", 32, 1024);
        if (!width || !height || !tile) throw std::invalid_argument("width, height and tile must be positive");
        if (req.body.size() != width * height * 3)
            throw std::invalid_argument("body must be width*height*3 bytes of RGB");

        ImageState next;
        next.width = width;
        next.height = height;
        next.tile = tile;
        next.pixels.resize(width * height);
        for (std::size_t i = 0; i < next.pixels.size(); ++i)
            next.pixels[i] = {static_cast<std::uint8_t>(req.body[3 * i]), static_cast<std::uint8_t>(req.body[3 * i + 1]),
                              static_cast<std::uint8_t>(req.body[3 * i + 2])};

        double tree_us = time_us([&] { next.pixel_tree = std::make_unique<PixelTree>(width, height, next.pixels); });
        double paqo_us = time_us([&] { next.paqo = std::make_unique<PAQO>(width, height, next.pixels, tile); });
        bool tree_lossless = next.pixel_tree->reconstruct() == next.pixels;
        bool paqo_lossless = next.paqo->reconstruct() == next.pixels;

        std::unordered_set<std::uint32_t> colors;
        for (RGB p : next.pixels) colors.insert((std::uint32_t(p.r) << 16) | (std::uint32_t(p.g) << 8) | p.b);
        std::size_t total_tiles = ((width + tile - 1) / tile) * ((height + tile - 1) / tile);

        image_ = std::move(next);
        std::ostringstream out;
        out << "{\"width\":" << width << ",\"height\":" << height << ",\"raw_bytes\":" << width * height * 3
            << ",\"distinct_colors\":" << colors.size() << ",\"pixeltree\":{\"build_ms\":" << tree_us / 1000
            << ",\"color_nodes\":" << image_.pixel_tree->color_nodes()
            << ",\"spatial_nodes\":" << image_.pixel_tree->spatial_nodes()
            << ",\"lossless\":" << (tree_lossless ? "true" : "false") << "},\"paqo\":{\"build_ms\":" << paqo_us / 1000
            << ",\"tile\":" << tile << ",\"total_tiles\":" << total_tiles
            << ",\"unique_tiles\":" << image_.paqo->unique_tiles()
            << ",\"payload_bytes\":" << image_.paqo->encoded_payload_bytes()
            << ",\"lossless\":" << (paqo_lossless ? "true" : "false") << "}}";
        return json(out);
    }

    Response image_pixel(const Request& req) {
        const auto& img = loaded_image();
        std::size_t x = query_number(req, "x", 0, img.width - 1), y = query_number(req, "y", 0, img.height - 1);
        RGB a{}, b{};
        double tree_us = time_us([&] { a = img.pixel_tree->at(x, y); });
        double paqo_us = time_us([&] { b = img.paqo->at(x, y); });
        std::ostringstream out;
        out << "{\"x\":" << x << ",\"y\":" << y << ",\"pixeltree\":{\"color\":" << color_json(a) << ",\"us\":" << tree_us
            << "},\"paqo\":{\"color\":" << color_json(b) << ",\"us\":" << paqo_us << "}}";
        return json(out);
    }

    Response image_find(const Request& req) {
        const auto& img = loaded_image();
        RGB c = query_color(req);
        std::vector<Point> points;
        std::vector<std::size_t> indices;
        double tree_us = time_us([&] { points = img.pixel_tree->find(c); });
        double paqo_us = time_us([&] { indices = img.paqo->find(c); });
        bool agree = points.size() == indices.size();
        for (std::size_t i = 0; agree && i < points.size(); ++i)
            agree = points[i].y * img.width + points[i].x == indices[i];
        std::ostringstream out;
        out << "{\"color\":" << color_json(c) << ",\"count\":" << points.size() << ",\"pixeltree_us\":" << tree_us
            << ",\"paqo_us\":" << paqo_us << ",\"engines_agree\":" << (agree ? "true" : "false") << ",\"first\":[";
        for (std::size_t i = 0; i < points.size() && i < 10; ++i)
            out << (i ? "," : "") << "[" << points[i].x << "," << points[i].y << "]";
        out << "]}";
        return json(out);
    }

    Response image_find_mask(const Request& req) {
        const auto& img = loaded_image();
        std::string mask((img.width * img.height + 7) / 8, '\0');
        for (const Point& p : img.pixel_tree->find(query_color(req))) {
            std::size_t i = p.y * img.width + p.x;
            mask[i / 8] = static_cast<char>(mask[i / 8] | (1 << (i % 8)));
        }
        return {200, "application/octet-stream", std::move(mask)};
    }

    Response image_reconstruct(const Request& req) {
        const auto& img = loaded_image();
        auto engine = req.query.count("engine") ? req.query.at("engine") : "pixeltree";
        std::vector<RGB> pixels;
        if (engine == "pixeltree") pixels = img.pixel_tree->reconstruct();
        else if (engine == "paqo") pixels = img.paqo->reconstruct();
        else throw std::invalid_argument("engine must be pixeltree or paqo");
        std::string body(pixels.size() * 3, '\0');
        for (std::size_t i = 0; i < pixels.size(); ++i) {
            body[3 * i] = static_cast<char>(pixels[i].r);
            body[3 * i + 1] = static_cast<char>(pixels[i].g);
            body[3 * i + 2] = static_cast<char>(pixels[i].b);
        }
        return {200, "application/octet-stream", std::move(body)};
    }

    Response image_regions(const Request& req) {
        const auto& img = loaded_image();
        std::size_t limit = query_number(req, "limit", 20000, 200000);
        std::size_t total = 0;
        std::ostringstream rects;
        img.pixel_tree->for_each_region([&](std::size_t x, std::size_t y, std::size_t w, std::size_t h, RGB) {
            if (total < limit) rects << (total ? "," : "") << x << "," << y << "," << w << "," << h;
            ++total;
        });
        std::ostringstream out;
        out << "{\"total\":" << total << ",\"returned\":" << std::min(total, limit) << ",\"rects\":[" << rects.str()
            << "]}";
        return json(out);
    }

    DataTrees data_;
    std::size_t item_count_ = 0;
    ImageState image_;
};

}  // namespace treelogic::server
