#pragma once
// Bounded scientific host runtime. Strict binary64 arithmetic; no global
// mutable state or external dependency. Not a general-purpose BLAS replacement.
#include <algorithm>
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

namespace skell::math {
using Numbers=std::vector<double>;
inline constexpr std::size_t max_elements=1048576;
inline double finite(double x){
    if(!std::isfinite(x))throw std::overflow_error("nonfinite mathematical result");
    return x;
}
inline void domain(const Numbers& x){
    if(x.size()>max_elements)throw std::length_error("math element budget");
    // Conservative range admits products and sums of a million elements.
    const double bound=std::ldexp(1.,400);
    for(double v:x)if(!std::isfinite(v)||std::abs(v)>bound)
        throw std::domain_error("math input outside finite domain");
}
inline double dot(const Numbers& a,const Numbers& b){
    if(a.size()!=b.size())throw std::invalid_argument("dot shape");
    domain(a);domain(b);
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
class BigUInt {
    static constexpr std::uint64_t base=1000000000ULL;
    static constexpr std::size_t max_limbs=512;
    std::vector<std::uint32_t> limbs_{0};
    void normalize(){while(limbs_.size()>1&&limbs_.back()==0)limbs_.pop_back();}
    bool zero() const noexcept{return limbs_.size()==1&&limbs_[0]==0;}
    int compare(const BigUInt& b) const noexcept{
        if(limbs_.size()!=b.limbs_.size())return limbs_.size()<b.limbs_.size()?-1:1;
        for(std::size_t i=limbs_.size();i-- >0;)if(limbs_[i]!=b.limbs_[i])return limbs_[i]<b.limbs_[i]?-1:1;
        return 0;
    }
    void subtract(const BigUInt& b){
        if(compare(b)<0)throw std::logic_error("unsigned subtraction");
        std::uint64_t borrow=0;
        for(std::size_t i=0;i<limbs_.size();++i){
            const auto term=borrow+(i<b.limbs_.size()?b.limbs_[i]:0u);
            const auto value=static_cast<std::uint64_t>(limbs_[i]);
            borrow=value<term?1:0;
            limbs_[i]=static_cast<std::uint32_t>(value+borrow*base-term);
        }
        normalize();
    }
    static BigUInt digit_product(const BigUInt& a,std::uint32_t digit){
        BigUInt r;r.limbs_.resize(a.limbs_.size()+1,0);
        std::uint64_t carry=0;
        for(std::size_t i=0;i<a.limbs_.size();++i){
            const auto v=static_cast<std::uint64_t>(a.limbs_[i])*digit+carry;
            r.limbs_[i]=static_cast<std::uint32_t>(v%base);carry=v/base;
        }
        r.limbs_.back()=static_cast<std::uint32_t>(carry);r.normalize();return r;
    }
    static BigUInt reduce(const std::vector<std::uint32_t>& digits,const BigUInt& modulus){
        if(modulus.zero())throw std::domain_error("zero modulus");
        BigUInt r;
        for(std::size_t i=digits.size();i-- >0;){
            r.limbs_.insert(r.limbs_.begin(),digits[i]);r.normalize();
            if(r.compare(modulus)<0)continue;
            // Each incoming digit needs at most one base-1e9 quotient digit.
            std::uint32_t lo=1,hi=static_cast<std::uint32_t>(base-1);
            while(lo<hi){
                const auto mid=lo+(hi-lo+1)/2;
                if(digit_product(modulus,mid).compare(r)<=0)lo=mid;
                else hi=mid-1;
            }
            r.subtract(digit_product(modulus,lo));
        }
        return r;
    }
    static std::vector<std::uint32_t> product(const BigUInt& a,const BigUInt& b){
        std::vector<std::uint32_t> out(a.limbs_.size()+b.limbs_.size(),0);
        for(std::size_t i=0;i<a.limbs_.size();++i){
            std::uint64_t carry=0;
            for(std::size_t j=0;j<b.limbs_.size();++j){
                const auto v=static_cast<std::uint64_t>(a.limbs_[i])*b.limbs_[j]+out[i+j]+carry;
                out[i+j]=static_cast<std::uint32_t>(v%base);carry=v/base;
            }
            out[i+b.limbs_.size()]=static_cast<std::uint32_t>(carry);
        }
        return out;
    }
public:
    BigUInt()=default;
    BigUInt(const BigUInt&)=default;
    BigUInt& operator=(const BigUInt&)=default;
    explicit BigUInt(std::string_view text){
        if(text.empty()||text.size()>9*max_limbs)throw std::length_error("integer digit budget");
        for(char c:text)if(c<'0'||c>'9')throw std::invalid_argument("unsigned decimal integer");
        limbs_.clear();
        for(std::size_t end=text.size();end;){
            const auto begin=end>9?end-9:0;
            std::uint32_t v=0;
            for(std::size_t i=begin;i<end;++i)v=v*10u+static_cast<std::uint32_t>(text[i]-'0');
            limbs_.push_back(v);end=begin;
        }
        normalize();
    }
    std::string decimal() const{
        std::string s=std::to_string(limbs_.back());
        for(std::size_t i=limbs_.size()-1;i-- >0;){
            auto part=std::to_string(limbs_[i]);s.append(9-part.size(),'0');s+=part;
        }
        return s;
    }
    BigUInt operator+(const BigUInt& other) const{
        BigUInt r;const auto n=std::max(limbs_.size(),other.limbs_.size());
        r.limbs_.assign(n,0);std::uint64_t carry=0;
        for(std::size_t i=0;i<n;++i){
            const auto value=carry+(i<limbs_.size()?limbs_[i]:0u)+(i<other.limbs_.size()?other.limbs_[i]:0u);
            r.limbs_[i]=static_cast<std::uint32_t>(value%base);carry=value/base;
        }
        if(carry){if(n==max_limbs)throw std::length_error("integer result budget");r.limbs_.push_back(static_cast<std::uint32_t>(carry));}
        return r;
    }
    // Public-data modular arithmetic; not constant-time, not for private keys.
    BigUInt operator%(const BigUInt& modulus) const{return reduce(limbs_,modulus);}
    BigUInt multiply_mod(const BigUInt& other,const BigUInt& modulus) const{
        if(modulus.zero())throw std::domain_error("zero modulus");
        const auto a=*this%modulus,b=other%modulus;
        return reduce(product(a,b),modulus);
    }
    BigUInt power_mod(std::uint32_t exponent,const BigUInt& modulus) const{
        BigUInt r=BigUInt("1")%modulus,a=*this%modulus;
        while(exponent){
            if(exponent&1u)r=r.multiply_mod(a,modulus);
            exponent>>=1;
            if(exponent)a=a.multiply_mod(a,modulus);
        }
        return r;
    }
    BigUInt operator*(const BigUInt& other) const{
        if((limbs_.size()==1&&!limbs_[0])||(other.limbs_.size()==1&&!other.limbs_[0]))return {};
        const auto n=limbs_.size()+other.limbs_.size();
        if(n>max_limbs+1)throw std::length_error("integer product budget");
        BigUInt r;r.limbs_.assign(n,0);
        for(std::size_t i=0;i<limbs_.size();++i){
            std::uint64_t carry=0;
            for(std::size_t j=0;j<other.limbs_.size();++j){
                const auto v=static_cast<std::uint64_t>(limbs_[i])*other.limbs_[j]+r.limbs_[i+j]+carry;
                r.limbs_[i+j]=static_cast<std::uint32_t>(v%base);carry=v/base;
            }
            r.limbs_[i+other.limbs_.size()]=static_cast<std::uint32_t>(carry);
        }
        r.normalize();if(r.limbs_.size()>max_limbs)throw std::length_error("integer result budget");
        return r;
    }
};
}
