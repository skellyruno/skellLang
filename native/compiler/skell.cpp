#include "native_build.h"
#include "web_site.h"
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
int main(int argc,char** argv){
    try{
        if(argc<3)throw std::runtime_error("usage: skell web SOURCE.skell OUTPUT_DIRECTORY | skell check SOURCE.skell | skell compile SOURCE.skell OUTPUT.wasm|OUTPUT.ll [--no-opt] | skell build SOURCE.skell OUTPUT --clang ABSOLUTE_PATH [--no-opt]");
        const std::string action=argv[1],path=argv[2];
        if(path.size()<6||path.substr(path.size()-6)!=".skell")throw std::runtime_error("plaintext .skell required");
        const bool check=action=="check"&&argc==3;
        const bool compile=action=="compile"&&(argc==4||(argc==5&&std::string(argv[4])=="--no-opt"));
        const bool build=action=="build"&&(argc==6||(argc==7&&std::string(argv[6])=="--no-opt"))&&std::string(argv[4])=="--clang";
        const bool web=action=="web"&&argc==4;
        if(!check&&!compile&&!build&&!web)throw std::runtime_error("invalid command");
        std::ifstream input(path,std::ios::binary);
        if(!input)throw std::runtime_error("cannot open source");
        std::string source(web?131073:32769,'\0');input.read(&source[0],static_cast<std::streamsize>(source.size()));
        if(input.bad())throw std::runtime_error("source read failed");
        source.resize(static_cast<std::size_t>(input.gcount()));
        if(web){skell::web::build(source,argv[3]);return 0;}
        auto m=skell::parse_module(source);
        if(check){std::cout<<"Valid Rune 2 module\n";return 0;}
        const std::string dest=argv[3];
        if(build){skell::build_application(m,dest,argv[5],argc==6);return 0;}
        const bool wasm=dest.size()>=5&&dest.substr(dest.size()-5)==".wasm";
        const bool llvm=dest.size()>=3&&dest.substr(dest.size()-3)==".ll";
        if(!wasm&&!llvm)throw std::runtime_error("output must be .wasm or .ll");
        skell::Bytes bytes;
        if(wasm)bytes=skell::emit_wasm(m,argc==4);
        else {const auto ir=skell::emit_llvm(m,argc==4);bytes.assign(ir.begin(),ir.end());}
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
