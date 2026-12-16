#include "elementwise_program.h"
#include <algorithm>
#include <iostream>
#include <random>
#include <cstring>
#include <chrono>
#include <limits>
#include <stdexcept>
using P=skell::math::ElementwiseProgram;
int main(){
    using C=P::Code;
    std::mt19937 r(913);
    
    std::size_t samples=0;
    for(unsigned trial=0;trial<1000;++trial){
        const std::size_t cells=1+trial%66;
        std::size_t arity=1+r()%4, steps=1+r()%24;
        std::vector<P::Step> code;
        for(std::size_t i=0;i<steps;++i){
            auto op=static_cast<C>(r()%4);
            code.push_back({op,r()%(arity+i),r()%(arity+i),static_cast<double>(static_cast<int>(r()%17)-8)/13.});
        }
        const auto root=r()%(arity+steps);
        std::vector<P::Buffer> inputs(arity,P::Buffer(cells));
        for(auto& row:inputs)for(auto& x:row)x=static_cast<double>(static_cast<int>(r()%127)-63)/67.;
        auto v=inputs;
        for(const auto& s:code){
            P::Buffer out(cells,s.constant);
            for(std::size_t j=0;j<cells;++j){
                if(s.op==C::add)out[j]=v[s.a][j]+v[s.b][j];
                else if(s.op==C::sub)out[j]=v[s.a][j]-v[s.b][j];
                else if(s.op==C::mul)out[j]=v[s.a][j]*v[s.b][j];
            }
            v.push_back(out);
        }
        std::vector<bool> live(v.size());live[root]=true;
        std::vector<P::Buffer> grad(v.size(),P::Buffer(cells));std::fill(grad[root].begin(),grad[root].end(),1.);
        for(std::size_t i=steps;i-->0;){
            const auto at=arity+i;const auto s=code[i];if(!live[at]||s.op==C::literal)continue;
            live[s.a]=live[s.b]=true;
            for(std::size_t j=0;j<cells;++j){
                if(s.op==C::add){grad[s.a][j]+=grad[at][j];grad[s.b][j]+=grad[at][j];}
                else if(s.op==C::sub){grad[s.a][j]+=grad[at][j];grad[s.b][j]-=grad[at][j];}
                else{grad[s.a][j]+=grad[at][j]*v[s.b][j];grad[s.b][j]+=grad[at][j]*v[s.a][j];}
            }
        }
        const P program(arity,code,root);
        auto actual=program.evaluate_simd(inputs,true);
        const auto scalar=program.evaluate(inputs,true),forward=program.evaluate_simd(inputs);
        if(std::memcmp(scalar.values.data(),actual.values.data(),cells*sizeof(double))||std::memcmp(forward.values.data(),actual.values.data(),cells*sizeof(double)))return 3;
        for(std::size_t j=0;j<arity;++j)if(std::memcmp(scalar.gradients[j].data(),actual.gradients[j].data(),cells*sizeof(double)))return 4;
        if(std::memcmp(actual.values.data(),v[root].data(),cells*sizeof(double)))return 1;
        for(std::size_t j=0;j<arity;++j)if(std::memcmp(actual.gradients[j].data(),grad[j].data(),cells*sizeof(double)))return 2;
        samples+=cells;
    }
    std::cout<<"PASS: 1000 randomized programs / "<<samples<<" cells; bitwise SIMD forward/reverse, scalar and materialized reference\n";
    const P poly(2,{{C::mul,0,0,0.},{C::add,0,1,0.},{C::mul,1,3,0.},{C::add,2,4,0.}},5);
    const P unused(2,{{C::mul,0,0,0.}},1);
    for(const auto& bad:std::vector<P::Buffer>{{0.,std::ldexp(1.,300),0.},{0.,std::numeric_limits<double>::quiet_NaN()},{0.,0.,std::numeric_limits<double>::infinity()}}){
        bool rejected=false;try{(void)unused.evaluate_simd({bad,P::Buffer(bad.size())});}catch(const std::domain_error&){rejected=true;}
        if(!rejected)return 5;
    }
    const P sign(1,{{C::literal,0,0,-0.}},1);
    const auto signed_out=sign.evaluate_simd({{0.,0.,0.}});
    for(double z:signed_out.values)if(!std::signbit(z))return 6;
    for(std::size_t n:{15u,256u,4097u,32769u}){
        std::vector<P::Buffer> inputs(2,P::Buffer(n));
        for(auto& v:inputs)for(auto& x:v)x=static_cast<double>(static_cast<int>(r()%127)-63)/67.;
        const auto loops=std::max<std::size_t>(12,200000/n);
        auto measure=[&](bool simd){
            const auto begin=std::chrono::steady_clock::now();double sum=0.;
            for(std::size_t i=0;i<loops;++i){const auto out=simd?poly.evaluate_simd(inputs,true):poly.evaluate(inputs,true);sum+=out.values[i%n]+out.gradients[0][i%n];}
            return std::pair<double,double>{std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-begin).count()/static_cast<double>(loops),sum};
        };
        std::array<double,7> scalar{},simd{};
        for(std::size_t i=0;i<scalar.size();++i){const auto a=measure(i%2!=0),b=measure(i%2==0);if(a.second!=b.second)return 7;scalar[i]=i%2?b.first:a.first;simd[i]=i%2?a.first:b.first;}
        std::sort(scalar.begin(),scalar.end());std::sort(simd.begin(),simd.end());
        std::cout<<"Cells "<<n<<" scalar "<<scalar[3]<<" us SIMD "<<simd[3]<<" us speedup "<<scalar[3]/simd[3]<<"x, 7 paired trials, "<<loops<<" calls/trial\n";
    }
    std::cout<<"PASS: unused overflow, NaN, infinity, signed zero, odd tails; SIMD available "<<P::simd_available()<<"\n";
}
