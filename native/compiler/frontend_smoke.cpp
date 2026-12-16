#include "rune_semantics.h"
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <chrono>
#include <algorithm>
using namespace skell;

static Kind check(const char* text){
    Token tokens[128];std::size_t count=0;
    if(lex_rune(text,std::strlen(text),tokens,128,count)!=LexStatus::ok)return Kind::invalid;
    ArithmeticParser p{text,tokens,count};p.full=true;
    const int root=p.expr();
    if(root<0||p.pos!=count||root!=p.used-1)return Kind::invalid;
    TypedArena ir;
    const auto resolver=[&](const ExprNode& n,const Kind* args,bool call){
        if(call&&p.word(n.token,"blend")&&n.argc==2&&args[0]==Kind::number&&args[1]==Kind::number)
            return Kind::number;
        if(!call&&(p.word(n.token,"x")||p.word(n.token,"y")))return Kind::number;
        if(!call&&p.word(n.token,"flag"))return Kind::truth;
        return Kind::invalid;
    };
    return type_expression(p,ir,resolver)?ir.kinds[root]:Kind::invalid;
}
int main(){
    for(const char* s:{"x+y*2","blend(x,abs(y))","when flag then x otherwise y","-0"})
        if(check(s)!=Kind::number)return 1;
    for(const char* s:{"not flag or x<=y","when flag then true otherwise false","x==y","not x==y"})
        if(check(s)!=Kind::truth)return 2;
    for(const char* s:{"x and y","x<y<2","when x then 1 otherwise 2","when flag then true otherwise 1",
                       "blend(x,flag)","x+","unknown","root(flag)","1.0000000000"})
        if(check(s)!=Kind::invalid)return 3;
    std::puts("PASS: standalone native typed expression core, no Python runtime");
    const char* corpus[]={"x","x+y*2","blend(x,abs(y))","when flag then x otherwise y",
                          "not flag or x<=y","x==y","x+","unknown"};
    double samples[13]{};
    for(unsigned round=0;round<13;++round){
        unsigned total=0;
        const auto start=std::chrono::steady_clock::now();
        for(unsigned i=0;i<80000;++i)total+=static_cast<unsigned>(check(corpus[(i+round)%8]));
        samples[round]=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/80000.;
        if(total!=80000)return 4;
    }
    std::sort(samples+2,samples+13);
    std::printf("Lex, parse and type mixed expressions median/max %.3f/%.3f ns\n",samples[7],samples[12]);
}
