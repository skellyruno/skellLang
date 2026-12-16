#include "rune_llvm.h"
#include <cstdio>
int main(){
    const auto m=skell::parse_module("skelly rune 2\nskell recipe a with x as number yields number\nskell return x * 2\nskell end\nskell recipe b with x as number yields number\nskell return a(x)+1\nskell end\nreveal b\nawaken\n");
    const auto single=skell::emit_llvm(m,true,1),parallel=skell::emit_llvm(m,true,4);
    if(single!=parallel||single.find("@skell_batch_b")==std::string::npos)return 1;
    const auto unsafe=skell::parse_module("skelly rune 2\nskell recipe a with x as number yields number\nskell return x / 2\nskell end\nreveal a\nawaken\n");
    if(skell::emit_llvm(unsafe).find("@skell_batch_a")!=std::string::npos)return 2;
    skell::LLVMCache cache;
    if(skell::emit_llvm(m,true,1,&cache)!=single||cache.hits!=0||cache.misses!=2)return 3;
    if(skell::emit_llvm(m,true,4,&cache)!=single||cache.hits!=2||cache.misses!=0)return 4;
    const auto changed=skell::parse_module("skelly rune 2\nskell recipe a with x as number yields number\nskell return x * 3\nskell end\nskell recipe b with x as number yields number\nskell return a(x)+1\nskell end\nreveal b\nawaken\n");
    if(skell::emit_llvm(changed,true,4,&cache)!=skell::emit_llvm(changed,true,1)||cache.hits!=1||cache.misses!=1)return 5;
    const auto variants=skell::emit_llvm(m,true,1,nullptr,true);
    if(variants.find("_avx2")!=std::string::npos)return 6; // no uniform signature for one input
    if(skell::emit_llvm(m,false,1,&cache)!=skell::emit_llvm(m,false,1)||cache.hits!=0)return 7;
    const auto pair=skell::parse_module("skelly rune 2\nskell recipe sum with x as number, y as number yields number\nskell return x+y\nskell end\nreveal sum\nawaken\n");
    const auto base=skell::emit_llvm(pair,true,4,&cache);
    if(cache.module_ir!=base||base.find("_avx2")!=std::string::npos)return 8;
    const auto wide=skell::emit_llvm(pair,true,4,&cache,true);
    if(wide.find("_avx2")==std::string::npos||wide!=skell::emit_llvm(pair,true,1,nullptr,true))return 9;
    if(skell::emit_llvm(pair,true,4,&cache)!=base)return 10;
    // Two valid parsed expression trees with identical synthetic source
    // spelling must not reuse the same checked body.
    auto synthetic=skell::parse_module("skelly rune 2\nskell recipe size with x as number yields number\nskell let a as numbers = [x, x+1]\nskell let b as numbers = take x from a\nskell return length b\nskell end\nreveal size\nawaken\n");
    if(skell::emit_llvm(synthetic,true,4,&cache)!=skell::emit_llvm(synthetic,true,1))return 11;
    if(skell::emit_llvm(synthetic,true,4,&cache)!=skell::emit_llvm(synthetic,true,1)||cache.misses!=0)return 12;
    const auto proof=skell::proven_functions(pair,skell::reachable(pair,pair.exports,true),true);
    if(!proof.at(0)||base.find("@skell_try_sum(")==std::string::npos)return 13;
    if(skell::emit_llvm(unsafe).find("@skell_try_a(")!=std::string::npos)return 14;
    const auto dead=skell::parse_module("skelly rune 2\nskell recipe a with x as number yields number\nskell let lost = x*x\nskell return x\nskell end\nskell recipe b with x as number yields number\nskell return a(x)+1\nskell end\nreveal b\nawaken\n");
    if(single.find("%value = call double @skell_proven_b(")==std::string::npos)return 15;
    (void)skell::emit_llvm(m,true,1,&cache);
    const auto updated=skell::emit_llvm(dead,true,4,&cache);
    if(cache.hits!=1||updated!=skell::emit_llvm(dead,true,1)||
       updated.find("%value = call double @skell_proven_b(")!=std::string::npos)return 16;
    if(skell::emit_llvm(m,true,4,&cache)!=single||cache.hits!=1)return 17;
    // Change only the fold's step, preserving the caller's spelling.
    const std::string head="skelly rune 2\nskell recipe step with state as number, i as number, rate as number yields number\n";
    const std::string tail="\nskell end\nskell recipe walk with count as number, initial as number, rate as number yields number\nskell return fold step over count from initial with rate\nskell end\nreveal walk\nawaken\n";
    const auto fold=skell::parse_module(head+"skell return state+rate"+tail);
    const auto badfold=skell::parse_module(head+"skell let dead = rate*rate\nskell return state+rate"+tail);
    const auto fold_ir=skell::emit_llvm(fold,true,1,&cache);
    if(fold_ir.find("call double @skell_proven_step(")==std::string::npos||
       fold_ir.find("phi i64")==std::string::npos||fold_ir!=skell::emit_llvm(fold,true,4))return 18;
    const auto bad_ir=skell::emit_llvm(badfold,true,4,&cache);
    if(bad_ir!=skell::emit_llvm(badfold,true,1)||cache.misses!=2||
       bad_ir.find("call double @skell_proven_step(")!=std::string::npos)return 19;
    if(skell::emit_llvm(fold,true,4,&cache)!=fold_ir)return 20;
    std::puts("PASS: deterministic parallel and incremental native emission, synthetic collection cache keys, shared binding and fold proof");
}
