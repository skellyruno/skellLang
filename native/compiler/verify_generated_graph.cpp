// Link against LLVM emitted by the verified SkellLang frontend.
#include <array>
#include <chrono>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstddef>
#include <stdexcept>
extern "C" double sk_graph2inline(double,double,double,double);
extern "C" double sk_graph2staged(double,double,double,double);
extern "C" double sk_graph3inline(double,double,double,double);
extern "C" double sk_graph3staged(double,double,double,double);
extern "C" double sk_graph4inline(double,double,double,double);
extern "C" double sk_graph4staged(double,double,double,double);
using Kernel=double(*)(double,double,double,double);
double oracle(unsigned n,unsigned i,unsigned j,double x,double y){
    double acc=0.;
    for(unsigned k=0;k<n;++k)acc+=(x+i*n+k)*(y-static_cast<double>(k*n+j));
    return acc+x+static_cast<double>(i*n+j); // compare tolerance for residual association
}
int main(){
    const std::array<std::array<Kernel,2>,3> kernels{{{{sk_graph2inline,sk_graph2staged}},{{sk_graph3inline,sk_graph3staged}},{{sk_graph4inline,sk_graph4staged}}}};
    std::size_t cases=0;
    for(unsigned n=2;n<=4;++n){
        const auto& f=kernels[n-2];
        for(unsigned i=0;i<n;++i)for(unsigned j=0;j<n;++j)
            for(double x:{-17.25,-.125,0.,.5,3.25,17.})for(double y:{-2.75,0.,.125,2.,11.5}){
                const double a=f[0](i,j,x,y),b=f[1](i,j,x,y),expected=oracle(n,i,j,x,y);
                if(!std::isfinite(a)||a!=b||std::abs(a-expected)>1e-12*(1.+std::abs(expected)))return 1;
                ++cases;
            }
        const auto bench=[&](Kernel kernel){
            const auto start=std::chrono::steady_clock::now();double sum=0.;
            for(unsigned i=0;i<20000;++i)sum+=kernel(i%n,(i/n)%n,static_cast<double>(i%17)*.125,2.);
            return std::pair<double,double>{std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count(),sum};
        };
        std::array<double,5> a{},b{};
        for(std::size_t i=0;i<a.size();++i){
            const auto left=bench(f[i%2]),right=bench(f[1-i%2]);
            if(left.second!=right.second)return 2;
            a[i]=i%2?right.first:left.first;b[i]=i%2?left.first:right.first;
        }
        std::sort(a.begin(),a.end());std::sort(b.begin(),b.end());
        std::printf("Compiled graph %u: inline %.6f us, staged %.6f us, median of five x 20000 calls\n",n,a[2],b[2]);
    }
    std::printf("PASS: %zu generated graph oracle comparisons and schedule parity\n",cases);
}
