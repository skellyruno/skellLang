#include "../../native/runtime/flow_codegen.h"
#include <iostream>
#include <random>
#include <string>
#include <cstring>
#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#elif defined(__x86_64__)
#include <sys/mman.h>
#endif
using namespace skell::native;
int main(){std::mt19937_64 rng(4601);std::size_t checks=0;
    for(unsigned i=0;i<128;++i){const auto a=rng(),b=rng();const auto src=std::string("xor_y\njz 5\nadd ")+std::to_string(a)+"\nmul "+std::to_string(b)+"\nxor_y\nadd_y\n";auto p=parse_flow(src);
#if defined(_M_X64) || defined(__x86_64__)
#if defined(_WIN32)
        auto code=emit_flow_x64(p,true);void* mem=VirtualAlloc(nullptr,code.size(),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);if(!mem)return 1;std::memcpy(mem,code.data(),code.size());DWORD old=0;if(!VirtualProtect(mem,code.size(),PAGE_EXECUTE_READ,&old)||!FlushInstructionCache(GetCurrentProcess(),mem,code.size())){VirtualFree(mem,0,MEM_RELEASE);return 2;}
#else
        auto code=emit_flow_x64(p,false);void* mem=mmap(nullptr,code.size(),PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);if(mem==MAP_FAILED)return 1;std::memcpy(mem,code.data(),code.size());if(mprotect(mem,code.size(),PROT_READ|PROT_EXEC)){munmap(mem,code.size());return 2;}
#endif
        using Fn=U64(*)(U64,U64);Fn f=nullptr;static_assert(sizeof(f)==sizeof(mem),"function pointer representation");std::memcpy(&f,&mem,sizeof(f));
#endif
        for(unsigned j=0;j<256;++j){auto y=rng(),x=j%2?y:rng();auto want=x==y?y:((((x^y)+a)*b)^y)+y;if(interpret_flow(p,x,y)!=want)return 3;
#if defined(_M_X64) || defined(__x86_64__)
            if(f(x,y)!=want)return 4;
#endif
            ++checks;}
#if defined(_M_X64) || defined(__x86_64__)
#if defined(_WIN32)
        VirtualFree(mem,0,MEM_RELEASE);
#else
        munmap(mem,code.size());
#endif
#endif
    }
    for(auto s:{"","add -1","mul 18446744073709551616","jz 0","jz 2","add_y 0","xor 1x","ret","add 1\n\n"}){try{parse_flow(s);return 5;}catch(const std::invalid_argument&){}}
    if(interpret_flow(parse_flow("jz 1"),0,0)!=0)return 6;
    std::cout<<"PASS "<<checks<<" two-input source/branch comparisons with native execution on x64; malformed input rejected\n";
}
