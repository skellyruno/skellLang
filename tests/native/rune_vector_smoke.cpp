#include "RuneVector.hpp"
#include "RuneVectorRT.hpp"
#include <cstdio>
#include <cmath>
#include <limits>
#include <cstring>
#include <cstdint>
using namespace skelly_rune_vector;
static bool same(double a,double b) noexcept {return std::memcmp(&a,&b,sizeof(a))==0;}
int main(){
    std::uint32_t rng=0x534b454cu;
    auto next=[&](){rng=rng*1664525u+1013904223u;return double(rng%65537u)/8192.-4.;};
    for(int i=0;i<32768;++i){
        Pair a{next(),next()},b{next(),next()},c{next(),next()},out{};
        for(int op=0;op<3;++op){
            bool ok=op==0?sk_gain(a,b,out):op==1?sk_mix(a,b,c,out):sk_chain(a,b,out);
            if(!ok)return 1;
            for(unsigned k=0;k<2;++k){
                double ref=0;
                bool pass=op==0?skelly_rune_rt::sk_gain(a[k],b[k],ref):
                          op==1?skelly_rune_rt::sk_mix(a[k],b[k],c[k],ref):
                          skelly_rune_rt::sk_chain(a[k],b[k],ref);
                if(!pass||!same(ref,out[k]))return 2;
            }
        }
    }
    Pair out{17,23};
    if(sk_gain({1,std::numeric_limits<double>::infinity()},{1,1},out)||out!=Pair{17,23})return 3;
    if(sk_gain({1,std::numeric_limits<double>::max()},{1,2},out)||out!=Pair{17,23})return 4;
    if(!sk_gain({-0.,0.},{1,-1},out)||!std::signbit(out[0])||!std::signbit(out[1]))return 5;
    std::printf("PASS: 196608 lane comparisons, transactional failure, SSE2=%d\n",int(accelerated));
}
