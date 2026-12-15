#include "execution_predictor.h"
#include <cstdio>
#include <random>
using P=skell::math::ElementwiseProgram;
using A=skell::math::AdaptiveElementwiseProgram;
using M=skell::math::ExecutionPredictor;
using Law=skell::math::ExecutionCostLaw;
using C=P::Code;
constexpr std::size_t budget=64u*1024u*1024u;
const std::string environment="cost-law-fixture-v1";
static std::vector<P::Buffer> data(std::size_t n,unsigned seed){
    std::mt19937 r(seed);std::vector<P::Buffer> out(2,P::Buffer(n));
    for(auto& row:out)for(auto& x:row)x=static_cast<double>(static_cast<int>(r()%127)-63)/127.;
    return out;
}
// Entire families withheld, not merely unseen values. Chain depth,
// branching, dead instructions, multiplication density and sharing vary.
static P family(unsigned id){
    const unsigned count=3+(id*7)%29;
    std::vector<P::Step> steps;
    for(unsigned i=0;i<count;++i){
        const std::size_t a=i?static_cast<std::size_t>(i+1):0u;
        if(id%4==0)steps.push_back({C::add,a,1,0.});
        else if(id%4==1)steps.push_back({i%3==0?C::sub:C::mul,a,i%3==2?a:1u,0.});
        else if(id%4==2)steps.push_back({i%5==0?C::literal:i%2?C::add:C::mul,a,i?static_cast<std::size_t>((i*3)%(i+2)):1u,.125});
        else steps.push_back({i%3==0?C::mul:C::sub,a,static_cast<std::size_t>(i/2),0.});
    }
    return P(2,steps,steps.size()+1-(id%4==2?1u:0u));
}
static bool same(const P::Result& a,const P::Result& b){
    if(a.values.size()!=b.values.size()||a.gradients.size()!=b.gradients.size())return false;
    if(std::memcmp(a.values.data(),b.values.data(),a.values.size()*sizeof(double)))return false;
    for(std::size_t i=0;i<a.gradients.size();++i)if(a.gradients[i].size()!=b.gradients[i].size()||std::memcmp(a.gradients[i].data(),b.gradients[i].data(),a.gradients[i].size()*sizeof(double)))return false;
    return true;
}
int main(){
    try{
        // Known additive timing law with independent feature variation.
        std::vector<Law::Sample> synthetic;
        for(std::size_t i=0;i<7;++i)for(unsigned j=1;j<=3;++j){Law::Features f{};f[i]=static_cast<double>(j);synthetic.push_back({f,static_cast<double>(j*(i+1))});}
        const Law exact(synthetic);
        if(std::abs(exact.predict({1.,2.,3.,4.,5.,6.,7.})-140.)>.001)return 1;
        try{auto bad=synthetic;bad[0].us=1e-300;(void)Law(bad);return 2;}catch(const std::invalid_argument&){}
        std::vector<A::Profile> train,validation;
        for(unsigned id=0;id<12;++id)for(bool reverse:{false,true})for(std::size_t n:{3u,129u,4097u,16385u}){
            A plan(family(id),data(n,17),data(n,43),reverse,budget,1000,environment);
            (id<8?train:validation).push_back(A::decode_profile(A::encode_profile(plan.profile())));
        }
        const M model(train,validation);
        if(!model.cost_validation_estimates())return 9;
        std::printf("Validation: %zu train, %zu disjoint profiles; absolute mean log-error law %.6f vs affine size %.6f; normalized selection cost law %.6f vs global %.6f shape %.6f structural %.6f; policy %u\n",train.size(),validation.size(),model.physical_error(),model.linear_error(),model.physical_cost(),model.constant_cost(),model.shape_cost(),model.learned_cost(),model.policy());
        std::size_t cases=0,estimates=0,cells=0,correct=0,quick_calls=0,full_calls=0,accepted=0;
        double physical=0.,linear=0.,regret=0.,oracle=0.;
        for(unsigned id=12;id<16;++id)for(bool reverse:{false,true})for(std::size_t n:{7u,513u,8193u,24577u}){
            const auto p=family(id);const auto key=A::describe(p,n,reverse,environment,budget);
            // Predictions are constructed BEFORE calibration or evaluation of this program.
            const auto prediction=model.estimate(key),baseline=model.linear_estimate(key);
            if(!prediction.available[0]||!baseline.available[0])return 3;
            const auto chosen=model.recommend(key);
            const A::Prediction hint{key,chosen};
            const auto a=data(n,71),b=data(n,89),heldout=data(n,123);
            A quick(p,a,b,reverse,budget,1000,environment,nullptr,&hint);
            A full(p,a,b,reverse,budget,1000,environment);
            if(!same(quick.execute(heldout),p.evaluate(heldout,reverse)))return 4;
            if(quick.cost_report().prediction_tested&&quick.cost_report().calibration_calls>16)return 5;
            quick_calls+=quick.cost_report().calibration_calls;full_calls+=full.cost_report().calibration_calls;
            if(quick.cost_report().prediction_accepted)++accepted;
            const auto& e=full.evidence();
            const auto actual=[&](A::Strategy s){for(const auto& t:e)if(t.strategy==s&&t.qualified)return std::max(t.median_us[0]/e.front().median_us[0],t.median_us[1]/e.front().median_us[1]);return 1.;};
            unsigned predicted=0;double low=.95;
            for(unsigned i=1;i<3;++i)if(prediction.available[i]&&prediction.us[i]/prediction.us[0]<low){low=prediction.us[i]/prediction.us[0];predicted=i;}
            const auto best=A::choose(e);
            if(static_cast<A::Strategy>(predicted)==best)++correct;
            regret+=actual(static_cast<A::Strategy>(predicted));oracle+=actual(best);
            for(const auto& t:e){const auto i=static_cast<unsigned>(t.strategy);if(!t.qualified||!prediction.available[i]||!baseline.available[i])continue;
                const auto us=std::max(t.median_us[0],t.median_us[1]);physical+=std::abs(std::log(prediction.us[i]/us));linear+=std::abs(std::log(baseline.us[i]/us));++estimates;}
            ++cases;cells+=n;
        }
        if(!estimates)return 6;
        if(model.estimate(A::describe(family(13),513,true,"other-cpu",budget)).available[0]||model.estimate(A::describe(family(13),65537,true,environment,budget)).available[0]||model.estimate(train.front().key).available[0])return 7;
        std::printf("Test: %zu unseen plans, %zu timing estimates, %zu held-out cells; mean absolute log-error law %.6f vs affine size %.6f; law oracle matches %zu/%zu, cost %.6f oracle %.6f\n",cases,estimates,cells,physical/static_cast<double>(estimates),linear/static_cast<double>(estimates),correct,cases,regret/static_cast<double>(cases),oracle/static_cast<double>(cases));
        std::printf("Quick qualification: %zu accepted, %zu evaluations vs %zu full; bitwise parity, unknown hardware and extrapolation abstention\n",accepted,quick_calls,full_calls);
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 8;}
}
