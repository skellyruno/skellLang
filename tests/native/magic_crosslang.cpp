#include "dispatch.hpp"
#include <array>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <limits>
constexpr std::size_t N=4096, repeats=128;
using Buffer=std::array<float,N>;
using Clock=std::chrono::steady_clock;
static float clean(float x) noexcept { return std::isfinite(x)?x:0.f; }
static bool hand(float* p,std::size_t n,float d,float b,float m) noexcept {
    if((!p&&n)||!std::isfinite(d)||!std::isfinite(b)||!std::isfinite(m))return false;
    for(std::size_t i=0;i<n;++i){
        const float s=clean(p[i]),x=s*d+b,wet=x-x*std::abs(x)*.25f;
        p[i]=clean(s+m*(wet-s));
    }
    return true;
}
using Kernel=bool(*)(float*,std::size_t,float,float,float) noexcept;
static bool run(Kernel f,const char* name){
    Buffer in{},out{};
    for(std::size_t i=0;i<N;++i)in[i]=float(int((i*37u)%4096u)-2048)/2048.f;
    for(int j=0;j<32;++j){out=in;if(!f(out.data(),N,.875f,.0625f,.625f))return false;}
    std::array<double,3> times{};
    std::uint32_t hash=0;
    for(auto& ns:times){
        double total=0;
        hash=2166136261u;
        for(std::size_t j=0;j<repeats;++j){
            out=in;
            const auto t=Clock::now();
            if(!f(out.data(),N,.875f,.0625f,.625f))return false;
            total+=std::chrono::duration<double,std::nano>(Clock::now()-t).count();
            for(auto v:out){std::uint32_t bits;std::memcpy(&bits,&v,4);hash=(hash^bits)*16777619u;}
        }
        ns=total/double(N*repeats);
    }
    std::sort(times.begin(),times.end());
    std::printf("%s %.6f %08x\n",name,times[1],static_cast<unsigned>(hash));
    return true;
}
int main(){
    auto plan=skelly_magic_auto::prepare();
    return run(plan.sk_color,"Magic-auto")&&run(hand,"C++-ordered")?0:1;
}
