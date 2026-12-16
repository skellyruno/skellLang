#pragma once
#include "affine_gf2.h"
namespace skell::genesis {
// Opt-in prepared byte tables. Exact GF(2) decomposition; bounded by 64 tables.
class AffineTable {
    using U=std::uint64_t;
    using Table=std::array<U,8*256>;
    AffineJump plan_;
    std::vector<Table> tables_;
    std::array<std::size_t,64> index_{};
    U identity_=0,constant_=0;
public:
    explicit AffineTable(Affine64 f):plan_(f){
        for(std::size_t k=0;k<64;++k){
            const auto& p=plan_.power(k);const U bit=U(1)<<k;
            if(p.identity()){identity_|=bit;continue;}
            if(p.constant()){constant_|=bit;continue;}
            std::size_t j=0;
            for(;j<k;++j)if(&p==&plan_.power(j))break;
            if(j<k){index_[k]=index_[j];continue;}
            index_[k]=tables_.size();tables_.emplace_back();auto& t=tables_.back();
            for(std::size_t b=0;b<8;++b)for(unsigned v=1;v<256;++v){
                unsigned bitno=0;while(!(v&(1u<<bitno)))++bitno;
                t[b*256+v]=t[b*256+(v&(v-1))]^p.columns[b*8+bitno];
            }
        }
    }
    std::size_t table_bytes()const noexcept{return tables_.capacity()*sizeof(Table);}
    U jump(U n,U x)const noexcept{
        if(n&constant_)return plan_.jump(n,x);
        n&=~identity_;
        for(std::size_t k=0;n;++k,n>>=1)if(n&1){
            const auto& t=tables_[index_[k]];
            U y=plan_.power(k).bias;
            for(std::size_t b=0;b<8;++b)y^=t[b*256+((x>>(b*8))&255)];
            x=y;
        }
        return x;
    }
};
}
