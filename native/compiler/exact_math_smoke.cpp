#include "../runtime/scientific.h"
#include "../runtime/finite_field.h"
#include <cstdio>
using skell::math::BigUInt;
using skell::math::gf256_multiply;
using skell::math::gf256_inverse;
int main(){
    for(unsigned a=0;a<256;++a)for(unsigned b=0;b<256;++b){
        unsigned p=0;
        for(unsigned j=0;j<8;++j)if(b&(1u<<j))p^=a<<j;
        for(int j=14;j>=8;--j)if(p&(1u<<j))p^=0x11bu<<(j-8);
        if(gf256_multiply(static_cast<std::uint8_t>(a),static_cast<std::uint8_t>(b))!=p)return 1;
    }
    for(unsigned a=1;a<256;++a){
        const auto x=static_cast<std::uint8_t>(a);
        if(gf256_multiply(x,gf256_inverse(x))!=1)return 2;
    }
    const BigUInt m("1000000007");
    std::uint64_t seed=12345678;
    for(unsigned i=0;i<1000;++i){
        seed=seed*6364136223846793005ULL+1;
        const auto a=seed%1000000007ULL;
        seed=seed*6364136223846793005ULL+1;
        const auto b=seed%1000000007ULL;
        if(BigUInt(std::to_string(a)).multiply_mod(BigUInt(std::to_string(b)),m).decimal()!=std::to_string(a*b%1000000007ULL))return 3;
    }
    // (10^4608-2)^2 mod (10^4608-1) = 1; intermediate exceeds
    // public BigUInt digit limit. Also tests a full-width remainder.
    const std::string digits(4608,'9');
    auto previous=digits;previous.back()='8';
    const BigUInt huge(digits),almost(previous);
    if(almost.multiply_mod(almost,huge).decimal()!="1"||
       almost.power_mod(3,huge).decimal()!=previous||
       (huge%huge).decimal()!="0"||
       BigUInt("4").power_mod(13,BigUInt("497")).decimal()!="445"||
       BigUInt("99").power_mod(0,BigUInt("1")).decimal()!="0")return 4;
    bool reject=false;try{(void)(huge%BigUInt());}catch(const std::domain_error&){reject=true;}
    if(!reject)return 5;
    std::puts("PASS: exhaustive GF(256), inverses, 1000 modular products, full-width 4608-digit modular arithmetic");
}
