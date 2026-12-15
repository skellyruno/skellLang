#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <utility>
#include <vector>
namespace skell::math {
// A bounded, ordered elementwise program. Each argument is independent.
// Forward and reverse use cell-local scratch instead of tensor intermediates.
class ElementwiseProgram {
public:
    enum class Code {literal,add,sub,mul};
    struct Step {Code op;std::size_t a,b;double constant;};
    using Buffer=std::vector<double>;
    struct Result {Buffer values;std::vector<Buffer> gradients;};
private:
    static constexpr std::size_t limit=72,cell_cap=4194304,max_cells=1048576;
    std::size_t arity_,result_;
    std::vector<Step> steps_;
    std::array<bool,limit> live_{};
    static void check(double v){
        if(!(std::abs(v)<=std::ldexp(1.,400)))throw std::domain_error("elementwise numeric domain");
    }
public:
    ElementwiseProgram(std::size_t arity,std::vector<Step> steps,std::size_t result)
        :arity_(arity),result_(result),steps_(std::move(steps)){
        if(!arity_||arity_>8||steps_.size()>64||result_>=arity_+steps_.size())
            throw std::invalid_argument("elementwise program budget");
        for(std::size_t i=0;i<steps_.size();++i){
            const auto& s=steps_[i];
            if(s.op==Code::literal)check(s.constant);
            else if((s.op!=Code::add&&s.op!=Code::sub&&s.op!=Code::mul)||s.a>=arity_+i||s.b>=arity_+i)
                throw std::invalid_argument("elementwise dependency");
        }
        live_[result_]=true;
        for(std::size_t i=steps_.size();i-- >0;){
            const auto& s=steps_[i];
            if(live_[arity_+i]&&s.op!=Code::literal){live_[s.a]=true;live_[s.b]=true;}
        }
    }
    std::size_t scratch_bytes()const noexcept{return 2*limit*sizeof(double);}
    Result evaluate(const std::vector<Buffer>& inputs,bool reverse=false)const{
        if(inputs.size()!=arity_)throw std::invalid_argument("elementwise arity");
        const auto cells=inputs.front().size();
        // Match the eager graph's existing storage admission (plus sum root).
        if(!cells||cells>max_cells||cells>(cell_cap-(reverse?2u:0u))/(2*(arity_+steps_.size())))
            throw std::length_error("elementwise cell budget");
        for(const auto& input:inputs)if(input.size()!=cells)throw std::invalid_argument("elementwise shape");
        Result out;out.values.resize(cells);
        if(reverse)out.gradients.assign(arity_,Buffer(cells));
        std::array<double,limit> v{},g{};
        double total=0.;
        for(std::size_t cell=0;cell<cells;++cell){
            for(std::size_t j=0;j<arity_;++j){v[j]=inputs[j][cell];check(v[j]);}
            for(std::size_t i=0;i<steps_.size();++i){
                const auto& s=steps_[i];auto& z=v[arity_+i];
                switch(s.op){
                case Code::literal:z=s.constant;break;
                case Code::add:z=v[s.a]+v[s.b];break;
                case Code::sub:z=v[s.a]-v[s.b];break;
                case Code::mul:z=v[s.a]*v[s.b];break;
                }
                check(z);
            }
            out.values[cell]=v[result_];
            if(!reverse)continue;
            total+=v[result_];
            g.fill(0.);g[result_]=1.;
            for(std::size_t i=steps_.size();i-- >0;){
                const auto& s=steps_[i];const auto at=arity_+i;
                if(!live_[at])continue;
                // Deliberately preserve two ordered updates even for a==b.
                switch(s.op){
                case Code::literal:break;
                case Code::add:g[s.a]+=g[at];g[s.b]+=g[at];break;
                case Code::sub:g[s.a]+=g[at];g[s.b]-=g[at];break;
                case Code::mul:g[s.a]+=g[at]*v[s.b];g[s.b]+=g[at]*v[s.a];break;
                }
            }
            for(std::size_t j=0;j<arity_+steps_.size();++j)if(live_[j])check(g[j]);
            for(std::size_t j=0;j<arity_;++j)out.gradients[j][cell]=g[j];
        }
        if(reverse)check(total);
        return out;
    }
};
}
