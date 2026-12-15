#pragma once
// Exact polynomial ring over Z/(2^width). The runtime representation is
// unchanged. Only total, side-effect-free expressions enter this pass.
#include "rune_ranges.h"
#include "exact_integer.h"
#include <optional>
#include <iterator>

namespace skell {
using Coefficient=math::BigUInt;
using Monomial=std::vector<std::size_t>;
using Polynomial=std::map<Monomial,Coefficient>;
struct SymbolicBudget {};
enum class SymbolicOp {literal,slot,add,mul};
struct SymbolicNode {
    SymbolicOp op=SymbolicOp::literal;
    std::size_t a=0,b=0;
    std::string literal;
};
struct SymbolicPlan {
    Kind kind=Kind::invalid;
    std::vector<SymbolicNode> nodes;
    std::size_t original=0, candidates=0;
    bool learned=false;
    explicit operator bool() const noexcept{return !nodes.empty();}
};
struct PolynomialRing {
    const Coefficient modulus;
    std::size_t remaining=8192;
    explicit PolynomialRing(Kind k):modulus(k==Kind::u64?"18446744073709551616":"340282366920938463463374607431768211456"){}
    void tick(){if(!remaining)throw SymbolicBudget{};--remaining;}
    Coefficient reduce(const Coefficient& x) const{return x<modulus?x:x%modulus;}
    Coefficient neg(const Coefficient& x) const{if(x.is_zero())return Coefficient{};return modulus-x;}
    void insert(Polynomial& p,const Monomial& key,const Coefficient& value){
        tick();
        if(key.size()>16)throw SymbolicBudget{};
        const auto v=reduce(value);
        if(v.is_zero())return;
        const auto it=p.find(key);
        if(it==p.end()){
            if(p.size()>=64)throw SymbolicBudget{};
            p.emplace(key,v);
        }else{
            const auto sum=reduce(it->second+v);
            if(sum.is_zero())p.erase(it);else it->second=sum;
        }
    }
    Polynomial sum(Polynomial a,const Polynomial& b,bool minus=false){
        for(const auto& term:b)insert(a,term.first,minus?neg(term.second):term.second);
        return a;
    }
    Polynomial multiply(const Polynomial& a,const Polynomial& b){
        Polynomial out;
        for(const auto& x:a)for(const auto& y:b){
            tick();
            Monomial key;
            std::merge(x.first.begin(),x.first.end(),y.first.begin(),y.first.end(),std::back_inserter(key));
            insert(out,key,x.second*y.second);
        }
        return out;
    }
};
// Only checked, literal packs may disappear: a runtime conversion, call,
// lookup, division, bit op or branch must never be cancelled as algebra.
inline std::optional<Coefficient> packed_constant(const Expression& e,int i){
    const auto& n=e.nodes.at(static_cast<std::size_t>(i));
    if(n.op!=ExprOp::word||n.argc!=2)return {};
    const auto name=token(e,n);
    if(name=="pack64"){
        std::uint64_t parts[2]{};
        for(int j=0;j<2;++j){
            const auto& child=e.nodes.at(static_cast<std::size_t>(n.args[j]));
            if(child.op!=ExprOp::literal)return {};
            const auto x=decimal(token(e,child));
            if(x<0||x>4294967295.||std::trunc(x)!=x)return {};
            parts[j]=static_cast<std::uint64_t>(x);
        }
        return Coefficient(std::to_string((parts[0]<<32)|parts[1]));
    }
    if(name=="pack128"){
        const auto hi=packed_constant(e,n.args[0]),lo=packed_constant(e,n.args[1]);
        if(hi&&lo)return *hi*Coefficient("18446744073709551616")+*lo;
    }
    return {};
}
inline Polynomial polynomial(PolynomialRing& ring,const Function& f,const Expression& e,int i,Kind kind,std::size_t& original){
    ring.tick();++original;
    const auto& n=e.nodes.at(static_cast<std::size_t>(i));
    if(e.types.kinds[i]!=kind)throw SymbolicBudget{};
    if(n.op==ExprOp::name){
        const auto slot=local_index(f,token(e,n));
        if(slot>=f.inputs.size()+f.locals.size())throw SymbolicBudget{};
        return {{Monomial{slot},Coefficient("1")}};
    }
    if(n.op==ExprOp::word){
        const auto value=packed_constant(e,i);
        if(!value)throw SymbolicBudget{};
        // Account for the pack tree as well as the original word node.
        const auto count=[&](const auto& self,int j)->std::size_t{
            const auto& child=e.nodes.at(static_cast<std::size_t>(j));
            std::size_t total=1;
            for(int k=0;k<child.argc;++k)total+=self(self,child.args[k]);
            return total;
        };
        original+=count(count,n.args[0])+count(count,n.args[1]);
        Polynomial out;ring.insert(out,{},*value);return out;
    }
    if(n.op==ExprOp::positive||n.op==ExprOp::neg){
        auto a=polynomial(ring,f,e,n.args[0],kind,original);
        if(n.op==ExprOp::neg)for(auto& term:a)term.second=ring.neg(term.second);
        return a;
    }
    if(n.op!=ExprOp::add&&n.op!=ExprOp::sub&&n.op!=ExprOp::mul)throw SymbolicBudget{};
    auto a=polynomial(ring,f,e,n.args[0],kind,original);
    const auto b=polynomial(ring,f,e,n.args[1],kind,original);
    if(n.op==ExprOp::mul)return ring.multiply(a,b);
    return ring.sum(std::move(a),b,n.op==ExprOp::sub);
}
inline std::size_t symbolic_node(SymbolicPlan& plan,SymbolicNode n){
    if(plan.nodes.size()>=128)throw SymbolicBudget{};
    plan.nodes.push_back(std::move(n));return plan.nodes.size()-1;
}
// Deterministic multivariate Horner factorization. Pick the variable
// occurring in the most terms, then factor one power. The cap bounds both
// search and resulting code. No promise of globally minimal arithmetic.
inline std::size_t factor(PolynomialRing& ring,const Polynomial& p,SymbolicPlan& plan,unsigned strategy=0,const Monomial* order=nullptr){
    ring.tick();
    if(p.empty())return symbolic_node(plan,{SymbolicOp::literal,0,0,"0"});
    std::map<std::size_t,std::size_t> counts;
    for(const auto& t:p){
        auto previous=static_cast<std::size_t>(-1);
        for(auto v:t.first)if(v!=previous){++counts[v];previous=v;}
    }
    if(counts.empty())return symbolic_node(plan,{SymbolicOp::literal,0,0,p.begin()->second.decimal()});
    std::size_t variable=counts.begin()->first,best=0;
    for(const auto& x:counts)if(x.second>best){variable=x.first;best=x.second;}
    if(strategy==1)variable=counts.begin()->first;
    if(strategy==2)variable=counts.rbegin()->first;
    if(strategy==3){
        std::map<std::size_t,std::size_t> powers;
        for(const auto& t:p)for(auto v:t.first)++powers[v];
        best=0;
        for(const auto& x:powers)if(x.second>best){variable=x.first;best=x.second;}
    }
    if(order)for(auto slot:*order)if(counts.count(slot)){variable=slot;break;}
    Polynomial with,without;
    for(const auto& t:p){
        auto key=t.first;
        const auto it=std::lower_bound(key.begin(),key.end(),variable);
        if(it!=key.end()&&*it==variable){key.erase(it);with.emplace(std::move(key),t.second);}
        else without.emplace(std::move(key),t.second);
    }
    const auto slot=symbolic_node(plan,{SymbolicOp::slot,variable,0,{}});
    std::size_t value=slot;
    if(!(with.size()==1&&with.begin()->first.empty()&&with.begin()->second==Coefficient("1"))){
        const auto rhs=factor(ring,with,plan,strategy,order);
        value=symbolic_node(plan,{SymbolicOp::mul,slot,rhs,{}});
    }
    if(!without.empty()){
        const auto rhs=factor(ring,without,plan,strategy,order);
        value=symbolic_node(plan,{SymbolicOp::add,value,rhs,{}});
    }
    return value;
}
// Validate each synthesized circuit by independently reconstructing its
// polynomial. Candidate cost is structural, not a fabricated timing.
inline bool verify_symbolic(const SymbolicPlan& plan,const Polynomial& expected){
    PolynomialRing ring(plan.kind);
    std::vector<Polynomial> values;
    for(const auto& n:plan.nodes){
        Polynomial p;
        switch(n.op){
        case SymbolicOp::literal:ring.insert(p,{},Coefficient(n.literal));break;
        case SymbolicOp::slot:ring.insert(p,{n.a},Coefficient("1"));break;
        case SymbolicOp::add:p=ring.sum(values.at(n.a),values.at(n.b));break;
        case SymbolicOp::mul:p=ring.multiply(values.at(n.a),values.at(n.b));break;
        }
        values.push_back(std::move(p));
    }
    return !values.empty()&&values.back()==expected;
}
inline std::pair<std::size_t,std::size_t> symbolic_cost(const SymbolicPlan& plan){
    std::size_t mul=0;
    for(const auto& n:plan.nodes)if(n.op==SymbolicOp::mul)++mul;
    return {plan.nodes.size(),mul};
}
inline std::vector<Monomial> factor_orders(const Polynomial& p){
    Monomial variables;
    for(const auto& t:p)for(auto v:t.first)variables.push_back(v);
    std::sort(variables.begin(),variables.end());
    variables.erase(std::unique(variables.begin(),variables.end()),variables.end());
    if(variables.size()<2||variables.size()>4)return {};
    std::vector<Monomial> orders;
    do{orders.push_back(variables);}while(std::next_permutation(variables.begin(),variables.end()));
    return orders;
}
inline std::array<double,AwakenProfile::features> order_features(const Polynomial& p,const Monomial& order){
    std::array<double,AwakenProfile::features> x{};x[0]=1.;
    const double denom=static_cast<double>(std::max<std::size_t>(p.size(),1));
    for(std::size_t i=0;i<order.size();++i){
        double present=0.,powers=0.,pure=0.,previous=0.,following=0.,square=0.;
        for(const auto& t:p){
            const auto count=std::count(t.first.begin(),t.first.end(),order[i]);
            if(!count)continue;
            present+=1.;powers+=static_cast<double>(count);
            if(static_cast<std::size_t>(count)==t.first.size())pure+=1.;
            if(count>1)square+=1.;
            for(std::size_t j=0;j<order.size();++j)if(j!=i&&std::binary_search(t.first.begin(),t.first.end(),order[j])){
                if(j<i)previous+=1.;else following+=1.;
            }
        }
        const auto k=1+6*i;
        x[k]=present/denom;x[k+1]=powers/(16.*denom);x[k+2]=pure/denom;
        x[k+3]=previous/(3.*denom);x[k+4]=following/(3.*denom);x[k+5]=square/denom;
    }
    return x;
}
inline SymbolicPlan ordered_candidate(Kind kind,const Polynomial& p,std::size_t original,const Monomial& order){
    try{
        PolynomialRing ring(kind);SymbolicPlan plan;plan.kind=kind;plan.original=original;
        (void)factor(ring,p,plan,0,&order);
        if(verify_symbolic(plan,p))return plan;
    }catch(const SymbolicBudget&){}
    return {};
}
// Discover a Cartesian product of two polynomials over disjoint sets
// of variables. A unit coefficient gives an exact pivot in the modular
// ring; never divide by an arbitrary nonunit. Full reconstruction is
// required, including every cross term and its coefficient.
inline std::vector<SymbolicPlan> separable_candidates(Kind kind,const Polynomial& p,std::size_t original){
    std::vector<SymbolicPlan> out;
    Monomial vars;
    for(const auto& t:p)for(auto v:t.first)vars.push_back(v);
    std::sort(vars.begin(),vars.end());vars.erase(std::unique(vars.begin(),vars.end()),vars.end());
    if(vars.size()<2||vars.size()>4||p.size()<4)return out;
    for(unsigned mask=1;mask<(1u<<vars.size())-1;++mask){
        if(!(mask&1u))continue; // complementary partition is redundant
        try{
            using Pair=std::pair<Monomial,Monomial>;
            std::map<Pair,Coefficient> grid;std::set<Monomial> left,right;
            std::optional<Pair> pivot;
            for(const auto& t:p){
                Pair pair;
                for(auto v:t.first){
                    const auto at=static_cast<unsigned>(std::lower_bound(vars.begin(),vars.end(),v)-vars.begin());
                    ((mask&(1u<<at))?pair.first:pair.second).push_back(v);
                }
                grid.emplace(pair,t.second);left.insert(pair.first);right.insert(pair.second);
                if(t.second==Coefficient("1"))pivot=pair;
            }
            if(!pivot||left.size()<2||right.size()<2||left.size()*right.size()!=p.size())continue;
            Polynomial a,b;
            for(const auto& x:left)a.emplace(x,grid.at({x,pivot->second}));
            for(const auto& y:right)b.emplace(y,grid.at({pivot->first,y}));
            PolynomialRing ring(kind);
            if(ring.multiply(a,b)!=p)continue;
            SymbolicPlan candidate;candidate.kind=kind;candidate.original=original;
            const auto x=factor(ring,a,candidate),y=factor(ring,b,candidate);
            (void)symbolic_node(candidate,{SymbolicOp::mul,x,y,{}});
            if(verify_symbolic(candidate,p))out.push_back(std::move(candidate));
        }catch(const SymbolicBudget&){}
    }
    return out;
}
inline SymbolicPlan search_symbolic(Kind kind,const Polynomial& p,std::size_t original,const AwakenProfile* profile=nullptr){
    SymbolicPlan best;std::size_t examined=0;
    const unsigned strategies=p.size()>1?4u:1u;
    for(unsigned i=0;i<strategies;++i){
        try{
            PolynomialRing ring(kind);
            SymbolicPlan candidate;candidate.kind=kind;candidate.original=original;
            (void)factor(ring,p,candidate,i);
            if(!verify_symbolic(candidate,p))continue;
            ++examined;
            if(!best||symbolic_cost(candidate)<symbolic_cost(best))best=std::move(candidate);
        }catch(const SymbolicBudget&){}
    }
    for(auto& candidate:separable_candidates(kind,p,original)){
        ++examined;if(!best||symbolic_cost(candidate)<symbolic_cost(best))best=std::move(candidate);
    }
    if(profile){
        auto orders=factor_orders(p);
        std::vector<std::pair<double,Monomial>> ranked;
        for(const auto& order:orders)ranked.emplace_back(profile->score(order_features(p,order)),order);
        std::stable_sort(ranked.begin(),ranked.end(),[](const auto& a,const auto& b){return a.first<b.first;});
        for(std::size_t i=0;i<std::min<std::size_t>(2,ranked.size());++i){
            auto candidate=ordered_candidate(kind,p,original,ranked[i].second);
            if(!candidate)continue;
            ++examined;
            if(!best||symbolic_cost(candidate)<symbolic_cost(best)){candidate.learned=true;best=std::move(candidate);}
        }
    }
    best.candidates=examined;return best;
}
inline SymbolicPlan symbolic_plan(const Function& f,const Expression& e,int root){
    const auto kind=e.types.kinds[root];
    if(!exact_word(kind)||e.nodes[root].op==ExprOp::name)return {};
    try{
        PolynomialRing ring(kind);SymbolicPlan plan;plan.kind=kind;
        const auto p=polynomial(ring,f,e,root,kind,plan.original);
        auto best=search_symbolic(kind,p,plan.original,f.awaken_profile.get());
        if(!best||best.nodes.size()>=best.original)return {};
        return best;
    }catch(const SymbolicBudget&){return {};}
}
// One assignment inside a repeat. Prove P(state,...)=A*state+B, with
// invariant A and B and no effects/traps. Composition works in any
// modular integer ring, including even multipliers (no inverse needed).
struct SymbolicLoop {
    std::size_t target=0;
    SymbolicPlan delta,multiplier;
    bool additive=false;
};
inline SymbolicLoop symbolic_loop(const Function& f,std::size_t pc){
    if(pc+2>=f.locals.size()||f.locals[pc].flow!=Flow::repeat)return {};
    const auto& change=f.locals[pc+1];
    if(change.flow!=Flow::assign||f.locals[pc+2].flow!=Flow::finish||f.locals[pc+2].operand!=pc)return {};
    const auto kind=change.symbol.type;
    if(!exact_word(kind))return {};
    try{
        PolynomialRing ring(kind);SymbolicLoop loop;loop.target=change.operand;loop.delta.kind=kind;
        auto p=polynomial(ring,f,change.expr,static_cast<int>(change.expr.nodes.size()-1),kind,loop.delta.original);
        Polynomial a,b;
        for(const auto& t:p){
            auto key=t.first;
            const auto it=std::lower_bound(key.begin(),key.end(),loop.target);
            if(it==key.end()||*it!=loop.target){b.emplace(key,t.second);continue;}
            key.erase(it);
            if(std::binary_search(key.begin(),key.end(),loop.target))return {};
            a.emplace(std::move(key),t.second);
        }
        loop.additive=a.size()==1&&a.begin()->first.empty()&&a.begin()->second==Coefficient("1");
        // Small nonadditive loops can be faster as ordinary iteration.
        if(!loop.additive&&f.locals[pc].operand<32)return {};
        const auto original=loop.delta.original;
        loop.delta=search_symbolic(kind,b,original,f.awaken_profile.get());
        if(!loop.delta)return {};
        if(!loop.additive){
            loop.multiplier=search_symbolic(kind,a,original,f.awaken_profile.get());
            if(!loop.multiplier)return {};
        }
        return loop;
    }catch(const SymbolicBudget&){return {};}
}
// Two sequential additive assignments: index += invariant stride, and
// accumulator += polynomial(index). Derive Newton coefficients by exact
// finite differences. Degree <=3, so choose(n,1..4) fits in u64 before
// division for the checked n<=4096. No division in the modular ring.
struct PolynomialSum {
    std::size_t index=0,accumulator=0;
    SymbolicPlan stride;
    std::vector<SymbolicPlan> differences;
    explicit operator bool() const noexcept{return static_cast<bool>(stride)&&!differences.empty();}
};
inline PolynomialSum polynomial_sum(const Function& f,std::size_t pc){
    if(pc+3>=f.locals.size()||f.locals[pc].flow!=Flow::repeat||
       f.locals[pc+1].flow!=Flow::assign||f.locals[pc+2].flow!=Flow::assign||
       f.locals[pc+3].flow!=Flow::finish||f.locals[pc+3].operand!=pc)return {};
    const auto& first=f.locals[pc+1];const auto& second=f.locals[pc+2];
    const auto kind=first.symbol.type;
    if(!exact_word(kind)||second.symbol.type!=kind||first.operand==second.operand)return {};
    try{
        PolynomialRing ring(kind);
        std::size_t original=0;
        const auto delta=[&](const Local& change){
            auto p=polynomial(ring,f,change.expr,static_cast<int>(change.expr.nodes.size()-1),kind,original);
            ring.insert(p,{change.operand},ring.neg(Coefficient("1")));
            return p;
        };
        const auto a=delta(first),b=delta(second);
        const auto contains=[](const Polynomial& p,std::size_t slot){
            for(const auto& t:p)if(std::binary_search(t.first.begin(),t.first.end(),slot))return true;
            return false;
        };
        for(unsigned order=0;order<2;++order){
            const auto& counter=order?second:first;
            const auto& accum=order?first:second;
            const auto& stride=order?b:a;
            const auto& increment=order?a:b;
            if(contains(stride,counter.operand)||contains(stride,accum.operand)||
               contains(increment,accum.operand)||!contains(increment,counter.operand))continue;
            std::size_t degree=0;
            for(const auto& t:increment)degree=std::max(degree,static_cast<std::size_t>(std::count(t.first.begin(),t.first.end(),counter.operand)));
            if(degree>3)continue;
            PolynomialSum plan;plan.index=counter.operand;plan.accumulator=accum.operand;
            plan.stride=search_symbolic(kind,stride,original,f.awaken_profile.get());
            if(!plan.stride)continue;
            // If the index update occurs first, the summand uses i+d.
            const auto at=[&](std::size_t k){
                Polynomial replacement;ring.insert(replacement,{plan.index},Coefficient("1"));
                for(const auto& t:stride)ring.insert(replacement,t.first,t.second*Coefficient(std::to_string(k)));
                Polynomial result;
                for(const auto& t:increment){
                    Polynomial product;ring.insert(product,{},t.second);
                    for(auto slot:t.first){
                        Polynomial variable;
                        if(slot==plan.index)variable=replacement;
                        else ring.insert(variable,{slot},Coefficient("1"));
                        product=ring.multiply(product,variable);
                    }
                    result=ring.sum(std::move(result),product);
                }
                return result;
            };
            std::vector<Polynomial> row;
            for(std::size_t k=0;k<=degree+1;++k)row.push_back(at(k+(order?0:1)));
            for(std::size_t k=0;k<=degree;++k){
                auto candidate=search_symbolic(kind,row[0],original,f.awaken_profile.get());
                if(!candidate)return {};
                plan.differences.push_back(std::move(candidate));
                for(std::size_t j=0;j+1<row.size();++j)row[j]=ring.sum(row[j+1],row[j],true);
                row.pop_back();
            }
            if(row.size()!=1||!row[0].empty())return {};
            return plan;
        }
    }catch(const SymbolicBudget&){}
    return {};
}
struct SymbolicReport {std::size_t expressions=0,nodes_removed=0,loops=0,affine=0,candidates=0,sums=0,learned=0;};
inline SymbolicReport symbolic_report(const Function& f){
    SymbolicReport report;
    const auto visit=[&](const auto& self,const Expression& e,int root)->void{
        const auto plan=symbolic_plan(f,e,root);
        if(plan){++report.expressions;report.nodes_removed+=plan.original-plan.nodes.size();report.candidates+=plan.candidates;if(plan.learned)++report.learned;return;}
        const auto& n=e.nodes[root];
        for(int j=0;j<n.argc;++j)self(self,e,n.args[j]);
    };
    for(std::size_t i=0;i<f.locals.size();++i){
        const auto series=polynomial_sum(f,i);
        if(series){++report.sums;++report.loops;report.candidates+=series.stride.candidates;for(const auto& p:series.differences)report.candidates+=p.candidates;}
        const auto loop=symbolic_loop(f,i);
        if(loop.delta){++report.loops;if(!loop.additive)++report.affine;report.candidates+=loop.delta.candidates+loop.multiplier.candidates;}
        const auto& e=f.locals[i].expr;visit(visit,e,static_cast<int>(e.nodes.size()-1));
    }
    visit(visit,f.returns,static_cast<int>(f.returns.nodes.size()-1));
    return report;
}
}
