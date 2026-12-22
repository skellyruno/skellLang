// Awaken architecture evolution: bounded, reproducible, opt-in research.
// Each generation keeps an incumbent, trains mutations on a common budget,
// selects on validation, and re-trains for a fresh independent qualification.
// Persist evidence and architecture (not weights) using exclusive output.
#include "../runtime/transformer.h"
#include "awaken_training.h"
#include "awaken_expression.h"
#include "awaken_policy.h"
#include "../runtime/neural.h"
#include <optional>
#ifdef SKELL_COMPILED_EXPRESSION
extern "C" double sk_discoverweight(double,double,double,double,double,double);
#endif
#include <array>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <locale>
#include <limits>
#include <sstream>
#include <tuple>
namespace {
using Model=skell::math::TinyTransformer;
using Order=skell::math::TensorGraph::LinearOrder;
using skell::runtime::WorkerPool;
struct Genome {
    std::size_t width=8,heads=2,hidden=16,blocks=1;
    unsigned rule=0,rate=0,decay=0;
    std::string expression="-";
    bool operator==(const Genome& b) const{return std::tie(width,heads,hidden,blocks,rule,rate,decay,expression)==std::tie(b.width,b.heads,b.hidden,b.blocks,b.rule,b.rate,b.decay,b.expression);}
};
bool valid(const Genome& g){
    return g.width>=4&&g.width<=32&&g.heads&&g.heads<=8&&g.width%g.heads==0&&
        g.hidden>=8&&g.hidden<=64&&g.blocks>=1&&g.blocks<=3&&g.rule<4&&g.rate<3&&g.decay<8&&
        (g.expression=="-"||(g.rule==0&&g.expression.size()<=skell::awaken::Expression::limit));
}
struct Score {
    std::size_t correct=0,total=0,parameters=0;
    double loss=0.;
};
struct Evidence {Genome genome;Score score;unsigned steps=0;bool failed=false;};
struct Record {
    unsigned generation=0;
    Genome parent,champion;
    Score reference,qualified,reference2,qualified2;
    unsigned trials=1;
    unsigned explored=0;
    bool promoted=false;
    std::vector<Evidence> evidence;
    unsigned selected=0;
    Score attempted,attempted2;
    bool qualification_failed=false;
};
struct State {std::vector<Record> history;};
std::size_t count_parameters(const Genome& g){
    return 10+23*g.width+g.blocks*(2*g.width+4*g.width*g.width+2*g.width*g.hidden);
}
using skell::awaken::adam;
using skell::awaken::kernel;
using skell::awaken::learning_rate;
struct Random {
    std::uint64_t seed;
    std::size_t below(std::size_t n){seed=seed*6364136223846793005ULL+1442695040888963407ULL;return static_cast<std::size_t>((seed>>32)%n);}
};
struct Split {std::vector<Model::Example> train,validation;};
Split dataset(std::uint64_t seed,unsigned task=0){
    // Whole ordered pairs are held out (both query labels). Fresh split
    // and initialization for the qualification stage. Synthetic only.
    Random rng{seed};
    std::array<std::size_t,64> pairs{};
    for(std::size_t i=0;i<pairs.size();++i)pairs[i]=i;
    for(std::size_t i=pairs.size();i>1;--i)std::swap(pairs[i-1],pairs[rng.below(i)]);
    Split result;
    for(std::size_t i=0;i<pairs.size();++i)for(std::size_t q=0;q<2;++q){
        const auto a=pairs[i]/8,b=pairs[i]%8;
        const auto label=task?(q?(a+8-b)%8:(a+b)%8):(q?b:a);
        Model::Example ex{{a,b,8+q},{10,10,label}};
        (i<48?result.train:result.validation).push_back(std::move(ex));
    }
    return result;
}
// A synthesized positive expression controls a globally shared, bounded
// time-varying EMA. Product bias corrections in TinyTransformer remain valid.
// Fixed historical recurrences retain their exact coefficients.
using Expression=skell::awaken::Expression;
std::array<double,4> decay_at(const Genome& g,const std::optional<Expression>& expr,std::uint64_t step){
    constexpr std::array<std::array<double,4>,4> fixed{{{{.9,.1,.999,.001}},{{.8,.2,.99,.01}},{{.95,.05,.99,.01}},{{.9,.1,.95,.05}}}};
    if(g.decay<4)return fixed.at(g.decay);
    const double time=static_cast<double>(step)/(50.+static_cast<double>(step));
    const double signal=expr?expr->value(time):time+.1;
    const double gate=signal/(1.+signal);
    const double a1=(g.decay&1u)?.025+.125*gate:.05+.2*gate;
    const double a2=(g.decay&2u)?.001+.019*gate:.005+.045*gate;
    return {1.-a1,a1,1.-a2,a2};
}
std::optional<Expression> optimizer_expression(const Genome& g){
    if(g.expression=="-")return std::nullopt;
    return std::optional<Expression>{std::in_place,g.expression};
}
void train_step(Model& model,const Genome& g,const std::optional<Expression>& expr,const std::vector<Model::Example>& batch){
    if(!expr&&g.decay==0){model.train(batch,learning_rate(g.rate));return;}
    const auto decay=decay_at(g,expr,model.steps());
    const auto update=[&](double weight,double m,double v,double p,double q,double rate){
        return expr?expr->update(weight,m,v,p,q,rate):kernel(g.rule)(weight,m,v,p,q,rate);
    };
    model.train_with(batch,learning_rate(g.rate),update,decay[0],decay[1],decay[2],decay[3]);
}
Score evaluate(const Genome& g,const Split& split,std::uint64_t seed,unsigned steps,Order order=Order::dot){
    Model model(10,3,g.width,g.heads,g.hidden,seed,kernel(g.rule),true,g.blocks,order);
    const auto expression=optimizer_expression(g);
    Random rng{seed^0x91936e2a8f2b1771ULL};
    std::vector<Model::Example> batch;
    for(unsigned step=0;step<steps;++step){
        batch.clear();
        for(unsigned j=0;j<8;++j)batch.push_back(split.train[rng.below(split.train.size())]);
        train_step(model,g,expression,batch);
    }
    Score out;out.parameters=model.parameters().size();out.total=split.validation.size();
    const auto metrics=model.score_last(split.validation);
    out.loss=metrics.first;out.correct=metrics.second;
    if(!std::isfinite(out.loss)||out.loss<0.||out.parameters!=count_parameters(g))throw std::logic_error("invalid evolution result");
    return out;
}
// Accuracy is the hard first criterion; among similarly accurate
// candidates choose smaller models within a 0.01 nats loss tolerance.
// The qualification gate is stricter: no accuracy regression and no
// material loss regression, plus a measurable quality or size gain.
bool better(const Score& a,const Score& b){
    if(a.correct!=b.correct)return a.correct>b.correct;
    if(a.loss+0.01<b.loss)return true;
    if(a.loss>b.loss+0.01)return false;
    if(a.parameters!=b.parameters)return a.parameters<b.parameters;
    return a.loss<b.loss;
}
bool nonregression(const Score& a,const Score& b){
    return a.total==b.total&&a.correct>=b.correct&&a.loss<=b.loss+0.01;
}
bool promote(const Score& a,const Score& b){
    if(!nonregression(a,b))return false;
    return a.correct>b.correct||a.loss+0.01<b.loss||a.parameters<b.parameters;
}
// History informs proposal order only; never substitutes for fresh evaluation.
struct Experience {unsigned trials=0,failures=0;double reward=0.;};
Experience experience(const State& state,const Genome& candidate){
    Experience result;
    for(const auto& record:state.history){
        if(record.evidence.empty()||record.evidence.front().failed)continue;
        const auto& baseline=record.evidence.front().score;
        for(const auto& item:record.evidence){
            if(item.genome.expression!=candidate.expression||item.genome.rule!=candidate.rule||
               item.genome.decay!=candidate.decay||item.genome.rate!=candidate.rate||item.genome==record.parent)continue;
            ++result.trials;
            if(item.failed){++result.failures;result.reward-=2.;continue;}
            const double accuracy=(static_cast<double>(item.score.correct)-static_cast<double>(baseline.correct))/32.;
            const double loss=std::max(-1.,std::min(1.,(baseline.loss-item.score.loss)/(1.+baseline.loss)));
            result.reward+=accuracy+loss;
            if(record.selected&&item.genome==record.evidence[record.selected].genome&&!record.promoted){
                ++result.failures;result.reward-=.5;
            }
        }
    }
    return result;
}
skell::awaken::Features policy_features(const Genome& g){
    skell::awaken::Features x{};
    x[0]=static_cast<double>(g.width)/32.;x[1]=static_cast<double>(g.heads)/8.;
    x[2]=static_cast<double>(g.hidden)/64.;x[3]=static_cast<double>(g.blocks)/3.;
    x[4]=static_cast<double>(g.rate)/2.;x[5]=static_cast<double>(g.decay)/7.;
    x[6]=static_cast<double>(g.rule)/3.;x[7]=g.expression=="-"?0.:1.;
    if(g.expression!="-"){
        x[8]=static_cast<double>(g.expression.size())/15.;
        x[9]=static_cast<double>(std::count(g.expression.begin(),g.expression.end(),'*'))/15.;
        x[10]=static_cast<double>(std::count(g.expression.begin(),g.expression.end(),'r'))/15.;
        x[11]=static_cast<double>(std::count(g.expression.begin(),g.expression.end(),'i'))/15.;
    }
    return x;
}
skell::awaken::Policy history_policy(const State& state){
    std::vector<skell::awaken::Observation> train,holdout;
    for(std::size_t i=0;i<state.history.size();++i){
        const auto& record=state.history[i];
        if(record.evidence.empty()||record.evidence.front().failed)continue;
        auto& destination=i+1==state.history.size()?holdout:train;
        const auto& base=record.evidence.front().score;
        for(std::size_t j=1;j<record.evidence.size();++j){
            const auto& item=record.evidence[j];
            double reward=-2.;
            if(!item.failed){
                reward=(static_cast<double>(item.score.correct)-static_cast<double>(base.correct))/32.+
                    std::max(-1.,std::min(1.,(base.loss-item.score.loss)/(1.+base.loss)));
                if(j==record.selected&&!record.promoted)reward-=.5;
            }
            destination.push_back({policy_features(item.genome),reward});
        }
    }
    return skell::awaken::qualify_policy(train,holdout);
}
double observed_reward(const Record& record,const Evidence& item){
    if(item.failed)return -2.;
    const auto& base=record.evidence.front().score;
    return (static_cast<double>(item.score.correct)-static_cast<double>(base.correct))/32.+
        std::max(-1.,std::min(1.,(base.loss-item.score.loss)/(1.+base.loss)));
}
skell::awaken::Proposal proposal(const State& state,const Genome& candidate,const skell::awaken::Policy& policy){
    const auto x=experience(state,candidate);
    const auto count=1.+x.trials;
    return {(x.reward+.25)/count,1./std::sqrt(count),x.failures/count,policy.score(policy_features(candidate))};
}
// Reconstruct the expression pool in its original tie order. Architecture,
// rate and decay mutations are outside this ranker's control. Only score
// expressions with archived outcomes and an identical training budget.
std::optional<skell::awaken::ReplayScores> replay(const State& prefix,const Record& trial){
    if(trial.evidence.empty()||trial.evidence.front().failed)return {};
    std::vector<const Evidence*> pool;
    for(const auto& code:skell::awaken::expression_mutations(trial.parent.expression,trial.generation)){
        auto g=trial.parent;g.rule=0;g.expression=code;
        const auto match=std::find_if(trial.evidence.begin()+1,trial.evidence.end(),
            [&](const Evidence& e){return e.genome==g;});
        if(match!=trial.evidence.end()){
            if(!pool.empty()&&pool.front()->steps!=match->steps)return {};
            pool.push_back(&*match);
        }
    }
    if(pool.size()<2)return {};
    const auto predictor=history_policy(prefix);
    skell::awaken::ReplayScores scores{},best{};
    best.fill(-std::numeric_limits<double>::infinity());
    for(const auto* item:pool){
        const auto features=proposal(prefix,item->genome,predictor);
        for(std::size_t j=0;j<best.size();++j){
            const auto rank=skell::awaken::strategies[j].rank(features);
            if(rank>best[j]){best[j]=rank;scores[j]=observed_reward(trial,*item);}
        }
    }
    return scores;
}
skell::awaken::Strategy meta_strategy(const State& state){
    if(state.history.size()<5)return {};
    std::vector<skell::awaken::ReplayScores> rows;
    State prefix;
    for(const auto& record:state.history){
        if(prefix.history.size()>=3){
            const auto scores=replay(prefix,record);
            if(!scores)return {}; // never silently drop an unsupported holdout
            rows.push_back(*scores);
        }
        prefix.history.push_back(record);
    }
    const auto result=skell::awaken::select_strategy(rows);
    std::printf("Meta-policy replay: %zu matched rounds, %zu strategies, candidate %zu, development gain %.9g, validation gain %.9g, %s\n",
        rows.size(),skell::awaken::strategies.size(),result.candidate,result.development_gain,result.validation_gain,
        result.accepted?"accepted":"fallback");
    return result.strategy();
}
bool replay_test(){
    using namespace skell::awaken;
    std::vector<ReplayScores> rows(4);
    for(auto& row:rows)row[1]=.1;
    if(!select_strategy(rows).accepted)return false;
    rows[2][1]=-.01;rows[3][2]=1.;
    const auto rejected=select_strategy(rows);
    if(rejected.accepted||rejected.candidate!=1||rejected.strategy().explore!=.25)return false;
    rows[2][1]=std::numeric_limits<double>::infinity();
    if(select_strategy(rows).accepted||select_strategy({}).accepted)return false;
    Record trial;trial.generation=4;trial.evidence.resize(4);
    const auto codes=expression_mutations("-",4);
    if(codes.size()<2)return false;
    trial.evidence[1].genome.width=12;trial.evidence[1].score.correct=32;
    trial.evidence[2].genome.expression=codes[1];trial.evidence[2].failed=true;
    trial.evidence[3].genome.expression=codes[0];trial.evidence[3].score.correct=8;
    const auto original=replay({},trial);
    if(!original||(*original)[0]!=.25)return false;
    trial.evidence[3].failed=true;
    const auto failed=replay({},trial);
    if(!failed||(*failed)[0]!=-2.)return false;
    trial.evidence[2].steps=42;
    return !replay({},trial);
}
std::vector<Genome> mutations(Genome g,unsigned generation,const State& state){
    std::vector<Genome> out{g};
    const auto add=[&](Genome candidate){
        if(valid(candidate)&&std::find(out.begin(),out.end(),candidate)==out.end())out.push_back(candidate);
    };
    auto candidate=g;candidate.blocks=g.blocks==3?2:g.blocks+1;add(candidate);
    candidate=g;candidate.hidden=g.hidden>8?g.hidden-4:g.hidden+4;add(candidate);
    candidate=g;candidate.heads=g.heads==1?2:1;add(candidate);
    candidate=g;candidate.width=g.width>=12?g.width-4:g.width+4;
    candidate.heads=2;candidate.hidden=2*candidate.width;add(candidate);
    candidate=g;candidate.hidden=std::min<std::size_t>(64,g.hidden+8);add(candidate);
    // Rotate remaining exploration using accumulated generation number.
    if(out.size()>3)std::rotate(out.begin()+1,out.begin()+1+(generation%(out.size()-1)),out.end());
    if(out.size()>3)out.resize(3);
    // Reserve search budget for mathematical mutations, even if architecture grows.
    candidate=g;candidate.expression="-";candidate.rule=(g.rule+1+generation%3)%4;add(candidate);
    candidate=g;candidate.rate=(g.rate+1+generation%2)%3;add(candidate);
    // Joint mutation allows interaction between a new rule and topology.
    candidate=g;candidate.decay=(g.decay+1+generation%7)%8;add(candidate);
    const auto expressions=skell::awaken::expression_mutations(g.expression,generation);
    std::vector<Genome> proposals;
    for(const auto& expression:expressions){
        candidate=g;candidate.rule=0;candidate.expression=expression;
        proposals.push_back(candidate);
    }
    // Keep one deterministic exploration slot; rank the remaining candidates
    // using archived outcome evidence rather than repeatedly retrying failures.
    if(!proposals.empty()){
        const auto exploration=proposals[generation%proposals.size()];
        add(exploration);
        const auto policy=history_policy(state);
        std::printf("Proposal policy: neural %s, held-out MSE %.9g vs constant %.9g\n",
            policy.enabled?"enabled":"fallback",policy.learned_error,policy.baseline_error);
        const auto strategy=meta_strategy(state);
        // History and policy are immutable during ranking. Scan the archive
        // once per expression, keeping the original stable tie order.
        std::vector<std::pair<double,std::size_t>> ranked;
        ranked.reserve(proposals.size());
        for(std::size_t i=0;i<proposals.size();++i)
            ranked.emplace_back(strategy.rank(proposal(state,proposals[i],policy)),i);
        std::stable_sort(ranked.begin(),ranked.end(),[](const auto& left,const auto& right){
            return left.first>right.first;
        });
        for(const auto& entry:ranked){if(out.size()>=8)break;add(proposals[entry.second]);}
        const auto& best=proposals[ranked.front().second];
        candidate=best;candidate.decay=4+generation%4;add(candidate);
        if(out.size()>1){candidate=out[1];candidate.rule=0;candidate.expression=best.expression;add(candidate);}
    }
    return out;
}
Record evolve(const State& state,WorkerPool& workers){
    if(state.history.size()>=32)throw std::length_error("evolution history budget");
    const unsigned generation=static_cast<unsigned>(state.history.size()+1);
    const Genome parent=state.history.empty()?Genome{}:state.history.back().champion;
    const auto candidates=mutations(parent,generation,state);
    const auto selection=dataset(1009u+generation*7919u);
    // Equalize approximate parameter-update work, capped at twice the
    // incumbent step budget. Not FLOP parity or measured hardware cost.
    const auto steps=[&](const Genome& g,unsigned budget){
        return static_cast<unsigned>(std::min<std::size_t>(2u*budget,
            std::max<std::size_t>(1,budget*count_parameters(parent)/count_parameters(g))));
    };
    Record r;r.generation=generation;r.parent=parent;r.champion=parent;r.trials=2;
    r.explored=static_cast<unsigned>(candidates.size());r.evidence.resize(candidates.size());
    const auto n=std::min(workers.size(),candidates.size());
    workers.dispatch(n,[&](std::size_t id){
        for(std::size_t i=id;i<candidates.size();i+=n){
            auto& item=r.evidence[i];item.genome=candidates[i];item.steps=steps(item.genome,300);
            try{item.score=evaluate(item.genome,selection,43,item.steps);}
            catch(const std::domain_error&){item.failed=true;}
        }
    });
    if(r.evidence.front().failed)throw std::runtime_error("incumbent selection failed");
    std::size_t best=0;
    for(std::size_t i=1;i<r.evidence.size();++i)
        if(!r.evidence[i].failed&&better(r.evidence[i].score,r.evidence[best].score))best=i;
    r.selected=static_cast<unsigned>(best);
    const auto independent=dataset(800011u+generation*104729u);
    const auto independent2=dataset(1900013u+generation*15485863u,1);
    r.reference=evaluate(parent,independent,101+generation,500);
    r.reference2=evaluate(parent,independent2,307+generation,500);
    r.qualified=r.reference;r.qualified2=r.reference2;
    if(best){
        try{
            r.attempted=evaluate(candidates[best],independent,101+generation,steps(candidates[best],500));
            r.attempted2=evaluate(candidates[best],independent2,307+generation,steps(candidates[best],500));
            r.promoted=nonregression(r.attempted,r.reference)&&nonregression(r.attempted2,r.reference2)&&
                (promote(r.attempted,r.reference)||promote(r.attempted2,r.reference2));
        }catch(const std::domain_error&){r.qualification_failed=true;}
        if(r.promoted){r.champion=candidates[best];r.qualified=r.attempted;r.qualified2=r.attempted2;}
    }
    for(const auto& item:r.evidence)std::printf("Candidate %s rule %u decay %u rate %u steps %u: %zu/%zu %.9g, failed %s\n",
        item.genome.expression.c_str(),item.genome.rule,item.genome.decay,item.genome.rate,item.steps,
        item.score.correct,item.score.total,item.score.loss,item.failed?"yes":"no");
    std::printf("Evolution generation %u: %zu candidates, champion %s, retrieval %zu/%zu %.9g -> %zu/%zu %.9g, arithmetic %zu/%zu %.9g -> %zu/%zu %.9g, promoted %s\n",
        generation,candidates.size(),r.champion.expression.c_str(),r.reference.correct,r.reference.total,r.reference.loss,
        r.qualified.correct,r.qualified.total,r.qualified.loss,r.reference2.correct,r.reference2.total,r.reference2.loss,
        r.qualified2.correct,r.qualified2.total,r.qualified2.loss,r.promoted?"yes":"no");
    return r;
}
void write_genome(std::ostream& out,const Genome& g){out<<g.width<<' '<<g.heads<<' '<<g.hidden<<' '<<g.blocks<<' '<<g.rule<<' '<<g.rate<<' '<<g.decay<<' '<<g.expression<<' ';}
void write_score(std::ostream& out,const Score& s){out<<s.correct<<' '<<s.total<<' '<<s.parameters<<' '<<s.loss<<' ';}
void write(std::ostream& out,const State& state){
    out.imbue(std::locale::classic());out<<std::setprecision(17)<<"awaken-evolution-v4 "<<state.history.size()<<'\n';
    for(const auto& r:state.history){
        out<<r.generation<<' ';write_genome(out,r.parent);write_genome(out,r.champion);
        write_score(out,r.reference);write_score(out,r.qualified);out<<r.trials<<' ';
        if(r.trials==2){write_score(out,r.reference2);write_score(out,r.qualified2);}
        out<<r.explored<<' '<<r.promoted<<' '<<r.evidence.size()<<' ';
        if(!r.evidence.empty()){
            out<<r.selected<<' '<<r.qualification_failed<<' ';
            if(r.selected&&!r.qualification_failed){write_score(out,r.attempted);write_score(out,r.attempted2);}
            for(const auto& item:r.evidence){write_genome(out,item.genome);out<<item.steps<<' '<<item.failed<<' ';
                if(!item.failed)write_score(out,item.score);}
        }
        out<<'\n';
    }
    if(!out)throw std::runtime_error("evolution state write");
}
State read(std::istream& in){
    in.imbue(std::locale::classic());std::string version;std::size_t count=0;
    if(!(in>>version>>count)||(version!="awaken-evolution-v1"&&version!="awaken-evolution-v2"&&version!="awaken-evolution-v3"&&version!="awaken-evolution-v4")||count>32)throw std::invalid_argument("evolution state version");
    const bool legacy=version=="awaken-evolution-v1",extended=version=="awaken-evolution-v3"||version=="awaken-evolution-v4";
    State state;Genome expected;
    const auto genome=[&](){Genome g;if(!(in>>g.width>>g.heads>>g.hidden>>g.blocks)||(!legacy&&!(in>>g.rule>>g.rate))||(extended&&!(in>>g.decay>>g.expression))||!valid(g))throw std::invalid_argument("evolution genome");
        if(g.expression!="-"&&!skell::awaken::qualify_expression(skell::awaken::Expression(g.expression)))throw std::invalid_argument("evolution expression");
        return g;};
    const auto score=[&](const Genome& g){
        Score s;if(!(in>>s.correct>>s.total>>s.parameters>>s.loss)||s.total!=32||s.correct>s.total||
            s.parameters!=count_parameters(g)||!std::isfinite(s.loss)||s.loss<0.)throw std::invalid_argument("evolution score");
        return s;
    };
    for(std::size_t i=0;i<count;++i){
        Record r;unsigned accepted=0;if(!(in>>r.generation)||r.generation!=i+1)throw std::invalid_argument("evolution generation");
        r.parent=genome();r.champion=genome();r.reference=score(r.parent);r.qualified=score(r.champion);
        if(!legacy){if(!(in>>r.trials)||r.trials<1||r.trials>2)throw std::invalid_argument("evolution trials");
            if(r.trials==2){r.reference2=score(r.parent);r.qualified2=score(r.champion);}
        }
        if(!(in>>r.explored>>accepted)||r.explored<2||r.explored>(r.trials==1?5u:extended?10u:8u)||accepted>1||!(r.parent==expected)||
           (r.trials==1&&(r.parent.rule||r.parent.rate||r.champion.rule||r.champion.rate||r.parent.decay||r.champion.decay||r.parent.expression!="-"||r.champion.expression!="-")))
            throw std::invalid_argument("evolution lineage");
        r.promoted=accepted!=0;
        if(r.promoted){
            if(r.champion==r.parent||!nonregression(r.qualified,r.reference)||
               (r.trials==2&&!nonregression(r.qualified2,r.reference2))||
               !(promote(r.qualified,r.reference)||(r.trials==2&&promote(r.qualified2,r.reference2))))throw std::invalid_argument("evolution promotion");
        }else if(!(r.champion==r.parent)||r.qualified.correct!=r.reference.correct||r.qualified.loss!=r.reference.loss||
                 (r.trials==2&&(r.qualified2.correct!=r.reference2.correct||r.qualified2.loss!=r.reference2.loss)))
            throw std::invalid_argument("evolution rejection");
        if(extended){
            std::size_t count_evidence=0;
            if(!(in>>count_evidence)||count_evidence>10||(count_evidence&&count_evidence!=r.explored))
                throw std::invalid_argument("evolution evidence count");
            if(count_evidence){
                unsigned failure=0;
                if(r.trials!=2||!(in>>r.selected>>failure)||r.selected>=count_evidence||failure>1||(!r.selected&&failure))
                    throw std::invalid_argument("evolution evidence selection");
                r.qualification_failed=failure!=0;
                // The qualification scores are deferred until the selected
                // candidate genome is read; parse raw values first.
                const auto raw=[&](){Score s;if(!(in>>s.correct>>s.total>>s.parameters>>s.loss)||s.total!=32||
                    s.correct>s.total||!std::isfinite(s.loss)||s.loss<0.)throw std::invalid_argument("qualification score");
                    return s;};
                if(r.selected&&!r.qualification_failed){r.attempted=raw();r.attempted2=raw();}
                for(std::size_t j=0;j<count_evidence;++j){
                    Evidence item;item.genome=genome();unsigned failed=0;
                    if(!(in>>item.steps>>failed)||failed>1||!item.steps||item.steps>600)
                        throw std::invalid_argument("evolution candidate budget");
                    item.failed=failed!=0;
                    if(!item.failed)item.score=score(item.genome);
                    for(const auto& prior:r.evidence)if(prior.genome==item.genome)throw std::invalid_argument("duplicate candidate");
                    r.evidence.push_back(std::move(item));
                }
                if(!(r.evidence.front().genome==r.parent)||r.evidence.front().failed||r.evidence[r.selected].failed)
                    throw std::invalid_argument("evolution evidence parent");
                std::size_t best=0;
                for(std::size_t j=1;j<count_evidence;++j)if(!r.evidence[j].failed&&better(r.evidence[j].score,r.evidence[best].score))best=j;
                if(best!=r.selected)throw std::invalid_argument("evolution evidence ranking");
                bool evidence_accepted=false;
                if(r.selected&&!r.qualification_failed){
                    const auto params=count_parameters(r.evidence[r.selected].genome);
                    if(r.attempted.parameters!=params||r.attempted2.parameters!=params)throw std::invalid_argument("qualification parameter count");
                    evidence_accepted=nonregression(r.attempted,r.reference)&&nonregression(r.attempted2,r.reference2)&&
                        (promote(r.attempted,r.reference)||promote(r.attempted2,r.reference2));
                }
                if(evidence_accepted!=r.promoted||(evidence_accepted&&(!(r.champion==r.evidence[r.selected].genome)||
                   r.qualified.correct!=r.attempted.correct||r.qualified.loss!=r.attempted.loss||
                   r.qualified2.correct!=r.attempted2.correct||r.qualified2.loss!=r.attempted2.loss)))
                    throw std::invalid_argument("evolution evidence decision");
            }else if(r.parent.expression!="-"||r.champion.expression!="-"||r.parent.decay||r.champion.decay)
                throw std::invalid_argument("missing new evidence");
        }
        expected=r.champion;state.history.push_back(r);
    }
    std::string extra;if(in>>extra)throw std::invalid_argument("evolution trailing data");
    return state;
}
void save_bytes(const char* path,const std::string& bytes){std::FILE* f=nullptr;
#ifdef _MSC_VER
    if(fopen_s(&f,path,"wbx")!=0)f=nullptr;
#else
    f=std::fopen(path,"wbx");
#endif
    if(!f)throw std::runtime_error("cannot exclusively create evolution state");
    const auto written=std::fwrite(bytes.data(),1,bytes.size(),f);const auto closed=std::fclose(f);
    if(written!=bytes.size()||closed!=0)throw std::runtime_error("evolution state write");
}
void save(const char* path,const State& state){std::ostringstream out;write(out,state);save_bytes(path,out.str());}
State load(const char* path){
    std::ifstream f(path,std::ios::binary);if(!f)throw std::runtime_error("evolution input missing");
    std::string bytes(262145,'\0');f.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));
    if(f.bad()||f.gcount()>262144)throw std::length_error("evolution file budget");
    bytes.resize(static_cast<std::size_t>(f.gcount()));std::istringstream input(bytes);return read(input);
}
skell::awaken::Expression exported_expression(const State& state){
    if(!state.history.empty())for(const auto& item:state.history.back().evidence)
        if(item.genome.expression!="-"&&!item.failed)return skell::awaken::Expression(item.genome.expression);
    throw std::invalid_argument("no generated expression evidence");
}
std::string genome_identity(const Genome& g){std::ostringstream out;out.imbue(std::locale::classic());write_genome(out,g);return out.str();}
void champion_checkpoint(const State& state,const char* input,const char* output,unsigned additional){
    if(state.history.empty()||!additional||additional>2000)throw std::invalid_argument("checkpoint training budget");
    const auto& g=state.history.back().champion;
    const auto expr=optimizer_expression(g);
    Model model(10,3,g.width,g.heads,g.hidden,43,kernel(g.rule),true,g.blocks);
    const auto split=dataset(671293u);
    Random random{43^0x91936e2a8f2b1771ULL};
    if(input){
        std::ifstream file(input,std::ios::binary);
        if(!file)throw std::runtime_error("checkpoint input missing");
        std::string bytes(4194305,'\0');file.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));
        if(file.bad()||file.gcount()>4194304)throw std::length_error("checkpoint file budget");
        bytes.resize(static_cast<std::size_t>(file.gcount()));std::istringstream in(bytes);in.imbue(std::locale::classic());
        std::string version,identity;std::size_t generation=0,n=0;
        if(!(in>>version>>generation>>n)||version!="awaken-champion-v1"||generation!=state.history.size()||n!=count_parameters(g))
            throw std::invalid_argument("checkpoint identity");
        in.ignore(std::numeric_limits<std::streamsize>::max(),'\n');std::getline(in,identity);
        if(identity!=genome_identity(g))throw std::invalid_argument("checkpoint optimizer identity");
        auto cp=model.checkpoint();
        if(!(in>>cp.steps>>cp.beta1>>cp.beta2)||cp.steps>10000)throw std::invalid_argument("checkpoint steps");
        for(auto* array:{&cp.parameters,&cp.first,&cp.second})for(double& value:*array)
            if(!(in>>value))throw std::invalid_argument("checkpoint values");
        std::string extra;if(in>>extra)throw std::invalid_argument("checkpoint trailing data");
        model.restore(cp);
        // Reconstruct the deterministic minibatch stream from the step count.
        for(std::uint64_t j=0;j<cp.steps*8;++j)(void)random.below(split.train.size());
    }
    if(model.steps()+additional>10000)throw std::length_error("checkpoint lifetime");
    std::vector<Model::Example> batch;
    for(unsigned step=0;step<additional;++step){
        batch.clear();for(unsigned j=0;j<8;++j)batch.push_back(split.train[random.below(split.train.size())]);
        train_step(model,g,expr,batch);
    }
    const auto cp=model.checkpoint();std::ostringstream out;out.imbue(std::locale::classic());out<<std::setprecision(17);
    out<<"awaken-champion-v1 "<<state.history.size()<<' '<<cp.parameters.size()<<'\n'<<genome_identity(g)<<'\n';
    out<<cp.steps<<' '<<cp.beta1<<' '<<cp.beta2<<'\n';
    for(const auto* array:{&cp.parameters,&cp.first,&cp.second})for(double value:*array)out<<value<<'\n';
    save_bytes(output,out.str());
    std::printf("Champion checkpoint: %zu parameters, %llu steps\n",cp.parameters.size(),static_cast<unsigned long long>(cp.steps));
}
// Transfer only the optimizer, not transformer weights or topology.
// Independent dense classifiers, equal data/batch/initialization budgets.
struct DenseData {skell::math::Numbers values;std::vector<std::size_t> labels;};
DenseData dense_data(unsigned task,bool holdout){
    DenseData out;
    const int count=holdout?20:15;
    for(int i=0;i<count;++i)for(int j=0;j<count;++j){
        const double a=-1.+2.*(static_cast<double>(i)+(holdout?.37:.5))/count;
        const double b=-1.+2.*(static_cast<double>(j)+(holdout?.73:.5))/count;
        out.values.push_back(a);out.values.push_back(b);
        // Ring boundary and nonlinear interaction, unrelated to token retrieval.
        // Frozen transfer families: parallel bands and a V-shaped boundary.
        const bool label=task==0?a*a+b*b>.5:task==1?a*b+.2*a-.1*b>0.:
                         task==2?std::abs(a+.45*b)<.4:b>std::abs(a)-.6;
        out.labels.push_back(label?1u:0u);
    }
    return out;
}
struct TransferScore {double loss=0.,ms=0.;std::size_t correct=0,total=0,parameters=0;bool failed=false;};
struct Schedule {
    double peak=0.,floor=0.;
    unsigned shape=0;
    double rate(unsigned step,unsigned steps) const{
        const double t=double(step)/double(steps-1);
        if(shape==1)return floor+(peak-floor)*(.5+.5*std::cos(t*3.141592653589793));
        if(shape==2)return t<.6?peak:floor;
        if(shape==3)return t<.1?floor+(peak-floor)*t*10.:floor+(peak-floor)*(1.-t)/.9;
        return peak;
    }
};
TransferScore transfer(const Genome& g,unsigned task,std::uint64_t seed,unsigned steps,Schedule schedule={}){
    using skell::math::DenseNetwork;
    const auto training=dense_data(task,false),test=dense_data(task,true);
    DenseNetwork model({2,24,12,2},seed);
    const auto expr=optimizer_expression(g);
    Random rng{seed^0x91936e2a8f2b1771ULL};
    skell::math::Numbers values(64);std::vector<std::size_t> labels(32);
    const auto start=std::chrono::steady_clock::now();
    TransferScore score;score.parameters=model.parameters().size();score.total=test.labels.size();
    try{
        for(unsigned step=0;step<steps;++step){
            for(std::size_t i=0;i<labels.size();++i){
                const auto at=rng.below(training.labels.size());
                values[2*i]=training.values[2*at];values[2*i+1]=training.values[2*at+1];labels[i]=training.labels[at];
            }
            const auto decay=decay_at(g,expr,model.steps());
            model.train_with(values,labels,schedule.peak?schedule.rate(step,steps):learning_rate(g.rate),[&](double weight,double m,double v,double p,double q,double rate){
                return expr?expr->update(weight,m,v,p,q,rate):kernel(g.rule)(weight,m,v,p,q,rate);
            },decay[0],decay[1],decay[2],decay[3]);
        }
        score.ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        score.loss=model.loss(test.values,test.labels);
        for(std::size_t i=0;i<score.total;++i)
            if(model.predict({test.values[2*i],test.values[2*i+1]})==test.labels[i])++score.correct;
        if(!std::isfinite(score.loss)||score.loss<0.)throw std::domain_error("transfer loss");
    }catch(const std::domain_error&){score.failed=true;}
    return score;
}
void transfer_audit(const State& state,const char* output){
    if(state.history.empty())throw std::invalid_argument("transfer lineage");
    const auto& champion=state.history.back().champion;
    std::ostringstream out;out.imbue(std::locale::classic());out<<std::setprecision(17);
    out<<"awaken-transfer-v1 "<<state.history.size()<<'\n'<<genome_identity(champion)<<'\n';
    out<<"task seed optimizer rate steps parameters correct total loss elapsed_ms failed\n";
    for(unsigned task=0;task<2;++task)for(std::uint64_t seed:{17u,43u,97u}){
        for(unsigned variant=0;variant<4;++variant){
            Genome candidate;
            if(variant==3)candidate=champion;else candidate.rate=variant;
            const auto score=transfer(candidate,task,seed,600);
            out<<task<<' '<<seed<<' '<<(variant==3?"champion":"adam")<<' '<<candidate.rate<<' '
               <<600<<' '<<score.parameters<<' '<<score.correct<<' '<<score.total<<' '<<score.loss<<' '
               <<score.ms<<' '<<score.failed<<'\n';
            if(variant<3&&score.failed)throw std::domain_error("Adam transfer baseline failure");
        }
    }
    save_bytes(output,out.str());
    std::puts("PASS: recorded 24 fixed-budget optimizer transfer trials; no automatic promotion");
}
// Freeze the selector before transfer. Two evaluations per development task,
 // common initialization and batch stream. No qualification labels enter search.
void schedule_audit(const char* output){
    std::ostringstream out;
    out.imbue(std::locale::classic());out<<std::setprecision(17);
    out<<"phase,task,seed,id,shape,peak,floor,steps,parameters,correct,total,loss,ms,failed\n";
    constexpr unsigned steps=240;
    std::vector<Schedule> candidates;
    for(double rate:{.003,.006,.012,.024})candidates.push_back({rate,rate,0});
    const auto run=[&](unsigned id,unsigned task,unsigned seed,bool test){
        auto c=candidates.at(id);
        const auto result=transfer(Genome{},task,seed,steps,c);
        out<<(test?"transfer":"selection")<<','<<task<<','<<seed<<','<<id<<','<<c.shape<<','
           <<c.peak<<','<<c.floor<<','<<steps<<','<<result.parameters<<','<<result.correct<<','
           <<result.total<<','<<result.loss<<','<<result.ms<<','<<result.failed<<'\n';
        return result.failed?1e6:result.loss;
    };
    const auto select=[&](unsigned first,unsigned end){
        double best=1e6;unsigned winner=first;
        for(unsigned id=first;id<end;++id){
            double loss=0.;
            for(unsigned task:{0u,1u})for(unsigned seed:{37u,71u})loss+=run(id,task,seed,false);
            if(loss<best){winner=id;best=loss;}
        }
        if(best>=1e6)throw std::domain_error("no viable schedules");
        return winner;
    };
    const auto fixed=select(0,4);
    const double peak=candidates[fixed].peak;
    // Synthesize competing learning-rate programs from the previous winner.
    // Mutate both the decay operator and the early exploration budget.
    for(double scale:{1.,1.5})for(unsigned shape:{1u,2u,3u})
        candidates.push_back({peak*scale,peak*.08,shape});
    const auto child=select(4,10);
    const auto parent=candidates[child];
    for(double factor:{.5,2.})candidates.push_back({parent.peak,parent.floor*factor,parent.shape});
    // Evaluate the incumbent and two descendants on identical development splits.
    const auto mutant=select(10,12);
    double delta=0.;
    for(unsigned task:{0u,1u})for(unsigned seed:{113u,137u})
        delta+=run(mutant,task,seed,false)-run(child,task,seed,false);
    const auto selected=delta<0.?mutant:child;
    // Also challenge with the conventional cosine schedule at the best fixed rate.
    for(unsigned task:{2u,3u})for(unsigned seed:{211u,223u,227u,229u}){
        std::vector<unsigned> ids{fixed,4};
        if(selected!=4)ids.push_back(selected);
        if(seed%4==1)std::reverse(ids.begin(),ids.end());
        for(auto id:ids)run(id,task,seed,true);
    }
    save_bytes(output,out.str());
    std::printf("Awaken schedule lineage: fixed %u, child %u, challenger %u, selected %u; no default change\n",
                fixed,child,mutant,selected);
}
unsigned parse_steps(const std::string& s){
    if(s.empty()||s.size()>4||s.find_first_not_of("0123456789")!=std::string::npos)throw std::invalid_argument("step count");
    return static_cast<unsigned>(std::stoul(s));
}
int schedule_test(){
    // Compare alternative tensor execution orders on the exact same
    // parameters. No floating-point reassociation, no hidden auto switch.
    Model a(10,3,16,4,32,43,adam,true,2,Order::dot),b(10,3,16,4,32,43,adam,true,2,Order::packed);
    const std::vector<Model::Example> batch={{{1,3,8},{10,10,1}},{{2,5,9},{10,10,5}}};
    if(a.differentiate(batch)!=b.differentiate(batch)||a.gradient()!=b.gradient())return 1;
    const auto cp=a.checkpoint();const auto grad=a.gradient();double error=0.;
    for(auto at:a.parameter_groups()){
        auto test=cp;test.parameters[at]+=1e-5;a.restore(test);const auto hi=a.loss(batch);
        test.parameters[at]-=2e-5;a.restore(test);const auto lo=a.loss(batch);
        error=std::max(error,std::abs((hi-lo)/2e-5-grad[at]));
    }
    a.restore(cp);if(error>3e-7)return 2;
    for(unsigned i=0;i<20;++i){a.train(batch,.006);b.train(batch,.006);}
    if(a.parameters()!=b.parameters()||a.blocks()!=2||a.logits({1,2,8},0)!=a.logits({1,6,9},0))return 3;
    const auto bench=[&](Model& m){
        const auto start=std::chrono::steady_clock::now();
        for(unsigned j=0;j<120;++j)m.differentiate(batch);
        return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    };
    std::array<double,5> direct{},packed{};
    for(std::size_t j=0;j<direct.size();++j){
        if(j%2){packed[j]=bench(b);direct[j]=bench(a);}else{direct[j]=bench(a);packed[j]=bench(b);}
    }
    std::sort(direct.begin(),direct.end());std::sort(packed.begin(),packed.end());
    std::printf("Stacked decoder: %zu parameters, %zu tensor nodes, gradient error %.3g, dot %.6f ms packed %.6f ms, bitwise schedule parity\n",
        a.parameters().size(),a.graph_nodes(),error,direct[2],packed[2]);
    return 0;
}
}
int main(int argc,char** argv){
    try{
        if(argc==2&&std::string(argv[1])=="--failure-replay"){
            // Inject failed evaluations, then round-trip the actual archive
            // format. A previously tied alternative must now outrank them.
            Record r;r.generation=1;r.trials=2;r.explored=5;
            r.reference=r.reference2=r.qualified=r.qualified2={20,32,count_parameters(r.parent),.5};
            r.evidence.push_back({r.parent,r.reference,100,false});
            for(unsigned i=1;i<5;++i){
                Genome g;g.decay=i;
                r.evidence.push_back({g,{},100,true});
            }
            State fixture;fixture.history.push_back(r);
            std::ostringstream bytes;write(bytes,fixture);
            std::istringstream input(bytes.str());const auto restored=read(input);
            const auto policy=history_policy(restored);
            const auto strategy=meta_strategy(restored);
            Genome unseen;unseen.decay=5;
            for(std::size_t i=1;i<r.evidence.size();++i){
                const auto& failed=r.evidence[i].genome;
                if(experience(restored,failed).failures!=1||
                   strategy.rank(proposal({},failed,policy))!=strategy.rank(proposal({},unseen,policy))||
                   !(strategy.rank(proposal(restored,failed,policy))<strategy.rank(proposal(restored,unseen,policy))))return 17;
            }
            if(mutations(r.parent,2,fixture)!=mutations(r.parent,2,restored))return 18;
            std::puts("PASS: archived failures lower proposal ranks and preserve generation replay");
            return 0;
        }
        if(argc==3&&std::string(argv[1])=="--schedule-audit"){
            schedule_audit(argv[2]);return 0;
        }
        if(argc==4&&std::string(argv[1])=="--transfer-audit"){
            transfer_audit(load(argv[2]),argv[3]);return 0;
        }
        if(argc==5&&std::string(argv[1])=="--checkpoint"){
            champion_checkpoint(load(argv[2]),nullptr,argv[3],parse_steps(argv[4]));return 0;
        }
        if(argc==6&&std::string(argv[1])=="--resume-checkpoint"){
            champion_checkpoint(load(argv[2]),argv[3],argv[4],parse_steps(argv[5]));return 0;
        }
        if(argc==4&&std::string(argv[1])=="--emit-expression"){
            save_bytes(argv[3],exported_expression(load(argv[2])).source());return 0;
        }
#ifdef SKELL_COMPILED_EXPRESSION
        if(argc==3&&std::string(argv[1])=="--verify-expression"){
            const auto expression=exported_expression(load(argv[2]));
            for(double m:{-.3,0.,.3})for(double v:{0.,1e-9,.01,1.})
            for(double p:{0.,.9,.99})for(double q:{0.,.9,.999}){
                const auto a=expression.update(.25,m,v,p,q,.006),b=sk_discoverweight(.25,m,v,p,q,.006);
                if(!std::isfinite(b)||std::abs(a-b)>1e-12*(1.+std::abs(a)))return 9;
            }
            Model a(10,3,8,2,16,43,adam,true),b(10,3,8,2,16,43,sk_discoverweight,true);
            const std::vector<Model::Example> batch={{{1,3,8},{10,10,1}},{{2,5,9},{10,10,5}}};
            for(unsigned i=0;i<20;++i){
                a.train_with(batch,.006,[&](double weight,double m,double v,double p,double q,double rate){
                    return expression.update(weight,m,v,p,q,rate);},.9,.1,.999,.001);
                b.train(batch,.006);
            }
            for(std::size_t i=0;i<a.parameters().size();++i)
                if(std::abs(a.parameters()[i]-b.parameters()[i])>1e-10)return 10;
            std::puts("PASS: generated SkellLang expression callback numerical and training parity");return 0;
        }
#endif
        if(argc>3)return 2;
        State state;
        if(argc==3)state=load(argv[1]);
        if(schedule_test()||!skell::awaken::qualify_kernels())return 3;
        for(unsigned generation=1;generation<=5;++generation)
            for(const auto& code:skell::awaken::expression_mutations("-",generation))
                if(!skell::awaken::qualify_expression(skell::awaken::Expression(code)))return 11;
        bool invalid=false;try{(void)skell::awaken::Expression("s++");}catch(const std::invalid_argument&){invalid=true;}
        if(!invalid)return 12;
        // Regression: high finite loss is evidence, not a malformed record.
        State high;Record historical;historical.generation=1;historical.reference={7,32,722,1607.48046};
        historical.qualified=historical.reference;historical.explored=5;high.history.push_back(historical);
        std::ostringstream high_bytes;write(high_bytes,high);std::istringstream high_input(high_bytes.str());
        if(read(high_input).history.front().qualified.loss!=historical.qualified.loss)return 13;
        // Check generated recurrences are convex for varied time and expression.
        Genome scheduled;scheduled.expression="sbr+i";
        const auto generated=optimizer_expression(scheduled);
        for(unsigned decay=4;decay<8;++decay){scheduled.decay=decay;for(std::uint64_t step:{0u,1u,50u,10000u}){
            const auto a=decay_at(scheduled,generated,step);
            if(!(a[0]>0.&&a[0]<1.&&a[2]>0.&&a[2]<1.&&a[0]+a[1]==1.&&a[2]+a[3]==1.))return 14;
        }}
        // Independent deterministic regression for the neural gate: a
        // feature-dependent reward should beat a constant on new points.
        std::vector<skell::awaken::Observation> policy_train,policy_test;
        for(unsigned i=0;i<64;++i){
            skell::awaken::Features x{};x[0]=static_cast<double>(i)/63.;
            ((i%4)==0?policy_test:policy_train).push_back({x,2.*x[0]-1.});
        }
        const auto learned=skell::awaken::qualify_policy(policy_train,policy_test);
        if(!learned.enabled||skell::awaken::qualify_policy({},policy_test).enabled)return 15;
        if(!replay_test())return 16;
        WorkerPool pool(4);
        state.history.push_back(evolve(state,pool));
        std::ostringstream out;write(out,state);
        std::istringstream in(out.str());const auto restored=read(in);
        std::ostringstream roundtrip;write(roundtrip,restored);
        if(roundtrip.str()!=out.str())return 4;
        if(argc>1)save(argv[argc-1],state);
        // Negative qualification / lineage tests.
        if(promote({20,32,100,.01},{21,32,200,.02})||
           promote({32,32,100,.20},{32,32,200,.01}))return 5;
        bool rejected=false;try{std::istringstream bad("awaken-evolution-v1 33");(void)read(bad);}
        catch(const std::invalid_argument&){rejected=true;}
        if(!rejected)return 6;
        // Historical v1 records retain Adam/default-rate identity on migration.
        std::istringstream old("awaken-evolution-v1 1\n1 8 2 16 1 8 2 16 1 20 32 722 0.5 20 32 722 0.5 5 0\n");
        const auto migrated=read(old);std::ostringstream migrated_bytes;write(migrated_bytes,migrated);
        std::istringstream migrated_input(migrated_bytes.str());
        if(read(migrated_input).history.front().champion.rule!=0)return 8;
        std::puts("PASS: stacked graph gradients, bitwise alternate schedule, bounded recursive expression and moment evolution, two task qualification and complete selection evidence");
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 7;}
}
