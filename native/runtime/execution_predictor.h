#pragma once
#include "adaptive_elementwise.h"
namespace skell::math {
// Learn relative execution costs from actual, complete local profiles.
// No model is admitted without a disjoint-program validation comparison.
class ExecutionPredictor {
    using A=AdaptiveElementwiseProgram;
    using S=A::Strategy;
    struct Row {
        std::string scope,family;
        std::array<double,7> features{};
        std::array<double,3> ratio{};
        std::array<bool,3> available{};
    };
    std::vector<Row> train_;
    bool enabled_=false;
    unsigned policy_=0; // 0 abstain, 1 global, 2 shape, 3 structure
    double learned_=0.,constant_=0.,shape_=0.;
    static std::vector<std::string> split(const std::string& s,char delimiter){
        std::vector<std::string> out;std::size_t start=0;
        for(;;){const auto end=s.find(delimiter,start);out.push_back(s.substr(start,end==std::string::npos?end:end-start));if(end==std::string::npos)break;start=end+1;}
        return out;
    }
    static std::size_t integer(const std::string& s){
        if(s.empty()||s.size()>19)throw std::invalid_argument("predictor integer");
        std::size_t n=0;
        for(char ch:s){if(ch<'0'||ch>'9'||n>(std::numeric_limits<std::size_t>::max()-9)/10)throw std::invalid_argument("predictor integer");n=n*10+static_cast<unsigned>(ch-'0');}
        return n;
    }
    static Row parse(const std::string& key){
        if(key.size()>4096)throw std::invalid_argument("predictor key");
        const auto p=split(key,':');
        if(p.size()<11||p[0]!="skell-ew-v1"||(p[3]!="0"&&p[3]!="1"))throw std::invalid_argument("predictor key version");
        const std::size_t base=p[3]=="1"?7u:6u;
        if(p.size()<base+5||p.size()>base+69)throw std::invalid_argument("predictor key size");
        const auto cells=integer(p[base]),reverse=integer(p[base+1]),budget=integer(p[base+2]),arity=integer(p[base+3]),root=integer(p[base+4]);
        const auto count=p.size()-base-5;
        if(!cells||cells>1048576||reverse>1||!budget||!arity||arity>8||root>=arity+count)throw std::invalid_argument("predictor program");
        Row r;for(std::size_t i=0;i<base;++i)r.scope+=p[i]+":";
        r.scope+=p[base+1]+":"+p[base+2];
        r.family=p[base+3]+":"+p[base+4];
        std::array<unsigned,72> depth{};std::array<unsigned,4> ops{};unsigned shared=0;
        for(std::size_t i=0;i<count;++i){
            const auto fields=split(p[base+5+i],',');const auto op=integer(fields[0]);
            if(op>3||fields.size()!=(op?3u:2u))throw std::invalid_argument("predictor step");
            ++ops[op];r.family+=":"+fields[0];
            if(op){const auto a=integer(fields[1]),b=integer(fields[2]);if(a>=arity+i||b>=arity+i)throw std::invalid_argument("predictor dependency");depth[arity+i]=1+std::max(depth[a],depth[b]);if(a==b)++shared;r.family+=","+fields[1]+","+fields[2];}
        }
        const auto scale=static_cast<double>(std::max<std::size_t>(1,count));
        r.features={std::log2(static_cast<double>(cells))/8.,static_cast<double>(arity)/8.,std::log2(1.+static_cast<double>(count))/4.,ops[0]/scale,ops[3]/scale,depth[root]/scale,shared/scale};
        return r;
    }
    static Row measured(const A::Profile& p){
        (void)A::encode_profile(p);auto r=parse(p.key);
        for(const auto& e:p.evidence){const auto i=static_cast<unsigned>(e.strategy);r.available[i]=true;r.ratio[i]=std::max(e.median_us[0]/p.evidence.front().median_us[0],e.median_us[1]/p.evidence.front().median_us[1]);}
        return r;
    }
    static unsigned select(const std::array<double,3>& cost){
        unsigned best=0;double low=.95;for(unsigned i=1;i<3;++i)if(cost[i]<low){best=i;low=cost[i];}return best;
    }
    static double distance(const Row& a,const Row& b,bool shape_only){
        double d=0.;for(std::size_t i=0;i<(shape_only?1u:a.features.size());++i){const auto x=a.features[i]-b.features[i];d+=x*x;}return d;
    }
    unsigned infer(const Row& q,bool shape_only,bool global)const{
        std::vector<std::pair<double,std::size_t>> near;
        for(std::size_t i=0;i<train_.size();++i)if(train_[i].scope==q.scope&&train_[i].family!=q.family)near.emplace_back(global?0.:distance(q,train_[i],shape_only),i);
        if(near.size()<3)return 0;
        std::sort(near.begin(),near.end());
        if(!global&&near.front().first>1.)return 0;
        const auto count=global?near.size():std::min<std::size_t>(5,near.size());
        std::array<double,3> cost{1.,1e9,1e9};
        for(unsigned s=1;s<3;++s){double total=0.,weight=0.;std::size_t seen=0;
            for(std::size_t i=0;i<count;++i){const auto& r=train_[near[i].second];if(!r.available[s])continue;const auto w=1./(.05+near[i].first);total+=w*r.ratio[s];weight+=w;++seen;}
            if(seen>=3)cost[s]=total/weight;
        }
        return select(cost);
    }
public:
    ExecutionPredictor(const std::vector<A::Profile>& training,const std::vector<A::Profile>& validation){
        if(training.size()<6||validation.size()<3||training.size()>256||validation.size()>256)throw std::invalid_argument("predictor evidence budget");
        for(const auto& p:training)train_.push_back(measured(p));
        for(const auto& p:validation){const auto q=measured(p);
            bool scope=false;for(const auto& r:train_){if(r.family==q.family)throw std::invalid_argument("predictor family leakage");if(r.scope==q.scope)scope=true;}
            if(!scope)throw std::invalid_argument("predictor validation scope");
            const auto loss=[&](unsigned i){return q.available[i]?q.ratio[i]:1.;};
            learned_+=loss(infer(q,false,false));constant_+=loss(infer(q,false,true));shape_+=loss(infer(q,true,false));
        }
        const auto n=static_cast<double>(validation.size());learned_/=n;constant_/=n;shape_/=n;
        enabled_=learned_<.98*std::min({1.,constant_,shape_});
        if(enabled_)policy_=3;
        else if(constant_<.98&&constant_<=shape_*1.02)policy_=1;
        else if(shape_<.98)policy_=2;
    }
    bool enabled()const noexcept{return enabled_;}
    double learned_cost()const noexcept{return learned_;}
    double constant_cost()const noexcept{return constant_;}
    double shape_cost()const noexcept{return shape_;}
    unsigned policy()const noexcept{return policy_;}
    // The structural model must beat both simpler baselines. Otherwise
    // transfer the cheaper qualified baseline or abstain.
    S experimental(const std::string& key)const{return static_cast<S>(infer(parse(key),false,false));}
    S recommend(const std::string& key)const{
        if(!policy_)return S::scalar;
        return static_cast<S>(infer(parse(key),policy_==2,policy_==1));
    }
};
}
