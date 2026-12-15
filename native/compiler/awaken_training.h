#pragma once
// Awaken bounded training-rule grammar. The existing transformer computes
// Adam's moments; these are alternative update equations over those moments.
#include <array>
#include <cmath>
#include <stdexcept>
#ifdef SKELL_COMPILED_RULES
extern "C" double sk_adamweight(double,double,double,double,double,double);
extern "C" double sk_momentumweight(double,double,double,double,double,double);
extern "C" double sk_dampedweight(double,double,double,double,double,double);
extern "C" double sk_blendweight(double,double,double,double,double,double);
#endif
namespace skell::awaken {
using Kernel=double(*)(double,double,double,double,double,double);
inline double adam(double w,double m,double v,double p,double q,double rate){
    return w-rate*(m/(1.-p))/(std::sqrt(v/(1.-q))+1e-8);
}
inline double momentum(double w,double m,double,double p,double,double rate){
    return w-rate*(m/(1.-p));
}
inline double damped(double w,double m,double v,double p,double q,double rate){
    return w-rate*(m/(1.-p))/(std::sqrt(v/(1.-q))+.1);
}
inline double blend(double w,double m,double v,double p,double q,double rate){
    return w-rate*(m/(1.-p))/((std::sqrt(v/(1.-q))+1.)*.5);
}
inline Kernel reference(unsigned rule){
    constexpr std::array<Kernel,4> choices{adam,momentum,damped,blend};
    return choices.at(rule);
}
inline Kernel kernel(unsigned rule){
#ifdef SKELL_COMPILED_RULES
    constexpr std::array<Kernel,4> choices{sk_adamweight,sk_momentumweight,sk_dampedweight,sk_blendweight};
    return choices.at(rule);
#else
    return reference(rule);
#endif
}
inline double learning_rate(unsigned index){
    constexpr std::array<double,3> rates{.006,.003,.012};
    return rates.at(index);
}
inline bool qualify_kernels(){
    // Exact zero-gradient identity, direction and finite domain, plus an
    // independent long-double oracle across a deterministic moment grid.
    for(unsigned rule=0;rule<4;++rule){
        if(kernel(rule)(.25,0.,0.,.9,.999,.006)!=.25)return false;
        for(double m:{-.3,-.001,.001,.3})for(double v:{1e-12,.001,.5})
        for(double p:{0.,.9,.99})for(double q:{0.,.9,.999}){
            const long double mu=static_cast<long double>(m)/(1.L-p);
            const long double sigma=std::sqrt(static_cast<long double>(v)/(1.L-q));
            const long double denom=rule==0?sigma+1e-8L:rule==1?1.L:rule==2?sigma+.1L:(sigma+1.L)*.5L;
            const auto expected=static_cast<double>(.25L-.006L*mu/denom);
            const auto actual=kernel(rule)(.25,m,v,p,q,.006);
            if(!std::isfinite(actual)||std::abs(actual-expected)>1e-10*(1.+std::abs(expected))||
               std::abs(actual-reference(rule)(.25,m,v,p,q,.006))>1e-12*(1.+std::abs(actual))||
               (m>0?actual>=.25:actual<=.25))return false;
        }
    }
    return true;
}
}
