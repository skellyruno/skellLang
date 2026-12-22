#pragma once
// Checked native CPU lowering. No Python, C++ source translation or fast-math.
#include "rune_wasm.h"
#include "fold_interval.h"
#include <iomanip>
#include <future>
#include <thread>
#include <array>
#include <map>

namespace skell {
inline std::string llvm_type(Kind k){return k==Kind::number?"double":k==Kind::u64?"i64":k==Kind::u128?"i128":"i32";}
inline std::string llvm_number(double x){
    std::uint64_t bits=0;std::memcpy(&bits,&x,8);
    // LLVM requires all sixteen hexadecimal digits, including leading zeros.
    std::string out="0x0000000000000000";
    for(std::size_t i=out.size();i>2;--i){
        out[i-1]="0123456789ABCDEF"[bits&15];
        bits>>=4;
    }
    return out;
}
struct LLVMFunction {
    const Module& module;
    const Function& function;
    bool optimize;
    RangeProof ranges;
    bool proven=false,guarded=false,interval_body=false;
    bool defer_update=false;
    const std::vector<unsigned char>* fold_proof=nullptr;
    // Trace constant-index scratch reads back to their last writers.
    // Every eager computation must contribute to the returned number.
    // Reject even one dead store, dynamic index, alias or masking operator.
    bool scratch_result_check() const{
        if(!optimize||ranges.stack_cells.empty()||function.result!=Kind::number)return false;
        for(const auto& input:function.inputs)if(input.type!=Kind::number)return false;
        std::vector<bool> used(function.inputs.size()+function.locals.size(),false);
        using Cell=std::pair<std::string,double>;
        std::set<Cell> needed;
        const auto trace=[&](const Expression& e){
            // Visit the store before any reads in its right hand side.
            for(auto it=e.nodes.rbegin();it!=e.nodes.rend();++it){
                const auto& n=*it;
                switch(n.op){
                case ExprOp::literal:case ExprOp::positive:case ExprOp::neg:
                case ExprOp::add:case ExprOp::sub:case ExprOp::mul:break;
                case ExprOp::name:used.at(local_index(function,token(e,n)))=true;break;
                case ExprOp::heap_alloc:
                    if(&n!=&e.nodes.back()||!ranges.stack_cells.count(&n)||
                       e.nodes.at(n.args[0]).op!=ExprOp::literal)return false;
                    break;
                case ExprOp::heap_store:case ExprOp::lookup:{
                    const auto& index=e.nodes.at(n.args[0]);
                    if(index.op!=ExprOp::literal||!ranges.bounds.count(&n))return false;
                    const Cell cell{std::string(token(e,n)),decimal(token(e,index))};
                    if(n.op==ExprOp::lookup)needed.insert(cell);
                    else if(&n!=&e.nodes.back()||!needed.erase(cell))return false;
                    break;
                }
                default:return false;
                }
            }
            return true;
        };
        if(!trace(function.returns))return false;
        for(std::size_t k=function.locals.size();k>0;--k){
            const auto& l=function.locals[k-1];
            if(l.flow!=Flow::value)return false;
            const auto op=l.expr.nodes.back().op;
            if(op!=ExprOp::heap_alloc&&op!=ExprOp::heap_store&&!used[function.inputs.size()+k-1])return false;
            if(!trace(l.expr))return false;
        }
        if(!needed.empty())return false;
        for(std::size_t i=0;i<function.inputs.size();++i)if(!used[i])return false;
        return true;
    }
    // A terminal pure loop returning its only updated state can check once
    // on exit. Every iteration must consume the old state through operations
    // that cannot turn an infinity or NaN into a finite value.
    bool terminal_update(std::size_t pc) const{
        if(!optimize||pc==0||pc+2!=function.locals.size()||
           function.result!=Kind::number||function.returns.nodes.size()!=1||
           function.locals[pc-1].flow!=Flow::repeat||
           function.locals[pc+1].flow!=Flow::finish)return false;
        const auto& change=function.locals[pc];
        const auto& ret=function.returns.nodes.front();
        if(change.flow!=Flow::assign||ret.op!=ExprOp::name||
           local_index(function,token(function.returns,ret))!=change.operand||
           counters.count(change.operand))return false;
        bool recurrent=false;
        for(const auto& n:change.expr.nodes){
            switch(n.op){
            case ExprOp::name:
                if(local_index(function,token(change.expr,n))==change.operand)recurrent=true;
                break;
            case ExprOp::literal:case ExprOp::positive:case ExprOp::neg:
            case ExprOp::add:case ExprOp::sub:case ExprOp::mul:break;
            default:return false;
            }
        }
        return recurrent;
    }
    std::set<std::size_t> counters;
    std::string code;
    std::vector<std::string> locals;
    struct Owner {std::string pointer,length,bytes;};
    std::map<std::string,Owner> heap;
    std::vector<std::string> allocations;
    unsigned next=0,labels=0;
    std::string block="entry",active_owner;

    LLVMFunction(const Module& m,const Function& f,bool opt):module(m),function(f),optimize(opt),ranges(f,opt){}
    void line(const std::string& s){code+="  "+s+"\n";}
    std::string instruction(const std::string& rhs){
        const auto name="%v"+std::to_string(next++);
        line(name+" = "+rhs);return name;
    }
    std::string label(){return "b"+std::to_string(labels++);}
    void enter(const std::string& name){block=name;code+=name+":\n";}
    std::string boolean(const std::string& v){return instruction("zext i1 "+v+" to i32");}
    std::string finite(const std::string& v){if(proven)return v;return instruction("call double @skell_checked_number(double "+v+")");}
    void require(const std::string& valid){
        const auto good=label(),bad=label();
        line("br i1 "+valid+", label %"+good+", label %"+bad);
        enter(bad);line("call void @llvm.trap()");line("unreachable");
        enter(good);
    }
    std::string checked_integer(const std::string& value,const std::string& limit,bool inclusive,
                                bool fits_signed=false){
        const auto lower=instruction("fcmp oge double "+value+", "+llvm_number(0.));
        const auto upper=instruction(std::string(inclusive?"fcmp ole double ":"fcmp olt double ")+value+", "+limit);
        const auto trunc=instruction("call double @llvm.trunc.f64(double "+value+")");
        const auto integral=instruction("fcmp oeq double "+value+", "+trunc);
        const auto range=instruction("and i1 "+lower+", "+upper);
        require(instruction("and i1 "+range+", "+integral));
        // Conversion is dominated by a proven nonnegative integral range.
        // Bounded trip counts fit signed i64. Avoid the extra high-bit
        // conversion sequence on targets lacking unsigned conversion.
        return instruction(std::string(fits_signed?"fptosi double ":"fptoui double ")+value+" to i64");
    }
    // Keep an integer shadow only for side-effect-free, exact recurrences.
    // Scalar reads still see the original double (including signed zero).
    bool integral(const Expression& e,int i) const{
        const auto& n=e.nodes[i];
        if(n.op==ExprOp::literal){
            const auto x=decimal(token(e,n));
            return exact_range(x,x).known();
        }
        if(n.op==ExprOp::name)return counters.count(local_index(function,token(e,n)))!=0;
        if(n.op==ExprOp::checked_count)return ranges.bounds.count(&n)&&integral(e,n.args[0]);
        return ranges.finite.count(&n)&&integral(e,n.args[0])&&integral(e,n.args[1]);
    }
    void find_counters(){
        if(!optimize||ranges.bounds.empty())return;
        for(std::size_t i=0;i<function.locals.size();++i){
            const auto& l=function.locals[i];
            if(l.flow==Flow::variable&&l.expr.nodes.back().op==ExprOp::literal&&
               integral(l.expr,static_cast<int>(l.expr.nodes.size()-1)))counters.insert(i+function.inputs.size());
        }
        // Reject dependent counters transitively, regardless of source order.
        std::size_t previous;
        do{
            previous=counters.size();
            for(const auto& l:function.locals)if(l.flow==Flow::assign&&counters.count(l.operand)&&
               !integral(l.expr,static_cast<int>(l.expr.nodes.size()-1)))counters.erase(l.operand);
        }while(previous!=counters.size());
    }
    std::string integer_expr(const Expression& e,int i){
        const auto& n=e.nodes[i];
        if(n.op==ExprOp::literal)return std::to_string(static_cast<std::int64_t>(decimal(token(e,n))));
        if(n.op==ExprOp::name)return instruction("load i64, ptr %idx"+std::to_string(local_index(function,token(e,n))));
        const auto a=integer_expr(e,n.args[0]);
        if(n.op==ExprOp::checked_count)return a;
        const auto b=integer_expr(e,n.args[1]);
        const std::string op=n.op==ExprOp::add?"add":n.op==ExprOp::sub?"sub":"mul";
        return instruction(op+" nsw i64 "+a+", "+b);
    }
    std::string heap_address(const Expression& e,const ExprNode& node){
        const auto name=token(e,node);
        const auto& owner=heap.at(std::string(name));
        std::string offset;
        if(ranges.bounds.count(&node)&&integral(e,node.args[0]))offset=integer_expr(e,node.args[0]);
        else{
            const auto index=expr(e,node.args[0]);
            offset=ranges.bounds.count(&node)?instruction("fptoui double "+index+" to i64"):checked_integer(index,owner.length,false);
        }
        return instruction("getelementptr double, ptr "+owner.pointer+", i64 "+offset);
    }
    Owner allocate_owner(const std::string& count){
        const auto size=checked_integer(count,llvm_number(1048576.),true);
        const auto empty=instruction("icmp eq i64 "+size+", 0");
        const auto cells=instruction("select i1 "+empty+", i64 1, i64 "+size);
        const auto bytes=instruction("mul i64 "+cells+", 8");
        const auto ptr=instruction("call ptr @skell_heap_allocate(i64 "+bytes+")");
        return {ptr,count,bytes};
    }
    void release_owner(const Owner& owner){
        if(owner.bytes.empty())return; // fixed stack storage
        line("call void @skell_heap_free(ptr "+owner.pointer+", i64 "+owner.bytes+")");
    }
    std::string symbolic(const SymbolicPlan& p){
        const auto type=llvm_type(p.kind);
        std::vector<std::string> values;
        for(const auto& n:p.nodes){
            if(n.op==SymbolicOp::literal)values.push_back(n.literal);
            else if(n.op==SymbolicOp::slot){
                if(n.a>=function.inputs.size()&&function.locals[n.a-function.inputs.size()].flow==Flow::variable)
                    values.push_back(instruction("load "+type+", ptr %slot"+std::to_string(n.a)));
                else values.push_back(locals.at(n.a));
            }else values.push_back(instruction(std::string(n.op==SymbolicOp::add?"add ":"mul ")+type+" "+values.at(n.a)+", "+values.at(n.b)));
        }
        return values.back();
    }
    std::string expr(const Expression& e,int i){
        if(optimize){
            const auto plan=symbolic_plan(function,e,i);
            if(plan)return symbolic(plan);
            const auto c=constant(e,i);
            if(c.kind==Kind::number)return llvm_number(c.number);
            if(c.kind==Kind::truth)return c.truth?"1":"0";
        }
        const auto& n=e.nodes[static_cast<std::size_t>(i)];
        const auto arg=[&](int j){return expr(e,n.args[j]);};
        if(optimize){
            const int identity=identity_child(e,n);
            if(identity>=0)return arg(identity);
        }
        const auto t=llvm_type(e.types.kinds[i]);
        if(n.op==ExprOp::literal)return llvm_number(decimal(token(e,n)));
        if(n.op==ExprOp::truth)return token(e,n)=="true"?"1":"0";
        if(n.op==ExprOp::name){
            const auto slot=local_index(function,token(e,n));
            if(slot>=function.inputs.size()&&function.locals[slot-function.inputs.size()].flow==Flow::variable)
                return instruction("load "+t+", ptr %slot"+std::to_string(slot));
            return locals.at(slot);
        }
        if(n.op==ExprOp::positive)return arg(0);
        if(n.op==ExprOp::rounding)
            return instruction("call double @llvm."+std::string(token(e,n))+".f64(double "+arg(0)+")");
        if(is_alloc_op(n.op)){
            const auto count=arg(0),name=std::string(token(e,n));
            const auto fixed=ranges.stack_cells.find(&n);
            if(fixed!=ranges.stack_cells.end()){
                const auto type="["+std::to_string(fixed->second)+" x double]";
                const auto ptr=instruction("alloca "+type+", align 8");
                line("store "+type+" zeroinitializer, ptr "+ptr+", align 8");
                heap.emplace(name,Owner{ptr,count,{}});
            }else heap.emplace(name,allocate_owner(count));
            allocations.push_back(name);
            return count;
        }
        if(n.op==ExprOp::heap_length)return heap.at(std::string(token(e,n))).length;
        if(is_move_op(n.op)){
            const auto source=std::string(token(e,n));
            // The move is a top-level local initializer; emit() supplies its
            // destination. No allocation or byte copy occurs.
            const auto& destination=active_owner;
            auto owner=heap.at(source);heap.erase(source);
            heap.emplace(destination,owner);
            for(auto& name:allocations)if(name==source)name=destination;
            return owner.length;
        }
        if(is_borrow_op(n.op)){
            const auto owner=heap.at(std::string(token(e,n)));
            heap.emplace(active_owner,owner);
            return owner.length;
        }
        if(n.op==ExprOp::heap_endborrow){
            heap.erase(std::string(token(e,n)));return llvm_number(0.);
        }
        if(n.op==ExprOp::heap_release){
            const auto name=std::string(token(e,n));
            release_owner(heap.at(name));heap.erase(name);
            return llvm_number(0.);
        }
        if(n.op==ExprOp::heap_resize){
            const auto count=arg(0),name=std::string(token(e,n));
            const auto old=heap.at(name);
            auto replacement=allocate_owner(count);
            // Copy only the live prefix, never the placeholder zero cell.
            const auto shorter=instruction("fcmp olt double "+old.length+", "+count);
            const auto length=instruction("select i1 "+shorter+", double "+old.length+", double "+count);
            const auto cells=instruction("fptoui double "+length+" to i64");
            const auto bytes=instruction("mul i64 "+cells+", 8");
            line("call void @llvm.memcpy.p0.p0.i64(ptr "+replacement.pointer+", ptr "+old.pointer+", i64 "+bytes+", i1 false)");
            release_owner(old);heap.at(name)=std::move(replacement);
            return count;
        }
        if(n.op==ExprOp::heap_store){
            const auto ptr=heap_address(e,n);
            const auto value=arg(1);
            if(heap_text(function,token(e,n))){
                const auto scalar=checked_integer(value,llvm_number(1114111.),true);
                const auto before=instruction("icmp ult i64 "+scalar+", 55296");
                const auto after=instruction("icmp ugt i64 "+scalar+", 57343");
                require(instruction("or i1 "+before+", "+after));
            }
            line("store double "+value+", ptr "+ptr+", align 8");
            return llvm_number(0.);
        }
        if(n.op==ExprOp::heap_scan){
            const auto owner=heap.at(std::string(token(e,e.nodes.at(static_cast<std::size_t>(n.args[0])))));
            const auto start_index=arg(1);
            (void)checked_integer(start_index,owner.length,true);
            const auto count=arg(2);
            (void)checked_integer(count,llvm_number(static_cast<double>(fold_limit)),true);
            const auto available=instruction("fsub double "+owner.length+", "+start_index);
            require(instruction("fcmp ole double "+count+", "+available));
            const auto initial=arg(3);
            std::string captures;
            for(int j=4;j<n.argc;++j)captures+=", double "+arg(j);
            const auto start=block,header=label(),body=label(),exit=label();
            const auto next_index="%v"+std::to_string(next++),next_value="%v"+std::to_string(next++);
            line("br label %"+header);enter(header);
            const auto scan_index=instruction("phi double [ "+llvm_number(0.)+", %"+start+" ], [ "+next_index+", %"+body+" ]");
            const auto acc=instruction("phi double [ "+initial+", %"+start+" ], [ "+next_value+", %"+body+" ]");
            const auto done=instruction("fcmp oge double "+scan_index+", "+count);
            line("br i1 "+done+", label %"+exit+", label %"+body);enter(body);
            const auto absolute=instruction("fadd double "+start_index+", "+scan_index);
            // The checked slice bounds dominate this loop, so every
            // converted index is integral and strictly within the owner.
            const auto offset=instruction("fptoui double "+absolute+" to i64");
            const auto ptr=instruction("getelementptr double, ptr "+owner.pointer+", i64 "+offset);
            const auto value=instruction("load double, ptr "+ptr+", align 8");
            line(next_value+" = call double @sk_"+std::string(token(e,n))+"(double "+acc+", double "+value+", double "+absolute+captures+")");
            line("store double "+next_value+", ptr "+ptr+", align 8");
            line(next_index+" = fadd double "+scan_index+", "+llvm_number(1.));
            line("br label %"+header);enter(exit);return acc;
        }
        if(n.op==ExprOp::fold){
            const auto count=arg(0);
            const auto count_int=checked_integer(count,llvm_number(static_cast<double>(fold_limit)),true);
            const auto initial=arg(1);
            std::string captures;
            std::vector<std::string> capture_values;
            for(int j=2;j<n.argc;++j){
                const auto v=arg(j);captures+=", double "+v;capture_values.push_back(v);
            }
            const auto target=module.find(token(e,n));
            const unsigned mode=fold_proof&&target<fold_proof->size()?fold_proof->at(target):0;
            const auto loop=[&](unsigned choice){
                const bool integer_index=choice==2||choice==3;
                const auto start=block,header=label(),body=label(),exit=label();
                const auto index_next="%v"+std::to_string(next++),value_next="%v"+std::to_string(next++);
                line("br label %"+header);enter(header);
                const auto index=instruction(std::string(integer_index?"phi i64 [ 0":"phi double [ ")+
                    (integer_index?std::string():llvm_number(0.))+", %"+start+" ], [ "+index_next+", %"+body+" ]");
                const auto value=instruction("phi double [ "+initial+", %"+start+" ], [ "+value_next+", %"+body+" ]");
                const auto done=instruction(integer_index?"icmp uge i64 "+index+", "+count_int:"fcmp oge double "+index+", "+count);
                line("br i1 "+done+", label %"+exit+", label %"+body);enter(body);
                const auto number_index=integer_index?instruction("uitofp i64 "+index+" to double"):index;
                const auto callee=choice==3?" @skell_fold_bounded_":choice?" @skell_proven_":" @sk_";
                line(value_next+" = call double"+callee+std::string(token(e,n))+"(double "+value+", double "+number_index+captures+")");
                line(index_next+(integer_index?" = add i64 "+index+", 1":" = fadd double "+index+", "+llvm_number(1.)));
                line("br label %"+header);enter(exit);
                return choice==1||choice==2?finite(value):value;
            };
            if(mode!=3)return loop(mode);
            // The interval proof covers every eager operation for all
            // allowed counts. Evaluate the original operands first and
            // dispatch only when their actual values satisfy the bound.
            const auto fits=[&](const std::string& v){
                const auto mag=instruction("call double @llvm.fabs.f64(double "+v+")");
                return instruction("fcmp ole double "+mag+", "+llvm_number(fold_interval::entry_limit));
            };
            auto ok=fits(initial);
            for(const auto& v:capture_values)ok=instruction("and i1 "+ok+", "+fits(v));
            const auto fast=label(),slow=label(),join=label();
            line("br i1 "+ok+", label %"+fast+", label %"+slow);
            enter(fast);const auto fv=loop(3),fb=block;line("br label %"+join);
            enter(slow);const auto sv=loop(0),sb=block;line("br label %"+join);
            enter(join);return instruction("phi double [ "+fv+", %"+fb+" ], [ "+sv+", %"+sb+" ]");
        }
        if(n.op==ExprOp::dimension){
            const auto size=arg(0);
            (void)checked_integer(size,llvm_number(1048576.),true);
            require(instruction("fcmp ogt double "+size+", 0.0"));
            return size;
        }
        if(n.op==ExprOp::checked_count){
            if(ranges.bounds.count(&n))return arg(0);
            const auto count=arg(0);
            if(n.argc==2){(void)checked_integer(count,arg(1),false);return count;}
            const auto cap=decimal(token(e,n));
            const auto lower=instruction("fcmp oge double "+count+", "+llvm_number(0.));
            const auto upper=instruction("fcmp ole double "+count+", "+llvm_number(cap));
            const auto trunc=instruction("call double @llvm.trunc.f64(double "+count+")");
            const auto integral=instruction("fcmp oeq double "+count+", "+trunc);
            const auto range=instruction("and i1 "+lower+", "+upper);
            const auto valid=instruction("and i1 "+range+", "+integral);
            const auto good=label(),bad=label();
            line("br i1 "+valid+", label %"+good+", label %"+bad);
            enter(bad);line("call void @llvm.trap()");line("unreachable");
            enter(good);return count;
        }
        if(n.op==ExprOp::lookup){
            if(has_heap(function,token(e,n))){
                return instruction("load double, ptr "+heap_address(e,n)+", align 8");
            }
            const auto slots=numeric_slots(function,token(e,n));
            if(slots.empty()&&!has_length(function,token(e,n)))throw std::logic_error("missing lookup slots");
            const auto index=arg(0);
            std::string value=llvm_number(0.),valid="false";
            for(std::size_t j=0;j<slots.size();++j){
                const auto match=instruction("fcmp oeq double "+index+", "+llvm_number(static_cast<double>(j)));
                value=instruction("select i1 "+match+", double "+locals.at(slots[j])+", double "+value);
                valid=instruction("or i1 "+valid+", "+match);
            }
            if(has_fill(function,token(e,n))){
                const auto lower=instruction("fcmp oge double "+index+", "+llvm_number(0.));
                const auto trunc=instruction("call double @llvm.trunc.f64(double "+index+")");
                const auto integral=instruction("fcmp oeq double "+index+", "+trunc);
                valid=instruction("and i1 "+lower+", "+integral);
                value=locals.at(fill_slot(function,token(e,n)));
            }
            if(has_length(function,token(e,n))){
                const auto inside=instruction("fcmp olt double "+index+", "+locals.at(length_slot(function,token(e,n))));
                valid=instruction("and i1 "+valid+", "+inside);
            }
            const auto good=label(),bad=label();
            line("br i1 "+valid+", label %"+good+", label %"+bad);
            enter(bad);line("call void @llvm.trap()");line("unreachable");
            enter(good);return value;
        }
        if(n.op==ExprOp::foreign){
            std::string args;
            for(std::size_t j=0;j<function.inputs.size();++j){
                if(!args.empty())args+=", ";
                args+=llvm_type(function.inputs[j].type)+" "+locals[j];
            }
            const auto result=instruction("call "+llvm_type(function.result)+" @sk_import_"+function.name+"("+args+")");
            return function.result==Kind::number?finite(result):result;
        }
        if(n.op==ExprOp::word){
            const auto key=token(e,n);
            if(key=="pack64"){
                const auto hi=checked_integer(arg(0),llvm_number(4294967295.),true);
                const auto lo=checked_integer(arg(1),llvm_number(4294967295.),true);
                const auto shifted=instruction("shl i64 "+hi+", 32");
                return instruction("or i64 "+shifted+", "+lo);
            }
            if(key=="pack128"){
                const auto hi=instruction("zext i64 "+arg(0)+" to i128");
                const auto lo=instruction("zext i64 "+arg(1)+" to i128");
                const auto shifted=instruction("shl i128 "+hi+", 64");
                return instruction("or i128 "+shifted+", "+lo);
            }
            if(key=="lo32"||key=="hi32"){
                auto value=arg(0);
                if(key=="hi32")value=instruction("lshr i64 "+value+", 32");
                const auto part=instruction("trunc i64 "+value+" to i32");
                return instruction("uitofp i32 "+part+" to double");
            }
            if(key=="lo64"||key=="hi64"){
                auto value=arg(0);
                if(key=="hi64")value=instruction("lshr i128 "+value+", 64");
                return instruction("trunc i128 "+value+" to i64");
            }
            if(exact_word(e.types.kinds[i])){
                const auto a=arg(0),b=arg(1);
                if(key=="rem64"){
                    require(instruction("icmp ne i64 "+b+", 0"));
                    return instruction("urem i64 "+a+", "+b);
                }
                if(key=="rotl64")return instruction("call i64 @llvm.fshl.i64(i64 "+a+", i64 "+a+", i64 "+b+")");
                if(key=="shl64"||key=="shr64"){
                    const auto shift=instruction("and i64 "+b+", 63");
                    return instruction(std::string(key=="shl64"?"shl":"lshr")+" i64 "+a+", "+shift);
                }
                const std::string op=key=="and64"||key=="and128"?"and":key=="or64"||key=="or128"?"or":"xor";
                return instruction(op+" "+t+" "+a+", "+b);
            }
            const auto operand=[&](int j){
                const auto v=arg(j);
                const auto integer=checked_integer(v,llvm_number(4294967295.),true);
                return instruction("trunc i64 "+integer+" to i32");
            };
            const auto a=operand(0);
            const auto b=operand(1);
            const auto name=token(e,n);
            std::string result;
            if(name=="rotl32")result=instruction("call i32 @llvm.fshl.i32(i32 "+a+", i32 "+a+", i32 "+b+")");
            else{
                const std::string op=name=="add32"?"add":name=="sub32"?"sub":name=="mul32"?"mul":
                    name=="xor32"?"xor":name=="and32"?"and":"or";
                result=instruction(op+" i32 "+a+", "+b);
            }
            return instruction("uitofp i32 "+result+" to double");
        }
        if(n.op==ExprOp::call){
            std::string args;
            for(int j=0;j<n.argc;++j){
                auto value=arg(j);
                if(j)args+=", ";
                args+=llvm_type(e.types.kinds[n.args[j]])+" "+value;
            }
            const auto name=token(e,n);
            if(name=="abs")return instruction("call double @llvm.fabs.f64("+args+")");
            if(name=="root")return finite(instruction("call double @llvm.sqrt.f64("+args+")"));
            return instruction("call "+t+(proven?" @skell_proven_":" @sk_")+std::string(name)+"("+args+")");
        }
        if(n.op==ExprOp::choose||n.op==ExprOp::logical_and||n.op==ExprOp::logical_or){
            if(optimize){
                const int selected=selected_child(e,n);
                if(selected>=0)return arg(selected);
            }
            auto cond=instruction("icmp ne i32 "+arg(0)+", 0");
            auto yes=label(),no=label(),join=label();
            line("br i1 "+cond+", label %"+yes+", label %"+no);
            enter(yes);
            auto a=n.op==ExprOp::logical_or?std::string("1"):arg(1);
            auto a_block=block;line("br label %"+join);
            enter(no);
            auto b=n.op==ExprOp::choose?arg(2):n.op==ExprOp::logical_and?std::string("0"):arg(1);
            auto b_block=block;line("br label %"+join);
            enter(join);
            return instruction("phi "+t+" [ "+a+", %"+a_block+" ], [ "+b+", %"+b_block+" ]");
        }
        auto a=arg(0);
        if(n.argc>0&&exact_word(e.types.kinds[n.args[0]])){
            const auto ty=llvm_type(e.types.kinds[n.args[0]]);
            if(n.op==ExprOp::neg)return instruction("sub "+ty+" 0, "+a);
            const auto b=arg(1);
            switch(n.op){
            case ExprOp::add:return instruction("add "+ty+" "+a+", "+b);
            case ExprOp::sub:return instruction("sub "+ty+" "+a+", "+b);
            case ExprOp::mul:return instruction("mul "+ty+" "+a+", "+b);
            case ExprOp::div:
                require(instruction("icmp ne "+ty+" "+b+", 0"));
                return instruction("udiv "+ty+" "+a+", "+b);
            default:break;
            }
            const std::string cmp=n.op==ExprOp::eq?"eq":n.op==ExprOp::ne?"ne":n.op==ExprOp::lt?"ult":
                n.op==ExprOp::le?"ule":n.op==ExprOp::gt?"ugt":n.op==ExprOp::ge?"uge":"";
            if(cmp.empty())throw std::logic_error("exact integer operation");
            return boolean(instruction("icmp "+cmp+" "+ty+" "+a+", "+b));
        }
        if(n.op==ExprOp::neg)return instruction("fneg double "+a);
        if(n.op==ExprOp::logical_not)return instruction("xor i32 "+a+", 1");
        auto b=arg(1);
        std::string op;
        switch(n.op){
        case ExprOp::add:op="fadd";break;
        case ExprOp::sub:op="fsub";break;
        case ExprOp::mul:op="fmul";break;
        case ExprOp::div:op="fdiv";break;
        default:break;
        }
        if(!op.empty()){
            const auto result=instruction(op+" double "+a+", "+b);
            return (guarded||defer_update||ranges.finite.count(&n))?result:finite(result);
        }
        const auto operand=e.types.kinds[n.args[0]];
        switch(n.op){
        case ExprOp::eq:op=operand==Kind::truth?"icmp eq i32":"fcmp oeq double";break;
        case ExprOp::ne:op=operand==Kind::truth?"icmp ne i32":"fcmp one double";break;
        case ExprOp::lt:op="fcmp olt double";break;
        case ExprOp::le:op="fcmp ole double";break;
        case ExprOp::gt:op="fcmp ogt double";break;
        case ExprOp::ge:op="fcmp oge double";break;
        default:throw std::runtime_error("unsupported LLVM operation");
        }
        return boolean(instruction(op+" "+a+", "+b));
    }
    void cleanup(){
        for(auto it=allocations.rbegin();it!=allocations.rend();++it){
            const auto owner=heap.find(*it);
            if(owner!=heap.end())release_owner(owner->second);
        }
    }
    std::string emit(bool exported){
        code="define "+std::string(exported?"":"internal ")+llvm_type(function.result)+(interval_body?" @skell_fold_bounded_":guarded?" @skell_bounded_":proven?" @skell_proven_":" @sk_")+function.name+"(";
        for(std::size_t i=0;i<function.inputs.size();++i){
            if(i)code+=", ";
            auto name="%a"+std::to_string(i);
            code+=llvm_type(function.inputs[i].type)+" "+name;locals.push_back(name);
        }
        code+=proven?") alwaysinline {\nentry:\n":") {\nentry:\n";
        find_counters();
        for(auto i:counters)line("%idx"+std::to_string(i)+" = alloca i64");
        // Entry allocas are promoted to SSA by LLVM. Nested loops never
        // allocate in a back edge, including unoptimized builds.
        for(std::size_t i=0;i<function.locals.size();++i){
            const auto& l=function.locals[i];
            if(l.flow==Flow::variable||l.flow==Flow::repeat)
                line("%slot"+std::to_string(function.inputs.size()+i)+" = alloca "+(l.flow==Flow::repeat?"i64":llvm_type(l.symbol.type)));
        }
        struct Frame {std::string head,exit;};
        std::vector<Frame> frames;
        if(!guarded&&optimize&&ranges.bounded_kernel(function)){
            std::string ok="true",args;
            for(const auto& input:locals){
                const auto mag=instruction("call double @llvm.fabs.f64(double "+input+")");
                const auto fits=instruction("fcmp ole double "+mag+", "+llvm_number(std::ldexp(1.,512)));
                ok=instruction("and i1 "+ok+", "+fits);
                if(!args.empty())args+=", ";
                args+="double "+input;
            }
            line("br i1 "+ok+", label %bounded, label %fallback");
            enter("bounded");
            const auto result=instruction("call double @skell_bounded_"+function.name+"("+args+")");
            line("ret double "+result);
            enter("fallback");
        }
        defer_update=scratch_result_check();
        if(!defer_update&&!guarded&&!proven&&(!optimize||exported))for(std::size_t i=0;i<function.inputs.size();++i){
            if(function.inputs[i].type==Kind::number)(void)finite(locals[i]);
            else if(function.inputs[i].type==Kind::truth)line("call void @skell_checked_truth(i32 "+locals[i]+")");
        }
        bool second=false,check_exit=defer_update;
        for(std::size_t pc=0;pc<function.locals.size();++pc){
            const auto& l=function.locals[pc];
            if(is_move_op(l.expr.nodes.back().op)||is_borrow_op(l.expr.nodes.back().op))active_owner=l.symbol.name.substr(0,l.symbol.name.size()-8);
            const auto slot="%slot"+std::to_string(locals.size());
            const auto type=llvm_type(l.symbol.type);
            const auto evaluate=[&]{return expr(l.expr,static_cast<int>(l.expr.nodes.size()-1));};
            std::string value;
            switch(l.flow){
            case Flow::value:value=evaluate();break;
            case Flow::exit:{
                const auto result=evaluate();
                cleanup();
                line("ret "+type+" "+result);
                enter(label()); // unreachable continuation until enclosing join
                break;
            }
            case Flow::variable:case Flow::assign:{
                const auto target=l.flow==Flow::variable?slot:"%slot"+std::to_string(l.operand);
                const auto index=l.flow==Flow::variable?locals.size():l.operand;
                if(counters.count(index)){
                    const auto exact=integer_expr(l.expr,static_cast<int>(l.expr.nodes.size()-1));
                    line("store i64 "+exact+", ptr %idx"+std::to_string(index));
                }
                defer_update=terminal_update(pc);
                check_exit=check_exit||defer_update;
                line("store "+type+" "+evaluate()+", ptr "+target);
                defer_update=false;
                break;
            }
            case Flow::repeat:{
                const auto count=evaluate();
                const auto trips=checked_integer(count,llvm_number(static_cast<double>(l.operand)),true,
                                                 optimize&&l.operand<=4294967295ULL);
                if(optimize){
                    const auto series=polynomial_sum(function,pc);
                    if(series){
                        const auto ty=llvm_type(series.stride.kind);
                        const auto load=[&](std::size_t id){return instruction("load "+ty+", ptr %slot"+std::to_string(id));};
                        const auto widen=[&](const std::string& v){return series.stride.kind==Kind::u128?instruction("zext i64 "+v+" to i128"):v;};
                        auto result=load(series.accumulator);
                        std::string product=trips;
                        for(std::size_t j=0;j<series.differences.size();++j){
                            if(j){
                                const auto term=instruction("sub i64 "+trips+", "+std::to_string(j));
                                product=instruction("mul i64 "+product+", "+term);
                            }
                            const auto choose=j?instruction("udiv i64 "+product+", "+std::string(j==1?"2":j==2?"6":"24")):product;
                            const auto coeff=symbolic(series.differences[j]);
                            const auto increment=instruction("mul "+ty+" "+coeff+", "+widen(choose));
                            result=instruction("add "+ty+" "+result+", "+increment);
                        }
                        const auto stride=symbolic(series.stride);
                        const auto advance=instruction("mul "+ty+" "+stride+", "+widen(trips));
                        const auto index=instruction("add "+ty+" "+load(series.index)+", "+advance);
                        line("store "+ty+" "+result+", ptr %slot"+std::to_string(series.accumulator));
                        line("store "+ty+" "+index+", ptr %slot"+std::to_string(series.index));
                        locals.resize(locals.size()+4);pc+=3;continue;
                    }
                    const auto loop=symbolic_loop(function,pc);
                    if(loop.delta){
                        const auto ty=llvm_type(loop.delta.kind);
                        const auto id=std::to_string(loop.target);
                        const auto before=instruction("load "+ty+", ptr %slot"+id);
                        const auto amount=symbolic(loop.delta);
                        if(loop.additive){
                            const auto count_word=loop.delta.kind==Kind::u128?instruction("zext i64 "+trips+" to i128"):trips;
                            const auto delta=instruction("mul "+ty+" "+amount+", "+count_word);
                            const auto after=instruction("add "+ty+" "+before+", "+delta);
                            line("store "+ty+" "+after+", ptr %slot"+id);
                        }else{
                            const auto multiplier=symbolic(loop.multiplier);
                            const auto pre=block,head=label(),body=label(),end=label();
                            const auto fresh=[&](){return "%v"+std::to_string(next++);};
                            const auto na=fresh(),nb=fresh(),ns=fresh(),nn=fresh();
                            line("br label %"+head);enter(head);
                            const auto phi=[&](const std::string& t,const std::string& init,const std::string& back){
                                return instruction("phi "+t+" [ "+init+", %"+pre+" ], [ "+back+", %"+body+" ]");
                            };
                            const auto a=phi(ty,multiplier,na),b=phi(ty,amount,nb),state=phi(ty,before,ns),n=phi("i64",trips,nn);
                            const auto done=instruction("icmp eq i64 "+n+", 0");
                            line("br i1 "+done+", label %"+end+", label %"+body);enter(body);
                            const auto bit=instruction("and i64 "+n+", 1");
                            const auto odd=instruction("icmp ne i64 "+bit+", 0");
                            const auto mul=instruction("mul "+ty+" "+a+", "+state);
                            const auto updated=instruction("add "+ty+" "+mul+", "+b);
                            line(ns+" = select i1 "+odd+", "+ty+" "+updated+", "+ty+" "+state);
                            const auto ab=instruction("mul "+ty+" "+a+", "+b);
                            line(nb+" = add "+ty+" "+ab+", "+b);
                            line(na+" = mul "+ty+" "+a+", "+a);
                            line(nn+" = lshr i64 "+n+", 1");
                            line("br label %"+head);enter(end);
                            line("store "+ty+" "+state+", ptr %slot"+id);
                        }
                        locals.resize(locals.size()+3);pc+=2;continue;
                    }
                }
                const auto closed=ranges.collapsed.find(pc);
                if(closed!=ranges.collapsed.end()){
                    const auto target=function.locals[pc+1].operand;
                    const auto id=std::to_string(target);
                    const auto before=instruction("load double, ptr %slot"+id);
                    const auto delta=instruction("fmul double "+count+", "+llvm_number(closed->second));
                    const auto after=instruction("fadd double "+before+", "+delta);
                    const auto empty=instruction("icmp eq i64 "+trips+", 0");
                    const auto final_value=instruction("select i1 "+empty+", double "+before+", double "+after);
                    line("store double "+final_value+", ptr %slot"+id);
                    if(counters.count(target)){
                        const auto exact=instruction("fptosi double "+final_value+" to i64");
                        line("store i64 "+exact+", ptr %idx"+id);
                    }
                    locals.resize(locals.size()+3);pc+=2;continue;
                }
                line("store i64 "+trips+", ptr "+slot);
                Frame loop{label(),label()};
                line("br label %"+loop.head);enter(loop.head);
                const auto left=instruction("load i64, ptr "+slot);
                const auto done=instruction("icmp eq i64 "+left+", 0");
                const auto body=label();
                line("br i1 "+done+", label %"+loop.exit+", label %"+body);enter(body);
                const auto remaining=instruction("sub nuw i64 "+left+", 1");
                line("store i64 "+remaining+", ptr "+slot);frames.push_back(loop);break;
            }
            case Flow::finish:{
                const auto loop=frames.back();frames.pop_back();
                if(guarded&&ranges.paired.count(l.operand)){
                    if(!second){
                        // Test the same remaining count before the second
                        // sweep. Odd counts leave via the original exit.
                        const auto slot_id=std::to_string(function.inputs.size()+l.operand);
                        const auto left=instruction("load i64, ptr %slot"+slot_id);
                        const auto done=instruction("icmp eq i64 "+left+", 0");
                        const auto body=label();
                        line("br i1 "+done+", label %"+loop.exit+", label %"+body);enter(body);
                        const auto remaining=instruction("sub nuw i64 "+left+", 1");
                        line("store i64 "+remaining+", ptr %slot"+slot_id);
                        frames.push_back(loop);second=true;pc=l.operand;
                        locals.resize(function.inputs.size()+pc+1);
                        continue;
                    }
                    second=false;
                }
                // Avoid premature full unrolling before the vectorizer
                // can consider dependence checks and contiguous accesses.
                bool vector_candidate=guarded&&function.locals[l.operand].operand>=8;
                for(auto j=l.operand+1;vector_candidate&&j<locals.size()-function.inputs.size();++j){
                    const auto flow=function.locals[j].flow;
                    if(flow!=Flow::assign&&flow!=Flow::value)vector_candidate=false;
                }
                line("br label %"+loop.head+(vector_candidate?", !llvm.loop !0":""));enter(loop.exit);break;
            }
            case Flow::branch:{
                const auto test=instruction("icmp ne i32 "+evaluate()+", 0");
                const auto yes=label(),no=label();
                line("br i1 "+test+", label %"+yes+", label %"+no);
                enter(yes);frames.push_back({"",no});break;
            }
            case Flow::alternate:{
                const auto join=label();
                line("br label %"+join);enter(frames.back().exit);
                frames.back().exit=join;break;
            }
            case Flow::join:
                line("br label %"+frames.back().exit);enter(frames.back().exit);frames.pop_back();break;
            }
            locals.push_back(std::move(value));
        }
        auto value=expr(function.returns,static_cast<int>(function.returns.nodes.size()-1));
        if(check_exit)value=finite(value);
        cleanup();
        line("ret "+llvm_type(function.result)+" "+value);
        code+="}\n\n";return std::move(code);
    }
};
// Conservative inclusive power-of-two bounds, with runtime input guards.
// Only straight-line finite arithmetic qualifies; no division, root or truth.
inline int bound_expression(const Module& m,const Function& f,const Expression& e,
                            const std::vector<int>& locals,int depth);
inline int bound_function(const Module& m,const Function& f,std::vector<int> locals,int depth){
    if(structured(f)||depth>32||f.result!=Kind::number||locals.size()!=f.inputs.size())return 2048;
    for(const auto& input:f.inputs)if(input.type!=Kind::number)return 2048;
    for(const auto& l:f.locals){
        const int b=bound_expression(m,f,l.expr,locals,depth);
        if(b>1023)return 2048;
        locals.push_back(b);
    }
    return bound_expression(m,f,f.returns,locals,depth);
}
inline int bound_expression(const Module& m,const Function& f,const Expression& e,
                            const std::vector<int>& locals,int depth){
    std::array<int,64> bounds{};
    for(std::size_t i=0;i<e.nodes.size();++i){
        const auto& n=e.nodes[i];int b=2048;
        if(e.types.kinds[i]!=Kind::number)return 2048;
        switch(n.op){
        case ExprOp::literal:{
            int exp=0;std::frexp(std::abs(decimal(token(e,n))),&exp);b=exp;break;
        }
        case ExprOp::name:{
            auto index=local_index(f,token(e,n));
            if(index>=locals.size())return 2048;
            b=locals[index];break;
        }
        case ExprOp::positive:case ExprOp::neg:b=bounds[n.args[0]];break;
        case ExprOp::add:case ExprOp::sub:b=std::max(bounds[n.args[0]],bounds[n.args[1]])+1;break;
        case ExprOp::mul:b=bounds[n.args[0]]+bounds[n.args[1]];break;
        case ExprOp::call:{
            const auto name=token(e,n);
            if(name=="abs"){b=bounds[n.args[0]];break;}
            if(name=="root")return 2048;
            const auto j=m.find(name);
            if(j==m.functions.size())return 2048;
            std::vector<int> args;
            for(int k=0;k<n.argc;++k)args.push_back(bounds[n.args[k]]);
            // Every emitted unchecked callee must itself qualify at the
            // common entry bound, as well as at this call's actual bounds.
            // Qualification is established separately in declaration order.
            b=bound_function(m,m.functions[j],std::move(args),depth+1);break;
        }
        default:return 2048;
        }
        if(b>1023)return 2048;
        bounds[i]=std::max(-1074,b);
    }
    return bounds[e.nodes.size()-1];
}
inline std::string bulk_llvm(const Function& f,bool uniform=false,View variant={},View features={}){
    const auto arity=f.inputs.size(),planes=arity-static_cast<std::size_t>(uniform);
    std::string s="define void @"+std::string(uniform?"skell_uniform_":"skell_batch_")+f.name+std::string(variant)+"(i64 %count, ptr noalias %out";
    for(std::size_t j=0;j<planes;++j)s+=", ptr readonly %in"+std::to_string(j);
    if(uniform)s+=", double %held";
    s+=")";
    if(!features.empty())s+=" \"target-features\"=\""+std::string(features)+"\"";
    s+=" {\nentry:\n  %empty = icmp sle i64 %count, 0\n  br i1 %empty, label %exit, label %setup\nsetup:\n";
    const std::string limit=llvm_number(std::ldexp(1.,128));
    if(uniform){
        s+="  %held_abs = call double @llvm.fabs.f64(double %held)\n";
        s+="  %held_ok = fcmp ole double %held_abs, "+limit+"\n";
        s+="  br i1 %held_ok, label %scan, label %slow\n";
    }else s+="  br label %scan\n";
    // Reduction rather than data-dependent early exit: LLVM can vectorize the
    // scan itself. All input cells are valid readable memory by ABI contract.
    s+="scan:\n  %i = phi i64 [ 0, %setup ], [ %next, %scan ]\n  %good = phi i1 [ true, %setup ], [ %all, %scan ]\n";
    std::string valid="%good";
    for(std::size_t j=0;j<planes;++j){
        const auto k=std::to_string(j);
        s+="  %p"+k+" = getelementptr double, ptr %in"+k+", i64 %i\n";
        s+="  %x"+k+" = load double, ptr %p"+k+", align 8\n";
        s+="  %a"+k+" = call double @llvm.fabs.f64(double %x"+k+")\n";
        s+="  %ok"+k+" = fcmp ole double %a"+k+", "+limit+"\n";
        const auto dest=j+1==planes?std::string("%all"):"%all"+k;
        s+="  "+dest+" = and i1 "+valid+", %ok"+k+"\n";valid=dest;
    }
    s+="  %next = add i64 %i, 1\n  %scanned = icmp eq i64 %next, %count\n  br i1 %scanned, label %select, label %scan\nselect:\n  br i1 %all, label %fast, label %slow\n";
    for(bool fast:{true,false}){
        const std::string tag=fast?"fast":"slow",idx="%"+tag+"_i";
        s+=tag+":\n  "+idx+" = phi i64 [ 0, %select ], ";
        if(!fast&&uniform)s+="[ 0, %setup ], ";
        s+="[ %"+tag+"_next, %"+tag+" ]\n";
        std::string args;
        for(std::size_t j=0;j<planes;++j){
            const auto k=tag+std::to_string(j);
            s+="  %"+k+"p = getelementptr double, ptr %in"+std::to_string(j)+", i64 "+idx+"\n";
            s+="  %"+k+"x = load double, ptr %"+k+"p, align 8\n";
            if(j)args+=", ";
            args+="double %"+k+"x";
        }
        if(uniform)args+=", double %held";
        s+="  %"+tag+"_value = call double @"+(fast?std::string("skell_proven_"):std::string("sk_"))+f.name+"("+args+")\n";
        s+="  %"+tag+"_out = getelementptr double, ptr %out, i64 "+idx+"\n";
        s+="  store double %"+tag+"_value, ptr %"+tag+"_out, align 8\n";
        s+="  %"+tag+"_next = add i64 "+idx+", 1\n";
        s+="  %"+tag+"_done = icmp eq i64 %"+tag+"_next, %count\n";
        s+="  br i1 %"+tag+"_done, label %exit, label %"+tag+"\n";
    }
    return s+"exit:\n  ret void\n}\n\n";
}
// Checked multi-plane interface. The public entry never assumes noalias;
// only the private loop entered after validation may exploit disjoint output.
inline std::string checked_batch_ffi(const Function& f){
    const auto arity=f.inputs.size();
    std::string params="i64 %count, ptr %out",args="i64 %count, ptr %out";
    for(std::size_t j=0;j<arity;++j){
        const auto n=std::to_string(j);
        params+=", ptr %in"+n;args+=", ptr %in"+n;
    }
    const auto name=f.name;
    std::string s="define i32 @skell_try_"+name+"("+params+") {\nentry:\n"
        "  %empty = icmp eq i64 %count, 0\n  br i1 %empty, label %success, label %validate\n"
        "validate:\n  %size_ok = icmp ule i64 %count, 1048576\n"
        "  %out_ok = icmp ne ptr %out, null\n  %base_ok = and i1 %size_ok, %out_ok\n"
        "  %a = ptrtoint ptr %out to i64\n  %bytes = mul i64 %count, 8\n"
        "  %aend = add i64 %a, %bytes\n  %a_safe = icmp ugt i64 %aend, %a\n"
        "  %a_low = and i64 %a, 7\n  %a_aligned = icmp eq i64 %a_low, 0\n"
        "  %a_valid = and i1 %a_safe, %a_aligned\n  %initial = and i1 %base_ok, %a_valid\n";
    std::string valid="%initial";
    for(std::size_t j=0;j<arity;++j){
        const auto k=std::to_string(j);
        s+="  %b"+k+" = ptrtoint ptr %in"+k+" to i64\n"
           "  %end"+k+" = add i64 %b"+k+", %bytes\n"
           "  %safe"+k+" = icmp ugt i64 %end"+k+", %b"+k+"\n"
           "  %nonnull"+k+" = icmp ne ptr %in"+k+", null\n"
           "  %low"+k+" = and i64 %b"+k+", 7\n"
           "  %aligned"+k+" = icmp eq i64 %low"+k+", 0\n"
           "  %left"+k+" = icmp ule i64 %aend, %b"+k+"\n"
           "  %right"+k+" = icmp ule i64 %end"+k+", %a\n"
           "  %disjoint"+k+" = or i1 %left"+k+", %right"+k+"\n"
           "  %v1_"+k+" = and i1 %safe"+k+", %nonnull"+k+"\n"
           "  %v2_"+k+" = and i1 %aligned"+k+", %disjoint"+k+"\n"
           "  %v3_"+k+" = and i1 %v1_"+k+", %v2_"+k+"\n"
           "  %valid"+k+" = and i1 "+valid+", %v3_"+k+"\n";
        valid="%valid"+k;
    }
    s+="  br i1 "+valid+", label %scan, label %bad\nscan:\n"
       "  %i = phi i64 [ 0, %validate ], [ %next, %scan ]\n"
       "  %all = phi i1 [ true, %validate ], [ %ok, %scan ]\n";
    valid="%all";
    for(std::size_t j=0;j<arity;++j){
        const auto k=std::to_string(j);
        const auto dest=j+1==arity?std::string("%ok"):"%ok"+k;
        s+="  %p"+k+" = getelementptr double, ptr %in"+k+", i64 %i\n"
           "  %x"+k+" = load double, ptr %p"+k+", align 8\n"
           "  %abs"+k+" = call double @llvm.fabs.f64(double %x"+k+")\n"
           "  %lane"+k+" = fcmp ole double %abs"+k+", 0x47F0000000000000\n"
           "  "+dest+" = and i1 "+valid+", %lane"+k+"\n";
        valid=dest;
    }
    s+="  %next = add i64 %i, 1\n  %done = icmp eq i64 %next, %count\n"
       "  br i1 %done, label %select, label %scan\nselect:\n"
       "  br i1 %ok, label %fast, label %domain\nfast:\n"
       "  call void @skell_ffi_loop_"+name+"("+args+")\n"
       "  br label %success\nbad:\n  ret i32 1\ndomain:\n  ret i32 2\nsuccess:\n  ret i32 0\n}\n\n";
    s+="define internal void @skell_ffi_loop_"+name+"(i64 %count, ptr noalias %out";
    for(std::size_t j=0;j<arity;++j)s+=", ptr readonly %in"+std::to_string(j);
    s+=") {\nentry:\n  br label %loop\nloop:\n"
       "  %j = phi i64 [ 0, %entry ], [ %advance, %loop ]\n";
    std::string call_args;
    for(std::size_t j=0;j<arity;++j){
        const auto k=std::to_string(j);
        s+="  %src"+k+" = getelementptr double, ptr %in"+k+", i64 %j\n"
           "  %value"+k+" = load double, ptr %src"+k+", align 8\n";
        if(j)call_args+=", ";
        call_args+="double %value"+k;
    }
    s+="  %result = call double @skell_proven_"+name+"("+call_args+")\n"
       "  %dst = getelementptr double, ptr %out, i64 %j\n"
       "  store double %result, ptr %dst, align 8\n"
       "  %advance = add i64 %j, 1\n  %finished = icmp eq i64 %advance, %count\n"
       "  br i1 %finished, label %exit, label %loop\nexit:\n  ret void\n}\n\n";
    return s;
}
// The checked SSA body depends on the exact verified function, local
// bindings, expression types, linkage and optimization mode, not callee
// implementation bodies. Whole-module reachability and proof are recomputed.
struct LLVMCache {
    std::map<std::string,std::string> bodies;
    std::string module_key,module_ir;
    std::size_t hits=0,misses=0;
};
inline std::string body_key(const Function& f,bool optimize,bool exported){
    std::string k;
    const auto field=[&](View s){k+=std::to_string(s.size());k+=':';k+=s;};
    const auto symbol=[&](const Symbol& s){field(s.name);field(std::to_string(static_cast<int>(s.type)));};
    const auto expression=[&](const Expression& e){
        field(e.source);
        // Synthetic collection nodes may have the same textual spelling as
        // another expression. Include the complete typed node topology.
        k+=static_cast<char>(e.nodes.size());
        const auto span=[&](std::size_t n){k+=static_cast<char>(n&255);k+=static_cast<char>((n>>8)&255);};
        for(std::size_t i=0;i<e.nodes.size();++i){
            const auto& n=e.nodes[i];
            k+=static_cast<char>(n.op);k+=static_cast<char>(e.types.kinds[i]);
            span(n.token.start);span(n.token.size);k+=static_cast<char>(n.argc);
            for(int j=0;j<n.argc;++j)k+=static_cast<char>(n.args[j]);
        }
    };
    field(f.name);field(std::to_string(static_cast<int>(f.result)));
    k+=optimize?'1':'0';k+=exported?'1':'0';
    field(std::to_string(f.inputs.size()));
    for(const auto& s:f.inputs)symbol(s);
    field(std::to_string(f.locals.size()));
    for(const auto& l:f.locals){
        symbol(l.symbol);expression(l.expr);
        k+=static_cast<char>(l.flow);field(std::to_string(l.operand));
    }
    expression(f.returns);return k;
}
inline std::vector<bool> proven_functions(const Module& m,const std::vector<bool>& keep,bool optimize){
    std::vector<bool> eligible(m.functions.size(),false);
    if(optimize){
        for(std::size_t i=0;i<m.functions.size();++i){
            const auto& f=m.functions[i];
            if(!keep[i]||bound_function(m,f,std::vector<int>(f.inputs.size(),128),0)>1023)continue;
            bool valid=true;
            const auto check=[&](const Expression& e){
                for(const auto& n:e.nodes)if(n.op==ExprOp::call){
                    auto j=m.find(token(e,n));
                    if(j<m.functions.size()&&!eligible[j])valid=false;
                }
            };
            for(const auto& l:f.locals)check(l.expr);
            check(f.returns);
            if(!valid)continue;
            eligible[i]=true;
        }
    }
    return eligible;
}
// In strict IEEE arithmetic a nonfinite operand of +, -, *, negation
// or abs cannot give a finite result. The existing bulk proof restricts
// the instruction set to precisely these operations and earlier recipes.
// Additionally require EVERY argument and eager local to reach the
// result, including across calls. Unused values still have to trap.
inline std::vector<bool> propagates_nonfinite(const Module& m,const std::vector<bool>& eligible){
    std::vector<bool> safe(m.functions.size(),false);
    for(std::size_t i=0;i<m.functions.size();++i){
        if(!eligible[i])continue;
        const auto& f=m.functions[i];
        std::vector<bool> used(f.inputs.size()+f.locals.size(),false);
        const auto check=[&](const Expression& e){
            for(const auto& n:e.nodes){
                if(n.op==ExprOp::name)used.at(local_index(f,token(e,n)))=true;
                if(n.op==ExprOp::call&&token(e,n)!="abs"){
                    const auto j=m.find(token(e,n));
                    if(j>=i||!safe[j])return false;
                }
            }
            return true;
        };
        if(!check(f.returns))continue;
        // Walk backwards so a dead chain cannot justify itself.
        bool live=true;
        for(std::size_t k=f.locals.size();k>0;--k){
            if(!used[f.inputs.size()+k-1]||!check(f.locals[k-1].expr)){live=false;break;}
        }
        safe[i]=live&&std::find(used.begin(),used.end(),false)==used.end();
    }
    return safe;
}

// A fold supplies a finite initial value, bounded integral index and
// checked captures. Unlike an exported scalar function, unused input
// arguments need not reach the output. All eager local expressions and
// the recurrent state must reach it, however. A nonfinite intermediate
// then cannot disappear before the exit check, even across iterations.
// Restrict callees to abs or earlier proven all-input-live functions.
inline std::vector<unsigned char> fold_proofs(const Module& m,const std::vector<bool>& eligible,
                                              const std::vector<bool>& propagate){
    std::vector<unsigned char> proof(m.functions.size(),0);
    for(std::size_t i=0;i<m.functions.size();++i){
        const auto& f=m.functions[i];
        if(!eligible[i]||f.inputs.size()<2||f.inputs.size()>6)continue;
        std::vector<bool> used(f.inputs.size()+f.locals.size(),false);
        const auto check=[&](const Expression& e){
            for(const auto& n:e.nodes){
                if(n.op==ExprOp::name)used.at(local_index(f,token(e,n)))=true;
                if(n.op==ExprOp::call&&token(e,n)!="abs"){
                    const auto j=m.find(token(e,n));
                    if(j>=i||!propagate[j])return false;
                }
            }
            return true;
        };
        if(!check(f.returns))continue;
        bool live=true;
        for(std::size_t k=f.locals.size();k>0;--k){
            if(!used[f.inputs.size()+k-1]||!check(f.locals[k-1].expr)){live=false;break;}
        }
        if(live&&used[0])proof[i]=used[1]?1:2;
    }
    return proof;
}

// Prove a bounded additive accumulator, including all eager locals.
// The initial state and captures have magnitude <= 2^20, and the
// loop index is exactly 0..1023. Independent increments bounded by
// 2^20 maintain |state| < 2^32 under strict binary64 rounding.
// Reject unsupported nodes, state-dependent increments and all calls.
inline bool bounded_fold_step(const Function& f){
    using namespace fold_interval;
    if(structured(f)||f.result!=Kind::number||f.inputs.size()<2||
       f.inputs.size()>6||f.returns.nodes.empty())return false;
    for(const auto& in:f.inputs)if(in.type!=Kind::number)return false;
    const auto& root=f.returns.nodes.back();
    if(root.op!=ExprOp::add&&root.op!=ExprOp::sub)return false;
    const auto& state=f.returns.nodes.at(root.args[0]);
    if(state.op!=ExprOp::name||local_index(f,token(f.returns,state))!=0)return false;
    std::vector<Bounds> locals(f.inputs.size(),{-entry_limit,entry_limit});
    locals[0]={-state_limit,state_limit};locals[1]={0.,static_cast<double>(fold_limit-1)};
    bool division=false;
    const auto evaluate=[&](const Expression& e,int state_node,bool returning)->Bounds{
        std::vector<Bounds> values;values.reserve(e.nodes.size());
        for(std::size_t i=0;i<e.nodes.size();++i){
            const auto& n=e.nodes[i];Bounds out;
            if(e.types.kinds[i]!=Kind::number)return {};
            const auto arg=[&](int j){return values.at(n.args[j]);};
            switch(n.op){
            case ExprOp::literal:{const auto v=decimal(token(e,n));out={v,v};break;}
            case ExprOp::name:{
                const auto index=local_index(f,token(e,n));
                if(index>=locals.size()||(index==0&&static_cast<int>(i)!=state_node))return {};
                out=locals[index];break;
            }
            case ExprOp::positive:out=arg(0);break;
            case ExprOp::neg:out={-arg(0).hi,-arg(0).lo};break;
            case ExprOp::add:out=plus(arg(0),arg(1));break;
            case ExprOp::sub:out=minus(arg(0),arg(1));break;
            case ExprOp::mul:{
                const auto& l=e.nodes.at(n.args[0]);const auto& r=e.nodes.at(n.args[1]);
                const bool same=n.args[0]==n.args[1]||
                    (l.op==ExprOp::name&&r.op==ExprOp::name&&token(e,l)==token(e,r));
                out=same?square(arg(0)):multiply(arg(0),arg(1));break;
            }
            case ExprOp::div:division=true;out=divide(arg(0),arg(1));break;
            default:return {};
            }
            if(!out.known())return {};
            values.push_back(out);
        }
        return returning?values.at(e.nodes.back().args[1]):values.back();
    };
    for(const auto& l:f.locals){
        if(l.flow!=Flow::value||l.symbol.type!=Kind::number)return false;
        const auto value=evaluate(l.expr,-1,false);if(!value.known())return false;
        locals.push_back(value);
    }
    const auto delta=evaluate(f.returns,root.args[0],true);
    return division&&increment(delta);
}

inline std::string checked_result_wrapper(const Function& f,bool exported){
    std::string args;
    for(std::size_t i=0;i<f.inputs.size();++i){
        if(i)args+=", ";
        args+="double %a"+std::to_string(i);
    }
    return "define "+std::string(exported?"":"internal ")+"double @sk_"+f.name+"("+args+") {\nentry:\n"
        "  %value = call double @skell_proven_"+f.name+"("+args+")\n"
        "  %checked = call double @skell_checked_number(double %value)\n"
        "  ret double %checked\n}\n\n";
}
inline std::string emit_llvm(const Module& m,bool optimize=true,unsigned jobs=0,LLVMCache* cache=nullptr,bool x86_variants=false){
    for(const auto& f:m.functions)if(f.awaken_profile){cache=nullptr;break;}
    std::string result=R"IR(; SkellLang checked native binary64 IR
declare double @llvm.fabs.f64(double)
declare double @llvm.sqrt.f64(double)
declare double @llvm.floor.f64(double)
declare double @llvm.ceil.f64(double)
declare i32 @llvm.fshl.i32(i32, i32, i32)
declare i64 @llvm.fshl.i64(i64, i64, i64)
declare double @llvm.trunc.f64(double)
declare void @llvm.trap()

define internal double @skell_checked_number(double %x) {
entry:
  %a = call double @llvm.fabs.f64(double %x)
  %ok = fcmp ole double %a, 0x7FEFFFFFFFFFFFFF
  br i1 %ok, label %good, label %bad
bad:
  call void @llvm.trap()
  unreachable
good:
  ret double %x
}

define internal void @skell_checked_truth(i32 %x) {
entry:
  %ok = icmp ule i32 %x, 1
  br i1 %ok, label %good, label %bad
bad:
  call void @llvm.trap()
  unreachable
good:
  ret void
}

)IR";
    if(uses_heap(m)){
        // Native heap ABI uses the 64-bit C size_t calling convention.
        // Heap IR must be compiled for a compatible 64-bit native target.
        result+=R"IR(declare noalias ptr @calloc(i64, i64)
declare void @free(ptr)
declare void @llvm.memcpy.p0.p0.i64(ptr, ptr, i64, i1 immarg)
@skell_heap_bytes = internal global i64 0, align 8

define internal ptr @skell_heap_allocate(i64 %bytes) {
entry:
  %previous = atomicrmw add ptr @skell_heap_bytes, i64 %bytes monotonic
  %room = sub i64 67108864, %bytes
  %allowed = icmp ule i64 %previous, %room
  br i1 %allowed, label %allocate, label %bad
allocate:
  %pointer = call ptr @calloc(i64 %bytes, i64 1)
  %ok = icmp ne ptr %pointer, null
  br i1 %ok, label %good, label %bad
bad:
  call void @llvm.trap()
  unreachable
good:
  ret ptr %pointer
}
define internal void @skell_heap_free(ptr %pointer, i64 %bytes) {
entry:
  call void @free(ptr %pointer)
  %previous = atomicrmw sub ptr @skell_heap_bytes, i64 %bytes monotonic
  ret void
}

)IR";
    }
    const auto keep=reachable(m,m.exports,optimize);
    const auto eligible=proven_functions(m,keep,optimize);
    const auto propagate=propagates_nonfinite(m,eligible);
    auto fold_proof=fold_proofs(m,eligible,propagate);
    if(optimize){
        std::vector<bool> targets(m.functions.size(),false);
        for(std::size_t i=0;i<m.functions.size();++i)if(keep[i]){
            const auto mark=[&](const Expression& e){
                for(const auto& n:e.nodes)if(n.op==ExprOp::fold){
                    const auto j=m.find(token(e,n));if(j<targets.size())targets[j]=true;
                }
            };
            for(const auto& l:m.functions[i].locals)mark(l.expr);
            mark(m.functions[i].returns);
        }
        for(std::size_t i=0;i<targets.size();++i)
            if(targets[i]&&keep[i]&&!fold_proof[i]&&bounded_fold_step(m.functions[i]))fold_proof[i]=3;
    }
    for(std::size_t i=0;i<m.functions.size();++i){
        const auto& f=m.functions[i];
        if(!keep[i]||f.returns.nodes.back().op!=ExprOp::foreign)continue;
        result+="declare "+llvm_type(f.result)+" @sk_import_"+f.name+"(";
        for(std::size_t j=0;j<f.inputs.size();++j){if(j)result+=", ";result+=llvm_type(f.inputs[j].type);}
        result+=")\n";
    }
    std::vector<std::string> emitted(m.functions.size()),keys(m.functions.size());
    std::vector<const std::string*> cached(cache?m.functions.size():0,nullptr);
    // Resolve cache hits before scheduling. Only live misses need workers.
    std::string module_key;
    if(cache){module_key=x86_variants?"x":"p";module_key+=uses_heap(m)?"h":"s";}
    std::vector<std::size_t> work;
    if(cache)work.reserve(m.functions.size());
    std::size_t nodes=0;
    const auto exported=[&](std::size_t i){
        return std::find(m.exports.begin(),m.exports.end(),i)!=m.exports.end();
    };
    for(std::size_t i=0;i<m.functions.size();++i)if(keep[i]){
        const auto& f=m.functions[i];
        if(cache){
            keys[i]=body_key(f,optimize,exported(i));
            // Recompute dependency-derived fold admission on every module.
            // A caller cannot reuse old IR after a step loses its proof.
            const auto fold_key=[&](const Expression& e){
                for(const auto& n:e.nodes)if(n.op==ExprOp::fold){
                    const auto j=m.find(token(e,n));
                    keys[i]+=":fold:"+std::to_string(j<fold_proof.size()?fold_proof[j]:0);
                }
            };
            for(const auto& l:f.locals)fold_key(l.expr);
            fold_key(f.returns);
            // Include order, linkage, modes and every live dependency.
            module_key+=std::to_string(keys[i].size())+":"+keys[i];
            const auto it=cache->bodies.find(keys[i]);
            if(it!=cache->bodies.end()){cached[i]=&it->second;continue;}
        }
        if(cache)work.push_back(i);
        nodes+=f.returns.nodes.size();
        for(const auto& l:f.locals)nodes+=l.expr.nodes.size();
    }
    if(cache&&module_key==cache->module_key&&!cache->module_ir.empty()){
        cache->hits=static_cast<std::size_t>(std::count(keep.begin(),keep.end(),true));
        cache->misses=0;
        return cache->module_ir;
    }
    // Whole-module hits need no temporary copies of individual bodies.
    for(std::size_t i=0;i<cached.size();++i)if(cached[i])emitted[i]=*cached[i];
    if(!jobs)jobs=nodes>=512?std::max(1u,std::thread::hardware_concurrency()):1;
    const auto count=cache?work.size():m.functions.size();
    jobs=std::max(1u,std::min({jobs,4u,static_cast<unsigned>(count)}));
    // Callee bounds and fold proofs were established before cache lookup.
    // Workers write independent slots in source order.
    std::vector<std::string> specialized(m.functions.size());
    const auto lower=[&](unsigned worker){
        for(std::size_t k=worker;k<count;k+=jobs){
            const auto i=cache?work[k]:k;
            if(!keep[i])continue;
            if(!cache&&propagate[i])continue;
            LLVMFunction checked(m,m.functions[i],optimize);
            checked.fold_proof=&fold_proof;
            emitted[i]=checked.emit(exported(i));
            if(optimize&&checked.ranges.bounded_kernel(m.functions[i])){
                LLVMFunction fast(m,m.functions[i],true);fast.guarded=true;
                emitted[i]+=fast.emit(false);
            }
        }
        // A changed dependency can change a cached caller's proof.
        for(std::size_t i=worker;i<m.functions.size();i+=jobs){
            const auto& f=m.functions[i];
            auto& output=specialized[i];
            if(fold_proof[i]==3){
                LLVMFunction interval(m,f,true);interval.proven=true;interval.interval_body=true;
                output+=interval.emit(false);
            }
            if(!eligible[i])continue;
            LLVMFunction fast(m,f,true);fast.proven=true;
            output+=fast.emit(false);
            if(!f.inputs.empty()&&exported(i)){
                output+=bulk_llvm(f);
                output+=checked_batch_ffi(f);
                if(f.inputs.size()>=2){
                    output+=bulk_llvm(f,true);
                    if(x86_variants){
                        output+=bulk_llvm(f,true,"_avx2","+avx,+avx2");
                        // AVX-512VL is needed for narrow vector masks in LLVM lowering.
                        // Explicit variant callers must qualify F and VL (and the base target).
                        output+=bulk_llvm(f,true,"_avx512","+avx,+avx2,+avx512f,+avx512vl");
                    }
                }
            }
        }
    };
    std::vector<std::future<void>> pending;
    // Retain the uncached parallel path. Incremental builds enlist the caller.
    const unsigned first=cache||jobs==1?1u:0u;
    for(unsigned worker=first;worker<jobs;++worker)
        pending.push_back(std::async(std::launch::async,lower,worker));
    if(first&&jobs)lower(0);
    for(auto& task:pending)task.get();
    std::size_t retained=0;
    if(cache){
        std::map<std::string,std::string> next;
        std::size_t bytes=0;cache->hits=cache->misses=0;
        for(std::size_t i=0;i<keys.size();++i)if(!keys[i].empty()){
            if(cached[i])++cache->hits;else ++cache->misses;
            bytes+=keys[i].size()+emitted[i].size();
            if(bytes<=1048576)next.emplace(keys[i],emitted[i]);
        }
        retained=bytes;
        cache->bodies.swap(next); // retain one generation, no disk or global cache
    }
    // Keep only dependency-independent bodies in the per-function cache.
    // A callee edit can invalidate propagation without changing the caller.
    for(std::size_t i=0;i<emitted.size();++i)
        if(propagate[i])emitted[i]=checked_result_wrapper(m.functions[i],exported(i));
    std::size_t bytes=result.size();
    for(const auto& code:emitted)bytes+=code.size();
    for(const auto& code:specialized)bytes+=code.size();
    result.reserve(bytes);
    for(const auto& code:emitted)result+=code;
    for(const auto& code:specialized)result+=code;
    if(result.find("!llvm.loop !0")!=std::string::npos)result+=R"IR(
!0 = distinct !{!0, !1, !2, !3}
!1 = !{!"llvm.loop.unroll.disable"}
!2 = !{!"llvm.loop.vectorize.enable", i1 true}
!3 = !{!"llvm.loop.interleave.count", i32 2}
)IR";
    if(cache){
        cache->module_key.clear();
        cache->module_ir.clear();
        if(retained+module_key.size()+result.size()<=1048576){
            cache->module_ir=result;
            cache->module_key=std::move(module_key);
        }
    }
    return result;
}
}
