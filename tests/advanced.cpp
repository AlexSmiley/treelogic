#include <random>
#include <set>
#include <sstream>

#include "archive.hpp"
#include "avl.hpp"
#include "patricia.hpp"
int main() {
    using namespace treelogic;
    Patricia p;
    AVL a;
    BinaryTree b;
    std::set<Bytes> ref;
    std::mt19937 r(42);
    for (int i = 0; i < 2000; ++i) {
        Bytes k(r() % 12);
        for (auto& v : k) v = r() % 16;
        p.insert(k);
        a.insert(k);
        b.insert(k);
        ref.insert(k);
    }
    for (auto& k : ref)
        if (!p.contains(k) || !a.contains(k)) return 1;
    for (int i = 0; i < 2000; ++i) {
        Bytes k(r() % 12);
        for (auto& v : k) v = r() % 16;
        if (p.contains(k) != ref.contains(k) || a.contains(k) != ref.contains(k)) return 2;
    }
    std::stringstream s;
    write_archive(b, s);
    auto restored = read_archive(s);
    if (restored.retrieve_all() != std::vector<Bytes>(ref.begin(), ref.end())) return 3;
    return 0;
}
