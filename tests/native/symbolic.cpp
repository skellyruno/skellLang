#include <cstdint>
#include <cstdio>
#include <cstring>
using U=std::uint64_t;
extern "C" U sk_cancellation(U,U,U);
extern "C" U sk_factorized(U,U,U,U);
extern "C" U sk_coefficient(U);
extern "C" U sk_recurrence(U,U,U,U,double);
extern "C" U sk_zeroeffect(U,U);
extern "C" U sk_checkedpack(double);
extern "C" U sk_nonadditive(U,U,double);
extern "C" U sk_largeconst();
extern "C" U sk_affine(U,U,U,double);
extern "C" U sk_nonlinear(U,double);
extern "C" U sk_wideaffine(U,U,U,double);
extern "C" U sk_cancelwide(U,U,U);
extern "C" U sk_wrapped();
extern "C" U sk_wideprogress(U,double);
int main(int argc,char** argv){
    if(argc==2){
        if(std::strcmp(argv[1],"div")==0)(void)sk_zeroeffect(1,0);
        else if(std::strcmp(argv[1],"pack")==0)(void)sk_checkedpack(-1);
        else if(std::strcmp(argv[1],"repeat")==0)(void)sk_recurrence(1,2,3,4,4097.);
        else return 3;
        return 0;
    }
    U s=0x123456789abcdef0ULL;
    const auto next=[&](){s=s*6364136223846793005ULL+1442695040888963407ULL;return s;};
    for(int i=0;i<12000;++i){
        const U a=next(),b=next(),c=next(),d=next(),n=static_cast<U>(i%129);
        U p=a;for(int j=0;j<8;++j)p*=b;
        U affine=a;for(U j=0;j<n;++j)affine=affine*b+c;
        // Independent 128-bit limb oracle, without compiler-specific __int128.
        U lo=a,hi=a;
        const auto high=[](U x,U y){
            const U xl=static_cast<std::uint32_t>(x),yl=static_cast<std::uint32_t>(y);
            const U xh=x>>32,yh=y>>32;
            const U p0=xl*yl,p1=xh*yl,p2=xl*yh;
            return xh*yh+(p1>>32)+(p2>>32)+(((p0>>32)+static_cast<std::uint32_t>(p1)+static_cast<std::uint32_t>(p2))>>32);
        };
        for(U j=0;j<n;++j){
            const U product=lo*b,newlo=product+c;
            hi=hi*b+high(lo,b)+c+static_cast<U>(newlo<product);lo=newlo;
        }
        if(sk_affine(a,b,c,static_cast<double>(n))!=affine||
           sk_wideaffine(a,b,c,static_cast<double>(n))!=hi||sk_nonlinear(a,2)!=a*a*a*a)return 5;
        if(sk_cancellation(a,b,c)!=0||sk_factorized(a,b,c,d)!=a*(b+c+d)||
           sk_coefficient(a)!=7*a||sk_recurrence(a,b,c,d,static_cast<double>(n))!=a+n*b*(c+d)||
           sk_nonadditive(a,b,8)!=p||sk_largeconst()!=~U(0)||sk_cancelwide(a,b,c)!=0||
           sk_wrapped()!=0||sk_wideprogress(a,static_cast<double>(n))!=a+n)return 1;
    }
    if(sk_recurrence(1,2,3,4,4096)!=57345||sk_wideprogress(~U(0),1)!=0)return 2;
    std::puts("PASS: native modular polynomial and recurrence equivalence including u128 wrap");
}
