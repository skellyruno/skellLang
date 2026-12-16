#pragma once
#include "elementwise_program.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <memory>
#include <limits>
#include <cfenv>
#include <cstdint>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>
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
    struct CostReport {
        std::size_t expected_calls=0,calibration_calls=0;
        double preparation_us=0.,minimum_saving_us=0.,break_even_calls=0.,net_saving_us=0.;
        bool tuned=false,amortizes=false,profile_reused=false,prediction_tested=false,prediction_accepted=false;
    };
    // Local performance hint, not executable code or a proof of correctness.
    struct Profile {
        std::string key;
        std::vector<Evidence> evidence;
    };
    struct Prediction {std::string key;Strategy strategy;};
private:
    P program_;
    std::size_t cells_;
    bool reverse_;
    Strategy chosen_=Strategy::scalar;
    std::vector<Evidence> evidence_;
    CostReport cost_{};
    std::string profile_key_;
    std::array<std::size_t,64> slots_{};
    std::size_t slot_count_=0;
    // Linear-scan allocation in original operation order. The result and
    // live multiplication operands are pinned for output/reverse reads.
    void plan_slots(){
        const auto n=program_.arity_,steps=program_.steps_.size(),count=n+steps;
        std::array<std::size_t,72> last{};
        std::array<std::size_t,64> until{};
        for(std::size_t i=0;i<steps;++i)last[n+i]=n+i;
        for(std::size_t i=0;i<steps;++i){
            const auto& s=program_.steps_[i];const auto at=n+i;
            if(s.op==P::Code::literal)continue;
            last[s.a]=std::max(last[s.a],at);last[s.b]=std::max(last[s.b],at);
            if(reverse_&&program_.live_[at]&&s.op==P::Code::mul){last[s.a]=count;last[s.b]=count;}
        }
        last[program_.result_]=count;
        for(std::size_t i=0;i<steps;++i){
            std::size_t slot=0;
            while(slot<slot_count_&&until[slot]>=n+i)++slot;
            if(slot==slot_count_)++slot_count_;
            slots_[i]=slot;until[slot]=last[n+i];
        }
    }
    // Reused materialized graph buffers. Input rows are caller-owned.
    struct Arena {std::vector<Buffer> values,gradients;};
    std::unique_ptr<Arena> arena_;
    static void validate_profile(const Profile& p){
        if(p.key.empty()||p.key.size()>4096||p.evidence.empty()||p.evidence.size()>3)
            throw std::invalid_argument("profile budget");
        for(char ch:p.key)if(ch<33||ch>126)throw std::invalid_argument("profile key");
        unsigned previous=0;
        for(std::size_t i=0;i<p.evidence.size();++i){
            const auto& e=p.evidence[i];const auto id=static_cast<unsigned>(e.strategy);
            if(id>2||(!i&&id!=0)||(i&&id<=previous)||!e.qualified||!e.bytes||e.bytes>128u*1024u*1024u)
                throw std::invalid_argument("profile evidence");
            for(double t:e.median_us)if(!(t>0.)||t>1e12||!std::isfinite(t))throw std::invalid_argument("profile timing");
            previous=id;
        }
    }
    static std::string make_key(const P& program,std::size_t cells,bool reverse,const std::string& environment,std::size_t budget){
        if(environment.empty()||environment.size()>128)throw std::invalid_argument("profile environment");
        for(char ch:environment)if(!((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='-'||ch=='_'||ch=='.'))
            throw std::invalid_argument("profile environment");
        std::ostringstream out;out.imbue(std::locale::classic());
        out<<"skell-ew-v1:"<<environment<<':'<<sizeof(void*)<<':'<<P::simd_available()<<':'<<std::fegetround();
#if defined(_M_X64) || defined(__x86_64__)
        // Include rounding and denormal modes; not transient exception flags.
        out<<':'<<(_mm_getcsr()&0xe040u);
#endif
#if defined(__clang__)
        out<<":clang-"<<__clang_major__<<'.'<<__clang_minor__<<'.'<<__clang_patchlevel__;
#elif defined(_MSC_VER)
        out<<":msvc-"<<_MSC_FULL_VER;
#elif defined(__GNUC__)
        out<<":gcc-"<<__GNUC__<<'.'<<__GNUC_MINOR__<<'.'<<__GNUC_PATCHLEVEL__;
#else
        out<<":other";
#endif
        out<<':'<<cells<<':'<<reverse<<':'<<budget<<':'<<program.arity_<<':'<<program.result_;
        for(const auto& s:program.steps_){
            out<<':'<<static_cast<unsigned>(s.op)<<',';
            if(s.op==P::Code::literal){
                static_assert(sizeof(double)==sizeof(std::uint64_t),"binary64 profile");
                std::uint64_t bits_value=0;std::memcpy(&bits_value,&s.constant,sizeof(bits_value));
                out<<std::hex<<bits_value<<std::dec;
            }else out<<s.a<<','<<s.b;
        }
        return out.str();
    }
    void allocate_arena(){
        arena_=std::make_unique<Arena>();
        arena_->values.assign(slot_count_,Buffer(cells_));
        if(reverse_)arena_->gradients.assign(program_.arity_+program_.steps_.size(),Buffer(cells_));
    }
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
            const auto& s=program_.steps_[i];auto& out=a.values[slots_[i]];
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
    static std::string describe(const P& p,std::size_t cells,bool reverse,const std::string& environment,std::size_t budget=64u*1024u*1024u){
        if(!cells||cells>P::max_cells||cells>(P::cell_cap-(reverse?2u:0u))/(2*(p.arity_+p.steps_.size())))
            throw std::length_error("adaptive cell budget");
        return make_key(p,cells,reverse,environment,budget);
    }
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
    // Versioned bounded text, intentionally no input data or executable bytes.
    // Persistence and atomic/exclusive file ownership belong to the caller.
    static std::string encode_profile(const Profile& p){
        validate_profile(p);
        std::ostringstream out;out.imbue(std::locale::classic());
        out<<"SKELL-ELEMENTWISE-PROFILE-1\n"<<p.key<<'\n'<<p.evidence.size()<<'\n'<<std::setprecision(std::numeric_limits<double>::max_digits10);
        for(const auto& e:p.evidence)out<<static_cast<unsigned>(e.strategy)<<' '<<e.bytes<<' '<<e.median_us[0]<<' '<<e.median_us[1]<<'\n';
        return out.str();
    }
    static Profile decode_profile(const std::string& encoded){
        if(encoded.size()>8192)throw std::invalid_argument("profile size");
        std::istringstream in(encoded);in.imbue(std::locale::classic());
        std::string magic;Profile p;std::size_t count=0;
        if(!std::getline(in,magic)||magic!="SKELL-ELEMENTWISE-PROFILE-1"||!std::getline(in,p.key)||!(in>>count)||!count||count>3)
            throw std::invalid_argument("profile format");
        for(std::size_t i=0;i<count;++i){
            unsigned id=0;std::size_t bytes=0;double a=0.,b=0.;
            if(!(in>>id>>bytes>>a>>b)||id>2)throw std::invalid_argument("profile record");
            p.evidence.push_back({static_cast<Strategy>(id),bytes,true,{a,b}});
        }
        in>>std::ws;if(!in.eof())throw std::invalid_argument("profile trailing data");
        validate_profile(p);return p;
    }
    Profile profile()const{
        if(profile_key_.empty()||!cost_.tuned||cost_.profile_reused)throw std::logic_error("no fresh profile");
        Profile p{profile_key_,{}};
        for(const auto& e:evidence_)if(e.qualified)p.evidence.push_back(e);
        validate_profile(p);return p;
    }
    // Conservative reuse forecast: take the smaller absolute saving on
    // the two input sets. Setup is a common sunk cost after calibration.
    // Keep the best qualified steady-state strategy even if payback fails.
    static CostReport forecast(const std::vector<Evidence>& e,Strategy selected,
                               double preparation_us,std::size_t expected_calls){
        if(!std::isfinite(preparation_us)||preparation_us<0.)throw std::invalid_argument("invalid preparation cost");
        (void)choose(e); // validate complete qualified timings
        CostReport report;report.expected_calls=expected_calls;report.preparation_us=preparation_us;report.tuned=true;
        const auto it=std::find_if(e.begin(),e.end(),[&](const Evidence& item){return item.strategy==selected&&item.qualified;});
        if(it==e.end())throw std::invalid_argument("unqualified selected strategy");
        report.minimum_saving_us=std::min(e.front().median_us[0]-it->median_us[0],e.front().median_us[1]-it->median_us[1]);
        if(report.minimum_saving_us>0.){
            report.break_even_calls=std::ceil(preparation_us/report.minimum_saving_us);
            report.net_saving_us=static_cast<double>(expected_calls)*report.minimum_saving_us-preparation_us;
            report.amortizes=expected_calls>0&&report.net_saving_us>=0.;
        }else{
            report.break_even_calls=std::numeric_limits<double>::infinity();
            report.net_saving_us=-preparation_us;
        }
        return report;
    }
    // For an explicit horizon, maximize worst absolute savings rather
    // than relative speed. Require the same 5% improvement on both sets.
    static Strategy choose_reuse(const std::vector<Evidence>& e){
        (void)choose(e);
        Strategy best=Strategy::scalar;double saving=0.;
        for(std::size_t i=1;i<e.size();++i){
            if(!e[i].qualified)continue;
            const auto& a=e.front().median_us;const auto& b=e[i].median_us;
            if(b[0]>=.95*a[0]||b[1]>=.95*a[1])continue;
            const auto gain=std::min(a[0]-b[0],a[1]-b[1]);
            if(gain>saving){best=e[i].strategy;saving=gain;}
        }
        return best;
    }
    AdaptiveElementwiseProgram(P p,const std::vector<Buffer>& calibration,
        const std::vector<Buffer>& validation,bool reverse=false,std::size_t budget=64u*1024u*1024u,
        std::size_t expected_calls=0,const std::string& environment={},const Profile* previous=nullptr,const Prediction* predicted=nullptr)
        :program_(std::move(p)),cells_(calibration.empty()?0:calibration.front().size()),reverse_(reverse){
        const auto started=std::chrono::steady_clock::now();
        cost_.expected_calls=expected_calls;
        validate(calibration);validate(validation);
        const auto arity=program_.arity_,steps=program_.steps_.size();
        if(!cells_||cells_>P::max_cells||cells_>(P::cell_cap-(reverse_?2u:0u))/(2*(arity+steps)))
            throw std::length_error("adaptive cell budget");
        // Limit estimated per-call payload, not peak calibration RSS.
        // Caller inputs, object metadata and allocator overhead excluded.
        const std::size_t output=cells_*(1+(reverse_?arity:0))*sizeof(double);
        const std::size_t scalar=output+program_.scratch_bytes();
        const std::size_t simd=output+2*program_.scratch_bytes();
        plan_slots();
        const std::size_t graph=output+cells_*(slot_count_+(reverse_?arity+steps:0))*sizeof(double)+72*sizeof(const Buffer*);
        if(scalar>budget)throw std::length_error("adaptive memory budget");
        evidence_.push_back({Strategy::scalar,scalar,true,{}});
        const bool allow_simd=P::simd_available()&&simd<=budget,allow_graph=graph<=budget;
        if((previous||predicted)&&environment.empty())throw std::invalid_argument("profile environment required");
        if(!environment.empty())profile_key_=make_key(program_,cells_,reverse_,environment,budget);
        if(previous){
            validate_profile(*previous);
            bool compatible=previous->key==profile_key_;
            for(const auto& e:previous->evidence){
                const bool match=e.strategy==Strategy::scalar?e.bytes==scalar:e.strategy==Strategy::simd?allow_simd&&e.bytes==simd:allow_graph&&e.bytes==graph;
                compatible=compatible&&match;
            }
            // Four untimed evaluations fit the explicit horizon budget.
            if(compatible&&(!expected_calls||expected_calls>=16)){
                const auto selected=expected_calls?choose_reuse(previous->evidence):choose(previous->evidence);
                if(selected==Strategy::prepared)allocate_arena();
                bool qualified=true;
                const std::array<const std::vector<Buffer>*,2> sets{&calibration,&validation};
                for(const auto* data:sets){
                    ++cost_.calibration_calls;
                    const auto reference=program_.evaluate(*data,reverse_);
                    try{++cost_.calibration_calls;if(!equal(reference,run(selected,*data)))qualified=false;}
                    catch(const std::domain_error&){qualified=false;}
                }
                const auto elapsed=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-started).count();
                if(qualified){
                    evidence_=previous->evidence;chosen_=selected;
                    cost_=forecast(evidence_,chosen_,elapsed,expected_calls);
                    cost_.calibration_calls=4;cost_.tuned=false;cost_.profile_reused=true;
                }else{
                    // Do not spend another calibration budget on a rejected hint.
                    arena_.reset();cost_.preparation_us=elapsed;
                }
                return;
            }
        }
        // A prediction is not historical measurement. Qualify a proposed
        // alternative with two fresh bitwise comparisons and three rotated
        // timing pairs per input set (16 evaluations, bounded by horizon).
        if(predicted&&predicted->key==profile_key_&&(!expected_calls||expected_calls>=64)&&
           ((predicted->strategy==Strategy::simd&&allow_simd)||(predicted->strategy==Strategy::prepared&&allow_graph))){
            const auto candidate=predicted->strategy;
            cost_.prediction_tested=true;
            if(candidate==Strategy::prepared)allocate_arena();
            Evidence baseline{Strategy::scalar,scalar,true,{}},proposal{candidate,candidate==Strategy::simd?simd:graph,true,{}};
            const std::array<const std::vector<Buffer>*,2> sets{&calibration,&validation};
            for(std::size_t k=0;k<sets.size();++k){
                ++cost_.calibration_calls;
                const auto reference=program_.evaluate(*sets[k],reverse_);
                try{++cost_.calibration_calls;if(!equal(reference,run(candidate,*sets[k])))proposal.qualified=false;}
                catch(const std::domain_error&){proposal.qualified=false;}
                if(!proposal.qualified)break;
                std::array<double,3> a{},b{};
                const auto measure=[&](Strategy strategy){
                    const auto begin=std::chrono::steady_clock::now();
                    ++cost_.calibration_calls;
                    const auto value=run(strategy,*sets[k]);
                    const double us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-begin).count();
                    if(!equal(value,reference))throw std::logic_error("prediction timing parity");
                    return std::max(us,1e-9);
                };
                for(std::size_t i=0;i<3;++i){
                    if(i%2){b[i]=measure(candidate);a[i]=measure(Strategy::scalar);}
                    else{a[i]=measure(Strategy::scalar);b[i]=measure(candidate);}
                }
                std::sort(a.begin(),a.end());std::sort(b.begin(),b.end());
                baseline.median_us[k]=a[1];proposal.median_us[k]=b[1];
            }
            if(proposal.qualified){
                evidence_={baseline,proposal};chosen_=choose(evidence_);
                cost_.prediction_accepted=chosen_==candidate;
            }
            if(chosen_!=Strategy::prepared)arena_.reset();
            cost_.preparation_us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-started).count();
            return;
        }
        const std::size_t candidates=1+(allow_simd?1u:0u)+(allow_graph?1u:0u);
        // Bound calibration by execution-count equivalents, not time.
        // Four qualification evaluations plus ten timed rounds per candidate.
        auto calls=std::max<std::size_t>(1,std::min<std::size_t>(32,100000/(cells_*(arity+steps))));
        if(expected_calls){
            const auto allowance=expected_calls/4/candidates;
            if(candidates==1||allowance<14){
                // No speculative numeric work. Actual execute still checks
                // every input/intermediate. Only shape was validated here.
                cost_.preparation_us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-started).count();
                return;
            }
            calls=std::min(calls,(allowance-4)/10);
        }
        if(allow_simd)evidence_.push_back({Strategy::simd,simd,false,{}});
        if(allow_graph){
            allocate_arena();
            evidence_.push_back({Strategy::prepared,graph,false,{}});
        }
        const std::array<const std::vector<Buffer>*,2> sets{&calibration,&validation};
        for(auto& e:evidence_){
            e.qualified=true;
            for(const auto* data:sets){
                ++cost_.calibration_calls;
                const auto reference=program_.evaluate(*data,reverse_);
                try{++cost_.calibration_calls;if(!equal(reference,run(e.strategy,*data)))e.qualified=false;}
                catch(const std::domain_error&){e.qualified=false;}
            }
        }
        // Work bound: five rotated rounds, at most 32 calls per strategy
        // per input set; calibration is never on the execution path.
        for(std::size_t k=0;k<sets.size();++k){
            std::vector<std::array<double,5>> samples(evidence_.size());
            for(std::size_t trial=0;trial<5;++trial)for(std::size_t offset=0;offset<evidence_.size();++offset){
                const auto i=(offset+trial)%evidence_.size();auto& e=evidence_[i];
                if(!e.qualified)continue;
                const auto begin=std::chrono::steady_clock::now();
                double checksum=0.;
                for(std::size_t j=0;j<calls;++j){
                    ++cost_.calibration_calls;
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
        chosen_=expected_calls?choose_reuse(evidence_):choose(evidence_);
        if(chosen_!=Strategy::prepared)arena_.reset();
        const auto count=cost_.calibration_calls;
        cost_=forecast(evidence_,chosen_,std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-started).count(),expected_calls);
        cost_.calibration_calls=count;
    }
    Strategy strategy()const noexcept{return chosen_;}
    const CostReport& cost_report()const noexcept{return cost_;}
    std::size_t planned_slots()const noexcept{return slot_count_;}
    const std::vector<Evidence>& evidence()const noexcept{return evidence_;}
    Result execute(const std::vector<Buffer>& inputs){validate(inputs);return run(chosen_,inputs);}
};
}
