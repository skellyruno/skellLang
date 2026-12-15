#include "../runtime/tensor_graph.h"
#include <array>
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <vector>
using skell::math::TensorGraph;
using skell::math::Numbers;
namespace {
// Induce a cyclic translation from sparse observed successor edges.
// The explicit translation hypothesis is tested on all supplied edges,
// then composed without fitting individual unseen input pairs.
unsigned infer_shift(const std::vector<std::pair<unsigned,unsigned>>& edges,unsigned modulus){
    if(modulus<2||modulus>64||edges.size()<2||edges.size()>modulus)throw std::invalid_argument("composition evidence");
    std::array<bool,64> seen{};unsigned shift=modulus;
    for(const auto& edge:edges){
        if(edge.first>=modulus||edge.second>=modulus||seen[edge.first])throw std::invalid_argument("composition edge");
        seen[edge.first]=true;
        const unsigned candidate=(edge.second+modulus-edge.first)%modulus;
        if(shift==modulus)shift=candidate;
        else if(shift!=candidate)throw std::domain_error("nontranslation");
    }
    return shift;
}
unsigned compose(unsigned input,unsigned shift,unsigned count,unsigned modulus){
    if(modulus<2||modulus>64||input>=modulus||shift>=modulus||count>4096)throw std::invalid_argument("composition domain");
    return (input+shift*count)%modulus;
}
void composition_test(){
    std::size_t cases=0;
    for(unsigned m:{7u,11u,19u})for(unsigned shift=1;shift<m;++shift){
        const auto recovered=infer_shift({{0,shift},{1,(1+shift)%m}},m);
        for(unsigned x=2;x<m;++x)for(unsigned k=0;k<32;++k){
            unsigned oracle=x;for(unsigned j=0;j<k;++j)oracle=(oracle+shift)%m;
            if(compose(x,recovered,k,m)!=oracle)throw std::logic_error("composition mismatch");
            ++cases;
        }
    }
    bool rejected=false;
    try{(void)infer_shift({{0,1},{1,4}},7);}catch(const std::domain_error&){rejected=true;}
    if(!rejected)throw std::logic_error("inconsistent evidence accepted");
    std::printf("Compositional translation hypothesis: %zu unseen input/depth cases, inconsistent evidence rejected\n",cases);
}
// Static typed plan for a small tensor DAG: input, transposed linear,
// add and tanh. The plan checks shapes before executing through existing
// native AD runtime. This is a host IR prototype, not source syntax.
enum class Op {input,linear,add,tanh};
struct Node {Op op;TensorGraph::Shape shape;std::size_t a=0,b=0;};
bool same(TensorGraph::Shape a,TensorGraph::Shape b){return a.rows==b.rows&&a.cols==b.cols;}
class Plan {
    std::vector<Node> nodes_;
public:
    std::size_t append(Node n){
        if(nodes_.size()>=64||!n.shape.rows||!n.shape.cols||n.shape.rows>128||n.shape.cols>128)
            throw std::invalid_argument("plan shape budget");
        if(n.op!=Op::input){
            const auto a=nodes_.at(n.a).shape;
            if(n.op==Op::tanh){if(!same(a,n.shape))throw std::invalid_argument("plan tanh");}
            else{
                const auto b=nodes_.at(n.b).shape;
                if(n.op==Op::linear){
                    if(a.cols!=b.cols||!same(n.shape,{a.rows,b.rows}))throw std::invalid_argument("plan linear");
                }else if(n.op!=Op::add||!same(a,b)||!same(a,n.shape))throw std::invalid_argument("plan add");
            }
        }
        nodes_.push_back(n);return nodes_.size()-1;
    }
    TensorGraph lower(const std::vector<Numbers>& inputs,TensorGraph::LinearOrder order) const{
        TensorGraph g(order);std::vector<TensorGraph::Id> ids;std::size_t at=0;
        for(const auto& n:nodes_){
            switch(n.op){
                case Op::input:ids.push_back(g.input(n.shape,inputs.at(at++)));break;
                case Op::linear:ids.push_back(g.linear(ids.at(n.a),ids.at(n.b)));break;
                case Op::add:ids.push_back(g.add(ids.at(n.a),ids.at(n.b)));break;
                case Op::tanh:ids.push_back(g.tanh(ids.at(n.a)));break;
            }
        }
        if(at!=inputs.size())throw std::invalid_argument("plan input count");
        return g;
    }
};
void tensor_plan_test(){
    using Order=TensorGraph::LinearOrder;
    for(std::size_t width:{8u,16u,32u,64u}){
        Plan p;const auto x=p.append({Op::input,{8,width}}),weight=p.append({Op::input,{width,width}});
        const auto linear=p.append({Op::linear,{8,width},x,weight});
        const auto residual=p.append({Op::add,{8,width},linear,x});
        const auto output=p.append({Op::tanh,{8,width},residual});
        std::vector<Numbers> inputs{Numbers(8*width),Numbers(width*width)};
        for(auto& a:inputs)for(std::size_t j=0;j<a.size();++j)a[j]=static_cast<double>(static_cast<int>(j%19)-9)*.03125;
        auto direct=p.lower(inputs,Order::dot),packed=p.lower(inputs,Order::packed);
        if(direct.value(output)!=packed.value(output))throw std::logic_error("plan schedule parity");
        bool rejected=false;try{(void)p.append({Op::linear,{8,width+1},x,weight});}catch(const std::invalid_argument&){rejected=true;}
        if(!rejected)throw std::logic_error("plan accepted invalid shape");
        const auto bench=[&](Order order){
            const auto start=std::chrono::steady_clock::now();double checksum=0.;
            for(unsigned i=0;i<80;++i){const auto g=p.lower(inputs,order);checksum+=g.value(output)[i%g.value(output).size()];}
            return std::pair<double,double>{std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count(),checksum};
        };
        std::array<double,5> dot{},pack{};
        for(std::size_t i=0;i<dot.size();++i){
            const auto a=bench(i%2?Order::packed:Order::dot),b=bench(i%2?Order::dot:Order::packed);
            if(a.second!=b.second)throw std::logic_error("plan benchmark parity");
            dot[i]=i%2?b.first:a.first;pack[i]=i%2?a.first:b.first;
        }
        std::sort(dot.begin(),dot.end());std::sort(pack.begin(),pack.end());
        std::printf("Typed tensor plan width %zu, dot %.6f us, packed %.6f us (80 executions; median of 5 alternating trials)\n",width,dot[2],pack[2]);
    }
}
}
int main(){
    try{composition_test();tensor_plan_test();return 0;}
    catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
