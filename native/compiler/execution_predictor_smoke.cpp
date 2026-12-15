#include "execution_predictor.h"
#include <cstdio>
#include <random>
using P=skell::math::ElementwiseProgram;
using A=skell::math::AdaptiveElementwiseProgram;
using M=skell::math::ExecutionPredictor;
using S=A::Strategy;
using C=P::Code;
constexpr std::size_t budget=64u*1024u*1024u;
const std::string env="predictor-fixture-strict-v1";
static std::vector<P::Buffer> data(std::size_t n,unsigned seed){
    std::mt19937 rng(seed);std::vector<P::Buffer> out(2,P::Buffer(n));
    for(auto& row:out)for(auto& x:row)x=static_cast<double>(static_cast<int>(rng()%127)-63)/67.;
    return out;
}
static bool same(const P::Result& a,const P::Result& b){
    if(a.values.size()!=b.values.size()||a.gradients.size()!=b.gradients.size())return false;
    if(std::memcmp(a.values.data(),b.values.data(),a.values.size()*sizeof(double)))return false;
    for(std::size_t i=0;i<a.gradients.size();++i)if(a.gradients[i].size()!=b.gradients[i].size()||std::memcmp(a.gradients[i].data(),b.gradients[i].data(),a.gradients[i].size()*sizeof(double)))return false;
    return true;
}
// Different instruction topology per family; held-out families are not
// mere changes to constants, input data or dimensions.
static P family(unsigned id){
    if(id==9)return P(2,{{C::mul,0,0,0.},{C::mul,1,1,0.},{C::add,2,3,0.},{C::mul,0,1,0.},{C::sub,4,5,0.}},6);
    if(id==10)return P(2,{{C::add,0,1,0.},{C::sub,0,1,0.},{C::mul,2,3,0.},{C::literal,0,0,.125},{C::add,4,5,0.},{C::mul,6,2,0.}},7);
    if(id==11)return P(2,{{C::literal,0,0,-0.},{C::mul,0,2,0.},{C::add,3,1,0.},{C::mul,4,4,0.},{C::sub,5,0,0.},{C::add,0,1,0.}},6);
    std::vector<P::Step> steps;
    for(unsigned i=0;i<id+2;++i){
        const auto op=id%3==0?C::add:id%3==1?(i%2?C::mul:C::sub):(i%3?C::add:C::mul);
        const std::size_t a=i?static_cast<std::size_t>(i+1):0u,b=id%3==1&&i%2?a:1u;
        steps.push_back({op,a,b,0.});
    }
    return P(2,steps,steps.size()+1);
}
int main(){
    try{
        std::vector<A::Profile> training,validation;
        for(unsigned id=0;id<9;++id)for(bool reverse:{false,true})for(std::size_t n:{65u,1025u,4097u}){
            A plan(family(id),data(n,17),data(n,43),reverse,budget,1000,env);
            (id<6?training:validation).push_back(A::decode_profile(A::encode_profile(plan.profile())));
        }
        const M model(training,validation);
        std::printf("Validation: %zu training, %zu disjoint validation profiles; normalized cost learned %.6f global %.6f shape-only %.6f, structure %s, policy %u\n",training.size(),validation.size(),model.learned_cost(),model.constant_cost(),model.shape_cost(),model.enabled()?"enabled":"abstain",model.policy());
        try{const M leaked(training,training);(void)leaked;return 1;}catch(const std::invalid_argument&){}
        std::size_t cells=0,tested=0,accepted=0,evaluations=0,full_evaluations=0,correct=0;double predicted_cost=0.,oracle_cost=0.;
        for(unsigned id=9;id<12;++id)for(bool reverse:{false,true})for(std::size_t n:{65u,513u,4097u}){
            const auto p=family(id);const auto a=data(n,71),b=data(n,89),heldout=data(n,123);
            const auto key=A::describe(p,n,reverse,env,budget);
            // Audit the experimental model even when the admission gate
            // abstains; do not imply the recommendation is deployed.
            const auto proposal=model.experimental(key);
            const auto recommendation=model.recommend(key);
            if(!model.policy()&&recommendation!=S::scalar)return 2;
            if(model.experimental(A::describe(p,n,reverse,"other-machine",budget))!=S::scalar)return 3;
            const A::Prediction hint{key,recommendation};
            A quick(p,a,b,reverse,budget,1000,env,nullptr,&hint);
            A full(p,a,b,reverse,budget,1000,env);
            if(!same(quick.execute(heldout),p.evaluate(heldout,reverse)))return 4;
            if(quick.cost_report().prediction_tested){
                if(quick.cost_report().calibration_calls>16)return 5;
                ++tested;accepted+=quick.cost_report().prediction_accepted?1u:0u;
                try{(void)quick.profile();return 6;}catch(const std::logic_error&){}
            }
            evaluations+=quick.cost_report().calibration_calls;full_evaluations+=full.cost_report().calibration_calls;
            const auto ratio=[&](S s){for(const auto& e:full.evidence())if(e.strategy==s&&e.qualified)return std::max(e.median_us[0]/full.evidence().front().median_us[0],e.median_us[1]/full.evidence().front().median_us[1]);return 1.;};
            predicted_cost+=ratio(proposal);oracle_cost+=ratio(A::choose(full.evidence()));correct+=proposal==A::choose(full.evidence())?1u:0u;
            cells+=n;
        }
        const auto p=family(10);const auto a=data(65,17),b=data(65,43);
        const A::Prediction wrong{A::describe(p,65,true,"other-machine",budget),S::prepared};
        A fallback(p,a,b,true,budget,1,env,nullptr,&wrong);
        if(fallback.cost_report().prediction_tested||fallback.cost_report().calibration_calls)return 7;
        const A::Prediction good{A::describe(p,65,true,env,budget),S::prepared};
        A short_plan(p,a,b,true,budget,1,env,nullptr,&good);
        if(short_plan.cost_report().prediction_tested||short_plan.cost_report().calibration_calls)return 8;
        A limited(p,a,b,true,65*3*sizeof(double)+1152,1000,env,nullptr,&good);
        if(limited.cost_report().prediction_tested||limited.strategy()!=S::scalar)return 9;
        auto invalid=b;invalid[0][0]=std::numeric_limits<double>::infinity();
        try{A bad(p,a,invalid,true,budget,1000,env,nullptr,&good);return 10;}catch(const std::domain_error&){}
        std::printf("Test: 18 unseen plans, %zu output cells, structural prediction %zu/18 oracle matches, normalized cost %.6f oracle %.6f\n",cells,correct,predicted_cost/18.,oracle_cost/18.);
        std::printf("Quick qualification: %zu tested, %zu accepted, %zu evaluations versus %zu full, bitwise parity and safe fallback\n",tested,accepted,evaluations,full_evaluations);
        std::puts("PASS: predictive qualification, disjoint structures, memory/horizon/identity gates");
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 11;}
}
