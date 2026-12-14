#include "bart.hpp"
#include "chunks.hpp"
#include "paqo.hpp"
int main() {
    using namespace treelogic;
    ChunkStore s;
    Bytes b(100000, 42);
    auto r = s.insert(b, 64, 256, 63);
    auto n = s.unique_blocks();
    if (s.restore(r) != b || s.insert(b, 64, 256, 63) != r || s.unique_blocks() != n) return 1;
    for (unsigned colors : {2, 3, 4, 5, 16, 17, 128, 256}) {
        std::vector<RGB> p(1024);
        for (size_t i = 0; i < p.size(); ++i) p[i] = {uint8_t(i % colors), 0, 0};
        PAQO q(32, 32, p);
        if (q.reconstruct() != p) return 2;
    }
    BART t;
    for (unsigned i = 0; i < 256; ++i) t.insert(Bytes{uint8_t(i)});
    for (unsigned i = 0; i < 256; ++i)
        if (!t.contains(Bytes{uint8_t(i)})) return 3;
    return 0;
}
