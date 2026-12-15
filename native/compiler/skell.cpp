#include "native_build.h"
#include "web_site.h"
#include "rune_batch.h"
#include "native_bindings.h"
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
const char* type_name(skell::Kind k){
    return k==skell::Kind::number?"number":k==skell::Kind::u64?"u64":k==skell::Kind::u128?"u128":"truth";
}
std::string signature(const skell::Function& f){
    std::string result=f.name;
    for(const auto& input:f.inputs)result+=" "+std::string(type_name(input.type));
    return result+" -> "+type_name(f.result);
}
struct Package {
    std::vector<std::string> paths,contracts;
};
Package package(const std::filesystem::path& manifest){
    const auto text=read_source(manifest.string(),4096);
    std::istringstream lines(text);
    std::string row;
    Package result;
    bool header=false,ended=false;
    while(std::getline(lines,row)){
        const auto s=skell::trim(row);
        if(s.empty()||s.front()=='#')continue;
        if(!header&&s=="skelly package 1"){header=true;continue;}
        if(!header||ended)throw std::runtime_error("invalid package boundary");
        if(s=="awaken"){ended=true;continue;}
        if(skell::prefix(s,"require ")&&result.contracts.size()<32){
            result.contracts.emplace_back(s.substr(8));
            continue;
        }
        if(!skell::prefix(s,"module ")||result.paths.size()>=8)
            throw std::runtime_error("invalid package statement");
        const auto key=s.substr(7);
        if(!skell::valid_name(key)||!skell::web::slug(key))
            throw std::runtime_error("invalid package module name");
        const auto path=manifest.parent_path()/(std::string(key)+".skell");
        if(!std::filesystem::is_regular_file(std::filesystem::symlink_status(path)))
            throw std::runtime_error("package requires a regular local module");
        result.paths.push_back(path.string());
    }
    if(!ended||result.paths.empty())throw std::runtime_error("incomplete package");
    return result;
}
skell::Module link_sources(const std::string& root,int count,char** paths){
    Package deps;
    if(count==2&&std::string(paths[0])=="--package")deps=package(paths[1]);
    else for(int i=0;i<count;i+=2){
        if(std::string(paths[i])!="--module")throw std::runtime_error("use one package or ordered modules");
        deps.paths.emplace_back(paths[i+1]);
    }
    skell::Module result;
    std::size_t remaining=32768-root.size(),index=0;
    for(const auto& path:deps.paths){
        ++index;
        try{
            auto source=read_source(path,remaining);
            remaining-=source.size();
            auto previous=result.exports;
            const auto first=result.functions.size();
            result=skell::parse_module(source,std::move(result));
            for(auto i=first;i<result.functions.size();++i)result.functions[i].unit=index;
            result.exports.insert(result.exports.end(),previous.begin(),previous.end());
        }catch(const std::runtime_error& e){
            throw std::runtime_error("dependency "+std::to_string(index)+": "+e.what());
        }
    }
    for(const auto& contract:deps.contracts){
        bool matched=false;
        for(auto i:result.exports)if(signature(result.functions[i])==contract)matched=true;
        if(!matched)throw std::runtime_error("unsatisfied package interface");
    }
    return skell::parse_module(root,std::move(result));
}
// Verified identifiers and fixed type names are ASCII JSON-safe.
void inspect(const skell::Module& m){
    std::vector<skell::WasmFrame> frames(m.functions.size());
    std::cout<<"{\"version\":1,\"recipes\":[";
    for(std::size_t i=0;i<m.functions.size();++i){
        const auto& f=m.functions[i];
        if(i)std::cout<<',';
        const bool visible=std::find(m.exports.begin(),m.exports.end(),i)!=m.exports.end();
        std::cout<<"{\"signature\":\""<<signature(f)<<"\",\"line\":"<<f.line<<",\"unit\":"<<f.unit
                 <<",\"exported\":"<<(visible?"true":"false")<<",\"cost\":"<<f.cost
                 <<",\"slots\":"<<f.locals.size()<<",\"calls\":[";
        std::set<std::string> calls;
        const auto visit=[&](const skell::Expression& e){
            for(const auto& n:e.nodes)if(n.op==skell::ExprOp::call||n.op==skell::ExprOp::fold||n.op==skell::ExprOp::heap_scan)calls.emplace(skell::token(e,n));
        };
        for(const auto& local:f.locals)visit(local.expr);
        visit(f.returns);
        bool first=true;
        for(const auto& name:calls){
            if(!first)std::cout<<',';
            first=false;
            std::cout<<'"'<<name<<'"';
        }
        const skell::RangeProof proof(f);
        const auto symbolic=skell::symbolic_report(f);
        bool supported=!skell::has_exact_words(f,skell::Kind::u128)&&f.returns.nodes.back().op!=skell::ExprOp::foreign;
        for(const auto& l:f.locals){
            const auto op=l.expr.nodes.back().op;
            if(op==skell::ExprOp::heap_text_alloc||
               op==skell::ExprOp::heap_scan)supported=false;
        }
        std::cout<<"],\"proof\":{\"induction_variables\":"<<proof.inductions
                 <<",\"closed_form_loops\":"<<proof.collapsed.size()
                 <<",\"paired_native_sweeps\":"<<proof.paired.size()
                 <<",\"symbolic_expressions\":"<<symbolic.expressions
                 <<",\"symbolic_nodes_removed\":"<<symbolic.nodes_removed
                 <<",\"symbolic_loops\":"<<symbolic.loops
                 <<",\"symbolic_affine_loops\":"<<symbolic.affine
                 <<",\"symbolic_polynomial_sums\":"<<symbolic.sums
                 <<",\"symbolic_verified_candidates\":"<<symbolic.candidates
                 <<",\"symbolic_learned_expression_wins\":"<<symbolic.learned
                 <<",\"bounds_proven\":"<<proof.bounds.size()
                 <<",\"bounds_retained\":"<<(proof.guards-proof.bounds.size())
                 <<",\"finite_proven\":"<<proof.finite.size()
                 <<",\"native_stack_buffers\":"<<proof.stack_cells.size()
                 <<",\"native_bounded_variant\":"<<(proof.bounded_kernel(f)?"true":"false")
                 <<",\"wasm_local_reuse_bytes\":";
        try{
            frames[i]=skell::plan_frame(m,f,frames,true);
            if(supported)std::cout<<frames[i].reused;else std::cout<<"null";
        }catch(const std::runtime_error&){std::cout<<"null";}
        std::cout<<"}}";
    }
    std::cout<<"]}\n";
}
}
int main(int argc,char** argv){
    try{
        if(argc<3)throw std::runtime_error("usage: skell web SOURCE.skell OUTPUT_DIRECTORY [--wasm MODULE.skell] | skell check|inspect SOURCE.skell | skell bindings SOURCE.skell OUTPUT.h|OUTPUT.rs|OUTPUT.py | skell compile SOURCE.skell OUTPUT.wasm|OUTPUT.ll|OUTPUT.mjs [--no-opt|--debug|--x86-variants] | skell build SOURCE.skell OUTPUT --clang ABSOLUTE_PATH [--no-opt] (append --module LIB.skell in dependency order or --package MANIFEST.skell)");
        const std::string action=argv[1],path=argv[2];
        const int end=argc;
        while(argc>=5&&(std::string(argv[argc-2])=="--module"||std::string(argv[argc-2])=="--package"))argc-=2;
        const int extra=end-argc;
        const int dependency_start=argc;
        std::shared_ptr<const skell::AwakenProfile> profile;
        if(argc>=5&&std::string(argv[argc-2])=="--awaken-profile"){
            if(action!="compile"&&action!="inspect")throw std::runtime_error("Awaken profile requires compile or inspect");
            std::ifstream model(argv[argc-1],std::ios::binary);
            if(!model)throw std::runtime_error("cannot open Awaken profile");
            std::string data(8193,'\0');model.read(data.data(),static_cast<std::streamsize>(data.size()));
            if(model.bad()||model.gcount()>8192)throw std::runtime_error("Awaken profile byte budget");
            data.resize(static_cast<std::size_t>(model.gcount()));std::istringstream input(data);
            profile=std::make_shared<const skell::AwakenProfile>(skell::AwakenProfile::read(input));argc-=2;
        }
        if(extra>16)throw std::runtime_error("at most eight dependency modules");
        const bool check=(action=="check"||action=="inspect")&&argc==3;
        const bool debug=action=="compile"&&argc==5&&std::string(argv[4])=="--debug";
        const bool variants=action=="compile"&&argc==5&&std::string(argv[4])=="--x86-variants";
        const bool compile=action=="compile"&&(argc==4||(argc==5&&(std::string(argv[4])=="--no-opt"||debug||variants)));
        const bool build=action=="build"&&(argc==6||(argc==7&&std::string(argv[6])=="--no-opt"))&&std::string(argv[4])=="--clang";
        const bool web=action=="web"&&(argc==4||(argc==6&&std::string(argv[4])=="--wasm"));
        const bool bindings=action=="bindings"&&argc==4;
        if(!check&&!compile&&!build&&!web&&!bindings)throw std::runtime_error("invalid command");
        if(web&&argc==4&&extra)throw std::runtime_error("web dependencies require --wasm");
        const auto source=read_source(path,web?131072:32768);
        if(web){
            if(argc==4)skell::web::build(source,argv[3]);
            else{
                const auto module=link_sources(read_source(argv[5],32768),extra,argv+dependency_start);
                skell::web::build(source,argv[3],&module);
            }
            return 0;
        }
        auto m=link_sources(source,extra,argv+dependency_start);
        if(profile)for(auto& f:m.functions)f.awaken_profile=profile;
        if(action=="inspect"){inspect(m);return 0;}
        if(check){std::cout<<"Valid Rune 2 module\n";return 0;}
        const std::string dest=argv[3];
        if(build){skell::build_application(m,dest,argv[5],argc==6);return 0;}
        const bool wasm=dest.size()>=5&&dest.substr(dest.size()-5)==".wasm";
        const bool llvm=dest.size()>=3&&dest.substr(dest.size()-3)==".ll";
        const bool batch=dest.size()>=4&&dest.substr(dest.size()-4)==".mjs";
        if(!bindings&&!wasm&&!llvm&&!batch)throw std::runtime_error("output must be .wasm, .ll or .mjs");
        if(batch&&(argc!=4||profile))throw std::runtime_error("batch module does not accept lowering flags or learned profile");
        if(profile&&(debug||variants||argc!=4))throw std::runtime_error("learned profile requires ordinary optimized compile");
        if(debug&&!wasm)throw std::runtime_error("debug names require WASM output");
        if(variants&&!llvm)throw std::runtime_error("x86 variants require LLVM output");
        skell::Bytes bytes;
        if(bindings){
            const auto ext=std::filesystem::path(dest).extension().string();
            const auto code=skell::native_bindings(m,ext.empty()?std::string{}:ext.substr(1));
            bytes.assign(code.begin(),code.end());
        }else if(batch){
            const auto js=skell::emit_batch_module(m);
            bytes.assign(js.begin(),js.end());
        }else if(wasm)bytes=skell::emit_wasm_exports(m,m.exports,argc==4,debug);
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
