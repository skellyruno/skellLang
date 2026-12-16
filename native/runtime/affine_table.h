#pragma once
#include "affine_gf2.h"
#include <memory>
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
    static std::size_t required_bytes(const AffineJump& plan){
        std::size_t count=0;
        for(std::size_t k=0;k<64;++k){const auto& p=plan.power(k);if(p.identity()||p.constant())continue;
            std::size_t j=0;for(;j<k;++j)if(&p==&plan.power(j))break;if(j==k)++count;}
        return count*sizeof(Table);
    }
    explicit AffineTable(Affine64 f):plan_(f){
        // Exact-size allocation avoids implementation-specific vector growth
        // (MSVC previously over-allocated beyond the 64-table budget).
        tables_.resize(required_bytes(plan_)/sizeof(Table));std::size_t next=0;
        for(std::size_t k=0;k<64;++k){
            const auto& p=plan_.power(k);const U bit=U(1)<<k;
            if(p.identity()){identity_|=bit;continue;}
            if(p.constant()){constant_|=bit;continue;}
            std::size_t j=0;
            for(;j<k;++j)if(&p==&plan_.power(j))break;
            if(j<k){index_[k]=index_[j];continue;}
            index_[k]=next++;auto& t=tables_[index_[k]];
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
// Explicit workload policy: never allocate lookup tables over the caller's
// budget or below its chosen amortization threshold. No timing guarantee.
class AdaptiveAffine {
    AffineJump base_;std::unique_ptr<AffineTable> table_;
public:
    AdaptiveAffine(Affine64 f,std::size_t bytes,std::size_t expected_calls,std::size_t minimum_calls):base_(f){
        const auto required=AffineTable::required_bytes(base_);
        if(required&&required<=bytes&&expected_calls>=minimum_calls)table_=std::make_unique<AffineTable>(f);
    }
    bool prepared()const noexcept{return bool(table_);}
    std::uint64_t jump(std::uint64_t n,std::uint64_t x)const noexcept{return table_?table_->jump(n,x):base_.jump(n,x);}
};
}
