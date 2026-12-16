#include "../../native/runtime/affine_fixed.h"
#include "../../native/runtime/affine_table.h"
#include <iostream>
#include <chrono>
#include <random>
#include <algorithm>
using namespace skell::genesis;
using U=std::uint64_t;
int main(int argc,char**){
    std::mt19937_64 rng(4401);std::size_t checks=0;
    for(unsigned m=0;m<16;++m){Affine64 f;f.bias=m?rng():0;for(unsigned j=0;j<64;++j)f.columns[j]=m<4?U(1)<<j:m<8?(j<63?U(1)<<(j+1):0):rng();AffineJump base(f);
        for(U n:{U(0),U(1),U(63),U(64),~U(0),rng(),rng(),rng()}){FixedAffine fixed(base,n);for(unsigned j=0;j<257;++j){U x=j<64?U(1)<<j:j==64?0:rng();if(fixed.apply(x)!=base.jump(n,x))return 1;++checks;}}
    }
    std::cout<<"PASS "<<checks<<" fixed-count exact cases\n";
    if(argc<2)return 0;
    Affine64 f;f.bias=rng();for(auto& x:f.columns)x=rng();AffineJump base(f);AffineTable table(f);const U n=rng();auto t=std::chrono::steady_clock::now();FixedAffine fixed(base,n);auto setup=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-t).count();
    std::vector<U> inputs(8192);for(auto& x:inputs)x=rng();for(auto x:inputs)if(table.jump(n,x)!=fixed.apply(x))return 2;
    std::array<std::vector<double>,2> times;U sums[2]{};for(unsigned round=0;round<10;++round)for(unsigned slot=0;slot<2;++slot){unsigned mode=(round+slot)%2;auto start=std::chrono::steady_clock::now();U sum=0;for(auto x:inputs)sum^=mode?fixed.apply(x):table.jump(n,x);auto stop=std::chrono::steady_clock::now();sums[mode]=sum;if(round)times[mode].push_back(std::chrono::duration<double,std::nano>(stop-start).count()/inputs.size());}if(sums[0]!=sums[1])return 3;
    for(auto& v:times)std::sort(v.begin(),v.end());
    std::cout<<"prior prepared ns="<<times[0][4]<<" fixed ns="<<times[1][4]<<" setup_us="<<setup<<" fixed_bytes="<<sizeof(fixed)<<" checksum="<<sums[0]<<'\n';
}
