#include <cstdint>
extern "C" void cpp_uniform(int64_t n,double* out,const double* x,const double* v,double dt){
 for(int64_t i=0;i<n;i++){const double p=v[i]*dt;double z=x[i];for(int k=0;k<4;k++)z+=p;out[i]=z;}
}
