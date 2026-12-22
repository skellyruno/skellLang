#pragma once
#include "rune_expression.h"

namespace skell {
enum class Kind : int { invalid=0, number=1, truth=2, u64=3, u128=4 };
inline bool exact_word(Kind k) noexcept{return k==Kind::u64||k==Kind::u128;}
#ifdef SKELL_BOOTSTRAP_SCANNER
extern "C" double sk_optype(double,double,double,double,double);
static_assert(static_cast<int>(ExprOp::positive)==19,"bootstrap operator ABI");
#endif
struct TypedArena {
    Kind kinds[64]{};
};

// Resolver receives an immutable node, argument kinds and call/name distinction.
// All semantic rules are checked here; no Python runtime needed by this core.
template<class Resolver>
bool type_expression(const ArithmeticParser& p,TypedArena& ir,Resolver resolve) {
    if(p.used<=0||p.used>64)return false;
    for(int i=0;i<p.used;++i){
        const auto& n=p.nodes[i];
        if(n.argc<0||n.argc>8)return false;
        Kind args[8]{};
        for(int j=0;j<n.argc;++j){
            if(n.args[j]<0||n.args[j]>=i)return false;
            args[j]=ir.kinds[n.args[j]];
        }
        const auto number=Kind::number,truth=Kind::truth;
        Kind k=Kind::invalid;
        // Exact unsigned types have wrapping arithmetic and unsigned
        // comparisons. Keep the original bootstrap numeric ABI untouched.
        if(n.op!=ExprOp::call&&n.op!=ExprOp::name&&
           (exact_word(args[0])||exact_word(args[1])||exact_word(args[2]))){
            const auto a=args[0],b=args[1];
            switch(n.op){
            case ExprOp::add:case ExprOp::sub:case ExprOp::mul:
                if(n.argc==2&&exact_word(a)&&a==b)k=a;
                break;
            case ExprOp::div:
                if(n.argc==2&&a==Kind::u64&&b==a)k=a;
                break;
            case ExprOp::positive:case ExprOp::neg:
                if(n.argc==1&&exact_word(a))k=a;
                break;
            case ExprOp::eq:case ExprOp::ne:case ExprOp::lt:case ExprOp::le:case ExprOp::gt:case ExprOp::ge:
                if(n.argc==2&&exact_word(a)&&a==b)k=truth;
                break;
            case ExprOp::choose:
                if(n.argc==3&&a==truth&&exact_word(b)&&b==args[2])k=b;
                break;
            default:break;
            }
            if(k==Kind::invalid)return false;
            ir.kinds[i]=k;continue;
        }
#ifdef SKELL_BOOTSTRAP_SCANNER
        if(n.op!=ExprOp::name&&n.op!=ExprOp::call){
            const auto kind=sk_optype(static_cast<int>(n.op),n.argc,static_cast<int>(args[0]),
                                      static_cast<int>(args[1]),static_cast<int>(args[2]));
            if(kind!=1&&kind!=2)return false;
            ir.kinds[i]=kind==1?number:truth;
            continue;
        }
#endif
        switch(n.op){
        case ExprOp::rounding:return false; // resolved only after checking declared recipes
        case ExprOp::heap_text_alloc:case ExprOp::heap_text_move:case ExprOp::heap_borrow:case ExprOp::heap_text_borrow:case ExprOp::heap_endborrow:case ExprOp::heap_borrow_mut:case ExprOp::heap_text_borrow_mut:
        case ExprOp::heap_length:case ExprOp::heap_resize:case ExprOp::heap_move:case ExprOp::heap_release:
        case ExprOp::foreign:case ExprOp::word:case ExprOp::dimension:case ExprOp::heap_scan:case ExprOp::fold:case ExprOp::heap_alloc:case ExprOp::heap_store:case ExprOp::checked_count:case ExprOp::lookup:return false; // standalone module constructs and verifies lookup nodes
        case ExprOp::literal:k=number;break;
        case ExprOp::truth:k=truth;break;
        case ExprOp::name:k=resolve(n,args,false);break;
        case ExprOp::call:
            if(p.word(n.token,"abs")||p.word(n.token,"root")){
                if(n.argc==1&&args[0]==number)k=number;
                else k=resolve(n,args,true); // reference allows a declared function if builtin mismatch
            }else k=resolve(n,args,true);
            break;
        case ExprOp::add:case ExprOp::sub:case ExprOp::mul:case ExprOp::div:
            if(n.argc==2&&args[0]==number&&args[1]==number)k=number;
            break;
        case ExprOp::neg:case ExprOp::positive:if(n.argc==1&&args[0]==number)k=number;break;
        case ExprOp::logical_not:if(n.argc==1&&args[0]==truth)k=truth;break;
        case ExprOp::logical_and:case ExprOp::logical_or:
            if(n.argc==2&&args[0]==truth&&args[1]==truth)k=truth;
            break;
        case ExprOp::eq:case ExprOp::ne:
            if(n.argc==2&&args[0]==args[1]&&args[0]!=Kind::invalid)k=truth;
            break;
        case ExprOp::lt:case ExprOp::le:case ExprOp::gt:case ExprOp::ge:
            if(n.argc==2&&args[0]==number&&args[1]==number)k=truth;
            break;
        case ExprOp::choose:
            if(n.argc==3&&args[0]==truth&&args[1]==args[2])k=args[1];
            break;
        }
        if(k==Kind::invalid)return false;
        ir.kinds[i]=k;
    }
    return true;
}
}
