#include "OrderedF32.hpp"
#include "OrderedF32x4.hpp"
#include "OrderedF32Array.hpp"
#include <cstddef>
extern "C" void cpp_kernel(float* __restrict state,const float* __restrict target,const float* __restrict coeff,std::size_t n) noexcept {
    for(std::size_t i=0;i<n;++i)state[i]=state[i]+coeff[i]*(target[i]-state[i]);
}
extern "C" void lang_kernel(float* __restrict state,const float* __restrict target,const float* __restrict coeff,std::size_t n) noexcept {
    namespace v=skelly_kernel_f32x4;
    std::size_t i=0;
    for(;n-i>=4;i+=4)v::store(state+i,v::sk_advance(v::load(state+i),v::load(target+i),v::load(coeff+i)));
    for(;i<n;++i)state[i]=skelly_kernel_f32::sk_advance(state[i],target[i],coeff[i]);
}

extern "C" void lang_array(float* __restrict state,const float* __restrict target,const float* __restrict coeff,std::size_t n) noexcept {
    skelly_kernel_f32_array::sk_advance_array(state,target,coeff,n);
}

extern "C" void lang_wide(float* __restrict state,const float* __restrict target,const float* __restrict coeff,std::size_t n) noexcept {
    skelly_kernel_f32_array::sk_advance_array_wide(state,target,coeff,n);
}
