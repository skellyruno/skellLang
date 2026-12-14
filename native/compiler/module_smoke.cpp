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
    std::puts("PASS: standalone whole-file parsing, symbol resolution and WASM generation");
}
