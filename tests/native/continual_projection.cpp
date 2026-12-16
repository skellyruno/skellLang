#include "../../native/runtime/continual_head.h"
#include <iostream>
#include <random>
#include <sstream>
using skell::awaken::ContinualHead;
static void require(bool b){if(!b)throw std::runtime_error("projection parity");}
template<class F> static void reject(F f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("invalid projection accepted");}
int main(){try{
    std::mt19937_64 rng(4143);std::size_t comparisons=0,models=0;
    for(std::size_t d:{1,7,32,128})for(std::size_t m:{1,5,17,128}){
        constexpr std::size_t c=3,n=192;
        ContinualHead old(d,c,.5),oracle(m,c,2.),left(d,c,.5),right(d,c,.5);
        std::vector<double> a(m*d),shift(m),x(n*d),z(n*m);std::vector<std::size_t> y(n);
        for(std::size_t i=0;i<m;++i){a[i*d+i%d]+=.25;a[i*d+(i*3+1)%d]-=.125;shift[i]=double(int(i%5)-2);}
        for(std::size_t i=0;i<n;++i){y[i]=i%c;for(std::size_t j=0;j<d;++j)x[i*d+j]=double(int(rng()%65)-32)/8.;for(std::size_t j=0;j<m;++j){z[i*m+j]=shift[j];for(std::size_t k=0;k<d;++k)z[i*m+j]+=a[j*d+k]*x[i*d+k];}}
        old.learn(x,y);oracle.learn(z,y);auto saved=old.weights();
        left.learn(std::vector<double>(x.begin(),x.begin()+96*d),std::vector<std::size_t>(y.begin(),y.begin()+96));
        right.learn(std::vector<double>(x.begin()+96*d,x.end()),std::vector<std::size_t>(y.begin()+96,y.end()));
        auto p=old.projected_features(m,a,shift).retuned_ridge(2.);
        auto l=left.projected_features(m,a,shift).retuned_ridge(2.);l.merge(right.projected_features(m,a,shift).retuned_ridge(2.));
        require(p.weights()==oracle.weights()&&l.weights()==oracle.weights()&&old.weights()==saved&&p.seen()==n);
        std::stringstream cp;p.write(cp);p=ContinualHead::read(cp);require(p.weights()==oracle.weights());
        std::vector<double> future(32*m);std::vector<std::size_t> labels(32);for(auto& v:future)v=double(int(rng()%65)-32)/8.;for(auto& k:labels)k=rng()%c;
        p.learn(future,labels);oracle.learn(future,labels);require(p.weights()==oracle.weights());
        for(int i=0;i<256;++i){std::vector<double> row(m);for(auto& v:row)v=double(int(rng()%65)-32)/8.;require(p.predict(row)==oracle.predict(row));++comparisons;}
        reject([&]{old.projected_features(0,a,shift);});reject([&]{old.projected_features(m,{},shift);});auto bad=a;bad[0]=1.;auto sh=shift;sh[0]=100.;reject([&]{old.projected_features(m,bad,sh);});reject([&]{old.retuned_ridge(0.);});require(old.weights()==saved);++models;
    }
    std::cout<<"PASS: "<<models<<" rectangular refits, "<<comparisons<<" held-out predictions, merge, continuation, ridge retuning, checkpoint, invalid input\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
