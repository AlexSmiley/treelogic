#pragma once
#include "treelogic.hpp"
#include <fstream>
namespace treelogic {
inline void write_archive(const BinaryTree& tree,std::ostream& out){
 out.write("TLB1",4);auto put=[&](std::uint64_t n){for(unsigned i=0;i<8;++i)out.put(static_cast<char>(n>>(8*i)));};auto keys=tree.retrieve_all();put(keys.size());for(auto& k:keys){put(k.size());if(!k.empty())out.write(reinterpret_cast<const char*>(k.data()),k.size());}if(!out)throw std::runtime_error("archive write");}
inline BinaryTree read_archive(std::istream& in,std::size_t limit=16*1024*1024){
 char magic[4];if(!in.read(magic,4)||std::string_view(magic,4)!="TLB1")throw std::runtime_error("archive magic");
 auto get=[&](){std::uint64_t n=0;for(unsigned i=0;i<8;++i){int c=in.get();if(c==EOF)throw std::runtime_error("truncated archive");n|=std::uint64_t(c)<<(8*i);}return n;};
 auto count=get();if(count>limit/8)throw std::runtime_error("record limit");BinaryTree t;for(std::uint64_t i=0;i<count;++i){auto n=get();if(n>limit)throw std::runtime_error("size limit");limit-=n;Bytes b(static_cast<std::size_t>(n));if(n&&!in.read(reinterpret_cast<char*>(b.data()),b.size()))throw std::runtime_error("truncated data");t.insert(b);}if(in.peek()!=EOF)throw std::runtime_error("trailing data");return t;}
}
