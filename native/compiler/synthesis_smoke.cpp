#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <functional>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>
#include <utility>
namespace {
constexpr unsigned modulus=5, domain=modulus*modulus;
using Signature=std::array<unsigned char,domain>;
struct Term {Signature values{};std::string source;};
struct Hash {
    std::size_t operator()(const Signature& s) const noexcept {
        std::size_t h=0;for(auto x:s)h=h*131u+x+1u;return h;
    }
};
unsigned op(char token,unsigned a,unsigned b){
    switch(token){case '+':return (a+b)%modulus;case '-':return (a+modulus-b)%modulus;
        case '*':return a*b%modulus;case 'm':return std::max(a,b);default:throw std::logic_error("operator");}
}
struct Grammar {
    std::array<std::vector<Term>,8> levels;
    std::vector<Term> terms;
    std::size_t attempts=0;bool truncated=false;
    Grammar(){
        std::unordered_set<Signature,Hash> seen;
        const auto add=[&](Term t,unsigned size){
            if(seen.insert(t.values).second){levels[size].push_back(t);terms.push_back(std::move(t));}
        };
        for(char atom:std::string("xy012")){
            Term t;t.source=atom;
            for(unsigned i=0;i<domain;++i)t.values[i]=static_cast<unsigned char>(atom=='x'?i/modulus:atom=='y'?i%modulus:atom-'0');
            add(std::move(t),1);
        }
        for(unsigned size:{3u,5u,7u})for(unsigned left=1;left+1<size;left+=2){
            const auto right=size-left-1;
            for(const auto& a:levels[left])for(const auto& b:levels[right])for(char token:std::string("+-*m")){
                if(++attempts>2000000||terms.size()>=100000){truncated=true;return;}
                Term t;
                for(unsigned i=0;i<domain;++i)t.values[i]=static_cast<unsigned char>(op(token,a.values[i],b.values[i]));
                if(seen.find(t.values)==seen.end()){
                    t.source="("+a.source+token+b.source+")";add(std::move(t),size);
                }
            }
        }
    }
};
using Oracle=std::function<unsigned(unsigned,unsigned)>;
enum class Policy {fixed,disagreement};
struct Result {std::size_t index=0,remaining=0;unsigned queries=0;};
Result discover(const Grammar& grammar,const Oracle& oracle,Policy policy,unsigned budget){
    if(budget>domain)throw std::invalid_argument("query budget");
    std::vector<std::size_t> live(grammar.terms.size());
    for(std::size_t i=0;i<live.size();++i)live[i]=i;
    std::array<bool,domain> asked{};unsigned queries=0;
    while(live.size()>1&&queries<budget){
        unsigned point=domain;std::size_t best=0;
        for(unsigned i=0;i<domain;++i){
            if(asked[i])continue;
            if(policy==Policy::fixed){point=i;break;}
            std::array<std::size_t,modulus> counts{};
            for(auto at:live)++counts[grammar.terms[at].values[i]];
            // Number of disagreeing pairs; no target labels used to rank.
            std::size_t score=0;
            for(unsigned a=0;a<modulus;++a)for(unsigned b=a+1;b<modulus;++b)score+=counts[a]*counts[b];
            if(point==domain||score>best){best=score;point=i;}
        }
        if(point==domain)break;
        asked[point]=true;++queries;
        const auto answer=oracle(point/modulus,point%modulus);
        if(answer>=modulus)throw std::invalid_argument("oracle range");
        live.erase(std::remove_if(live.begin(),live.end(),[&](std::size_t at){return grammar.terms[at].values[point]!=answer;}),live.end());
    }
    return {live.empty()?0:live.front(),live.size(),queries};
}
bool falsify(const Grammar& g,const Result& r,const Oracle& oracle){
    if(r.remaining!=1)return false;
    for(unsigned i=0;i<domain;++i)if(g.terms[r.index].values[i]!=oracle(i/modulus,i%modulus))return false;
    return true;
}
struct Summary {unsigned solved=0,queries=0,false_unique=0;};
Summary audit(const Grammar& g,const std::vector<Oracle>& tasks,Policy policy,unsigned budget){
    Summary s;
    for(const auto& oracle:tasks){
        const auto r=discover(g,oracle,policy,budget);s.queries+=r.queries;
        if(falsify(g,r,oracle))++s.solved;else if(r.remaining==1)++s.false_unique;
    }
    return s;
}
void run(){
    const Grammar g;
    if(g.truncated)throw std::logic_error("grammar enumeration exceeded declared budget");
    const std::vector<Oracle> training={
        [](unsigned x,unsigned y){return (x+y)%5;},
        [](unsigned x,unsigned y){return x*y%5;},
        [](unsigned x,unsigned y){return (x+5-y)%5;},
        [](unsigned x,unsigned y){return std::max(x,y);},
        [](unsigned x,unsigned y){return (x*x+y)%5;},
        [](unsigned x,unsigned y){return (x+1)*(y+2)%5;}};
    const std::vector<Oracle> heldout={
        [](unsigned x,unsigned y){return (x*y+x)%5;},
        [](unsigned x,unsigned y){return (x+2)*(y+1)%5;},
        [](unsigned x,unsigned y){return std::max(x,(y+1)%5);},
        [](unsigned x,unsigned y){return (std::max(x,y)*x)%5;},
        [](unsigned x,unsigned y){return (x*x+y*y)%5;},
        [](unsigned x,unsigned y){return (x+5-y)*(x+y)%5;}};
    constexpr unsigned budget=16;
    const auto fixed=audit(g,training,Policy::fixed,budget),adaptive=audit(g,training,Policy::disagreement,budget);
    const auto selected=(adaptive.solved>fixed.solved||(adaptive.solved==fixed.solved&&adaptive.queries<fixed.queries))?Policy::disagreement:Policy::fixed;
    const auto f=audit(g,heldout,Policy::fixed,budget),a=audit(g,heldout,Policy::disagreement,budget);
    std::printf("Grammar: %zu unique behaviors, %zu combinations, complete up to 7 nodes\n",g.terms.size(),g.attempts);
    std::printf("Training: fixed %u/6 %u queries, adaptive %u/6 %u queries; selected %s\n",fixed.solved,fixed.queries,adaptive.solved,adaptive.queries,selected==Policy::fixed?"fixed":"disagreement");
    std::printf("Heldout: fixed %u/6 %u queries %u false unique, adaptive %u/6 %u queries %u false unique\n",f.solved,f.queries,f.false_unique,a.solved,a.queries,a.false_unique);
    // With a full query budget all in-grammar held-out laws must verify.
    if(audit(g,heldout,Policy::disagreement,domain).solved!=heldout.size())throw std::logic_error("in-grammar law lost");
    // Distinct behaviors can agree on sampled points. An independent
    // finite-domain oracle must reject a candidate with one corrupted cell.
    const auto known=discover(g,training.front(),Policy::disagreement,domain);
    if(!falsify(g,known,training.front()))throw std::logic_error("known law");
    const Oracle corrupt=[](unsigned x,unsigned y){return (x+y+(x==4&&y==4?1u:0u))%5;};
    if(falsify(g,known,corrupt))throw std::logic_error("falsification failed");
    if(discover(g,training.front(),Policy::fixed,0).remaining<=1)throw std::logic_error("ambiguous evidence accepted");
    const auto absent=discover(g,[](unsigned x,unsigned y){return x==y?1u:0u;},Policy::disagreement,domain);
    if(absent.remaining==1&&falsify(g,absent,[](unsigned x,unsigned y){return x==y?1u:0u;}))throw std::logic_error("expected out-of-grammar oracle");
    std::puts("PASS: finite-domain synthesis, independent falsification, ambiguity and out-of-grammar protection");
}
}
int main(){try{run();return 0;}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
