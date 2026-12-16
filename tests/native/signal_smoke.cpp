#include "Signal.inc"
#include <cmath>
#include <limits>
#include <iostream>
using skelly_signal::Engine;
int main() {
    for (double rate : {44100.,48000.,96000.,192000.}) {
        Engine e;
        Engine::Values v{2.f,1.f,1500.f,0.5f};
        if(!e.configure(rate,v)) return 1;
        const double a=-std::expm1(-6.2831853071795864769*1500./rate);
        double s=0;
        for(int i=0;i<4096;++i) {
            const float x=i==0?1.f:static_cast<float>(0.1*std::sin(i*0.031));
            const double z=(2.*x)/(1.+std::abs(2.*x));
            s+=a*(z-s);
            const float expected=static_cast<float>(x+0.5*(s-x));
            if(std::abs(e.process(x,0)-expected)>1e-7f || e.process(0,1)!=0.f) return 2;
        }
        v[0]=std::numeric_limits<float>::quiet_NaN();
        if(e.configure(rate,v)) return 3;
        if(e.process(v[0],0)!=0.f || e.process(1.f,2)!=0.f) return 4;
        e.reset();
        if(std::abs(e.process(1.f,0)-static_cast<float>(0.5+a/3.))>1e-7f) return 5;
        v={4.f,0.f,20000.f,1.f};
        if(!e.configure(rate,v)) return 6;
        if(!std::isfinite(e.process(std::numeric_limits<float>::max(),0))) return 7;
    }
    std::cout << "PASS: compiled signal parity, stereo isolation, reset, invalid controls and finite output\n";
}
