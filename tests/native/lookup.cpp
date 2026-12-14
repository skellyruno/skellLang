#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
extern "C" double sk_sample(double,double);
extern "C" double sk_shifted(double);
extern "C" double sk_eager(double);
int main(int argc,char** argv){
    if(argc==2){
        if(std::strcmp(argv[1],"eager")==0)(void)sk_eager(0);
        else if(std::strcmp(argv[1],"fraction")==0)(void)sk_sample(.5,1);
        else if(std::strcmp(argv[1],"range")==0)(void)sk_sample(4,1);
        else if(std::strcmp(argv[1],"negative")==0)(void)sk_sample(-1,1);
        else if(std::strcmp(argv[1],"nan")==0)(void)sk_sample(std::numeric_limits<double>::quiet_NaN(),1);
        else return 2;
        return 0;
    }
    for(int i=-4096;i<=4096;++i){
        const double x=i/16.,expected[]={x,x+2,x*x,-x};
        for(int j=0;j<4;++j){const double actual=sk_sample(j,x);if(std::memcmp(&actual,&expected[j],sizeof(double)))return 1;}
    }
    if(sk_shifted(-1)!=10||sk_shifted(1)!=30)return 3;
    std::puts("PASS: 32772 exact native dynamic collection lookups");
}
