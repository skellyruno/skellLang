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
    std::size_t original=0;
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
inline std::size_t factor(PolynomialRing& ring,const Polynomial& p,SymbolicPlan& plan){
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
        const auto rhs=factor(ring,with,plan);
        value=symbolic_node(plan,{SymbolicOp::mul,slot,rhs,{}});
    }
    if(!without.empty()){
        const auto rhs=factor(ring,without,plan);
        value=symbolic_node(plan,{SymbolicOp::add,value,rhs,{}});
    }
    return value;
}
inline SymbolicPlan symbolic_plan(const Function& f,const Expression& e,int root){
    const auto kind=e.types.kinds[root];
    if(!exact_word(kind)||e.nodes[root].op==ExprOp::name)return {};
    try{
        PolynomialRing ring(kind);SymbolicPlan plan;plan.kind=kind;
        const auto p=polynomial(ring,f,e,root,kind,plan.original);
        (void)factor(ring,p,plan);
        if(plan.nodes.size()>=plan.original)return {};
        return plan;
    }catch(const SymbolicBudget&){return {};}
}
// One assignment inside a repeat. Prove P(state,...)-state contains no
// state variable. Other operands are invariant because no other writes,
// calls, traps or memory effects exist in the loop body.
struct SymbolicLoop {
    std::size_t target=0;
    SymbolicPlan delta;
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
        ring.insert(p,Monomial{loop.target},ring.neg(Coefficient("1")));
        for(const auto& t:p)if(std::binary_search(t.first.begin(),t.first.end(),loop.target))return {};
        (void)factor(ring,p,loop.delta);
        return loop;
    }catch(const SymbolicBudget&){return {};}
}
struct SymbolicReport {std::size_t expressions=0,nodes_removed=0,loops=0;};
inline SymbolicReport symbolic_report(const Function& f){
    SymbolicReport report;
    const auto visit=[&](const auto& self,const Expression& e,int root)->void{
        const auto plan=symbolic_plan(f,e,root);
        if(plan){++report.expressions;report.nodes_removed+=plan.original-plan.nodes.size();return;}
        const auto& n=e.nodes[root];
        for(int j=0;j<n.argc;++j)self(self,e,n.args[j]);
    };
    for(std::size_t i=0;i<f.locals.size();++i){
        if(symbolic_loop(f,i).delta)++report.loops;
        const auto& e=f.locals[i].expr;visit(visit,e,static_cast<int>(e.nodes.size()-1));
    }
    visit(visit,f.returns,static_cast<int>(f.returns.nodes.size()-1));
    return report;
}
}
