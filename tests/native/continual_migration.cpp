#include "../../native/runtime/continual_head.h"
#include <iostream>
#include <sstream>
#include <random>
#include <limits>
using skell::awaken::ContinualHead;
static void require(bool b){if(!b)throw std::runtime_error("migration parity");}
template<class F> static void reject(F f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("invalid input accepted");}
int main(){try{
    std::mt19937_64 rng(4132);
    std::size_t comparisons=0;
    for(std::size_t d:{1,3,16,64,128})for(std::size_t c:{2,4,16}){
        const std::size_t extra=c+2,n=192;
        ContinualHead old(d,c,.5),oracle(d,extra,.5);
        std::vector<double> x(n*d),z(n*d),scale(d),shift(d);std::vector<std::size_t> y(n);
        for(std::size_t j=0;j<d;++j){scale[j]=j%2?.5:-.25;shift[j]=double(int(j%7)-3);}
        for(std::size_t i=0;i<n;++i){y[i]=i%c;for(std::size_t j=0;j<d;++j){x[i*d+j]=double(int(rng()%65)-32)/8.;z[i*d+j]=x[i*d+j]*scale[j]+shift[j];}}
        old.learn(x,y);oracle.learn(z,y);const auto saved=old.weights();
        auto expanded=old.expanded_classes(extra);require(expanded.seen()==n);
        for(std::size_t j=0;j<=d;++j){for(std::size_t k=0;k<c;++k)require(expanded.weights()[j*extra+k]==saved[j*c+k]);for(std::size_t k=c;k<extra;++k)require(expanded.weights()[j*extra+k]==0.);}
        auto migrated=expanded.reexpress_features(scale,shift);
        require(migrated.weights()==oracle.weights());require(old.weights()==saved);
        std::stringstream cp;migrated.write(cp);migrated=ContinualHead::read(cp);require(migrated.weights()==oracle.weights());
        std::vector<double> later(32*d);std::vector<std::size_t> labels(32);
        for(std::size_t i=0;i<32;++i){labels[i]=c+i%2;for(std::size_t j=0;j<d;++j)later[i*d+j]=double(int(rng()%65)-32)/8.;}
        migrated.learn(later,labels);oracle.learn(later,labels);require(migrated.weights()==oracle.weights());
        for(int i=0;i<128;++i){std::vector<double> row(d);for(auto& v:row)v=double(int(rng()%129)-64)/8.;require(migrated.predict(row)==oracle.predict(row));++comparisons;}
        reject([&]{old.expanded_classes(c-1);});reject([&]{old.expanded_classes(33);});
        reject([&]{old.reexpress_features({},shift);});auto bad=scale;bad[0]=2.;reject([&]{old.reexpress_features(bad,shift);});bad[0]=std::numeric_limits<double>::quiet_NaN();reject([&]{old.reexpress_features(bad,shift);});require(old.weights()==saved);
    }
    // Shape and Cholesky alone admit impossible class moments. Reject them.
    for(const char* corrupt:{"1 0 0 1 1 0 0 1", "1 0 0 1 0 2 1 0", "1 0 0 1 2 -2 1 0"}){
        std::stringstream cp;cp<<"skell-continual-v1 1 2 1 1\n"<<corrupt;reject([&]{ContinualHead::read(cp);});
    }
    // Empty model, zero scale and non-dyadic floating inputs.
    ContinualHead a(2,2,.1),b(2,3,.1);auto m=a.expanded_classes(3).reexpress_features({0.,.3},{10.,-.7});require(m.weights()==b.weights());
    std::vector<double> x,z;std::vector<std::size_t> y;for(int i=0;i<2000;++i){double u=std::sin(i*.13),v=std::cos(i*.23);x.insert(x.end(),{u,v});z.insert(z.end(),{10.,.3*v-.7});y.push_back(i%2);}
    a.learn(x,y);b.learn(z,y);m=a.expanded_classes(3).reexpress_features({0.,.3},{10.,-.7});for(std::size_t i=0;i<b.weights().size();++i)require(std::abs(m.weights()[i]-b.weights()[i])<1e-8);
    std::stringstream cp;m.write(cp);require(ContinualHead::read(cp).weights()==m.weights());
    std::cout<<"PASS: "<<comparisons<<" held-out comparisons; 15 pooled refits; migration, continuation, checkpoint and malformed moment checks\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
