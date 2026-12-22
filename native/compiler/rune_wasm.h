#pragma once
#include "rune_symbolic.h"
#include <cmath>
#include <cstring>
#include <limits>
#include <locale>
#include <sstream>

namespace skell {
using Bytes=std::vector<std::uint8_t>;
inline void byte(Bytes& b,unsigned v){b.push_back(static_cast<std::uint8_t>(v));}
inline void uleb(Bytes& b,std::size_t v){
    do{unsigned x=static_cast<unsigned>(v&127);v>>=7;byte(b,x|(v?128:0));}while(v);
}
inline void append(Bytes& b,const Bytes& a){b.insert(b.end(),a.begin(),a.end());}
inline void sized(Bytes& b,const Bytes& a){uleb(b,a.size());append(b,a);}
inline void section(Bytes& b,unsigned id,const Bytes& a){byte(b,id);sized(b,a);}
inline void get(Bytes& b,std::size_t i){byte(b,0x20);uleb(b,i);}
inline void call(Bytes& b,std::size_t i){byte(b,0x10);uleb(b,i);}
inline unsigned type(Kind k){if(k==Kind::u128)throw std::runtime_error("u128 requires native LLVM; use u64 on WASM");return k==Kind::number?0x7c:k==Kind::u64?0x7e:0x7f;}
inline void f64(Bytes& b,double x){
    static_assert(sizeof(double)==8&&std::numeric_limits<double>::is_iec559,"binary64 required");
    std::uint64_t bits=0;std::memcpy(&bits,&x,8);byte(b,0x44);
    for(unsigned i=0;i<8;++i)byte(b,static_cast<unsigned>(bits>>(i*8)));
}
// Fold only finite constant expressions. Invalid arithmetic remains in
// the program so eager traps and lazy short-circuit semantics are preserved.
struct Constant {Kind kind=Kind::invalid;double number=0;bool truth=false;};
inline Constant constant(const Expression& e,int i){
    const auto& n=e.nodes[static_cast<std::size_t>(i)];
    if(exact_word(e.types.kinds[i]))return {};
    for(int j=0;j<n.argc;++j)if(exact_word(e.types.kinds[n.args[j]]))return {};
    if(n.op==ExprOp::literal)return {Kind::number,decimal(token(e,n)),false};
    if(n.op==ExprOp::truth)return {Kind::truth,0,token(e,n)=="true"};
    if(n.op==ExprOp::foreign||n.op==ExprOp::word||n.op==ExprOp::dimension||n.op==ExprOp::name||n.op==ExprOp::call||n.op==ExprOp::lookup||n.op==ExprOp::checked_count||n.op==ExprOp::heap_alloc||n.op==ExprOp::heap_store||n.op==ExprOp::heap_length||n.op==ExprOp::heap_resize||n.op==ExprOp::heap_move||n.op==ExprOp::heap_release||n.op==ExprOp::heap_text_alloc||n.op==ExprOp::heap_text_move||n.op==ExprOp::heap_borrow||n.op==ExprOp::heap_text_borrow||n.op==ExprOp::heap_endborrow||n.op==ExprOp::heap_borrow_mut||n.op==ExprOp::heap_text_borrow_mut||n.op==ExprOp::fold||n.op==ExprOp::heap_scan)return {};
    const auto a=constant(e,n.args[0]);
    if(a.kind==Kind::invalid)return {};
    if(n.op==ExprOp::positive)return a;
    if(n.op==ExprOp::rounding)
        return {Kind::number,token(e,n)=="floor"?std::floor(a.number):std::ceil(a.number),false};
    if(n.op==ExprOp::neg)return {Kind::number,-a.number,false};
    if(n.op==ExprOp::logical_not)return {Kind::truth,0,!a.truth};
    if(n.op==ExprOp::choose)return constant(e,n.args[a.truth?1:2]);
    if(n.op==ExprOp::logical_and&&!a.truth)return {Kind::truth,0,false};
    if(n.op==ExprOp::logical_or&&a.truth)return {Kind::truth,0,true};
    const auto b=constant(e,n.args[1]);
    if(b.kind==Kind::invalid)return {};
    double result=0;
    switch(n.op){
    case ExprOp::add:result=a.number+b.number;break;
    case ExprOp::sub:result=a.number-b.number;break;
    case ExprOp::mul:result=a.number*b.number;break;
    case ExprOp::div:if(b.number==0)return {};result=a.number/b.number;break;
    case ExprOp::logical_and:return {Kind::truth,0,a.truth&&b.truth};
    case ExprOp::logical_or:return {Kind::truth,0,a.truth||b.truth};
    case ExprOp::eq:return {Kind::truth,0,a.kind==Kind::truth?a.truth==b.truth:a.number==b.number};
    case ExprOp::ne:return {Kind::truth,0,a.kind==Kind::truth?a.truth!=b.truth:a.number!=b.number};
    case ExprOp::lt:return {Kind::truth,0,a.number<b.number};
    case ExprOp::le:return {Kind::truth,0,a.number<=b.number};
    case ExprOp::gt:return {Kind::truth,0,a.number>b.number};
    case ExprOp::ge:return {Kind::truth,0,a.number>=b.number};
    default:return {};
    }
    return std::isfinite(result)?Constant{Kind::number,result,false}:Constant{};
}
// For a known lazy condition the result is one existing child. A short
// circuit returns the condition itself. Unknown/trapping conditions stay live.
#ifdef SKELL_BOOTSTRAP_SCANNER
extern "C" double sk_identity(double,double,double);
#endif
inline int identity_child(const Expression& e,const ExprNode& n){
    if(n.op!=ExprOp::mul&&n.op!=ExprOp::div&&n.op!=ExprOp::sub)return -1;
    const auto classify=[&](int i){
        const auto& child=e.nodes[n.args[i]];
        if(child.op!=ExprOp::literal)return 2;
        const auto value=decimal(token(e,child));
        return value==1?1:value==0&&!std::signbit(value)?0:2;
    };
    const auto left=classify(0),right=classify(1);
#ifdef SKELL_BOOTSTRAP_SCANNER
    return static_cast<int>(sk_identity(static_cast<int>(n.op),left,right));
#else
    if(n.op==ExprOp::sub)return right==0?0:-1;
    if(right==1)return 0;
    return n.op==ExprOp::mul&&left==1?1:-1;
#endif
}
inline int selected_child(const Expression& e,const ExprNode& n){
    const int identity=identity_child(e,n);
    if(identity>=0)return identity;
    if(n.op!=ExprOp::choose&&n.op!=ExprOp::logical_and&&n.op!=ExprOp::logical_or)return -1;
    const auto test=constant(e,n.args[0]);
    if(test.kind!=Kind::truth)return -1;
    if(n.op==ExprOp::choose)return test.truth?1:2;
    return (n.op==ExprOp::logical_and)==test.truth?1:0;
}
inline void mark_calls(const Module& m,const Expression& e,int index,std::vector<bool>& keep){
    const auto& n=e.nodes[static_cast<std::size_t>(index)];
    const int selected=selected_child(e,n);
    if(selected>=0){mark_calls(m,e,n.args[selected],keep);return;}
    if(n.op==ExprOp::call||n.op==ExprOp::fold||n.op==ExprOp::heap_scan){
        const auto target=m.find(token(e,n));
        if(target<m.functions.size())keep[target]=true;
    }
    for(int j=0;j<n.argc;++j)mark_calls(m,e,n.args[j],keep);
}
inline std::vector<bool> reachable(const Module& m,const std::vector<std::size_t>& roots,bool optimize){
    std::vector<bool> keep(m.functions.size(),!optimize);
    if(!optimize)return keep;
    for(auto i:roots)keep.at(i)=true;
    // Calls only reference earlier declarations. Locals execute eagerly.
    const auto visit=[&](const Expression& e){mark_calls(m,e,static_cast<int>(e.nodes.size()-1),keep);};
    for(std::size_t i=m.functions.size();i>0;--i)if(keep[i-1]){
        for(const auto& l:m.functions[i-1].locals)visit(l.expr);
        visit(m.functions[i-1].returns);
    }
    return keep;
}
// Calls only go to earlier declarations and there are no host callbacks.
// Reserve disjoint arenas for simultaneously live frames. Siblings can
// reuse the same space; every allocation clears its logical range.
struct WasmFrame {
    std::vector<std::size_t> offsets;
    std::size_t end=0,reused=0;
};
inline WasmFrame plan_frame(const Module& m,const Function& f,const std::vector<WasmFrame>& frames,bool optimize){
    WasmFrame frame;
    const auto visit=[&](const Expression& e){
        for(const auto& n:e.nodes)if(n.op==ExprOp::call||n.op==ExprOp::fold){
            const auto target=m.find(token(e,n));
            if(target<frames.size())frame.end=std::max(frame.end,frames[target].end);
        }
    };
    for(const auto& l:f.locals)visit(l.expr);
    visit(f.returns);
    if(!uses_heap(f))return frame;
    frame.offsets.resize(f.inputs.size()+f.locals.size());
    // All allocations dominate their uses and are outside blocks. A
    // lexical last use is sufficient because no back edge can cross a birth.
    std::vector<std::size_t> root(frame.offsets.size()),last(frame.offsets.size());
    std::set<std::size_t> resized;
    const auto base=f.inputs.size();
    for(std::size_t j=0;j<=f.locals.size();++j){
        const auto& e=j==f.locals.size()?f.returns:f.locals[j].expr;
        for(const auto& n:e.nodes){
            if(n.op==ExprOp::heap_alloc){
                root[base+j]=base+j;last[base+j]=j;
            }else if(is_move_op(n.op)||is_borrow_op(n.op)||n.op==ExprOp::heap_store||
                     n.op==ExprOp::heap_length||n.op==ExprOp::lookup||
                     n.op==ExprOp::heap_release||n.op==ExprOp::heap_resize||n.op==ExprOp::heap_endborrow){
                if(!has_heap(f,token(e,n)))continue;
                const auto owner=root.at(length_slot(f,token(e,n)));
                last.at(owner)=j;
                if(n.op==ExprOp::heap_resize)resized.insert(owner);
                if(is_move_op(n.op)||is_borrow_op(n.op))root.at(base+j)=owner;
            }
        }
    }
    struct Region {std::size_t start,bytes,until;};
    std::vector<Region> regions;
    for(std::size_t j=0;j<f.locals.size();++j){
        const auto& e=f.locals[j].expr;
        const auto& n=e.nodes.back();
        auto& offset=frame.offsets[f.inputs.size()+j];
        if(n.op==ExprOp::heap_alloc){
            std::size_t capacity=1048576;
            const auto& size=e.nodes[static_cast<std::size_t>(n.args[0])];
            if(size.op==ExprOp::literal&&!resized.count(base+j)){
                const auto v=decimal(token(e,size));
                if(v>=0&&v<=1048576&&v==std::floor(v))capacity=static_cast<std::size_t>(v);
            }
            const auto bytes=capacity*8;
            auto best=regions.end();
            if(optimize)for(auto it=regions.begin();it!=regions.end();++it){
                if(it->until<j&&it->bytes>=bytes&&(best==regions.end()||it->bytes<best->bytes))best=it;
            }
            if(best!=regions.end()){
                offset=best->start;best->until=last[base+j];frame.reused+=bytes;
            }else{
                offset=frame.end;frame.end+=bytes;
                regions.push_back({offset,bytes,last[base+j]});
            }
            if(frame.end>67108864)throw std::runtime_error("WASM live heap exceeds 64 MiB");
        }else if(is_move_op(n.op)||is_borrow_op(n.op)){
            offset=frame.offsets.at(length_slot(f,token(e,n)));
        }
    }
    return frame;
}
inline void wasm_check(Bytes& b){
    append(b,Bytes{0x04,0x40,0x05,0,0x0b});
}
inline void wasm_natural(Bytes& b,std::size_t slot){
    get(b,slot);f64(b,0.);byte(b,0x66);
    get(b,slot);get(b,slot);append(b,Bytes{0x9d,0x61,0x71});wasm_check(b);
}
inline void wasm_address(Bytes& b,const Function& f,const WasmFrame& frame,View name,bool safe){
    const auto slot=length_slot(f,name),scratch=f.inputs.size()+f.locals.size();
    if(!safe){
        byte(b,0x21);uleb(b,scratch);
        get(b,scratch);get(b,slot);byte(b,0x63);wasm_check(b);
        wasm_natural(b,scratch);get(b,scratch);
    }
    append(b,Bytes{0xab,0x41,3,0x74}); // trunc_u, shift by 3
    if(frame.offsets.at(slot)){f64(b,static_cast<double>(frame.offsets.at(slot)));append(b,Bytes{0xab,0x6a});}
}
// Encode the exact i64 bit pattern as signed LEB128 without a signed
// right-shift or implementation-defined unsigned-to-signed conversion.
inline void symbolic_i64(Bytes& b,View text){
    std::uint64_t bits=0;
    for(char c:text)bits=bits*10u+static_cast<unsigned>(c-'0');
    byte(b,0x42);
    for(;;){
        const auto part=static_cast<unsigned>(bits&127u);
        const bool negative=(bits>>63)!=0;
        bits=(bits>>7)|(negative?(~std::uint64_t{0}<<57):0);
        const bool done=(bits==0&&!(part&64u))||(bits==~std::uint64_t{0}&&(part&64u));
        byte(b,part|(done?0:128));if(done)break;
    }
}
inline void emit_symbolic(Bytes& b,const SymbolicPlan& p){
    if(p.kind!=Kind::u64)throw std::logic_error("symbolic WASM width");
    const auto visit=[&](const auto& self,std::size_t i)->void{
        const auto& n=p.nodes.at(i);
        if(n.op==SymbolicOp::literal){symbolic_i64(b,n.literal);return;}
        if(n.op==SymbolicOp::slot){get(b,n.a);return;}
        self(self,n.a);self(self,n.b);byte(b,n.op==SymbolicOp::add?0x7c:0x7e);
    };
    visit(visit,p.nodes.size()-1);
}
inline void emit_expr(Bytes& b,const RangeProof& proof,const WasmFrame& frame,const std::vector<std::size_t>& indices,const Module& m,const Function& f,const Expression& e,int i,bool optimize){
    if(optimize){
        const auto plan=symbolic_plan(f,e,i);
        if(plan){emit_symbolic(b,plan);return;}
        const auto c=constant(e,i);
        if(c.kind==Kind::number){f64(b,c.number);return;}
        if(c.kind==Kind::truth){byte(b,0x41);byte(b,c.truth?1:0);return;}
    }
    const auto& n=e.nodes[static_cast<std::size_t>(i)];
    const auto arg=[&](int j){emit_expr(b,proof,frame,indices,m,f,e,n.args[j],optimize);};
    if(optimize){
        const int selected=selected_child(e,n);
        if(selected>=0){arg(selected);return;}
    }
    switch(n.op){
    case ExprOp::literal:f64(b,decimal(token(e,n)));return;
    case ExprOp::truth:byte(b,0x41);byte(b,token(e,n)=="true"?1:0);return;
    case ExprOp::name:get(b,local_index(f,token(e,n)));return;
    case ExprOp::positive:arg(0);return;
    case ExprOp::rounding:arg(0);byte(b,token(e,n)=="floor"?0x9c:0x9b);return;
    case ExprOp::heap_alloc:{
        const auto scratch=f.inputs.size()+f.locals.size();
        arg(0);byte(b,0x21);uleb(b,scratch);
        get(b,scratch);f64(b,1048576.);byte(b,0x65);wasm_check(b);
        wasm_natural(b,scratch);
        f64(b,static_cast<double>(frame.offsets.at(length_slot(f,token(e,n)))));
        append(b,Bytes{0xab,0x41,0});get(b,scratch);
        append(b,Bytes{0xab,0x41,3,0x74,0xfc,11,0}); // memory.fill(base,0,count*8)
        get(b,scratch);return;
    }
    case ExprOp::heap_store:
        arg(0);wasm_address(b,f,frame,token(e,n),proof.bounds.count(&n)!=0);arg(1);
        append(b,Bytes{0x39,3,0});f64(b,0.);return;
    case ExprOp::heap_length:case ExprOp::heap_move:case ExprOp::heap_borrow:case ExprOp::heap_borrow_mut:
        get(b,length_slot(f,token(e,n)));return;
    case ExprOp::heap_endborrow:case ExprOp::heap_release:f64(b,0.);return;
    case ExprOp::heap_scan:case ExprOp::heap_text_alloc:case ExprOp::heap_text_move:
    case ExprOp::heap_text_borrow:case ExprOp::heap_text_borrow_mut:
        throw std::runtime_error("heap text and scan require native LLVM output");
    case ExprOp::heap_resize:{
        const auto slot=length_slot(f,token(e,n)),scratch=f.inputs.size()+f.locals.size();
        arg(0);byte(b,0x21);uleb(b,scratch);
        get(b,scratch);f64(b,1048576.);byte(b,0x65);wasm_check(b);
        wasm_natural(b,scratch);
        // Storage is reserved for the entire lifetime. On growth clear
        // the exposed suffix, even when re-growing a previously shrunk view.
        get(b,slot);get(b,scratch);append(b,Bytes{0x63,0x04,0x40});
        get(b,slot);wasm_address(b,f,frame,token(e,n),true);
        append(b,Bytes{0x41,0});
        get(b,scratch);get(b,slot);append(b,Bytes{0xa1,0xab,0x41,3,0x74,0xfc,11,0,0x0b});
        get(b,scratch);byte(b,0x22);uleb(b,slot);return;
    }
    case ExprOp::fold:{
        // Three dedicated f64 scratch locals follow the lookup scratch.
        // Source operands cannot recursively contain a fold; a called
        // recipe has its own separate frame.
        const auto count=f.inputs.size()+f.locals.size()+1,index=count+1,acc=count+2;
        arg(0);byte(b,0x21);uleb(b,count);
        get(b,count);f64(b,0.);byte(b,0x66);
        get(b,count);f64(b,static_cast<double>(fold_limit));byte(b,0x65);byte(b,0x71);
        get(b,count);get(b,count);byte(b,0x9d);byte(b,0x61);byte(b,0x71);
        append(b,Bytes{0x04,0x40,0x05,0,0x0b});
        arg(1);byte(b,0x21);uleb(b,acc);
        for(int j=2;j<n.argc;++j){arg(j);byte(b,0x21);uleb(b,acc+static_cast<std::size_t>(j-1));}
        f64(b,0.);byte(b,0x21);uleb(b,index);
        append(b,Bytes{0x02,0x40,0x03,0x40});
        get(b,index);get(b,count);byte(b,0x66);append(b,Bytes{0x0d,1});
        get(b,acc);get(b,index);
        for(int j=2;j<n.argc;++j)get(b,acc+static_cast<std::size_t>(j-1));
        const auto target=indices.at(m.find(token(e,n)));
        if(!target)throw std::logic_error("missing fold target");
        call(b,target);byte(b,0x21);uleb(b,acc);
        get(b,index);f64(b,1.);byte(b,0xa0);byte(b,0x21);uleb(b,index);
        append(b,Bytes{0x0c,0,0x0b,0x0b});get(b,acc);return;
    }
    case ExprOp::dimension:{
        const auto scratch=f.inputs.size()+f.locals.size();
        arg(0);byte(b,0x21);uleb(b,scratch);
        get(b,scratch);f64(b,1.);byte(b,0x66);wasm_check(b);
        get(b,scratch);f64(b,1048576.);byte(b,0x65);wasm_check(b);
        wasm_natural(b,scratch);get(b,scratch);return;
    }
    case ExprOp::checked_count:{
        if(proof.bounds.count(&n)){arg(0);return;}
        const auto scratch=f.inputs.size()+f.locals.size();
        arg(0);byte(b,0x21);uleb(b,scratch);
        get(b,scratch);f64(b,0.);byte(b,0x66); // >= 0
        get(b,scratch);
        if(n.argc==2){arg(1);byte(b,0x63);} // < captured extent
        else{f64(b,decimal(token(e,n)));byte(b,0x65);} // <= capacity
        byte(b,0x71);
        get(b,scratch);get(b,scratch);byte(b,0x9d);byte(b,0x61); // == trunc
        byte(b,0x71);byte(b,0x04);byte(b,0x40);byte(b,0x05);byte(b,0);byte(b,0x0b);
        get(b,scratch);return;
    }
    case ExprOp::lookup:{
        if(has_heap(f,token(e,n))){
            arg(0);wasm_address(b,f,frame,token(e,n),proof.bounds.count(&n)!=0);append(b,Bytes{0x2b,3,0});return;
        }
        const auto slots=numeric_slots(f,token(e,n));
        if(slots.empty()&&!has_length(f,token(e,n)))throw std::logic_error("missing lookup slots");
        const auto scratch=f.inputs.size()+f.locals.size();
        arg(0);byte(b,0x21);uleb(b,scratch);
        if(has_length(f,token(e,n))){
            get(b,scratch);get(b,length_slot(f,token(e,n)));byte(b,0x63); // index < length
            byte(b,0x04);byte(b,0x40);byte(b,0x05);byte(b,0);byte(b,0x0b);
        }
        if(has_fill(f,token(e,n))){
            get(b,scratch);f64(b,0.);byte(b,0x66);
            get(b,scratch);get(b,scratch);byte(b,0x9d);byte(b,0x61);
            byte(b,0x71);byte(b,0x04);byte(b,0x40);byte(b,0x05);byte(b,0);byte(b,0x0b);
            get(b,fill_slot(f,token(e,n)));return;
        }
        for(std::size_t j=0;j<slots.size();++j){
            get(b,scratch);f64(b,static_cast<double>(j));byte(b,0x61);
            byte(b,0x04);byte(b,0x7c);get(b,slots[j]);byte(b,0x05);
        }
        byte(b,0); // unreachable: invalid fractional, negative or out-of-range index
        for(std::size_t j=0;j<slots.size();++j)byte(b,0x0b);
        return;
    }
    case ExprOp::foreign:throw std::runtime_error("foreign recipes require native LLVM linking");
    case ExprOp::word:{
        const auto key=token(e,n);
        const auto scratch=f.inputs.size()+f.locals.size();
        if(key=="pack64"){
            for(int j=0;j<2;++j){
                arg(j);byte(b,0x21);uleb(b,scratch);wasm_natural(b,scratch);
                get(b,scratch);append(b,Bytes{0xab,0xad}); // i32.trunc_f64_u, i64.extend_i32_u
                if(!j)append(b,Bytes{0x42,32,0x86}); // i64.shl
            }
            byte(b,0x84);return; // i64.or
        }
        if(key=="lo32"||key=="hi32"){
            arg(0);
            if(key=="hi32")append(b,Bytes{0x42,32,0x88});
            append(b,Bytes{0xa7,0xb8});return;
        }
        if(e.types.kinds[i]==Kind::u64){
            arg(0);arg(1);
            byte(b,key=="and64"?0x83:key=="or64"?0x84:key=="xor64"?0x85:
                   key=="shl64"?0x86:key=="shr64"?0x88:key=="rotl64"?0x89:0x82);
            return;
        }
        for(int j=0;j<2;++j){
            arg(j);byte(b,0x21);uleb(b,scratch);wasm_natural(b,scratch);
            // trunc_u traps above UINT32_MAX, after integrality validation.
            get(b,scratch);byte(b,0xab);
        }
        const auto name=token(e,n);
        byte(b,name=="add32"?0x6a:name=="sub32"?0x6b:name=="mul32"?0x6c:
               name=="and32"?0x71:name=="or32"?0x72:name=="xor32"?0x73:0x77);
        byte(b,0xb8);return;
    }
    case ExprOp::call:
        for(int j=0;j<n.argc;++j)arg(j);
        if(token(e,n)=="abs")byte(b,0x99);
        else if(token(e,n)=="root"){byte(b,0x9f);call(b,0);}
        else{
            const auto target=indices.at(m.find(token(e,n)));
            if(!target)throw std::logic_error("missing WASM call target");
            call(b,target);
        }
        return;
    case ExprOp::choose:
        arg(0);byte(b,0x04);byte(b,type(e.types.kinds[i]));arg(1);byte(b,0x05);arg(2);byte(b,0x0b);return;
    case ExprOp::logical_and:case ExprOp::logical_or:
        arg(0);byte(b,0x04);byte(b,0x7f);
        if(n.op==ExprOp::logical_and)arg(1);else {byte(b,0x41);byte(b,1);}
        byte(b,0x05);
        if(n.op==ExprOp::logical_or)arg(1);else {byte(b,0x41);byte(b,0);}
        byte(b,0x0b);return;
    default:break;
    }
    if(n.argc>0&&e.types.kinds[n.args[0]]==Kind::u64){
        if(n.op==ExprOp::neg){append(b,Bytes{0x42,0});arg(0);byte(b,0x7d);return;}
        arg(0);arg(1);
        unsigned op=0;
        switch(n.op){
        case ExprOp::add:op=0x7c;break;case ExprOp::sub:op=0x7d;break;
        case ExprOp::mul:op=0x7e;break;case ExprOp::div:op=0x80;break;
        case ExprOp::eq:op=0x51;break;case ExprOp::ne:op=0x52;break;
        case ExprOp::lt:op=0x54;break;case ExprOp::gt:op=0x56;break;
        case ExprOp::le:op=0x58;break;case ExprOp::ge:op=0x5a;break;
        default:throw std::logic_error("u64 WASM operation");
        }
        byte(b,op);return;
    }
    for(int j=0;j<n.argc;++j)arg(j);
    unsigned op=0;bool checked=false;
    switch(n.op){
    case ExprOp::add:op=0xa0;checked=true;break;
    case ExprOp::sub:op=0xa1;checked=true;break;
    case ExprOp::mul:op=0xa2;checked=true;break;
    case ExprOp::div:op=0xa3;checked=true;break;
    case ExprOp::neg:op=0x9a;break;
    case ExprOp::logical_not:op=0x45;break;
    case ExprOp::eq:op=e.types.kinds[n.args[0]]==Kind::truth?0x46:0x61;break;
    case ExprOp::ne:op=e.types.kinds[n.args[0]]==Kind::truth?0x47:0x62;break;
    case ExprOp::lt:op=0x63;break;case ExprOp::gt:op=0x64;break;
    case ExprOp::le:op=0x65;break;case ExprOp::ge:op=0x66;break;
    default:throw std::runtime_error("unknown typed operation");
    }
    byte(b,op);if(checked&&!proof.finite.count(&n))call(b,0);
}
inline void wasm_name(Bytes& out,View name){
    uleb(out,name.size());
    out.insert(out.end(),name.begin(),name.end());
}
// Standard WebAssembly name subsections. No source contents or paths.
inline void debug_names(Bytes& result,const Module& m,const std::vector<std::size_t>& indices,std::size_t count){
    Bytes section_data,names,locals;
    wasm_name(section_data,"name");
    uleb(names,count);uleb(names,0);wasm_name(names,"finite_check");
    uleb(locals,count-1);
    for(std::size_t i=0;i<indices.size();++i)if(indices[i]){
        const auto& f=m.functions[i];
        uleb(names,indices[i]);
        wasm_name(names,f.name+"@unit"+std::to_string(f.unit)+"_line"+std::to_string(f.line));
        uleb(locals,indices[i]);uleb(locals,f.inputs.size()+f.locals.size());
        std::size_t slot=0;
        for(const auto& input:f.inputs){uleb(locals,slot++);wasm_name(locals,input.name);}
        for(const auto& local:f.locals){uleb(locals,slot++);wasm_name(locals,local.symbol.name);}
    }
    section(section_data,1,names);section(section_data,2,locals);
    section(result,0,section_data);
}
// A conservative binary64 magnitude proof for a straight-line unary
// expression. Every intermediate is bounded by 2^exponent, including
// subtractions and negative values. The guard is checked before each pair.
// No division, calls (including root), eager locals or truth operations.
inline int owned_bound(const Function& f,const Expression& e,const std::vector<int>& locals){
    int exponents[64]{};
    for(std::size_t i=0;i<e.nodes.size();++i){
        const auto& n=e.nodes[i];int bound=0;
        if(e.types.kinds[i]!=Kind::number)return 2048;
        switch(n.op){
        case ExprOp::name:{
            const auto slot=local_index(f,token(e,n));
            if(slot>=locals.size())return 2048;
            bound=locals[slot];break;
        }
        case ExprOp::literal:(void)std::frexp(std::abs(decimal(token(e,n))),&bound);break;
        case ExprOp::positive:case ExprOp::neg:bound=exponents[n.args[0]];break;
        case ExprOp::add:case ExprOp::sub:bound=std::max(exponents[n.args[0]],exponents[n.args[1]])+1;break;
        case ExprOp::mul:bound=exponents[n.args[0]]+exponents[n.args[1]];break;
        case ExprOp::call:
            if(token(e,n)!="abs")return 2048;
            bound=exponents[n.args[0]];break;
        default:return 2048;
        }
        if(bound>1023)return 2048;
        exponents[i]=std::max(-1074,bound);
    }
    return exponents[e.nodes.size()-1];
}
inline bool owned_pair_eligible(const Function& f){
    if(structured(f))return false;
    if(f.inputs.size()!=1||f.inputs[0].type!=Kind::number||f.result!=Kind::number)return false;
    std::vector<int> bounds{128};
    for(const auto& local:f.locals){
        if(local.symbol.type!=Kind::number)return false;
        const auto b=owned_bound(f,local.expr,bounds);
        if(b>1023)return false;
        bounds.push_back(b);
    }
    return owned_bound(f,f.returns,bounds)<=1023;
}
inline void owned_simd(Bytes& b,unsigned op){byte(b,0xfd);uleb(b,op);}
inline void owned_pair_expr(Bytes& b,const Function& f,const Expression& e,int i){
    const auto& n=e.nodes[static_cast<std::size_t>(i)];
    if(n.op==ExprOp::name){get(b,2+local_index(f,token(e,n)));return;}
    if(n.op==ExprOp::literal){f64(b,decimal(token(e,n)));owned_simd(b,20);return;}
    owned_pair_expr(b,f,e,n.args[0]);
    if(n.op==ExprOp::positive)return;
    if(n.op==ExprOp::neg){owned_simd(b,237);return;}
    if(n.op==ExprOp::call&&token(e,n)=="abs"){owned_simd(b,236);return;}
    owned_pair_expr(b,f,e,n.args[1]);
    switch(n.op){
    case ExprOp::add:owned_simd(b,240);return;
    case ExprOp::sub:owned_simd(b,241);return;
    case ExprOp::mul:owned_simd(b,242);return;
    default:throw std::runtime_error("invalid owned SIMD expression");
    }
}
inline void emit_owned_pairs(Bytes& body,const Function& f){
    // Count and cursor already exist as locals 0 and 1; local 2 is v128.
    // Break to checked scalar remainder at the first unproven pair.
    append(body,Bytes{0x02,0x40,0x03,0x40}); // block; loop
    get(body,0);append(body,Bytes{0x41,2,0x49,0x0d,1}); // count <u 2
    get(body,1);owned_simd(body,0);append(body,Bytes{3,0,0x21,2}); // v128.load, align 8
    get(body,2);owned_simd(body,236); // f64x2.abs
    f64(body,std::ldexp(1.,128));owned_simd(body,20);
    owned_simd(body,75);owned_simd(body,195); // f64x2.le; i64x2.all_true
    append(body,Bytes{0x45,0x0d,1}); // if either lane invalid, leave pair untouched
    for(std::size_t j=0;j<f.locals.size();++j){
        const auto& e=f.locals[j].expr;
        owned_pair_expr(body,f,e,static_cast<int>(e.nodes.size()-1));
        byte(body,0x21);uleb(body,3+j);
    }
    get(body,1);
    owned_pair_expr(body,f,f.returns,static_cast<int>(f.returns.nodes.size()-1));
    owned_simd(body,11);append(body,Bytes{3,0}); // v128.store, align 8
    get(body,1);append(body,Bytes{0x41,16,0x6a,0x21,1});
    get(body,0);append(body,Bytes{0x41,2,0x6b,0x21,0,0x0c,0});
    append(body,Bytes{0x0b,0x0b});
}
inline Bytes emit_wasm_exports(const Module& m,const std::vector<std::size_t>& roots,bool optimize,bool debug=false,bool batch=false,bool owned_vector=false){
    const auto keep=reachable(m,roots,optimize);
    for(std::size_t i=0;i<keep.size();++i)if(keep[i]&&has_exact_words(m.functions[i],Kind::u128))
        throw std::runtime_error("u128 requires native LLVM; use u64 on WASM");
    std::vector<WasmFrame> frames(m.functions.size());
    std::size_t arena=0;
    if(uses_heap(m)){
        if(batch)throw std::runtime_error("owned batch memory cannot contain heap recipes");
        for(std::size_t i=0;i<keep.size();++i)if(keep[i]){
            frames[i]=plan_frame(m,m.functions[i],frames,optimize);
            arena=std::max(arena,frames[i].end);
        }
        arena=std::max<std::size_t>(arena,1);
    }
    std::vector<std::size_t> indices(m.functions.size(),0);
    std::size_t count=1; // index zero is the finite-check helper
    for(std::size_t i=0;i<keep.size();++i)if(keep[i])indices[i]=count++;
    Bytes result{0,0x61,0x73,0x6d,1,0,0,0};
    // Intern identical signatures. Internal finite-check helper index zero.
    std::vector<Bytes> signatures{{0x60,1,0x7c,1,0x7c}};
    const auto total=count+(batch?roots.size():0);
    Bytes functions;uleb(functions,total);uleb(functions,0);
    for(std::size_t fi=0;fi<m.functions.size();++fi){
        if(!keep[fi])continue;
        const auto& f=m.functions[fi];
        Bytes sig{0x60};uleb(sig,f.inputs.size());
        for(const auto& p:f.inputs)byte(sig,type(p.type));
        byte(sig,1);byte(sig,type(f.result));
        auto it=std::find(signatures.begin(),signatures.end(),sig);
        if(!optimize||it==signatures.end()){uleb(functions,signatures.size());signatures.push_back(std::move(sig));}
        else uleb(functions,static_cast<std::size_t>(it-signatures.begin()));
    }
    if(batch){
        for(auto i:roots){
            const auto& f=m.functions[i];
            if(f.inputs.size()!=1||f.inputs[0].type!=Kind::number||f.result!=Kind::number)
                throw std::runtime_error("batch needs unary number exports");
            uleb(functions,signatures.size());
        }
        signatures.push_back(Bytes{0x60,1,0x7f,0}); // (count: i32) -> void
    }
    Bytes types;uleb(types,signatures.size());for(const auto& s:signatures)append(types,s);
    section(result,1,types);section(result,3,functions);
    if(batch){
        Bytes memory{1,1,0};uleb(memory,128); // private module, 0 to 8 MiB
        section(result,5,memory);
    }else if(arena){
        const auto pages=(arena+65535)/65536;
        Bytes memory{1,1};uleb(memory,pages);uleb(memory,pages);
        section(result,5,memory);
    }
    Bytes exports;uleb(exports,roots.size()+(batch?1:0));
    if(batch){wasm_name(exports,"__memory");byte(exports,2);uleb(exports,0);}
    std::size_t wrapper=count;
    for(auto i:roots){const auto& name=m.functions[i].name;uleb(exports,name.size());
        for(unsigned char c:name)byte(exports,c);
        byte(exports,0);uleb(exports,batch?wrapper++:indices.at(i));}
    section(result,7,exports);
    Bytes code;uleb(code,total);
    Bytes check{0};get(check,0);byte(check,0x99);f64(check,std::numeric_limits<double>::max());
    append(check,Bytes{0x65,0x04,0x40,0x05,0x00,0x0b});get(check,0);byte(check,0x0b);sized(code,check);
    for(std::size_t fi=0;fi<m.functions.size();++fi){
        if(!keep[fi])continue;
        const auto& f=m.functions[fi];Bytes body;
        const auto has_lookup=[](const Expression& e){
            for(const auto& n:e.nodes)if(n.op==ExprOp::word||n.op==ExprOp::lookup||n.op==ExprOp::checked_count)return true;
            return false;
        };
        const auto has_fold=[](const Expression& e){
            for(const auto& n:e.nodes)if(n.op==ExprOp::fold)return true;
            return false;
        };
        bool scratch=uses_heap(f)||has_lookup(f.returns),fold=has_fold(f.returns);
        for(const auto& l:f.locals){if(has_lookup(l.expr))scratch=true;if(has_fold(l.expr))fold=true;}
        const unsigned scratch_count=fold?8u:scratch?1u:0u;
        bool affine=false;
        if(optimize)for(std::size_t i=0;i<f.locals.size();++i){
            const auto loop=symbolic_loop(f,i);
            if(loop.delta&&!loop.additive)affine=true;
        }
        const auto word_scratch=f.inputs.size()+f.locals.size()+scratch_count;
        uleb(body,f.locals.size()+(scratch_count?1u:0u)+(affine?1u:0u));
        for(const auto& l:f.locals){byte(body,1);byte(body,type(l.symbol.type));}
        if(scratch_count){uleb(body,scratch_count);byte(body,0x7c);}
        if(affine){uleb(body,3);byte(body,0x7e);}
        const RangeProof proof(f,optimize);
        // Only exported functions can receive unchecked values from the host.
        if(!optimize||std::find(roots.begin(),roots.end(),fi)!=roots.end()){
            for(std::size_t i=0;i<f.inputs.size();++i){
                if(f.inputs[i].type==Kind::u64)continue; // every i64 bit pattern valid
                get(body,i);
                if(f.inputs[i].type==Kind::number){call(body,0);byte(body,0x1a);}
                else append(body,Bytes{0x41,1,0x4b,0x04,0x40,0,0x0b});
            }
        }
        for(std::size_t i=0;i<f.locals.size();++i){
            const auto& l=f.locals[i];
            const auto& e=l.expr;
            const auto slot=f.inputs.size()+i;
            if(l.flow==Flow::alternate){byte(body,0x05);continue;}
            if(l.flow==Flow::join){byte(body,0x0b);continue;}
            if(l.flow==Flow::finish){
                append(body,Bytes{0x0c,0,0x0b,0x0b});continue;
            }
            emit_expr(body,proof,frames[fi],indices,m,f,e,static_cast<int>(e.nodes.size()-1),optimize);
            if(l.flow==Flow::exit){byte(body,0x0f);continue;}
            if(l.flow==Flow::branch){append(body,Bytes{0x04,0x40});continue;}
            byte(body,0x21);uleb(body,l.flow==Flow::assign?l.operand:slot);
            if(l.flow==Flow::repeat){
                get(body,slot);f64(body,0.);byte(body,0x66);
                get(body,slot);f64(body,static_cast<double>(l.operand));byte(body,0x65);byte(body,0x71);
                get(body,slot);get(body,slot);append(body,Bytes{0x9d,0x61,0x71,0x04,0x40,0x05,0,0x0b});
                if(optimize){
                    const auto series=polynomial_sum(f,i);
                    if(series){
                        const auto load_trip_count=[&](){get(body,slot);byte(body,0xb1);};
                        const auto choose=[&](std::size_t k){
                            load_trip_count();
                            for(std::size_t j=1;j<k;++j){
                                load_trip_count();symbolic_i64(body,std::to_string(j));append(body,Bytes{0x7d,0x7e});
                            }
                            if(k>1){symbolic_i64(body,k==2?"2":k==3?"6":"24");byte(body,0x80);}
                        };
                        get(body,series.accumulator);
                        for(std::size_t j=0;j<series.differences.size();++j){
                            emit_symbolic(body,series.differences[j]);choose(j+1);append(body,Bytes{0x7e,0x7c});
                        }
                        byte(body,0x21);uleb(body,series.accumulator);
                        get(body,series.index);emit_symbolic(body,series.stride);load_trip_count();
                        append(body,Bytes{0x7e,0x7c,0x21});uleb(body,series.index);
                        i+=3;continue;
                    }
                    const auto loop=symbolic_loop(f,i);
                    if(loop.delta){
                        if(loop.additive){
                            get(body,loop.target);emit_symbolic(body,loop.delta);
                            get(body,slot);byte(body,0xb1); // checked count
                            append(body,Bytes{0x7e,0x7c,0x21});uleb(body,loop.target);
                        }else{
                            const auto a=word_scratch,b=a+1,n=a+2;
                            const auto set=[&](std::size_t local){byte(body,0x21);uleb(body,local);};
                            emit_symbolic(body,loop.multiplier);set(a);
                            emit_symbolic(body,loop.delta);set(b);
                            get(body,slot);byte(body,0xb1);set(n);
                            append(body,Bytes{0x02,0x40,0x03,0x40}); // block, loop
                            get(body,n);append(body,Bytes{0x50,0x0d,1}); // zero => exit
                            get(body,n);append(body,Bytes{0x42,1,0x83,0x50,0x45,0x04,0x40});
                            get(body,a);get(body,loop.target);byte(body,0x7e);
                            get(body,b);byte(body,0x7c);set(loop.target);byte(body,0x0b);
                            get(body,a);get(body,b);byte(body,0x7e);get(body,b);byte(body,0x7c);set(b);
                            get(body,a);get(body,a);byte(body,0x7e);set(a);
                            get(body,n);append(body,Bytes{0x42,1,0x88});set(n);
                            append(body,Bytes{0x0c,0,0x0b,0x0b});
                        }
                        i+=2;continue;
                    }
                }
                const auto closed=proof.collapsed.find(i);
                if(closed!=proof.collapsed.end()){
                    const auto target=f.locals[i+1].operand;
                    get(body,slot);f64(body,0.);append(body,Bytes{0x62,0x04,0x40});
                    get(body,target);get(body,slot);f64(body,closed->second);
                    append(body,Bytes{0xa2,0xa0,0x21});uleb(body,target);byte(body,0x0b);
                    i+=2;continue;
                }
                append(body,Bytes{0x02,0x40,0x03,0x40});
                get(body,slot);f64(body,0.);append(body,Bytes{0x61,0x0d,1});
                get(body,slot);f64(body,1.);append(body,Bytes{0xa1,0x21});uleb(body,slot);
            }
        }
        emit_expr(body,proof,frames[fi],indices,m,f,f.returns,static_cast<int>(f.returns.nodes.size()-1),optimize);
        byte(body,0x0b);sized(code,body);
    }
    if(batch)for(auto i:roots){
        // local 0 is the remaining count, local 1 the byte cursor.
        // The host owns the memory and grows it before each synchronous call.
        const bool pair=owned_vector&&owned_pair_eligible(m.functions[i]);
        Bytes body=pair?Bytes{2,1,0x7f}:Bytes{1,1,0x7f};
        if(pair){uleb(body,1+m.functions[i].locals.size());byte(body,0x7b);emit_owned_pairs(body,m.functions[i]);}
        get(body,0);append(body,Bytes{0x45,0x04,0x40,0x0f,0x0b}); // empty
        append(body,Bytes{0x03,0x40}); // loop
        get(body,1);get(body,1);
        append(body,Bytes{0x2b,3,0}); // f64.load
        call(body,indices.at(i));
        append(body,Bytes{0x39,3,0}); // f64.store
        get(body,1);append(body,Bytes{0x41,8,0x6a,0x21,1});
        get(body,0);append(body,Bytes{0x41,1,0x6b,0x22,0,0x0d,0});
        append(body,Bytes{0x0b,0x0b});sized(code,body);
    }
    section(result,10,code);
    if(debug)debug_names(result,m,indices,count);
    return result;
}
inline Bytes emit_wasm(const Module& m,bool optimize=true){
    return emit_wasm_exports(m,m.exports,optimize);
}
}
