// Check compiled Rune exports independently of the enumerator and its evaluator.
#include <algorithm>
#include <cstdio>

extern "C" {
double sk_law0(double,double);
double sk_law1(double,double);
double sk_law2(double,double);
double sk_law3(double,double);
double sk_law4(double,double);
double sk_law5(double,double);
double sk_transfer(double,double);
}

int main(){
    using Law=double(*)(double,double);
    const Law laws[]={sk_law0,sk_law1,sk_law2,sk_law3,sk_law4,sk_law5,sk_transfer};
    for(int x=0;x<5;++x)for(int y=0;y<5;++y){
        const int z=(x+2)*(y+1);
        const int expected[]={x*(y+1),z,std::max(x,(y+1)%5),x*std::max(x,y),
                              x*x+y*y,25+x*x-y*y,z*z+y*y};
        for(int i=0;i<7;++i)if(laws[i](x,y)!=expected[i]%5){
            std::fprintf(stderr,"law %d failed at (%d,%d)\n",i,x,y);
            return 1;
        }
    }
    for(auto law:laws)if(law(0,5)!=-1||law(5,0)!=-1)return 1;
    std::puts("PASS: 175 native finite-domain comparisons and 14 range checks");
}
