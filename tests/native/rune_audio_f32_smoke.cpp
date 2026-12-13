#include "RuneGainBlock.hpp"
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <cstdio>
#include <cmath>
int main(){
    std::array<float,1027> a{},b{};
    std::uint32_t rng=0x534b454c;
    auto next=[&](){rng=rng*1664525u+1013904223u;return rng;};
    for(int pass=0;pass<128;++pass){
        const float factor=float(next()%40001u)/10000.f;
        for(std::size_t i=0;i<a.size();++i){auto bits=next();std::memcpy(&a[i],&bits,4);}
        b=a;
        for(auto& x:b)x=(std::isfinite(x)?x:0.f)*factor;
        if(!skelly_rune_audio::sk_gain(a.data(),a.size(),factor)||std::memcmp(a.data(),b.data(),sizeof(a)))return 1;
    }
    a.fill(1);
    if(skelly_rune_audio::sk_gain(a.data(),a.size(),std::numeric_limits<float>::infinity())||a[0]!=1.f)return 2;
    if(!skelly_rune_audio::sk_gain(nullptr,0,1)||skelly_rune_audio::sk_gain(nullptr,1,1))return 3;
    std::printf("PASS: 131456 f32 gain samples; SSE2=%d\n",int(skelly_rune_audio::accelerated));
}
