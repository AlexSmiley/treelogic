#pragma once
#include <array>
#include <vector>
#include <cstdint>
#include <cstddef>
#include <span>
#include <stdexcept>
#include <limits>
#include <algorithm>
namespace treelogic {
using Bytes=std::vector<std::uint8_t>;
template<std::size_t N> class Trie {
 struct Node { std::array<std::size_t,N> child{}; bool terminal=false; };
 std::vector<Node> nodes{1};
public:
 std::size_t step(std::size_t p,std::size_t b,bool create){
  if(p>=nodes.size()||b>=N) throw std::out_of_range("branch");
  auto q=nodes[p].child[b];
  if(!q&&create){q=nodes.size();nodes.emplace_back();nodes[p].child[b]=q;}
  return q;
 }
 std::size_t next(std::size_t p,std::size_t b)const{return nodes.at(p).child.at(b);}
 void mark(std::size_t p){nodes.at(p).terminal=true;}
 bool terminal(std::size_t p)const{return nodes.at(p).terminal;}
 std::size_t size()const{return nodes.size();}
};
class BinaryTree {
 Trie<2> tree;
public:
 void insert(std::span<const std::uint8_t> data){std::size_t p=0;for(auto b:data)for(int i=7;i>=0;--i)p=tree.step(p,(b>>i)&1,true);tree.mark(p);}
 bool contains(std::span<const std::uint8_t> data)const{std::size_t p=0;for(auto b:data)for(int i=7;i>=0;--i){p=tree.next(p,(b>>i)&1);if(!p)return false;}return tree.terminal(p);}
 std::vector<Bytes> retrieve_all()const{
 struct Frame{std::size_t p;unsigned branch;};std::vector<Frame> stack{{0,0}};std::vector<Bytes> out;Bytes path;
 while(!stack.empty()){auto depth=stack.size()-1;auto &f=stack.back();
 if(f.branch==0&&depth%8==0&&tree.terminal(f.p))out.push_back(path);
 if(f.branch==2){stack.pop_back();if(depth%8==1)path.pop_back();continue;}
 unsigned b=f.branch++;auto q=tree.next(f.p,b);if(!q)continue;
 if(depth%8==0)path.push_back(0);
 auto mask=static_cast<std::uint8_t>(1u<<(7-depth%8));
 path.back()=static_cast<std::uint8_t>((path.back()&~mask)|(b?mask:0));
 stack.push_back({q,0});}
 return out;}
 std::size_t nodes()const{return tree.size();}
};
struct RGB{std::uint8_t r,g,b;bool operator==(const RGB&)const=default;};
struct Point{std::size_t x,y;bool operator==(const Point&)const=default;};
class PixelTree {
 Trie<8> colors;
 std::vector<std::vector<Point>> positions{1};
 struct Region{std::size_t x,y,w,h;RGB color;std::array<std::size_t,4> child{};};
 std::vector<Region> regions;
 std::size_t width,height;
 static unsigned branch(RGB c,int i){return (((c.r>>i)&1)<<2)|(((c.g>>i)&1)<<1)|((c.b>>i)&1);}
 std::size_t build(std::span<const RGB> pixels,std::size_t x,std::size_t y,std::size_t w,std::size_t h){
 auto id=regions.size();auto c=pixels[y*width+x];regions.push_back({x,y,w,h,c,{}});bool uniform=true;
 for(std::size_t j=y;j<y+h&&uniform;++j)for(std::size_t i=x;i<x+w;++i)if(pixels[j*width+i]!=c){uniform=false;break;}
 if(!uniform){auto a=w/2,b=h/2;std::array<std::size_t,2> ws{a,w-a},hs{b,h-b};
 for(unsigned j=0;j<2;++j)for(unsigned i=0;i<2;++i)if(ws[i]&&hs[j]){auto q=build(pixels,x+(i?a:0),y+(j?b:0),ws[i],hs[j]);regions[id].child[j*2+i]=q;}}
 return id;}
public:
 PixelTree(std::size_t w,std::size_t h,std::span<const RGB> pixels):width(w),height(h){
 if(!w||!h||w>std::numeric_limits<std::size_t>::max()/h||pixels.size()!=w*h)throw std::invalid_argument("image dimensions");
 for(std::size_t y=0;y<h;++y)for(std::size_t x=0;x<w;++x){auto c=pixels[y*w+x];std::size_t p=0;for(int i=7;i>=0;--i)p=colors.step(p,branch(c,i),true);colors.mark(p);if(positions.size()<=p)positions.resize(p+1);positions[p].push_back({x,y});}
 build(pixels,0,0,w,h);}
 std::vector<Point> find(RGB c)const{std::size_t p=0;for(int i=7;i>=0;--i){p=colors.next(p,branch(c,i));if(!p)return {};}return positions.at(p);}
 RGB at(std::size_t x,std::size_t y)const{if(x>=width||y>=height)throw std::out_of_range("pixel");std::size_t p=0;while(true){auto &r=regions[p];if(std::all_of(r.child.begin(),r.child.end(),[](auto q){return q==0;}))return r.color;auto i=(x>=r.x+r.w/2?1:0)+(y>=r.y+r.h/2?2:0);p=r.child[i];}}
 std::vector<RGB> reconstruct()const{std::vector<RGB> out;out.reserve(width*height);for(std::size_t y=0;y<height;++y)for(std::size_t x=0;x<width;++x)out.push_back(at(x,y));return out;}
 std::size_t spatial_nodes()const{return regions.size();}
 std::size_t color_nodes()const{return colors.size();}
};
}
