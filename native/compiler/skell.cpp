#include "native_build.h"
#include "web_site.h"
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
namespace {
std::string read_source(const std::string& path,std::size_t limit){
    if(path.size()<6||path.substr(path.size()-6)!=".skell")
        throw std::runtime_error("plaintext .skell required");
    std::ifstream input(path,std::ios::binary);
    if(!input)throw std::runtime_error("cannot open source");
    std::string source(limit+1,'\0');
    input.read(source.data(),static_cast<std::streamsize>(source.size()));
    if(input.bad())throw std::runtime_error("source read failed");
    source.resize(static_cast<std::size_t>(input.gcount()));
    if(source.size()>limit)throw std::runtime_error("source exceeds byte budget");
    return source;
}
skell::Module link_sources(const std::string& root,int count,char** paths){
    skell::Module result;
    std::size_t remaining=32768-root.size();
    for(int i=0;i<count;i+=2){
        try{
            auto source=read_source(paths[i+1],remaining);
            remaining-=source.size();
            auto previous=result.exports;
            result=skell::parse_module(source,std::move(result));
            result.exports.insert(result.exports.end(),previous.begin(),previous.end());
        }catch(const std::runtime_error& e){
            throw std::runtime_error("dependency "+std::to_string(i/2+1)+": "+e.what());
        }
    }
    return skell::parse_module(root,std::move(result));
}
}
int main(int argc,char** argv){
    try{
        if(argc<3)throw std::runtime_error("usage: skell web SOURCE.skell OUTPUT_DIRECTORY [--wasm MODULE.skell] | skell check SOURCE.skell | skell compile SOURCE.skell OUTPUT.wasm|OUTPUT.ll [--no-opt|--x86-variants] | skell build SOURCE.skell OUTPUT --clang ABSOLUTE_PATH [--no-opt] (append --module LIB.skell in dependency order)");
        const std::string action=argv[1],path=argv[2];
        const int end=argc;
        while(argc>=5&&std::string(argv[argc-2])=="--module")argc-=2;
        const int extra=end-argc;
        if(extra>16)throw std::runtime_error("at most eight dependency modules");
        const bool check=action=="check"&&argc==3;
        const bool variants=action=="compile"&&argc==5&&std::string(argv[4])=="--x86-variants";
        const bool compile=action=="compile"&&(argc==4||(argc==5&&(std::string(argv[4])=="--no-opt"||variants)));
        const bool build=action=="build"&&(argc==6||(argc==7&&std::string(argv[6])=="--no-opt"))&&std::string(argv[4])=="--clang";
        const bool web=action=="web"&&(argc==4||(argc==6&&std::string(argv[4])=="--wasm"));
        if(!check&&!compile&&!build&&!web)throw std::runtime_error("invalid command");
        if(web&&argc==4&&extra)throw std::runtime_error("web dependencies require --wasm");
        const auto source=read_source(path,web?131072:32768);
        if(web){
            if(argc==4)skell::web::build(source,argv[3]);
            else{
                const auto module=link_sources(read_source(argv[5],32768),extra,argv+argc);
                skell::web::build(source,argv[3],&module);
            }
            return 0;
        }
        auto m=link_sources(source,extra,argv+argc);
        if(check){std::cout<<"Valid Rune 2 module\n";return 0;}
        const std::string dest=argv[3];
        if(build){skell::build_application(m,dest,argv[5],argc==6);return 0;}
        const bool wasm=dest.size()>=5&&dest.substr(dest.size()-5)==".wasm";
        const bool llvm=dest.size()>=3&&dest.substr(dest.size()-3)==".ll";
        if(!wasm&&!llvm)throw std::runtime_error("output must be .wasm or .ll");
        if(variants&&!llvm)throw std::runtime_error("x86 variants require LLVM output");
        skell::Bytes bytes;
        if(wasm)bytes=skell::emit_wasm(m,argc==4);
        else {const auto ir=skell::emit_llvm(m,argc==4||variants,0,nullptr,variants);bytes.assign(ir.begin(),ir.end());}
        // C11 exclusive create: never replace an existing artifact.
        std::FILE* file=nullptr;
#ifdef _MSC_VER
        if(fopen_s(&file,dest.c_str(),"wbx")!=0)file=nullptr;
#else
        file=std::fopen(dest.c_str(),"wbx");
#endif
        if(!file)throw std::runtime_error("cannot exclusively create output");
        const auto written=std::fwrite(bytes.data(),1,bytes.size(),file);
        const int closed=std::fclose(file);
        if(written!=bytes.size()||closed!=0)throw std::runtime_error("output write failed");
        return 0;
    }catch(const std::exception& e){std::cerr<<"SkellLang: "<<e.what()<<'\n';return 1;}
}
