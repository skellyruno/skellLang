#include "MagicDefault.hpp"
#define skelly_magic skelly_magic_reference
#include "MagicReference.hpp"
#undef skelly_magic
#include <array>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>
using Clock=std::chrono::steady_clock;
using Prepared=skelly_magic::Prepared_sk_color;
using Kernel=bool(*)(void*,float*,std::size_t) noexcept;
struct Controls {float drive,bias,mix;};
static bool reference(void* ctx,float* p,std::size_t n) noexcept {
    const auto& c=*static_cast<const Controls*>(ctx);
    return skelly_magic_reference::sk_color(p,n,c.drive,c.bias,c.mix);
}
static bool prepared(void* ctx,float* p,std::size_t n) noexcept {
    return static_cast<Prepared*>(ctx)->process(p,n);
}
static bool current(void* ctx,float* p,std::size_t n) noexcept {
    const auto& c=*static_cast<const Controls*>(ctx);
    return skelly_magic::sk_color(p,n,c.drive,c.bias,c.mix);
}
struct Result{double ns;std::uint32_t hash;};
static Result batch(Kernel kernel,void* ctx,std::vector<float>& out,const std::vector<float>& input,std::size_t n){
    out=input;
    const auto start=Clock::now();
    // Each callback operates on distinct samples; timer overhead amortized.
    for(std::size_t i=0;i<out.size();i+=n)if(!kernel(ctx,out.data()+i,n))return {-1,0};
    const double ns=std::chrono::duration<double,std::nano>(Clock::now()-start).count()/double(out.size());
    std::uint32_t h=2166136261u;
    for(float v:out){std::uint32_t b;std::memcpy(&b,&v,4);h=(h^b)*16777619u;}
    return {ns,h};
}
int main(){
    Prepared p;
    std::array<float,1057> a{},b{};
    a.fill(1);b=a;
    if(p.process(a.data(),a.size())||a!=b)return 1;
    std::uint32_t rng=0x534b454cu;
    auto next=[&](){rng=rng*1664525u+1013904223u;return rng;};
    std::size_t compared=0;
    for(unsigned trial=0;trial<256;++trial){
        const float drive=trial%7?float(next()%4001u)/1000.f:std::numeric_limits<float>::max();
        const float bias=float(next()%2001u)/1000.f-1.f,mix=float(next()%1001u)/1000.f;
        if(!p.configure(drive,bias,mix))return 2;
        // Invalid reconfiguration must leave the existing coefficients intact.
        if(p.configure(drive,bias,std::numeric_limits<float>::quiet_NaN()))return 3;
        for(auto& x:a){auto bits=next();std::memcpy(&x,&bits,4);}
        b=a;
        const std::size_t n=trial<129?trial:1031;
        const std::size_t offset=trial%9;
        if(!p.process(a.data()+offset,n)||
           !skelly_magic_reference::sk_color(b.data()+offset,n,drive,bias,mix)||
           std::memcmp(a.data(),b.data(),sizeof(a)))return 4;
        compared+=n;
    }
    if(!p.process(nullptr,0)||p.process(nullptr,1))return 5;
    skelly_magic::Prepared_sk_zero z;
    skelly_magic::Prepared_sk_constant c;
    for(float g:{-0.f,0.f,-1.f,1.f,std::numeric_limits<float>::max()}){
        if(!z.configure(g)||!c.configure(g))return 6;
        a.fill(-0.f);b=a;
        if(!z.process(a.data(),a.size())||!skelly_magic_reference::sk_zero(b.data(),b.size(),g)||
           std::memcmp(a.data(),b.data(),sizeof(a)))return 7;
        if(!c.process(a.data(),a.size())||!skelly_magic_reference::sk_constant(b.data(),b.size(),g)||
           std::memcmp(a.data(),b.data(),sizeof(a)))return 8;
        compared+=2*a.size();
    }
    Controls controls{.75f+float(next()%128u)/1024.f,.0625f,.625f};
    if(!p.configure(controls.drive,controls.bias,controls.mix))return 9;
    for(std::size_t n:{16u,32u,64u,128u,256u,4096u}){
        std::vector<float> input(n*512),out(input.size());
        for(std::size_t i=0;i<input.size();++i)input[i]=float(int(i%127)-63)/64.f;
        Kernel kernels[]{reference,current,prepared};
        void* contexts[]{&controls,&controls,&p};
        std::array<std::array<double,7>,3> times{};
        // Warm all variants, then rotate trial order to reduce scheduling bias.
        for(int k=0;k<3;++k)if(batch(kernels[k],contexts[k],out,input,n).ns<=0)return 10;
        std::uint32_t expected=0;
        for(std::size_t trial=0;trial<7;++trial){
            for(std::size_t j=0;j<3;++j){
                const auto k=(j+trial)%3;
                const auto r=batch(kernels[k],contexts[k],out,input,n);
                if(r.ns<=0||!std::isfinite(r.ns))return 11;
                if(trial==0&&j==0)expected=r.hash;
                if(r.hash!=expected)return 12;
                times[k][trial]=r.ns;
            }
        }
        for(auto& t:times)std::sort(t.begin(),t.end());
        std::printf("Prepared benchmark lanes=%zu block=%zu reference=%.6f default=%.6f prepared=%.6f ns/sample ratio=%.3f hash=%08x\n",
                    skelly_magic::lanes,n,times[0][3],times[1][3],times[2][3],times[0][3]/times[2][3],static_cast<unsigned>(expected));
    }
    std::printf("PASS: %zu prepared/reference samples; transactional controls; odd offsets/tails\n",compared);
}
