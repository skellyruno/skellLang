#include "MagicScheduled.hpp"
#define skelly_magic skelly_magic_reference
#include "MagicReference.hpp"
#undef skelly_magic
#define skelly_magic skelly_magic_default
#include "MagicDefault.hpp"
#undef skelly_magic
#include <array>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <limits>
using Kernel=bool(*)(float*,std::size_t,float,float,float) noexcept;
static double bench(Kernel fn,std::size_t n){
    std::array<float,4096> a{},source{};
    for(std::size_t i=0;i<a.size();++i)source[i]=float(int(i%127)-63)/64.f;
    std::array<double,5> times{};
    double checksum=0;
    for(auto& time:times){
        double elapsed=0;
        for(int j=0;j<512;++j){
            a=source;
            const auto start=std::chrono::steady_clock::now();
            if(!fn(a.data(),n,.875f,.0625f,.625f))return -1;
            elapsed+=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count();
            for(std::size_t k=0;k<n;++k)checksum+=a[k];
        }
        time=elapsed/double(n*512);
    }
    std::sort(times.begin(),times.end());
    if(!std::isfinite(checksum))return -1;
    return times[2];
}
int main(){
    std::array<float,1031> a{},b{},c{};
    std::uint32_t rng=0x534b454c;
    auto next=[&](){rng=rng*1664525u+1013904223u;return rng;};
    std::size_t compared=0;
    for(unsigned j=0;j<256;++j){
        for(auto& x:a){auto bits=next();std::memcpy(&x,&bits,4);}
        b=a;c=a;
        const float d=j%2?float(next()%4001u)/1000.f:std::numeric_limits<float>::max();
        const float bias=float(next()%2001u)/1000.f-1.f,m=float(next()%1001u)/1000.f;
        const std::size_t n=j<64?j:a.size();
        if(!skelly_magic::sk_color(a.data(),n,d,bias,m)||!skelly_magic_reference::sk_color(b.data(),n,d,bias,m))return 1;
        if(!skelly_magic_default::sk_color(c.data(),n,d,bias,m))return 6;
        if(std::memcmp(a.data(),b.data(),sizeof(a))||std::memcmp(a.data(),c.data(),sizeof(a)))return 2;
        compared+=n;
    }
    for(float g:{0.f,-0.f,1.f,-1.f,std::numeric_limits<float>::max()}){
        a.fill(-0.f);b=a;c=a;
        if(!skelly_magic::sk_zero(a.data(),a.size(),g)||!skelly_magic_reference::sk_zero(b.data(),b.size(),g)||std::memcmp(a.data(),b.data(),sizeof(a)))return 3;
        if(!skelly_magic::sk_constant(a.data(),a.size(),g)||!skelly_magic_reference::sk_constant(b.data(),b.size(),g)||std::memcmp(a.data(),b.data(),sizeof(a)))return 4;
        if(!skelly_magic_default::sk_zero(c.data(),c.size(),g)||!skelly_magic_default::sk_constant(c.data(),c.size(),g)||std::memcmp(a.data(),c.data(),sizeof(a)))return 7;
        compared+=2*a.size();
    }
    for(std::size_t n:{64u,256u,4096u}){
        const double old=bench(skelly_magic_reference::sk_color,n),now=bench(skelly_magic::sk_color,n);
        const double selected=bench(skelly_magic_default::sk_color,n);
        if(old<=0||now<=0||selected<=0)return 5;
        std::printf("Default policy lanes=%zu block=%zu reference=%.6f selected=%.6f ns/sample\n",skelly_magic::lanes,n,old,selected);
        std::printf("Schedule benchmark lanes=%zu block=%zu reference=%.6f scheduled=%.6f ns/sample ratio=%.3f\n",skelly_magic::lanes,n,old,now,old/now);
    }
    std::printf("PASS: %zu scheduled/reference samples, odd tails, signed zero and extreme parameters\n",compared);
}
