#include <stdint.h>
#include <string.h>
#include <stdlib.h>
static double checked(double v){uint64_t b; memcpy(&b,&v,8); if(((b>>52)&2047)==2047)abort();return v;}
double c_integrate(double x,double y,double z){
    const double p=y*z;
    for(int k=0;k<4;++k)x=x+p;
    return checked(x);
}
double c_filtertap(double x,double y,double z){return checked((x*y+z)*(y*z+x)-z);}
double c_distance(double x,double y,double z){return checked((x-y)*(x-y)+(y-z)*(y-z));}
double c_scratch(double x,double y,double z){return checked(x+y*z);}
double c_smooth(double x,double y,double z){
    checked(x);checked(y);
    if(!(z>=0&&z<=4096)||(double)(unsigned)z!=z)abort();
    for(unsigned k=0;k<(unsigned)z;++k)x=x*y+0.125;
    return checked(x);
}
