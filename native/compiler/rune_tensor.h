#pragma once
#include "rune_ranges.h"
#include "../runtime/tensor_graph.h"
#include "../runtime/execution_predictor.h"

namespace skell {
// Lower an already typed straight-line recipe into reusable elementwise
// instructions. Identical ordered nodes share a single reverse-mode edge.
class TensorRecipe {
    using Graph=math::TensorGraph;
    struct Step {ExprOp op;std::size_t a,b;double constant;};
    std::vector<Step> steps_;
    std::size_t arity_,result_=0;
public:
    explicit TensorRecipe(const Function& f):arity_(f.inputs.size()){
        if(!arity_||arity_>8||f.locals.size()>32||f.result!=Kind::number)
            throw std::invalid_argument("expected pure numeric expression");
        for(const auto& param:f.inputs)if(param.type!=Kind::number)
            throw std::invalid_argument("tensor argument type");
        std::vector<std::pair<View,std::size_t>> names;
        for(std::size_t j=0;j<arity_;++j)names.emplace_back(f.inputs[j].name,j);
        // Lower immutable numeric bindings in source order. Even unused
        // bindings retain their domain checks; mutation/control flow is rejected.
        const auto lower=[&](const Expression& e){
        if(e.nodes.empty()||e.nodes.size()>64)throw std::invalid_argument("tensor expression size");
        std::array<std::size_t,64> refs{};
        for(std::size_t i=0;i<e.nodes.size();++i){
            const auto& n=e.nodes[i];
            if(e.types.kinds[i]!=Kind::number)throw std::invalid_argument("tensor type");
            auto text=token(e,n);
            if(n.op==ExprOp::name){
                const auto found=std::find_if(names.begin(),names.end(),[&](const auto& binding){return binding.first==text;});
                if(found==names.end())throw std::invalid_argument("tensor parameter or binding");
                refs[i]=found->second;continue;
            }
            Step s{n.op,0,0,0.};
            if(n.op==ExprOp::literal){
                s.constant=decimal(text);
            }else{
                if((n.op!=ExprOp::add&&n.op!=ExprOp::sub&&n.op!=ExprOp::mul)||n.argc!=2||
                   static_cast<std::size_t>(n.args[0])>=i||static_cast<std::size_t>(n.args[1])>=i)
                    throw std::invalid_argument("unsupported tensor instruction");
                s.a=refs[n.args[0]];s.b=refs[n.args[1]];
            }
            std::size_t j=0;
            for(;j<steps_.size();++j){
                const auto& old=steps_[j];
                if(old.op==s.op&&old.a==s.a&&old.b==s.b&&old.constant==s.constant&&std::signbit(old.constant)==std::signbit(s.constant))break;
            }
            if(j==steps_.size()){
                if(steps_.size()>=64)throw std::length_error("tensor instruction budget");
                steps_.push_back(s);
            }
            refs[i]=arity_+j;
        }
        return refs[e.nodes.size()-1];
        };
        for(const auto& local:f.locals){
            if(local.flow!=Flow::value||local.symbol.type!=Kind::number)
                throw std::invalid_argument("tensor recipe requires immutable numeric bindings");
            const auto id=lower(local.expr);
            names.emplace_back(local.symbol.name,id);
        }
        result_=lower(f.returns);
    }
    std::size_t instructions()const{return steps_.size();}
    // Compile once, reuse across independent, equal-length flat buffers.
    // Reverse result is the gradient of sum(output), like Graph::sum.
    math::ElementwiseProgram fused()const{
        using Program=math::ElementwiseProgram;
        std::vector<Program::Step> lowered;
        lowered.reserve(steps_.size());
        for(const auto& s:steps_){
            Program::Code code;
            switch(s.op){
                case ExprOp::literal:code=Program::Code::literal;break;
                case ExprOp::add:code=Program::Code::add;break;
                case ExprOp::sub:code=Program::Code::sub;break;
                case ExprOp::mul:code=Program::Code::mul;break;
                default:throw std::logic_error("unsupported fused tensor instruction");
            }
            lowered.push_back({code,s.a,s.b,s.constant});
        }
        return Program(arity_,std::move(lowered),result_);
    }
    // Each packet encodes two independent 15-bit unsigned coordinates.
    // Prove every intermediate fits u32 before emitting any executable code.
    // Explicit opt-in preparation for the whole typed elementwise recipe.
    math::AdaptiveElementwiseProgram adaptive(
        const std::vector<math::Numbers>& calibration,const std::vector<math::Numbers>& validation,
        bool reverse=false,std::size_t budget=64u*1024u*1024u,
        std::size_t expected_calls=0,const std::string& environment={},
        const math::AdaptiveElementwiseProgram::Profile* previous=nullptr)const{
        return math::AdaptiveElementwiseProgram(fused(),calibration,validation,reverse,budget,expected_calls,environment,previous);
    }
    // A learned hint is qualified on fresh inputs, never trusted as timing evidence.
    math::AdaptiveElementwiseProgram predictive(
        const math::ExecutionPredictor& model,const std::vector<math::Numbers>& calibration,
        const std::vector<math::Numbers>& validation,bool reverse,
        const std::string& environment,std::size_t budget=64u*1024u*1024u,
        std::size_t expected_calls=0)const{
        auto p=fused();
        const auto key=math::AdaptiveElementwiseProgram::describe(p,calibration.empty()?0:calibration.front().size(),reverse,environment,budget);
        const math::AdaptiveElementwiseProgram::Prediction hint{key,model.recommend(key)};
        return math::AdaptiveElementwiseProgram(std::move(p),calibration,validation,reverse,budget,expected_calls,environment,nullptr,&hint);
    }
    std::string packed_shader()const{
        if(arity_!=2)return {};
        std::array<std::uint64_t,72> bounds{32767,32767};
        std::string body=R"WGSL(@group(0) @binding(0) var<storage,read_write> data: array<u32>;
@compute @workgroup_size(64)
fn main(@builtin(global_invocation_id) id: vec3<u32>){
  if(id.x >= arrayLength(&data)){return;}
  let t0 = data[id.x] & 32767u;
  let t1 = (data[id.x] >> 16u) & 32767u;
)WGSL";
        std::size_t i=arity_;
        for(const auto& s:steps_){
            std::string rhs;
            if(s.op==ExprOp::literal){
                if(!(s.constant>=0&&s.constant<=4294967295.&&std::floor(s.constant)==s.constant))return {};
                bounds[i]=static_cast<std::uint64_t>(s.constant);
                rhs=std::to_string(bounds[i])+"u";
            }else{
                if(s.op!=ExprOp::add&&s.op!=ExprOp::mul)return {};
                const bool add=s.op==ExprOp::add;
                bounds[i]=add?bounds[s.a]+bounds[s.b]:bounds[s.a]*bounds[s.b];
                if(bounds[i]>4294967295ULL)return {};
                rhs="t"+std::to_string(s.a)+(add?" + t":" * t")+std::to_string(s.b);
            }
            body+="  let t"+std::to_string(i++)+" = "+rhs+";\n";
        }
        return body+"  data[id.x] = t"+std::to_string(result_)+";\n}\n";
    }
    Graph::Id apply(Graph& graph,const std::vector<Graph::Id>& inputs)const{
        if(inputs.size()!=arity_)throw std::invalid_argument("tensor arity");
        const auto shape=graph.shape(inputs.front());
        std::array<Graph::Id,72> ids{};
        std::size_t pos=0;
        for(auto id:inputs){
            const auto other=graph.shape(id);
            if(other.rows!=shape.rows||other.cols!=shape.cols)throw std::invalid_argument("tensor argument shape");
            ids[pos++]=id;
        }
        for(const auto& step:steps_){
            const auto a=ids[step.a],b=ids[step.b];
            switch(step.op){
            case ExprOp::literal:ids[pos++]=graph.input(shape,math::Numbers(shape.rows*shape.cols,step.constant));break;
            case ExprOp::add:ids[pos++]=graph.add(a,b);break;
            case ExprOp::sub:ids[pos++]=graph.subtract(a,b);break;
            case ExprOp::mul:ids[pos++]=graph.multiply(a,b);break;
            default:throw std::logic_error("bad tensor step");
            }
        }
        return ids[result_];
    }
};
}
