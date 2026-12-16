#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
#include <vector>
#include <stdexcept>
namespace skell::genesis {
// General affine maps on 64 bits: f(x)=M*x XOR b over GF(2).
struct Affine64 {
    std::array<std::uint64_t,64> columns{};
    std::uint64_t bias=0;
    std::uint64_t linear(std::uint64_t x)const noexcept{
        std::uint64_t y=0;
        for(std::size_t i=0;x;++i,x>>=1)if(x&1)y^=columns[i];
        return y;
    }
    std::uint64_t apply(std::uint64_t x)const noexcept{return linear(x)^bias;}
    bool operator==(const Affine64& o)const noexcept{return bias==o.bias&&columns==o.columns;}
    bool identity()const noexcept{if(bias)return false;for(std::size_t i=0;i<64;++i)if(columns[i]!=(std::uint64_t(1)<<i))return false;return true;}
    bool constant()const noexcept{for(auto v:columns)if(v)return false;return true;}
    Affine64 squared()const noexcept{
        Affine64 out;out.bias=apply(bias);
        for(std::size_t i=0;i<64;++i)out.columns[i]=linear(columns[i]);
        return out;
    }
};
// Discover repeated square operators; reuse exact equal maps. A finite
// prefix of 64 powers covers every uint64 iteration count. No heuristic.
class AffineJump {
    std::vector<Affine64> unique_;
    std::array<std::size_t,64> index_{};
    std::uint64_t identity_mask_=0,constant_mask_=0;
public:
    explicit AffineJump(Affine64 map){
        for(std::size_t k=0;k<64;++k){
            std::size_t i=0;while(i<unique_.size()&&!(unique_[i]==map))++i;
            if(i<unique_.size()){
                const auto period=k-i;for(std::size_t j=k;j<64;++j)index_[j]=index_[i+(j-i)%period];break;
            }
            unique_.push_back(map);index_[k]=i;map=map.squared();
        }
        for(std::size_t k=0;k<64;++k){const auto& op=unique_[index_[k]];if(op.identity())identity_mask_|=std::uint64_t(1)<<k;if(op.constant())constant_mask_|=std::uint64_t(1)<<k;}
    }
    std::size_t distinct_powers()const noexcept{return unique_.size();}
    const Affine64& power(std::size_t k)const{if(k>=64)throw std::out_of_range("GF2 power");return unique_[index_[k]];}
    std::uint64_t jump(std::uint64_t n,std::uint64_t x)const noexcept{
        // Powers of the same affine map commute. A selected constant power
        // fixes its output under every other power; return it immediately.
        if(n&constant_mask_){for(std::size_t k=0;k<64;++k)if((n&constant_mask_)>>k&1)return unique_[index_[k]].bias;}
        n&=~identity_mask_;
        for(std::size_t k=0;n;++k,n>>=1)if(n&1)x=unique_[index_[k]].apply(x);
        return x;
    }
};
}
