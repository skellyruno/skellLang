#include "../../native/runtime/affine_gf2.h"
#include <iostream>
#include <random>
#include <chrono>
using namespace skell::genesis;
using U=std::uint64_t;
static void require(bool b){if(!b)throw std::runtime_error("shortcut mismatch");}
static U reference(const AffineJump& plan,U n,U x){for(std::size_t k=0;n;++k,n>>=1)if(n&1)x=plan.power(k).apply(x);return x;}
int main(){try{
    std::mt19937_64 rng(4180);std::size_t checks=0;
    for(std::size_t family=0;family<32;++family){
        Affine64 f;f.bias=family==0?0:rng();
        for(std::size_t j=0;j<64;++j){if(family<8)f.columns[j]=U(1)<<j;else if(family<24)f.columns[j]=j+1<64?U(1)<<(j+1):0;else f.columns[j]=rng();}
        AffineJump plan(f);for(int i=0;i<512;++i){U n=rng(),x=rng();require(plan.jump(n,x)==reference(plan,n,x));++checks;}
        for(U n:{U(0),U(1),U(63),U(64),U(65),~U(0)}){U x=rng();require(plan.jump(n,x)==reference(plan,n,x));++checks;}
    }
    std::cout<<"PASS: "<<checks<<" identity/constant/mixed jump comparisons\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
