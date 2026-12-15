#pragma once
// Small deterministic reward predictor. It is never a promotion oracle.
// Fit on earlier complete generations, score on the latest complete
// generation, and reject the predictor unless it beats a constant.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>
namespace skell::awaken {
constexpr std::size_t policy_features=12;
using Features=std::array<double,policy_features>;
struct Observation {Features x;double reward;};
class RewardNetwork {
    static constexpr std::size_t hidden=6;
    std::array<Features,hidden> weights_{};
    std::array<double,hidden> bias_{},output_{};
    double intercept_=0.;
public:
    RewardNetwork(){
        for(std::size_t i=0;i<hidden;++i){
            output_[i]=.05*static_cast<double>(i+1);
            for(std::size_t j=0;j<policy_features;++j)
                weights_[i][j]=.02*static_cast<double>(static_cast<int>((i*11+j*7)%13)-6);
        }
    }
    std::array<double,hidden> activations(const Features& x) const{
        std::array<double,hidden> a{};
        for(std::size_t i=0;i<hidden;++i){
            double z=bias_[i];
            for(std::size_t j=0;j<policy_features;++j)z+=weights_[i][j]*x[j];
            a[i]=std::tanh(z);
        }
        return a;
    }
    double predict(const Features& x) const{
        const auto a=activations(x);double y=intercept_;
        for(std::size_t i=0;i<hidden;++i)y+=output_[i]*a[i];
        return y;
    }
    void fit(const std::vector<Observation>& train){
        if(train.empty())return;
        for(unsigned epoch=0;epoch<60;++epoch)for(const auto& row:train){
            const auto a=activations(row.x);
            double pred=intercept_;
            for(std::size_t i=0;i<hidden;++i)pred+=output_[i]*a[i];
            const double error=std::max(-3.,std::min(3.,pred-row.reward)),rate=.01;
            intercept_-=rate*error;
            for(std::size_t i=0;i<hidden;++i){
                const double grad=error*output_[i]*(1.-a[i]*a[i]);
                output_[i]-=rate*error*a[i];
                bias_[i]-=rate*grad;
                for(std::size_t j=0;j<policy_features;++j)weights_[i][j]-=rate*grad*row.x[j];
            }
        }
    }
};
struct Policy {
    RewardNetwork network;
    double baseline_error=0.,learned_error=0.;
    bool enabled=false;
    double score(const Features& x) const{return enabled?std::max(-1.,std::min(1.,network.predict(x))):0.;}
};
inline Policy qualify_policy(const std::vector<Observation>& train,const std::vector<Observation>& holdout){
    Policy p;if(train.size()<12||holdout.size()<4)return p;
    double mean=0.;for(const auto& row:train)mean+=row.reward;
    mean/=static_cast<double>(train.size());
    p.network.fit(train);
    for(const auto& row:holdout){
        const double a=mean-row.reward,b=p.network.predict(row.x)-row.reward;
        p.baseline_error+=a*a;p.learned_error+=b*b;
    }
    p.baseline_error/=static_cast<double>(holdout.size());p.learned_error/=static_cast<double>(holdout.size());
    p.enabled=std::isfinite(p.learned_error)&&p.learned_error+.001<p.baseline_error*.95;
    return p;
}
}
