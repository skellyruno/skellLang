#include "Echo2.hpp"
#include "Contour2.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>
using Echo=skelly_signal2_echo::Engine;
using Contour=skelly_signal2_contour::Engine;
int main(){
    constexpr std::size_t N=4096;
    std::array<float,N> a{},b{},x{},y{};
    auto e=std::make_unique<Echo>(), split=std::make_unique<Echo>();
    static_assert(Echo::delay_cells==76804);
    static_assert(sizeof(Echo)<320000);
    for(double rate:{8000.,44100.,48000.,96000.,192000.,384000.}){
        Echo::Values v{1,1,.5f,1};
        if(!e->configure(rate,v)||!split->configure(rate,v))return 1;
        e->reset();split->reset();
        a.fill(0);b.fill(0);a[0]=1;x=a;y=b;
        float* p[]{a.data(),b.data()};
        if(!e->process(p,2,N))return 2;
        for(std::size_t i=0;i<N;){
            auto count=std::min<std::size_t>(N-i,31+(i%71));
            float* q[]{x.data()+i,y.data()+i};
            if(!split->process(q,2,count))return 3;
            i+=count;
        }
        if(a!=x||b!=y)return 4;
        const auto tap=static_cast<std::size_t>(rate/1000.);
        const auto frac=rate/1000.-double(tap);
        for(std::size_t i=0;i<tap;++i)if(a[i]!=0)return 5;
        if(std::abs(a[tap]-float(1-frac))>1e-6f||std::abs(a[tap+1]-float(frac))>1e-6f)return 6;
        if(frac==0.0&&std::abs(a[tap*2]-.5f)>1e-6f)return 7;
        for(auto z:b)if(z!=0)return 8;
        v[1]=std::numeric_limits<float>::quiet_NaN();
        if(e->configure(rate,v))return 9;
        float* invalid[]{a.data(),nullptr};
        const auto saved=a;
        if(e->process(invalid,2,N)||a!=saved)return 10;
        a.fill(0);b.fill(0);x=a;y=b;
        if(!e->process(p,2,N))return 11;
        float* q[]{x.data(),y.data()};
        if(!split->process(q,2,N)||a!=x||b!=y)return 12;
        // Same-rate automation preserves state and remains finite at maximum input.
        v={4,100,.95f,.5f};
        if(!e->configure(rate,v))return 13;
        a.fill(std::numeric_limits<float>::max());
        b.fill(std::numeric_limits<float>::quiet_NaN());
        if(!e->process(p,2,N))return 14;
        for(std::size_t i=0;i<N;++i)if(!std::isfinite(a[i])||!std::isfinite(b[i]))return 15;
        // Automation followed by held controls: partition invariance across
        // smoothing completion, repeated configuration and ring wrap.
        e->reset();split->reset();
        if(!split->configure(rate,v))return 19;
        split->reset();
        for(int block=0;block<40;++block){
            if(block==0||block==1||block==20){
                v={block==1?3.f:1.f,block==1?33.f:1.f,.5f,.75f};
                if(!e->configure(rate,v)||!split->configure(rate,v))return 20;
            }
            if(!split->configure(rate,v))return 21;
            for(std::size_t i=0;i<N;++i){a[i]=float(.2*std::sin(double(i+N*std::size_t(block))*.043));b[i]=float(.3*std::cos(double(i)*.017));}
            x=a;y=b;
            if(!e->process(p,2,N))return 22;
            for(std::size_t i=0;i<N;){const auto n=std::min<std::size_t>(N-i,31+i%71);float* segment[]{x.data()+i,y.data()+i};if(!split->process(segment,2,n))return 23;i+=n;}
            if(a!=x||b!=y)return 24;
        }
        Contour c;
        if(!c.configure(rate,{1500,100,1,2,50}))return 16;
        const double lp=-std::expm1(-6.2831853071795864769*std::min(1500.,.49*rate)/rate);
        const double hp=-std::expm1(-6.2831853071795864769*100./rate);
        const double attack=-std::expm1(-1000./(2*rate)),release=-std::expm1(-1000./(50*rate));
        double l=0,h=0,s=0;
        for(std::size_t i=0;i<N;++i){
            float in=static_cast<float>(.8*std::sin(double(i)*.031));
            l+=lp*(in-l);h+=hp*(l-h);
            double z=l-h;z=std::abs(z/(1+std::abs(z)));
            s+=(z>s?attack:release)*(z-s);
            a[i]=in;x[i]=static_cast<float>(s);
        }
        if(!c.process(p,1,N))return 17;
        for(std::size_t i=0;i<N;++i)if(std::abs(a[i]-x[i])>1e-7f)return 18;
    }
    std::puts("PASS: Signal 2 six rates, 24576 envelope reference samples, fractional feedback delay, block invariance, state isolation and invalid input");
}
