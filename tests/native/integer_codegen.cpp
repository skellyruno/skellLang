#include "../../native/runtime/integer_codegen.h"
#include <iostream>
#include <random>
#include <cstring>
#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#elif defined(__x86_64__)
#include <sys/mman.h>
#endif
using namespace skell::native;
int main(){std::mt19937_64 rng(4502);std::size_t checks=0,original=0,optimized=0;
    for(unsigned i=0;i<128;++i){std::vector<Step> ops;for(unsigned j=0;j<64;++j)ops.push_back({static_cast<Op>(j%11?j%3==0?1:0:2),rng()});auto reduced=synthesize(ops);original+=ops.size();optimized+=reduced.size();
#if defined(_M_X64) || defined(__x86_64__)
#if defined(_WIN32)
        auto code=emit_x64(ops,true);void* mem=VirtualAlloc(nullptr,code.size(),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);if(!mem)return 1;std::memcpy(mem,code.data(),code.size());DWORD old=0;if(!VirtualProtect(mem,code.size(),PAGE_EXECUTE_READ,&old)||!FlushInstructionCache(GetCurrentProcess(),mem,code.size())){VirtualFree(mem,0,MEM_RELEASE);return 2;}
#else
        auto code=emit_x64(ops,false);void* mem=mmap(nullptr,code.size(),PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);if(mem==MAP_FAILED)return 1;std::memcpy(mem,code.data(),code.size());if(mprotect(mem,code.size(),PROT_READ|PROT_EXEC)){munmap(mem,code.size());return 2;}
#endif
        using Fn=U64(*)(U64);Fn f=nullptr;static_assert(sizeof(f)==sizeof(mem),"function pointer representation");std::memcpy(&f,&mem,sizeof(f));
#endif
        for(unsigned j=0;j<256;++j){auto x=rng(),want=interpret(ops,x);if(interpret(reduced,x)!=want)return 3;
#if defined(_M_X64) || defined(__x86_64__)
            if(f(x)!=want)return 4;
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
    try{emit_x64({{static_cast<Op>(99),0}},false);return 5;}catch(const std::invalid_argument&){}
    std::cout<<"PASS "<<checks<<" exact arithmetic cases; "<<original<<" input steps -> "<<optimized<<" synthesized steps\n";
#if defined(_M_X64) || defined(__x86_64__)
    std::cout<<"Executed generated x64 functions with W^X allocation\n";
#else
    std::cout<<"Non-x64: only interpreter parity qualified\n";
#endif
}
