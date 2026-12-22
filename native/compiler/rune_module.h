#pragma once
// Canonical ASCII Rune 2 source module. No Python or external libraries.
#include "rune_semantics.h"
#include "awaken_profile.h"
#include <memory>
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
inline Kind kind(View s){return s=="number"?Kind::number:s=="truth"?Kind::truth:s=="u64"?Kind::u64:s=="u128"?Kind::u128:Kind::invalid;}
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
enum class Flow {value,variable,assign,repeat,finish,branch,alternate,join,exit};
struct Local {
    Symbol symbol;
    Expression expr;
    Flow flow=Flow::value;
    std::size_t operand=0; // assignment slot, repeat limit or matching opener
};
struct Function {
    std::size_t line=0,unit=0;
    std::string name;
    std::vector<Symbol> inputs;
    Kind result=Kind::invalid;
    std::vector<Local> locals;
    Expression returns;
    std::uint32_t cost=0;
    std::shared_ptr<const AwakenProfile> awaken_profile;
};
struct Module {
    std::vector<Function> functions;
    std::vector<std::size_t> exports;
    std::size_t find(View s) const {
        for(std::size_t i=0;i<functions.size();++i)if(functions[i].name==s)return i;
        return functions.size();
    }
};
inline bool has_exact_words(const Function& f,Kind only=Kind::invalid){
    const auto matches=[&](Kind k){return only==Kind::invalid?exact_word(k):k==only;};
    const auto expression=[&](const Expression& e){
        for(std::size_t i=0;i<e.nodes.size();++i)if(matches(e.types.kinds[i]))return true;
        return false;
    };
    if(matches(f.result))return true;
    for(const auto& input:f.inputs)if(matches(input.type))return true;
    for(const auto& l:f.locals)if(matches(l.symbol.type)||expression(l.expr))return true;
    return expression(f.returns);
}
inline Kind word_builtin(View key,int argc,const Kind* args){
    if(argc==1){
        if((key=="lo32"||key=="hi32")&&args[0]==Kind::u64)return Kind::number;
        if((key=="lo64"||key=="hi64")&&args[0]==Kind::u128)return Kind::u64;
    }
    if(argc!=2)return Kind::invalid;
    if(args[0]==Kind::number&&args[1]==Kind::number){
        if(key=="pack64")return Kind::u64;
        if(key=="add32"||key=="sub32"||key=="mul32"||key=="xor32"||
           key=="and32"||key=="or32"||key=="rotl32")return Kind::number;
    }
    if(args[0]==Kind::u64&&args[1]==Kind::u64){
        if(key=="pack128")return Kind::u128;
        if(key=="and64"||key=="or64"||key=="xor64"||key=="rotl64"||
           key=="shl64"||key=="shr64"||key=="rem64")return Kind::u64;
    }
    if(args[0]==Kind::u128&&args[1]==Kind::u128&&
       (key=="and128"||key=="or128"||key=="xor128"))return Kind::u128;
    return Kind::invalid;
}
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
// A lookup addresses immutable eager slots, never raw memory. The names
// and length are resolved from the currently visible local declarations.
inline std::vector<std::size_t> numeric_slots(const Function& f,View name){
    std::vector<std::size_t> slots;
    const std::string start=std::string(name)+"[";
    for(std::size_t i=0;i<f.locals.size();++i){
        const auto& symbol=f.locals[i].symbol;
        if(!prefix(symbol.name,start))continue;
        if(symbol.type!=Kind::number||symbol.name!=start+std::to_string(slots.size())+"]")
            throw std::runtime_error("invalid collection layout");
        slots.push_back(f.inputs.size()+i);
    }
    return slots;
}
inline std::string length_key(View name){return std::string(name)+".#length";}
inline std::size_t length_slot(const Function& f,View name){return local_index(f,length_key(name));}
inline bool has_length(const Function& f,View name){
    return length_slot(f,name)<f.inputs.size()+f.locals.size();
}
inline std::string fill_key(View name){return std::string(name)+".#fill";}
inline std::size_t fill_slot(const Function& f,View name){return local_index(f,fill_key(name));}
inline bool has_fill(const Function& f,View name){return fill_slot(f,name)<f.inputs.size()+f.locals.size();}
inline ExprOp heap_kind(const Function& f,View name){
    const auto slot=length_slot(f,name);
    if(slot>=f.inputs.size()&&slot<f.inputs.size()+f.locals.size())
        return f.locals[slot-f.inputs.size()].expr.nodes.back().op;
    return ExprOp::literal;
}
inline bool is_mut_borrow(ExprOp op){return op==ExprOp::heap_borrow_mut||op==ExprOp::heap_text_borrow_mut;}
inline bool is_borrow_op(ExprOp op){return op==ExprOp::heap_borrow||op==ExprOp::heap_text_borrow||is_mut_borrow(op);}
inline bool is_move_op(ExprOp op){return op==ExprOp::heap_move||op==ExprOp::heap_text_move;}
inline bool is_alloc_op(ExprOp op){return op==ExprOp::heap_alloc||op==ExprOp::heap_text_alloc;}
inline bool has_heap(const Function& f,View name){
    const auto op=heap_kind(f,name);
    return is_alloc_op(op)||is_move_op(op)||is_borrow_op(op);
}
inline bool heap_text(const Function& f,View name){
    const auto op=heap_kind(f,name);
    return op==ExprOp::heap_text_alloc||op==ExprOp::heap_text_move||op==ExprOp::heap_text_borrow||op==ExprOp::heap_text_borrow_mut;
}
inline bool heap_live(const Function& f,View name){
    if(!has_heap(f,name))return false;
    for(const auto& l:f.locals){
        const auto& n=l.expr.nodes.back();
        if((is_move_op(n.op)||n.op==ExprOp::heap_release||n.op==ExprOp::heap_endborrow)&&token(l.expr,n)==name)return false;
    }
    return true;
}
inline bool heap_readable(const Function& f,View name){
    if(!heap_live(f,name))return false;
    for(const auto& l:f.locals){
        const auto& n=l.expr.nodes.back();
        if(is_mut_borrow(n.op)&&token(l.expr,n)==name&&
           heap_live(f,View(l.symbol.name).substr(0,l.symbol.name.size()-8)))return false;
    }
    return true;
}
inline bool heap_writable(const Function& f,View name){
    if(!heap_live(f,name)||is_borrow_op(heap_kind(f,name)))return false;
    for(const auto& l:f.locals){
        const auto& n=l.expr.nodes.back();
        if(!is_borrow_op(n.op)||token(l.expr,n)!=name)continue;
        const auto alias=View(l.symbol.name).substr(0,l.symbol.name.size()-8);
        if(heap_live(f,alias))return false;
    }
    return true;
}
inline bool heap_can_store(const Function& f,View name){
    return (is_mut_borrow(heap_kind(f,name))&&heap_readable(f,name))||heap_writable(f,name);
}
inline Expression heap_statement(ExprOp op,View name){
    Expression e;e.source=std::string(name);
    ExprNode n{};n.op=op;n.token={0,name.size()};e.nodes.push_back(n);
    e.types.kinds[0]=Kind::number;e.cost=1;return e;
}
inline bool uses_heap(const Function& f){
    for(const auto& l:f.locals)if(is_alloc_op(l.expr.nodes.back().op))return true;
    return false;
}
inline bool uses_heap(const Module& m){
    for(const auto& f:m.functions)if(uses_heap(f))return true;
    return false;
}
inline Expression slot_expression(View name){
    Expression e;e.source=std::string(name);ExprNode n{};n.op=ExprOp::name;n.token={0,name.size()};
    e.nodes.push_back(n);e.types.kinds[0]=Kind::number;e.cost=1;return e;
}
inline std::string shape_key(View name,std::size_t axis){return std::string(name)+".#axis"+std::to_string(axis);}
// Outside the admissible static extent domain. Dynamic axes carry
// immutable checked extents in hidden scalar slots, copied on aliasing.
inline constexpr std::size_t dynamic_axis=1048577;
inline std::size_t tensor_axis(const Function& f,View name,std::size_t axis){
    const auto i=local_index(f,shape_key(name,axis));
    if(i>=f.inputs.size()+f.locals.size())return 0;
    const auto& e=f.locals.at(i-f.inputs.size()).expr;
    if(e.nodes.back().op==ExprOp::dimension||e.nodes.back().op==ExprOp::name)return dynamic_axis;
    return static_cast<std::size_t>(std::stoul(e.source));
}
inline std::vector<std::size_t> tensor_shape(const Function& f,View name){
    std::vector<std::size_t> shape;
    for(std::size_t axis=0;axis<4;++axis){
        const auto extent=tensor_axis(f,name,axis);
        if(!extent)break;
        shape.push_back(extent);
    }
    return shape;
}
inline std::vector<View> split_indices(View source,std::size_t maximum=4){
    std::vector<View> parts;
    std::size_t start=0;int depth=0;
    for(std::size_t i=0;i<=source.size();++i){
        if(i<source.size()){
            if(source[i]=='(')++depth;
            if(source[i]==')')--depth;
            if(depth<0)throw std::runtime_error("unbalanced tensor expression");
            if(source[i]!=','||depth)continue;
        }
        auto part=trim(source.substr(start,i-start));
        if(depth||part.empty()||parts.size()>=maximum)throw std::runtime_error("invalid tensor indices");
        parts.push_back(part);start=i+1;
    }
    return parts;
}
// Append a bounded typed expression, remapping every source span and node
// index. No new runtime operation or unchecked address arithmetic.
inline int append_expression(Expression& target,const Expression& value){
    if(target.nodes.size()+value.nodes.size()>64||
       target.source.size()+1+value.source.size()>512||
       static_cast<std::uint64_t>(target.cost)+value.cost>100000)
        throw std::runtime_error("tensor expression budget");
    const auto base=static_cast<int>(target.nodes.size());
    const auto offset=target.source.size()+1;
    target.source+=' ';target.source+=value.source;
    for(std::size_t i=0;i<value.nodes.size();++i){
        auto n=value.nodes[i];n.token.start+=offset;
        for(int j=0;j<n.argc;++j)n.args[j]+=base;
        target.types.kinds[target.nodes.size()]=value.types.kinds[i];target.nodes.push_back(n);
    }
    target.cost+=value.cost;
    return static_cast<int>(target.nodes.size()-1);
}
inline int tensor_binary(Expression& e,ExprOp op,int a,int b){
    if(e.nodes.size()>=64||e.cost>=100000)throw std::runtime_error("tensor expression budget");
    ExprNode n{};n.op=op;n.args[0]=a;n.args[1]=b;n.argc=2;
    e.types.kinds[e.nodes.size()]=Kind::number;e.nodes.push_back(n);++e.cost;
    return static_cast<int>(e.nodes.size()-1);
}
inline int tensor_checked_axis(Expression& e,int child,std::size_t extent){
    if(e.nodes.size()>=64||e.cost>=100000)throw std::runtime_error("tensor expression budget");
    const auto limit=std::to_string(extent-1);
    if(e.source.size()+1+limit.size()>512)throw std::runtime_error("tensor source budget");
    const auto offset=e.source.size()+1;e.source+=' ';e.source+=limit;
    ExprNode n{};n.op=ExprOp::checked_count;n.token={offset,limit.size()};n.args[0]=child;n.argc=1;
    e.types.kinds[e.nodes.size()]=Kind::number;e.nodes.push_back(n);++e.cost;
    return static_cast<int>(e.nodes.size()-1);
}
inline constexpr std::size_t fold_limit=1024;
inline Expression parse_expression(View source,const Module& m,const Function& f){
    if(prefix(source,"fold ")){
        if(source.size()>512)throw std::runtime_error("fold source budget");
        const auto over=source.find(" over ",5),from=source.find(" from ",5);
        if(over==View::npos||from==View::npos||from<=over+6)
            throw std::runtime_error("expected fold STEP over COUNT from INITIAL");
        const auto name=source.substr(5,over-5);
        const auto id=m.find(name);
        if(!valid_name(name)||id==m.functions.size())throw std::runtime_error("unknown fold recipe");
        const auto& step=m.functions[id];
        if(step.inputs.size()<2||step.inputs.size()>6||step.result!=Kind::number)
            throw std::runtime_error("fold requires two to six numerical parameters");
        for(const auto& input:step.inputs)if(input.type!=Kind::number)
            throw std::runtime_error("fold requires numeric parameters");
        const auto with=source.find(" with ",from+6);
        const auto count=source.substr(over+6,from-over-6);
        const auto initial=source.substr(from+6,with==View::npos?View::npos:with-from-6);
        std::vector<View> captures;
        if(with!=View::npos)captures=split_indices(source.substr(with+6));
        if(captures.size()+2!=step.inputs.size())throw std::runtime_error("fold capture arity");
        // Keep operands ordinary scalar syntax. The step may itself invoke
        // earlier verified recipes; its full expanded cost is charged.
        const auto ordinary=[](View v){
            return !prefix(v,"fold ")&&!prefix(v,"cell ")&&!prefix(v,"lookup ")&&!prefix(v,"length ");
        };
        if(!ordinary(count)||!ordinary(initial))throw std::runtime_error("fold operands require scalar expressions or locals");
        Expression e;
        const auto c=parse_expression(count,m,f),v=parse_expression(initial,m,f);
        if(c.types.kinds[c.nodes.size()-1]!=Kind::number||v.types.kinds[v.nodes.size()-1]!=Kind::number)
            throw std::runtime_error("fold count and initial value must be numeric");
        const int a=append_expression(e,c),b=append_expression(e,v);
        int args[8]{a,b};
        for(std::size_t j=0;j<captures.size();++j){
            if(!ordinary(captures[j]))throw std::runtime_error("fold captures require ordinary numeric expressions");
            const auto value=parse_expression(captures[j],m,f);
            if(value.types.kinds[value.nodes.size()-1]!=Kind::number)throw std::runtime_error("fold capture type");
            args[j+2]=append_expression(e,value);
        }
        const auto cost=static_cast<std::uint64_t>(e.cost)+fold_limit*(static_cast<std::uint64_t>(step.cost)+4)+1;
        if(cost>100000||e.nodes.size()>=64||e.source.size()+1+name.size()>512)
            throw std::runtime_error("fold expanded work budget");
        const auto offset=e.source.size()+1;e.source+=' ';e.source+=name;
        ExprNode n{};n.op=ExprOp::fold;n.token={offset,name.size()};n.argc=static_cast<int>(2+captures.size());
        for(int j=0;j<n.argc;++j)n.args[j]=args[j];
        e.types.kinds[e.nodes.size()]=Kind::number;e.nodes.push_back(n);e.cost=static_cast<std::uint32_t>(cost);
        return e;
    }
    if(prefix(source,"cell ")){
        if(source.size()>512)throw std::runtime_error("tensor expression length");
        const auto at=source.find(" at ",5);
        if(at==View::npos)throw std::runtime_error("expected cell TENSOR at INDICES");
        const auto name=source.substr(5,at-5);
        if(!valid_name(name))throw std::runtime_error("invalid tensor name");
        if(has_heap(f,name)&&!heap_readable(f,name))throw std::runtime_error("tensor owner unavailable");
        const auto shape=tensor_shape(f,name);
        const auto indices=split_indices(source.substr(at+4));
        if(shape.empty()||indices.size()!=shape.size())throw std::runtime_error("tensor rank mismatch");
        Expression e;
        int flat=-1;
        for(std::size_t axis=0;axis<shape.size();++axis){
            // Disallow recursively nested synthetic collection expressions.
            const auto part=indices[axis];
            if(prefix(part,"cell ")||prefix(part,"lookup "))throw std::runtime_error("nested tensor index requires local");
            if(flat>=0){
                const auto stride=append_expression(e,shape[axis]==dynamic_axis?slot_expression(shape_key(name,axis)):parse_expression(std::to_string(shape[axis]),m,f));
                flat=tensor_binary(e,ExprOp::mul,flat,stride);
            }
            const auto index=parse_expression(part,m,f);
            if(index.types.kinds[index.nodes.size()-1]!=Kind::number)throw std::runtime_error("tensor index must be number");
            const auto child=append_expression(e,index);
            int checked;
            if(shape[axis]==dynamic_axis){
                const auto extent=append_expression(e,slot_expression(shape_key(name,axis)));
                checked=tensor_binary(e,ExprOp::checked_count,child,extent);
            }else checked=tensor_checked_axis(e,child,shape[axis]);
            flat=flat<0?checked:tensor_binary(e,ExprOp::add,flat,checked);
        }
        if(e.nodes.size()>=64||e.source.size()+name.size()+1>512)throw std::runtime_error("tensor lookup budget");
        const auto offset=e.source.size()+1;e.source+=' ';e.source+=name;
        ExprNode n{};n.op=ExprOp::lookup;n.token={offset,name.size()};n.args[0]=flat;n.argc=1;
        e.types.kinds[e.nodes.size()]=Kind::number;e.nodes.push_back(n);
        e.cost+=static_cast<std::uint32_t>(numeric_slots(f,name).size()+1);
        if(e.cost>100000)throw std::runtime_error("tensor work budget");
        return e;
    }
    if(prefix(source,"length ")){
        const auto name=source.substr(7);
        if(!valid_name(name))throw std::runtime_error("invalid length operand");
        if(has_heap(f,name)){
            if(!heap_readable(f,name))throw std::runtime_error("heap owner unavailable: moved, released or exclusively borrowed");
            return heap_statement(ExprOp::heap_length,name);
        }
        if(has_length(f,name))return slot_expression(length_key(name));
        const auto slots=numeric_slots(f,name);
        if(slots.empty())throw std::runtime_error("length requires existing collection");
        return parse_expression(std::to_string(slots.size()),m,f);
    }
    if(prefix(source,"lookup ")){
        const auto split=source.find(" at ",7);
        if(split==View::npos||source.size()>512)throw std::runtime_error("invalid lookup syntax");
        const auto name=source.substr(7,split-7);
        if(!valid_name(name))throw std::runtime_error("invalid collection name");
        if(!tensor_shape(f,name).empty())throw std::runtime_error("tensor requires cell indexing");
        if(has_heap(f,name)&&!heap_readable(f,name))throw std::runtime_error("heap owner unavailable: moved, released or exclusively borrowed");
        const auto slots=numeric_slots(f,name);
        if(slots.empty()&&!has_length(f,name))throw std::runtime_error("lookup requires existing collection");
        // Prevent recursively nested lookup syntax. General arithmetic and
        // checked calls are allowed in the single index expression.
        const auto index=source.substr(split+4);
        if(prefix(index,"lookup "))throw std::runtime_error("nested lookup requires a local");
        auto e=parse_expression(index,m,f);
        if(e.types.kinds[e.nodes.size()-1]!=Kind::number||e.nodes.size()>=64)
            throw std::runtime_error("lookup index must be number");
        const int child=static_cast<int>(e.nodes.size()-1);
        const auto offset=e.source.size()+1;
        e.source+=" ";e.source+=name;
        ExprNode node{};node.op=ExprOp::lookup;node.token={offset,name.size()};node.args[0]=child;node.argc=1;
        e.types.kinds[e.nodes.size()]=Kind::number;e.nodes.push_back(node);
        if(e.cost+slots.size()+1>100000)throw std::runtime_error("expanded lookup work budget");
        e.cost+=static_cast<std::uint32_t>(slots.size()+1);
        return e;
    }
    if(source.empty()||source.size()>512)throw std::runtime_error("expression length");
    Token tokens[128];std::size_t count=0;
    if(lex_rune(source.data(),source.size(),tokens,128,count,true)!=LexStatus::ok)throw std::runtime_error("invalid expression token");
    ArithmeticParser p{source.data(),tokens,count};p.full=true;
    const int root=p.expr();
    if(root<0||p.pos!=count||root!=p.used-1)throw std::runtime_error("invalid expression syntax");
    Expression e;e.source=std::string(source);
    const auto resolve=[&](const ExprNode& n,const Kind* args,bool call){
        const auto name=source.substr(n.token.start,n.token.size);
        if(!call){
            const auto resolved=local_kind(f,name);
            const auto bracket=name.find('[');
            if(bracket!=View::npos&&(has_length(f,name.substr(0,bracket))||!tensor_shape(f,name.substr(0,bracket)).empty()))
                throw std::runtime_error("runtime-length collection requires lookup");
            if(resolved==Kind::invalid&&bracket!=View::npos)
                throw std::runtime_error("unknown collection or index out of bounds at expression column "+
                                         std::to_string(n.token.start+1));
            return resolved;
        }
        const auto i=m.find(name);
        if(i==m.functions.size()){
            if((name=="floor"||name=="ceil")&&n.argc==1&&args[0]==Kind::number)
                return Kind::number;
            return word_builtin(name,n.argc,args);
        }
        const auto& target=m.functions[i];
        if(target.inputs.size()!=static_cast<std::size_t>(n.argc))return Kind::invalid;
        for(int j=0;j<n.argc;++j)if(target.inputs[static_cast<std::size_t>(j)].type!=args[j])return Kind::invalid;
        return target.result;
    };
    if(!type_expression(p,e.types,resolve))throw std::runtime_error("expression type mismatch or unknown symbol");
    e.nodes.assign(p.nodes,p.nodes+p.used);
    for(auto& node:e.nodes)if(node.op==ExprOp::call&&m.find(token(e,node))==m.functions.size()){
        Kind args[8]{};
        for(int j=0;j<node.argc;++j)args[j]=e.types.kinds[node.args[j]];
        if(token(e,node)=="floor"||token(e,node)=="ceil")node.op=ExprOp::rounding;
        else if(word_builtin(token(e,node),node.argc,args)!=Kind::invalid)node.op=ExprOp::word;
    }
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
// A fixed collection owns eager scalar locals. Its indexed names cannot
// collide with grammar identifiers. Both backends use existing local slots.
inline bool collection_name(const Function& f,View name){
    for(const auto& l:f.locals){
        const View key=l.symbol.name;
        if(key.size()>name.size()&&(key[name.size()]=='['||key[name.size()]=='.')&&prefix(key,name))return true;
    }
    return false;
}
inline void collection(Function& f,const Module& m,View name,View items,bool record){
    if(items.size()<3||items.size()>512||items.front()!=(record?'{':'[')||items.back()!=(record?'}':']'))
        throw std::runtime_error("expected nonempty collection literal");
    items.remove_prefix(1);items.remove_suffix(1);
    std::vector<Local> elements;
    std::size_t start=0;
    int depth=0;
    for(std::size_t i=0;i<=items.size();++i){
        if(i<items.size()){
            if(items[i]=='(')++depth;
            if(items[i]==')'&&--depth<0)throw std::runtime_error("invalid collection literal");
            if(items[i]!=','||depth)continue;
        }
        if(depth||elements.size()+f.locals.size()>=32)throw std::runtime_error("invalid collection literal or local limit");
        auto item=trim(items.substr(start,i-start));
        std::string key(name);
        if(record){
            const auto sep=item.find(':');
            const auto field=trim(item.substr(0,sep));
            if(sep==View::npos||!valid_name(field))throw std::runtime_error("invalid record field");
            key+=".";key+=field;
            for(const auto& old:elements)if(old.symbol.name==key)throw std::runtime_error("duplicate record field");
            item=trim(item.substr(sep+1));
        }else key+="["+std::to_string(elements.size())+"]";
        auto value=parse_expression(item,m,f);
        const auto type=value.types.kinds[value.nodes.size()-1];
        if(!record&&type!=Kind::number)throw std::runtime_error("numbers element must be numeric");
        elements.push_back(Local{Symbol{std::move(key),type},std::move(value)});
        start=i+1;
    }
    for(auto& l:elements)f.locals.push_back(std::move(l));
}
// Rank 2-4 fixed tensors, with row-major cells and independently checked axes.
inline void tensor_literal(Function& f,const Module& m,View name,View value){
    const auto colon=value.find(": ");
    if(colon==View::npos)throw std::runtime_error("expected tensor SHAPE: [VALUES]");
    const auto extents=split_indices(value.substr(0,colon));
    if(extents.size()<2)throw std::runtime_error("tensor needs rank 2-4");
    std::vector<std::size_t> shape;std::size_t total=1;
    for(auto extent:extents){
        if(extent.empty()||extent.size()>2)throw std::runtime_error("invalid tensor extent");
        std::size_t n=0;
        for(char c:extent){if(c<'0'||c>'9')throw std::runtime_error("constant tensor extent required");n=n*10+static_cast<std::size_t>(c-'0');}
        if(!n||n>32||total>32/n)throw std::runtime_error("tensor size budget");
        total*=n;shape.push_back(n);
    }
    if(f.locals.size()+total+shape.size()>32)throw std::runtime_error("tensor slot budget");
    collection(f,m,name,value.substr(colon+2),false);
    if(numeric_slots(f,name).size()!=total)throw std::runtime_error("tensor shape/value mismatch");
    for(std::size_t i=0;i<shape.size();++i)
        f.locals.push_back({{shape_key(name,i),Kind::number},parse_expression(std::to_string(shape[i]),m,f)});
}
// Copy a fixed collection into a new immutable value with runtime logical
// length. All source elements were already evaluated; inactive capacity
// remains inaccessible. No raw pointers or heap allocation in generated code.
inline void take_collection(Function& f,const Module& m,View name,View value){
    const auto split=value.find(" from ",5);
    if(split==View::npos)throw std::runtime_error("expected take COUNT from COLLECTION");
    const auto from=value.substr(split+6);
    if(!tensor_shape(f,from).empty())throw std::runtime_error("take requires a numbers collection");
    if(!valid_name(from)||has_length(f,from))throw std::runtime_error("take needs a fixed numbers source");
    const auto slots=numeric_slots(f,from);
    if(slots.empty()||f.locals.size()+slots.size()+1>32)throw std::runtime_error("take collection capacity");
    auto count=parse_expression(value.substr(5,split-5),m,f);
    if(count.types.kinds[count.nodes.size()-1]!=Kind::number||count.nodes.size()>=64)
        throw std::runtime_error("take count must be numeric");
    const int child=static_cast<int>(count.nodes.size()-1);
    const auto capacity=std::to_string(slots.size());
    const auto offset=count.source.size()+1;
    count.source+=" ";count.source+=capacity;
    ExprNode check{};check.op=ExprOp::checked_count;check.token={offset,capacity.size()};check.args[0]=child;check.argc=1;
    count.types.kinds[count.nodes.size()]=Kind::number;count.nodes.push_back(check);++count.cost;
    std::vector<Local> elements;
    elements.push_back({{length_key(name),Kind::number},std::move(count)});
    for(std::size_t i=0;i<slots.size();++i){
        const auto index="["+std::to_string(i)+"]";
        elements.push_back({{std::string(name)+index,Kind::number},slot_expression(std::string(from)+index)});
    }
    for(auto& element:elements)f.locals.push_back(std::move(element));
}
// Uniform collections have a dynamic logical length and a single owned
// scalar value. They never allocate or expose a million redundant cells.
inline void repeat_collection(Function& f,const Module& m,View name,View value){
    const auto split=value.find(" of ",7);
    if(split==View::npos||f.locals.size()+2>32)throw std::runtime_error("expected repeat COUNT of VALUE");
    auto count=parse_expression(value.substr(7,split-7),m,f);
    auto fill=parse_expression(value.substr(split+4),m,f);
    if(count.types.kinds[count.nodes.size()-1]!=Kind::number||fill.types.kinds[fill.nodes.size()-1]!=Kind::number||count.nodes.size()>=64)
        throw std::runtime_error("repeat requires numeric length and value");
    const int child=static_cast<int>(count.nodes.size()-1);
    const auto offset=count.source.size()+1;
    count.source+=" 1048576";
    ExprNode check{};check.op=ExprOp::checked_count;check.token={offset,7};check.args[0]=child;check.argc=1;
    count.types.kinds[count.nodes.size()]=Kind::number;count.nodes.push_back(check);++count.cost;
    f.locals.push_back({{length_key(name),Kind::number},std::move(count)});
    f.locals.push_back({{fill_key(name),Kind::number},std::move(fill)});
}
// Heap owners are private to one recipe invocation. They cannot appear in
// scalar parameters or returns, cannot alias, and cannot be copied.
inline void allocate_expression(Function& f,View name,Expression e,bool text){
    std::size_t owners=0;
    for(const auto& l:f.locals)if(is_alloc_op(l.expr.nodes.back().op))++owners;
    if(owners>=4||f.locals.size()>=32)throw std::runtime_error("heap owner budget");
    if(e.types.kinds[e.nodes.size()-1]!=Kind::number||e.nodes.size()>=64)
        throw std::runtime_error("allocate requires numeric length");
    const int child=static_cast<int>(e.nodes.size()-1);
    const auto offset=e.source.size()+1;
    e.source+=" ";e.source+=name;
    ExprNode n{};n.op=text?ExprOp::heap_text_alloc:ExprOp::heap_alloc;n.token={offset,name.size()};n.args[0]=child;n.argc=1;
    e.types.kinds[e.nodes.size()]=Kind::number;e.nodes.push_back(n);++e.cost;
    f.locals.push_back({{length_key(name),Kind::number},std::move(e)});
}
inline void allocate_collection(Function& f,const Module& m,View name,View count_source,bool text=false){
    allocate_expression(f,name,parse_expression(count_source,m,f),text);
}
inline void put_collection(Function& f,const Module& m,View statement){
    const auto at=statement.find(" at ");
    const auto eq=at==View::npos?View::npos:statement.find(" = ",at+4);
    if(at==View::npos||eq==View::npos||f.locals.size()>=32)throw std::runtime_error("expected put OWNER at INDEX = VALUE");
    const auto name=statement.substr(0,at);
    if(!valid_name(name)||!heap_can_store(f,name))throw std::runtime_error("put requires an unborrowed owner or exclusive borrow");
    Expression index;
    if(!tensor_shape(f,name).empty()){
        index=parse_expression("cell "+std::string(statement.substr(0,eq)),m,f);
        // Reuse the verified multidimensional index; replace the final
        // read with a store. The flattened index is the preceding root.
        if(index.nodes.back().op!=ExprOp::lookup)throw std::logic_error("tensor store index");
        index.nodes.pop_back();
    }else index=parse_expression(statement.substr(at+4,eq-at-4),m,f);
    auto value=parse_expression(statement.substr(eq+3),m,f);
    if(index.types.kinds[index.nodes.size()-1]!=Kind::number||value.types.kinds[value.nodes.size()-1]!=Kind::number||
        index.nodes.size()+value.nodes.size()+1>64||static_cast<std::uint64_t>(index.cost)+value.cost+1>100000)
        throw std::runtime_error("put numeric expression budget");
    const int first=static_cast<int>(index.nodes.size()-1),base=static_cast<int>(index.nodes.size());
    const auto offset=index.source.size()+1;
    index.source+=" ";index.source+=value.source;
    for(std::size_t i=0;i<value.nodes.size();++i){
        auto n=value.nodes[i];n.token.start+=offset;
        for(int j=0;j<n.argc;++j)n.args[j]+=base;
        index.types.kinds[index.nodes.size()]=value.types.kinds[i];index.nodes.push_back(n);
    }
    const int second=static_cast<int>(index.nodes.size()-1);
    const auto name_offset=index.source.size()+1;index.source+=" ";index.source+=name;
    ExprNode n{};n.op=ExprOp::heap_store;n.token={name_offset,name.size()};n.args[0]=first;n.args[1]=second;n.argc=2;
    index.types.kinds[index.nodes.size()]=Kind::number;index.nodes.push_back(n);index.cost+=value.cost+1;
    f.locals.push_back({{std::string(name)+".#put"+std::to_string(f.locals.size()),Kind::number},std::move(index)});
}
inline void move_collection(Function& f,View destination,View source,bool text=false,bool tensor=false){
    if(!valid_name(source)||!heap_writable(f,source)||heap_text(f,source)!=text||(!tensor_shape(f,source).empty())!=tensor||f.locals.size()>=32)
        throw std::runtime_error("move requires matching unborrowed live heap owner");
    f.locals.push_back({{length_key(destination),Kind::number},heap_statement(text?ExprOp::heap_text_move:ExprOp::heap_move,source)});
}
inline void borrow_collection(Function& f,View destination,View source,bool text=false,bool exclusive=false,bool tensor=false){
    if(!valid_name(source)||!heap_readable(f,source)||is_borrow_op(heap_kind(f,source))||
       (exclusive&&!heap_writable(f,source))||heap_text(f,source)!=text||(!tensor_shape(f,source).empty())!=tensor||f.locals.size()>=32)
        throw std::runtime_error("borrow requires matching available heap owner");
    const auto op=exclusive?(text?ExprOp::heap_text_borrow_mut:ExprOp::heap_borrow_mut):
                            (text?ExprOp::heap_text_borrow:ExprOp::heap_borrow);
    f.locals.push_back({{length_key(destination),Kind::number},heap_statement(op,source)});
}
inline void end_borrow(Function& f,View name){
    if(!valid_name(name)||!heap_live(f,name)||!is_borrow_op(heap_kind(f,name))||f.locals.size()>=32)
        throw std::runtime_error("endborrow requires live borrow");
    f.locals.push_back({{std::string(name)+".#endborrow",Kind::number},heap_statement(ExprOp::heap_endborrow,name)});
}
inline void release_collection(Function& f,View name){
    if(!valid_name(name)||!heap_writable(f,name)||f.locals.size()>=32)
        throw std::runtime_error("release requires unborrowed live heap owner");
    f.locals.push_back({{std::string(name)+".#release",Kind::number},heap_statement(ExprOp::heap_release,name)});
}
inline void resize_collection(Function& f,const Module& m,View statement){
    const auto split=statement.find(" to ");
    if(split==View::npos||f.locals.size()>=32)throw std::runtime_error("expected resize OWNER to COUNT");
    const auto name=statement.substr(0,split);
    if(!valid_name(name)||!heap_writable(f,name)||!tensor_shape(f,name).empty())throw std::runtime_error("resize requires unborrowed non-tensor heap owner");
    auto e=parse_expression(statement.substr(split+4),m,f);
    if(e.types.kinds[e.nodes.size()-1]!=Kind::number||e.nodes.size()>=64)
        throw std::runtime_error("resize requires numeric length");
    const int child=static_cast<int>(e.nodes.size()-1);
    const auto offset=e.source.size()+1;e.source+=" ";e.source+=name;
    ExprNode n{};n.op=ExprOp::heap_resize;n.token={offset,name.size()};n.args[0]=child;n.argc=1;
    e.types.kinds[e.nodes.size()]=Kind::number;e.nodes.push_back(n);++e.cost;
    f.locals.push_back({{std::string(name)+".#resize"+std::to_string(f.locals.size()),Kind::number},std::move(e)});
}
// Runtime extents are captured once, before allocation.
// The total size is checked before emitting an allocation. Aliases copy
// immutable shape metadata, not payload; flat resize is forbidden.
inline void heap_tensor(Function& f,const Module& m,View name,View value){
    std::vector<std::size_t> shape;
    View origin;
    if(prefix(value,"allocate ")){
        const auto extents=split_indices(value.substr(9));
        if(extents.size()<2)throw std::runtime_error("tensor rank 2-4");
        std::size_t total=1;
        for(auto extent:extents){
            if(valid_name(extent)&&local_kind(f,extent)==Kind::number){
                shape.push_back(dynamic_axis);continue;
            }
            if(extent.empty()||extent.size()>7)throw std::runtime_error("tensor extent");
            std::size_t n=0;
            for(char c:extent){
                if(c<'0'||c>'9')throw std::runtime_error("constant tensor extent required");
                n=n*10+static_cast<std::size_t>(c-'0');
            }
            if(!n||n>1048576||total>1048576/n)throw std::runtime_error("tensor heap budget");
            total*=n;shape.push_back(n);
        }
        if(f.locals.size()+shape.size()+1>32)throw std::runtime_error("tensor slot budget");
        if(std::find(shape.begin(),shape.end(),dynamic_axis)!=shape.end()){
            Expression product;
            int size=-1;
            for(std::size_t i=0;i<shape.size();++i){
                auto dim=parse_expression(extents[i],m,f);
                if(shape[i]==dynamic_axis){
                    ExprNode guard{};guard.op=ExprOp::dimension;guard.argc=1;guard.args[0]=0;
                    dim.types.kinds[1]=Kind::number;dim.nodes.push_back(guard);++dim.cost;
                }
                const auto key=shape_key(name,i);
                f.locals.push_back({{key,Kind::number},std::move(dim)});
                const auto next=append_expression(product,slot_expression(key));
                size=size<0?next:tensor_binary(product,ExprOp::mul,size,next);
            }
            allocate_expression(f,name,std::move(product),false);
            return;
        }
        allocate_collection(f,m,name,std::to_string(total));
    }else{
        const bool move=prefix(value,"move "),mut=prefix(value,"borrowmut "),borrow=prefix(value,"borrow ");
        if(!move&&!mut&&!borrow)throw std::runtime_error("tensor initializer");
        const auto source=value.substr(move?5:mut?10:7);
        origin=source;
        shape=tensor_shape(f,source);
        if(shape.empty()||f.locals.size()+shape.size()+1>32)throw std::runtime_error("tensor shape or slot budget");
        if(move)move_collection(f,name,source,false,true);
        else borrow_collection(f,name,source,false,mut,true);
    }
    for(std::size_t i=0;i<shape.size();++i)
        f.locals.push_back({{shape_key(name,i),Kind::number},shape[i]==dynamic_axis?slot_expression(shape_key(origin,i)):parse_expression(std::to_string(shape[i]),m,f)});
}
// Sequential scan over a checked slice of an owned numeric buffer. The
// earlier step recipe receives (accumulator, old cell, absolute index,
// invariant captures...). Each result becomes both accumulator and cell.
inline void scan_collection(Function& f,const Module& m,View statement){
    const auto at=statement.find(" at "),over=statement.find(" over "),using_pos=statement.find(" using "),from=statement.find(" from ");
    if(at==View::npos||over==View::npos||using_pos==View::npos||from==View::npos||
       !(at+4<over&&over+6<using_pos&&using_pos+7<from)||f.locals.size()>=32)
        throw std::runtime_error("expected scan OWNER at START over COUNT using STEP from INITIAL");
    const auto owner=statement.substr(0,at),stepname=statement.substr(using_pos+7,from-using_pos-7);
    if(!valid_name(owner)||!heap_can_store(f,owner)||heap_text(f,owner)||!valid_name(stepname))
        throw std::runtime_error("scan requires writable numerical heap and step");
    const auto id=m.find(stepname);
    if(id==m.functions.size())throw std::runtime_error("unknown scan step");
    const auto& step=m.functions[id];
    const auto with=statement.find(" with ",from+6);
    std::vector<View> captures;
    if(with!=View::npos)captures=split_indices(statement.substr(with+6));
    if(step.inputs.size()!=captures.size()+3||step.result!=Kind::number)
        throw std::runtime_error("scan step arity");
    for(const auto& input:step.inputs)if(input.type!=Kind::number)throw std::runtime_error("scan numeric step");
    Expression e=heap_statement(ExprOp::heap_length,owner);
    int args[8]{0};
    const auto append_numeric=[&](View value){
        if(prefix(value,"fold ")||prefix(value,"cell ")||prefix(value,"lookup ")||prefix(value,"length "))
            throw std::runtime_error("scan operands require ordinary scalar expressions or locals");
        const auto x=parse_expression(value,m,f);
        if(x.types.kinds[x.nodes.size()-1]!=Kind::number)throw std::runtime_error("scan numeric operand");
        return append_expression(e,x);
    };
    args[1]=append_numeric(statement.substr(at+4,over-at-4));
    args[2]=append_numeric(statement.substr(over+6,using_pos-over-6));
    args[3]=append_numeric(statement.substr(from+6,with==View::npos?View::npos:with-from-6));
    for(std::size_t i=0;i<captures.size();++i)args[4+i]=append_numeric(captures[i]);
    const auto cost=static_cast<std::uint64_t>(e.cost)+fold_limit*(static_cast<std::uint64_t>(step.cost)+8)+1;
    if(cost>100000||e.nodes.size()>=64||e.source.size()+1+stepname.size()>512)throw std::runtime_error("scan work budget");
    const auto offset=e.source.size()+1;e.source+=' ';e.source+=stepname;
    ExprNode n{};n.op=ExprOp::heap_scan;n.token={offset,stepname.size()};n.argc=static_cast<int>(4+captures.size());
    for(int j=0;j<n.argc;++j)n.args[j]=args[j];
    e.types.kinds[e.nodes.size()]=Kind::number;e.nodes.push_back(n);e.cost=static_cast<std::uint32_t>(cost);
    f.locals.push_back({{std::string(owner)+".#scan"+std::to_string(f.locals.size()),Kind::number},std::move(e)});
}
inline void text_literal(Function& f,const Module& m,View name,View value){
    if(value.size()<2||value.size()>512||value.front()!='"'||value.back()!='"')
        throw std::runtime_error("expected quoted text literal");
    value.remove_prefix(1);value.remove_suffix(1);
    std::vector<unsigned> scalars;
    for(std::size_t i=0;i<value.size();){
        unsigned cp=static_cast<unsigned char>(value[i++]);
        if(cp=='"')throw std::runtime_error("unescaped quote");
        if(cp=='\\'){
            if(i==value.size())throw std::runtime_error("incomplete text escape");
            const char esc=value[i++];
            if(esc=='n')cp=10;
            else if(esc=='r')cp=13;
            else if(esc=='t')cp=9;
            else if(esc=='"'||esc=='\\')cp=static_cast<unsigned char>(esc);
            else if(esc=='u'){
                if(i==value.size()||value[i++]!='{')throw std::runtime_error("expected Unicode escape");
                cp=0;unsigned digits=0;
                while(i<value.size()&&value[i]!='}'){
                    const char h=value[i++];unsigned hex=0;
                    if(h>='0'&&h<='9')hex=static_cast<unsigned>(h-'0');
                    else if(h>='a'&&h<='f')hex=static_cast<unsigned>(h-'a'+10);
                    else if(h>='A'&&h<='F')hex=static_cast<unsigned>(h-'A'+10);
                    else throw std::runtime_error("invalid Unicode escape");
                    if(++digits>6)throw std::runtime_error("Unicode escape too long");
                    cp=cp*16+hex;
                }
                if(!digits||i==value.size())throw std::runtime_error("incomplete Unicode escape");
                ++i;
            }else throw std::runtime_error("unknown text escape");
        }else if(cp<32||cp>126)throw std::runtime_error("text requires ASCII or Unicode escape");
        if(cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))throw std::runtime_error("invalid Unicode scalar");
        scalars.push_back(cp);
        if(f.locals.size()+scalars.size()+1>32)throw std::runtime_error("text local slot budget");
    }
    if(f.locals.size()+scalars.size()+1>32)throw std::runtime_error("text local slot budget");
    f.locals.push_back({{length_key(name),Kind::number},parse_expression(std::to_string(scalars.size()),m,f)});
    for(std::size_t i=0;i<scalars.size();++i)
        f.locals.push_back({{std::string(name)+"["+std::to_string(i)+"]",Kind::number},parse_expression(std::to_string(scalars[i]),m,f)});
}
// Forward-mode symbolic lowering of pure polynomial expressions. The
// ordinary parser verifies every generated derivative expression again.
inline std::string derivative_expression(const Expression& e,const Function& original,
                                         const std::vector<std::string>& tangents){
    std::vector<std::string> primal,tangent;
    for(const auto& n:e.nodes){
        std::string p,d;
        const auto a=[&](int j)->const std::string&{return primal.at(static_cast<std::size_t>(n.args[j]));};
        const auto b=[&](int j)->const std::string&{return tangent.at(static_cast<std::size_t>(n.args[j]));};
        switch(n.op){
        case ExprOp::literal:p=std::string(token(e,n));d="0";break;
        case ExprOp::name:{
            p=std::string(token(e,n));const auto slot=local_index(original,p);
            if(slot>=tangents.size())throw std::runtime_error("derivative symbol unavailable");
            d=tangents[slot];break;
        }
        case ExprOp::positive:p=a(0);d=b(0);break;
        case ExprOp::neg:p="(-"+a(0)+")";d="(-"+b(0)+")";break;
        case ExprOp::add:case ExprOp::sub:{
            const std::string op=n.op==ExprOp::add?"+":"-";
            p="("+a(0)+op+a(1)+")";d="("+b(0)+op+b(1)+")";break;
        }
        case ExprOp::mul:
            p="("+a(0)+"*"+a(1)+")";
            d="("+b(0)+"*"+a(1)+"+"+a(0)+"*"+b(1)+")";break;
        case ExprOp::div:
            p="("+a(0)+"/"+a(1)+")";
            d="(("+b(0)+"-"+p+"*"+b(1)+")/"+a(1)+")";break;
        default:throw std::runtime_error("derive supports pure rational arithmetic only");
        }
        if(p.size()>512||d.size()>512)throw std::runtime_error("derivative expression budget");
        primal.push_back(std::move(p));tangent.push_back(std::move(d));
    }
    return tangent.back();
}
inline Function derive_function(const Module& m,const Function& original,View name,View parameter,std::size_t line){
    if(!valid_name(name)||m.find(name)!=m.functions.size()||m.functions.size()>=32||
       original.result!=Kind::number||original.locals.size()>15)
        throw std::runtime_error("invalid derivative declaration or local budget");
    Function out;out.name=std::string(name);out.line=line;out.inputs=original.inputs;out.result=Kind::number;
    std::vector<std::string> tangents;
    bool matched=false;
    for(const auto& input:out.inputs){
        if(input.type!=Kind::number)throw std::runtime_error("derive requires numerical inputs");
        const bool selected=input.name==parameter;matched=matched||selected;
        tangents.emplace_back(selected?"1":"0");
    }
    if(!matched)throw std::runtime_error("unknown derivative parameter");
    // Reserve generated identifiers against all source names and recipes.
    std::size_t serial=0;
    const auto fresh=[&](){
        for(;;){
            auto key="skellad"+std::to_string(serial++);
            if(m.find(key)==m.functions.size()&&local_kind(original,key)==Kind::invalid&&
               local_kind(out,key)==Kind::invalid&&key!=out.name)return key;
        }
    };
    for(const auto& l:original.locals){
        if(l.symbol.type!=Kind::number||!valid_name(l.symbol.name))
            throw std::runtime_error("derive requires scalar numeric locals");
        auto d=derivative_expression(l.expr,original,tangents);
        out.locals.push_back(l);
        auto key=fresh();
        auto verified=parse_expression(d,m,out);
        out.locals.push_back({{key,Kind::number},std::move(verified)});
        tangents.push_back(std::move(key));
    }
    const auto derivative=derivative_expression(original.returns,original,tangents);
    // Evaluate the original return expression as well: no silently discarded
    // primal overflow. No effects/calls are admitted by the derivative pass.
    out.locals.push_back({{fresh(),Kind::number},original.returns});
    out.returns=parse_expression(derivative,m,out);
    std::uint64_t cost=out.returns.cost;
    for(const auto& l:out.locals)cost+=l.expr.cost;
    if(cost>100000)throw std::runtime_error("derivative expanded work budget");
    out.cost=static_cast<std::uint32_t>(cost);
    return out;
}
inline Function reverse_derivative(const Module& m,const Function& original,View name,View parameter,std::size_t line){
    if(!valid_name(name)||m.find(name)!=m.functions.size()||m.functions.size()>=32||original.result!=Kind::number)
        throw std::runtime_error("invalid reverse derivative declaration");
    Function out;out.name=std::string(name);out.line=line;out.inputs=original.inputs;out.result=Kind::number;
    struct Tape {ExprOp op;int a=-1,b=-1;std::string value;};
    std::vector<Tape> tape;
    std::vector<int> symbols;
    int selected=-1;std::size_t serial=0;
    const auto fresh=[&](){
        for(;;){
            auto key="skellrev"+std::to_string(serial++);
            if(m.find(key)==m.functions.size()&&local_kind(original,key)==Kind::invalid&&
               local_kind(out,key)==Kind::invalid&&key!=out.name)return key;
        }
    };
    const auto local=[&](const std::string& source){
        if(out.locals.size()>=32)throw std::runtime_error("reverse derivative slot budget");
        auto key=fresh();auto e=parse_expression(source,m,out);
        out.locals.push_back({{key,Kind::number},std::move(e)});return key;
    };
    for(const auto& input:original.inputs){
        if(input.type!=Kind::number)throw std::runtime_error("reverse derivative needs numeric inputs");
        if(input.name==parameter)selected=static_cast<int>(tape.size());
        symbols.push_back(static_cast<int>(tape.size()));
        tape.push_back({ExprOp::name,-1,-1,input.name});
    }
    if(selected<0)throw std::runtime_error("unknown derivative parameter");
    const auto record=[&](const Expression& e){
        std::vector<int> nodes;
        for(const auto& n:e.nodes){
            if(tape.size()>=64)throw std::runtime_error("reverse tape budget");
            if(n.op==ExprOp::name){
                const auto slot=local_index(original,token(e,n));
                if(slot>=symbols.size())throw std::runtime_error("reverse derivative symbol unavailable");
                nodes.push_back(symbols[slot]);continue;
            }
            if(n.op==ExprOp::literal){
                nodes.push_back(static_cast<int>(tape.size()));
                tape.push_back({n.op,-1,-1,std::string(token(e,n))});continue;
            }
            if(n.op!=ExprOp::positive&&n.op!=ExprOp::neg&&n.op!=ExprOp::add&&n.op!=ExprOp::sub&&n.op!=ExprOp::mul)
                throw std::runtime_error("reverse derivative supports pure polynomial arithmetic only");
            const int a=nodes.at(static_cast<std::size_t>(n.args[0]));
            const auto& x=tape.at(static_cast<std::size_t>(a)).value;
            if(n.op==ExprOp::positive){nodes.push_back(a);continue;}
            const bool unary=n.op==ExprOp::neg;
            const int b=unary?-1:nodes.at(static_cast<std::size_t>(n.args[1]));
            const std::string op=n.op==ExprOp::add?"+":n.op==ExprOp::sub?"-":"*";
            const auto primal=local(unary?"(-"+x+")":"("+x+op+tape.at(static_cast<std::size_t>(b)).value+")");
            nodes.push_back(static_cast<int>(tape.size()));
            tape.push_back({n.op,a,b,primal});
        }
        return nodes.back();
    };
    for(const auto& l:original.locals){
        if(l.symbol.type!=Kind::number||!valid_name(l.symbol.name))throw std::runtime_error("reverse derivative needs scalar locals");
        symbols.push_back(record(l.expr));
    }
    const auto root=record(original.returns);
    std::vector<std::vector<std::string>> adjoints(tape.size());
    adjoints.at(static_cast<std::size_t>(root)).push_back("1");
    std::string result="0";
    for(std::size_t i=tape.size();i-- >0;){
        if(adjoints[i].empty())continue;
        const auto& n=tape[i];
        if(n.op==ExprOp::literal)continue;
        std::string sum=adjoints[i][0];
        for(std::size_t j=1;j<adjoints[i].size();++j){
            sum="("+sum+"+"+adjoints[i][j]+")";
            if(sum.size()>512)throw std::runtime_error("reverse adjoint budget");
        }
        if(i==static_cast<std::size_t>(selected)){result=sum;continue;}
        if(n.op==ExprOp::name)continue;
        const auto d=adjoints[i].size()>1?local(sum):sum;
        const auto propagate=[&](int dest,std::string expression){
            if(expression.size()>512)throw std::runtime_error("reverse adjoint budget");
            auto& target=tape.at(static_cast<std::size_t>(dest));
            if(target.op!=ExprOp::literal)adjoints.at(static_cast<std::size_t>(dest)).push_back(std::move(expression));
        };
        if(n.op==ExprOp::neg)propagate(n.a,"(-"+d+")");
        else if(n.op==ExprOp::mul){
            propagate(n.a,"("+d+"*"+tape.at(static_cast<std::size_t>(n.b)).value+")");
            propagate(n.b,"("+d+"*"+tape.at(static_cast<std::size_t>(n.a)).value+")");
        }else{
            propagate(n.a,d);
            propagate(n.b,n.op==ExprOp::sub?"(-"+d+")":d);
        }
    }
    out.returns=parse_expression(result,m,out);
    std::uint64_t cost=out.returns.cost;
    for(const auto& l:out.locals)cost+=l.expr.cost;
    if(cost>100000)throw std::runtime_error("reverse derivative work budget");
    out.cost=static_cast<std::uint32_t>(cost);return out;
}
inline bool structured(const Function& f){
    for(const auto& l:f.locals)if(l.flow!=Flow::value)return true;
    return false;
}
// Structured statements retain their typed expressions and lexical order.
// No new owner or borrow may be introduced on only one control-flow path.
struct Blocks {
    std::vector<std::size_t> stack;
    bool statement(Function& f,const Module& m,View s){
        Flow op;
        View rhs="0",name;
        std::size_t operand=0;
        if(prefix(s,"skell var ")||prefix(s,"skell set ")){
            op=prefix(s,"skell var ")?Flow::variable:Flow::assign;
            s.remove_prefix(10);
            const auto eq=s.find(" = ");
            if(eq==View::npos)throw std::runtime_error("expected NAME = expression");
            name=s.substr(0,eq);rhs=s.substr(eq+3);
            if(!valid_name(name))throw std::runtime_error("invalid variable name");
            operand=local_index(f,name);
            if(op==Flow::variable){
                if(!stack.empty()||collection_name(f,name)||local_kind(f,name)!=Kind::invalid||m.find(name)!=m.functions.size())
                    throw std::runtime_error("variable must be new and outside blocks");
            }else if(operand<f.inputs.size()||operand>=f.inputs.size()+f.locals.size()||
                      f.locals[operand-f.inputs.size()].flow!=Flow::variable)
                throw std::runtime_error("assignment requires a mutable variable");
        }else if(prefix(s,"skell exit ")){
            if(stack.empty())throw std::runtime_error("exit requires a block");
            op=Flow::exit;rhs=s.substr(11);
        }else if(prefix(s,"skell repeat ")){
            op=Flow::repeat;s.remove_prefix(13);
            const auto sep=s.rfind(" limit ");
            if(sep==View::npos)throw std::runtime_error("repeat requires a static limit");
            rhs=s.substr(0,sep);
            for(char c:s.substr(sep+7)){
                if(!digit(c))throw std::runtime_error("invalid repeat limit");
                operand=operand*10+static_cast<unsigned>(c-'0');
                if(operand>4096)throw std::runtime_error("repeat limit exceeds 4096");
            }
            if(!operand)throw std::runtime_error("positive repeat limit required");
        }else if(prefix(s,"skell if ")){
            op=Flow::branch;rhs=s.substr(9);
        }else if(s=="skell else"||s=="skell endif"||s=="skell endrepeat"){
            if(stack.empty())throw std::runtime_error("unmatched block terminator");
            operand=stack.back();
            const auto opening=f.locals[operand].flow;
            if(s=="skell endrepeat"&&opening==Flow::repeat)op=Flow::finish;
            else if(s=="skell else"&&opening==Flow::branch)op=Flow::alternate;
            else if(s=="skell endif"&&(opening==Flow::branch||opening==Flow::alternate))op=Flow::join;
            else throw std::runtime_error("mismatched block terminator");
            stack.pop_back();
        }else return false;
        if(f.locals.size()>=32)throw std::runtime_error("local and statement budget");
        auto e=parse_expression(rhs,m,f);
        const auto type=e.types.kinds[e.nodes.size()-1];
        if((op==Flow::exit&&type!=f.result)||(op==Flow::branch&&type!=Kind::truth)||(op==Flow::repeat&&type!=Kind::number)||
           (op==Flow::assign&&type!=local_kind(f,name)))throw std::runtime_error("statement type mismatch");
        if(op==Flow::branch||op==Flow::repeat||op==Flow::alternate){
            if(stack.size()>=8)throw std::runtime_error("block nesting limit");
            stack.push_back(f.locals.size());
        }
        auto key=op==Flow::variable?std::string(name):"#statement"+std::to_string(f.locals.size());
        f.locals.push_back({{std::move(key),type},std::move(e),op,operand});
        return true;
    }
};
inline std::uint32_t work_budget(const Function& f){
    std::uint64_t total=f.returns.cost,multiplier=1;
    for(const auto& l:f.locals){
        total+=multiplier*(l.expr.cost+(l.flow==Flow::value?0u:1u));
        if(l.flow==Flow::repeat)multiplier*=l.operand;
        if(l.flow==Flow::finish)multiplier/=f.locals[l.operand].operand;
        if(total>100000||multiplier>100000)throw std::runtime_error("expanded work budget");
    }
    return static_cast<std::uint32_t>(total);
}
// Borrowed recipes are hygienically inlined, so exclusive access finishes
// at the end of the call. The host ABI cannot observe a borrowed address.
struct BorrowParam {std::string name;std::size_t rank;bool writable;};
struct BorrowRecipe {
    std::vector<BorrowParam> params;
    std::size_t slots=0;
    Function body;
    bool contains(View name)const{
        for(const auto& param:params)if(param.name==name)return true;
        return false;
    }
};
inline View allocation_root(const Function& f,View owner){
    for(std::size_t depth=0;depth<f.locals.size();++depth){
        const auto& e=f.locals.at(length_slot(f,owner)-f.inputs.size()).expr;
        const auto& n=e.nodes.back();
        if(is_alloc_op(n.op))return owner;
        if(!is_move_op(n.op)&&!is_borrow_op(n.op))break;
        owner=token(e,n);
    }
    throw std::runtime_error("invalid ownership chain");
}
inline Expression borrow_call(View source,const Module& m,Function& f,
                            const std::vector<BorrowRecipe>& readers,bool binding){
    const auto open=source.find('(');
    if(open==View::npos||source.back()!=')')return parse_expression(source,m,f);
    for(const auto& reader:readers){
        const auto& body=reader.body;
        if(trim(source.substr(0,open))!=body.name)continue;
        const auto actual=split_indices(source.substr(open+1,source.size()-open-2),8);
        const auto borrowed=reader.params.size();
        if(actual.size()!=body.inputs.size()+borrowed)throw std::runtime_error("borrowed argument count");
        for(std::size_t i=0;i<borrowed;++i){
            const auto owner=actual[i];
            const auto& param=reader.params[i];
            if(!valid_name(owner)||!has_heap(f,owner)||!heap_readable(f,owner)||heap_text(f,owner)||
               tensor_shape(f,owner).size()!=param.rank||(param.writable&&!heap_can_store(f,owner)))
                throw std::runtime_error("borrowed shape or access mismatch");
            for(std::size_t j=0;j<i;++j){
                if((param.writable||reader.params[j].writable)&&allocation_root(f,owner)==allocation_root(f,actual[j]))
                    throw std::runtime_error("overlapping mutable arguments");
            }
        }
        for(std::size_t i=0;i<body.inputs.size();++i){
            if(!valid_name(actual[i+borrowed])||local_kind(f,actual[i+borrowed])!=body.inputs[i].type)
                throw std::runtime_error("expected named scalar argument of matching type");
        }
        const auto skip=reader.slots,base=f.locals.size();
        // Charge the caller for new bindings and live loop counters.
        // Assignments reuse existing storage. Both recipe bodies are
        // independently capped and work_budget charges every expansion.
        std::size_t slots=base+(binding?1:0);
        for(std::size_t i=skip;i<body.locals.size();++i){
            const auto flow=body.locals[i].flow;
            if(flow==Flow::variable||flow==Flow::value||flow==Flow::repeat)++slots;
        }
        if(slots>32)throw std::runtime_error("borrowed call slot budget");
        const auto key=[&](std::size_t i){return std::string("#read")+std::to_string(base+i-skip);};
        const auto bind=[&](Expression e){
            for(auto& n:e.nodes){
                std::string target;
                if(n.op==ExprOp::lookup||n.op==ExprOp::heap_length||n.op==ExprOp::heap_store){
                    for(std::size_t i=0;i<borrowed;++i)if(token(e,n)==reader.params[i].name)target=std::string(actual[i]);
                    if(target.empty())throw std::runtime_error("invalid borrowed access");
                }else if(n.op==ExprOp::name){
                    const auto slot=local_index(body,token(e,n));
                    if(slot<body.inputs.size())target=std::string(actual[slot+borrowed]);
                    else{
                        const auto index=slot-body.inputs.size();
                        if(index>=body.locals.size())throw std::runtime_error("invalid borrowed slot");
                        if(index>=skip)target=key(index);
                        else{
                            for(std::size_t i=0;i<borrowed;++i)for(std::size_t axis=0;axis<reader.params[i].rank;++axis)
                                if(token(e,n)==shape_key(reader.params[i].name,axis))target=shape_key(actual[i],axis);
                            if(target.empty())throw std::runtime_error("borrowed pointer escape");
                        }
                    }
                }else continue;
                if(e.source.size()+1+target.size()>512)throw std::runtime_error("borrowed expression budget");
                n.token={e.source.size()+1,target.size()};e.source+=' ';e.source+=target;
            }
            return e;
        };
        for(std::size_t i=skip;i<body.locals.size();++i){
            auto l=body.locals[i];
            l.symbol.name=key(i);l.expr=bind(std::move(l.expr));
            if(l.flow==Flow::assign)l.operand=f.inputs.size()+base+(l.operand-body.inputs.size()-skip);
            if(l.flow==Flow::finish||l.flow==Flow::alternate||l.flow==Flow::join)l.operand=base+(l.operand-skip);
            f.locals.push_back(std::move(l));
        }
        return bind(body.returns);
    }
    return parse_expression(source,m,f);
}
inline Module parse_module(View source,Module m={}){
    const auto imported=m.functions.size();
    const auto visible=std::move(m.exports);
    m.exports.clear();
    if(source.size()>32768)throw std::runtime_error("source exceeds 32 KiB");
    for(unsigned char c:source)if(c>=128||(c<32&&c!='\n'&&c!='\r'&&c!='\t'))
        throw std::runtime_error("standalone compiler accepts canonical ASCII Rune 2");
    // Replay generic declarations under each concrete scalar type.
    // The original expressions pass through the normal parser and verifier.
    Kind specialization=Kind::invalid;
    View replay;
    std::size_t replay_line=0;
    const auto declared_kind=[&](View text){
        return text=="T"?specialization:kind(text);
    };
    Blocks blocks;
    std::vector<BorrowRecipe> readers;
    BorrowRecipe reading;
    Function f;bool active=false,header=false,ended=false;
    std::size_t rows=0,line=0;
    while(!source.empty()){
        const auto remaining=source;
        ++line;const auto end=source.find('\n');
        View s=trim(source.substr(0,end));
        if(end==View::npos)source={};else source.remove_prefix(end+1);
        if(s.empty()||s.front()=='#')continue;
        try{
            if(++rows>256)throw std::runtime_error("sentence budget");
            if(!header){if(s!="skelly rune 2")throw std::runtime_error("expected skelly rune 2");header=true;continue;}
            if(ended)throw std::runtime_error("nothing follows awaken");
            if(active){
                if(!reading.params.empty()&&
                   (prefix(s,"skell exit ")||prefix(s,"skell scan ")||
                    prefix(s,"skell release ")||prefix(s,"skell resize ")||prefix(s,"skell endborrow ")))
                    throw std::runtime_error("borrowed recipe cannot change lifetimes or exit early");
                if(f.returns.nodes.empty()&&blocks.statement(f,m,s))continue;
                if(!blocks.stack.empty()&&!prefix(s,"skell put "))
                    throw std::runtime_error("block requires set, put, exit, repeat, if or matching terminator");
                if(s=="skell end"){
                    if(f.returns.nodes.empty())throw std::runtime_error("missing return");
                    if(imported){
                        const auto verify=[&](const Expression& e){
                            for(const auto& n:e.nodes)if(n.op==ExprOp::call||n.op==ExprOp::fold||n.op==ExprOp::heap_scan){
                                const auto id=m.find(token(e,n));
                                if(id<imported&&std::find(visible.begin(),visible.end(),id)==visible.end())
                                    throw std::runtime_error("private dependency recipe");
                            }
                        };
                        for(const auto& l:f.locals)verify(l.expr);
                        verify(f.returns);
                    }
                    f.cost=work_budget(f);
                    if(reading.params.empty())m.functions.push_back(std::move(f));
                    else{
                        reading.body=std::move(f);readers.push_back(std::move(reading));reading=BorrowRecipe{};
                    }
                    f=Function{};active=false;
                    if(specialization==Kind::number){
                        source=replay;line=replay_line;specialization=Kind::truth;
                    }else specialization=Kind::invalid;
                }else if(!f.returns.nodes.empty())throw std::runtime_error("return must end function");
                else if(prefix(s,"skell let ")){
                    s.remove_prefix(10);const auto sep=s.find(" = ");
                    if(sep==View::npos)throw std::runtime_error("invalid local");
                    const auto declaration=s.substr(0,sep);
                    const auto as=declaration.find(" as ");
                    const auto name=declaration.substr(0,as);
                    if(!valid_name(name)||collection_name(f,name)||f.locals.size()>=32||local_kind(f,name)!=Kind::invalid||m.find(name)!=m.functions.size())
                        throw std::runtime_error("invalid or duplicate local");
                    const auto annotation=as==View::npos?View{}:declaration.substr(as+4);
                    if(!reading.params.empty()&&(reading.contains(name)||annotation=="numbers"||annotation=="tensor"||
                       annotation=="text"||annotation=="record"))throw std::runtime_error("borrowed recipe requires scalar locals");
                    if(annotation=="tensor"){
                        const auto value=s.substr(sep+3);
                        if(prefix(value,"allocate ")||prefix(value,"move ")||prefix(value,"borrow ")||prefix(value,"borrowmut "))
                            heap_tensor(f,m,name,value);
                        else tensor_literal(f,m,name,value);
                        continue;
                    }
                    if(annotation=="text"){
                        const auto value=s.substr(sep+3);
                        if(prefix(value,"allocate "))allocate_collection(f,m,name,value.substr(9),true);
                        else if(prefix(value,"move "))move_collection(f,name,value.substr(5),true);
                        else if(prefix(value,"borrowmut "))borrow_collection(f,name,value.substr(10),true,true);
                        else if(prefix(value,"borrow "))borrow_collection(f,name,value.substr(7),true);
                        else text_literal(f,m,name,value);
                        continue;
                    }
                    if(annotation=="numbers"||annotation=="record"){
                        const auto value=s.substr(sep+3);
                        if(annotation=="numbers"&&prefix(value,"take "))take_collection(f,m,name,value);
                        else if(annotation=="numbers"&&prefix(value,"repeat "))repeat_collection(f,m,name,value);
                        else if(annotation=="numbers"&&prefix(value,"allocate "))allocate_collection(f,m,name,value.substr(9));
                        else if(annotation=="numbers"&&prefix(value,"move "))move_collection(f,name,value.substr(5));
                        else if(annotation=="numbers"&&prefix(value,"borrowmut "))borrow_collection(f,name,value.substr(10),false,true);
                        else if(annotation=="numbers"&&prefix(value,"borrow "))borrow_collection(f,name,value.substr(7));
                        else collection(f,m,name,value,annotation=="record");
                        continue;
                    }
                    auto e=reading.params.empty()?borrow_call(s.substr(sep+3),m,f,readers,true):parse_expression(s.substr(sep+3),m,f);
                    const Kind t=e.types.kinds[e.nodes.size()-1];
                    if(annotation=="u32"&&t==Kind::number){
                        // A checked refinement, not wrapping arithmetic.
                        if(e.nodes.size()>=64||e.cost>=100000)throw std::runtime_error("u32 expression budget");
                        ExprNode check{};check.op=ExprOp::checked_count;check.argc=1;
                        check.args[0]=static_cast<int>(e.nodes.size()-1);
                        check.token={e.source.size()+1,10};e.source+=" 4294967295";
                        e.types.kinds[e.nodes.size()]=t;e.nodes.push_back(check);++e.cost;
                    }else if(as!=View::npos&&declared_kind(declaration.substr(as+4))!=t)
                        throw std::runtime_error("local type mismatch for "+std::string(name));
                    f.locals.push_back(Local{Symbol{std::string(name),t},std::move(e)});
                }else if(prefix(s,"skell put ")){
                    put_collection(f,m,s.substr(10));
                }else if(prefix(s,"skell scan ")){
                    scan_collection(f,m,s.substr(11));
                }else if(prefix(s,"skell resize ")){
                    resize_collection(f,m,s.substr(13));
                }else if(prefix(s,"skell endborrow ")){
                    end_borrow(f,s.substr(16));
                }else if(prefix(s,"skell release ")){
                    release_collection(f,s.substr(14));
                }else if(prefix(s,"skell return ")){
                    auto e=reading.params.empty()?borrow_call(s.substr(13),m,f,readers,false):parse_expression(s.substr(13),m,f);
                    if(e.types.kinds[e.nodes.size()-1]!=f.result)throw std::runtime_error("return type mismatch");
                    f.returns=std::move(e);
                }else throw std::runtime_error("invalid function body");
                continue;
            }
            if(prefix(s,"skell derive ")||prefix(s,"skell reverse ")){
                const bool reverse=prefix(s,"skell reverse ");
                s.remove_prefix(13+(reverse?1:0));
                const auto from=s.find(" from "),by=s.find(" by ");
                if(from==View::npos||by==View::npos||by<=from+6)
                    throw std::runtime_error("expected derive NAME from RECIPE by PARAMETER");
                const auto id=m.find(s.substr(from+6,by-from-6));
                if(id==m.functions.size()||(id<imported&&std::find(visible.begin(),visible.end(),id)==visible.end()))
                    throw std::runtime_error("unknown or private derivative source");
                if(structured(m.functions[id]))throw std::runtime_error("differentiate the scalar step before looping");
                auto derived=reverse?reverse_derivative(m,m.functions[id],s.substr(0,from),s.substr(by+4),line):
                                     derive_function(m,m.functions[id],s.substr(0,from),s.substr(by+4),line);
                m.functions.push_back(std::move(derived));continue;
            }
            const bool generic=prefix(s,"skell generic ");
            if(generic&&specialization==Kind::invalid){
                replay=remaining;replay_line=line-1;specialization=Kind::number;
            }
            const bool foreign=prefix(s,"skell foreign ");
            if(foreign||generic||prefix(s,"skell recipe ")||prefix(s,"skell function ")){
                f.line=line;
                s.remove_prefix((generic||foreign)?14:prefix(s,"skell recipe ")?13:15);
                const auto yields=s.find(" yields ");
                if(yields==View::npos||m.functions.size()>=32)throw std::runtime_error("invalid function declaration");
                f.result=declared_kind(s.substr(yields+8));s=s.substr(0,yields);
                const auto with=s.find(" with ");
                const auto name=s.substr(0,with);
                if(f.result==Kind::invalid||!valid_name(name)||m.find(name)!=m.functions.size())
                    throw std::runtime_error("invalid or duplicate function");
                f.name=std::string(name);
                if(generic){
                    f.name+=specialization==Kind::number?"_number":"_truth";
                    if(!valid_name(f.name)||m.find(f.name)!=m.functions.size())
                        throw std::runtime_error("invalid or duplicate generic specialization");
                }
                if(m.functions.size()+readers.size()>=32)throw std::runtime_error("recipe budget");
                for(const auto& r:readers)if(r.body.name==f.name)throw std::runtime_error("duplicate borrowed recipe");
                bool typed=false;
                if(with!=View::npos){
                    s.remove_prefix(with+6);
                    if(s.empty())throw std::runtime_error("missing parameters");
                    for(;;){
                        const auto comma=s.find(',');const auto param=trim(s.substr(0,comma));
                        const auto as=param.find(" as ");
                        if(as==View::npos||f.inputs.size()+reading.params.size()>=8)throw std::runtime_error("invalid parameter");
                        const auto key=param.substr(0,as);const auto t=declared_kind(param.substr(as+4));
                        const auto annotation=param.substr(as+4);
                        const bool writable=prefix(annotation,"borrowmut ");
                        if(annotation=="borrowed numbers"||annotation=="borrowed tensor"||
                           annotation=="borrowmut numbers"||annotation=="borrowmut tensor"){
                            if(generic||!valid_name(key)||!f.inputs.empty()||reading.contains(key)||m.find(key)!=m.functions.size())
                                throw std::runtime_error("distinct borrows must precede scalar parameters");
                            const std::size_t rank=annotation.find("tensor")!=View::npos?2:0;
                            reading.params.push_back({std::string(key),rank,writable});
                            reading.slots+=1+rank;
                            // Symbolic owners exist only during verification. They
                            // are replaced by caller storage before either backend.
                            f.locals.push_back({{length_key(key),Kind::number},heap_statement(writable?ExprOp::heap_alloc:ExprOp::heap_borrow,key)});
                            for(std::size_t i=0;i<rank;++i)
                                f.locals.push_back({{shape_key(key,i),Kind::number},slot_expression(shape_key(key,i))});
                            if(comma==View::npos)break;
                            s.remove_prefix(comma+1);continue;
                        }
                        if(reading.contains(key)||!valid_name(key)||t==Kind::invalid||local_kind(f,key)!=Kind::invalid||m.find(key)!=m.functions.size())
                            throw std::runtime_error("invalid or duplicate parameter");
                        typed=typed||param.substr(as+4)=="T";
                        f.inputs.push_back(Symbol{std::string(key),t});
                        if(comma==View::npos)break;
                        s.remove_prefix(comma+1);
                    }
                }
                if(foreign){
                    if((f.result!=Kind::number&&f.result!=Kind::u64)||!reading.params.empty())throw std::runtime_error("foreign requires number or u64");
                    for(const auto& input:f.inputs)if(input.type!=Kind::number&&input.type!=Kind::u64)throw std::runtime_error("foreign requires number or u64 parameters");
                    f.returns=heap_statement(ExprOp::foreign,f.name);f.returns.types.kinds[0]=f.result;
                    f.cost=1;m.functions.push_back(std::move(f));f=Function{};continue;
                }
                if(generic&&!typed)throw std::runtime_error("generic needs a T input");
                active=true;
            }else if(prefix(s,"reveal ")){
                const auto i=m.find(s.substr(7));
                if(i<imported||i==m.functions.size()||std::find(m.exports.begin(),m.exports.end(),i)!=m.exports.end())
                    throw std::runtime_error("unknown or duplicate export");
                if(m.functions[i].result==Kind::u128)throw std::runtime_error("u128 exports require explicit u64 projections");
                for(const auto& input:m.functions[i].inputs)if(input.type==Kind::u128)throw std::runtime_error("u128 export inputs require explicit u64 packing");
                m.exports.push_back(i);
            }else if(s=="awaken")ended=true;
            else throw std::runtime_error("expected declaration, reveal or awaken");
        }catch(const std::runtime_error& e){throw std::runtime_error("line "+std::to_string(line)+": "+e.what());}
    }
    if(!header||!ended||active||m.exports.empty())throw std::runtime_error("incomplete module");
    return m;
}
}
