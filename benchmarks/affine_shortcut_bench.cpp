#include "../native/runtime/affine_gf2.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <random>
#include <vector>
using namespace skell::genesis;
using U=std::uint64_t;
static U reference(const AffineJump& plan,U n,U x){for(std::size_t k=0;n;++k,n>>=1)if(n&1)x=plan.power(k).apply(x);return x;}
int main(){
    std::mt19937_64 rng(4190);constexpr std::size_t N=4096;
    std::vector<U> counts(N),states(N);for(std::size_t i=0;i<N;++i){counts[i]=rng();states[i]=rng();}
    for(int kind=0;kind<3;++kind){
        Affine64 f;f.bias=kind==0?0:rng();for(std::size_t j=0;j<64;++j){if(kind==0)f.columns[j]=U(1)<<j;else if(kind==1)f.columns[j]=j+1<64?U(1)<<(j+1):0;else f.columns[j]=rng();}
        AffineJump plan(f);for(std::size_t i=0;i<N;++i)if(reference(plan,counts[i],states[i])!=plan.jump(counts[i],states[i]))return 1;
        std::vector<double> times[2];U checksums[2]{};
        for(int round=0;round<10;++round)for(int slot=0;slot<2;++slot){const int mode=(round+slot)%2;const auto start=std::chrono::steady_clock::now();U checksum=0;
            for(std::size_t i=0;i<N;++i)checksum^=mode?plan.jump(counts[i],states[i]):reference(plan,counts[i],states[i]);
            const auto stop=std::chrono::steady_clock::now();checksums[mode]=checksum;
            if(round)times[mode].push_back(std::chrono::duration<double,std::nano>(stop-start).count()/N);
        }
        if(checksums[0]!=checksums[1])return 2;
        for(auto& t:times)std::sort(t.begin(),t.end());
        std::cout<<kind<<','<<times[0][4]<<','<<times[1][4]<<','<<checksums[0]<<'\n';
    }
}
