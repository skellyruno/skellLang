#pragma once
// Bounded move-only host values. Not a general language borrow checker;
// no raw mutable views or shared ownership. Control/application thread only.
#include "numbers.h"
#include <cmath>
#include <string>
#include <string_view>
#include <utility>
namespace skell::runtime {
class OwnedNumbers {
    Numbers data_;
    static constexpr std::size_t limit_=1048576;
    static void finite(double x){if(!std::isfinite(x))throw std::invalid_argument("nonfinite number");}
    static void bound(std::size_t n){if(n>limit_)throw std::length_error("number collection budget");}
public:
    OwnedNumbers()=default;
    explicit OwnedNumbers(std::size_t size,double initial=0){bound(size);finite(initial);data_.assign(size,initial);}
    OwnedNumbers(const OwnedNumbers&)=delete;
    OwnedNumbers& operator=(const OwnedNumbers&)=delete;
    OwnedNumbers(OwnedNumbers&& other) noexcept {data_.swap(other.data_);}
    OwnedNumbers& operator=(OwnedNumbers&& other) noexcept {
        if(this!=&other){Numbers empty;data_.swap(empty);data_.swap(other.data_);}return *this;
    }
    std::size_t size() const noexcept{return data_.size();}
    double at(std::size_t i) const{return data_.at(i);}
    void set(std::size_t i,double value){finite(value);data_.at(i)=value;}
    void append(double value){finite(value);bound(data_.size()+1);data_.push_back(value);}
    void resize(std::size_t size,double initial=0){bound(size);finite(initial);data_.resize(size,initial);}
    // Stage the result separately. No partially published value if a C++
    // callback throws or produces nonfinite data. Native fatal traps remain
    // fatal and are not recoverable exceptions.
    OwnedNumbers mapped(WorkerPool& pool,UnaryBatch kernel,std::size_t grain=262144) const {
        OwnedNumbers result;
        map_unary(pool,result.data_,data_,kernel,grain);
        for(double value:result.data_)finite(value);
        return result;
    }
};
class OwnedText {
    std::string data_;
    std::size_t scalars_=0;
    static constexpr std::size_t limit_=1048576;
    static std::size_t validate(std::string_view value){
        std::size_t count=0,i=0;
        while(i<value.size()){
            const unsigned char c=static_cast<unsigned char>(value[i++]);
            unsigned code=c,extra=0,min=0;
            if(c>=0x80){
                if(c>=0xc2&&c<=0xdf){code=c&31;extra=1;min=0x80;}
                else if(c>=0xe0&&c<=0xef){code=c&15;extra=2;min=0x800;}
                else if(c>=0xf0&&c<=0xf4){code=c&7;extra=3;min=0x10000;}
                else throw std::invalid_argument("invalid UTF-8");
                while(extra--){
                    if(i>=value.size())throw std::invalid_argument("truncated UTF-8");
                    const unsigned char b=static_cast<unsigned char>(value[i++]);
                    if((b&0xc0)!=0x80)throw std::invalid_argument("invalid UTF-8");
                    code=(code<<6)|(b&63);
                }
                if(code<min||code>0x10ffff||(code>=0xd800&&code<=0xdfff))throw std::invalid_argument("invalid Unicode scalar");
            }
            ++count;
        }
        return count;
    }
public:
    OwnedText()=default;
    explicit OwnedText(std::string_view value){append(value);}
    OwnedText(const OwnedText&)=delete;
    OwnedText& operator=(const OwnedText&)=delete;
    OwnedText(OwnedText&& other) noexcept:scalars_(std::exchange(other.scalars_,0)){data_.swap(other.data_);}
    OwnedText& operator=(OwnedText&& other) noexcept{
        if(this!=&other){std::string empty;data_.swap(empty);data_.swap(other.data_);scalars_=std::exchange(other.scalars_,0);}return *this;
    }
    std::size_t bytes() const noexcept{return data_.size();}
    std::size_t scalars() const noexcept{return scalars_;}
    std::string copy() const{return data_;}
    void append(std::string_view value){
        if(value.size()>limit_-data_.size())throw std::length_error("text budget");
        const auto count=validate(value);
        data_.append(value);scalars_+=count;
    }
};
}
