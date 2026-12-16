#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <random>
extern "C" uint64_t sk_mix(uint64_t,uint64_t,uint64_t), sk_direct_mix(uint64_t,uint64_t,uint64_t);
extern "C" __attribute__((noinline)) uint64_t reference(uint64_t a,uint64_t b,uint64_t c){return (a+b)*c-a;}
using Fn=uint64_t(*)(uint64_t,uint64_t,uint64_t);
struct Row{uint64_t a,b,c;};
int main(){
    std::mt19937_64 rng(40020);std::array<Row,8192> rows{};
    uint64_t expected=0;for(auto& r:rows){r={rng(),rng(),rng()};auto ref=reference(r.a,r.b,r.c);if(sk_mix(r.a,r.b,r.c)!=ref||sk_direct_mix(r.a,r.b,r.c)!=ref)return 1;expected+=ref;}
    const std::array<Fn,3> f={sk_mix,sk_direct_mix,reference};const char* names[]={"LLVM native","Direct x64","C++"};
    std::array<int,3> order={0,1,2};puts("round,backend,ns_per_call");
    for(int t=-3;t<11;++t){std::shuffle(order.begin(),order.end(),rng);for(auto i:order){uint64_t sum=0;auto start=std::chrono::steady_clock::now();for(int k=0;k<128;++k)for(auto r:rows)sum+=f[i](r.a,r.b,r.c);auto ns=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/(rows.size()*128);if(sum!=expected*128)return 2;if(t>=0)std::printf("%d,%s,%.6f\n",t,names[i],ns);}}
}
