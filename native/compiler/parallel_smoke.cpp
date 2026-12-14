#include "rune_llvm.h"
#include <cstdio>
int main(){
    const auto m=skell::parse_module("skelly rune 2\nskell recipe a with x as number yields number\nskell return x * 2\nskell end\nskell recipe b with x as number yields number\nskell return a(x)+1\nskell end\nreveal b\nawaken\n");
    const auto single=skell::emit_llvm(m,true,1),parallel=skell::emit_llvm(m,true,4);
    if(single!=parallel||single.find("@skell_batch_b")==std::string::npos)return 1;
    const auto unsafe=skell::parse_module("skelly rune 2\nskell recipe a with x as number yields number\nskell return x / 2\nskell end\nreveal a\nawaken\n");
    if(skell::emit_llvm(unsafe).find("@skell_batch_a")!=std::string::npos)return 2;
    std::puts("PASS: deterministic parallel native emission and conservative range analysis");
}
