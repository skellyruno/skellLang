// Awaken architecture evolution: bounded, reproducible, opt-in research.
// Each generation keeps an incumbent, trains mutations on a common budget,
// selects on validation, and re-trains for a fresh independent qualification.
// Persist evidence and architecture (not weights) using exclusive output.
#include "../runtime/transformer.h"
#include "awaken_training.h"
#include "awaken_expression.h"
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
        g.hidden>=8&&g.hidden<=64&&g.blocks>=1&&g.blocks<=3&&g.rule<4&&g.rate<3&&g.decay<4&&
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
Score evaluate(const Genome& g,const Split& split,std::uint64_t seed,unsigned steps,Order order=Order::dot){
    Model model(10,3,g.width,g.heads,g.hidden,seed,kernel(g.rule),true,g.blocks,order);
    const std::optional<skell::awaken::Expression> expression=g.expression=="-"?std::nullopt:
        std::optional<skell::awaken::Expression>{std::in_place,g.expression};
    constexpr std::array<std::array<double,4>,4> decays{{{{.9,.1,.999,.001}},{{.8,.2,.99,.01}},{{.95,.05,.99,.01}},{{.9,.1,.95,.05}}}};
    const auto& decay=decays.at(g.decay);
    const auto update=[&](double weight,double m,double v,double p,double q,double rate){
        return expression?expression->update(weight,m,v,p,q,rate):kernel(g.rule)(weight,m,v,p,q,rate);
    };
    Random rng{seed^0x91936e2a8f2b1771ULL};
    std::vector<Model::Example> batch;
    for(unsigned step=0;step<steps;++step){
        batch.clear();
        for(unsigned j=0;j<8;++j)batch.push_back(split.train[rng.below(split.train.size())]);
        if(!expression&&g.decay==0)model.train(batch,learning_rate(g.rate));
        else model.train_with(batch,learning_rate(g.rate),update,decay[0],decay[1],decay[2],decay[3]);
    }
    Score out;out.parameters=model.parameters().size();out.total=split.validation.size();
    for(const auto& ex:split.validation){
        out.correct+=model.predict(ex.input)==ex.target.back()?1u:0u;
        out.loss+=model.loss({ex});
    }
    out.loss/=static_cast<double>(out.total);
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
std::vector<Genome> mutations(Genome g,unsigned generation){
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
    candidate=g;candidate.decay=(g.decay+1+generation%3)%4;add(candidate);
    const auto expressions=skell::awaken::expression_mutations(g.expression,generation);
    for(std::size_t i=0;i<expressions.size()&&i<3;++i){
        candidate=g;candidate.rule=0;candidate.expression=expressions[i];
        if(i==2)candidate.decay=(g.decay+1)%4;
        add(candidate);
    }
    if(out.size()>1&&!expressions.empty()){
        candidate=out[1];candidate.rule=0;candidate.expression=expressions.front();add(candidate);
    }
    return out;
}
Record evolve(const State& state,WorkerPool& workers){
    if(state.history.size()>=32)throw std::length_error("evolution history budget");
    const unsigned generation=static_cast<unsigned>(state.history.size()+1);
    const Genome parent=state.history.empty()?Genome{}:state.history.back().champion;
    const auto candidates=mutations(parent,generation);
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
    out.imbue(std::locale::classic());out<<std::setprecision(17)<<"awaken-evolution-v3 "<<state.history.size()<<'\n';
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
    if(!(in>>version>>count)||(version!="awaken-evolution-v1"&&version!="awaken-evolution-v2"&&version!="awaken-evolution-v3")||count>32)throw std::invalid_argument("evolution state version");
    const bool legacy=version=="awaken-evolution-v1",extended=version=="awaken-evolution-v3";
    State state;Genome expected;
    const auto genome=[&](){Genome g;if(!(in>>g.width>>g.heads>>g.hidden>>g.blocks)||(!legacy&&!(in>>g.rule>>g.rate))||(extended&&!(in>>g.decay>>g.expression))||!valid(g))throw std::invalid_argument("evolution genome");
        if(g.expression!="-"&&!skell::awaken::qualify_expression(skell::awaken::Expression(g.expression)))throw std::invalid_argument("evolution expression");
        return g;};
    const auto score=[&](const Genome& g){
        Score s;if(!(in>>s.correct>>s.total>>s.parameters>>s.loss)||s.total!=32||s.correct>s.total||
            s.parameters!=count_parameters(g)||!std::isfinite(s.loss)||s.loss<0.||s.loss>1000.)throw std::invalid_argument("evolution score");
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
                    s.correct>s.total||!std::isfinite(s.loss)||s.loss<0.||s.loss>1000.)throw std::invalid_argument("qualification score");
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
                bool accepted=false;
                if(r.selected&&!r.qualification_failed){
                    const auto params=count_parameters(r.evidence[r.selected].genome);
                    if(r.attempted.parameters!=params||r.attempted2.parameters!=params)throw std::invalid_argument("qualification parameter count");
                    accepted=nonregression(r.attempted,r.reference)&&nonregression(r.attempted2,r.reference2)&&
                        (promote(r.attempted,r.reference)||promote(r.attempted2,r.reference2));
                }
                if(accepted!=r.promoted||(accepted&&(!(r.champion==r.evidence[r.selected].genome)||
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
