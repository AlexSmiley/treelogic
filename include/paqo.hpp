#pragma once
#include "treelogic.hpp"
#include <unordered_map>
namespace treelogic {
class PAQO {
 struct Tile {size_t w,h;std::vector<RGB> palette;Bytes payload;bool raw=false;unsigned bits=8;};
 size_t w,h,side;std::vector<Tile> tiles;std::vector<size_t> refs;
 detail::Postings postings;
 static unsigned color(RGB p){return (unsigned(p.r)<<16)|(unsigned(p.g)<<8)|p.b;}
 static std::uint64_t hash(std::span<const std::uint8_t> b,std::uint64_t seed){std::uint64_t x=seed^0x9e3779b97f4a7c15ULL;for(auto v:b){x^=v;x*=0x100000001b3ULL;}return x^(x>>29);}
 // LSB-first bit packing; layout identical to the original bit-by-bit loops.
 static void put(Bytes& out,size_t i,unsigned bits,unsigned v){auto pos=i*bits;auto byte=pos/8,off=pos%8;out[byte]|=uint8_t(v<<off);if(off+bits>8)out[byte+1]|=uint8_t(v>>(8-off));}
 static unsigned get(const Bytes& in,size_t i,unsigned bits){auto pos=i*bits;auto byte=pos/8,off=pos%8;unsigned v=in[byte];if(off+bits>8)v|=unsigned(in[byte+1])<<8;return (v>>off)&((1u<<bits)-1);}
 static RGB decode(const Tile& t,size_t i){if(t.raw)return {t.payload[3*i],t.payload[3*i+1],t.payload[3*i+2]};if(t.payload.empty())return t.palette[0];return t.palette[get(t.payload,i,t.bits)];}
public:
 PAQO(size_t width,size_t height,std::span<const RGB> pixels,size_t tile=32):w(width),h(height),side(tile){
 if(!w||!h||!side||w>std::numeric_limits<size_t>::max()/h||pixels.size()!=w*h)throw std::invalid_argument("dimensions");
 // Per-tile palette lookup: open-addressed table, reset per tile by generation stamp.
 constexpr unsigned slots=1024;std::array<std::uint32_t,slots> key{},stamp{};std::array<std::uint16_t,slots> slot_id{};std::uint32_t gen=0;
 std::unordered_map<std::uint64_t,std::vector<size_t>> intern;std::vector<Bytes> raws;Bytes raw;Bytes ids;
 for(size_t y=0;y<h;y+=std::min(side,h-y))for(size_t x=0;x<w;x+=std::min(side,w-x)){
 Tile t{std::min(side,w-x),std::min(side,h-y),{},{},false};raw.clear();ids.clear();++gen;bool overflow=false;
 for(size_t j=0;j<t.h;++j){auto row=pixels.subspan((y+j)*w+x,t.w);for(auto p:row){raw.insert(raw.end(),{p.r,p.g,p.b});if(overflow)continue;auto c=color(p);auto s=(c*2654435761u)>>22;
  while(stamp[s]==gen&&key[s]!=c)s=(s+1)&(slots-1);
  if(stamp[s]!=gen){if(t.palette.size()==256){overflow=true;continue;}stamp[s]=gen;key[s]=c;slot_id[s]=uint16_t(t.palette.size());t.palette.push_back(p);}
  ids.push_back(uint8_t(slot_id[s]));}}
 Bytes key_dims;for(auto n:{t.w,t.h})for(size_t i=0;i<sizeof(size_t);++i)key_dims.push_back(static_cast<uint8_t>(n>>(8*i)));
 auto hv=hash(raw,hash(key_dims,0));auto& bucket=intern[hv];size_t found=tiles.size();
 for(auto id:bucket)if(tiles[id].w==t.w&&tiles[id].h==t.h&&raws[id]==raw){found=id;break;}
 if(found!=tiles.size()){refs.push_back(found);continue;}
 if(!overflow&&t.palette.size()==1){}
 else{unsigned bits=1;if(!overflow)while((1u<<bits)<t.palette.size())++bits;auto packed_size=(ids.size()*bits+7)/8;
  if(overflow||t.palette.size()*3+packed_size>=raw.size()){t.raw=true;t.palette.clear();t.payload=raw;}
  else{t.bits=bits;t.payload.assign(packed_size,0);for(size_t i=0;i<ids.size();++i)put(t.payload,i,bits,ids[i]);}}
 bucket.push_back(tiles.size());raws.push_back(raw);refs.push_back(tiles.size());tiles.push_back(std::move(t));}
 postings.build(pixels.size(),[&](size_t i){return color(pixels[i]);});}
 RGB at(size_t x,size_t y)const{if(x>=w||y>=h)throw std::out_of_range("pixel");auto cols=1+(w-1)/side;auto& t=tiles[refs[(y/side)*cols+x/side]];return decode(t,(y%side)*t.w+x%side);}
 std::vector<RGB> reconstruct()const{std::vector<RGB> out(w*h);auto cols=1+(w-1)/side;
  for(size_t r=0;r<refs.size();++r){auto& t=tiles[refs[r]];auto x0=(r%cols)*side,y0=(r/cols)*side;
   for(size_t j=0;j<t.h;++j){auto* dst=out.data()+(y0+j)*w+x0;
    if(t.raw)for(size_t i=0;i<t.w;++i){auto k=3*(j*t.w+i);dst[i]={t.payload[k],t.payload[k+1],t.payload[k+2]};}
    else if(t.payload.empty())std::fill_n(dst,t.w,t.palette[0]);
    else for(size_t i=0;i<t.w;++i)dst[i]=t.palette[get(t.payload,j*t.w+i,t.bits)];}}
  return out;}
 std::vector<size_t> find(RGB p)const{auto c=color(p);auto it=std::lower_bound(postings.keys.begin(),postings.keys.end(),c);if(it==postings.keys.end()||*it!=c)return {};auto r=postings.range(size_t(it-postings.keys.begin()));return {r.begin(),r.end()};}
 size_t unique_tiles()const{return tiles.size();}
 size_t encoded_payload_bytes()const{size_t n=refs.size()*sizeof(size_t);for(auto& t:tiles)n+=t.palette.size()*3+t.payload.size();return n;}
};
}
