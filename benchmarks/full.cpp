// Full benchmark: every byte engine and every image engine, with time and live heap bytes.
// Usage: treelogic_full [keys=200000] [image_side=1024]
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <new>
#include <random>
#include <set>
#include <string>
#include <unordered_set>

#include "avl.hpp"
#include "bart.hpp"
#include "compressed.hpp"
#include "paqo.hpp"
#include "patricia.hpp"
#include "treelogic.hpp"

static std::atomic<long long> g_live{0};
void* operator new(std::size_t n) {
    if (void* p = std::malloc(n + 16)) {
        *static_cast<std::size_t*>(p) = n;
        g_live += n;
        return static_cast<char*>(p) + 16;
    }
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept {
    if (!p) return;
    auto b = static_cast<char*>(p) - 16;
    g_live -= *reinterpret_cast<std::size_t*>(b);
    std::free(b);
}
void operator delete(void* p, std::size_t) noexcept {
    operator delete(p);
}

using treelogic::Bytes;
using treelogic::RGB;
struct Ordered {
    std::set<Bytes> d;
    void insert(const Bytes& b) { d.insert(b); }
    bool contains(const Bytes& b) const { return d.contains(b); }
};
struct Hash {
    std::unordered_set<std::string> d;
    void insert(const Bytes& b) { d.emplace(b.begin(), b.end()); }
    bool contains(const Bytes& b) const { return d.contains(std::string(b.begin(), b.end())); }
};

template <class T>
void run(const char* name, const char* set, const std::vector<Bytes>& keys, const std::vector<Bytes>& misses) {
    using namespace std::chrono;
    auto before = g_live.load();
    auto t = std::make_unique<T>();
    auto a = steady_clock::now();
    for (auto& k : keys) t->insert(k);
    auto b = steady_clock::now();
    std::size_t hits = 0;
    for (auto& k : keys) hits += t->contains(k);
    auto c = steady_clock::now();
    std::size_t false_hits = 0;
    for (auto& k : misses) false_hits += t->contains(k);
    auto d = steady_clock::now();
    auto mem = g_live.load() - before;
    std::cout << name << ',' << set << ',' << keys.size() << ',' << duration<double, std::milli>(b - a).count() << ','
              << duration<double, std::milli>(c - b).count() << ',' << duration<double, std::milli>(d - c).count()
              << ',' << mem / double(keys.size()) << '\n';
    if (hits != keys.size() || false_hits) throw std::runtime_error(std::string("wrong result: ") + name);
}

template <class F>
void keyset(const char* set, F gen, std::size_t n) {
    std::mt19937 rng(42);
    std::set<Bytes> uniq;
    std::vector<Bytes> keys;
    while (keys.size() < n) {
        auto k = gen(rng);
        if (uniq.insert(k).second) keys.push_back(k);
    }
    std::vector<Bytes> misses;
    while (misses.size() < n / 4) {
        auto k = gen(rng);
        if (!uniq.contains(k)) misses.push_back(k);
    }
    uniq.clear();
    run<treelogic::BinaryTree>("binary", set, keys, misses);
    run<treelogic::Patricia>("patricia", set, keys, misses);
    run<treelogic::CompressedTree>("compressed", set, keys, misses);
    run<treelogic::BART>("bart", set, keys, misses);
    run<treelogic::AVL>("avl", set, keys, misses);
    run<Ordered>("std_set", set, keys, misses);
    run<Hash>("hash_set", set, keys, misses);
}

template <class T>
void image(const char* name, const char* kind, std::size_t side, const std::vector<RGB>& px) {
    using namespace std::chrono;
    auto before = g_live.load();
    auto a = steady_clock::now();
    auto t = std::make_unique<T>(side, side, px);
    auto b = steady_clock::now();
    auto mem = g_live.load() - before;
    auto out = t->reconstruct();
    auto c = steady_clock::now();
    std::mt19937 rng(7);
    std::size_t found = 0;
    for (int i = 0; i < 200; ++i) {
        auto p = px[rng() % px.size()];
        found += t->find(p).size();
    }
    auto d = steady_clock::now();
    static volatile unsigned sink;
    unsigned acc = 0;
    for (int i = 0; i < 1000000; ++i) {
        auto p = t->at(rng() % side, rng() % side);
        acc += p.r + p.g + p.b;
    }
    sink = acc;
    auto e = steady_clock::now();
    std::cout << name << ',' << kind << ',' << side << 'x' << side << ',' << duration<double, std::milli>(b - a).count()
              << ',' << duration<double, std::milli>(c - b).count() << ','
              << duration<double, std::milli>(d - c).count() << ',' << duration<double, std::milli>(e - d).count()
              << ',' << mem / double(px.size()) << '\n';
    if (out != px) throw std::runtime_error(std::string("bad reconstruct: ") + name);
    sink = sink + unsigned(found);
}

int main(int argc, char** argv) {
    std::size_t n = argc > 1 ? std::stoull(argv[1]) : 200000;
    std::size_t side = argc > 2 ? std::stoull(argv[2]) : 1024;
    std::cout << "engine,keyset,keys,insert_ms,hit_lookup_ms,miss_lookup_ms,heap_bytes_per_key\n";
    keyset(
        "random16",
        [](auto& r) {
            Bytes k(16);
            for (auto& v : k) v = r();
            return k;
        },
        n);
    keyset(
        "paths",
        [](auto& r) {
            std::string s = "/home/user/";
            static const char* dirs[] = {"docs/", "images/", "src/", "music/", "video/"};
            for (int d = 0; d < 3; ++d) s += dirs[r() % 5];
            s += "file_" + std::to_string(r() % 1000000) + (r() % 2 ? ".txt" : ".png");
            return Bytes(s.begin(), s.end());
        },
        n);
    std::cout << "\nengine,image,size,build_ms,reconstruct_ms,find200_ms,at1M_ms,heap_bytes_per_pixel\n";
    std::mt19937 rng(1);
    std::vector<RGB> noise(side * side), flat(side * side), photo(side * side);
    for (auto& p : noise) p = {uint8_t(rng()), uint8_t(rng()), uint8_t(rng())};
    for (std::size_t y = 0; y < side; ++y)
        for (std::size_t x = 0; x < side; ++x) {
            flat[y * side + x] = (x / 128 + y / 128) % 2 ? RGB{20, 120, 200} : RGB{250, 250, 250};
            photo[y * side + x] = {uint8_t(x * 255 / side), uint8_t(y * 255 / side), uint8_t((x ^ y) & 0xF0)};
        }
    for (auto* set : {"flat", "gradient", "noise"}) {
        auto& px = std::string(set) == "flat" ? flat : std::string(set) == "gradient" ? photo : noise;
        image<treelogic::PixelTree>("pixeltree", set, side, px);
        image<treelogic::PAQO>("paqo", set, side, px);
    }
}
