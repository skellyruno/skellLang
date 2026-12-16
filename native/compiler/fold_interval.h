#pragma once
// Conservative binary64 interval bounds. No reassociation or fast-math.
// Bounds are used only to admit guarded native folds, never as results.
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
namespace skell::fold_interval {
inline constexpr double entry_limit=1048576.; // 2^20
inline constexpr double state_limit=4294967296.; // 2^32
struct Bounds {
    double lo=1.,hi=0.;
    bool known() const {return std::isfinite(lo)&&std::isfinite(hi)&&lo<=hi&&lo>=-0x1p500&&hi<=0x1p500;}
};
inline Bounds outward(double lo,double hi){
    if(!std::isfinite(lo)||!std::isfinite(hi))return {};
    const auto inf=std::numeric_limits<double>::infinity();
    Bounds b{std::nextafter(lo,-inf),std::nextafter(hi,inf)};
    return b.known()?b:Bounds{};
}
inline Bounds plus(Bounds a,Bounds b){return a.known()&&b.known()?outward(a.lo+b.lo,a.hi+b.hi):Bounds{};}
inline Bounds minus(Bounds a,Bounds b){return a.known()&&b.known()?outward(a.lo-b.hi,a.hi-b.lo):Bounds{};}
inline Bounds multiply(Bounds a,Bounds b){
    if(!a.known()||!b.known())return {};
    const std::array<double,4> v{a.lo*b.lo,a.lo*b.hi,a.hi*b.lo,a.hi*b.hi};
    return outward(*std::min_element(v.begin(),v.end()),*std::max_element(v.begin(),v.end()));
}
inline Bounds square(Bounds a){
    if(!a.known())return {};
    const auto x=a.lo*a.lo,y=a.hi*a.hi;
    auto b=outward(a.lo<=0.&&a.hi>=0.?0.:std::min(x,y),std::max(x,y));
    if(b.known())b.lo=std::max(0.,b.lo);
    return b;
}
inline Bounds divide(Bounds a,Bounds b){
    if(!a.known()||!b.known()||!(b.lo>=0x1p-500||b.hi<=-0x1p-500))return {};
    const std::array<double,4> v{a.lo/b.lo,a.lo/b.hi,a.hi/b.lo,a.hi/b.hi};
    return outward(*std::min_element(v.begin(),v.end()),*std::max_element(v.begin(),v.end()));
}
// |initial| <= 2^20 and |delta| <= 2^20. Each ordered update grows
// magnitude by at most 2^21 (including rounding); 1024 updates stay
// strictly below 2^32. This bound does not change the update arithmetic.
inline bool increment(Bounds b){return b.known()&&b.lo>=-entry_limit&&b.hi<=entry_limit;}
}
