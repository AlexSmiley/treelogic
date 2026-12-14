#pragma once
#include <array>
#include <vector>
#include <cstdint>
#include <cstddef>
#include <span>
#include <stdexcept>
#include <limits>
#include <algorithm>
#include <bit>
namespace treelogic {
using Bytes=std::vector<std::uint8_t>;

// Dense N-ary trie. Nodes hold 32-bit child indices (4*N bytes) and terminal flags live in a
// separate bit vector, so a binary node costs 8 bytes instead of 24.
template<std::size_t N> class Trie {
 using Index=std::uint32_t;
 std::vector<std::array<Index,N>> child=std::vector<std::array<Index,N>>(1);
 std::vector<bool> term=std::vector<bool>(1);
public:
 std::size_t step(std::size_t p,std::size_t b,bool create){
  if(p>=child.size()||b>=N) throw std::out_of_range("branch");
  return create?extend(static_cast<Index>(p),static_cast<unsigned>(b)):child[p][b];
 }
 // Hot-path insert step; caller guarantees p is a valid node and b<N.
 Index extend(Index p,unsigned b){
  if(auto q=child[p][b])return q;
  if(child.size()>=std::numeric_limits<Index>::max())throw std::length_error("trie node limit");
  auto q=static_cast<Index>(child.size());child.emplace_back();term.push_back(false);child[p][b]=q;return q;
 }
 std::size_t next(std::size_t p,std::size_t b)const{return child.at(p).at(b);}
 Index next_unchecked(Index p,unsigned b)const noexcept{return child[p][b];}
 void mark(std::size_t p){term.at(p)=true;}
 bool terminal(std::size_t p)const{return term.at(p);}
 std::size_t size()const{return child.size();}
};

class BinaryTree {
 Trie<2> tree;
public:
 void insert(std::span<const std::uint8_t> data){std::uint32_t p=0;for(auto b:data)for(int i=7;i>=0;--i)p=tree.extend(p,(b>>i)&1u);tree.mark(p);}
 bool contains(std::span<const std::uint8_t> data)const{std::uint32_t p=0;for(auto b:data)for(int i=7;i>=0;--i){p=tree.next_unchecked(p,(b>>i)&1u);if(!p)return false;}return tree.terminal(p);}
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

namespace detail {
// Groups pixel indices by a 24-bit key with a stable 3-pass LSD radix sort (O(n)).
// Result: sorted unique keys, CSR offsets into `index`, and pixel indices ascending within each key.
struct Postings {
 std::vector<std::uint32_t> keys,offsets,index;
 template<class KeyOf> void build(std::size_t n,KeyOf key_of){
  if(n>std::numeric_limits<std::uint32_t>::max())throw std::length_error("image too large for 32-bit postings");
  std::vector<std::uint32_t> k(n),tmp(n);index.resize(n);
  for(std::size_t i=0;i<n;++i){k[i]=key_of(i);index[i]=static_cast<std::uint32_t>(i);}
  for(unsigned shift=0;shift<24;shift+=8){
   std::array<std::uint32_t,257> count{};for(auto i:index)++count[((k[i]>>shift)&255)+1];
   for(unsigned b=0;b<256;++b)count[b+1]+=count[b];
   for(auto i:index)tmp[count[(k[i]>>shift)&255]++]=i;index.swap(tmp);}
  keys.clear();offsets.clear();
  for(std::uint32_t j=0;j<n;++j){auto key=k[index[j]];if(keys.empty()||keys.back()!=key){keys.push_back(key);offsets.push_back(j);}}
  offsets.push_back(static_cast<std::uint32_t>(n));keys.shrink_to_fit();offsets.shrink_to_fit();}
 std::span<const std::uint32_t> range(std::size_t k)const{return {index.data()+offsets[k],index.data()+offsets[k+1]};}
};
inline std::uint32_t spread3(std::uint8_t v){std::uint32_t r=0;for(unsigned i=0;i<8;++i)r|=((v>>i)&1u)<<(3*i);return r;}
}

class PixelTree {
 // Sparse RGB octree: 8 levels, one branch per bit-plane. Children are contiguous and found by
 // popcount over an 8-bit mask, so each node is 8 bytes and no empty child slots are stored.
 struct OctNode{std::uint32_t first=0;std::uint8_t mask=0;};
 std::vector<OctNode> colors;
 detail::Postings posting;
 // Compact spatial quadtree: bounds are derived while descending; first==0 marks a leaf.
 struct Region{RGB color{};std::uint32_t first=0;};
 std::vector<Region> regions;
 std::size_t real_regions=0;
 std::size_t width,height;
 static std::uint32_t morton(RGB c){static const auto t=[]{std::array<std::uint32_t,256> a{};for(unsigned v=0;v<256;++v)a[v]=detail::spread3(static_cast<std::uint8_t>(v));return a;}();return (t[c.r]<<2)|(t[c.g]<<1)|t[c.b];}
 void build_octree(std::span<const RGB> pixels){
  posting.build(pixels.size(),[&](std::size_t i){return morton(pixels[i]);});
  // Level d holds the unique (3*d)-bit prefixes; build bottom-up, lay out breadth-first.
  std::array<std::vector<std::uint32_t>,9> level;level[8]=posting.keys;
  for(int d=7;d>=0;--d){for(auto c:level[d+1]){auto p=c>>3;if(level[d].empty()||level[d].back()!=p)level[d].push_back(p);}}
  std::array<std::size_t,10> base{};for(int d=0;d<9;++d)base[d+1]=base[d]+level[d].size();
  colors.assign(base[9],{});
  for(int d=0;d<8;++d){std::size_t j=0;for(std::size_t c=0;c<level[d+1].size();++c){auto code=level[d+1][c];while(level[d][j]!=(code>>3))++j;auto& n=colors[base[d]+j];if(!n.mask)n.first=static_cast<std::uint32_t>(base[d+1]+c);n.mask|=static_cast<std::uint8_t>(1u<<(code&7));}}
  for(std::size_t k=0;k<level[8].size();++k)colors[base[8]+k].first=static_cast<std::uint32_t>(k);}
 // Bottom-up quadtree build: O(pixels). Children of a uniform node are discarded right away.
 void build(std::span<const RGB> pixels,std::uint32_t id,std::size_t x,std::size_t y,std::size_t w,std::size_t h){
  if(w==1&&h==1){regions[id].color=pixels[y*width+x];return;}
  auto a=w/2,b=h/2;std::array<std::size_t,2> ws{a,w-a},hs{b,h-b};
  auto first=regions.size();if(first+4>std::numeric_limits<std::uint32_t>::max())throw std::length_error("quadtree node limit");regions.resize(first+4);
  bool leaves=true,same=true,seen=false;RGB c{};
  for(unsigned j=0;j<2;++j)for(unsigned i=0;i<2;++i)if(ws[i]&&hs[j]){auto q=static_cast<std::uint32_t>(first+j*2+i);build(pixels,q,x+(i?a:0),y+(j?b:0),ws[i],hs[j]);
   const auto& r=regions[q];if(r.first)leaves=false;else if(!seen){c=r.color;seen=true;}else if(r.color!=c)same=false;}
  if(leaves&&same){regions.resize(first);regions[id]={c,0};}
  else regions[id]={pixels[y*width+x],static_cast<std::uint32_t>(first)};}
 void paint(std::vector<RGB>& out,std::uint32_t id,std::size_t x,std::size_t y,std::size_t w,std::size_t h)const{
  const auto& r=regions[id];if(!r.first){for(std::size_t j=y;j<y+h;++j)std::fill_n(out.begin()+static_cast<std::ptrdiff_t>(j*width+x),w,r.color);return;}
  auto a=w/2,b=h/2;std::array<std::size_t,2> ws{a,w-a},hs{b,h-b};
  for(unsigned j=0;j<2;++j)for(unsigned i=0;i<2;++i)if(ws[i]&&hs[j])paint(out,r.first+j*2+i,x+(i?a:0),y+(j?b:0),ws[i],hs[j]);}
 std::size_t count_regions(std::uint32_t id,std::size_t w,std::size_t h)const{
  const auto& r=regions[id];if(!r.first)return 1;auto a=w/2,b=h/2;std::array<std::size_t,2> ws{a,w-a},hs{b,h-b};std::size_t n=1;
  for(unsigned j=0;j<2;++j)for(unsigned i=0;i<2;++i)if(ws[i]&&hs[j])n+=count_regions(r.first+j*2+i,ws[i],hs[j]);return n;}
public:
 PixelTree(std::size_t w,std::size_t h,std::span<const RGB> pixels):width(w),height(h){
 if(!w||!h||w>std::numeric_limits<std::size_t>::max()/h||pixels.size()!=w*h)throw std::invalid_argument("image dimensions");
 build_octree(pixels);
 regions.resize(1);build(pixels,0,0,0,w,h);regions.shrink_to_fit();real_regions=count_regions(0,w,h);}
 std::vector<Point> find(RGB c)const{
  auto code=morton(c);std::uint32_t n=0;
  for(int d=7;d>=0;--d){auto b=(code>>(3*d))&7u;auto m=colors[n].mask;if(!((m>>b)&1u))return {};n=colors[n].first+static_cast<std::uint32_t>(std::popcount(static_cast<unsigned>(m&((1u<<b)-1))));}
  std::vector<Point> out;auto r=posting.range(colors[n].first);out.reserve(r.size());
  // Indices ascend, so the row only moves forward: no division per point.
  std::size_t y=0,row=0;for(std::size_t i:r){while(i>=row+width){row+=width;++y;}out.push_back({i-row,y});}return out;}
 RGB at(std::size_t x,std::size_t y)const{if(x>=width||y>=height)throw std::out_of_range("pixel");
  std::uint32_t n=0;std::size_t rx=0,ry=0,rw=width,rh=height;
  // Branchless descent: the right/bottom half is (w-w/2) = w/2 + (w&1) wide.
  while(auto f=regions[n].first){auto a=rw/2,b=rh/2;std::size_t i=x>=rx+a,j=y>=ry+b;rx+=a*i;ry+=b*j;rw=a+((rw&1)&i);rh=b+((rh&1)&j);n=f+static_cast<std::uint32_t>(j*2+i);}
  return regions[n].color;}
 std::vector<RGB> reconstruct()const{std::vector<RGB> out(width*height);paint(out,0,0,0,width,height);return out;}
 std::size_t spatial_nodes()const{return real_regions;}
 std::size_t color_nodes()const{return colors.size();}
};
}
