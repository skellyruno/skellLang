#pragma once
// Classical pure-state simulator and portable quantum circuit description.
// Little-endian qubit numbering; no claim of hardware execution.
#include "scientific.h"
#include <iomanip>
#include <locale>
#include <sstream>
namespace skell::quantum {
using Complex=math::Complex;
enum class Gate {h,x,z,s,t,rx,ry,rz,cx,cz,cp,swap};
struct Instruction {Gate gate;std::size_t a,b;double angle;};
inline bool two(Gate g) noexcept{return g==Gate::cx||g==Gate::cz||g==Gate::cp||g==Gate::swap;}
inline bool angled(Gate g) noexcept{return g==Gate::rx||g==Gate::ry||g==Gate::rz||g==Gate::cp;}
inline bool involution(Gate g) noexcept{return g==Gate::h||g==Gate::x||g==Gate::z||g==Gate::cx||g==Gate::cz||g==Gate::swap;}
class Circuit {
    std::size_t qubits_;
    std::vector<Instruction> instructions_;
public:
    explicit Circuit(std::size_t q):qubits_(q){if(!q||q>20)throw std::length_error("quantum qubit budget");}
    std::size_t qubits() const noexcept{return qubits_;}
    const std::vector<Instruction>& instructions() const noexcept{return instructions_;}
    void append(Gate g,std::size_t a,std::size_t b=0,double angle=0.){
        if(static_cast<unsigned>(g)>static_cast<unsigned>(Gate::swap)||a>=qubits_||
           (two(g)&&(b>=qubits_||a==b))||!std::isfinite(angle)||std::abs(angle)>10000.||
           (!angled(g)&&angle!=0.)||(!two(g)&&b!=0)||
           instructions_.size()>=4096||instructions_.size()+1>134217728/(std::size_t{1}<<qubits_))
            throw std::invalid_argument("quantum instruction or work budget");
        instructions_.push_back({g,a,b,angle});
    }
    Circuit simplified() const{
        Circuit out(qubits_);
        for(const auto& g:instructions_){
            if(!out.instructions_.empty()){
                const auto& last=out.instructions_.back();
                if(last.gate==g.gate&&last.a==g.a&&last.b==g.b&&
                   (involution(g.gate)||(angled(g.gate)&&last.angle==-g.angle))){
                    out.instructions_.pop_back();continue;
                }
            }
            out.instructions_.push_back(g);
        }
        return out;
    }
    std::string openqasm() const{
        std::ostringstream out;out.imbue(std::locale::classic());
        out<<"OPENQASM 3.0;\ninclude \"stdgates.inc\";\nqubit["<<qubits_<<"] q;\n";
        out<<std::setprecision(17);
        for(const auto& i:instructions_){
            const char* names[]={"h","x","z","s","t","rx","ry","rz","cx","cz","cp","swap"};
            out<<names[static_cast<unsigned>(i.gate)];
            if(angled(i.gate))out<<"("<<i.angle<<")";
            out<<" q["<<i.a<<"]";
            if(two(i.gate))out<<", q["<<i.b<<"]";
            out<<";\n";
        }
        return out.str();
    }
};
class StateVector {
    std::size_t qubits_;
    std::vector<Complex> state_;
    static std::size_t size(std::size_t q){if(!q||q>20)throw std::length_error("quantum qubit budget");return std::size_t{1}<<q;}
    void apply(const Instruction& i){
        const auto a=std::size_t{1}<<i.a,b=std::size_t{1}<<i.b;
        if(two(i.gate)){
            const Complex phase=i.gate==Gate::cp?std::polar(1.,i.angle):Complex(-1.,0.);
            for(std::size_t k=0;k<state_.size();++k){
                if(!(k&a))continue;
                if(i.gate==Gate::cx||i.gate==Gate::swap){
                    if(!(k&b))std::swap(state_[k],state_[i.gate==Gate::cx?k|b:(k^a)|b]);
                }else if(k&b)state_[k]*=phase;
            }
            return;
        }
        Complex m00=1.,m01=0.,m10=0.,m11=1.;
        const double t=i.angle*.5,co=std::cos(t),si=std::sin(t);
        switch(i.gate){
        case Gate::h:m00=m01=m10=std::sqrt(.5);m11=-m00;break;
        case Gate::x:m00=m11=0.;m01=m10=1.;break;
        case Gate::z:m11=-1.;break;
        case Gate::s:m11=Complex(0.,1.);break;
        case Gate::t:m11=std::polar(1.,std::acos(-1.)*.25);break;
        case Gate::rx:m00=m11=co;m01=m10=Complex(0.,-si);break;
        case Gate::ry:m00=m11=co;m01=-si;m10=si;break;
        case Gate::rz:m00=std::polar(1.,-t);m11=std::polar(1.,t);break;
        default:throw std::logic_error("invalid single qubit operation");
        }
        for(std::size_t start=0;start<state_.size();start+=2*a)
            for(std::size_t j=0;j<a;++j){
                const auto p=start+j,q=p+a;
                const auto x=state_[p],y=state_[q];
                state_[p]=m00*x+m01*y;state_[q]=m10*x+m11*y;
            }
    }
public:
    explicit StateVector(std::size_t q,std::size_t basis=0):qubits_(q),state_(size(q)){
        if(basis>=state_.size())throw std::invalid_argument("quantum basis");
        state_[basis]=1.;
    }
    const std::vector<Complex>& amplitudes() const noexcept{return state_;}
    void execute(const Circuit& circuit){
        if(circuit.qubits()!=qubits_)throw std::invalid_argument("circuit state dimension");
        for(const auto& gate:circuit.instructions())apply(gate);
    }
    double norm() const noexcept{double total=0.;for(const auto& v:state_)total+=std::norm(v);return total;}
    double expectation_z(std::size_t qubit) const{
        if(qubit>=qubits_)throw std::invalid_argument("observable qubit");
        const auto mask=std::size_t{1}<<qubit;
        double result=0.;for(std::size_t k=0;k<state_.size();++k)result+=(k&mask?-1.:1.)*std::norm(state_[k]);
        return result;
    }
};
}
