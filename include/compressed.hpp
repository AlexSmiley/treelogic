#pragma once
#include "treelogic.hpp"
#include <map>
#include <memory>
namespace treelogic {
// Byte-packed edge labels; sparse ordered children. Logical paths remain binary.
class CompressedTree {
 struct Node { Bytes edge; bool terminal=false; std::map<unsigned,std::unique_ptr<Node>> children; };
 Node root;
 static std::size_t common(std::span<const std::uint8_t> a,std::span<const std::uint8_t> b){std::size_t i=0;while(i<a.size()&&i<b.size()&&a[i]==b[i])++i;return i;}
public:
 void insert(std::span<const std::uint8_t> key){
 Node* n=&root;
 while(!key.empty()){
 auto it=n->children.find(key.front());
 if(it==n->children.end()){auto p=std::make_unique<Node>();p->edge.assign(key.begin(),key.end());p->terminal=true;n->children.emplace(key.front(),std::move(p));return;}
 auto* p=it->second.get();auto k=common(key,p->edge);
 if(k<p->edge.size()){
 auto mid=std::make_unique<Node>();mid->edge.assign(p->edge.begin(),p->edge.begin()+k);
 auto old=std::move(it->second);old->edge.erase(old->edge.begin(),old->edge.begin()+k);auto b=old->edge.front();mid->children.emplace(b,std::move(old));it->second=std::move(mid);p=it->second.get();}
 key=key.subspan(k);n=p;
 }n->terminal=true;}
 bool contains(std::span<const std::uint8_t> key)const{
 auto* n=&root;while(!key.empty()){auto it=n->children.find(key.front());if(it==n->children.end())return false;n=it->second.get();auto k=common(key,n->edge);if(k!=n->edge.size())return false;key=key.subspan(k);}return n->terminal;}
};
}
