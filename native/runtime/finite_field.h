#pragma once
#include <cstdint>
#include <stdexcept>
namespace skell::math {
// GF(2^8), x^8+x^4+x^3+x+1. Public mathematical inputs only.
// No compiler/architecture side-channel qualification is asserted.
inline std::uint8_t gf256_multiply(std::uint8_t a,std::uint8_t b) noexcept{
    unsigned x=a,y=b,z=0;
    for(unsigned i=0;i<8;++i){
        if(y&1u)z^=x;
        const bool top=(x&128u)!=0;
        x=(x<<1)&255u;if(top)x^=0x1bu;
        y>>=1;
    }
    return static_cast<std::uint8_t>(z);
}
inline std::uint8_t gf256_inverse(std::uint8_t x){
    if(!x)throw std::domain_error("zero has no field inverse");
    unsigned power=254;std::uint8_t r=1;
    while(power){if(power&1u)r=gf256_multiply(r,x);x=gf256_multiply(x,x);power>>=1;}
    return r;
}
}
