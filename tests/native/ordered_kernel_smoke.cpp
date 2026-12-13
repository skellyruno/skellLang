#include "OrderedF32.hpp"
#include "OrderedF64.hpp"
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cmath>
int main(){
    std::uint32_t r=0x534b454c;
    auto next=[&](){r=r*1664525u+1013904223u;return r;};
    for(int i=0;i<200000;++i){
        const float a=float(int(next()%65537)-32768)/32768.f,b=float(int(next()%65537)-32768)/32768.f,c=float(next()%65537)/65536.f;
        const float expected=a+c*(b-a),actual=skelly_kernel_f32::sk_advance(a,b,c);
        if(std::memcmp(&expected,&actual,sizeof(float)))return 1;
        const double x=double(a),y=double(b),z=double(c);
        const double ref=x+z*(y-x),got=skelly_kernel_f64::sk_advance(x,y,z);
        if(std::memcmp(&ref,&got,sizeof(double)))return 2;
    }
    std::puts("PASS: 400000 ordered f32/f64 state transition comparisons");
}
