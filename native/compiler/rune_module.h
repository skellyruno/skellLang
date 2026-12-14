#pragma once
// Canonical ASCII Rune 2 source module. No Python or external libraries.
#include "rune_semantics.h"
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace skell {
using View=std::string_view;
inline View trim(View s){
    while(!s.empty()&&(s.front()==' '||s.front()=='\t'||s.front()=='\r'))s.remove_prefix(1);
    while(!s.empty()&&(s.back()==' '||s.back()=='\t'||s.back()=='\r'))s.remove_suffix(1);
    return s;
}
inline bool prefix(View s,View p){return s.size()>=p.size()&&s.substr(0,p.size())==p;}
inline Kind kind(View s){return s=="number"?Kind::number:s=="truth"?Kind::truth:Kind::invalid;}
inline bool valid_name(View s){
    if(s.empty()||s.size()>32||s.front()<'a'||s.front()>'z'||s.find("__")!=View::npos)return false;
    for(char c:s)if(!alpha(c)&&!digit(c)&&c!='_')return false;
    for(View reserved:{"number","truth","abs","root","true","false","when","then","otherwise","and","or","not"})
        if(s==reserved)return false;
    return true;
}
struct Symbol {std::string name;Kind type;};
struct Expression {
    std::string source;
    std::vector<ExprNode> nodes;
    TypedArena types{};
    std::uint32_t cost=0;
};
struct Local {Symbol symbol;Expression expr;};
struct Function {
    std::string name;
    std::vector<Symbol> inputs;
    Kind result=Kind::invalid;
    std::vector<Local> locals;
    Expression returns;
    std::uint32_t cost=0;
};
struct Module {
    std::vector<Function> functions;
    std::vector<std::size_t> exports;
    std::size_t find(View s) const {
        for(std::size_t i=0;i<functions.size();++i)if(functions[i].name==s)return i;
        return functions.size();
    }
};
inline View token(const Expression& e,const ExprNode& n){return View(e.source).substr(n.token.start,n.token.size);}
inline std::size_t local_index(const Function& f,View name){
    for(std::size_t i=0;i<f.inputs.size();++i)if(f.inputs[i].name==name)return i;
    for(std::size_t i=0;i<f.locals.size();++i)if(f.locals[i].symbol.name==name)return f.inputs.size()+i;
    return f.inputs.size()+f.locals.size();
}
inline Kind local_kind(const Function& f,View name){
    const auto i=local_index(f,name);
    if(i<f.inputs.size())return f.inputs[i].type;
    if(i<f.inputs.size()+f.locals.size())return f.locals[i-f.inputs.size()].symbol.type;
    return Kind::invalid;
}
inline Expression parse_expression(View source,const Module& m,const Function& f){
    if(source.empty()||source.size()>512)throw std::runtime_error("expression length");
    Token tokens[128];std::size_t count=0;
    if(lex_rune(source.data(),source.size(),tokens,128,count)!=LexStatus::ok)throw std::runtime_error("invalid expression token");
    ArithmeticParser p{source.data(),tokens,count};p.full=true;
    const int root=p.expr();
    if(root<0||p.pos!=count||root!=p.used-1)throw std::runtime_error("invalid expression syntax");
    Expression e;e.source=std::string(source);
    const auto resolve=[&](const ExprNode& n,const Kind* args,bool call){
        const auto name=source.substr(n.token.start,n.token.size);
        if(!call)return local_kind(f,name);
        const auto i=m.find(name);
        if(i==m.functions.size())return Kind::invalid;
        const auto& target=m.functions[i];
        if(target.inputs.size()!=static_cast<std::size_t>(n.argc))return Kind::invalid;
        for(int j=0;j<n.argc;++j)if(target.inputs[static_cast<std::size_t>(j)].type!=args[j])return Kind::invalid;
        return target.result;
    };
    if(!type_expression(p,e.types,resolve))throw std::runtime_error("expression type mismatch or unknown symbol");
    e.nodes.assign(p.nodes,p.nodes+p.used);
    std::uint64_t cost=0;
    for(const auto& n:e.nodes){
        // Unary plus is transparent to the reference node count.
        if(n.op!=ExprOp::positive)++cost;
        if(n.op==ExprOp::call){
            auto i=m.find(token(e,n));
            if(i<m.functions.size())cost+=m.functions[i].cost;
        }
        if(cost>100000)throw std::runtime_error("expanded work budget");
    }
    e.cost=static_cast<std::uint32_t>(cost);
    return e;
}
inline Module parse_module(View source){
    if(source.size()>32768)throw std::runtime_error("source exceeds 32 KiB");
    for(unsigned char c:source)if(c>=128||(c<32&&c!='\n'&&c!='\r'&&c!='\t'))
        throw std::runtime_error("standalone compiler accepts canonical ASCII Rune 2");
    Module m;Function f;bool active=false,header=false,ended=false;
    std::size_t rows=0,line=0;
    while(!source.empty()){
        ++line;const auto end=source.find('\n');
        View s=trim(source.substr(0,end));
        if(end==View::npos)source={};else source.remove_prefix(end+1);
        if(s.empty()||s.front()=='#')continue;
        try{
            if(++rows>256)throw std::runtime_error("sentence budget");
            if(!header){if(s!="skelly rune 2")throw std::runtime_error("expected skelly rune 2");header=true;continue;}
            if(ended)throw std::runtime_error("nothing follows awaken");
            if(active){
                if(s=="skell end"){
                    if(f.returns.nodes.empty())throw std::runtime_error("missing return");
                    std::uint64_t total=f.returns.cost;
                    for(const auto& l:f.locals)total+=l.expr.cost;
                    if(total>100000)throw std::runtime_error("expanded work budget");
                    f.cost=static_cast<std::uint32_t>(total);m.functions.push_back(std::move(f));f=Function{};active=false;
                }else if(!f.returns.nodes.empty())throw std::runtime_error("return must end function");
                else if(prefix(s,"skell let ")){
                    s.remove_prefix(10);const auto sep=s.find(" = ");
                    if(sep==View::npos)throw std::runtime_error("invalid local");
                    const auto declaration=s.substr(0,sep);
                    const auto as=declaration.find(" as ");
                    const auto name=declaration.substr(0,as);
                    if(!valid_name(name)||f.locals.size()>=32||local_kind(f,name)!=Kind::invalid||m.find(name)!=m.functions.size())
                        throw std::runtime_error("invalid or duplicate local");
                    auto e=parse_expression(s.substr(sep+3),m,f);
                    const Kind t=e.types.kinds[e.nodes.size()-1];
                    if(as!=View::npos&&kind(declaration.substr(as+4))!=t)
                        throw std::runtime_error("local type mismatch for "+std::string(name));
                    f.locals.push_back(Local{Symbol{std::string(name),t},std::move(e)});
                }else if(prefix(s,"skell return ")){
                    auto e=parse_expression(s.substr(13),m,f);
                    if(e.types.kinds[e.nodes.size()-1]!=f.result)throw std::runtime_error("return type mismatch");
                    f.returns=std::move(e);
                }else throw std::runtime_error("invalid function body");
                continue;
            }
            if(prefix(s,"skell recipe ")||prefix(s,"skell function ")){
                s.remove_prefix(prefix(s,"skell recipe ")?13:15);
                const auto yields=s.find(" yields ");
                if(yields==View::npos||m.functions.size()>=32)throw std::runtime_error("invalid function declaration");
                f.result=kind(s.substr(yields+8));s=s.substr(0,yields);
                const auto with=s.find(" with ");
                const auto name=s.substr(0,with);
                if(f.result==Kind::invalid||!valid_name(name)||m.find(name)!=m.functions.size())
                    throw std::runtime_error("invalid or duplicate function");
                f.name=std::string(name);
                if(with!=View::npos){
                    s.remove_prefix(with+6);
                    if(s.empty())throw std::runtime_error("missing parameters");
                    for(;;){
                        const auto comma=s.find(',');const auto param=trim(s.substr(0,comma));
                        const auto as=param.find(" as ");
                        if(as==View::npos||f.inputs.size()>=8)throw std::runtime_error("invalid parameter");
                        const auto key=param.substr(0,as);const auto t=kind(param.substr(as+4));
                        if(!valid_name(key)||t==Kind::invalid||local_kind(f,key)!=Kind::invalid||m.find(key)!=m.functions.size())
                            throw std::runtime_error("invalid or duplicate parameter");
                        f.inputs.push_back(Symbol{std::string(key),t});
                        if(comma==View::npos)break;
                        s.remove_prefix(comma+1);
                    }
                }
                active=true;
            }else if(prefix(s,"reveal ")){
                const auto i=m.find(s.substr(7));
                if(i==m.functions.size()||std::find(m.exports.begin(),m.exports.end(),i)!=m.exports.end())
                    throw std::runtime_error("unknown or duplicate export");
                m.exports.push_back(i);
            }else if(s=="awaken")ended=true;
            else throw std::runtime_error("expected declaration, reveal or awaken");
        }catch(const std::runtime_error& e){throw std::runtime_error("line "+std::to_string(line)+": "+e.what());}
    }
    if(!header||!ended||active||m.exports.empty())throw std::runtime_error("incomplete module");
    return m;
}
}
