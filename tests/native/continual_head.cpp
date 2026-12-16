#include "../../native/runtime/continual_head.h"
#include <iostream>
#include <sstream>
#include <random>
using skell::awaken::ContinualHead;
int main(int argc,char**){
    try{
        if(argc==2){ // stdin: features classes ridge stages; train rows then test rows per stage
            std::size_t d,c,stages;double ridge;
            if(!(std::cin>>d>>c>>ridge>>stages)||!stages||stages>32)return 1;
            ContinualHead h(d,c,ridge);
            for(std::size_t s=0;s<stages;++s){
                std::size_t n,m;if(!(std::cin>>n>>m)||!n||n>4096||m>4096)return 2;
                std::vector<double> x(n*d);std::vector<std::size_t> y(n);
                for(std::size_t i=0;i<n;++i){if(!(std::cin>>y[i]))return 3;for(std::size_t j=0;j<d;++j)if(!(std::cin>>x[i*d+j]))return 3;}
                h.learn(x,y);std::stringstream cp;h.write(cp);auto restored=ContinualHead::read(cp);
                if(h.weights()!=restored.weights()||h.seen()!=restored.seen())return 4;
                h=std::move(restored);
                std::cout<<"stage "<<s<<' '<<h.seen()<<' '<<h.statistic_cells()<<'\n';
                for(std::size_t i=0;i<m;++i){std::vector<double> row(d);for(double& v:row)if(!(std::cin>>v))return 5;std::cout<<h.predict(row)<<'\n';}
                std::cout<<std::setprecision(17);for(double v:h.weights())std::cout<<v<<' ';std::cout<<'\n';
            }return 0;
        }
        constexpr std::size_t d=5,c=3;
        ContinualHead h(d,c,.5),batch(d,c,.5),a(d,c,.5),b(d,c,.5);
        std::vector<double> all;std::vector<std::size_t> labels;
        std::mt19937_64 rng(4101);
        for(std::size_t task=0;task<c;++task){
            std::vector<double> x;std::vector<std::size_t> y;
            for(int row=0;row<96;++row){y.push_back(task);for(std::size_t j=0;j<d;++j)x.push_back((j==task?3.:0.)+double(int(rng()%17)-8)/32.);}
            h.learn(x,y);(task==0?a:b).learn(x,y);all.insert(all.end(),x.begin(),x.end());labels.insert(labels.end(),y.begin(),y.end());
        }
        batch.learn(all,labels);a.merge(b);
        if(h.weights()!=batch.weights()||h.weights()!=a.weights()||h.seen()!=288)return 6;
        for(std::size_t k=0;k<c;++k)for(int i=0;i<128;++i){std::vector<double> x(d);for(std::size_t j=0;j<d;++j)x[j]=(j==k?3.:0.)+double(int(rng()%17)-8)/32.;if(h.predict(x)!=k)return 7;}
        const auto old=h.weights();auto n=h.seen();
        try{h.learn({1,2,3,4,5},{9});return 8;}catch(const std::invalid_argument&){}
        if(h.weights()!=old||h.seen()!=n)return 9;
        std::stringstream stream;h.write(stream);const auto cp=stream.str();auto restored=ContinualHead::read(stream);
        if(restored.weights()!=old||restored.seen()!=n)return 10;
        std::stringstream invalid(cp+"extra");try{(void)ContinualHead::read(invalid);return 11;}catch(const std::invalid_argument&){}
        h.learn({0,3,0,0,0},{1});restored.learn({0,3,0,0,0},{1});if(h.weights()!=restored.weights())return 12;
        std::cout<<"PASS: continual/batch/merged parity, 384 held-out labels, transactional rejection and exact checkpoint continuation\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 13;}
}
