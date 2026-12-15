#pragma once
#include <algorithm>
#include <array>
#include <cstdio>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace polynomial_synthesis {
// Exact polynomial semantics for real inputs. The nine-node grammar has
// at most five leaves from {0,1,x,y}. By induction the coefficient one-norm
// is <= 2^5, so integer products and the bounded test lattice fit in int.
using Form=std::array<int,6>; // 1,x,y,x^2,xy,y^2
enum class Degree : unsigned {constant,linear,quadratic};
enum class Op {zero,one,x,y,add,sub,mul};
struct Node {
    Op op;
    std::size_t a,b;
    Form form;
    Degree degree;
};
inline Degree degree(const Form& p){
    if(p[3]||p[4]||p[5])return Degree::quadratic;
    return p[1]||p[2]?Degree::linear:Degree::constant;
}
inline Form combine(Op op,const Form& a,const Form& b){
    if(op==Op::mul){
        if(static_cast<unsigned>(degree(a))+static_cast<unsigned>(degree(b))>2)
            throw std::invalid_argument("degree budget");
        return {a[0]*b[0],a[1]*b[0]+a[0]*b[1],a[2]*b[0]+a[0]*b[2],
                a[3]*b[0]+a[1]*b[1]+a[0]*b[3],
                a[4]*b[0]+a[1]*b[2]+a[2]*b[1]+a[0]*b[4],
                a[5]*b[0]+a[2]*b[2]+a[0]*b[5]};
    }
    if(op!=Op::add&&op!=Op::sub)throw std::invalid_argument("polynomial operator");
    Form out{};
    for(std::size_t i=0;i<out.size();++i)out[i]=a[i]+(op==Op::add?b[i]:-b[i]);
    return out;
}
inline Form derivative(const Form& p,bool y){
    return y?Form{p[2],p[4],2*p[5],0,0,0}:Form{p[1],2*p[3],p[4],0,0,0};
}
inline int eval(const Form& p,int x,int y){
    return p[0]+x*(p[1]+x*p[3]+y*p[4])+y*(p[2]+y*p[5]);
}
struct Space {
    std::vector<Node> dag;
    std::size_t attempts=0;
    Space(){
        std::array<std::vector<std::size_t>,10> levels;
        std::set<Form> seen;
        const auto add=[&](Op op,const Form& p,unsigned cost,std::size_t a=0,std::size_t b=0){
            ++attempts;
            if(!seen.insert(p).second)return;
            levels[cost].push_back(dag.size());
            dag.push_back({op,a,b,p,degree(p)});
        };
        add(Op::zero,{},1);add(Op::one,{1},1);
        add(Op::x,{0,1},1);add(Op::y,{0,0,1},1);
        for(unsigned cost=3;cost<=9;cost+=2){
            for(unsigned left=1;left+1<cost;left+=2){
                for(auto a:levels[left])for(auto b:levels[cost-1-left]){
                    for(auto op:{Op::add,Op::sub,Op::mul}){
                        if(op!=Op::sub&&a>b)continue;
                        if(op==Op::mul&&static_cast<unsigned>(dag[a].degree)+static_cast<unsigned>(dag[b].degree)>2)continue;
                        add(op,combine(op,dag[a].form,dag[b].form),cost,a,b);
                    }
                }
            }
        }
    }
    // Evaluate the original operations without the coefficient normalizer.
    int replay(std::size_t index,int x,int y) const{
        const auto& n=dag.at(index);
        switch(n.op){
        case Op::zero:return 0;
        case Op::one:return 1;
        case Op::x:return x;
        case Op::y:return y;
        case Op::add:return replay(n.a,x,y)+replay(n.b,x,y);
        case Op::sub:return replay(n.a,x,y)-replay(n.b,x,y);
        case Op::mul:return replay(n.a,x,y)*replay(n.b,x,y);
        }
        throw std::logic_error("invalid polynomial node");
    }
    std::string rune(std::size_t index) const{
        const auto& n=dag.at(index);
        switch(n.op){
        case Op::zero:return "0";
        case Op::one:return "1";
        case Op::x:return "x";
        case Op::y:return "y";
        default:{
            std::string result="(";
            result+=rune(n.a);result+=n.op==Op::add?'+':n.op==Op::sub?'-':'*';
            result+=rune(n.b);result+=')';return result;
        }}
    }
};
struct Point {int x,y;};
// On the axes a quadratic with roots -1,0,1 vanishes identically.
// The only possible remaining term is c*x*y, fixed by the point (1,1).
constexpr std::array<Point,6> basis{{{0,0},{1,0},{-1,0},{0,1},{0,-1},{1,1}}};
struct Result {std::size_t index,remaining;unsigned probes,rejections;};
using Oracle=int(*)(int,int);
inline Result synthesize(const Space& s,Oracle oracle,unsigned budget){
    std::vector<std::size_t> live;
    for(std::size_t i=0;i<s.dag.size();++i)live.push_back(i);
    unsigned probes=0,rejections=0;
    for(const auto& q:basis){
        if(live.empty()||probes==budget)break;
        const auto hypothesis=live.front();
        const auto answer=oracle(q.x,q.y);++probes;
        const auto wrong=[&](std::size_t i){return s.replay(i,q.x,q.y)!=answer;};
        if(wrong(hypothesis))++rejections;
        live.erase(std::remove_if(live.begin(),live.end(),wrong),live.end());
    }
    return {live.empty()?0:live.front(),live.size(),probes,rejections};
}
inline bool qualify(const Space& s,Result r,Oracle oracle){
    if(r.remaining!=1||r.probes!=basis.size())return false;
    // Independent grid includes off-axis negatives not used by the search.
    for(int x=-6;x<=6;++x)for(int y=-6;y<=6;++y)
        if(s.replay(r.index,x,y)!=oracle(x,y))return false;
    return true;
}
inline std::string linear(const Form& p){
    if(degree(p)==Degree::quadratic)throw std::logic_error("unexpected derivative degree");
    std::string result=std::to_string(p[0]);
    if(p[1])result+="+("+std::to_string(p[1])+"*x)";
    if(p[2])result+="+("+std::to_string(p[2])+"*y)";
    return result;
}
inline std::string run(bool report){
    const Space s;
    for(std::size_t i=0;i<s.dag.size();++i)for(const auto& q:basis)
        if(s.replay(i,q.x,q.y)!=eval(s.dag[i].form,q.x,q.y))throw std::logic_error("normal form mismatch");
    const Oracle target=[](int x,int y){return x*x+x*y+y*y;};
    const auto r=synthesize(s,target,6);
    if(!qualify(s,r,target)||!r.rejections)throw std::logic_error("quadratic synthesis failed");
    if(qualify(s,synthesize(s,target,5),target))throw std::logic_error("partial certificate accepted");
    const Oracle alias=[](int x,int y){return x*x+x*y+y*y+x*(x-1)*(x+1);};
    const auto adversary=synthesize(s,alias,6);
    if(adversary.remaining!=1||adversary.index!=r.index||qualify(s,adversary,alias))
        throw std::logic_error("off-basis falsification failed");
    const auto& p=s.dag[r.index].form;
    const auto dx=derivative(p,false),dy=derivative(p,true);
    for(int x=-6;x<=6;++x)for(int y=-6;y<=6;++y){
        // Central differences are exact for polynomials of degree <= 2.
        if(2*eval(dx,x,y)!=target(x+1,y)-target(x-1,y)||
           2*eval(dy,x,y)!=target(x,y+1)-target(x,y-1))
            throw std::logic_error("symbolic derivative mismatch");
    }
    const auto expression=s.rune(r.index);
    if(report)std::printf("Quadratic synthesis: %zu forms / %zu attempts, %u probes, %u refutations, %s; 169 replay and 338 exact derivative checks\n",
                           s.dag.size(),s.attempts,r.probes,r.rejections,expression.c_str());
    std::string out="skelly rune 2\n";
    const auto recipe=[&](const std::string& name,const std::string& expr){
        out+="skell recipe "+name+" with x as number, y as number yields number\nskell return "+expr+"\nskell end\n";
    };
    recipe("poly",expression);recipe("dx",linear(dx));recipe("dy",linear(dy));
    return out+"reveal poly\nreveal dx\nreveal dy\nawaken\n";
}
}
