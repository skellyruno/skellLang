#pragma once
// Checked native CPU lowering. No Python, C++ source translation or fast-math.
#include "rune_wasm.h"
#include <iomanip>

namespace skell {
inline std::string llvm_type(Kind k){return k==Kind::number?"double":"i32";}
inline std::string llvm_number(double x){
    std::uint64_t bits=0;std::memcpy(&bits,&x,8);
    std::ostringstream out;out.imbue(std::locale::classic());
    out<<"0x"<<std::uppercase<<std::hex<<std::setw(16)<<std::setfill('0')<<bits;
    return out.str();
}
struct LLVMFunction {
    const Module& module;
    const Function& function;
    bool optimize;
    std::string code;
    std::vector<std::string> locals;
    unsigned next=0,labels=0;
    std::string block="entry";

    LLVMFunction(const Module& m,const Function& f,bool opt):module(m),function(f),optimize(opt){}
    void line(const std::string& s){code+="  "+s+"\n";}
    std::string instruction(const std::string& rhs){
        const auto name="%v"+std::to_string(next++);
        line(name+" = "+rhs);return name;
    }
    std::string label(){return "b"+std::to_string(labels++);}
    void enter(const std::string& name){block=name;code+=name+":\n";}
    std::string boolean(const std::string& v){return instruction("zext i1 "+v+" to i32");}
    std::string finite(const std::string& v){return instruction("call double @skell_checked_number(double "+v+")");}
    std::string expr(const Expression& e,int i){
        if(optimize){
            const auto c=constant(e,i);
            if(c.kind==Kind::number)return llvm_number(c.number);
            if(c.kind==Kind::truth)return c.truth?"1":"0";
        }
        const auto& n=e.nodes[static_cast<std::size_t>(i)];
        const auto arg=[&](int j){return expr(e,n.args[j]);};
        const auto t=llvm_type(e.types.kinds[i]);
        if(n.op==ExprOp::literal)return llvm_number(decimal(token(e,n)));
        if(n.op==ExprOp::truth)return token(e,n)=="true"?"1":"0";
        if(n.op==ExprOp::name)return locals.at(local_index(function,token(e,n)));
        if(n.op==ExprOp::positive)return arg(0);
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
            return instruction("call "+t+" @sk_"+std::string(name)+"("+args+")");
        }
        if(n.op==ExprOp::choose||n.op==ExprOp::logical_and||n.op==ExprOp::logical_or){
            const auto& condition=e.nodes[static_cast<std::size_t>(n.args[0])];
            if(optimize&&condition.op==ExprOp::truth){
                const bool yes=token(e,condition)=="true";
                if(n.op==ExprOp::choose)return arg(yes?1:2);
                if(n.op==ExprOp::logical_and)return yes?arg(1):"0";
                return yes?"1":arg(1);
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
        if(!op.empty())return finite(instruction(op+" double "+a+", "+b));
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
    std::string emit(bool exported){
        code="define "+std::string(exported?"":"internal ")+llvm_type(function.result)+" @sk_"+function.name+"(";
        for(std::size_t i=0;i<function.inputs.size();++i){
            if(i)code+=", ";
            auto name="%a"+std::to_string(i);
            code+=llvm_type(function.inputs[i].type)+" "+name;locals.push_back(name);
        }
        code+=") {\nentry:\n";
        if(!optimize||exported)for(std::size_t i=0;i<function.inputs.size();++i){
            if(function.inputs[i].type==Kind::number)(void)finite(locals[i]);
            else line("call void @skell_checked_truth(i32 "+locals[i]+")");
        }
        for(const auto& l:function.locals)locals.push_back(expr(l.expr,static_cast<int>(l.expr.nodes.size()-1)));
        auto value=expr(function.returns,static_cast<int>(function.returns.nodes.size()-1));
        line("ret "+llvm_type(function.result)+" "+value);
        code+="}\n\n";return code;
    }
};
inline std::vector<bool> reachable(const Module& m){
    std::vector<bool> keep(m.functions.size(),false);
    for(auto i:m.exports)keep[i]=true;
    const auto visit=[&](const Expression& e){
        for(const auto& n:e.nodes)if(n.op==ExprOp::call){
            const auto i=m.find(token(e,n));if(i<m.functions.size())keep[i]=true;
        }
    };
    // The verified language permits calls only to earlier declarations.
    for(std::size_t i=m.functions.size();i>0;--i)if(keep[i-1]){
        for(const auto& l:m.functions[i-1].locals)visit(l.expr);
        visit(m.functions[i-1].returns);
    }
    return keep;
}
inline std::string emit_llvm(const Module& m,bool optimize=true){
    std::string result=R"IR(; SkellLang checked native binary64 IR
declare double @llvm.fabs.f64(double)
declare double @llvm.sqrt.f64(double)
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
    const auto keep=reachable(m);
    for(std::size_t i=0;i<m.functions.size();++i){
        if(optimize&&!keep[i])continue;
        const bool exported=std::find(m.exports.begin(),m.exports.end(),i)!=m.exports.end();
        LLVMFunction f(m,m.functions[i],optimize);
        result+=f.emit(exported);
    }
    return result;
}
}
