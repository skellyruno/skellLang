#include "../runtime/app_codegen.h"
#include "../runtime/skx.h"
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
using namespace skell::native;
static std::uint32_t number(const char* s){std::uint32_t v=0;auto end=s+std::strlen(s);auto r=std::from_chars(s,end,v);if(r.ec!=std::errc{}||r.ptr!=end||s==end)throw std::invalid_argument("unsigned 32-bit input required");return v;}
int main(int argc,char** argv){try{
    if(argc!=5){std::cerr<<"usage: skell-skx source.flow x y output.skx\n";return 2;}
    std::ifstream in(argv[1],std::ios::binary);if(!in)throw std::runtime_error("cannot open source");std::string src(16385,'\0');in.read(src.data(),static_cast<std::streamsize>(src.size()));src.resize(static_cast<std::size_t>(in.gcount()));if(in.bad()||src.size()>16384)throw std::runtime_error("source read failed or exceeds limit");
    const auto p=parse_flow(src);const auto x=number(argv[2]),y=number(argv[3]);const auto code=emit_app_i386(p,x,y);
    using namespace skell::skx;const auto size=static_cast<U>(code.size());std::vector<unsigned char> file(header+size);auto* b=file.data();
    write(b,magic);write(b+4,version);write(b+8,arch);write(b+12,abi);write(b+16,size);write(b+20,0);write(b+24,interpret_app(p,x,y));write(b+28,checksum(code.data(),size));
    for(U i=0;i<size;++i){b[header+i]=code[i];}Image image;if(!inspect(b,static_cast<U>(file.size()),image))throw std::runtime_error("emitted image failed validation");
    std::ifstream existing(argv[4],std::ios::binary);if(existing.good())throw std::runtime_error("output already exists");
    std::ofstream out(argv[4],std::ios::binary);out.write(reinterpret_cast<const char*>(b),static_cast<std::streamsize>(file.size()));out.close();if(!out)throw std::runtime_error("output failed");return 0;
}catch(const std::exception& e){std::cerr<<"skell-skx: "<<e.what()<<'\n';return 1;}}
