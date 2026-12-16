#include <cstdint>
#include <cmath>
extern "C" double sk_sumword(double,double);
extern "C" double sk_productword(double,double);
extern "C" double sk_rotate(double,double);
extern "C" double sk_mixbits(double,double);
extern "C" double sk_reading(double);
extern "C" double sk_import_calibrate(double x,double y){return x*y;}

int main(){
    if(sk_reading(20.5)!=42)return 1;
    std::uint32_t seed=7;
    for(int i=0;i<10000;++i){
        const auto x=seed;
        seed=seed*1664525u+1013904223u;
        const auto y=seed;
        if(sk_sumword(x,y)!=x+y||sk_productword(x,y)!=x*y||sk_mixbits(x,y)!=(x^y))return 2;
        if(sk_rotate(x,y)!=((x<<(y&31))|(x>>((0u-y)&31))))return 3;
    }
}
