#pragma once
#include "treelogic.hpp"
#include <memory>
namespace treelogic {
class Patricia {
 struct Node { Bytes key; std::size_t bit=0; std::unique_ptr<Node> child[2]; bool leaf=true; };
 std::unique_ptr<Node> root;
 // Encode each byte as a leading 1 followed by eight bits; terminator 0 distinguishes prefixes.
 static unsigned bit(std::span<const std::uint8_t> k,std::size_t i){auto p=i/9,j=i%9;if(p>=k.size())return 0;return j?((k[p]>>(8-j))&1):1;}
 static const Node* leaf(const Node* n,std::span<const std::uint8_t> k){while(n&&!n->leaf)n=n->child[bit(k,n->bit)].get();return n;}
public:
 bool contains(std::span<const std::uint8_t> k)const{auto n=leaf(root.get(),k);return n&&std::ranges::equal(n->key,k);}
 void insert(std::span<const std::uint8_t> k){
 auto fresh=std::make_unique<Node>();fresh->key.assign(k.begin(),k.end());
 if(!root){root=std::move(fresh);return;}auto n=leaf(root.get(),k);if(std::ranges::equal(n->key,k))return;
 std::size_t i=0;while(bit(k,i)==bit(n->key,i))++i;
 auto p=&root;while(!(*p)->leaf&&(*p)->bit<i)p=&(*p)->child[bit(k,(*p)->bit)];
 auto branch=std::make_unique<Node>();branch->leaf=false;branch->bit=i;auto b=bit(k,i);branch->child[b]=std::move(fresh);branch->child[1-b]=std::move(*p);*p=std::move(branch);}
};
}
