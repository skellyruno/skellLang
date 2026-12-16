#define SKELL_TEST_BOOTSTRAP_PARSER
#include "rune_semantics.h"
#include <array>
#include <cstdio>
#include <random>
#include <string>

extern "C" double sk_scan(double,double,double);
extern "C" double sk_mix(double);
extern "C" double sk_bindingpower(double,double,double,double,double);
extern "C" double sk_optype(double,double,double,double,double);
extern "C" double sk_infix(double,double,double,double);
extern "C" double sk_identity(double,double,double);

static bool compare(const std::string& source){
    using namespace skell;
    std::array<Token,128> expected{};
    std::size_t count=0;
    const auto status=lex_rune(source.data(),source.size(),expected.data(),expected.size(),count,true);
    const auto byte=[&](std::size_t i){
        return i<source.size()?static_cast<int>(static_cast<unsigned char>(source[i])):-1;
    };
    std::size_t i=0,used=0;
    while(i<source.size()){
        const auto start=i;
        double state=0;
        for(;;){
            const double next=sk_scan(state,byte(i),byte(i+1));
            if(next==-1)return status==LexStatus::invalid;
            if(next==0)break;
            if(i==source.size()||next<1||next>9)return false;
            state=next;
            ++i;
        }
        if(i==start)return false;
        if(state==6)continue;
        if(used==expected.size())return status==LexStatus::limit;
        if(used>=count||expected[used].start!=start||expected[used].size!=i-start)return false;
        ++used;
    }
    return status==LexStatus::ok&&used==count;
}

// Differentially compare complete postorder IR with the independent Pratt
// parser. No fallback on either path. This alphabet excludes calls and not.
static bool parser_match(const std::string& input, bool require=false){
    using namespace skell;
    Token tokens[128];std::size_t count=0;
    if(lex_rune(input.data(),input.size(),tokens,128,count,true)!=LexStatus::ok)return !require;
    ArithmeticParser expected{input.data(),tokens,count},actual{input.data(),tokens,count};
    expected.full=actual.full=true;
    const int a=expected.expr(),b=actual.bootstrap_expr();
    if(a<0||expected.pos!=count)return b<0&&!require;
    if(a!=b||actual.pos!=count||expected.used!=actual.used)return false;
    for(int i=0;i<expected.used;++i){
        const auto& x=expected.nodes[i];const auto& y=actual.nodes[i];
        if(x.op!=y.op||x.token.start!=y.token.start||x.token.size!=y.token.size||x.argc!=y.argc)return false;
        for(int j=0;j<x.argc;++j)if(x.args[j]!=y.args[j])return false;
    }
    return true;
}

static bool qualify_parser(){
    std::mt19937 rng(3701);
    const char* ops[]={"+","-","*","/","<","<=",">",">=","==","!=","and","or"};
    for(const char* lhs:ops)for(const char* rhs:ops){
        if(!parser_match(std::string("a ")+lhs+" b "+rhs+" c"))return false;
        if(!parser_match(std::string("(-a ")+lhs+" +b) "+rhs+" c",true))return false;
    }
    for(const char* bad:{"",")","(","1+","1234567890",".1234567890","((1)","a < b == c","2(3)","true false"})
        if(!parser_match(bad))return false;
    for(int trial=0;trial<5000;++trial){
        std::string s="(a[0]+.123)*-b";
        for(int j=0;j<3;++j)s+=" "+std::string(ops[rng()%4])+" "+(rng()%2?"-x":"(+y)");
        if(!parser_match(s,true))return false;
        // Mutate only punctuation and digits so valid calls cannot be introduced.
        std::string noise;
        const char symbols[]="123.+-*/()<>=!";
        for(unsigned j=rng()%25;j>0;--j)noise+=symbols[rng()%(sizeof(symbols)-1)];
        if(!parser_match(noise))return false;
    }
    return true;
}

int main(){
    if(!qualify_parser())return 11;
    std::puts("PASS: Rune shift/reduce IR matches Pratt on operator pairs, 5000 generated expressions and 5000 mutations");
    using namespace skell;
    for(const std::string op:{"or","and","<","<=",">",">=","==","!=","+","-","*","/"}){
        const std::string input="a "+op+" b";
        Token tokens[3]={{0,1},{2,op.size()},{input.size()-1,1}};
        ArithmeticParser parser{input.data(),tokens,3};
        parser.full=true;parser.pos=1;
        const auto power=parser.precedence();
        parser.pos=0;
        const auto root=parser.expr();
        if(root<0)return 8;
        for(int prior:{0,1}){
            const int expected=prior&&power==30?-1:static_cast<int>(parser.nodes[root].op);
            if(sk_infix(power,op.front(),op.size(),prior)!=expected)return 9;
        }
    }
    for(int op:{3,4,5})for(int a:{0,1,2})for(int b:{0,1,2}){
        const int expect=op==3?(b==0?0:-1):b==1?0:op==4&&a==1?1:-1;
        if(sk_identity(op,a,b)!=expect)return 10;
    }
    for(int op=0;op<=static_cast<int>(ExprOp::positive);++op){
        if(op==static_cast<int>(ExprOp::name)||op==static_cast<int>(ExprOp::call))continue;
        for(int count=0;count<=3;++count)for(int mask=0;mask<(1<<count);++mask){
            ArithmeticParser p{"",nullptr,0};
            int indices[3]{},types[3]{};
            for(int j=0;j<count;++j){
                types[j]=1+((mask>>j)&1);
                indices[j]=p.add(types[j]==1?ExprOp::literal:ExprOp::truth,{});
            }
            const auto result=p.add(static_cast<ExprOp>(op),{},indices,count);
            TypedArena ir{};
            const bool ok=type_expression(p,ir,[](const ExprNode&,const Kind*,bool){return Kind::invalid;});
            const int expected=ok?static_cast<int>(ir.kinds[result]):0;
            if(sk_optype(op,count,types[0],types[1],types[2])!=expected)return 7;
        }
    }
    for(int i=-4096;i<=4096;++i){
        const double x=i/16.;
        if(sk_mix(x)!=(x+x+3)+x*x-x)return 1;
    }
    for(const auto& s:{"", "item.flag and data.value2", "values[0]+a2[123]", ".2!=42.1", "a[", "a[]", "a[1", "a[1b]", "1.2.3", "x<=y and b>=a", "a == b"})
        if(!compare(s))return 2;
    for(const std::string token:{"or","and","not","other","<","<=",">",">=","==","!=","+","-","*","/","(",")",",","a[0]","12"}){
        skell::Token t{0,token.size()};
        skell::ArithmeticParser parser{token.data(),&t,1};
        const auto b=[&](std::size_t i){return i<token.size()?static_cast<unsigned char>(token[i]):-1;};
        for(int mode:{0,1}){
            parser.full=mode==1;
            if(sk_bindingpower(b(0),b(1),b(2),static_cast<double>(token.size()),mode)!=parser.precedence())return 6;
        }
    }
    if(!compare(std::string(129,'+')))return 3;
    for(int i=0;i<256;++i)if(!compare(std::string(1,static_cast<char>(i))))return 4;
    const std::string alphabet="abcXYZ901_[] .\t+-,!*/<>=()";
    std::mt19937 rng(504);
    for(int trial=0;trial<20000;++trial){
        std::string s;
        const auto length=rng()%80;
        for(unsigned j=0;j<length;++j)s+=alphabet[rng()%alphabet.size()];
        if(!compare(s)){std::fprintf(stderr,"scanner mismatch trial %d\n",trial);return 5;}
    }
    std::puts("PASS: 20000 scanner mutations, operator binding powers, all byte values and 8193 linked collection results");
}
