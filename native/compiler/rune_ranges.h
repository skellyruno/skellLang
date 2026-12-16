#pragma once
#include "rune_module.h"
#include <cmath>
#include <locale>
#include <sstream>
#include <map>
#include <set>
namespace skell {
#ifdef SKELL_BOOTSTRAP_SCANNER
extern "C" double sk_loopstep(double,double,double,double);
#endif
inline double decimal(View v){
    // Every nonnegative integer of at most 15 digits fits exactly in binary64.
    // Keep the original parser for long literals, fractions and signed zero.
    if(!v.empty()&&v.size()<=15){
        std::uint64_t value=0;
        std::size_t i=0;
        for(;i<v.size()&&v[i]>='0'&&v[i]<='9';++i)
            value=value*10+static_cast<unsigned>(v[i]-'0');
        if(i==v.size())return static_cast<double>(value);
    }
    // Locale-independent conversion of the grammar's bounded decimal.
    std::istringstream in{std::string(v)};in.imbue(std::locale::classic());
    double x=0;in>>x;
    if(!in||!in.eof()||!std::isfinite(x))throw std::runtime_error("invalid decimal");
    return x;
}

// Integer intervals only. Restrict every endpoint to half the exact
// binary64 integer domain. Unknown facts can never authorize a removal.
struct IndexRange {
    double lo=1,hi=0;
    bool known() const{return lo<=hi;}
    bool within(double limit) const{return known()&&lo>=0&&hi<=limit;}
};
inline IndexRange exact_range(double lo,double hi){
    constexpr double bound=4503599627370496.;
    if(!(lo>=-bound&&lo<=hi&&hi<=bound)||lo!=std::trunc(lo)||hi!=std::trunc(hi))return {};
    return {lo,hi};
}
inline IndexRange unite(IndexRange a,IndexRange b){
    if(!a.known()||!b.known())return {};
    return {std::min(a.lo,b.lo),std::max(a.hi,b.hi)};
}
struct RangeProof {
    std::set<const ExprNode*> bounds,finite;
    std::map<const ExprNode*,std::size_t> stack_cells;
    std::size_t guards=0,inductions=0;
    std::map<std::size_t,double> collapsed;
    std::set<std::size_t> paired;
    using State=std::vector<IndexRange>;

    // Exactly one unconditional update, no nested writes. The counter
    // at body entry can have seen 0 through limit-1 completed updates.
    static IndexRange induction(const Function& f,std::size_t slot,const Expression& e,
                                IndexRange initial,std::size_t limit){
        if(!initial.known())return {};
        const auto& op=e.nodes.back();
        if(op.op!=ExprOp::add&&op.op!=ExprOp::sub)return {};
        const auto& a=e.nodes[op.args[0]];
        const auto& b=e.nodes[op.args[1]];
        const auto self=[&](const ExprNode& n){return n.op==ExprOp::name&&local_index(f,token(e,n))==slot;};
        if(self(a)&&b.op==ExprOp::literal){
            const double step=decimal(token(e,b))*(op.op==ExprOp::add?1.:-1.);
            if(!exact_range(step,step).known())return {};
            const auto delta=step*static_cast<double>(limit-1);
            if(!exact_range(delta,delta).known())return {};
            return unite(initial,exact_range(initial.lo+delta,initial.hi+delta));
        }
        if(op.op==ExprOp::sub&&self(b)&&a.op==ExprOp::literal){
            const auto c=decimal(token(e,a));
            if(exact_range(c,c).known())return unite(initial,exact_range(c-initial.hi,c-initial.lo));
        }
        return {};
    }
    // Prove a uniform invariant for a guarded copy of a numeric kernel.
    // On entry every parameter is bounded by 2^512. Every local and
    // every cell must re-establish that same bound after every write.
    // No iteration-count assumption or reassociation is needed.
    bool bounded_kernel(const Function& f) const{
        if(stack_cells.empty()||!structured(f)||f.result!=Kind::number)return false;
        for(const auto& s:f.inputs)if(s.type!=Kind::number)return false;
        bool benefit=false;
        const auto safe=[&](const Expression& e){
            std::vector<int> powers;
            for(const auto& n:e.nodes){
                int p=512;
                const auto arg=[&](int i){return powers.at(n.args[i]);};
                switch(n.op){
                case ExprOp::literal:{
                    const auto x=std::abs(decimal(token(e,n)));
                    int exp=0;
                    const auto mantissa=std::frexp(x,&exp);
                    p=x==0?0:exp-(mantissa==.5?1:0);
                    break;
                }
                case ExprOp::name:case ExprOp::lookup:break;
                case ExprOp::heap_alloc:case ExprOp::checked_count:p=32;break;
                case ExprOp::heap_store:if(arg(1)>512)return false;p=0;break;
                case ExprOp::positive:case ExprOp::neg:p=arg(0);break;
                case ExprOp::add:case ExprOp::sub:case ExprOp::mul:
                    if(finite.count(&n))p=52;
                    else{
                        benefit=true;
                        p=n.op==ExprOp::mul?arg(0)+arg(1):std::max(arg(0),arg(1))+1;
                    }
                    break;
                default:return false;
                }
                if(p>1022)return false;
                // Subnormal products can round up to the least subnormal.
                powers.push_back(std::max(-1022,p));
            }
            return powers.back()<=512;
        };
        for(const auto& l:f.locals)if(!safe(l.expr))return false;
        return safe(f.returns)&&benefit;
    }
    explicit RangeProof(const Function& f,bool enabled=true){
        if(!enabled||has_exact_words(f)||(!structured(f)&&!uses_heap(f)))return;
        const auto base=f.inputs.size();
        State state(base+f.locals.size());
        std::vector<State> saved;
        bool resize=false;
        for(const auto& l:f.locals)if(l.expr.nodes.back().op==ExprOp::heap_resize)resize=true;
        const auto analyze=[&](const Expression& e){
            State values(e.nodes.size());
            for(std::size_t k=0;k<e.nodes.size();++k){
                const auto& n=e.nodes[k];
                auto& out=values[k];
                const auto a=n.argc?values[n.args[0]]:IndexRange{};
                const auto b=n.argc>1?values[n.args[1]]:IndexRange{};
                if(n.op==ExprOp::literal){
                    const auto v=decimal(token(e,n));out=exact_range(v,v);
                }else if(n.op==ExprOp::name)out=state.at(local_index(f,token(e,n)));
                else if(n.op==ExprOp::checked_count){
                    ++guards;
                    if(n.argc==2){out=exact_range(0,1048575);continue;}
                    const auto cap=decimal(token(e,n));
                    if(a.within(cap)){bounds.insert(&n);out=a;}
                    else out=exact_range(0,cap);
                }else if(n.op==ExprOp::heap_alloc&&!resize){
                    if(a.within(1048576)){
                        out=a;
                        // A fixed nonescaping scratch owner is also safe in
                        // straight-line recipes. Limit new frames to 4 x 512 B.
                        if(a.lo==a.hi&&a.lo>0&&a.hi<=(structured(f)?512:64))
                            stack_cells.emplace(&n,static_cast<std::size_t>(a.lo));
                    }
                }else if(is_move_op(n.op)||is_borrow_op(n.op)||n.op==ExprOp::heap_length){
                    if(!resize)out=state.at(length_slot(f,token(e,n)));
                }else if((n.op==ExprOp::lookup||n.op==ExprOp::heap_store)&&has_heap(f,token(e,n))){
                    ++guards;
                    const auto size=state.at(length_slot(f,token(e,n)));
                    if(!resize&&size.known()&&a.within(size.lo-1))bounds.insert(&n);
                }else if(a.known()&&b.known()){
                    if(n.op==ExprOp::add)out=exact_range(a.lo+b.lo,a.hi+b.hi);
                    if(n.op==ExprOp::sub)out=exact_range(a.lo-b.hi,a.hi-b.lo);
                    if(n.op==ExprOp::mul){
                        const auto ends={a.lo*b.lo,a.lo*b.hi,a.hi*b.lo,a.hi*b.hi};
                        out=exact_range(*std::min_element(ends.begin(),ends.end()),*std::max_element(ends.begin(),ends.end()));
                    }
                    if(out.known())finite.insert(&n);
                }
            }
            return values.back();
        };
        for(std::size_t i=0;i<f.locals.size();++i){
            const auto& l=f.locals[i];
            const auto value=analyze(l.expr);
            if(l.flow==Flow::assign)state.at(l.operand)=value;
            else if(l.flow==Flow::repeat){
                State head=state;
                std::set<std::size_t> written;
                int depth=0;
                for(std::size_t j=i+1;j<f.locals.size();++j){
                    const auto& inner=f.locals[j];
                    if(inner.flow==Flow::finish&&inner.operand==i)break;
                    if(inner.flow==Flow::repeat||inner.flow==Flow::branch)++depth;
                    if(inner.flow==Flow::finish||inner.flow==Flow::join)--depth;
                    if(inner.flow!=Flow::assign)continue;
                    auto& range=head.at(inner.operand);
                    const bool first=written.insert(inner.operand).second;
                    range=first&&!depth?induction(f,inner.operand,inner.expr,state[inner.operand],l.operand):IndexRange{};
                }
                for(auto slot:written){
                    if(head[slot].known())++inductions;
                    state[slot]={}; // conservative loop exit including zero trips
                }
                saved.push_back(state);state=std::move(head);
            }else if(l.flow==Flow::finish){state=std::move(saved.back());saved.pop_back();}
            else if(l.flow==Flow::branch)saved.push_back(state);
            else if(l.flow==Flow::alternate)state.swap(saved.back());
            else if(l.flow==Flow::join){
                for(std::size_t j=0;j<state.size();++j)state[j]=unite(state[j],saved.back()[j]);
                saved.pop_back();
            }else if(l.flow==Flow::variable||l.flow==Flow::value)state[base+i]=value;
        }
        analyze(f.returns);
        // A single exact integer recurrence with a literal step has a
        // closed form. The original count and its trap remain observable.
        for(std::size_t i=0;i+2<f.locals.size();++i){
            if(f.locals[i].flow!=Flow::repeat)continue;
            const auto& change=f.locals[i+1];
            if(change.flow!=Flow::assign||f.locals[i+2].flow!=Flow::finish)continue;
            const auto& e=change.expr;
            const auto& n=e.nodes.back();
            if(!finite.count(&n)||(n.op!=ExprOp::add&&n.op!=ExprOp::sub))continue;
            const auto& a=e.nodes[n.args[0]];
            const auto& b=e.nodes[n.args[1]];
            if(a.op!=ExprOp::name||local_index(f,token(e,a))!=change.operand||b.op!=ExprOp::literal)continue;
            const auto step=decimal(token(e,b));
            if(step!=std::trunc(step))continue;
#ifdef SKELL_BOOTSTRAP_SCANNER
            const auto delta=sk_loopstep(static_cast<int>(n.op),step,static_cast<double>(f.locals[i].operand),1.);
            if(delta!=0)collapsed.emplace(i,delta);
#else
            if(step>0&&step<=1000000000.&&step*static_cast<double>(f.locals[i].operand)<=4503599627370496.)
                collapsed.emplace(i,n.op==ExprOp::sub?-step:step);
#endif
        }
        // Pair only outermost sweeps, bounding code growth to one copy.
        if(bounded_kernel(f)){
            std::size_t depth=0,start=0;
            for(std::size_t i=0;i<f.locals.size();++i){
                if(f.locals[i].flow==Flow::repeat){
                    if(!depth)start=i;
                    else if(f.locals[start].operand>=2)paired.insert(start);
                    ++depth;
                }else if(f.locals[i].flow==Flow::finish)--depth;
            }
        }
    }
};
}
