#include "polynomial_synthesis.h"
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
// Recover a typed postorder program from the canonical enumerator output.
// Its independent evaluator uses signed arithmetic and normalized remainders.
enum class Code { x,y,constant,plus,minus,times,maximum };
struct Node { Code code; unsigned value=0; std::size_t left=0,right=0; };
struct Program {
    std::vector<Node> nodes;
    std::size_t parse(const std::string& s,std::size_t& pos,unsigned depth){
        if(depth>7||pos>=s.size())throw std::invalid_argument("term depth");
        const char c=s[pos++];
        if(c=='('){
            const auto left=parse(s,pos,depth+1);
            const auto symbol=s.at(pos++);
            const auto right=parse(s,pos,depth+1);
            if(s.at(pos++)!=')')throw std::invalid_argument("term delimiter");
            Code code;
            switch(symbol){
            case '+':code=Code::plus;break;
            case '-':code=Code::minus;break;
            case '*':code=Code::times;break;
            case 'm':code=Code::maximum;break;
            default:throw std::invalid_argument("term operator");
            }
            nodes.push_back({code,0,left,right});
        }else if(c=='x'||c=='y')nodes.push_back({c=='x'?Code::x:Code::y});
        else if(c>='0'&&c<='2')nodes.push_back({Code::constant,static_cast<unsigned>(c-'0')});
        else throw std::invalid_argument("term atom");
        return nodes.size()-1;
    }
    explicit Program(const std::string& s){
        std::size_t pos=0;
        parse(s,pos,0);
        if(pos!=s.size()||nodes.size()>7)throw std::invalid_argument("term shape");
    }
    unsigned evaluate(unsigned x,unsigned y) const{
        std::array<int,7> stack{};
        std::size_t count=0;
        for(const auto& node:nodes){
            const auto a=stack[node.left],b=stack[node.right];
            int v=0;
            switch(node.code){
            case Code::x:v=static_cast<int>(x);break;
            case Code::y:v=static_cast<int>(y);break;
            case Code::constant:v=static_cast<int>(node.value);break;
            case Code::plus:v=a+b;break;
            case Code::minus:v=a-b;break;
            case Code::times:v=a*b;break;
            case Code::maximum:v=a<b?b:a;break;
            }
            stack[count++]=(v%5+5)%5;
        }
        return static_cast<unsigned>(stack[count-1]);
    }
    std::string rune() const{
        std::vector<std::string> stack;
        for(const auto& node:nodes){
            if(node.code==Code::x)stack.emplace_back("x");
            else if(node.code==Code::y)stack.emplace_back("y");
            else if(node.code==Code::constant)stack.push_back(std::to_string(node.value));
            else{
                const std::string name=node.code==Code::plus?"ffplus":node.code==Code::minus?"ffminus":
                    node.code==Code::times?"fftimes":"ffmax";
                stack.push_back(name+"("+stack[node.left]+","+stack[node.right]+")");
            }
        }
        return stack.back();
    }
};
// A second search space: specialize an independently verified law's
// first argument with another verified law, retaining y as a parameter.
// Deduplicate the composed signatures before querying any target labels.
struct Composition {std::size_t inner,outer; Signature values;};
std::vector<Composition> compose(const std::vector<Program>& library){
    std::unordered_set<Signature,Hash> seen;
    std::vector<Composition> result;
    for(std::size_t i=0;i<library.size();++i)for(std::size_t j=0;j<library.size();++j){
        Signature values{};
        for(unsigned x=0;x<modulus;++x)for(unsigned y=0;y<modulus;++y)
            values[x*modulus+y]=static_cast<unsigned char>(library[j].evaluate(library[i].evaluate(x,y),y));
        if(seen.insert(values).second)result.push_back({i,j,values});
    }
    return result;
}
struct Refinement {std::size_t index;unsigned rejected,probes;};
Refinement refine(const std::vector<Composition>& candidates,const Oracle& oracle){
    std::array<bool,domain> known{};
    Signature answers{};
    unsigned probes=0,rejected=0;
    for(std::size_t i=0;i<candidates.size();++i){
        const auto& values=candidates[i].values;
        bool matches=true;
        for(unsigned p=0;p<domain;++p)if(known[p]&&values[p]!=answers[p]){matches=false;break;}
        if(!matches)continue;
        for(unsigned p=0;p<domain;++p){
            if(known[p])continue;
            const auto answer=oracle(p/modulus,p%modulus);
            if(answer>=modulus)throw std::invalid_argument("composition oracle range");
            answers[p]=static_cast<unsigned char>(answer);known[p]=true;++probes;
            if(answer!=values[p]){matches=false;++rejected;break;}
        }
        if(matches)return {i,rejected,probes};
    }
    return {candidates.size(),rejected,probes};
}
std::string qualify(const Grammar& grammar,const std::vector<Oracle>& laws,Policy policy,bool emit){
    for(const auto& t:grammar.terms){
        const Program checked(t.source);
        for(unsigned p=0;p<domain;++p)if(checked.evaluate(p/modulus,p%modulus)!=t.values[p])
            throw std::logic_error("term replay mismatch");
    }
    std::string source=R"SK(skelly rune 2
skell recipe ffplus with a as number, b as number yields number
skell let z = a+b
skell return when z >= 5 then z-5 otherwise z
skell end
skell recipe ffminus with a as number, b as number yields number
skell return when a < b then a+5-b otherwise a-b
skell end
skell recipe fftimes with a as number, b as number yields number
skell let z = a*b
skell let t = when z >= 10 then z-10 otherwise z
skell return when t >= 5 then t-5 otherwise t
skell end
skell recipe ffmax with a as number, b as number yields number
skell return when a > b then a otherwise b
skell end
)SK";
    std::string exports;
    const auto bind=[&](const std::string& name,const std::string& expr){
        source+="skell recipe "+name+" with x as number, y as number yields number\n";
        source+="skell let first as u32 = x\nskell let second as u32 = y\n";
        source+="skell if first > 4 or second > 4\nskell exit -1\nskell endif\n";
        source+="skell return "+expr+"\nskell end\n";
        exports+="reveal "+name+"\n";
    };
    std::vector<Program> library;
    for(const auto& law:laws){
        const auto r=discover(grammar,law,policy,domain);
        if(!falsify(grammar,r,law))throw std::logic_error("unqualified library law");
        library.emplace_back(grammar.terms[r.index].source);
        bind("law"+std::to_string(library.size()-1),library.back().rune());
    }
    const auto candidates=compose(library);
    const Oracle goal=[](unsigned x,unsigned y){
        const auto a=(x+2)*(y+1);
        return (a*a+y*y)%5;
    };
    for(const auto& term:grammar.terms){
        bool same=true;
        for(unsigned p=0;p<domain;++p)if(term.values[p]!=goal(p/modulus,p%modulus)){same=false;break;}
        if(same)throw std::logic_error("transfer already expressible");
    }
    const auto r=refine(candidates,goal);
    if(r.index>=candidates.size()||!r.rejected||r.probes!=domain)throw std::logic_error("transfer refinement");
    const auto& chosen=candidates[r.index];
    const Oracle corrupt=[&](unsigned x,unsigned y){return (goal(x,y)+(x==4&&y==4?1u:0u))%5;};
    if(refine(candidates,corrupt).index!=candidates.size())throw std::logic_error("corrupted target admitted");
    const auto inner="law"+std::to_string(chosen.inner),outer="law"+std::to_string(chosen.outer);
    bind("transfer",outer+"("+inner+"(x,y),y)");
    if(!emit)std::printf("Typed replay %zu cases; transfer %s(%s(x,y),y), %zu distinct candidates, %u counterexamples, %u unique probes\n",
        grammar.terms.size()*domain,outer.c_str(),inner.c_str(),candidates.size(),r.rejected,r.probes);
    return source+exports+"awaken\n";
}
void run(bool emit){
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
    const auto source=qualify(g,heldout,selected,emit);
    if(emit){std::fputs(source.c_str(),stdout);return;}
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
int main(int argc,char** argv){
    try{
        if(argc==2&&std::string(argv[1])=="--emit-polynomial"){
            const auto source=polynomial_synthesis::run(false);
            return std::fputs(source.c_str(),stdout)<0?1:0;
        }
        const bool emit=argc==2&&std::string(argv[1])=="--emit-rune";
        if(argc!=1&&!emit)return 2;
        if(!emit)(void)polynomial_synthesis::run(true);
        run(emit);return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
