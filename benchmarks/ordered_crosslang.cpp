#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
extern "C" void cpp_kernel(float*,const float*,const float*,std::size_t) noexcept;
extern "C" void lang_kernel(float*,const float*,const float*,std::size_t) noexcept;
extern "C" void lang_array(float*,const float*,const float*,std::size_t) noexcept;
extern "C" void lang_wide(float*,const float*,const float*,std::size_t) noexcept;
extern "C" void rust_kernel(float*,const float*,const float*,std::size_t) noexcept;
using Kernel=void(*)(float*,const float*,const float*,std::size_t) noexcept;
using Clock=std::chrono::steady_clock;
static bool exact(const std::vector<float>& a,const std::vector<float>& b){
    return a.size()==b.size()&&!std::memcmp(a.data(),b.data(),a.size()*sizeof(float));
}
int main(){
    const Kernel kernels[]{cpp_kernel,lang_kernel,rust_kernel,lang_array,lang_wide};
    std::uint32_t rng=0x534b454cu;
    auto next=[&](){rng=rng*1664525u+1013904223u;return rng;};
    for(std::size_t n:{60u,257u,4096u}){
        std::vector<float> initial(n),a(n),b(n),c(n);
        for(std::size_t i=0;i<n;++i){
            initial[i]=float(int(next()%65537)-32768)/32768.f;
            a[i]=float(int(next()%65537)-32768)/32768.f;
            b[i]=float(int(next()%65537)-32768)/32768.f;
            c[i]=float(next()%8193+1)/16384.f;
        }
        std::array<std::vector<float>,5> out{initial,initial,initial,initial,initial};
        for(int j=0;j<256;++j){
            for(int k=0;k<5;++k)kernels[k](out[k].data(),(j%2?a:b).data(),c.data(),n);
            if(!exact(out[0],out[1])||!exact(out[0],out[2])||!exact(out[0],out[3])||!exact(out[0],out[4]))return 1;
        }
        const int iterations=n<512?16384:2048;
        std::array<std::array<double,7>,5> times{};
        std::vector<float> expected;
        for(int trial=0;trial<7;++trial){
            for(int i=0;i<5;++i){
                const int k=(i+trial)%5;out[k]=initial;
                const auto start=Clock::now();
                for(int j=0;j<iterations;++j)kernels[k](out[k].data(),(j%2?a:b).data(),c.data(),n);
                const double ns=std::chrono::duration<double,std::nano>(Clock::now()-start).count()/double(iterations*n);
                if(!std::isfinite(ns)||ns<=0.)return 2;
                times[k][trial]=ns;
                if(trial==0&&i==0)expected=out[k];
                if(!exact(expected,out[k]))return 3;
            }
        }
        for(auto& t:times)std::sort(t.begin(),t.end());
        std::printf("Cross-language lanes=%zu C++=%.6f SkellLang=%.6f Rust=%.6f SkellLang-array=%.6f SkellLang-wide=%.6f ns/state update; identical output\n",n,times[0][3],times[1][3],times[2][3],times[3][3],times[4][3]);
    }
}
