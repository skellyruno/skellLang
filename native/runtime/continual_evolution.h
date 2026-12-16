#pragma once
#include "continual_head.h"
#include <numeric>
#include <utility>
namespace skell::awaken {
// Bounded supervised feature-subset search, not arbitrary feature synthesis.
// Validation rows must be independent of training; final test stays external.
struct EvolutionResult {
    ContinualHead model;
    std::vector<std::size_t> indices;
    std::size_t baseline_correct, selected_correct, evaluated, source_features;
    std::vector<double> transform(const std::vector<double>& x)const{
        if(x.size()!=source_features)throw std::invalid_argument("evolution feature shape");
        std::vector<double> z;z.reserve(indices.size());
        for(auto i:indices){if(i>=x.size())throw std::invalid_argument("evolution feature shape");z.push_back(x[i]);}
        return z;
    }
};
inline EvolutionResult evolve(const ContinualHead& source,const std::vector<double>& x,const std::vector<std::size_t>& y){
    const auto d=source.features(),c=source.classes();
    if(!source.seen()||y.empty()||y.size()>4096||x.size()!=y.size()*d)throw std::invalid_argument("evolution validation shape");
    std::vector<std::size_t> support(c),identity(d),fold(y.size());std::iota(identity.begin(),identity.end(),0);
    for(std::size_t i=0;i<y.size();++i){const auto label=y[i];if(label>=c)throw std::invalid_argument("evolution label");fold[i]=support[label]++%2;}
    for(auto n:support)if(n<8)throw std::invalid_argument("evolution class coverage");
    for(double v:x)if(!std::isfinite(v)||std::abs(v)>100.)throw std::invalid_argument("evolution feature domain");
    auto score=[&](const ContinualHead& model,const std::vector<std::size_t>& indices){
        std::vector<std::size_t> correct(2*c);std::vector<double> row(indices.size());
        for(std::size_t r=0;r<y.size();++r){for(std::size_t j=0;j<indices.size();++j)row[j]=x[r*d+indices[j]];if(model.predict(row)==y[r])++correct[fold[r]*c+y[r]];}
        return correct;
    };
    const auto base=score(source,identity);const auto total=[](const auto& v){return std::accumulate(v.begin(),v.end(),std::size_t(0));};
    EvolutionResult result{source,identity,total(base),total(base),0,d};
    auto order=identity;std::vector<double> importance(d);
    for(std::size_t i=0;i<d;++i){double mean=0.;for(std::size_t k=0;k<c;++k)mean+=source.weights()[i*c+k]/double(c);for(std::size_t k=0;k<c;++k){const auto v=source.weights()[i*c+k]-mean;importance[i]+=v*v;}}
    std::stable_sort(order.begin(),order.end(),[&](auto a,auto b){return importance[a]>importance[b];});
    for(std::size_t m=1;;m=std::min(d,m*2)){
        auto subset=std::vector<std::size_t>(order.begin(),order.begin()+m);std::sort(subset.begin(),subset.end());
        std::vector<double> a(m*d),shift(m);for(std::size_t i=0;i<m;++i)a[i*d+subset[i]]=1.;
        const auto projected=source.projected_features(m,a,shift);
        for(double factor:{.25,1.,4.}){
            const auto ridge=std::clamp(source.ridge()*factor,.001,1000.);
            auto candidate=projected.retuned_ridge(ridge);++result.evaluated;
            const auto s=score(candidate,subset);bool safe=true;for(std::size_t k=0;k<2*c;++k)if(s[k]<base[k])safe=false;
            const auto n=total(s);
            if(safe&&(n>result.selected_correct||(n==result.selected_correct&&m<result.indices.size()))){result.model=std::move(candidate);result.indices=subset;result.selected_correct=n;}
        }
        if(m==d)break;
    }
    return result;
}
}
