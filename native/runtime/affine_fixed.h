#pragma once
#include "affine_gf2.h"
namespace skell::genesis {
// Specialize a fixed iteration count once; exact affine composition.
// No executable memory or allocations during apply.
inline Affine64 specialize(const AffineJump& plan,std::uint64_t count){
    Affine64 out;for(std::size_t j=0;j<64;++j)out.columns[j]=std::uint64_t(1)<<j;
    for(std::size_t k=0;count;++k,count>>=1)if(count&1){
        const auto& p=plan.power(k);out.bias=p.apply(out.bias);
        for(auto& col:out.columns)col=p.linear(col);
    }
    return out;
}
class FixedAffine {
    Affine64 op_;
    std::array<std::uint64_t,8*256> table_{};
    bool identity_,constant_;
public:
    FixedAffine(const AffineJump& p,std::uint64_t n):op_(specialize(p,n)),identity_(op_.identity()),constant_(op_.constant()){
        if(identity_||constant_)return;
        for(std::size_t b=0;b<8;++b)for(unsigned v=1;v<256;++v){unsigned j=0;while(!(v&(1u<<j)))++j;table_[b*256+v]=table_[b*256+(v&(v-1))]^op_.columns[b*8+j];}
    }
    std::uint64_t apply(std::uint64_t x)const noexcept{
        if(identity_)return x;
        if(constant_)return op_.bias;
        auto y=op_.bias;for(std::size_t b=0;b<8;++b)y^=table_[b*256+((x>>(b*8))&255)];return y;
    }
};
}
