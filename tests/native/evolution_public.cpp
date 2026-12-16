#include "../../native/runtime/continual_evolution.h"
#include <iostream>
using namespace skell::awaken;
int main(){try{
    std::size_t d,c,n,v,t;double ridge;
    if(!(std::cin>>d>>c>>n>>v>>t>>ridge)||n>4096||v>4096||t>4096)return 1;
    ContinualHead h(d,c,ridge);
    auto read=[&](std::size_t rows){std::pair<std::vector<double>,std::vector<std::size_t>> out;out.first.resize(rows*d);out.second.resize(rows);for(std::size_t i=0;i<rows;++i){if(!(std::cin>>out.second[i])||out.second[i]>=c)throw std::invalid_argument("label");for(std::size_t j=0;j<d;++j)if(!(std::cin>>out.first[i*d+j]))throw std::invalid_argument("row");}return out;};
    auto train=read(n),valid=read(v),test=read(t);h.learn(train.first,train.second);auto e=evolve(h,valid.first,valid.second);
    std::size_t base=0,selected=0;for(std::size_t i=0;i<t;++i){std::vector<double> row(test.first.begin()+i*d,test.first.begin()+(i+1)*d);base+=h.predict(row)==test.second[i];selected+=e.model.predict(e.transform(row))==test.second[i];}
    std::cout<<d<<' '<<e.indices.size()<<' '<<e.baseline_correct<<' '<<e.selected_correct<<' '<<v<<' '<<base<<' '<<selected<<' '<<t<<' '<<e.evaluated<<'\n';
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}}
