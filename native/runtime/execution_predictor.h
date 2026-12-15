#pragma once
#include "adaptive_elementwise.h"
#include "execution_cost_law.h"
#include <optional>
namespace skell::math {
// Learn relative execution costs from actual, complete local profiles.
// No model is admitted without a disjoint-program validation comparison.
class ExecutionPredictor {
    using A=AdaptiveElementwiseProgram;
    using S=A::Strategy;
public:
    struct Estimate {std::array<double,3> us{};std::array<bool,3> available{};};
private:
    struct Row {
        std::string scope,family;
        std::array<double,7> features{};
        std::array<double,3> ratio{},us{};
        std::array<ExecutionCostLaw::Features,3> work{};
        std::size_t cells=0;
        std::array<bool,3> available{},admitted{};
    };
    std::vector<Row> train_;
    struct ScopeLaw {
        std::string scope;
        std::size_t min_cells=0,max_cells=0;
        std::array<std::optional<ExecutionCostLaw>,3> law;
        std::array<std::optional<ExecutionCostLaw>,3> linear;
    };
    std::vector<ScopeLaw> laws_;
    bool enabled_=false;
    unsigned policy_=0; // 0 abstain, 1 global, 2 shape, 3 structure, 4 cost law
    double learned_=0.,constant_=0.,shape_=0.,physical_=0.,physical_error_=0.,linear_error_=0.;
    std::size_t error_count_=0;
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
        r.cells=cells;
        std::array<unsigned,72> depth{};std::array<unsigned,4> ops{};unsigned shared=0;
        std::array<std::size_t,72> left{},right{};
        std::array<unsigned,72> codes{};
        for(std::size_t i=0;i<count;++i){
            const auto fields=split(p[base+5+i],',');const auto op=integer(fields[0]);
            if(op>3||fields.size()!=(op?3u:2u))throw std::invalid_argument("predictor step");
            ++ops[op];codes[arity+i]=static_cast<unsigned>(op);r.family+=":"+fields[0];
            if(op){const auto a=integer(fields[1]),b=integer(fields[2]);if(a>=arity+i||b>=arity+i)throw std::invalid_argument("predictor dependency");left[arity+i]=a;right[arity+i]=b;depth[arity+i]=1+std::max(depth[a],depth[b]);if(a==b)++shared;r.family+=","+fields[1]+","+fields[2];}
        }
        const auto scale=static_cast<double>(std::max<std::size_t>(1,count));
        r.features={std::log2(static_cast<double>(cells))/8.,static_cast<double>(arity)/8.,std::log2(1.+static_cast<double>(count))/4.,ops[0]/scale,ops[3]/scale,depth[root]/scale,shared/scale};
        const auto total=arity+count;
        std::array<bool,72> live{};live[root]=true;
        std::size_t live_binary=0,live_mul=0;
        for(std::size_t i=total;i-- >arity;)if(live[i]&&codes[i]){
            live[left[i]]=live[right[i]]=true;++live_binary;if(codes[i]==3)++live_mul;
        }
        // Reproduce the prepared arena lifetime bound; no physical cache
        // measurements are inferred from this logical storage calculation.
        std::array<std::size_t,72> last{},until{};
        for(std::size_t i=arity;i<total;++i)last[i]=i;
        for(std::size_t i=arity;i<total;++i)if(codes[i]){
            last[left[i]]=std::max(last[left[i]],i);last[right[i]]=std::max(last[right[i]],i);
            if(reverse&&live[i]&&codes[i]==3)last[left[i]]=last[right[i]]=total;
        }
        last[root]=total;std::size_t slots=0;
        for(std::size_t i=arity;i<total;++i){std::size_t slot=0;while(slot<slots&&until[slot]>=i)++slot;if(slot==slots)++slots;until[slot]=last[i];}
        const double n=static_cast<double>(cells)/1024.;
        // Match the current runtime's payload estimates, including the
        // scalar-reference admission requirement. Pointer width is in key.
        const auto pointer_bytes=integer(p[2]);
        if(pointer_bytes!=4&&pointer_bytes!=8)throw std::invalid_argument("predictor pointer width");
        const auto output=cells*(1+(reverse?arity:0))*8;
        const auto scalar_bytes=output+1152;
        const auto prepared_bytes=output+cells*(slots+(reverse?total:0))*8+72*pointer_bytes;
        r.admitted={scalar_bytes<=budget,scalar_bytes<=budget&&p[3]=="1"&&output+2304<=budget,scalar_bytes<=budget&&prepared_bytes<=budget};
        for(unsigned strategy=0;strategy<3;++strategy){
            // Approximate working set includes caller input and result rows.
            const auto rows=arity+1+(reverse?arity:0)+(strategy==2?slots+(reverse?total:0):0);
            const double kib=n*8.*static_cast<double>(rows);
            const double lanes=strategy==1?2.:1.;
            r.work[strategy]={1.,n,n*static_cast<double>(count)/lanes,
                reverse?n*static_cast<double>(live_binary)/lanes:0.,
                n*static_cast<double>(ops[3]+(reverse?2*live_mul:0))/lanes,
                std::max(0.,kib-32.)/32.,std::max(0.,kib-256.)/256.};
        }
        return r;
    }
    static Row measured(const A::Profile& p){
        (void)A::encode_profile(p);auto r=parse(p.key);
        for(const auto& e:p.evidence){const auto i=static_cast<unsigned>(e.strategy);r.available[i]=true;r.us[i]=std::max(e.median_us[0],e.median_us[1]);r.ratio[i]=std::max(e.median_us[0]/p.evidence.front().median_us[0],e.median_us[1]/p.evidence.front().median_us[1]);}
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
    void fit_laws(){
        for(const auto& row:train_){
            if(std::any_of(laws_.begin(),laws_.end(),[&](const ScopeLaw& s){return s.scope==row.scope;}))continue;
            ScopeLaw scope;scope.scope=row.scope;scope.min_cells=row.cells;scope.max_cells=row.cells;
            for(const auto& r:train_)if(r.scope==scope.scope){scope.min_cells=std::min(scope.min_cells,r.cells);scope.max_cells=std::max(scope.max_cells,r.cells);}
            for(unsigned s=0;s<3;++s){
                std::vector<ExecutionCostLaw::Sample> samples,linear;std::vector<std::string> families;
                for(const auto& r:train_)if(r.scope==scope.scope&&r.available[s]){
                    samples.push_back({r.work[s],r.us[s]});linear.push_back({{1.,r.work[s][1],0.,0.,0.,0.,0.},r.us[s]});
                    if(std::find(families.begin(),families.end(),r.family)==families.end())families.push_back(r.family);
                }
                if(samples.size()>=6&&families.size()>=3){scope.law[s].emplace(samples);scope.linear[s].emplace(linear);}
            }
            laws_.push_back(std::move(scope));
        }
    }
    Estimate estimate_row(const Row& q,bool linear=false)const{
        Estimate out;
        // This law is evaluated only on unseen structures; prevent training
        // rows from being confused with independent predictions.
        for(const auto& r:train_)if(r.scope==q.scope&&r.family==q.family)return out;
        for(const auto& s:laws_)if(s.scope==q.scope){
            if(q.cells<s.min_cells/2||q.cells>2*s.max_cells)return out;
            for(unsigned i=0;i<3;++i)if(s.law[i]&&q.admitted[i]){
                try{out.us[i]=linear?s.linear[i]->predict({1.,q.work[i][1],0.,0.,0.,0.,0.}):s.law[i]->predict(q.work[i]);out.available[i]=true;}
                catch(const std::domain_error&){/* degenerate cost law: abstain */}
            }
            break;
        }
        return out;
    }
    static unsigned cost_choice(const Estimate& e){
        if(!e.available[0])return 0;
        std::array<double,3> ratio{1.,1e9,1e9};for(unsigned i=1;i<3;++i)if(e.available[i])ratio[i]=e.us[i]/e.us[0];
        return select(ratio);
    }
public:
    ExecutionPredictor(const std::vector<A::Profile>& training,const std::vector<A::Profile>& validation){
        if(training.size()<6||validation.size()<3||training.size()>256||validation.size()>256)throw std::invalid_argument("predictor evidence budget");
        for(const auto& p:training)train_.push_back(measured(p));
        fit_laws();
        for(const auto& p:validation){const auto q=measured(p);
            bool scope=false;for(const auto& r:train_){if(r.family==q.family)throw std::invalid_argument("predictor family leakage");if(r.scope==q.scope)scope=true;}
            if(!scope)throw std::invalid_argument("predictor validation scope");
            const auto loss=[&](unsigned i){return q.available[i]?q.ratio[i]:1.;};
            learned_+=loss(infer(q,false,false));constant_+=loss(infer(q,false,true));shape_+=loss(infer(q,true,false));
            const auto estimate=estimate_row(q),linear=estimate_row(q,true);
            physical_+=loss(cost_choice(estimate));
            for(unsigned i=0;i<3;++i)if(q.available[i]&&estimate.available[i]&&linear.available[i]){
                physical_error_+=std::abs(std::log(estimate.us[i]/q.us[i]));linear_error_+=std::abs(std::log(linear.us[i]/q.us[i]));++error_count_;
            }
        }
        const auto n=static_cast<double>(validation.size());learned_/=n;constant_/=n;shape_/=n;
        enabled_=learned_<.98*std::min({1.,constant_,shape_});
        if(enabled_)policy_=3;
        else if(constant_<.98&&constant_<=shape_*1.02)policy_=1;
        else if(shape_<.98)policy_=2;
        physical_/=n;
        if(error_count_){physical_error_/=static_cast<double>(error_count_);linear_error_/=static_cast<double>(error_count_);}
        // Demand both better absolute timing estimates and better ranking.
        if(error_count_&&physical_<.98*std::min({1.,learned_,constant_,shape_})&&physical_error_<.98*linear_error_)policy_=4;
    }
    bool enabled()const noexcept{return enabled_;}
    double learned_cost()const noexcept{return learned_;}
    double constant_cost()const noexcept{return constant_;}
    double shape_cost()const noexcept{return shape_;}
    unsigned policy()const noexcept{return policy_;}
    std::size_t cost_validation_estimates()const noexcept{return error_count_;}
    double physical_cost()const noexcept{return physical_;}
    double physical_error()const noexcept{return physical_error_;}
    double linear_error()const noexcept{return linear_error_;}
    Estimate estimate(const std::string& key)const{return estimate_row(parse(key));}
    Estimate linear_estimate(const std::string& key)const{return estimate_row(parse(key),true);}
    // The structural model must beat both simpler baselines. Otherwise
    // transfer the cheaper qualified baseline or abstain.
    S experimental(const std::string& key)const{return static_cast<S>(infer(parse(key),false,false));}
    S recommend(const std::string& key)const{
        if(!policy_)return S::scalar;
        if(policy_==4)return static_cast<S>(cost_choice(estimate(key)));
        return static_cast<S>(infer(parse(key),policy_==2,policy_==1));
    }
};
}
