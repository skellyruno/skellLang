#include "adaptive_elementwise.h"
#include <cstdio>
#include <iostream>
#include <random>
using P=skell::math::ElementwiseProgram;
using A=skell::math::AdaptiveElementwiseProgram;
using S=A::Strategy;
static constexpr std::size_t budget=64u*1024u*1024u;
static const std::string environment="profile-fixture-strict-v1";
static std::vector<P::Buffer> data(std::size_t n,unsigned seed){
    std::mt19937 rng(seed);std::vector<P::Buffer> result(2,P::Buffer(n));
    for(auto& row:result)for(auto& x:row)x=static_cast<double>(static_cast<int>(rng()%127)-63)/67.;
    return result;
}
static bool same(const P::Result& a,const P::Result& b){
    if(a.values.size()!=b.values.size()||a.gradients.size()!=b.gradients.size())return false;
    if(std::memcmp(a.values.data(),b.values.data(),a.values.size()*sizeof(double)))return false;
    for(std::size_t i=0;i<a.gradients.size();++i)
        if(a.gradients[i].size()!=b.gradients[i].size()||std::memcmp(a.gradients[i].data(),b.gradients[i].data(),a.gradients[i].size()*sizeof(double)))return false;
    return true;
}
static P polynomial(){
    using C=P::Code;
    return P(2,{{C::mul,0,0,0.},{C::add,0,1,0.},{C::mul,1,3,0.},{C::add,2,4,0.}},5);
}
int main(int argc,char** argv){
    try{
        if(argc==2&&std::string(argv[1])=="--emit"){
            A fresh(polynomial(),data(4097,17),data(4097,43),true,budget,1000,environment);
            std::cout<<A::encode_profile(fresh.profile());return std::cout?0:1;
        }
        if(argc==2&&std::string(argv[1])=="--reuse"){
            std::string encoded;char ch=0;
            while(std::cin.get(ch)){if(encoded.size()==8192)return 2;encoded+=ch;}
            const auto profile=A::decode_profile(encoded);
            A cached(polynomial(),data(4097,71),data(4097,89),true,budget,1000,environment,&profile);
            if(!cached.cost_report().profile_reused||cached.cost_report().calibration_calls!=4||!same(cached.execute(data(4097,123)),polynomial().evaluate(data(4097,123),true)))return 3;
            std::printf("PASS: cross-process profile, 4 untimed requalification evaluations, %.3f us preparation\n",cached.cost_report().preparation_us);return 0;
        }
        if(argc!=1)return 4;
        using C=P::Code;
        const std::vector<P> programs{polynomial(),P(2,{{C::sub,0,1,0.},{C::mul,2,2,0.}},3),P(2,{{C::literal,0,0,-0.},{C::mul,0,2,0.},{C::add,3,1,0.}},4)};
        std::size_t profiles=0,cells=0,old_calls=0,new_calls=0;
        for(const auto& p:programs)for(bool reverse:{false,true})for(std::size_t n:{3u,65u,4097u}){
            A fresh(p,data(n,17),data(n,43),reverse,budget,1000,environment);
            const auto encoded=A::encode_profile(fresh.profile());
            const auto profile=A::decode_profile(encoded);
            if(A::encode_profile(profile)!=encoded)return 5;
            A cached(p,data(n,71),data(n,89),reverse,budget,1000,environment,&profile);
            if(!cached.cost_report().profile_reused||cached.cost_report().tuned||cached.cost_report().calibration_calls!=4||fresh.strategy()!=cached.strategy())return 6;
            old_calls+=fresh.cost_report().calibration_calls;new_calls+=cached.cost_report().calibration_calls;
            for(unsigned seed:{123u,127u,131u}){
                const auto input=data(n,seed);
                if(!same(cached.execute(input),p.evaluate(input,reverse)))return 7;
                cells+=n;
            }
            auto invalid=data(n,123);invalid[0][0]=std::numeric_limits<double>::quiet_NaN();
            try{(void)cached.execute(invalid);return 8;}catch(const std::domain_error&){}
            if(!same(cached.execute(data(n,127)),p.evaluate(data(n,127),reverse)))return 9;
            ++profiles;
        }
        const auto p=polynomial();const auto train=data(65,17),valid=data(65,43);
        A fresh(p,train,valid,true,budget,1000,environment);
        const auto profile=fresh.profile();
        const auto miss=[&](const P& recipe,std::size_t n,bool reverse,std::size_t bytes,const std::string& tag,const A::Profile& hint){
            A plan(recipe,data(n,71),data(n,89),reverse,bytes,16,tag,&hint);
            return !plan.cost_report().profile_reused&&!plan.cost_report().tuned&&plan.cost_report().calibration_calls==0&&same(plan.execute(data(n,123)),recipe.evaluate(data(n,123),reverse));
        };
        if(!miss(p,66,true,budget,environment,profile)||!miss(p,65,false,budget,environment,profile)||!miss(p,65,true,budget-1,environment,profile)||!miss(p,65,true,budget,"other-machine-build",profile)||!miss(programs[1],65,true,budget,environment,profile))return 10;
        auto incorrect=profile;++incorrect.evidence.front().bytes;if(!miss(p,65,true,budget,environment,incorrect))return 11;
        const P negative(2,{{C::literal,0,0,-0.}},2),positive(2,{{C::literal,0,0,0.}},2);
        A sign(negative,train,valid,true,budget,1000,environment);
        if(!miss(positive,65,true,budget,environment,sign.profile()))return 12;
        A one(p,train,valid,true,budget,1,environment,&profile);
        if(one.cost_report().profile_reused||one.cost_report().calibration_calls!=0)return 13;
        auto bad=valid;bad[0][0]=std::numeric_limits<double>::infinity();
        try{A invalid(p,train,bad,true,budget,1000,environment,&profile);return 14;}catch(const std::domain_error&){}
        const auto encoded=A::encode_profile(profile);
        for(const auto& malformed:std::vector<std::string>{"",encoded+"junk",std::string(8193,'x'),"SKELL-ELEMENTWISE-PROFILE-1\nk\n2\n0 1 1 1\n0 1 1 1\n","SKELL-ELEMENTWISE-PROFILE-1\nk\n1\n0 1 -1 1\n","SKELL-ELEMENTWISE-PROFILE-1\nk\n4\n"}){
            try{(void)A::decode_profile(malformed);return 15;}catch(const std::invalid_argument&){}
        }
        try{(void)one.profile();return 16;}catch(const std::logic_error&){}
        std::printf("PASS: %zu profiles, %zu held-out cells, fresh %zu vs cached %zu calibration evaluations; version/shape/mode/program/budget/identity/byte invalidation and malformed records\n",profiles,cells,old_calls,new_calls);
        // Measure preparation separately on a larger case; not a latency guarantee.
        std::array<double,7> cold{},warm{};
        const auto a=data(4097,17),b=data(4097,43),c=data(4097,71),d=data(4097,89);
        A initial(p,a,b,true,budget,1000,environment);const auto stored=initial.profile();
        for(std::size_t i=0;i<cold.size();++i){
            const auto fresh_measure=[&](){A plan(p,a,b,true,budget,1000,environment);return plan.cost_report().preparation_us;};
            const auto cache_measure=[&](){A plan(p,c,d,true,budget,1000,environment,&stored);if(!plan.cost_report().profile_reused)throw std::logic_error("expected profile hit");return plan.cost_report().preparation_us;};
            if(i%2){warm[i]=cache_measure();cold[i]=fresh_measure();}else{cold[i]=fresh_measure();warm[i]=cache_measure();}
        }
        std::sort(cold.begin(),cold.end());std::sort(warm.begin(),warm.end());
        std::printf("4097-cell plan preparation median, 7 paired trials: fresh %.3f us cached %.3f us (%.3fx)\n",cold[3],warm[3],cold[3]/warm[3]);
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 17;}
}
