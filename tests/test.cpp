#include <iostream>
#include <random>
#include <set>

#include "treelogic.hpp"
#define CHECK(x)                                \
    do {                                        \
        if (!(x)) throw std::runtime_error(#x); \
    } while (false)
int main() {
    using namespace treelogic;
    BinaryTree t;
    Bytes a{0, 255}, b{0}, empty{};
    t.insert(a);
    t.insert(b);
    t.insert(empty);
    t.insert(a);
    CHECK(t.contains(a));
    CHECK(t.contains(b));
    CHECK(t.contains(empty));
    CHECK(!t.contains(Bytes{1}));
    auto all = t.retrieve_all();
    CHECK(all.size() == 3);
    CHECK(all[0] == empty);
    CHECK(all[1] == b);
    CHECK(all[2] == a);
    std::mt19937 rng(42);
    std::set<Bytes> expected{a, b, empty};
    for (int i = 0; i < 1000; ++i) {
        Bytes k(rng() % 20);
        for (auto &v : k) v = rng();
        t.insert(k);
        expected.insert(k);
        CHECK(t.contains(k));
    }
    all = t.retrieve_all();
    CHECK(std::vector<Bytes>(expected.begin(), expected.end()) == all);
    RGB red{255, 0, 0}, blue{0, 0, 255};
    for (unsigned h = 1; h <= 9; ++h)
        for (unsigned w = 1; w <= 9; ++w) {
            std::vector<RGB> img(w * h);
            for (auto &p : img) p = rng() % 2 ? red : blue;
            PixelTree p(w, h, img);
            CHECK(p.reconstruct() == img);
            std::vector<Point> matches;
            for (unsigned y = 0; y < h; ++y)
                for (unsigned x = 0; x < w; ++x)
                    if (img[y * w + x] == red) matches.push_back({x, y});
            CHECK(p.find(red) == matches);
            CHECK(p.find({1, 2, 3}).empty());
        }
    std::vector<RGB> flat(64, red);
    PixelTree p(8, 8, flat);
    CHECK(p.spatial_nodes() == 1);
    CHECK(p.find(red).size() == 64);
    std::cout << "All tests passed\n";
}
