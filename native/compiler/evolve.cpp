// Awaken architecture evolution: bounded, reproducible, opt-in research.
// Each generation keeps an incumbent, trains mutations on a common budget,
// selects on validation, and re-trains for a fresh independent qualification.
// Persist evidence and architecture (not weights) using exclusive output.
#include "../runtime/transformer.h"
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
    bool operator==(const Genome& b) const{return std::tie(width,heads,hidden,blocks)==std::tie(b.width,b.heads,b.hidden,b.blocks);}
};
bool valid(const Genome& g){
    return g.width>=4&&g.width<=32&&g.heads&&g.heads<=8&&g.width%g.heads==0&&
        g.hidden>=8&&g.hidden<=64&&g.blocks>=1&&g.blocks<=3;
}
struct Score {
    std::size_t correct=0,total=0,parameters=0;
    double loss=0.;
};
struct Record {
    unsigned generation=0;
    Genome parent,champion;
    Score reference,qualified;
    unsigned explored=0;
    bool promoted=false;
};
struct State {std::vector<Record> history;};
std::size_t count_parameters(const Genome& g){
    return 10+23*g.width+g.blocks*(2*g.width+4*g.width*g.width+2*g.width*g.hidden);
}
double adam(double w,double m,double v,double p,double q,double lr){
    return w-lr*(m/(1.-p))/(std::sqrt(v/(1.-q))+1e-8);
}
struct Random {
    std::uint64_t seed;
    std::size_t below(std::size_t n){seed=seed*6364136223846793005ULL+1442695040888963407ULL;return static_cast<std::size_t>((seed>>32)%n);}
};
struct Split {std::vector<Model::Example> train,validation;};
Split dataset(std::uint64_t seed){
    // Whole ordered pairs are held out (both query labels). Fresh split
    // and initialization for the qualification stage. Synthetic only.
    Random rng{seed};
    std::array<std::size_t,64> pairs{};
    for(std::size_t i=0;i<pairs.size();++i)pairs[i]=i;
    for(std::size_t i=pairs.size();i>1;--i)std::swap(pairs[i-1],pairs[rng.below(i)]);
    Split result;
    for(std::size_t i=0;i<pairs.size();++i)for(std::size_t q=0;q<2;++q){
        const auto a=pairs[i]/8,b=pairs[i]%8;
        Model::Example ex{{a,b,8+q},{10,10,q?b:a}};
        (i<48?result.train:result.validation).push_back(std::move(ex));
    }
    return result;
}
Score evaluate(const Genome& g,const Split& split,std::uint64_t seed,unsigned steps,Order order=Order::dot){
    Model model(10,3,g.width,g.heads,g.hidden,seed,adam,true,g.blocks,order);
    Random rng{seed^0x91936e2a8f2b1771ULL};
    std::vector<Model::Example> batch;
    for(unsigned step=0;step<steps;++step){
        batch.clear();
        for(unsigned j=0;j<8;++j)batch.push_back(split.train[rng.below(split.train.size())]);
        model.train(batch,.006);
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
bool promote(const Score& a,const Score& b){
    if(a.total!=b.total||a.correct<b.correct||a.loss>b.loss+0.01)return false;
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
    if(out.size()>5)out.resize(5);
    return out;
}
Record evolve(const State& state,WorkerPool& workers){
    if(state.history.size()>=32)throw std::length_error("evolution history budget");
    const unsigned generation=static_cast<unsigned>(state.history.size()+1);
    const Genome parent=state.history.empty()?Genome{}:state.history.back().champion;
    const auto candidates=mutations(parent,generation);
    const auto selection=dataset(1009u+generation*7919u);
    std::vector<Score> scores(candidates.size());
    const auto n=std::min(workers.size(),candidates.size());
    workers.dispatch(n,[&](std::size_t id){
        for(std::size_t i=id;i<candidates.size();i+=n)scores[i]=evaluate(candidates[i],selection,43,300);
    });
    std::size_t best=0;
    for(std::size_t i=1;i<scores.size();++i)if(better(scores[i],scores[best]))best=i;
    // Qualification is not used to pick another winner if the chosen
    // contender fails. Re-evaluate the incumbent on the SAME fresh task.
    const auto independent=dataset(800011u+generation*104729u);
    Score reference=evaluate(parent,independent,101+generation,500);
    Score qualified=reference;bool accepted=false;
    if(best){
        const auto contender=evaluate(candidates[best],independent,101+generation,500);
        accepted=promote(contender,reference);
        if(accepted)qualified=contender;
    }
    std::printf("Evolution generation %u: %zu candidates, parent %zu params, selected %zu params, qualification parent %zu/%zu %.9g nats, champion %zu/%zu %.9g nats, promoted %s\n",
        generation,candidates.size(),scores[0].parameters,scores[best].parameters,
        reference.correct,reference.total,reference.loss,qualified.correct,qualified.total,qualified.loss,accepted?"yes":"no");
    return {generation,parent,accepted?candidates[best]:parent,reference,qualified,static_cast<unsigned>(candidates.size()),accepted};
}
void write_genome(std::ostream& out,const Genome& g){out<<g.width<<' '<<g.heads<<' '<<g.hidden<<' '<<g.blocks<<' ';}
void write_score(std::ostream& out,const Score& s){out<<s.correct<<' '<<s.total<<' '<<s.parameters<<' '<<s.loss<<' ';}
void write(std::ostream& out,const State& state){
    out.imbue(std::locale::classic());out<<std::setprecision(17)<<"awaken-evolution-v1 "<<state.history.size()<<'\n';
    for(const auto& r:state.history){
        out<<r.generation<<' ';write_genome(out,r.parent);write_genome(out,r.champion);
        write_score(out,r.reference);write_score(out,r.qualified);out<<r.explored<<' '<<r.promoted<<'\n';
    }
    if(!out)throw std::runtime_error("evolution state write");
}
State read(std::istream& in){
    in.imbue(std::locale::classic());std::string version;std::size_t count=0;
    if(!(in>>version>>count)||version!="awaken-evolution-v1"||count>32)throw std::invalid_argument("evolution state version");
    State state;Genome expected;
    const auto genome=[&](){Genome g;if(!(in>>g.width>>g.heads>>g.hidden>>g.blocks)||!valid(g))throw std::invalid_argument("evolution genome");return g;};
    const auto score=[&](const Genome& g){
        Score s;if(!(in>>s.correct>>s.total>>s.parameters>>s.loss)||s.total!=32||s.correct>s.total||
            s.parameters!=count_parameters(g)||!std::isfinite(s.loss)||s.loss<0.||s.loss>1000.)throw std::invalid_argument("evolution score");
        return s;
    };
    for(std::size_t i=0;i<count;++i){
        Record r;unsigned accepted=0;if(!(in>>r.generation)||r.generation!=i+1)throw std::invalid_argument("evolution generation");
        r.parent=genome();r.champion=genome();r.reference=score(r.parent);r.qualified=score(r.champion);
        if(!(in>>r.explored>>accepted)||r.explored<2||r.explored>5||accepted>1||!(r.parent==expected))
            throw std::invalid_argument("evolution lineage");
        r.promoted=accepted!=0;
        if(r.promoted){
            if(r.champion==r.parent||!promote(r.qualified,r.reference))throw std::invalid_argument("evolution promotion");
        }else if(!(r.champion==r.parent)||r.qualified.correct!=r.reference.correct||r.qualified.loss!=r.reference.loss)
            throw std::invalid_argument("evolution rejection");
        expected=r.champion;state.history.push_back(r);
    }
    std::string extra;if(in>>extra)throw std::invalid_argument("evolution trailing data");
    return state;
}
void save(const char* path,const State& state){
    std::ostringstream out;write(out,state);const auto bytes=out.str();std::FILE* f=nullptr;
#ifdef _MSC_VER
    if(fopen_s(&f,path,"wbx")!=0)f=nullptr;
#else
    f=std::fopen(path,"wbx");
#endif
    if(!f)throw std::runtime_error("cannot exclusively create evolution state");
    const auto written=std::fwrite(bytes.data(),1,bytes.size(),f);const auto closed=std::fclose(f);
    if(written!=bytes.size()||closed!=0)throw std::runtime_error("evolution state write");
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
        if(argc>3)return 2;
        State state;
        if(argc==3){
            std::ifstream f(argv[1],std::ios::binary);if(!f)throw std::runtime_error("evolution input missing");
            std::string bytes(16385,'\0');f.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));
            if(f.bad()||f.gcount()>16384)throw std::length_error("evolution file budget");
            bytes.resize(static_cast<std::size_t>(f.gcount()));std::istringstream input(bytes);state=read(input);
        }
        if(schedule_test())return 3;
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
        std::puts("PASS: stacked graph gradients, bitwise alternate schedule, bounded architecture evolution, independent promotion and persistent lineage");
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 7;}
}
