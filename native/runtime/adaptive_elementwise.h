#pragma once
#include "elementwise_program.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <memory>
namespace skell::math {
// Prepared, fixed-shape selection. Timing occurs only during construction.
// A plan is single-caller: the materialized candidate reuses mutable storage.
class AdaptiveElementwiseProgram {
    using P=ElementwiseProgram;
public:
    using Buffer=P::Buffer;
    using Result=P::Result;
    enum class Strategy {scalar,simd,prepared};
    struct Evidence {
        Strategy strategy;
        std::size_t bytes;
        bool qualified=false;
        std::array<double,2> median_us{};
    };
private:
    P program_;
    std::size_t cells_;
    bool reverse_;
    Strategy chosen_=Strategy::scalar;
    std::vector<Evidence> evidence_;
    // Reused materialized graph buffers. Input rows are caller-owned.
    struct Arena {std::vector<Buffer> values,gradients;};
    std::unique_ptr<Arena> arena_;
    static bool bits(const Buffer& a,const Buffer& b){
        return a.size()==b.size()&&(a.empty()||std::memcmp(a.data(),b.data(),a.size()*sizeof(double))==0);
    }
    static bool equal(const Result& a,const Result& b){
        if(!bits(a.values,b.values)||a.gradients.size()!=b.gradients.size())return false;
        for(std::size_t i=0;i<a.gradients.size();++i)if(!bits(a.gradients[i],b.gradients[i]))return false;
        return true;
    }
    void validate(const std::vector<Buffer>& inputs)const{
        if(inputs.size()!=program_.arity_)throw std::invalid_argument("adaptive arity");
        for(const auto& v:inputs)if(v.size()!=cells_)throw std::invalid_argument("adaptive shape");
    }
    Result prepared(const std::vector<Buffer>& inputs){
        const auto n=program_.arity_,count=n+program_.steps_.size();
        auto& a=*arena_;
        std::array<const Buffer*,72> refs{};
        for(std::size_t i=0;i<n;++i){
            for(double x:inputs[i])P::check(x);
            refs[i]=&inputs[i];
        }
        for(std::size_t i=0;i<program_.steps_.size();++i){
            const auto& s=program_.steps_[i];auto& out=a.values[i];
            if(s.op==P::Code::literal)std::fill(out.begin(),out.end(),s.constant);
            else{
                const auto& x=*refs[s.a];const auto& y=*refs[s.b];
                switch(s.op){
                case P::Code::literal:break;
                case P::Code::add:for(std::size_t j=0;j<cells_;++j)out[j]=x[j]+y[j];break;
                case P::Code::sub:for(std::size_t j=0;j<cells_;++j)out[j]=x[j]-y[j];break;
                case P::Code::mul:for(std::size_t j=0;j<cells_;++j)out[j]=x[j]*y[j];break;
                }
            }
            for(double x:out)P::check(x);
            refs[n+i]=&out;
        }
        Result result;result.values=*refs[program_.result_];
        if(!reverse_)return result;
        double total=0.;for(double x:result.values)total+=x;P::check(total);
        for(auto& row:a.gradients)std::fill(row.begin(),row.end(),0.);
        auto& g=a.gradients;
        std::fill(g[program_.result_].begin(),g[program_.result_].end(),1.);
        for(std::size_t i=program_.steps_.size();i-- >0;){
            const auto& s=program_.steps_[i];const auto at=n+i;
            if(!program_.live_[at])continue;
            switch(s.op){
            case P::Code::literal:break;
            case P::Code::add:for(std::size_t j=0;j<cells_;++j){g[s.a][j]+=g[at][j];g[s.b][j]+=g[at][j];}break;
            case P::Code::sub:for(std::size_t j=0;j<cells_;++j){g[s.a][j]+=g[at][j];g[s.b][j]-=g[at][j];}break;
            case P::Code::mul:for(std::size_t j=0;j<cells_;++j){g[s.a][j]+=g[at][j]*(*refs[s.b])[j];g[s.b][j]+=g[at][j]*(*refs[s.a])[j];}break;
            }
        }
        for(std::size_t j=0;j<count;++j)if(program_.live_[j])for(double x:g[j])P::check(x);
        result.gradients.assign(g.begin(),g.begin()+static_cast<std::ptrdiff_t>(n));
        return result;
    }
    Result run(Strategy s,const std::vector<Buffer>& inputs){
        switch(s){
        case Strategy::scalar:return program_.evaluate(inputs,reverse_);
        case Strategy::simd:return program_.evaluate_simd(inputs,reverse_);
        case Strategy::prepared:return prepared(inputs);
        }
        throw std::logic_error("adaptive strategy");
    }
public:
    // Prefer the reference unless a candidate wins on both calibration
    // inputs by at least 5%; rank qualified winners by worst relative time.
    static Strategy choose(const std::vector<Evidence>& e){
        if(e.empty()||e.front().strategy!=Strategy::scalar||!e.front().qualified)
            throw std::invalid_argument("missing qualified reference");
        for(double t:e.front().median_us)if(!(t>0.)||!std::isfinite(t))throw std::invalid_argument("invalid reference timing");
        Strategy best=Strategy::scalar;double score=.95;
        for(std::size_t i=1;i<e.size();++i){
            if(!e[i].qualified)continue;
            double ratio=0.;
            for(std::size_t j=0;j<2;++j){
                const double t=e[i].median_us[j];
                if(!(t>0.)||!std::isfinite(t))throw std::invalid_argument("invalid candidate timing");
                ratio=std::max(ratio,t/e.front().median_us[j]);
            }
            if(ratio<score){score=ratio;best=e[i].strategy;}
        }
        return best;
    }
    AdaptiveElementwiseProgram(P p,const std::vector<Buffer>& calibration,
        const std::vector<Buffer>& validation,bool reverse=false,std::size_t budget=64u*1024u*1024u)
        :program_(std::move(p)),cells_(calibration.empty()?0:calibration.front().size()),reverse_(reverse){
        validate(calibration);validate(validation);
        const auto arity=program_.arity_,steps=program_.steps_.size();
        if(!cells_||cells_>P::max_cells||cells_>(P::cell_cap-(reverse_?2u:0u))/(2*(arity+steps)))
            throw std::length_error("adaptive cell budget");
        // Limit estimated per-call payload, not peak calibration RSS.
        // Caller inputs, object metadata and allocator overhead excluded.
        const std::size_t output=cells_*(1+(reverse_?arity:0))*sizeof(double);
        const std::size_t scalar=output+program_.scratch_bytes();
        const std::size_t simd=output+2*program_.scratch_bytes();
        const std::size_t graph=output+cells_*(steps+(reverse_?arity+steps:0))*sizeof(double)+72*sizeof(const Buffer*);
        if(scalar>budget)throw std::length_error("adaptive memory budget");
        evidence_.push_back({Strategy::scalar,scalar,true,{}});
        if(P::simd_available()&&simd<=budget)evidence_.push_back({Strategy::simd,simd,false,{}});
        if(graph<=budget){
            arena_=std::make_unique<Arena>();
            arena_->values.assign(steps,Buffer(cells_));
            if(reverse_)arena_->gradients.assign(arity+steps,Buffer(cells_));
            evidence_.push_back({Strategy::prepared,graph,false,{}});
        }
        const std::array<const std::vector<Buffer>*,2> sets{&calibration,&validation};
        for(auto& e:evidence_){
            e.qualified=true;
            for(const auto* data:sets){
                const auto reference=program_.evaluate(*data,reverse_);
                try{if(!equal(reference,run(e.strategy,*data)))e.qualified=false;}
                catch(const std::domain_error&){e.qualified=false;}
            }
        }
        // Work bound: five rotated rounds, at most 32 calls per strategy
        // per input set; calibration is never on the execution path.
        const auto calls=std::max<std::size_t>(1,std::min<std::size_t>(32,100000/(cells_*(arity+steps))));
        for(std::size_t k=0;k<sets.size();++k){
            std::vector<std::array<double,5>> samples(evidence_.size());
            for(std::size_t trial=0;trial<5;++trial)for(std::size_t offset=0;offset<evidence_.size();++offset){
                const auto i=(offset+trial)%evidence_.size();auto& e=evidence_[i];
                if(!e.qualified)continue;
                const auto begin=std::chrono::steady_clock::now();
                double checksum=0.;
                for(std::size_t j=0;j<calls;++j){
                    const auto result=run(e.strategy,*sets[k]);
                    checksum+=result.values[j%cells_];
                }
                const auto elapsed=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-begin).count();
                // Observable checksum prevents discarding evaluated work.
                if(!std::isfinite(checksum))throw std::logic_error("invalid calibration checksum");
                samples[i][trial]=std::max(elapsed/static_cast<double>(calls),1e-9);
            }
            for(std::size_t i=0;i<evidence_.size();++i)if(evidence_[i].qualified){
                auto& t=samples[i];std::sort(t.begin(),t.end());evidence_[i].median_us[k]=t[2];
            }
        }
        chosen_=choose(evidence_);
        if(chosen_!=Strategy::prepared)arena_.reset();
    }
    Strategy strategy()const noexcept{return chosen_;}
    const std::vector<Evidence>& evidence()const noexcept{return evidence_;}
    Result execute(const std::vector<Buffer>& inputs){validate(inputs);return run(chosen_,inputs);}
};
}
