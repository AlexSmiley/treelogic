#pragma once
#include "treelogic.hpp"
#include <map>
namespace treelogic {
class PAQO {
 struct Tile {size_t w,h;std::vector<RGB> palette;Bytes payload;bool raw=false;};
 size_t w,h,side;std::vector<Tile> tiles;std::vector<size_t> refs;
 std::map<Bytes,size_t> intern;
 static unsigned color(RGB p){return (unsigned(p.r)<<16)|(unsigned(p.g)<<8)|p.b;}
 std::map<unsigned,std::vector<size_t>> postings;
public:
 PAQO(size_t width,size_t height,std::span<const RGB> pixels,size_t tile=32):w(width),h(height),side(tile){
 if(!w||!h||!side||w>std::numeric_limits<size_t>::max()/h||pixels.size()!=w*h)throw std::invalid_argument("dimensions");
 for(size_t y=0;y<h;y+=std::min(side,h-y))for(size_t x=0;x<w;x+=std::min(side,w-x)){
 Tile t{std::min(side,w-x),std::min(side,h-y),{}, {},false};Bytes raw;std::map<unsigned,unsigned> ids;bool overflow=false;
 for(size_t j=0;j<t.h;++j)for(size_t i=0;i<t.w;++i){auto p=pixels[(y+j)*w+x+i];raw.insert(raw.end(),{p.r,p.g,p.b});postings[color(p)].push_back((y+j)*w+x+i);if(!overflow){auto [it,newkey]=ids.emplace(color(p),ids.size());if(newkey)t.palette.push_back(p);if(ids.size()>256)overflow=true;else t.payload.push_back(static_cast<uint8_t>(it->second));}}
 if(!overflow&&t.palette.size()==1)t.payload.clear();else if(overflow||t.palette.size()*3+t.payload.size()>=raw.size()){t.raw=true;t.palette.clear();t.payload=raw;}
 Bytes key;for(auto n:{t.w,t.h})for(size_t i=0;i<sizeof(size_t);++i)key.push_back(static_cast<uint8_t>(n>>(8*i)));key.insert(key.end(),raw.begin(),raw.end());
 auto [it,fresh]=intern.emplace(std::move(key),tiles.size());if(fresh)tiles.push_back(std::move(t));refs.push_back(it->second);}
 intern.clear();}
 RGB at(size_t x,size_t y)const{if(x>=w||y>=h)throw std::out_of_range("pixel");auto cols=1+(w-1)/side;auto& t=tiles[refs[(y/side)*cols+x/side]];auto i=(y%side)*t.w+x%side;if(t.raw)return {t.payload[3*i],t.payload[3*i+1],t.payload[3*i+2]};return t.palette[t.payload.empty()?0:t.payload[i]];}
 std::vector<RGB> reconstruct()const{std::vector<RGB> out;out.reserve(w*h);for(size_t y=0;y<h;++y)for(size_t x=0;x<w;++x)out.push_back(at(x,y));return out;}
 std::vector<size_t> find(RGB p)const{auto i=postings.find(color(p));if(i==postings.end())return {};auto out=i->second;std::sort(out.begin(),out.end());return out;}
 size_t unique_tiles()const{return tiles.size();}
 size_t encoded_payload_bytes()const{size_t n=refs.size()*sizeof(size_t);for(auto& t:tiles)n+=t.palette.size()*3+t.payload.size();return n;}
};
}
