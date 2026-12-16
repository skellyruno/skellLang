#include "Rune.hpp"
#include <cmath>
#include <limits>
#include <stdexcept>
#include <iostream>
int main(){
    using namespace skelly_rune;
    for(int i=-1024;i<=1024;++i){
        double x=i/64.0;
        if(sk_sauce(x,true)!=20*x/(1+std::abs(20*x))||sk_sauce(x,false)!=x) return 1;
        if(sk_befr(x)!=(x!=0 && 1/x>0)) return 2;
        if(sk_roots(std::abs(x))!=std::sqrt(std::abs(x))) return 3;
    }
    try { sk_broken(); return 4; } catch(const std::range_error&) {}
    try { sk_roots(-1); return 5; } catch(const std::range_error&) {}
    try { sk_guarded(std::numeric_limits<double>::infinity()); return 6; } catch(const std::range_error&) {}
    if(sk_guarded(0)!=42||!std::signbit(sk_sauce(-0.0,false))) return 7;
    std::cout<<"PASS: native Rune numeric parity and traps\n";
}
