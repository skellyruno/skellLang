#include "OrderedF32.hpp"
#include "OrderedF32x4.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdio>
int main(){
    namespace v=skelly_kernel_f32x4;
    std::uint32_t r=0x534b454c;
    auto next=[&](){r=r*1664525u+1013904223u;return r;};
    std::array<float,5> a{},b{},c{},expected{},actual{};
    for(int trial=0;trial<100000;++trial){
        for(int j=1;j<=4;++j){
            a[j]=float(int(next()%65537)-32768)/32768.f;
            b[j]=float(int(next()%65537)-32768)/32768.f;
            c[j]=float(next()%65537)/65536.f;
            if(trial%7==0)a[j]=-0.f;
            expected[j]=skelly_kernel_f32::sk_advance(a[j],b[j],c[j]);
        }
        v::store(actual.data()+1,v::sk_advance(v::load(a.data()+1),v::load(b.data()+1),v::load(c.data()+1)));
        if(std::memcmp(expected.data(),actual.data(),sizeof(actual)))return 1;
    }
    std::printf("PASS: 400000 independent ordered lanes; accelerated=%d\n",int(v::accelerated));
}
