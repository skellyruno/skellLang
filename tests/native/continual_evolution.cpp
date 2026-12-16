#include "../../native/runtime/continual_evolution.h"
#include <iostream>
#include <random>
#include <sstream>
using namespace skell::awaken;
static void require(bool b){if(!b)throw std::runtime_error("evolution parity");}
int main(){try{
    std::size_t checked=0,selected=0,baseline=0,features=0,candidates=0;
    for(unsigned seed=0;seed<12;++seed){
        constexpr std::size_t d=32,c=2;
        std::mt19937_64 rng(4150+seed);
        auto sample=[&](std::size_t n){std::pair<std::vector<double>,std::vector<std::size_t>> out;for(std::size_t i=0;i<n;++i){const auto k=i%2;out.second.push_back(k);for(std::size_t j=0;j<d;++j){const auto noise=double(int(rng()%33)-16)/16.;out.first.push_back(j==seed?double(2*int(k)-1)*3.+noise:noise);}}return out;};
        auto train=sample(192),valid=sample(128),test=sample(256);
        ContinualHead h(d,c,.5);h.learn(train.first,train.second);auto original=h.weights();
        const auto e=evolve(h,valid.first,valid.second);require(e.indices.size()==1&&e.indices[0]==seed&&e.selected_correct>=e.baseline_correct&&h.weights()==original);
        const auto repeat=evolve(h,valid.first,valid.second);require(repeat.indices==e.indices&&repeat.model.weights()==e.model.weights());
        std::stringstream cp;e.model.write(cp);auto restored=ContinualHead::read(cp);
        for(std::size_t i=0;i<test.second.size();++i){std::vector<double> row(test.first.begin()+i*d,test.first.begin()+(i+1)*d);auto z=e.transform(row);baseline+=h.predict(row)==test.second[i];selected+=restored.predict(z)==test.second[i];++checked;}
        features+=e.indices.size();candidates+=e.evaluated;
        try{(void)evolve(h,{0.},{0});throw std::runtime_error("accepted invalid validation");}catch(const std::invalid_argument&){}
    }
    require(baseline==checked&&selected==checked);
    // XOR of two signs is not linearly separable; use a separate two-feature
    // additive task where a one-feature model cannot preserve class recall.
    ContinualHead h(2,3,.5);std::vector<double> x;std::vector<std::size_t> y;
    for(int i=0;i<96;++i){auto k=std::size_t(i%3);y.push_back(k);x.insert(x.end(),{k==1?3.:0.,k==2?3.:0.});}h.learn(x,y);
    std::vector<double> v;std::vector<std::size_t> labels;for(int i=0;i<48;++i){auto k=std::size_t(i%3);labels.push_back(k);v.insert(v.end(),{k==1?3.:0.,k==2?3.:0.});}
    auto e=evolve(h,v,labels);require(e.indices.size()==2&&e.selected_correct==labels.size());
    std::cout<<"PASS: "<<checked<<" unseen predictions; baseline "<<baseline<<", selected "<<selected<<"; "<<features<<" / 384 features retained; "<<candidates<<" candidates evaluated; class regression fallback\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
