#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
extern "C" double sk_screened(double,double,double);
extern "C" double sk_network(double,double,double,double,double,double);
extern "C" double rust_screened(double,double,double,bool);
extern "C" double sk_ramp(double);
extern "C" double sk_entry(double,double,double);
extern "C" double sk_shared(double,double);
extern "C" double sk_stride(double);
extern "C" double sk_matrix(double,double,double,double);

static void require(bool ok){if(!ok)std::abort();}
template<bool checked>
__attribute__((noinline)) static double solve(double n,double load,double probe){
    if constexpr(checked){
        require(n>=0&&n<=48&&std::trunc(n)==n&&std::isfinite(load));
        require(probe>=0&&probe<=32&&std::trunc(probe)==probe);
    }
    double u[2][33]{};
    for(int t=0;t<n;++t)for(int i=1;i<=31;++i){
        const double left=load+u[t%2][i-1],sum=left+u[t%2][i+1];
        if constexpr(checked)require(std::isfinite(left)&&std::isfinite(sum));
        u[1-t%2][i]=sum*.25;
    }
    return u[int(n)%2][int(probe)];
}
template<class F> static double measure(const char* label,F f){
    std::array<double,9> samples{};
    double sum=0;
    for(auto& sample:samples){
        const auto start=std::chrono::steady_clock::now();
        for(int i=0;i<2000;++i)sum+=f(48,1+i%13,1+i%31);
        sample=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/2000;
    }
    std::sort(samples.begin(),samples.end());
    std::printf("Screened %s %.4f us/call checksum %.12g\n",label,samples[4],sum);
    return sum;
}
int main(int argc,char** argv){
    if(argc>1){
        switch(argv[1][0]){
        case 's':(void)sk_stride(4097);break;
        case 'k':(void)sk_entry(9,1,2);break;
        case 'o':(void)sk_screened(48,1.79e308,1);break;
        case 'a':(void)sk_matrix(2,3,0,3);break;
        case 'd':(void)sk_matrix(1025,1024,0,0);break;
        case 'f':(void)sk_matrix(2.5,4,0,0);break;
        case 'p':(void)sk_screened(48,1,33);break;
        }
        return 0;
    }
    require(sk_ramp(10)==253&&sk_matrix(7,17,6,16)==42);
    for(int n=0;n<=4096;++n)require(sk_stride(n)==17+13*n);
    for(int n=1;n<=8;++n)require(sk_entry(n,3,-4)==-12&&sk_shared(n,7)==21);
    for(double load:{-1e200,1e200,std::ldexp(1.,512),-0.0})
        require(sk_screened(48,load,16)==solve<true>(48,load,16));
    for(int steps=0;steps<=48;++steps)for(int i=0;i<=32;++i){
        const double ref=solve<true>(steps,-2,i);
        require(sk_screened(steps,-2,i)==ref);
        require(rust_screened(steps,-2,i,true)==ref);
    }
    require(std::abs(sk_network(768,.08,.5,0,1,.5)-.3125)<4e-5);
    const double expected=measure("checked SkellLang",sk_screened);
    require(measure("checked C++",solve<true>)==expected);
    require(measure("unchecked C++",solve<false>)==expected);
    for(bool checked:{true,false}){
        require(measure(checked?"checked Rust":"Rust without domain checks",
            [checked](double n,double load,double i){return rust_screened(n,load,i,checked);})==expected);
    }
}
