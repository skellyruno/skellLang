#pragma once
// Allocation-free arithmetic syntax parser. No CPython dependency.
// Unsupported grammar or malformed input is delegated to the reference.
#include "rune_lexer.h"
#include <cstring>
namespace skell {
enum class ExprOp : int { literal, name, add, sub, mul, div, neg, call, truth, logical_not, logical_and, logical_or, eq, ne, lt, le, gt, ge, choose, positive, lookup, checked_count, heap_alloc, heap_store, heap_length, heap_resize, heap_move, heap_release, heap_text_alloc, heap_text_move, heap_borrow, heap_text_borrow, heap_endborrow, heap_borrow_mut, heap_text_borrow_mut, fold, heap_scan, dimension, word, foreign, rounding };
struct ExprNode {
    ExprOp op;
    Token token;
    int args[8];
    int argc;
};
#if defined(SKELL_BOOTSTRAP_SCANNER) || defined(SKELL_TEST_BOOTSTRAP_PARSER)
extern "C" double sk_parseevent(double,double,double);
extern "C" double sk_infix(double,double,double,double);
extern "C" double sk_bindingpower(double,double,double,double,double);
#endif
struct ArithmeticParser {
    const char* source;
    const Token* tokens;
    std::size_t count, pos=0;
    // Only published nodes are initialized. Avoid clearing 64 slots per expression.
    ExprNode nodes[64];
    ArithmeticParser(const char* s,const Token* t,std::size_t n) noexcept
        :source(s),tokens(t),count(n){}
    int used=0;
    bool full=false;

    char first() const noexcept { return pos<count ? source[tokens[pos].start] : '\0'; }
    bool is(char c) const noexcept {return pos<count && tokens[pos].size==1 && first()==c;}
    bool word(const Token& t,const char* w) const noexcept {
        return std::strlen(w)==t.size && std::memcmp(source+t.start,w,t.size)==0;
    }
    int add(ExprOp op,Token t,const int* args=nullptr,int argc=0) noexcept {
        if(used>=64 || argc<0 || argc>8)return -1;
        auto& n=nodes[used];n=ExprNode{op,t,{},argc};
        for(int i=0;i<argc;++i)n.args[i]=args[i];
        return used++;
    }
    bool next_word(const char* w) const noexcept {return pos<count && word(tokens[pos],w);}
    bool comparison() const noexcept {
        if(pos>=count)return false;
        const auto t=tokens[pos];
        const char c=source[t.start];
        return c=='<'||c=='>'||c=='='||c=='!';
    }
    int precedence() const noexcept {
#ifdef SKELL_BOOTSTRAP_SCANNER
        if(full){
            if(pos>=count)return -1;
            const auto t=tokens[pos];
            const auto b=[&](std::size_t i){return i<t.size?static_cast<unsigned char>(source[t.start+i]):-1;};
            return static_cast<int>(sk_bindingpower(b(0),b(1),b(2),static_cast<double>(t.size),1));
        }
#endif
        if(full){
            if(next_word("or"))return 10;
            if(next_word("and"))return 20;
            if(comparison())return 30;
        }
        if(is('+')||is('-'))return 40;
        if(is('*')||is('/'))return 50;
        return -1;
    }
#if defined(SKELL_BOOTSTRAP_SCANNER) || defined(SKELL_TEST_BOOTSTRAP_PARSER)
    // Rune owns shift/reduce, associativity, prefix lowering and grouping.
    // The host stores two bounded stacks and materializes postorder nodes.
    // A 24-token bound keeps every accepted tree within Pratt's depth cap.
    int bootstrap_expr() noexcept {
        if(!full||used||pos||!count||count>24)return -1;
        struct Frame {int op;Token token;};
        Frame ops[24];
        int values[24],depth=0,size=0;
        bool operand=true;
        for(;;){
            const Token t=pos<count?tokens[pos]:Token{};
            int incoming=-2;
            if(pos<count){
                const char c=first();
                if(is('('))incoming=20;
                else if(is(')'))incoming=21;
                else if(digit(c)||c=='.'){
                    int before=0,after=0;bool dot=false;
                    for(std::size_t j=0;j<t.size;++j){
                        if(source[t.start+j]=='.')dot=true;
                        else if(dot)++after;
                        else ++before;
                    }
                    if(before>9||after>9||(!before&&!after))return -1;
                    incoming=static_cast<int>(ExprOp::literal);
                }else if(next_word("true")||next_word("false"))incoming=static_cast<int>(ExprOp::truth);
                else if(alpha(c)&&!next_word("or")&&!next_word("and")){
                    if(next_word("not")||next_word("when")||next_word("then")||next_word("otherwise"))return -1;
                    incoming=static_cast<int>(ExprOp::name);
                }else{
                    const auto byte=[&](std::size_t j){return j<t.size?static_cast<unsigned char>(source[t.start+j]):-1;};
                    const auto power=sk_bindingpower(byte(0),byte(1),byte(2),static_cast<double>(t.size),1);
                    if(power<0)return -1;
                    incoming=static_cast<int>(sk_infix(power,byte(0),static_cast<double>(t.size),0));
                }
            }
            for(;;){
                const int action=static_cast<int>(sk_parseevent(depth?ops[depth-1].op:-2,incoming,operand?1:0));
                if(action==0)return pos==count&&!depth&&size==1?values[0]:-1;
                if(action==3||action==4){
                    const int arity=action-2;
                    if(!depth||size<arity)return -1;
                    const auto frame=ops[--depth];
                    size-=arity;
                    const int node=add(static_cast<ExprOp>(frame.op),frame.token,values+size,arity);
                    if(node<0)return -1;
                    values[size++]=node;
                    continue;
                }
                if(pos==count)return -1;
                if(action==1){
                    if(!depth||ops[depth-1].op!=20)return -1;
                    --depth;
                }else if(action==2){
                    const int node=add(static_cast<ExprOp>(incoming),t);
                    if(node<0)return -1;
                    values[size++]=node;
                }else if(action>=100&&action<=120)ops[depth++]={action-100,t};
                else return -1;
                operand=action>=100;
                ++pos;
                break;
            }
        }
    }
#endif
    int expr(int minprec=0,int depth=0) noexcept {
#ifdef SKELL_BOOTSTRAP_SCANNER
        if(full&&depth==0&&minprec==0&&!pos&&!used&&count<=24){
            const int root=bootstrap_expr();
            if(root>=0)return root;
            pos=0;used=0; // Calls, conditionals and diagnostics stay with Pratt.
        }
#endif
        if(depth>24||pos>=count)return -1;
        Token t=tokens[pos++];
        char c=source[t.start];
        int lhs=-1;
        if(t.size==1 && c=='('){
            lhs=expr(0,depth+1);
            if(lhs<0||!is(')'))return -1;
            ++pos;
        }else if(full&&word(t,"when")){
            int condition=expr(0,depth+1);
            if(condition<0||!next_word("then"))return -1;
            ++pos;int yes=expr(0,depth+1);
            if(yes<0||!next_word("otherwise"))return -1;
            ++pos;int no=expr(0,depth+1);
            if(no<0)return -1;
            const int args[]={condition,yes,no};
            lhs=add(ExprOp::choose,t,args,3);
        }else if(full&&word(t,"not")){
            lhs=expr(25,depth+1);
            if(lhs<0)return -1;
            lhs=add(ExprOp::logical_not,t,&lhs,1);
        }else if(full&&(word(t,"true")||word(t,"false"))){
            lhs=add(ExprOp::truth,t);
        }else if(t.size==1&&(c=='+'||c=='-')){
            lhs=expr(60,depth+1);
            if(lhs<0)return -1;
            if(c=='-')lhs=add(ExprOp::neg,t,&lhs,1);
            else if(full)lhs=add(ExprOp::positive,t,&lhs,1);
        }else if(digit(c)||c=='.'){
            // Match NUMBER exactly; conversion is performed by the host.
            int before=0,after=0;bool dot=false;
            for(std::size_t i=0;i<t.size;++i){
                if(source[t.start+i]=='.')dot=true;
                else if(dot)++after;
                else ++before;
            }
            if(before>9||after>9||(!before&&!after))return -1;
            lhs=add(ExprOp::literal,t);
        }else if(alpha(c)){
            if(word(t,"when")||word(t,"then")||word(t,"otherwise")||
               word(t,"not")||word(t,"and")||word(t,"or")||
               word(t,"true")||word(t,"false"))return -1;
            if(is('(')){
                ++pos;
                int args[8],argc=0;
                if(!is(')')){
                    do{
                        if(argc==8)return -1;
                        int a=expr(0,depth+1);
                        if(a<0)return -1;
                        args[argc++]=a;
                        if(!is(','))break;
                        ++pos;
                    }while(true);
                }
                if(!is(')'))return -1;
                ++pos;lhs=add(ExprOp::call,t,args,argc);
            }else lhs=add(ExprOp::name,t);
        }else return -1;
        if(lhs<0)return -1;
        bool compared=false;
        for(int p=precedence();p>=minprec;p=precedence()){
            Token op=tokens[pos++];
            char ch=source[op.start];
#ifdef SKELL_BOOTSTRAP_SCANNER
            const int decoded=static_cast<int>(sk_infix(p,static_cast<unsigned char>(ch),static_cast<double>(op.size),compared?1:0));
            if(decoded<0)return -1;
#else
            if(p==30&&compared)return -1;
#endif
            if(p==30)compared=true;
            int rhs=expr(p+1,depth+1);
            if(rhs<0)return -1;
            int args[]={lhs,rhs};
#ifdef SKELL_BOOTSTRAP_SCANNER
            const auto kind=static_cast<ExprOp>(decoded);
#else
            ExprOp kind=ExprOp::div;
            if(p==10)kind=ExprOp::logical_or;
            else if(p==20)kind=ExprOp::logical_and;
            else if(p==30){
                if(ch=='=')kind=ExprOp::eq;
                else if(ch=='!')kind=ExprOp::ne;
                else if(ch=='<')kind=op.size==2?ExprOp::le:ExprOp::lt;
                else kind=op.size==2?ExprOp::ge:ExprOp::gt;
            }else kind=ch=='+'?ExprOp::add:ch=='-'?ExprOp::sub:
                         ch=='*'?ExprOp::mul:ExprOp::div;
#endif
            lhs=add(kind,op,args,2);
            if(lhs<0)return -1;
        }
        return lhs;
    }
};
}
