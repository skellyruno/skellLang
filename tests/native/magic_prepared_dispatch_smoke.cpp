#include "dispatch.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <utility>
#include <vector>
using namespace skelly_magic_auto;
using Clock=std::chrono::steady_clock;
struct Controls {float drive,bias,mix;};
struct Result {double ns; std::uint32_t hash;};
constexpr std::size_t instances=16,blocks=1024;
static std::uint32_t digest(const std::vector<float>& data){
    std::uint32_t h=2166136261u;
    for(float x:data){std::uint32_t bits;std::memcpy(&bits,&x,4);h=(h^bits)*16777619u;}
    return h;
}
static Result trial(const Plan& raw,std::vector<Prepared_sk_color>& plans,
                    const std::vector<Controls>& controls,const std::vector<float>& source,
                    std::vector<float>& output,std::size_t n,int mode){
    output=source;
    const auto start=Clock::now();
    for(std::size_t block=0;block<blocks;++block){
        for(std::size_t k=0;k<instances;++k){
            const auto& c=controls[block*instances+k];
            auto* p=output.data()+(block*instances+k)*n;
            bool ok=false;
            if(mode==0)ok=raw.sk_color(p,n,c.drive,c.bias,c.mix);
            else if(mode==1)ok=plans[k].configure(c.drive,c.bias,c.mix)&&plans[k].process(p,n);
            else ok=plans[k].processAutomated(p,n,c.drive,c.bias,c.mix);
            if(!ok)return {-1,0};
        }
    }
    const double ns=std::chrono::duration<double,std::nano>(Clock::now()-start).count()/double(output.size());
    return {ns,digest(output)};
}
int main(){
    auto a=prepare_sk_color(),b=prepare_sk_color(Policy::baseline),s=prepare_sk_color(Policy::scalar);
    if(!a||!b||!s||s.architecture()!=Architecture::scalar||b.architecture()==Architecture::avx2||
       (a.architecture()==Architecture::avx2)!=avx2Available())return 1;
    auto moved=std::move(a);
    std::array<float,263> x{},y{},z{};
    x.fill(1);y=x;
    if(a.process(x.data(),x.size())||moved.process(x.data(),x.size())||x!=y)return 2;
    const auto raw=prepare();
    std::uint32_t rng=0x534b454cu;
    auto next=[&](){rng=rng*1664525u+1013904223u;return rng;};
    std::size_t compared=0;
    for(unsigned j=0;j<512;++j){
        const auto n=std::size_t(j%257);
        const auto offset=std::size_t(j%7);
        const float d=j%7?float(next()%4001u)/1000.f:std::numeric_limits<float>::max();
        const float bias=j%8?float(next()%2001u)/1000.f-1.f:-0.f,m=float(next()%1001u)/1000.f;
        for(auto& v:x){auto bits=next();std::memcpy(&v,&bits,4);}
        y=x;z=x;
        if(!raw.sk_color(x.data()+offset,n,d,bias,m))return 3;
        if(!moved.processAutomated(y.data()+offset,n,d,bias,m)||std::memcmp(x.data(),y.data(),sizeof(x)))return 4;
        if(!s.configure(d,bias,m)||!s.process(z.data()+offset,n)||std::memcmp(x.data(),z.data(),sizeof(x)))return 5;
        compared+=n*2;
        if(moved.processAutomated(nullptr,1,d,bias,m)||moved.configure(d,bias,std::numeric_limits<float>::infinity()))return 6;
    }
    if(!moved.configure(1.f,0.f,.5f))return 7;
    x.fill(.25f);y=x;
    if(moved.processAutomated(nullptr,1,4.f,0.f,1.f)||moved.processAutomated(x.data(),x.size(),1.f,0.f,std::numeric_limits<float>::quiet_NaN())||x!=y)return 8;
    if(!moved.process(x.data(),x.size())||!raw.sk_color(y.data(),y.size(),1.f,0.f,.5f)||x!=y)return 9;
    std::vector<Prepared_sk_color> plans;
    plans.reserve(instances);
    for(std::size_t k=0;k<instances;++k){plans.emplace_back(prepare_sk_color());if(!plans.back())return 10;}
    std::vector<Controls> controls(blocks*instances);
    for(auto& c:controls)c={float(next()%2049u)/1024.f,float(next()%1025u)/2048.f-.25f,float(next()%1025u)/1024.f};
    for(std::size_t n:{16u,32u,64u,128u,256u}){
        std::vector<float> source(n*blocks*instances),out(source.size());
        for(std::size_t k=0;k<source.size();++k)source[k]=float(int(next()%2049u)-1024)/1024.f;
        std::array<std::array<double,5>,3> times{};
        std::uint32_t expected=0;
        for(int mode=0;mode<3;++mode)if(trial(raw,plans,controls,source,out,n,mode).ns<=0)return 11;
        for(std::size_t j=0;j<5;++j)for(std::size_t k=0;k<3;++k){
            const int mode=int((j+k)%3);
            const auto r=trial(raw,plans,controls,source,out,n,mode);
            if(r.ns<=0||!std::isfinite(r.ns))return 12;
            if(j==0&&k==0)expected=r.hash;
            if(r.hash!=expected)return 13;
            times[std::size_t(mode)][j]=r.ns;
        }
        for(auto& t:times)std::sort(t.begin(),t.end());
        std::printf("Automated dispatch block=%zu instances=%zu arch=%d raw=%.6f separate=%.6f fused=%.6f ns/sample hash=%08x\n",
                    n,instances,int(moved.architecture()),times[0][2],times[1][2],times[2][2],static_cast<unsigned>(expected));
    }
    // Adaptive path: exact signed-zero keys, invalid calls preserve the last
    // successful tuple, and every transition agrees with raw/forced scalar.
    auto adaptive=prepare_adaptive_sk_color();
    if(!adaptive||adaptive.usingPrepared())return 14;
    for(unsigned j=0;j<1024;++j){
        const float d=float((j/4)%9)/4.f,bias=j%8<4?0.f:-0.f,m=.625f;
        const std::size_t n=j%257;
        for(auto& v:x){auto bits=next();std::memcpy(&v,&bits,4);}
        y=x;
        if(!adaptive.process(x.data(),n,d,bias,m)||!raw.sk_color(y.data(),n,d,bias,m)||
            std::memcmp(x.data(),y.data(),sizeof(x)))return 15;
        if(adaptive.usingPrepared()!=(j%4!=0))return 16;
        const bool before=adaptive.usingPrepared();
        z=x;
        if(adaptive.process(x.data(),n,d,bias,std::numeric_limits<float>::quiet_NaN())||
           adaptive.process(nullptr,1,d,bias,m)||adaptive.usingPrepared()!=before||
           std::memcmp(x.data(),z.data(),sizeof(x)))return 17;
        compared+=n;
    }
    // Compare three modes on identical short-buffer workloads. Preparation,
    // cache checks and dispatch are included in the timing.
    std::vector<Adaptive_sk_color> adaptivePlans;
    adaptivePlans.reserve(instances);
    for(std::size_t k=0;k<instances;++k){
        adaptivePlans.emplace_back(prepare_adaptive_sk_color());
        if(!adaptivePlans.back())return 18;
    }
    for(std::size_t hold:{1u,4u,32u}){
        for(std::size_t k=0;k<blocks;++k)for(std::size_t i=0;i<instances;++i){
            const auto seed=static_cast<unsigned>((k/hold)*instances+i);
            controls[k*instances+i]={float(seed%97u)/48.f,float(seed%23u)/48.f-.25f,.625f};
        }
        for(std::size_t n:{16u,64u,128u}){
            std::vector<float> source(n*blocks*instances),out(source.size());
            for(auto& v:source)v=float(int(next()%2049u)-1024)/1024.f;
            std::array<std::array<double,5>,3> times{};
            std::uint32_t expected=0;
            for(std::size_t j=0;j<5;++j)for(std::size_t k=0;k<3;++k){
                const std::size_t mode=(j+k)%3;
                Result r{};
                if(mode<2)r=trial(raw,plans,controls,source,out,n,mode==0?0:2);
                else{
                    out=source;
                    const auto start=Clock::now();
                    for(std::size_t block=0;block<blocks;++block)for(std::size_t i=0;i<instances;++i){
                        const auto& c=controls[block*instances+i];
                        if(!adaptivePlans[i].process(out.data()+(block*instances+i)*n,n,c.drive,c.bias,c.mix))return 19;
                    }
                    r={std::chrono::duration<double,std::nano>(Clock::now()-start).count()/double(out.size()),digest(out)};
                }
                if(r.ns<=0||!std::isfinite(r.ns))return 20;
                if(j==0&&k==0)expected=r.hash;
                if(r.hash!=expected)return 21;
                times[mode][j]=r.ns;
            }
            for(auto& v:times)std::sort(v.begin(),v.end());
            std::printf("Adaptive block=%zu hold=%zu raw=%.6f fused=%.6f adaptive=%.6f ns/sample hash=%08x\n",
                n,hold,times[0][2],times[1][2],times[2][2],static_cast<unsigned>(expected));
        }
    }
    std::printf("PASS: %zu arbitrary-input comparisons; 16 instances x 1024 callbacks per block size per trial\n",compared);
}
