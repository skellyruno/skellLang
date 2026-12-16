#include "../../native/compiler/fold_interval.h"
#include <array>
#include <cstdio>
#include <random>
using namespace skell::fold_interval;
int main(){
    std::mt19937_64 rng(39018);
    const auto value=[&]{return double(int64_t(rng()%20000001)-10000000)/1024.;};
    unsigned checks=0;
    for(unsigned j=0;j<100000;++j){
        double a=value(),b=value(),c=value(),d=value();
        Bounds x{std::min(a,b),std::max(a,b)},y{std::min(c,d),std::max(c,d)};
        auto sample=[&](Bounds v){return v.lo+(v.hi-v.lo)*(double(rng()%1025)/1024.);};
        a=sample(x);b=sample(y);
        auto contains=[&](Bounds v,double n){++checks;return v.known()&&n>=v.lo&&n<=v.hi;};
        if(!contains(plus(x,y),a+b)||!contains(minus(x,y),a-b)||!contains(multiply(x,y),a*b)||!contains(square(x),a*a))return 1;
        if(y.lo>0.||y.hi<0.){if(!contains(divide(x,y),a/b))return 2;}
        else if(divide(x,y).known())return 3;
    }
    const Bounds index{0.,1023.},capture{-entry_limit,entry_limit};
    const auto x=divide(plus(index,capture),{1024.,1024.});
    const auto delta=divide(divide({4.,4.},plus({1.,1.},square(x))),{1024.,1024.});
    if(!increment(delta)||divide({1.,1.},{-1.,1.}).known()||divide({1.,1.},{0x1p-600,0x1p-600}).known())return 4;
    if(multiply({0x1p500,0x1p500},{0x1p500,0x1p500}).known()||increment({-entry_limit,entry_limit+1.}))return 5;
    std::printf("PASS %u sampled enclosure checks; midpoint increment bound [%.17g, %.17g]; zero/tiny divisor and overflow rejection\n",checks,delta.lo,delta.hi);
}
