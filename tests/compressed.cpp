#include "compressed.hpp"

#include <random>
#include <set>
int main() {
    using namespace treelogic;
    CompressedTree t;
    std::set<Bytes> ref;
    std::mt19937 rng(42);
    for (int i = 0; i < 10000; ++i) {
        Bytes b(rng() % 32);
        for (auto &v : b) v = rng() % 8;
        t.insert(b);
        ref.insert(b);
    }
    for (auto &b : ref)
        if (!t.contains(b)) return 1;
    for (int i = 0; i < 10000; ++i) {
        Bytes b(rng() % 32);
        for (auto &v : b) v = rng() % 8;
        if (t.contains(b) != ref.contains(b)) return 2;
    }
    return 0;
}
