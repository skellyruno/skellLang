#include "SkellMagic.hpp"
#include <array>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#include <emmintrin.h>
#define TEST_SSE2 1
#else
#define TEST_SSE2 0
#endif
static float clean(float x) noexcept {return std::isfinite(x)?x:0.f;}
static float shape(float s,float d,float b,float m) noexcept {
    s=clean(s);
    const float x=s*d+b;
    const float wet=x-x*std::abs(x)*.25f;
    return clean(s+m*(wet-s));
}
static bool hand(float* p,std::size_t n,float d,float b,float m) noexcept {
    if((!p&&n)||!std::isfinite(d)||!std::isfinite(b)||!std::isfinite(m))return false;
    std::size_t i=0;
#if defined(__AVX2__) && !defined(SKELLY_RUNE_SCALAR)
    const auto sign=_mm256_set1_ps(-0.f),limit=_mm256_set1_ps(std::numeric_limits<float>::max());
    const auto drive=_mm256_set1_ps(d),bias=_mm256_set1_ps(b),mix=_mm256_set1_ps(m),q=_mm256_set1_ps(.25f);
    for(;n-i>=8;i+=8){
        const auto raw=_mm256_loadu_ps(p+i);
        const auto s=_mm256_and_ps(raw,_mm256_cmp_ps(_mm256_andnot_ps(sign,raw),limit,_CMP_LE_OQ));
        const auto x=_mm256_add_ps(_mm256_mul_ps(s,drive),bias);
        const auto wet=_mm256_sub_ps(x,_mm256_mul_ps(_mm256_mul_ps(x,_mm256_andnot_ps(sign,x)),q));
        const auto y=_mm256_add_ps(s,_mm256_mul_ps(mix,_mm256_sub_ps(wet,s)));
        _mm256_storeu_ps(p+i,_mm256_and_ps(y,_mm256_cmp_ps(_mm256_andnot_ps(sign,y),limit,_CMP_LE_OQ)));
    }
#elif TEST_SSE2 && !defined(SKELLY_RUNE_SCALAR)
    const auto sign=_mm_set1_ps(-0.f),limit=_mm_set1_ps(std::numeric_limits<float>::max());
    const auto drive=_mm_set1_ps(d),bias=_mm_set1_ps(b),mix=_mm_set1_ps(m),q=_mm_set1_ps(.25f);
    for(;n-i>=4;i+=4){
        const auto raw=_mm_loadu_ps(p+i);
        const auto s=_mm_and_ps(raw,_mm_cmple_ps(_mm_andnot_ps(sign,raw),limit));
        const auto x=_mm_add_ps(_mm_mul_ps(s,drive),bias);
        const auto wet=_mm_sub_ps(x,_mm_mul_ps(_mm_mul_ps(x,_mm_andnot_ps(sign,x)),q));
        const auto y=_mm_add_ps(s,_mm_mul_ps(mix,_mm_sub_ps(wet,s)));
        _mm_storeu_ps(p+i,_mm_and_ps(y,_mm_cmple_ps(_mm_andnot_ps(sign,y),limit)));
    }
#endif
    for(;i<n;++i)p[i]=shape(p[i],d,b,m);
    return true;
}
using Kernel=bool(*)(float*,std::size_t,float,float,float) noexcept;
static double bench(Kernel fn,const char* label){
    constexpr std::size_t N=4096;
    std::array<float,N> source{},out{};
    for(std::size_t i=0;i<N;++i)source[i]=float(.7*std::sin(double(i)*.031));
    std::array<double,3> times{};
    double checksum=0;
    for(auto& ns:times){
        double total=0,check=0;
        for(int j=0;j<256;++j){
            out=source;
            const auto t=std::chrono::steady_clock::now();
            if(!fn(out.data(),N,.83f,.07f,.65f))return std::numeric_limits<double>::quiet_NaN();
            total+=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-t).count();
            for(std::size_t k=0;k<N;++k)check+=double(out[k])*double(k+1);
        }
        ns=total/double(N*256);checksum=check;
    }
    std::sort(times.begin(),times.end());
    std::printf("%s: %.3f ns/sample; checksum %.9f\n",label,times[1],checksum);
    return checksum;
}
int main(){
#ifdef SKELLY_EXPECT_AVX2
    static_assert(skelly_magic::lanes==8);
#endif
    std::array<float,1029> a{},b{},c{};
    std::uint32_t rng=0x534b454c;
    auto next=[&](){rng=rng*1664525u+1013904223u;return rng;};
    for(int pass=0;pass<128;++pass){
        const float d=float(next()%4001)/1000.f,bias=float(next()%2001)/1000.f-1.f,m=float(next()%1001)/1000.f;
        for(auto& s:a){auto bits=next();std::memcpy(&s,&bits,4);}
        b=a;c=a;
        for(std::size_t i=0;i<a.size();++i)b[i]=shape(b[i],d,bias,m);
        if(!skelly_magic::sk_color(a.data(),a.size(),d,bias,m)||!hand(c.data(),c.size(),d,bias,m))return 1;
        if(std::memcmp(a.data(),b.data(),sizeof(a))||std::memcmp(a.data(),c.data(),sizeof(a)))return 2;
    }
    a.fill(1);b=a;
    if(skelly_magic::sk_color(a.data(),a.size(),1,0,std::numeric_limits<float>::infinity())||a!=b)return 3;
    if(!skelly_magic::sk_color(nullptr,0,1,0,1)||skelly_magic::sk_color(nullptr,1,1,0,1))return 4;
    const auto x=bench(skelly_magic::sk_color,"Magic generated fused"),y=bench(hand,"handwritten equivalent C++");
    if(!std::isfinite(x)||x!=y)return 5;
    std::printf("PASS: 131712 sample cases; bitwise scalar/C++ parity; lanes=%zu\n",skelly_magic::lanes);
}
