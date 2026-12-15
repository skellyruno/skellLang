#pragma once
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace skell::math {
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
    bool is_zero() const noexcept{return zero();}
    bool operator<(const BigUInt& other) const noexcept{return compare(other)<0;}
    bool operator==(const BigUInt& other) const noexcept{return compare(other)==0;}
    BigUInt operator-(const BigUInt& other) const{BigUInt r=*this;r.subtract(other);return r;}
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
