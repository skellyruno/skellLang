#pragma once
// Allocation-free arithmetic syntax parser. No CPython dependency.
// Unsupported grammar or malformed input is delegated to the reference.
#include "rune_lexer.h"
#include <cstring>
namespace skell {
enum class ExprOp : int { literal, name, add, sub, mul, div, neg, call, truth, logical_not, logical_and, logical_or, eq, ne, lt, le, gt, ge, choose, positive, lookup, checked_count, heap_alloc, heap_store, heap_length, heap_resize, heap_move, heap_release, heap_text_alloc, heap_text_move, heap_borrow, heap_text_borrow, heap_endborrow, heap_borrow_mut, heap_text_borrow_mut, fold, heap_scan, dimension, word, foreign };
struct ExprNode {
    ExprOp op;
    Token token;
    int args[8];
    int argc;
};
#ifdef SKELL_BOOTSTRAP_SCANNER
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
    int expr(int minprec=0,int depth=0) noexcept {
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
