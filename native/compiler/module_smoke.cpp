#include "rune_wasm.h"
#include <cstdio>
int main(){
    const char* source="skelly rune 2\nskell recipe a with x as number yields number\nskell return x*2\nskell end\nskell recipe b with y as number, flag as truth yields number\nskell return when flag then a(y) otherwise y\nskell end\nreveal b\nawaken\n";
    const auto m=skell::parse_module(source);
    if(m.functions.size()!=2||m.exports.size()!=1||m.exports[0]!=1)return 1;
    const auto b=skell::emit_wasm(m);
    if(b.size()<8||b[0]!=0||b[1]!=0x61)return 2;
    for(const char* bad:{"skelly rune 2\nawaken\n",
        "skelly rune 2\nskell recipe a with x as truth yields truth\nskell return +x\nskell end\nreveal a\nawaken\n",
        "skelly rune 2\nskell recipe a yields number\nskell return a()\nskell end\nreveal a\nawaken\n",
        "skelly rune 2\nskell recipe a yields number\nskell return true\nskell end\nreveal a\nawaken\n"}){
        bool rejected=false;try{(void)skell::parse_module(bad);}catch(const std::runtime_error&){rejected=true;}
        if(!rejected)return 3;
    }
    const auto typed=skell::parse_module("skelly rune 2\nskell recipe inc with x as number yields number\nskell let y as number = x+1\nskell return y\nskell end\nreveal inc\nawaken\n");
    if(typed.functions[0].locals[0].symbol.type!=skell::Kind::number)return 4;
    for(const char* annotation:{"truth","unknown","number as number"}){
        try{
            (void)skell::parse_module(std::string("skelly rune 2\nskell recipe inc with x as number yields number\nskell let y as ")+annotation+" = x+1\nskell return y\nskell end\nreveal inc\nawaken\n");
            return 5;
        }catch(const std::runtime_error&){}
    }
    // Deterministic one-byte parser mutations. Accepted programs must lower.
    for(std::size_t i=0;source[i];++i)for(char c:{'(',')','=',',','0',' ',char(0),char(127)}){
        std::string mutation(source);
        mutation[i]=c;
        skell::Module parsed;
        try{parsed=skell::parse_module(mutation);}catch(const std::runtime_error&){continue;}
        if(skell::emit_wasm(parsed).empty()||skell::emit_wasm(parsed,false).empty())return 6;
    }
    const auto exact=skell::parse_module(
        "skelly rune 2\n"
        "skell recipe cancel with a as u64, b as u64, c as u64 yields u64\n"
        "skell return a*(b+c)-a*b-a*c\nskell end\n"
        "skell recipe progress with x as u64, a as u64, n as number yields u64\n"
        "skell var state = x\nskell repeat n limit 4096\n"
        "skell set state = state+a\nskell endrepeat\nskell return state\nskell end\n"
        "reveal cancel\nreveal progress\nawaken\n");
    const auto& e=exact.functions[0].returns;
    const auto plan=skell::symbolic_plan(exact.functions[0],e,static_cast<int>(e.nodes.size()-1));
    if(!plan||plan.nodes.size()!=1||plan.nodes[0].literal!="0")return 7;
    if(skell::symbolic_report(exact.functions[1]).loops!=1)return 8;
    if(skell::emit_wasm(exact).empty()||skell::emit_wasm(exact,false).empty())return 9;
    std::puts("PASS: standalone whole-file parsing, symbol resolution, exact symbolic proofs and WASM generation");
}
