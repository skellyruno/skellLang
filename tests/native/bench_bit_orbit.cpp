#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <random>
extern "C" uint64_t sk_jump(uint64_t,uint64_t);
static uint64_t rot(uint64_t x,unsigned n){return (x<<n)|(x>>(64-n));}
extern "C" __attribute__((noinline)) uint64_t sequential(uint64_t n,uint64_t x){for(uint64_t i=0;i<n;++i)x=x^rot(x,1)^rot(x,63);return x;}
extern "C" __attribute__((noinline)) uint64_t specialized(uint64_t n,uint64_t x){if(n&1)x=x^rot(x,1)^rot(x,63);if(n&2)x=x^rot(x,2)^rot(x,62);if(n&4)x=x^rot(x,4)^rot(x,60);if(n&8)x=x^rot(x,8)^rot(x,56);if(n&16)x=x^rot(x,16)^rot(x,48);return x;}
int main(){
    using Fn=uint64_t(*)(uint64_t,uint64_t);const std::array<Fn,3> f={sequential,specialized,sk_jump};const char* names[]={"C++ sequential","C++ specialized","Skell generated"};
    std::mt19937_64 rng(4104);std::array<uint64_t,257> counts{},states{};
    puts("workload,round,backend,ns_per_call");
    for(int mode=0;mode<2;++mode){uint64_t expect=0;for(unsigned i=0;i<counts.size();++i){counts[i]=mode?rng():1024+(rng()&31);states[i]=rng();auto y=specialized(counts[i],states[i]);if(sk_jump(counts[i],states[i])!=y||(!mode&&sequential(counts[i],states[i])!=y))return 1;expect+=y;}
        std::array<int,3> order{0,1,2};unsigned start=mode?1:0;unsigned repeat=mode?4096:32;
        for(int t=-3;t<11;++t){std::shuffle(order.begin()+start,order.end(),rng);for(unsigned k=start;k<order.size();++k){const auto i=order[k];uint64_t sum=0;auto begin=std::chrono::steady_clock::now();for(unsigned r=0;r<repeat;++r)for(unsigned j=0;j<counts.size();++j)sum+=f[i](counts[j],states[j]);auto ns=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-begin).count()/(repeat*counts.size());if(sum!=expect*repeat)return 2;if(t>=0)std::printf("%s,%d,%s,%.6f\n",mode?"full-u64":"1024-1055",t,names[i],ns);}}
    }
}
