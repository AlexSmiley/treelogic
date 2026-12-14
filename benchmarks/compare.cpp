#include <chrono>
#include <iostream>
#include <random>
#include <set>
#include <string>
#include <unordered_set>

#include "compressed.hpp"
#include "treelogic.hpp"
struct Ordered {
    std::set<treelogic::Bytes> data;
    void insert(const treelogic::Bytes& b) { data.insert(b); }
    bool contains(const treelogic::Bytes& b) const { return data.contains(b); }
};
struct Hash {
    std::unordered_set<std::string> data;
    void insert(const treelogic::Bytes& b) { data.emplace(b.begin(), b.end()); }
    bool contains(const treelogic::Bytes& b) const { return data.contains(std::string(b.begin(), b.end())); }
};
template <class T>
void run(const char* name, const std::vector<treelogic::Bytes>& keys) {
    using namespace std::chrono;
    T t;
    auto a = steady_clock::now();
    for (auto& k : keys) t.insert(k);
    auto b = steady_clock::now();
    std::size_t hits = 0;
    for (auto& k : keys) hits += t.contains(k);
    auto c = steady_clock::now();
    std::cout << name << ',' << keys.size() << ',' << duration<double, std::milli>(b - a).count() << ','
              << duration<double, std::milli>(c - b).count() << ',' << hits << '\n';
    if (hits != keys.size()) throw std::runtime_error("lookup failed");
}
int main(int argc, char** argv) {
    std::size_t n = argc > 1 ? std::stoull(argv[1]) : 10000;
    std::mt19937 rng(42);
    std::vector<treelogic::Bytes> keys(n, treelogic::Bytes(16));
    for (auto& k : keys)
        for (auto& v : k) v = rng();
    std::cout << "engine,keys,insert_ms,lookup_ms,hits\n";
    run<treelogic::BinaryTree>("binary", keys);
    run<treelogic::CompressedTree>("compressed", keys);
    run<Ordered>("ordered_set", keys);
    run<Hash>("hash_set", keys);
}
