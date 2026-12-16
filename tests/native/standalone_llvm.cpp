#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <limits>
extern "C" {
double sk_gate(double,std::int32_t);
double sk_scale(double,double);
std::int32_t sk_positive(double);
double sk_broken();
double sk_guard(double);
double sk_roots(double);
double sk_integrate(double,double,double);
double sk_guarded(double,double);
double sk_quotient(double,double);
}
int main(int argc,char** argv){
    if(argc==2){
        if(std::strcmp(argv[1],"overflow")==0)(void)sk_guarded(1e308,2);
        else if(std::strcmp(argv[1],"zero")==0)(void)sk_quotient(1,0);
        else if(std::strcmp(argv[1],"nan")==0)(void)sk_integrate(std::numeric_limits<double>::quiet_NaN(),0,1);
        else if(std::strcmp(argv[1],"truth")==0)(void)sk_gate(1,2);
        else if(std::strcmp(argv[1],"root")==0)(void)sk_roots(-1);
        else if(std::strcmp(argv[1],"eager")==0)(void)sk_broken();
        else return 5;
        return 0; // each supported fault must terminate before this point
    }
    for(int i=-8192;i<=8192;++i){
        const double x=i/1024.,v=(i%77)/8.,dt=1./60.;
        const double p=v*dt;
        double expected=x;for(int k=0;k<4;++k)expected+=p;
        const double actual=sk_integrate(x,v,dt);
        if(std::memcmp(&actual,&expected,sizeof(double)))return 1;
        if(sk_gate(x,0)!=x||sk_gate(x,1)!=(2*x)/(1+std::abs(2*x)))return 2;
        if(sk_positive(x)!=(x>0?1:0)||sk_guarded(x,v)!=x)return 3;
        if(v&&sk_quotient(x,v)!=x/v)return 4;
    }
    if(!std::signbit(sk_integrate(-0.,-0.,1.))||sk_guard(0)!=42||sk_roots(4)!=2)return 6;
    std::puts("PASS: checked SkellLang native machine code, 16385 entities, truth, branches and signed zero");
}
