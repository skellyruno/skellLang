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
public:
    explicit AffineJump(Affine64 map){
        for(std::size_t k=0;k<64;++k){
            std::size_t i=0;while(i<unique_.size()&&!(unique_[i]==map))++i;
            if(i<unique_.size()){
                const auto period=k-i;for(std::size_t j=k;j<64;++j)index_[j]=index_[i+(j-i)%period];break;
            }
            unique_.push_back(map);index_[k]=i;map=map.squared();
        }
    }
    std::size_t distinct_powers()const noexcept{return unique_.size();}
    const Affine64& power(std::size_t k)const{if(k>=64)throw std::out_of_range("GF2 power");return unique_[index_[k]];}
    std::uint64_t jump(std::uint64_t n,std::uint64_t x)const noexcept{
        for(std::size_t k=0;n;++k,n>>=1)if(n&1)x=unique_[index_[k]].apply(x);
        return x;
    }
};
}
