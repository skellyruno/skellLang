#include "../../native/runtime/affine_gf2.h"
#include <iostream>
#include <random>
using skell::genesis::Affine64;using skell::genesis::AffineJump;
using U=std::uint64_t;
static void require(bool b){if(!b)throw std::runtime_error("GF2 mismatch");}
// Independent row representation, with separately evaluated affine bias.
struct Rows{std::array<U,64> r{};U b=0;};
static U parity(U x){x^=x>>32;x^=x>>16;x^=x>>8;x^=x>>4;x^=x>>2;x^=x>>1;return x&1;}
static U apply(const Rows& r,U x){U y=r.b;for(std::size_t i=0;i<64;++i)y^=parity(r.r[i]&x)<<i;return y;}
static Rows square(const Rows& r){Rows z;z.b=apply(r,r.b);for(std::size_t i=0;i<64;++i)for(std::size_t j=0;j<64;++j)if((r.r[i]>>j)&1)z.r[i]^=r.r[j];return z;}
int main(){try{
    std::mt19937_64 rng(4144);std::size_t checks=0,basis=0,small=0,saved=0;
    for(std::size_t family=0;family<48;++family){
        Affine64 f;f.bias=rng();
        for(std::size_t j=0;j<64;++j){if(family<8)f.columns[j]=U(1)<<((j+family)%64);else if(family<16)f.columns[j]=j+1<64?U(1)<<(j+1):0;else if(family<24)f.columns[j]=(U(1)<<j)^(j+1<64?U(1)<<(j+1):0);else f.columns[j]=rng();}
        Rows r;r.b=f.bias;for(std::size_t i=0;i<64;++i)for(std::size_t j=0;j<64;++j)r.r[i]|=((f.columns[j]>>i)&1)<<j;
        AffineJump plan(f);saved+=64-plan.distinct_powers();std::array<Rows,64> powers{};powers[0]=r;for(std::size_t k=1;k<64;++k)powers[k]=square(powers[k-1]);
        for(std::size_t k=0;k<64;++k){require(plan.power(k).apply(0)==powers[k].b);++basis;for(std::size_t j=0;j<64;++j){require(plan.power(k).apply(U(1)<<j)==apply(powers[k],U(1)<<j));++basis;}}
        for(int i=0;i<256;++i){U n=rng(),x=rng(),y=x;for(std::size_t k=0;k<64;++k)if((n>>k)&1)y=apply(powers[k],y);require(plan.jump(n,x)==y);++checks;}
        for(U n=0;n<32;++n){U x=rng(),y=x;for(U k=0;k<n;++k)y=apply(r,y);require(plan.jump(n,x)==y);++small;}
        require(plan.jump(0,123)==123);
    }
    std::cout<<"PASS: "<<checks<<" full-width jumps, "<<basis<<" affine basis checks, "<<small<<" sequential comparisons, "<<saved<<" repeated power slots eliminated across 48 maps\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
