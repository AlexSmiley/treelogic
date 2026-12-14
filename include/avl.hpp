#pragma once
#include "treelogic.hpp"
#include <memory>
namespace treelogic {
class AVL {
 struct Node{Bytes key;int h=1;std::unique_ptr<Node> l,r;explicit Node(const Bytes& k):key(k){}};
 using P=std::unique_ptr<Node>;P root;
 static int h(const P& n){return n?n->h:0;}
 static void fix(P& n){n->h=1+std::max(h(n->l),h(n->r));}
 static P left(P n){auto r=std::move(n->r);n->r=std::move(r->l);fix(n);r->l=std::move(n);fix(r);return r;}
 static P right(P n){auto l=std::move(n->l);n->l=std::move(l->r);fix(n);l->r=std::move(n);fix(l);return l;}
 static P add(P n,const Bytes& k){if(!n)return std::make_unique<Node>(k);if(k<n->key)n->l=add(std::move(n->l),k);else if(n->key<k)n->r=add(std::move(n->r),k);else return n;fix(n);
 if(h(n->l)-h(n->r)>1){if(h(n->l->r)>h(n->l->l))n->l=left(std::move(n->l));return right(std::move(n));}
 if(h(n->r)-h(n->l)>1){if(h(n->r->l)>h(n->r->r))n->r=right(std::move(n->r));return left(std::move(n));}return n;}
public:void insert(const Bytes& k){root=add(std::move(root),k);}bool contains(const Bytes& k)const{auto n=root.get();while(n){if(k==n->key)return true;n=k<n->key?n->l.get():n->r.get();}return false;}
};
}
