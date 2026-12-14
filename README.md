# TreeLogic V0.5
Experimental C++23 binary and pixel trees.

BinaryTree stores byte sequences as one-bit trie paths, supports exact membership and reconstructs all unique sequences. Empty sequences and prefix keys are supported. File metadata, arbitrary substring search and disk persistence are not implemented.

PixelTree builds an RGB octree (eight levels) with coordinate postings and a spatial quadtree with uniform-region leaves. Supports exact color search, coordinate lookup and lossless RGB reconstruction, including odd and rectangular dimensions. Input is decoded RGB, not PNG/JPEG files. Immutable image after construction.

Code layout (`include/`): `core.hpp` shared types, `trie.hpp` + `binary_tree.hpp` bit-level tree, `postings.hpp` + `pixel_tree.hpp` colour octree and spatial quadtree, `bart.hpp` adaptive radix tree, `patricia.hpp`, `avl.hpp`, `compressed.hpp`, `paqo.hpp` tiled images, `chunks.hpp`, `archive.hpp`. `treelogic.hpp` includes the core set. Each header starts with a comment explaining its algorithm; format with the included `.clang-format`.

Build and test:
```sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```
Benchmark every engine (time and heap per key/pixel): `build/treelogic_full_bench [keys] [image_side]`. See research/V0.5.md for measured results and which tree shape to use.

BinaryTree's dense child arrays are a baseline, not a compression claim. Next: sparse nodes, compressed paths, file codecs, persistence and comparative benchmarks. CI results must be checked independently.
