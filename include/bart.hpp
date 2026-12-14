#pragma once
#include "treelogic.hpp"
#include <memory>
#include <variant>
namespace treelogic {
class BART {
 struct Node;
 using P=std::unique_ptr<Node>;
 template<size_t N> struct Small {std::array<unsigned char,N> keys{};std::array<P,N> ptr{};size_t count=0;};
 struct Dense {std::array<P,256> ptr{};};
 struct Node {Bytes edge;bool terminal=false;std::variant<std::unique_ptr<Small<4>>,std::unique_ptr<Small<16>>,std::unique_ptr<Small<64>>,std::unique_ptr<Dense>> children; }; // children allocated lazily: leaves carry no child block
 Node root;
 static P* slot(Node& n,unsigned char b,bool create){
 return std::visit([&](auto& holder)->P*{using H=typename std::decay_t<decltype(holder)>::element_type;if(!holder){if(!create)return nullptr;holder=std::make_unique<H>();}auto& a=*holder;if constexpr(requires{a.count;}){for(size_t i=0;i<a.count;++i)if(a.keys[i]==b)return &a.ptr[i];if(create&&a.count<a.keys.size()){auto i=a.count++;a.keys[i]=b;return &a.ptr[i];}return nullptr;}else return &a.ptr[b];},n.children);}
 template<class A,class B>static void transfer(A& a,B& b){for(size_t i=0;i<a.count;++i){if constexpr(requires{b.count;}){b.keys[i]=a.keys[i];b.ptr[i]=std::move(a.ptr[i]);++b.count;}else b.ptr[a.keys[i]]=std::move(a.ptr[i]);}}
 static P& ensure(Node& n,unsigned char b){if(auto p=slot(n,b,true))return *p;
 if(auto a=std::get_if<std::unique_ptr<Small<4>>>(&n.children)){auto v=std::make_unique<Small<16>>();transfer(**a,*v);n.children=std::move(v);}
 else if(auto a=std::get_if<std::unique_ptr<Small<16>>>(&n.children)){auto v=std::make_unique<Small<64>>();transfer(**a,*v);n.children=std::move(v);}
 else {auto v=std::make_unique<Dense>();transfer(*std::get<std::unique_ptr<Small<64>>>(n.children),*v);n.children=std::move(v);}return *slot(n,b,true);}
 static const Node* next(const Node& n,unsigned char b){return std::visit([&](const auto& holder)->const Node*{if(!holder)return nullptr;const auto& a=*holder;if constexpr(requires{a.count;}){for(size_t i=0;i<a.count;++i)if(a.keys[i]==b)return a.ptr[i].get();return nullptr;}else return a.ptr[b].get();},n.children);}
public:
 void insert(std::span<const uint8_t> k){Node* n=&root;while(!k.empty()){auto& p=ensure(*n,k.front());if(!p){p=std::make_unique<Node>();p->edge.assign(k.begin(),k.end());p->terminal=true;return;}size_t i=0;while(i<k.size()&&i<p->edge.size()&&k[i]==p->edge[i])++i;if(i<p->edge.size()){auto m=std::make_unique<Node>();m->edge.assign(p->edge.begin(),p->edge.begin()+i);auto old=std::move(p);old->edge.erase(old->edge.begin(),old->edge.begin()+i);auto b=old->edge.front();ensure(*m,b)=std::move(old);p=std::move(m);}n=p.get();k=k.subspan(i);}n->terminal=true;}
 bool contains(std::span<const uint8_t> k)const{auto n=&root;while(!k.empty()){n=next(*n,k.front());if(!n||k.size()<n->edge.size()||!std::equal(n->edge.begin(),n->edge.end(),k.begin()))return false;k=k.subspan(n->edge.size());}return n->terminal;}
};
}
