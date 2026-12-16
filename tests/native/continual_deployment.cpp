#include "../../native/runtime/continual_deployment.h"
#include <iostream>
#include <random>
using namespace skell::awaken;
static void check(bool ok){if(!ok)throw std::runtime_error("deployment mismatch");}
template<class F> static void reject(F f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("invalid accepted");}
int main(){try{
    std::size_t cases=0;std::mt19937_64 rng(4201);
    for(std::size_t signal=0;signal<16;++signal){
        constexpr std::size_t d=16;ContinualHead h(d,2,.5);
        auto sample=[&](std::size_t n){std::pair<std::vector<double>,std::vector<std::size_t>> z;for(std::size_t i=0;i<n;++i){z.second.push_back(i%2);for(std::size_t j=0;j<d;++j)z.first.push_back(j==signal?double(int(i%2)*2-1)*3.:double(int(rng()%17)-8)/16.);}return z;};
        auto tr=sample(128),va=sample(64),te=sample(256);h.learn(tr.first,tr.second);auto e=evolve(h,va.first,va.second);
        Deployment model(e.model,d,e.indices,"synthetic.v1");auto q=qualify(h,model,te.first,te.second);check(q.accepted&&q.candidate_correct==256&&q.regressions==0);
        std::stringstream cp;model.write(cp);auto raw=cp.str();auto restored=Deployment::read(cp,"synthetic.v1");check(restored.indices()==e.indices);
        for(std::size_t i=0;i<te.second.size();++i){std::vector<double> row(te.first.begin()+i*d,te.first.begin()+(i+1)*d);check(restored.predict(row)==model.predict(row));++cases;}
        reject([&]{std::stringstream bad(raw);Deployment::read(bad,"other.v1");});reject([&]{Deployment wrong(e.model,d,{d},"synthetic.v1");});
        auto row=std::vector<double>(d,0.);row[(signal+1)%d]=std::numeric_limits<double>::quiet_NaN();reject([&]{model.predict(row);});
        ContinualHead inverted(1,2,.5);inverted.learn({-3.,3.},{1,0});Deployment bad(inverted,d,{signal},"synthetic.v1");auto fail=qualify(h,bad,te.first,te.second);check(!fail.accepted&&fail.regressions==256);
    }
    std::cout<<"PASS: "<<cases<<" restored predictions; 16 rejected regressing candidates; schema, mapping and unused input checks\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
