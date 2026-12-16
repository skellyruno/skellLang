// Build with the same optimization and strict floating-point flags as skellc,
// adding native/compiler to the include path. Each sample starts from source.
#include "rune_llvm.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>

int main(int argc,char** argv) try {
    if(argc<2)throw std::runtime_error("supply one or more standalone Rune sources");
    using Clock=std::chrono::steady_clock;
    for(int i=1;i<argc;++i){
        std::ifstream file(argv[i],std::ios::binary);
        if(!file)throw std::runtime_error("cannot open input");
        std::string source{std::istreambuf_iterator<char>(file),{}};
        const auto module=skell::parse_module(source);
        const auto llvm=skell::emit_llvm(module,true,1);
        const auto wasm=skell::emit_wasm(module);
        std::uint64_t hash=14695981039346656037ULL;
        for(unsigned char c:llvm)hash=(hash^c)*1099511628211ULL;
        for(unsigned char c:wasm)hash=(hash^c)*1099511628211ULL;
        std::vector<double> samples;
        constexpr int batch=100;
        for(int sample=0;sample<9;++sample){
            const auto start=Clock::now();
            for(int iteration=0;iteration<batch;++iteration){
                const auto m=skell::parse_module(source);
                if(skell::emit_llvm(m,true,1)!=llvm||skell::emit_wasm(m)!=wasm)
                    throw std::runtime_error("unstable output");
            }
            samples.push_back(std::chrono::duration<double,std::micro>(Clock::now()-start).count()/batch);
        }
        std::sort(samples.begin(),samples.end());
        std::cout<<argv[i]<<" fnv64="<<hash<<" median_us="<<samples[samples.size()/2]<<'\n';
    }
    return 0;
}catch(const std::exception& e){
    std::cerr<<e.what()<<'\n';
    return 1;
}
