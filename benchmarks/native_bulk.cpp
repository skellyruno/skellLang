#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <array>
#include <cstdlib>

extern "C" {
void skell_batch_integrate(int64_t,double*,const double*,const double*,const double*);
void skell_uniform_integrate(int64_t,double*,const double*,const double*,double);
void rust_uniform(int64_t,double*,const double*,const double*,double);
void cpp_uniform(int64_t,double*,const double*,const double*,double);
}
using Clock=std::chrono::steady_clock;
static bool exact(const std::vector<double>& a,const std::vector<double>& b){
 return std::memcmp(a.data(),b.data(),a.size()*sizeof(double))==0;
}
int main(){
 for(int64_t n:{8192,262144,1048576}){
  std::vector<double>x(n),v(n),dt(n,1./60),out(n),expected(n);
  for(int64_t i=0;i<n;i++){x[i]=double(i%8192-4096)/32;v[i]=double(i%77-38);}
  x[0]=v[0]=-0.;
  for(int64_t i=0;i<n;i++){double p=v[i]*dt[i],z=x[i];for(int k=0;k<4;k++)z+=p;expected[i]=z;}
  auto run=[&](int mode){
   if(mode==0)skell_batch_integrate(n,out.data(),x.data(),v.data(),dt.data());
   else if(mode==1)skell_uniform_integrate(n,out.data(),x.data(),v.data(),1./60);
   else if(mode==2)cpp_uniform(n,out.data(),x.data(),v.data(),1./60);
   else rust_uniform(n,out.data(),x.data(),v.data(),1./60);
  };
  for(int k=0;k<4;k++){run(k);if(!exact(out,expected))return 2;}
  std::array<std::vector<double>,4> times;
  const int reps=std::max(4,int(4194304/n));
  for(int trial=0;trial<9;trial++)for(int k=0;k<4;k++){
   int mode=(k+trial)%4;
   auto start=Clock::now();
   for(int j=0;j<reps;j++)run(mode);
   auto elapsed=std::chrono::duration<double,std::nano>(Clock::now()-start).count();
   if(!exact(out,expected))return 3;
   times[mode].push_back(elapsed/(double(n)*reps));
  }
  for(auto& t:times)std::sort(t.begin(),t.end());
  std::printf("Native entities %lld ns/entity array=%.6f uniform=%.6f C++=%.6f Rust=%.6f\n",(long long)n,times[0][4],times[1][4],times[2][4],times[3][4]);
 }
}
