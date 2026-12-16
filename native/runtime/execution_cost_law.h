#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <vector>
namespace skell::math {
// Nonnegative additive timing law. Fit relative residuals rather than
// letting the largest workloads dominate. Features are bounded proxies,
// not measured hardware counters. No extrapolation guarantee.
class ExecutionCostLaw {
public:
    using Features=std::array<double,7>;
    struct Sample {Features work;double us;};
private:
    Features scale_{},weights_{};
    bool fitted_=false;
public:
    explicit ExecutionCostLaw(const std::vector<Sample>& samples){
        if(samples.size()<6||samples.size()>256)throw std::invalid_argument("cost law sample budget");
        for(const auto& s:samples){
            if(!(s.us>=1e-9)||s.us>1e12||!std::isfinite(s.us))throw std::invalid_argument("cost law timing");
            for(std::size_t j=0;j<scale_.size();++j){
                const auto x=s.work[j];if(!(x>=0.)||x>1e12||!std::isfinite(x))throw std::invalid_argument("cost law work");
                scale_[j]=std::max(scale_[j],x);
            }
        }
        for(auto& x:scale_)x=std::max(x,1.);
        std::vector<Features> design;design.reserve(samples.size());
        for(const auto& s:samples){Features row{};for(std::size_t j=0;j<row.size();++j)row[j]=s.work[j]/scale_[j]/s.us;design.push_back(row);}
        // Coordinate descent on nonnegative least squares, tiny ridge for
        // correlated proxies. Fixed iteration budget and deterministic order.
        std::vector<double> residual(samples.size(),1.);
        for(unsigned sweep=0;sweep<240;++sweep)for(std::size_t j=0;j<weights_.size();++j){
            double dot=0.,norm=0.;
            for(std::size_t i=0;i<design.size();++i){const auto x=design[i][j];dot+=x*(residual[i]+x*weights_[j]);norm+=x*x;}
            const auto next=norm>0.?std::max(0.,dot/(norm*(1.+1e-6))):0.;
            const auto change=next-weights_[j];weights_[j]=next;
            for(std::size_t i=0;i<design.size();++i)residual[i]-=design[i][j]*change;
        }
        fitted_=true;
    }
    double predict(const Features& work)const{
        double us=0.;
        for(std::size_t j=0;j<work.size();++j){if(!(work[j]>=0.)||work[j]>1e12||!std::isfinite(work[j]))throw std::invalid_argument("cost law work");us+=weights_[j]*work[j]/scale_[j];}
        if(!fitted_||!(us>0.)||!std::isfinite(us))throw std::domain_error("cost law prediction");
        return us;
    }
};
}
