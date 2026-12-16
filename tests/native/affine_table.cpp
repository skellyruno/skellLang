#include "../../native/runtime/affine_table.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <random>
using namespace skell::genesis;
using U=std::uint64_t;
int main(int argc,char**){
    std::mt19937_64 rng(4231);std::size_t checks=0;
    for(unsigned family=0;family<32;++family){
        Affine64 f;f.bias=family? rng():0;
        for(unsigned j=0;j<64;++j)f.columns[j]=family<4?(U(1)<<j):family<8?(j<63?U(1)<<(j+1):0):rng();
        AffineJump base(f);AffineTable table(f);
        if(table.table_bytes()>64*8*256*sizeof(U))return 1;
        for(unsigned k=0;k<64;++k)for(unsigned j=0;j<=64;++j){U n=U(1)<<k,x=j==64?0:U(1)<<j;if(base.jump(n,x)!=table.jump(n,x))return 2;++checks;}
        for(unsigned i=0;i<512;++i){U n=rng(),x=rng();if(base.jump(n,x)!=table.jump(n,x))return 3;++checks;}
        if(table.jump(0,~U(0))!=~U(0))return 4;
    }
    std::cout<<"PASS "<<checks<<" prepared exact comparisons\n";
    if(argc<2)return 0;
    constexpr unsigned N=4096;std::vector<U> n(N),x(N);for(unsigned i=0;i<N;++i){n[i]=rng();x[i]=rng();}
    Affine64 f;f.bias=rng();for(auto& col:f.columns)col=rng();AffineJump base(f);
    auto start=std::chrono::steady_clock::now();AffineTable table(f);auto prep=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
    std::array<std::vector<double>,2> ms;U sums[2]{};
    for(unsigned round=0;round<10;++round)for(unsigned slot=0;slot<2;++slot){unsigned mode=(round+slot)%2;U sum=0;auto t=std::chrono::steady_clock::now();for(unsigned i=0;i<N;++i)sum^=mode?table.jump(n[i],x[i]):base.jump(n[i],x[i]);auto end=std::chrono::steady_clock::now();sums[mode]=sum;if(round)ms[mode].push_back(std::chrono::duration<double,std::nano>(end-t).count()/N);}
    if(sums[0]!=sums[1])return 5;
    for(auto& v:ms)std::sort(v.begin(),v.end());
    std::cout<<"dense ns/call baseline="<<ms[0][4]<<" table="<<ms[1][4]<<" table_bytes="<<table.table_bytes()<<" prep_us="<<prep<<" checksum="<<sums[0]<<'\n';
}
