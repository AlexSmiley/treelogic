#include <random>
#include <set>

#include "bart.hpp"
#include "paqo.hpp"
int main() {
    using namespace treelogic;
    BART b;
    std::set<Bytes> ref;
    std::mt19937 r(42);
    for (int i = 0; i < 10000; ++i) {
        Bytes k(r() % 24);
        for (auto& v : k) v = r();
        b.insert(k);
        ref.insert(k);
    }
    for (auto& k : ref)
        if (!b.contains(k)) return 1;
    for (int i = 0; i < 10000; ++i) {
        Bytes k(r() % 24);
        for (auto& v : k) v = r();
        if (b.contains(k) != ref.contains(k)) return 2;
    }
    for (size_t h : {1, 7, 33, 65})
        for (size_t w : {1, 8, 31, 64}) {
            std::vector<RGB> img(w * h);
            for (auto& p : img) p = {uint8_t(r()), uint8_t(r()), uint8_t(r())};
            PAQO q(w, h, img);
            if (q.reconstruct() != img) return 3;
            auto c = img.front();
            std::vector<size_t> expected;
            for (size_t i = 0; i < img.size(); ++i)
                if (img[i] == c) expected.push_back(i);
            if (q.find(c) != expected) return 4;
        }
    std::vector<RGB> flat(4096, {1, 2, 3});
    PAQO q(64, 64, flat);
    if (q.unique_tiles() != 1 || q.reconstruct() != flat) return 5;
    return 0;
}
