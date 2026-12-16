#pragma once
// Bounded continual ridge classifier for fixed numeric features. Retains
// X^T X and X^T Y, not individual samples. No mutable feature extractor.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <istream>
#include <limits>
#include <locale>
#include <ostream>
#include <stdexcept>
#include <string>
#include <vector>
namespace skell::awaken {
class ContinualHead {
    std::size_t d_,c_;
    double ridge_;
    std::uint64_t seen_=0;
    std::vector<double> gram_,cross_,weights_;
    static constexpr std::uint64_t cap=1000000;
    static void bounded(double x,double b){if(!std::isfinite(x)||std::abs(x)>b)throw std::invalid_argument("continual numeric domain");}
    std::vector<double> solve(const std::vector<double>& gram,const std::vector<double>& cross) const{
        auto l=gram;auto w=cross;
        for(std::size_t i=0;i<d_;++i){
            for(std::size_t j=0;j<=i;++j){
                double v=l[i*d_+j]+(i==j?ridge_:0.);
                for(std::size_t k=0;k<j;++k)v-=l[i*d_+k]*l[j*d_+k];
                if(i==j){if(!(v>0.)||!std::isfinite(v))throw std::invalid_argument("continual nonpositive pivot");l[i*d_+j]=std::sqrt(v);}
                else l[i*d_+j]=v/l[j*d_+j];
            }
        }
        for(std::size_t k=0;k<c_;++k){
            for(std::size_t i=0;i<d_;++i){double v=w[i*c_+k];for(std::size_t j=0;j<i;++j)v-=l[i*d_+j]*w[j*c_+k];w[i*c_+k]=v/l[i*d_+i];}
            for(std::size_t i=d_;i-->0;){double v=w[i*c_+k];for(std::size_t j=i+1;j<d_;++j)v-=l[j*d_+i]*w[j*c_+k];w[i*c_+k]=v/l[i*d_+i];bounded(w[i*c_+k],1e12);}
        }
        return w;
    }
    // Necessary moment consistency, not a proof of checkpoint provenance.
    void validate_moments(const std::vector<double>& g,const std::vector<double>& b,std::uint64_t n)const{
        const auto bias=d_-1;
        const long double eps=1e-8L;
        for(std::size_t i=0;i<bias;++i){
            const long double diagonal=g[i*d_+i];
            if(diagonal<0.)throw std::invalid_argument("continual negative moment");
            long double sum=0.,energy=0.;
            for(std::size_t k=0;k<c_;++k){
                const long double count=b[bias*c_+k],v=b[i*c_+k];
                if(count<0.||count!=std::floor(count)||count>static_cast<long double>(n))throw std::invalid_argument("continual invalid class moment count");
                if(std::abs(v)>100.L*count*(1.+eps))throw std::invalid_argument("continual class moment bound");
                sum+=v;if(count>0.)energy+=v*v/count;
            }
            if(std::abs(sum-g[i*d_+bias])>eps*std::max(1.L,100.L*static_cast<long double>(n)))throw std::invalid_argument("continual inconsistent first moment");
            if(energy>diagonal+eps*std::max(1.L,10000.L*static_cast<long double>(n)))throw std::invalid_argument("continual inconsistent class energy");
            for(std::size_t j=0;j<i;++j){
                const long double other=g[j*d_+j],v=g[i*d_+j];
                if(other<0.||std::abs(v)>std::sqrt(diagonal*other)+eps*std::max(1.L,10000.L*static_cast<long double>(n)))throw std::invalid_argument("continual inconsistent gram moment");
            }
        }
    }
    void publish(std::vector<double> g,std::vector<double> b,std::uint64_t n){
        auto w=solve(g,b);gram_.swap(g);cross_.swap(b);weights_.swap(w);seen_=n;
    }
public:
    ContinualHead(std::size_t features,std::size_t classes,double ridge=1.):d_(features+1),c_(classes),ridge_(ridge){
        if(features<1||features>128||classes<2||classes>32||!(ridge>=.001&&ridge<=1000.))throw std::invalid_argument("continual dimensions");
        gram_.resize(d_*d_);cross_.resize(d_*c_);weights_.resize(d_*c_);
    }
    std::size_t features()const noexcept{return d_-1;}
    std::size_t classes()const noexcept{return c_;}
    double ridge()const noexcept{return ridge_;}
    std::uint64_t seen()const noexcept{return seen_;}
    std::size_t statistic_cells()const noexcept{return gram_.size()+cross_.size();}
    const std::vector<double>& weights()const noexcept{return weights_;}
    void learn(const std::vector<double>& x,const std::vector<std::size_t>& y){
        if(y.empty()||y.size()>4096||y.size()>cap-seen_||x.size()!=y.size()*(d_-1))throw std::invalid_argument("continual batch shape");
        for(double v:x)bounded(v,100.);
        for(auto k:y)if(k>=c_)throw std::invalid_argument("continual label");
        auto g=gram_,b=cross_;
        for(std::size_t r=0;r<y.size();++r){
            const auto at=[&](std::size_t i){return i+1==d_?1.:x[r*(d_-1)+i];};
            for(std::size_t i=0;i<d_;++i){
                const auto a=at(i);b[i*c_+y[r]]+=a;
                for(std::size_t j=0;j<=i;++j){g[i*d_+j]+=a*at(j);g[j*d_+i]=g[i*d_+j];}
            }
        }
        publish(std::move(g),std::move(b),seen_+y.size());
    }
    // Merge only disjoint training streams with exactly the same fixed features.
    void merge(const ContinualHead& other){
        if(this==&other||d_!=other.d_||c_!=other.c_||ridge_!=other.ridge_||other.seen_>cap-seen_)throw std::invalid_argument("continual merge contract");
        auto g=gram_,b=cross_;
        for(std::size_t i=0;i<g.size();++i)g[i]+=other.gram_[i];
        for(std::size_t i=0;i<b.size();++i)b[i]+=other.cross_[i];
        publish(std::move(g),std::move(b),seen_+other.seen_);
    }
    // Append new classes without replaying examples. Historical targets for
    // appended classes are zero; existing class indices remain unchanged.
    ContinualHead expanded_classes(std::size_t classes)const{
        if(classes<c_||classes>32)throw std::invalid_argument("continual class expansion");
        ContinualHead h(d_-1,classes,ridge_);
        auto b=h.cross_;
        for(std::size_t i=0;i<d_;++i)
            for(std::size_t k=0;k<c_;++k)b[i*classes+k]=cross_[i*c_+k];
        h.publish(gram_,std::move(b),seen_);return h;
    }
    // Refit under x'_i = scale_i*x_i + shift_i. The conservative bound
    // preserves the existing feature domain for every possible historical row.
    // Caller must apply the same mapping to future inputs; no raw rows needed.
    ContinualHead reexpress_features(const std::vector<double>& scale,const std::vector<double>& shift)const{
        const auto bias=d_-1;
        if(scale.size()!=bias||shift.size()!=bias)throw std::invalid_argument("continual affine shape");
        for(std::size_t i=0;i<bias;++i){
            bounded(scale[i],1.);bounded(shift[i],100.);
            if(100.L*std::abs(scale[i])+std::abs(shift[i])>100.L)throw std::invalid_argument("continual affine domain");
        }
        auto g=gram_,b=cross_;
        for(std::size_t i=0;i<d_;++i){
            const long double ai=i==bias?1.:scale[i],bi=i==bias?0.:shift[i];
            for(std::size_t j=0;j<=i;++j){
                const long double aj=j==bias?1.:scale[j],bj=j==bias?0.:shift[j];
                const auto v=static_cast<double>(ai*aj*gram_[i*d_+j]+ai*bj*gram_[i*d_+bias]+bi*aj*gram_[bias*d_+j]+bi*bj*gram_.back());
                bounded(v,double(seen_)*10000.);g[i*d_+j]=g[j*d_+i]=v;
            }
            for(std::size_t k=0;k<c_;++k){
                const auto v=static_cast<double>(ai*cross_[i*c_+k]+bi*cross_[bias*c_+k]);
                bounded(v,double(seen_)*100.);b[i*c_+k]=v;
            }
        }
        ContinualHead h(d_-1,c_,ridge_);
        h.validate_moments(g,b,seen_);
        h.publish(std::move(g),std::move(b),seen_);return h;
    }
    // Refit under a bounded rectangular affine feature map. Row-major
    // matrix maps old features to new features; bias is implicit.
    ContinualHead projected_features(std::size_t features,const std::vector<double>& matrix,const std::vector<double>& shift)const{
        ContinualHead h(features,c_,ridge_);
        const auto old=d_-1;
        if(matrix.size()!=features*old||shift.size()!=features)throw std::invalid_argument("continual projection shape");
        std::vector<long double> a(h.d_*d_,0.),ag(h.d_*d_,0.);
        a.back()=1.;
        for(std::size_t i=0;i<features;++i){
            bounded(shift[i],100.);long double limit=std::abs(shift[i]);
            for(std::size_t j=0;j<old;++j){bounded(matrix[i*old+j],1.);a[i*d_+j]=matrix[i*old+j];limit+=100.L*std::abs(matrix[i*old+j]);}
            if(limit>100.L)throw std::invalid_argument("continual projection domain");
            a[i*d_+old]=shift[i];
        }
        for(std::size_t i=0;i<h.d_;++i)for(std::size_t j=0;j<d_;++j)
            for(std::size_t k=0;k<d_;++k)ag[i*d_+j]+=a[i*d_+k]*gram_[k*d_+j];
        auto g=h.gram_,b=h.cross_;
        for(std::size_t i=0;i<h.d_;++i){
            for(std::size_t j=0;j<=i;++j){long double sum=0.;for(std::size_t k=0;k<d_;++k)sum+=ag[i*d_+k]*a[j*d_+k];const auto v=static_cast<double>(sum);bounded(v,double(seen_)*10000.);g[i*h.d_+j]=g[j*h.d_+i]=v;}
            for(std::size_t j=0;j<c_;++j){long double sum=0.;for(std::size_t k=0;k<d_;++k)sum+=a[i*d_+k]*cross_[k*c_+j];const auto v=static_cast<double>(sum);bounded(v,double(seen_)*100.);b[i*c_+j]=v;}
        }
        h.validate_moments(g,b,seen_);h.publish(std::move(g),std::move(b),seen_);return h;
    }
    ContinualHead retuned_ridge(double ridge)const{
        ContinualHead h(d_-1,c_,ridge);h.publish(gram_,cross_,seen_);return h;
    }
    std::size_t predict(const std::vector<double>& x)const{
        if(x.size()!=d_-1)throw std::invalid_argument("continual feature shape");
        for(double v:x)bounded(v,100.);
        std::size_t best=0;double score=-std::numeric_limits<double>::infinity();
        for(std::size_t k=0;k<c_;++k){double v=weights_[(d_-1)*c_+k];for(std::size_t i=0;i+1<d_;++i)v+=x[i]*weights_[i*c_+k];if(v>score){score=v;best=k;}}
        return best;
    }
    void write(std::ostream& out)const{
        out.imbue(std::locale::classic());out<<"skell-continual-v1 "<<d_-1<<' '<<c_<<' '<<std::setprecision(17)<<ridge_<<' '<<seen_<<'\n';
        for(double v:gram_)out<<v<<'\n';
        for(double v:cross_)out<<v<<'\n';
        if(!out)throw std::runtime_error("continual checkpoint write");
    }
    static ContinualHead read(std::istream& in){
        // Caller must supply a bounded trusted local stream; no raw samples.
        in.imbue(std::locale::classic());std::string tag;std::size_t f=0,c=0;double ridge=0.;std::uint64_t n=0;
        if(!(in>>tag>>f>>c>>ridge>>n)||tag!="skell-continual-v1"||n>cap)throw std::invalid_argument("continual checkpoint header");
        ContinualHead h(f,c,ridge);auto g=h.gram_,b=h.cross_;
        for(double& v:g){if(!(in>>v))throw std::invalid_argument("continual checkpoint gram");bounded(v,double(n)*10000.);}
        for(double& v:b){if(!(in>>v))throw std::invalid_argument("continual checkpoint cross");bounded(v,double(n)*100.);}
        for(std::size_t i=0;i<h.d_;++i){if(g[i*h.d_+i]<0.)throw std::invalid_argument("continual checkpoint diagonal");for(std::size_t j=0;j<i;++j)if(g[i*h.d_+j]!=g[j*h.d_+i])throw std::invalid_argument("continual checkpoint symmetry");}
        if(g.back()!=double(n))throw std::invalid_argument("continual checkpoint count");
        double total=0.;for(std::size_t k=0;k<h.c_;++k){const auto v=b[(h.d_-1)*h.c_+k];if(v<0.||v!=std::floor(v))throw std::invalid_argument("continual class count");total+=v;}
        if(total!=double(n))throw std::invalid_argument("continual checkpoint class counts");
        h.validate_moments(g,b,n);
        in>>std::ws;if(!in.eof())throw std::invalid_argument("continual checkpoint trailing data");
        h.publish(std::move(g),std::move(b),n);return h;
    }
};
}
