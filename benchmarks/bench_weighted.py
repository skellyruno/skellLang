"""Same-contract weighted periodic modular recurrence comparison, native direct calls."""
from pathlib import Path
import subprocess,sys,tempfile
from benchmarks.adic_orbit import AdicOrbit
from benchmarks.periodic_orbit import PeriodicOrbit
SEQ='''skelly rune 2
skell recipe loop with count as number,x as number,y as number yields number
skell var a = pack64(0,x)
skell var b = pack64(0,y)
skell var t = pack64(0,0)
skell repeat count limit 1024
    skell set t = pack64(0,3)*a+pack64(0,mul32(8192,65536))*b
    skell set a = t
    skell set b = b+pack64(0,1)
skell endrepeat
skell return lo32(a)
skell end
reveal loop
awaken
'''
CPP=r'''#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <utility>
extern "C" double sk_jump0(double,double,double),sk_right0(double,double,double),sk_loop(double,double,double),sk_periodic0(double,double,double),sk_table0(double,double,double);
using Fn=double(*)(double,double,double);
static uint32_t word(double x){if(!(x>=0.&&x<=4294967295.)||std::trunc(x)!=x)throw std::domain_error("word");return static_cast<uint32_t>(x);}
static double loop(double n0,double x0,double y0){auto n=word(n0),x=word(x0),y=word(y0);if(n>1024)throw std::domain_error("count");for(uint32_t i=0;i<n;++i){x=3u*x+536870912u*y;++y;}return x;}
// Independent correction: derive block and prefix coefficient sums modulo 8.
static constexpr uint32_t power8(unsigned k){uint32_t r=1;while(k--)r=(r*3u)&7u;return r;}
static constexpr uint32_t coefficient(unsigned r,bool constant){uint32_t c=0;for(unsigned j=0;j<r;++j)c+=power8(r-1-j)*(constant?j:1u);return c&7u;}
static constexpr std::array<uint32_t,8> make_coeff(bool constant){std::array<uint32_t,8> c{};for(unsigned i=0;i<8;++i)c[i]=coefficient(i,constant);return c;}
static uint32_t correction(uint32_t n,uint32_t y){constexpr auto a=make_coeff(false),b=make_coeff(true);const auto r=n&7u;return 536870912u*((n>>3)*power8(r)*(coefficient(8,false)*y+coefficient(8,true))+a[r]*y+b[r]);}
static double doubling(double n0,double x0,double y0){auto n=word(n0),x=word(x0),y=word(y0);uint32_t m=3,r=1,k=n;while(k){if(k&1u)r*=m;m*=m;k>>=1;}return uint32_t(r*x+correction(n,y));}
// Same constant-factor strategy as the generated Skell backend.
static constexpr uint32_t factor(unsigned bit){uint32_t a=3;while(bit--)a*=a;return a;}
template<unsigned I> static inline uint32_t part(uint32_t n){return (n&(uint32_t(1)<<I))?factor(I):1u;}
template<unsigned I> static inline uint32_t group(uint32_t n){return part<I>(n)*part<I+1>(n)*part<I+2>(n)*part<I+3>(n);}
static double precomputed(double n0,double x0,double y0){auto n=word(n0),x=word(x0),y=word(y0);uint32_t r=group<0>(n);if(n>=16u)r*=group<4>(n);if(n>=256u)r*=group<8>(n);if(n>=4096u)r*=group<12>(n);if(n>=65536u)r*=group<16>(n);if(n>=1048576u)r*=group<20>(n);if(n>=16777216u)r*=group<24>(n);if(n>=268435456u)r*=group<28>(n);return uint32_t(r*x+correction(n,y));}
struct Input{double n,x,y;};
int main(){const std::array<Fn,8> fs{sk_loop,sk_jump0,sk_right0,loop,doubling,sk_periodic0,sk_table0,precomputed};const char* names[]={"Skell sequential","Skell left","Skell right","C++ sequential checked","C++ specialized checked","Skell weighted scalar","Skell weighted constant factors","C++ constant factors checked"};uint32_t rng=3201;auto next=[&](){rng=rng*1664525u+1013904223u;return rng;};
for(uint32_t count:{1u,16u,256u,1024u,2147483648u,4294967295u}){std::array<Input,257> inputs{};for(auto& v:inputs)v={double(count),double(next()),double(next())};std::array<unsigned,8> ids{0,1,2,3,4,5,6,7};unsigned used=count<=1024?8:6;if(used==6)ids={1,2,4,5,6,7,0,3};uint64_t expected=0;for(auto v:inputs){auto e=doubling(v.n,v.x,v.y);for(unsigned j=0;j<used;++j)if(fs[ids[j]](v.n,v.x,v.y)!=e)return 1;expected+=uint32_t(e);}const unsigned repeats=count==1024?8:64;expected*=repeats;std::array<std::array<double,9>,8> times{};
for(unsigned trial=0;trial<12;++trial)for(unsigned offset=0;offset<used;++offset){auto i=ids[(offset+trial)%used];auto f=fs[i];uint64_t sum=0;auto start=std::chrono::steady_clock::now();for(unsigned j=0;j<repeats;++j)for(auto v:inputs)sum+=uint32_t(f(v.n,v.x,v.y));double ns=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/(repeats*inputs.size());if(sum!=expected)return 2;if(trial>=3)times[i][trial-3]=ns;}
for(unsigned j=0;j<used;++j){auto i=ids[j];auto t=times[i];std::sort(t.begin(),t.end());std::printf("%u,%s,%.6f,%.6f\n",count,names[i],t[4],t[8]);}}
}'''
def main(compiler):
    with tempfile.TemporaryDirectory() as folder:
        p=Path(folder);expr=('3*x+536870912*y','y+1');o=AdicOrbit(expr);period=PeriodicOrbit(expr,weighted=True)
        for name,source in [('loop',SEQ),('left',o.emit()),('right',o.emit(True).replace('jump','right')),('periodic',period.emit().replace('jump','periodic')),('table',period.emit(True).replace('jump','table'))]:
            src=p/(name+'.skell');src.write_text(source);subprocess.run([compiler,'compile',str(src),str(p/(name+'.ll'))],check=True)
        cpp=p/'bench.cpp';cpp.write_text(CPP);exe=p/'bench';subprocess.run(['clang++','-O3','-march=native','-ffp-contract=off',str(cpp),*[str(p/(n+'.ll')) for n in ('loop','left','right','periodic','table')],'-o',str(exe)],check=True);print('count,backend,median_ns,max_ns',flush=True);subprocess.run([str(exe)],check=True)
if __name__=='__main__':main(str(Path(sys.argv[1]).resolve()))
