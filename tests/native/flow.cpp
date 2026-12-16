#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

extern "C" double sk_orbit(double,double,double,double,int);
extern "C" double sk_heat(double,double,double,double);
extern "C" double sk_fit(double,double,double,double,double);
extern "C" double sk_modmul(double,double,double);

static void require(bool ok){if(!ok)std::abort();}

static double reference(double n,double dt,double x,double v,int velocity){
    for(int i=0;i<n;++i){
        v-=dt*.5*x;
        x+=dt*v;
        v-=dt*.5*x;
    }
    return velocity?v:x;
}

using Orbit=decltype(&reference);
static double measure(Orbit run,double& checksum){
    std::array<double,9> samples{};
    for(double& sample:samples){
        double sum=0;
        auto start=std::chrono::steady_clock::now();
        for(int i=0;i<256;++i)sum+=run(4096,.001,1+i*.001,0,0);
        auto elapsed=std::chrono::steady_clock::now()-start;
        sample=std::chrono::duration<double,std::nano>(elapsed).count()/(4096*256);
        checksum+=sum;
    }
    std::sort(samples.begin(),samples.end());
    return samples[4];
}

int main(){
    for(int n:{0,1,32,4096})for(int v:{0,1})
        require(sk_orbit(n,.001,1,0,v)==reference(n,.001,1,0,v));
    require(sk_heat(33,.75,16,32)==-1);
    std::array<double,32> grid{};
    grid[16]=1;
    for(int n=0;n<=32;++n){
        auto next=grid;
        for(int i=0;i<32;++i){
            require(std::abs(sk_heat(n,.25,16,i)-grid[i])<1e-15);
            if(i>0&&i<31)next[i]=grid[i]/2+(grid[i-1]+grid[i+1])/4;
        }
        grid=next;
    }
    require(std::abs(sk_fit(128,.1,-1,3,4)-9)<1e-5);
    std::uint32_t seed=7;
    const auto random=[&](){return seed=seed*1664525u+1013904223u;};
    for(int i=0;i<10000;++i){
        const auto m=random()|1u,a=random()%m,b=random();
        require(sk_modmul(a,b,m)==(std::uint64_t(a)*b)%m);
    }
    double native=0,cpp=0;
    const double t=measure(sk_orbit,native),baseline=measure(reference,cpp);
    require(native==cpp);
    std::printf("Verlet median ns/step checked SkellLang %.3f unchecked C++ %.3f checksum %.12g\n",t,baseline,native);
}
