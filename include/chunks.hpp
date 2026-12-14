#pragma once
#include "treelogic.hpp"
#include <map>
namespace treelogic {
// Experimental content-defined chunk boundaries; exact byte comparison prevents hash collision data loss.
class ChunkStore {
 std::map<Bytes,size_t> index;std::vector<Bytes> blocks;
public:
 std::vector<size_t> insert(std::span<const uint8_t> data,size_t min=16384,size_t max=262144,unsigned mask=65535){
 if(!min||max<min)throw std::invalid_argument("chunk limits");std::vector<size_t> refs;size_t start=0;uint64_t hash=0;
 for(size_t i=0;i<data.size();++i){hash=(hash<<1)+(uint64_t(data[i])+1)*0x9e3779b97f4a7c15ULL;auto len=i-start+1;if(len>=max||(len>=min&&!(hash&mask))||i+1==data.size()){Bytes b(data.begin()+start,data.begin()+i+1);auto [it,fresh]=index.emplace(b,blocks.size());if(fresh)blocks.push_back(std::move(b));refs.push_back(it->second);start=i+1;hash=0;}}return refs;}
 Bytes restore(std::span<const size_t> refs)const{Bytes out;for(auto i:refs){auto& b=blocks.at(i);out.insert(out.end(),b.begin(),b.end());}return out;}
 size_t unique_blocks()const{return blocks.size();}
};
}
