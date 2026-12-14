// V0.5 regression: compact trie, sparse octree, compact quadtree, CSR postings and packed PAQO.
#include <random>
#include <set>

#include "bart.hpp"
#include "paqo.hpp"
#include "treelogic.hpp"
int main() {
    using namespace treelogic;
    std::mt19937 r(5);
    // Sparse octree node counts match the dense trie definition: root + one node per distinct prefix.
    {
        std::vector<RGB> one(12, {9, 9, 9});
        PixelTree t(4, 3, one);
        if (t.color_nodes() != 9 || t.spatial_nodes() != 1) return 1;
    }
    {
        std::vector<RGB> two{{0, 0, 0}, {255, 255, 255}};
        PixelTree t(2, 1, two);
        if (t.color_nodes() != 17 || t.spatial_nodes() != 3) return 2;
    }
    for (int trial = 0; trial < 120; ++trial) {
        size_t w = 1 + r() % 45, h = 1 + r() % 45;
        unsigned n = 1 + r() % (trial % 2 ? 5 : 300);
        std::vector<RGB> pal(n);
        for (auto& p : pal) p = {uint8_t(r()), uint8_t(r()), uint8_t(r())};
        std::vector<RGB> img(w * h);
        for (size_t i = 0; i < img.size(); ++i)
            img[i] = trial % 3 ? pal[r() % n] : pal[((i % w) / 4 + (i / w) / 3) % n];
        PixelTree t(w, h, img);
        PAQO q(w, h, img, 1 + r() % 20);
        if (t.reconstruct() != img || q.reconstruct() != img) return 3;
        for (size_t y = 0; y < h; ++y)
            for (size_t x = 0; x < w; ++x)
                if (t.at(x, y) != img[y * w + x] || q.at(x, y) != img[y * w + x]) return 4;
        for (auto c : pal) {
            std::vector<Point> pts;
            std::vector<size_t> idx;
            for (size_t i = 0; i < img.size(); ++i)
                if (img[i] == c) {
                    pts.push_back({i % w, i / w});
                    idx.push_back(i);
                }
            if (t.find(c) != pts || q.find(c) != idx) return 5;
        }
        RGB absent{1, 2, 3};
        if (std::find(img.begin(), img.end(), absent) == img.end() &&
            (!t.find(absent).empty() || !q.find(absent).empty()))
            return 6;
    }
    // Palette tile chosen when packed size beats raw: 4 colours in a 32x32 tile -> 2-bit indices.
    {
        std::vector<RGB> p(1024);
        for (size_t i = 0; i < p.size(); ++i) p[i] = {uint8_t(i % 4), 0, 0};
        PAQO q(32, 32, p);
        if (q.encoded_payload_bytes() != sizeof(size_t) + 4 * 3 + 256) return 7;
    }
    BinaryTree b;
    std::set<Bytes> ref;
    for (int i = 0; i < 5000; ++i) {
        Bytes k(r() % 8);
        for (auto& v : k) v = r() % (i % 2 ? 3 : 256);
        b.insert(k);
        ref.insert(k);
    }
    if (b.retrieve_all() != std::vector<Bytes>(ref.begin(), ref.end())) return 8;
    for (int i = 0; i < 5000; ++i) {
        Bytes k(r() % 8);
        for (auto& v : k) v = r() % 3;
        if (b.contains(k) != ref.contains(k)) return 9;
    }
    BART a;
    for (auto& k : ref) a.insert(k);
    for (auto& k : ref)
        if (!a.contains(k)) return 10;
    if (a.contains(Bytes{7, 7, 7, 7, 7, 7, 7, 7, 7})) return 11;
    return 0;
}
