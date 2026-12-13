#include "dispatch.hpp"
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <limits>
using namespace skelly_magic_auto;
int main(){
    const auto s=prepare(Policy::scalar),b=prepare(Policy::baseline),a=prepare();
    if(s.architecture!=Architecture::scalar || b.architecture==Architecture::avx2 ||
       (a.architecture==Architecture::avx2)!=avx2Available())return 1;
    if(!s.sk_color||!b.sk_color||!a.sk_color)return 2;
    std::uint32_t rng=0x534b454c;
    auto next=[&](){rng=rng*1664525u+1013904223u;return rng;};
    std::array<float,1031> x{},y{},z{};
    for(int pass=0;pass<256;++pass){
        for(auto& v:x){auto bits=next();std::memcpy(&v,&bits,4);}
        y=x;z=x;
        const float d=float(next()%4001u)/1000.f,bias=float(next()%2001u)/1000.f-1.f,m=float(next()%1001u)/1000.f;
        if(!s.sk_color(x.data(),x.size(),d,bias,m)||!b.sk_color(y.data(),y.size(),d,bias,m)||!a.sk_color(z.data(),z.size(),d,bias,m))return 3;
        if(std::memcmp(x.data(),y.data(),sizeof(x))||std::memcmp(x.data(),z.data(),sizeof(x)))return 4;
    }
    for(auto p:{s,b,a}){
        x.fill(1);y=x;
        if(p.sk_color(x.data(),x.size(),1,0,std::numeric_limits<float>::infinity())||x!=y)return 5;
        if(!p.sk_color(nullptr,0,1,0,1)||p.sk_color(nullptr,1,1,0,1))return 6;
    }
    std::printf("PASS: 263936 samples, forced scalar/baseline and auto dispatch bitwise parity; auto=%d\n",int(a.architecture));
}
