#pragma once
// Positive-denominator expression grammar. Postfix programs are bounded,
// validated once, and evaluated with fixed stack storage. No arbitrary code.
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>
#include <utility>
namespace skell::awaken {
class Expression {
    std::string code_;
    static double constant(char c){
        switch(c){case 'a':return .01;case 'b':return .1;case 'c':return .5;case 'd':return 1.;default:throw std::invalid_argument("expression token");}
    }
    static bool binary(char c){return c=='+'||c=='*';}
    static bool unary(char c){return c=='r'||c=='i';}
public:
    struct Dual {double value,derivative;};
    static constexpr std::size_t limit=15;
    explicit Expression(std::string code):code_(std::move(code)){
        if(code_.empty()||code_.size()>limit)throw std::invalid_argument("expression budget");
        std::size_t depth=0;bool sigma=false;
        for(char c:code_){
            if(binary(c)){if(depth<2)throw std::invalid_argument("expression stack");--depth;}
            else if(unary(c)){if(!depth)throw std::invalid_argument("expression stack");}
            else {if(c=='s')sigma=true;else (void)constant(c);++depth;}
        }
        if(depth!=1||!sigma)throw std::invalid_argument("expression shape");
    }
    const std::string& code() const noexcept{return code_;}
    double value(double sigma) const{
        std::array<double,limit> stack{};std::size_t n=0;
        for(char c:code_){
            if(binary(c)){const auto b=stack[--n];auto& a=stack[n-1];a=c=='+'?a+b:a*b;}
            else if(unary(c)){auto& x=stack[n-1];x=c=='r'?std::sqrt(1.+x):1./(1.+x);}
            else stack[n++]=c=='s'?sigma:constant(c);
        }
        return stack[0]+1e-8;
    }
    Dual differentiate(double sigma) const{
        std::array<Dual,limit> stack{};std::size_t n=0;
        for(char c:code_){
            if(binary(c)){
                const auto b=stack[--n];auto& a=stack[n-1];
                a=c=='+'?Dual{a.value+b.value,a.derivative+b.derivative}:
                    Dual{a.value*b.value,a.derivative*b.value+a.value*b.derivative};
            }else if(unary(c)){
                auto& x=stack[n-1];
                if(c=='r'){const auto y=std::sqrt(1.+x.value);x={y,x.derivative/(2.*y)};}
                else {const auto y=1./(1.+x.value);x={y,-x.derivative*y*y};}
            }else stack[n++]=c=='s'?Dual{sigma,1.}:Dual{constant(c),0.};
        }
        stack[0].value+=1e-8;return stack[0];
    }
    double update(double weight,double m,double v,double p,double q,double rate) const{
        return weight-rate*(m/(1.-p))/value(std::sqrt(v/(1.-q)));
    }
    std::string source() const{
        std::vector<std::string> stack;
        for(char c:code_){
            if(binary(c)){
                auto b=std::move(stack.back());stack.pop_back();
                stack.back()="("+stack.back()+c+b+")";
            }else if(unary(c)){
                stack.back()=c=='r'?"root(1+"+stack.back()+")":"(1/(1+"+stack.back()+"))";
            }else if(c=='s')stack.emplace_back("root(v/(1-q))");
            else stack.emplace_back(c=='a'?"0.01":c=='b'?"0.1":c=='c'?"0.5":"1");
        }
        return "skelly rune 2\nskell recipe discoverweight with weight as number, m as number, v as number, p as number, q as number, rate as number yields number\nskell return weight-rate*(m/(1-p))/("+stack.back()+"+0.00000001)\nskell end\nreveal discoverweight\nawaken\n";
    }
};
inline bool qualify_expression(const Expression& e){
    // Central differences of the synthesized denominator, independent of AD.
    for(double s:{.001,.03,.1,.5,1.,2.,10.}){
        const auto a=e.differentiate(s);
        const auto numeric=(e.value(s+1e-6)-e.value(s-1e-6))/2e-6;
        if(!std::isfinite(a.value)||!std::isfinite(a.derivative)||a.value<=0.||
           std::abs(a.derivative-numeric)>1e-5*(1.+std::abs(numeric))||a.value!=e.value(s))return false;
    }
    for(double m:{-.1,0.,.1})for(double v:{0.,1e-8,.1,1.}){
        const auto x=e.update(.25,m,v,.9,.999,.006);
        if(!std::isfinite(x)||(m==0.?x!=.25:m>0.?x>=.25:x<=.25))return false;
    }
    return true;
}
inline std::vector<std::string> expression_mutations(const std::string& parent,unsigned generation){
    const std::string base=parent=="-"?"sb+":parent;
    std::vector<std::string> out;
    const auto add=[&](std::string code){
        try{Expression e(code);if(code!=parent&&qualify_expression(e)){
            for(const auto& x:out)if(x==code)return;
            out.push_back(std::move(code));
        }}catch(const std::invalid_argument&){}
    };
    const char term="sabcd"[generation%5],op=generation%2?'+':'*';
    add(base+term+op);
    add(base+term+(op=='+'?'*':'+'));
    add(base+'r');add(base+'i');
    for(std::size_t i=0;i<base.size();++i){
        auto code=base;
        code[i]=base[i]=='+'?'*':base[i]=='*'?'+':base[i]=='r'?'i':base[i]=='i'?'r':term;
        add(std::move(code));
    }
    // A bounded fresh branch permits escape from the incumbent expression.
    add(std::string("s")+term+"*b+");
    add(std::string("s")+term+"+c*");
    return out;
}
}
