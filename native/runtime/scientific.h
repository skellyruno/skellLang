#pragma once
// Bounded scientific host runtime. Strict binary64 arithmetic; no global
// mutable state or external dependency. Not a general-purpose BLAS replacement.
#include <algorithm>
#if defined(_M_X64) || defined(__x86_64__)
#include <emmintrin.h>
#endif
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include "worker_pool.h"
#include "../compiler/exact_integer.h"

namespace skell::math {
using Numbers=std::vector<double>;
inline constexpr std::size_t max_elements=1048576;
inline double finite(double x){
    if(!std::isfinite(x))throw std::overflow_error("nonfinite mathematical result");
    return x;
}
inline bool bounded_values(const Numbers& x,double bound) noexcept{
    std::size_t i=0;
#if defined(_M_X64) || defined(__x86_64__)
    const auto limit=_mm_set1_pd(bound),sign=_mm_set1_pd(-0.);
    auto ok=_mm_castsi128_pd(_mm_set1_epi32(-1));
    for(;i+2<=x.size();i+=2){
        const auto v=_mm_andnot_pd(sign,_mm_loadu_pd(x.data()+i));
        ok=_mm_and_pd(ok,_mm_cmple_pd(v,limit));
    }
    if(_mm_movemask_pd(ok)!=3)return false;
#endif
    for(;i<x.size();++i)if(!(std::abs(x[i])<=bound))return false;
    return true;
}
inline void domain(const Numbers& x){
    if(x.size()>max_elements)throw std::length_error("math element budget");
    // Conservative range admits products and sums of a million elements.
    const double bound=std::ldexp(1.,400);
    if(!bounded_values(x,bound))
        throw std::domain_error("math input outside finite domain");
}
inline double dot(const Numbers& a,const Numbers& b){
    if(a.size()!=b.size())throw std::invalid_argument("dot shape");
    domain(a);
    if(&a!=&b)domain(b);
    double sum=0,correction=0;
    for(std::size_t i=0;i<a.size();++i){
        const double v=a[i]*b[i],next=sum+v;
        correction+=std::abs(sum)>=std::abs(v)?(sum-next)+v:(v-next)+sum;
        sum=next;
    }
    return finite(sum+correction);
}
struct Statistics {std::size_t count;double mean,variance,minimum,maximum;};
inline Statistics statistics(const Numbers& values){
    if(values.empty())throw std::invalid_argument("empty statistics");
    domain(values);
    double mean=0,m2=0,lo=values[0],hi=lo;std::size_t n=0;
    for(double v:values){
        ++n;const double d=v-mean;
        mean+=d/static_cast<double>(n);m2+=d*(v-mean);
        lo=std::min(lo,v);hi=std::max(hi,v);
    }
    return {n,finite(mean),finite(std::max(0.,m2/static_cast<double>(n))),lo,hi};
}
inline std::size_t matrix_size(std::size_t rows,std::size_t cols){
    if(!rows||!cols||rows>1024||cols>1024||rows>max_elements/cols)
        throw std::length_error("matrix shape budget");
    return rows*cols;
}
inline void matrix_domain(const Numbers& a,const Numbers& b,std::size_t rows,std::size_t inner,std::size_t cols){
    const auto out_size=matrix_size(rows,cols);
    if(a.size()!=matrix_size(rows,inner)||b.size()!=matrix_size(inner,cols))
        throw std::invalid_argument("matrix input shape");
    if(out_size>134217728/inner)throw std::length_error("matrix operation budget");
    domain(a);domain(b);
}
inline void matrix_rows(const double* a,const double* b,double* out,std::size_t begin,
                        std::size_t end,std::size_t inner,std::size_t cols) noexcept{
    // Each worker owns disjoint rows. Each output element sees k in
    // increasing order. Column loops expose independent SIMD lanes.
    constexpr std::size_t tile=32;
    for(std::size_t ii=begin;ii<end;ii+=tile)
        for(std::size_t kk=0;kk<inner;kk+=tile)
            for(std::size_t jj=0;jj<cols;jj+=tile)
                for(std::size_t i=ii;i<std::min(end,ii+tile);++i)
                    for(std::size_t k=kk;k<std::min(inner,kk+tile);++k){
                        const double v=a[i*inner+k];
                        for(std::size_t j=jj;j<std::min(cols,jj+tile);++j)
                            out[i*cols+j]+=v*b[k*cols+j];
                    }
}
inline Numbers matmul(const Numbers& a,const Numbers& b,std::size_t rows,std::size_t inner,std::size_t cols){
    matrix_domain(a,b,rows,inner,cols);Numbers out(rows*cols,0.);
    matrix_rows(a.data(),b.data(),out.data(),0,rows,inner,cols);return out;
}
inline Numbers matmul(runtime::WorkerPool& pool,const Numbers& a,const Numbers& b,std::size_t rows,std::size_t inner,std::size_t cols){
    matrix_domain(a,b,rows,inner,cols);Numbers out(rows*cols,0.);
    // Avoid scheduling overhead for small products. No new threads per call.
    const auto work=rows*inner*cols;
    const auto workers=std::min({pool.size(),rows,std::max<std::size_t>(1,work/262144)});
    const auto run=[&](std::size_t i){
        const auto begin=rows*i/workers,end=rows*(i+1)/workers;
        matrix_rows(a.data(),b.data(),out.data(),begin,end,inner,cols);
    };
    if(workers==1)run(0);else pool.dispatch(workers,run);
    return out;
}
// Partial pivoting; conservative near-singular rejection rather than
// returning unreliable answers. Inputs copied, output only on success.
inline Numbers solve(const Numbers& matrix,const Numbers& rhs,std::size_t n){
    if(n>256||matrix.size()!=matrix_size(n,n)||rhs.size()!=n)
        throw std::invalid_argument("linear solve shape");
    domain(matrix);domain(rhs);
    Numbers a=matrix,b=rhs;
    double scale=0;for(double v:a)scale=std::max(scale,std::abs(v));
    if(scale==0)throw std::domain_error("singular matrix");
    const double threshold=std::numeric_limits<double>::epsilon()*static_cast<double>(n)*scale;
    for(std::size_t k=0;k<n;++k){
        std::size_t pivot=k;
        for(std::size_t i=k+1;i<n;++i)if(std::abs(a[i*n+k])>std::abs(a[pivot*n+k]))pivot=i;
        if(std::abs(a[pivot*n+k])<=threshold)throw std::domain_error("singular or ill-scaled matrix");
        if(pivot!=k){
            for(std::size_t j=k;j<n;++j)std::swap(a[k*n+j],a[pivot*n+j]);
            std::swap(b[k],b[pivot]);
        }
        for(std::size_t i=k+1;i<n;++i){
            const double factor=a[i*n+k]/a[k*n+k];a[i*n+k]=0;
            for(std::size_t j=k+1;j<n;++j)a[i*n+j]=finite(a[i*n+j]-factor*a[k*n+j]);
            b[i]=finite(b[i]-factor*b[k]);
        }
    }
    Numbers x(n);
    for(std::size_t i=n;i-- >0;){
        double v=b[i];
        for(std::size_t j=i+1;j<n;++j)v=finite(v-a[i*n+j]*x[j]);
        x[i]=finite(v/a[i*n+i]);
    }
    return x;
}
using Complex=std::complex<double>;
class FFTPlan {
    std::size_t n_;
    std::vector<std::size_t> reversal_;
    std::vector<Complex> twiddles_;
    static std::size_t checked_size(std::size_t n){
        if(!n||n>65536||(n&(n-1)))throw std::invalid_argument("FFT requires bounded power of two");
        return n;
    }
public:
    explicit FFTPlan(std::size_t n):n_(checked_size(n)),reversal_(n_),twiddles_(n_/2){
        for(std::size_t i=1;i<n_;++i)reversal_[i]=(reversal_[i>>1]>>1)|((i&1)*(n_/2));
        const double pi=std::acos(-1.);
        for(std::size_t i=0;i<n_/2;++i){
            const double phase=-2*pi*static_cast<double>(i)/static_cast<double>(n_);
            twiddles_[i]={std::cos(phase),std::sin(phase)};
        }
    }
    std::size_t size() const noexcept{return n_;}
    // No allocation or exceptions; preflight before changing any samples.
    // A plan is immutable; concurrent use needs independent data buffers.
    bool execute(std::vector<Complex>& data,bool inverse=false) const noexcept{
        if(data.size()!=n_)return false;
        const double bound=std::ldexp(1.,400);
        for(const auto& v:data)if(!std::isfinite(v.real())||!std::isfinite(v.imag())||
                                 std::abs(v.real())>bound||std::abs(v.imag())>bound)return false;
        for(std::size_t i=0;i<n_;++i)if(i<reversal_[i])std::swap(data[i],data[reversal_[i]]);
        for(std::size_t length=2;length<=n_;length*=2){
            const auto half=length/2,stride=n_/length;
            for(std::size_t start=0;start<n_;start+=length)
                for(std::size_t j=0;j<half;++j){
                    const auto w=inverse?std::conj(twiddles_[j*stride]):twiddles_[j*stride];
                    const auto u=data[start+j],v=data[start+j+half]*w;
                    data[start+j]=u+v;data[start+j+half]=u-v;
                }
        }
        if(inverse)for(auto& v:data)v/=static_cast<double>(n_);
        return true;
    }
};
// Bounded exact nonnegative integer arithmetic, base 10^9 limbs.
// Not constant-time; never use for secret cryptographic arithmetic.

}
