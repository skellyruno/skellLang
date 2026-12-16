#include <algorithm>
#include <array>
#include <vector>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <random>
#include <limits>
#include <string>
#define DECL(tag) extern "C" double tag##integrate(double,double,double), tag##filtertap(double,double,double), tag##distance(double,double,double), tag##scratch(double,double,double), tag##smooth(double,double,double);
DECL(before_)
DECL(after_)
DECL(c_)
using F=double(*)(double,double,double);
static double checked(double v){uint64_t b; std::memcpy(&b,&v,8); if(((b>>52)&2047)==2047)std::abort();return v;}
static double integrate(double x,double y,double z){
    const double p=y*z;
    for(int k=0;k<4;++k)x=x+p;
    return checked(x);
}
static double filtertap(double x,double y,double z){return checked((x*y+z)*(y*z+x)-z);}
static double distance(double x,double y,double z){return checked((x-y)*(x-y)+(y-z)*(y-z));}
static double scratch(double x,double y,double z){return checked(x+y*z);}
static uint64_t bits(double v){uint64_t r;std::memcpy(&r,&v,8);return r;}
static double smooth(double x,double y,double z){
    checked(x);checked(y);
    if(!(z>=0&&z<=4096)||double(unsigned(z))!=z)std::abort();
    for(unsigned k=0;k<unsigned(z);++k)x=x*y+0.125;
    return checked(x);
}
struct Input{double x,y,z;};
struct Case{const char* name;std::array<F,4> functions;};
#define CASE(f) Case{#f,{before_##f,after_##f,c_##f,f}}
int main(){
    std::mt19937 gen(37017);
    const char* names[]={"before","after","C","C++"};
    puts("kernel,size,round,position,backend,ns_per_call,checksum_bits");
    for(auto test:{CASE(integrate),CASE(filtertap),CASE(distance),CASE(scratch),CASE(smooth)}){
        for(int size:{257,8192}){
            std::vector<Input> data(size);
            auto draw=[&](){return (double(gen())-2147483648.)/123456789.;};
            for(auto& v:data)v={draw(),draw(),draw()};
            data[0]={-0.,-0.,1.};data[1]={0.,-0.,-0.};
            data[2]={std::numeric_limits<double>::denorm_min(),1.,-0.};
            if(test.functions[3]==smooth){
                for(auto& v:data){v.y/=20.;v.z=double(gen()%129);}
                data[0]={-0.,1.,0.}; data[1]={1.,-1.,4096.};
            }
            for(auto v:data)for(auto f:test.functions)
                if(bits(f(v.x,v.y,v.z))!=bits(test.functions[3](v.x,v.y,v.z)))return 2;
            std::array<int,4> order{0,1,2,3};
            for(int trial=-3;trial<11;++trial){
                std::shuffle(order.begin(),order.end(),gen);
                int pos=0;
                for(int id:order){
                    F f=test.functions[id];
                    int repeats=65536/size;
                    double sum=0;
                    auto t=std::chrono::steady_clock::now();
                    for(int k=0;k<repeats;++k)for(auto v:data)sum+=f(v.x,v.y,v.z);
                    double ns=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-t).count()/(size*repeats);
                    if(trial>=0)std::printf("%s,%d,%d,%d,%s,%.6f,%llu\n",test.name,size,trial,pos++,names[id],ns,(unsigned long long)bits(sum));
                }
            }
        }
    }
}
