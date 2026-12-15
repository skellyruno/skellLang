#include <cstdint>
#include <cstdio>
using U=std::uint64_t;
extern "C" U sk_cubic(U,U,double);
extern "C" U sk_squares(U,U,double);
int main(){
    U seed=1;
    const auto next=[&](){seed=seed*6364136223846793005ULL+1442695040888963407ULL;return seed;};
    for(unsigned j=0;j<10000;++j){
        const U start=next(),step=next();
        const unsigned n=j%129;
        U i=start,a=0,b=0;
        for(unsigned k=0;k<n;++k){a+=i*i*i+i;i+=step;b+=i*i;}
        if(sk_cubic(start,step,static_cast<double>(n))!=a+i||sk_squares(start,step,static_cast<double>(n))!=b)return 1;
    }
    U i=~U(0),a=0,b=0;
    for(unsigned j=0;j<4096;++j){a+=i*i*i+i;i+=3;b+=i*i;}
    if(sk_cubic(~U(0),3,4096.)!=a+i||sk_squares(~U(0),3,4096.)!=b)return 2;
    std::puts("PASS: native polynomial summation, 10000 random cases, modular wrap, maximum count");
}
