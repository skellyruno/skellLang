#include "adaptive_elementwise.h"
#include <cstdio>
#include <limits>
#include <random>
using P=skell::math::ElementwiseProgram;
using A=skell::math::AdaptiveElementwiseProgram;
using S=A::Strategy;
static const char* name(S s){return s==S::scalar?"scalar":s==S::simd?"simd":"prepared";}
static std::vector<P::Buffer> data(std::size_t n,unsigned seed){
    std::mt19937 rng(seed);std::vector<P::Buffer> result(2,P::Buffer(n));
    for(auto& row:result)for(auto& x:row)x=static_cast<double>(static_cast<int>(rng()%127)-63)/67.;
    return result;
}
static bool same(const P::Result& a,const P::Result& b){
    if(a.values.size()!=b.values.size()||a.gradients.size()!=b.gradients.size())return false;
    if(std::memcmp(a.values.data(),b.values.data(),a.values.size()*sizeof(double)))return false;
    for(std::size_t i=0;i<a.gradients.size();++i)if(std::memcmp(a.gradients[i].data(),b.gradients[i].data(),a.gradients[i].size()*sizeof(double)))return false;
    return true;
}
int main(){
    using C=P::Code;
    // Deterministic policy tests independent of noisy machine timings.
    const std::vector<A::Evidence> mixed{{S::scalar,0,true,{100.,100.}},{S::simd,0,true,{30.,96.}},{S::prepared,0,true,{60.,70.}}};
    if(A::choose(mixed)!=S::prepared)return 1;
    auto reject=mixed;reject[2].qualified=false;if(A::choose(reject)!=S::scalar)return 2;
    const std::vector<P> programs{
        P(2,{{C::mul,0,0,0.},{C::add,0,1,0.},{C::mul,1,3,0.},{C::add,2,4,0.}},5),
        P(2,{{C::sub,0,1,0.},{C::mul,2,2,0.},{C::add,3,0,0.}},4),
        P(2,{{C::literal,0,0,-0.},{C::mul,0,2,0.},{C::sub,3,1,0.}},4)};
    std::size_t plans=0,cells=0;
    for(std::size_t k=0;k<programs.size();++k)for(bool reverse:{false,true})for(std::size_t n:{3u,65u,1025u,32769u}){
        const auto& p=programs[k];const auto train=data(n,17),valid=data(n,43);
        const auto begin=std::chrono::steady_clock::now();
        A plan(p,train,valid,reverse);
        const auto setup=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
        const auto selected=plan.strategy();
        for(unsigned repeat=0;repeat<3;++repeat){
            const auto heldout=data(n,97+repeat);const auto expected=p.evaluate(heldout,reverse);
            if(!same(expected,plan.execute(heldout))||plan.strategy()!=selected)return 3;
            cells+=n;
        }
        for(const auto& e:plan.evidence())if(!e.qualified)return 4;
        auto invalid=train;invalid[0][0]=std::numeric_limits<double>::infinity();
        try{(void)plan.execute(invalid);return 11;}catch(const std::domain_error&){}
        if(!same(plan.execute(valid),p.evaluate(valid,reverse)))return 12;
        if(n==32769){
            std::printf("Program %zu reverse %d: %s (preparation %.3f ms)",k,reverse?1:0,name(selected),setup);
            for(const auto& e:plan.evidence())std::printf(" | %s %.3f/%.3f us %zu bytes",name(e.strategy),e.median_us[0],e.median_us[1],e.bytes);
            std::puts("");
            const auto heldout=data(n,123);
            const auto measure=[&](bool adaptive){
                const auto begin=std::chrono::steady_clock::now();double checksum=0.;
                for(std::size_t i=0;i<8;++i){
                    const auto out=adaptive?plan.execute(heldout):p.evaluate(heldout,reverse);
                    checksum+=out.values[i];
                }
                return std::pair<double,double>{std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-begin).count()/8.,checksum};
            };
            std::array<double,5> scalar{},adaptive{};
            for(std::size_t i=0;i<scalar.size();++i){
                const auto a=measure(i%2!=0),b=measure(i%2==0);
                if(a.second!=b.second)return 10;
                scalar[i]=i%2?b.first:a.first;adaptive[i]=i%2?a.first:b.first;
            }
            std::sort(scalar.begin(),scalar.end());std::sort(adaptive.begin(),adaptive.end());
            std::printf("Held-out execution median: scalar %.3f us adaptive %.3f us (8 calls x 5 paired trials)\n",scalar[2],adaptive[2]);
        }
        ++plans;
    }
    // Budget blocks prepared and SIMD but permits scalar.
    const auto inputs=data(1025,17);A limited(programs[0],inputs,data(1025,43),true,1025*3*sizeof(double)+1152);
    if(limited.strategy()!=S::scalar||limited.evidence().size()!=1)return 5;
    try{(void)limited.execute(data(1024,17));return 6;}catch(const std::invalid_argument&){}
    auto bad=inputs;bad[0][1]=std::numeric_limits<double>::quiet_NaN();
    try{(void)limited.execute(bad);return 7;}catch(const std::domain_error&){}
    if(!same(limited.execute(inputs),programs[0].evaluate(inputs,true)))return 8;
    try{A impossible(programs[0],inputs,data(1025,43),true,1);return 9;}catch(const std::length_error&){}
    try{A invalid(programs[0],inputs,bad,true);return 13;}catch(const std::domain_error&){}
    // Exact policy/forecast checks do not depend on timer noise.
    const std::vector<A::Evidence> horizon{{S::scalar,0,true,{100.,1000.}},{S::simd,0,true,{60.,600.}},{S::prepared,0,true,{50.,900.}}};
    if(A::choose_reuse(horizon)!=S::prepared||A::choose(horizon)!=S::simd)return 14;
    const auto forecast=A::forecast(horizon,S::prepared,125.,10);
    if(forecast.break_even_calls!=3.||forecast.minimum_saving_us!=50.||forecast.net_saving_us!=375.||!forecast.amortizes)return 15;
    if(A::forecast(horizon,S::prepared,125.,2).amortizes)return 16;
    const auto small=data(65,17),valid=data(65,43);
    A short_plan(programs[0],small,valid,true,64u*1024u*1024u,1);
    if(short_plan.strategy()!=S::scalar||short_plan.cost_report().tuned||short_plan.cost_report().calibration_calls||!same(short_plan.execute(valid),programs[0].evaluate(valid,true)))return 17;
    A long_plan(programs[0],small,valid,true,64u*1024u*1024u,1000);
    if(!long_plan.cost_report().tuned||long_plan.cost_report().calibration_calls>250||!same(long_plan.execute(valid),programs[0].evaluate(valid,true)))return 18;
    // A long add/sub chain needs only two materialized forward buffers.
    std::vector<P::Step> chain;
    for(std::size_t i=0;i<24;++i)chain.push_back({i%2?C::sub:C::add,i?i+1:0,1,0.});
    const P chain_program(2,chain,25);
    for(bool reverse:{false,true}){
        A plan(chain_program,small,valid,reverse);
        if(plan.planned_slots()!=2||!same(plan.execute(valid),chain_program.evaluate(valid,reverse)))return 19;
        for(const auto& e:plan.evidence())if(!e.qualified)return 20;
    }
    // Random DAGs include reused operands, unused nodes, roots that are
    // inputs or internal nodes, and live multiplications pinned for AD.
    std::mt19937 rng(2601);std::size_t random_cells=0;
    for(unsigned trial=0;trial<100;++trial){
        const std::size_t count=1+rng()%20,n=1+trial%33;
        std::vector<P::Step> code;
        for(std::size_t i=0;i<count;++i)code.push_back({static_cast<C>(rng()%4),rng()%(2+i),rng()%(2+i),static_cast<double>(static_cast<int>(rng()%7)-3)/8.});
        const P p(2,code,rng()%(2+count));
        const auto a=data(n,trial+17),b=data(n,trial+43),heldout=data(n,trial+97);
        A plan(p,a,b,true);
        for(const auto& e:plan.evidence())if(!e.qualified)return 21;
        if(!same(plan.execute(heldout),p.evaluate(heldout,true)))return 22;
        random_cells+=n;
    }
    std::printf("Reuse: short calibration %zu calls, long %zu calls, forecast %.0f calls, chain 24 -> 2 slots, %zu random cells passed\n",short_plan.cost_report().calibration_calls,long_plan.cost_report().calibration_calls,forecast.break_even_calls,random_cells);
    std::printf("PASS: %zu adaptive plans, %zu independent held-out cells, stable dispatch, memory cap and recovery\n",plans,cells);
}
