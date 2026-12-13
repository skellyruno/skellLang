#include "RuneAudioRT.hpp"
#define skelly_rune_rt skelly_rune_rt_raw
#include "RuneAudioRaw.hpp"
#undef skelly_rune_rt
#include <cmath>
#include <limits>
#include <iostream>
#include <utility>

static_assert(noexcept(skelly_rune_rt::sk_scale(1,1,std::declval<double&>())));
int main() {
    double a=0,b=0;
    bool p=false,q=false;
    for(int i=-4096;i<=4096;++i) {
        const double x=i/1024.0;
        for(bool on:{false,true}) {
            const double v=2*x;
            const double expected=on?v/(1+std::abs(v)):x;
            if(!skelly_rune_rt::sk_gate(x,on,a)||!skelly_rune_rt_raw::sk_gate(x,on,b)||a!=expected||b!=a) return 1;
        }
        if(!skelly_rune_rt::sk_positive(x,p)||!skelly_rune_rt_raw::sk_positive(x,q)||p!=(x!=0&&1/x>0)||q!=p) return 2;
    }
    const double max=std::numeric_limits<double>::max();
    for(auto fn:{skelly_rune_rt::sk_scale,skelly_rune_rt_raw::sk_scale}){
        a=123;
        if(fn(max,2,a)||a!=123||fn(std::numeric_limits<double>::quiet_NaN(),1,a)||a!=123) return 3;
        if(!fn(-0.0,1,a)||!std::signbit(a)) return 4;
    }
    for(auto fn:{skelly_rune_rt::sk_broken,skelly_rune_rt_raw::sk_broken}){
        a=123;
        if(fn(a)||a!=123) return 5;
    }
    for(auto fn:{skelly_rune_rt::sk_guard,skelly_rune_rt_raw::sk_guard}){
        if(!fn(0,a)||a!=42) return 6;
    }
    a=123;
    if(skelly_rune_rt::sk_roots(-1,a)||a!=123) return 7;
    std::cout<<"PASS: 16386 optimized/raw realtime input combinations and fault transaction\n";
}
