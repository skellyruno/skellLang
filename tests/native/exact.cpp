#include <cstdint>
#include <cstdio>
#include <cstring>
using U=std::uint64_t;
extern "C" U sk_combined(U,U);
extern "C" U sk_quotient(U,U);
extern "C" U sk_residue(U,U);
extern "C" U sk_rotateword(U,U);
extern "C" U sk_shiftword(U,U);
extern "C" int sk_compareword(U,U);
extern "C" U sk_packword(double,double);
extern "C" double sk_lowword(U);
extern "C" double sk_highword(U);
extern "C" U sk_recurrent(U,U,double);
extern "C" U sk_multiplyhigh(U,U);
extern "C" U sk_multiplylow(U,U);
extern "C" U sk_carryhigh(U,U);
extern "C" int sk_widecompare(U,U);
extern "C" U sk_foreignword(U);
extern "C" U sk_import_externalword(U a,double b){return a+static_cast<U>(b);}
static U high_product(U a,U b){
    const U al=static_cast<std::uint32_t>(a),bl=static_cast<std::uint32_t>(b);
    const U ah=a>>32,bh=b>>32;
    const U p=al*bl,q=ah*bl,r=al*bh;
    const U middle=(p>>32)+static_cast<std::uint32_t>(q)+static_cast<std::uint32_t>(r);
    return ah*bh+(q>>32)+(r>>32)+(middle>>32);
}
int main(int argc,char** argv){
    if(argc==2){
        if(std::strcmp(argv[1],"div")==0)(void)sk_quotient(1,0);
        else if(std::strcmp(argv[1],"rem")==0)(void)sk_residue(1,0);
        else if(std::strcmp(argv[1],"pack")==0)(void)sk_packword(4294967296.,0.);
        else return 3;
        return 0;
    }
    U s=0x123456789abcdef0ULL;
    const auto next=[&](){s=s*6364136223846793005ULL+1442695040888963407ULL;return s;};
    for(int i=0;i<50000;++i){
        const U a=next(),b=next()|1u,k=b&63u;
        const U rotate=(a<<k)|(a>>((64-k)&63u));
        if(sk_combined(a,b)!=((a*b+a)^b)||sk_quotient(a,b)!=a/b||sk_residue(a,b)!=a%b||
           sk_rotateword(a,b)!=rotate||sk_shiftword(a,b)!=((a<<k)|(b>>(a&63u)))||
           sk_compareword(a,b)!=static_cast<int>(a>b)||sk_packword(static_cast<double>(a>>32),static_cast<double>(static_cast<std::uint32_t>(a)))!=a||
           sk_lowword(a)!=static_cast<double>(static_cast<std::uint32_t>(a))||sk_highword(a)!=static_cast<double>(a>>32)||
           sk_multiplyhigh(a,b)!=high_product(a,b)||sk_multiplylow(a,b)!=a*b||
           sk_carryhigh(a,b)!=static_cast<U>(a+b<a)||sk_widecompare(a,b)!=static_cast<int>(a>b)||
           sk_foreignword(a)!=a+7)return 1;
        U v=a;for(int j=0;j<16;++j)v=v*b+a;
        if(sk_recurrent(a,b,16.)!=(v<a?U(0)-v:v))return 2;
    }
    if(sk_multiplyhigh(~U(0),~U(0))!=~U(1)||sk_multiplylow(~U(0),~U(0))!=1||
       sk_packword(4294967295.,4294967295.)!=~U(0))return 4;
    std::puts("PASS: exact u64/i128 lowering, checked conversion, modular arithmetic, unsigned comparisons and mixed native FFI");
}
