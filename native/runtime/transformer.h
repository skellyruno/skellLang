#pragma once
// Bounded CPU reference decoder. Every weight participates in reverse-mode
// differentiation; not a large-model or accelerator implementation.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>
#include "tensor_graph.h"
#include "worker_pool.h"
namespace skell::math {
class TransformerTape {
public:
    using Id=std::uint32_t;
private:
    static constexpr Id none=std::numeric_limits<Id>::max();
    struct Node {double value,grad,da,db;Id a,b;};
    std::vector<Node> nodes_;
    Id append(double v,Id a=none,Id b=none,double da=0.,double db=0.){
        if(nodes_.size()>=250000||!std::isfinite(v)||!std::isfinite(da)||!std::isfinite(db))
            throw std::domain_error("transformer tape budget or domain");
        nodes_.push_back({v,0.,da,db,a,b});return static_cast<Id>(nodes_.size()-1);
    }
public:
    TransformerTape(){nodes_.reserve(32768);}
    void clear() noexcept{nodes_.clear();}
    double value(Id a) const{return nodes_[a].value;}
    double gradient(Id a) const{return nodes_[a].grad;}
    Id constant(double v){return append(v);}
    Id add(Id a,Id b){return append(value(a)+value(b),a,b,1.,1.);}
    Id sub(Id a,Id b){return append(value(a)-value(b),a,b,1.,-1.);}
    Id mul(Id a,Id b){return append(value(a)*value(b),a,b,value(b),value(a));}
    Id scale(Id a,double k){return append(value(a)*k,a,none,k);}
    Id div(Id a,Id b){const double inv=1./value(b);return append(value(a)*inv,a,b,inv,-value(a)*inv*inv);}
    Id exp(Id a){const auto y=std::exp(value(a));return append(y,a,none,y);}
    Id log(Id a){return append(std::log(value(a)),a,none,1./value(a));}
    Id tanh(Id a){const auto y=std::tanh(value(a));return append(y,a,none,1.-y*y);}
    Id rsqrt(Id a){const auto y=1./std::sqrt(value(a));return append(y,a,none,-.5*y*y*y);}
    void backward(Id result){
        nodes_[result].grad=1.;
        for(std::size_t i=nodes_.size();i-- >0;){
            const auto n=nodes_[i];
            if(n.a!=none)nodes_[n.a].grad+=n.grad*n.da;
            if(n.b!=none)nodes_[n.b].grad+=n.grad*n.db;
        }
    }
};
class TinyTransformer {
public:
    using Id=TransformerTape::Id;
    using Tokens=std::vector<std::size_t>;
    using Values=std::vector<double>;
    using AdamKernel=double(*)(double,double,double,double,double,double);
    struct Example {Tokens input,target;}; // target==vocabulary masks loss
    struct Checkpoint {Values parameters,first,second;double beta1,beta2;std::uint64_t steps;};
private:
    std::size_t vocab_,context_,width_,heads_,hidden_;
    std::size_t embedding_,position_,norm1_,q_,k_,v_,o_,norm2_,up_,down_,head_,bias_;
    struct Block {std::size_t norm1,q,k,v,o,norm2,up,down;};
    std::vector<Block> extra_blocks_;
    TensorGraph::LinearOrder linear_order_;
    Values weights_,first_,second_,gradient_,proposal_,new_first_,new_second_;
    double beta1_=1.,beta2_=1.;
    std::uint64_t steps_=0;
    TransformerTape tape_;
    std::vector<Id> leaves_;
    AdamKernel adam_;
    bool tensor_backend_;
    std::size_t graph_nodes_=0,graph_cells_=0;
    static double adam_reference(double weight,double m,double v,double p,double q,double rate){
        return weight-rate*(m/(1.-p))/(std::sqrt(v/(1.-q))+1e-8);
    }
    std::size_t allocate(std::size_t count){const auto at=weights_.size();weights_.resize(at+count);return at;}
    void initialize(std::size_t at,std::size_t count,std::size_t fanin,std::size_t fanout,std::uint64_t& seed){
        const double limit=std::sqrt(6./static_cast<double>(fanin+fanout));
        for(std::size_t i=0;i<count;++i){
            seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;
            weights_[at+i]=(2.*static_cast<double>(seed>>11)*0x1p-53-1.)*limit;
        }
    }
    static void domain(const Values& v,double bound){
        if(!bounded_values(v,bound))throw std::domain_error("transformer parameter domain");
    }
    void validate(const Tokens& input) const{
        if(input.empty()||input.size()>context_)throw std::invalid_argument("transformer context");
        for(auto t:input)if(t>=vocab_)throw std::invalid_argument("transformer token");
    }
    void prepare(){tape_.clear();leaves_.clear();for(double p:weights_)leaves_.push_back(tape_.constant(p));}
    std::vector<Id> linear(const std::vector<Id>& input,std::size_t offset,std::size_t output){
        std::vector<Id> result(output);
        for(std::size_t j=0;j<output;++j){
            auto sum=tape_.constant(0.);
            for(std::size_t i=0;i<input.size();++i)sum=tape_.add(sum,tape_.mul(input[i],leaves_[offset+j*input.size()+i]));
            result[j]=sum;
        }
        return result;
    }
    std::vector<Id> norm(const std::vector<Id>& x,std::size_t offset){
        auto sum=tape_.constant(0.);
        for(auto value:x)sum=tape_.add(sum,tape_.mul(value,value));
        const auto inv=tape_.rsqrt(tape_.add(tape_.scale(sum,1./static_cast<double>(width_)),tape_.constant(1e-5)));
        std::vector<Id> result(width_);
        for(std::size_t i=0;i<width_;++i)result[i]=tape_.mul(tape_.mul(x[i],inv),leaves_[offset+i]);
        return result;
    }
    std::vector<Id> softmax(const std::vector<Id>& x){
        double maximum=-std::numeric_limits<double>::infinity();
        for(auto id:x)maximum=std::max(maximum,tape_.value(id));
        const auto shift=tape_.constant(maximum);
        auto sum=tape_.constant(0.);std::vector<Id> result;
        for(auto id:x){const auto e=tape_.exp(tape_.sub(id,shift));result.push_back(e);sum=tape_.add(sum,e);}
        for(auto& id:result)id=tape_.div(id,sum);
        return result;
    }
    std::vector<std::vector<Id>> forward(const Tokens& input){
        validate(input);prepare();
        const auto length=input.size(),size=width_/heads_;
        std::vector<std::vector<Id>> x(length),qs(length),ks(length),vs(length),logits(length);
        for(std::size_t t=0;t<length;++t){
            x[t].resize(width_);
            for(std::size_t j=0;j<width_;++j)x[t][j]=tape_.add(leaves_[embedding_+input[t]*width_+j],leaves_[position_+t*width_+j]);
            const auto normalized=norm(x[t],norm1_);
            qs[t]=linear(normalized,q_,width_);ks[t]=linear(normalized,k_,width_);vs[t]=linear(normalized,v_,width_);
        }
        for(std::size_t t=0;t<length;++t){
            std::vector<Id> context(width_);
            for(std::size_t head=0;head<heads_;++head){
                const auto offset=head*size;std::vector<Id> scores;
                for(std::size_t past=0;past<=t;++past){
                    auto sum=tape_.constant(0.);
                    for(std::size_t j=0;j<size;++j)sum=tape_.add(sum,tape_.mul(qs[t][offset+j],ks[past][offset+j]));
                    scores.push_back(tape_.scale(sum,1./std::sqrt(static_cast<double>(size))));
                }
                const auto probabilities=softmax(scores);
                for(std::size_t j=0;j<size;++j){
                    auto sum=tape_.constant(0.);
                    for(std::size_t past=0;past<=t;++past)sum=tape_.add(sum,tape_.mul(probabilities[past],vs[past][offset+j]));
                    context[offset+j]=sum;
                }
            }
            auto residual=linear(context,o_,width_);
            for(std::size_t j=0;j<width_;++j)residual[j]=tape_.add(residual[j],x[t][j]);
            auto middle=linear(norm(residual,norm2_),up_,hidden_);
            for(auto& id:middle)id=tape_.tanh(id);
            auto final=linear(middle,down_,width_);
            for(std::size_t j=0;j<width_;++j)final[j]=tape_.add(final[j],residual[j]);
            logits[t]=linear(final,head_,vocab_);
            for(std::size_t j=0;j<vocab_;++j)logits[t][j]=tape_.add(logits[t][j],leaves_[bias_+j]);
        }
        return logits;
    }
    std::size_t validate_batch(const std::vector<Example>& batch) const{
        if(batch.empty()||batch.size()>32)throw std::invalid_argument("transformer batch");
        if(tensor_backend_&&weights_.size()>4194304/batch.size())throw std::length_error("transformer batch parameter budget");
        std::size_t count=0;
        for(const auto& ex:batch){
            validate(ex.input);
            if(ex.target.size()!=ex.input.size())throw std::invalid_argument("transformer target shape");
            for(auto t:ex.target){if(t>vocab_)throw std::invalid_argument("transformer target");if(t<vocab_)++count;}
        }
        if(!count)throw std::invalid_argument("empty transformer loss");
        return count;
    }
    using Graph=TensorGraph;
    struct GraphParameters {
        std::vector<std::pair<Graph::Id,std::size_t>> offsets;
        std::vector<Block> layers;
        Graph::Id embeddings,position,head,bias;
    };
    Graph::Id graph_forward(Graph& g,const Tokens& input,GraphParameters& parameters) const{
        validate(input);
        if(parameters.offsets.empty()){
            const auto bind=[&](std::size_t at,std::size_t rows,std::size_t cols){
                const auto id=g.input({rows,cols},Values(weights_.data()+at,weights_.data()+at+rows*cols));
                parameters.offsets.emplace_back(id,at);return id;
            };
            const auto bind_block=[&](const Block& b){
                parameters.layers.push_back({bind(b.norm1,1,width_),bind(b.q,width_,width_),
                    bind(b.k,width_,width_),bind(b.v,width_,width_),bind(b.o,width_,width_),
                    bind(b.norm2,1,width_),bind(b.up,hidden_,width_),bind(b.down,width_,hidden_)});
            };
            parameters.embeddings=bind(embedding_,vocab_,width_);
            parameters.position=bind(position_,context_,width_);
            bind_block({norm1_,q_,k_,v_,o_,norm2_,up_,down_});
            for(const auto& b:extra_blocks_)bind_block(b);
            parameters.head=bind(head_,vocab_,width_);
            parameters.bias=bind(bias_,1,vocab_);
        }else g.rewind_inputs(parameters.offsets.size());
        Tokens positions(input.size());for(std::size_t i=0;i<positions.size();++i)positions[i]=i;
        const auto token_rows=g.gather(parameters.embeddings,input),position_rows=g.gather(parameters.position,positions);
        const auto x=g.add(token_rows,position_rows);
        const auto block=[&](Graph::Id input_id,const Block& b){
            const auto normal=g.rms(input_id,b.norm1);
            const auto query=g.linear(normal,b.q);
            const auto key=g.linear(normal,b.k);
            const auto val=g.linear(normal,b.v);
            const auto attended=g.attention(query,key,val,heads_);
            const auto projected=g.linear(attended,b.o);
            const auto residual=g.add(projected,input_id);
            const auto normal2=g.rms(residual,b.norm2);
            const auto middle=g.tanh(g.linear(normal2,b.up));
            const auto down=g.linear(middle,b.down);
            return g.add(down,residual);
        };
        auto final=x;
        for(const auto& b:parameters.layers)final=block(final,b);
        const auto logits=g.linear(final,parameters.head);
        return g.bias(logits,parameters.bias);
    }
    double graph_objective(const std::vector<Example>& batch,bool differentiate,std::size_t* correct=nullptr){
        const auto count=validate_batch(batch);
        if(differentiate)std::fill(gradient_.begin(),gradient_.end(),0.);
        double total=0.;
        Graph g(linear_order_);GraphParameters parameters;
        for(const auto& ex:batch){
            const auto logits=graph_forward(g,ex.input,parameters);
            if(correct){
                const auto& row=g.value(logits);
                const auto first=row.data()+(ex.input.size()-1)*vocab_;
                const auto best=std::max_element(first,first+vocab_);
                *correct+=static_cast<std::size_t>(best-first)==ex.target.back();
            }
            const auto loss=g.loss(logits,ex.target);total+=g.value(loss)[0];
            if(differentiate){
                g.backward(loss);
                for(const auto& p:parameters.offsets){
                    const auto& grad=g.gradient(p.first);
                    for(std::size_t i=0;i<grad.size();++i)gradient_[p.second+i]+=grad[i];
                }
            }
            graph_nodes_=g.node_count();graph_cells_=g.reserved_cells();
        }
        if(differentiate){for(double& entry:gradient_)entry/=static_cast<double>(count);domain(gradient_,1e12);}
        return finite(total/static_cast<double>(count));
    }
    double objective(const std::vector<Example>& batch,bool differentiate){
        if(tensor_backend_)return graph_objective(batch,differentiate);
        const auto count=validate_batch(batch);
        if(differentiate)std::fill(gradient_.begin(),gradient_.end(),0.);
        double total=0.;
        for(const auto& ex:batch){
            const auto logits=forward(ex.input);auto loss=tape_.constant(0.);
            for(std::size_t t=0;t<ex.target.size();++t){
                if(ex.target[t]==vocab_)continue;
                double maximum=-std::numeric_limits<double>::infinity();
                for(auto id:logits[t])maximum=std::max(maximum,tape_.value(id));
                const auto shift=tape_.constant(maximum);auto sum=tape_.constant(0.);
                for(auto id:logits[t])sum=tape_.add(sum,tape_.exp(tape_.sub(id,shift)));
                loss=tape_.add(loss,tape_.add(tape_.sub(shift,logits[t][ex.target[t]]),tape_.log(sum)));
            }
            total+=tape_.value(loss);
            if(differentiate){
                tape_.backward(loss);
                for(std::size_t i=0;i<weights_.size();++i)gradient_[i]+=tape_.gradient(leaves_[i]);
            }
        }
        if(differentiate){for(double& g:gradient_)g/=static_cast<double>(count);domain(gradient_,1e12);}
        const double result=total/static_cast<double>(count);
        if(!std::isfinite(result))throw std::domain_error("transformer loss");
        return result;
    }
public:
    static TensorGraph::LinearOrder default_order(){
#if defined(SKELL_MS_SIMD) && defined(_M_X64)
        if(skell::schedule::wide_product())return TensorGraph::LinearOrder::packed;
#endif
        return TensorGraph::LinearOrder::dot;
    }
    TinyTransformer(std::size_t vocab,std::size_t context,std::size_t width,std::size_t heads,std::size_t hidden,
                    std::uint64_t seed=43,AdamKernel adam=adam_reference,bool tensor_backend=false,
                    std::size_t blocks=1,TensorGraph::LinearOrder order=default_order()):
        vocab_(vocab),context_(context),width_(width),heads_(heads),hidden_(hidden),linear_order_(order),adam_(adam),tensor_backend_(tensor_backend){
        if(vocab<2||vocab>(tensor_backend?256u:32u)||!context||context>(tensor_backend?64u:8u)||!width||width>(tensor_backend?128u:16u)||!heads||width%heads||!hidden||hidden>(tensor_backend?256u:32u)||!seed||!adam)
            throw std::invalid_argument("transformer topology budget");
        if(!blocks||blocks>4||(!tensor_backend&&blocks!=1))throw std::invalid_argument("transformer block budget");
        if(order!=TensorGraph::LinearOrder::dot&&order!=TensorGraph::LinearOrder::packed)throw std::invalid_argument("transformer execution order");
        embedding_=allocate(vocab*width);position_=allocate(context*width);norm1_=allocate(width);
        q_=allocate(width*width);k_=allocate(width*width);v_=allocate(width*width);o_=allocate(width*width);
        norm2_=allocate(width);up_=allocate(width*hidden);down_=allocate(hidden*width);
        head_=allocate(vocab*width);bias_=allocate(vocab);
        initialize(embedding_,vocab*width,vocab,width,seed);initialize(position_,context*width,context,width,seed);
        for(auto at:{q_,k_,v_,o_})initialize(at,width*width,width,width,seed);
        initialize(up_,width*hidden,width,hidden,seed);initialize(down_,hidden*width,hidden,width,seed);
        initialize(head_,vocab*width,width,vocab,seed);
        for(std::size_t j=0;j<width;++j){weights_[norm1_+j]=1.;weights_[norm2_+j]=1.;}
        for(std::size_t i=1;i<blocks;++i){
            Block b{};
            b.norm1=allocate(width);b.q=allocate(width*width);b.k=allocate(width*width);b.v=allocate(width*width);
            b.o=allocate(width*width);b.norm2=allocate(width);b.up=allocate(width*hidden);b.down=allocate(hidden*width);
            for(auto at:{b.q,b.k,b.v,b.o})initialize(at,width*width,width,width,seed);
            initialize(b.up,width*hidden,width,hidden,seed);initialize(b.down,hidden*width,hidden,width,seed);
            for(std::size_t j=0;j<width;++j){weights_[b.norm1+j]=1.;weights_[b.norm2+j]=1.;}
            extra_blocks_.push_back(b);
        }
        first_.resize(weights_.size());second_.resize(weights_.size());gradient_.resize(weights_.size());
        proposal_.resize(weights_.size());new_first_.resize(weights_.size());new_second_.resize(weights_.size());
        leaves_.reserve(weights_.size());
    }
    const Values& parameters() const noexcept{return weights_;}
    const Values& gradient() const noexcept{return gradient_;}
    std::uint64_t steps() const noexcept{return steps_;}
    std::size_t graph_nodes() const noexcept{return graph_nodes_;}
    std::size_t graph_cells() const noexcept{return graph_cells_;}
    void use_tensor_backend(){tensor_backend_=true;}
    std::size_t blocks() const noexcept{return extra_blocks_.size()+1;}
    std::vector<std::size_t> parameter_groups() const{
        std::vector<std::size_t> out{embedding_,position_,norm1_,q_,k_,v_,o_,norm2_,up_,down_,head_,bias_};
        for(const auto& b:extra_blocks_)for(auto at:{b.norm1,b.q,b.k,b.v,b.o,b.norm2,b.up,b.down})out.push_back(at);
        return out;
    }
    Checkpoint checkpoint() const{return {weights_,first_,second_,beta1_,beta2_,steps_};}
    void restore(const Checkpoint& cp){
        const auto n=weights_.size();
        if(cp.parameters.size()!=n||cp.first.size()!=n||cp.second.size()!=n||cp.steps>1000000||
           !std::isfinite(cp.beta1)||!std::isfinite(cp.beta2)||cp.beta1<0||cp.beta1>1||cp.beta2<0||cp.beta2>1||
           (!cp.steps&&(cp.beta1!=1.||cp.beta2!=1.))||(cp.steps&&(cp.beta1>=1.||cp.beta2>=1.)))
            throw std::invalid_argument("transformer checkpoint");
        domain(cp.parameters,100.);domain(cp.first,1e12);domain(cp.second,1e24);
        for(double v:cp.second)if(v<0.)throw std::invalid_argument("negative Adam variance");
        weights_=cp.parameters;first_=cp.first;second_=cp.second;beta1_=cp.beta1;beta2_=cp.beta2;steps_=cp.steps;
    }
    // Retrieval validation has one supervised final token per example.
    // Recycle graph storage and compute accuracy before the next rewind.
    std::pair<double,std::size_t> score_last(const std::vector<Example>& batch){
        if(!tensor_backend_)throw std::invalid_argument("validation requires tensor backend");
        validate_batch(batch);
        for(const auto& ex:batch)
            if(ex.target.back()==vocab_||std::any_of(ex.target.begin(),ex.target.end()-1,
                    [&](auto target){return target!=vocab_;}))
                throw std::invalid_argument("expected one final target");
        std::size_t correct=0;
        const double value=graph_objective(batch,false,&correct);
        return {value,correct};
    }
    double loss(const std::vector<Example>& batch){return objective(batch,false);}
    double differentiate(const std::vector<Example>& batch){return objective(batch,true);}
    // Synchronous data parallelism. Each example owns its graph and writes
    // one unnormalized row. validate_batch caps this staging at 2^22 doubles.
    // Summing by example index preserves serial rounding across pool sizes,
    // including uneven masks and shards containing no target tokens.
    double differentiate_parallel(const std::vector<Example>& batch,skell::runtime::WorkerPool& pool){
        if(!tensor_backend_)throw std::invalid_argument("parallel training requires tensor backend");
        const auto count=validate_batch(batch);
        const auto n=weights_.size(),workers=std::min(pool.size(),batch.size());
        Values rows(batch.size()*n),losses(batch.size());
        std::size_t nodes=0,cells=0;
        pool.dispatch(workers,[&](std::size_t worker){
            Graph graph(linear_order_);GraphParameters parameters;
            for(std::size_t i=worker;i<batch.size();i+=workers){
                const auto output=graph_forward(graph,batch[i].input,parameters);
                const auto loss_id=graph.loss(output,batch[i].target);
                losses[i]=graph.value(loss_id)[0];
                graph.backward(loss_id);
                auto* row=rows.data()+i*n;
                for(const auto& parameter:parameters.offsets){
                    const auto& grad=graph.gradient(parameter.first);
                    std::copy(grad.begin(),grad.end(),row+parameter.second);
                }
                if(i+1==batch.size()){
                    nodes=graph.node_count();cells=graph.reserved_cells();
                }
            }
        });
        Values reduced(n);
        double total=0.;
        for(std::size_t i=0;i<batch.size();++i){
            total+=losses[i];
            for(std::size_t j=0;j<n;++j)reduced[j]+=rows[i*n+j];
        }
        for(auto& g:reduced)g/=static_cast<double>(count);
        domain(reduced,1e12);
        const auto result=finite(total/static_cast<double>(count));
        gradient_.swap(reduced);graph_nodes_=nodes;graph_cells_=cells;
        return result;
    }
    Values logits(const Tokens& input,std::size_t position){
        if(position>=input.size())throw std::invalid_argument("transformer output position");
        if(tensor_backend_){Graph g(linear_order_);GraphParameters parameters;const auto output=graph_forward(g,input,parameters);const auto& values=g.value(output);return Values(values.data()+position*vocab_,values.data()+(position+1)*vocab_);}
        const auto result=forward(input);Values out;
        for(auto id:result[position])out.push_back(tape_.value(id));
        return out;
    }
    std::size_t predict(const Tokens& input){
        const auto values=logits(input,input.size()-1);
        return static_cast<std::size_t>(std::max_element(values.begin(),values.end())-values.begin());
    }
    // Research hook: explicit convex EMA coefficients and a typed update
    // callable. Existing train() uses the exact historical constants.
    template<class Update>
    double train_with(const std::vector<Example>& batch,double rate,Update update,
                      double b1,double a1,double b2,double a2,skell::runtime::WorkerPool* pool=nullptr){
        if(!std::isfinite(rate)||rate<=0.||rate>.1||steps_>=1000000||
           !(b1>=0.&&b1<1.&&a1>0.&&a1<=1.&&b2>=0.&&b2<1.&&a2>0.&&a2<=1.)||
           std::abs(b1+a1-1.)>1e-12||std::abs(b2+a2-1.)>1e-12)
            throw std::invalid_argument("transformer optimizer step");
        const auto value=pool?differentiate_parallel(batch,*pool):differentiate(batch);
        const auto p=beta1_*b1,q=beta2_*b2;
        for(std::size_t i=0;i<weights_.size();++i){
            const auto g=gradient_[i];
            new_first_[i]=b1*first_[i]+a1*g;new_second_[i]=b2*second_[i]+a2*g*g;
            proposal_[i]=update(weights_[i],new_first_[i],new_second_[i],p,q,rate);
        }
        domain(proposal_,100.);domain(new_first_,1e12);domain(new_second_,1e24);
        weights_.swap(proposal_);first_.swap(new_first_);second_.swap(new_second_);
        beta1_=p;beta2_=q;++steps_;return value;
    }
    double train(const std::vector<Example>& batch,double rate){
        return train_with(batch,rate,adam_,.9,.1,.999,.001);
    }
    double train_parallel(const std::vector<Example>& batch,double rate,skell::runtime::WorkerPool& pool){
        return train_with(batch,rate,adam_,.9,.1,.999,.001,&pool);
    }
};
}
