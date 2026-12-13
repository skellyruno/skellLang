#include "OrderedF32.hpp"
#include "OrderedF32Array.hpp"
#include <array>
#include <cstdint>
#include <cstring>
#include <cstdio>
int main(){
    std::array<float,263> a{},b{},c{},x{};
    std::uint32_t r=0x534b454cu;
    auto next=[&](){r=r*1664525u+1013904223u;return r;};
    std::size_t compared=0, uniformCompared=0;
    for(unsigned j=0;j<1024;++j){
        const auto n=std::size_t(j%257);
        const auto off=std::size_t(j%7);
        for(std::size_t i=0;i<a.size();++i){
            a[i]=float(int(next()%65537)-32768)/32768.f;
            b[i]=float(int(next()%65537)-32768)/32768.f;
            c[i]=float(next()%65537)/65536.f;
            if(j%7==0)a[i]=-0.f;
        }
        x=a;
        for(std::size_t i=off;i<off+n;++i)x[i]=skelly_kernel_f32::sk_advance(x[i],b[i],c[i]);
        skelly_kernel_f32_array::sk_advance_array(a.data()+off,b.data()+off,c.data()+off,n);
        if(std::memcmp(a.data(),x.data(),sizeof(a)))return 1;
        compared+=n;
        x=a;
        for(std::size_t i=off;i<off+n;++i)x[i]=skelly_kernel_f32::sk_advance(x[i],b[i],c[i]);
        skelly_kernel_f32_array::sk_advance_array_wide(a.data()+off,b.data()+off,c.data()+off,n);
        if(std::memcmp(a.data(),x.data(),sizeof(a)))return 3;
        // Test a held scalar coefficient, including signed zero and tails.
        const float held=j%7==0 ? -0.f : c[off];
        x=a;
        for(std::size_t i=off;i<off+n;++i)x[i]=skelly_kernel_f32::sk_advance(x[i],b[i],held);
        skelly_kernel_f32_array::sk_advance_array_uniform_last(a.data()+off,b.data()+off,held,n);
        if(std::memcmp(a.data(),x.data(),sizeof(a)))return 2;
        uniformCompared+=n;
        x=a;
        for(std::size_t i=off;i<off+n;++i)x[i]=skelly_kernel_f32::sk_advance(x[i],b[i],held);
        skelly_kernel_f32_array::sk_advance_array_wide_uniform_last(a.data()+off,b.data()+off,held,n);
        if(std::memcmp(a.data(),x.data(),sizeof(a)))return 4;
    }
    skelly_kernel_f32_array::sk_advance_array(nullptr,nullptr,nullptr,0);
    skelly_kernel_f32_array::sk_advance_array_uniform_last(nullptr,nullptr,-0.f,0);
    skelly_kernel_f32_array::sk_advance_array_wide(nullptr,nullptr,nullptr,0);
    skelly_kernel_f32_array::sk_advance_array_wide_uniform_last(nullptr,nullptr,-0.f,0);
    std::printf("Explicit ordered SIMD lanes: %zu\n",skelly_kernel_f32wide::lanes);
    std::printf("PASS: %zu ordered array and %zu uniform-control updates; untouched tails and offsets\n",compared,uniformCompared);
}
