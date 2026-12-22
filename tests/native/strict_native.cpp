#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <random>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
extern "C" {
double sk_hidden(double,double);
double sk_masked(double);
double sk_smooth(double,double,double);
double sk_distance(double,double,double);
double sk_scratch(double,double,double);
double sk_overwritten(double,double);
double sk_inverse(double);
double sk_filtertap(double,double,double);
}
int main(int argc,char** argv){
#ifdef _WIN32
    SetErrorMode(SEM_NOGPFAULTERRORBOX);
#endif
    constexpr double inf=std::numeric_limits<double>::infinity();
    if(argc==2){
        switch(std::atoi(argv[1])){
            case 0: sk_hidden(1.,1e308);break;
            case 1: sk_masked(1e308);break;
            case 2: sk_smooth(1e308,2.,100.);break;
            case 3: sk_smooth(1.,inf,0.);break;
            case 4: sk_smooth(0.,1.,4097.);break;
            case 5: sk_smooth(0.,1.,0.5);break;
            case 6: sk_distance(1e308,-1e308,0.);break;
            case 7: sk_filtertap(inf,0.,1.);break;
            case 8: sk_scratch(0.,inf,0.);break;
            case 9: sk_scratch(1.,1e308,2.);break;
            case 10: sk_overwritten(1e308,1.);break;
            case 11: sk_inverse(1e308);break;
        }
        return 1;
    }
    auto same=[](double a,double b){return std::memcmp(&a,&b,sizeof(a))==0;};
    std::mt19937 gen(37377);
    for(int j=0;j<4096;++j){
        double x=(double(gen())-2147483648.)/1e9;
        double y=(double(gen())-2147483648.)/2147483648.;
        double z=double(gen())/1e9;
        double expected=x;
        for(int i=0;i<j;++i)expected=expected*y+0.125;
        if(!same(expected,sk_smooth(x,y,j))||!same(x+y*z,sk_scratch(x,y,z))||
           !same((x-y)*(x-y)+(y-z)*(y-z),sk_distance(x,y,z))||
           !same((x*y+z)*(y*z+x)-z,sk_filtertap(x,y,z)))return 2;
    }
    if(!same(-0.,sk_smooth(-0.,1.,0.))||!same(1e308,sk_smooth(1e308,2.,0.)))return 3;
}
