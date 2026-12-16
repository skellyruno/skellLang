#pragma once
// Bones tensor-level reverse-mode graph. Row-major binary64 matrices.
// Each operation records one differentiable node, not every scalar multiply.
// Bounded eager CPU execution; independent graphs may execute concurrently.
#include "scientific.h"
#include "tensor_schedule.h"
#include <array>
namespace skell::math {
class TensorGraph {
public:
    using Id=std::size_t;
    enum class LinearOrder {dot,packed};
    struct Shape {std::size_t rows,cols;};
private:
    friend class TinyTransformer;
    enum class Op {input,add,multiply,subtract,sum,bias,linear,tanh,rms,gather,attention,loss};
    struct Node {
        Shape shape;
        Op op;
        std::array<Id,3> args{};
        Numbers value,grad,aux;
        std::vector<std::size_t> indices;
        std::size_t heads=0;
        Node(Shape s,Op k,Numbers v):shape(s),op(k),value(std::move(v)){}
    };
    std::vector<Node> nodes_;
    LinearOrder order_;
    std::size_t cells_=0,work_=0;
    bool gradients_dirty_=false;
    // TinyTransformer constructs a prefix of immutable input nodes once per
    // worker per batch. Discard every activation before the next example.
    void rewind_inputs(std::size_t count){
        while(nodes_.size()>count){
            const auto& n=nodes_.back();
            cells_-=2*n.value.size()+n.aux.size();
            nodes_.pop_back();
        }
        work_=0;
        if(gradients_dirty_){
            for(auto& n:nodes_)std::fill(n.grad.begin(),n.grad.end(),0.);
            gradients_dirty_=false;
        }
    }
    static constexpr std::size_t cell_cap=4194304,work_cap=134217728;
    const Node& get(Id id) const{return nodes_.at(id);}
    void charge(std::size_t n){
        if(n>work_cap-work_)throw std::length_error("tensor graph work budget");
        work_+=n;
    }
    static bool same(Shape a,Shape b){return a.rows==b.rows&&a.cols==b.cols;}
    static std::size_t size(Shape s){return matrix_size(s.rows,s.cols);}
    Id append(Node n){
        if(nodes_.size()>=512||n.value.size()!=size(n.shape)||
           2*n.value.size()+n.aux.size()>cell_cap-cells_)throw std::length_error("tensor graph storage budget");
        domain(n.value);domain(n.aux);
        const auto added=2*n.value.size()+n.aux.size();
        n.grad.resize(n.value.size(),0.);nodes_.push_back(std::move(n));cells_+=added;return nodes_.size()-1;
    }
public:
    explicit TensorGraph(LinearOrder order=LinearOrder::dot):order_(order){
        if(order!=LinearOrder::dot&&order!=LinearOrder::packed)throw std::invalid_argument("tensor linear order");
        nodes_.reserve(48);
    }
    std::size_t node_count() const noexcept{return nodes_.size();}
    std::size_t reserved_cells() const noexcept{return cells_;}
    const Numbers& value(Id id) const{return get(id).value;}
    const Numbers& gradient(Id id) const{return get(id).grad;}
    Shape shape(Id id) const{return get(id).shape;}
    Id input(Shape s,Numbers v){return append(Node(s,Op::input,std::move(v)));}
    Id add(Id a,Id b){
        const auto& x=get(a);const auto& y=get(b);
        if(!same(x.shape,y.shape))throw std::invalid_argument("tensor add shape");
        charge(x.value.size());Numbers out(x.value.size());
        for(std::size_t i=0;i<out.size();++i)out[i]=x.value[i]+y.value[i];
        Node n(x.shape,Op::add,std::move(out));n.args={a,b,0};return append(std::move(n));
    }
    Id multiply(Id a,Id b){
        const auto& x=get(a);const auto& y=get(b);
        if(!same(x.shape,y.shape))throw std::invalid_argument("tensor multiply shape");
        charge(x.value.size());Numbers out(x.value.size());
        std::size_t i=0;
#if defined(_M_X64) || defined(__x86_64__)
        for(;i+2<=out.size();i+=2)
            _mm_storeu_pd(out.data()+i,_mm_mul_pd(_mm_loadu_pd(x.value.data()+i),_mm_loadu_pd(y.value.data()+i)));
#endif
        for(;i<out.size();++i)out[i]=x.value[i]*y.value[i];
        Node n(x.shape,Op::multiply,std::move(out));n.args={a,b,0};return append(std::move(n));
    }
    Id subtract(Id a,Id b){
        const auto& x=get(a);const auto& y=get(b);
        if(!same(x.shape,y.shape))throw std::invalid_argument("tensor subtract shape");
        charge(x.value.size());Numbers out(x.value.size());
        for(std::size_t i=0;i<out.size();++i)out[i]=x.value[i]-y.value[i];
        Node n(x.shape,Op::subtract,std::move(out));n.args={a,b,0};return append(std::move(n));
    }
    Id sum(Id a){
        const auto& x=get(a);charge(x.value.size());
        double total=0.;
        for(double value:x.value)total+=value;
        Node n({1,1},Op::sum,Numbers{total});n.args[0]=a;return append(std::move(n));
    }
    Id bias(Id a,Id b){
        const auto& x=get(a);const auto& y=get(b);
        if(y.shape.rows!=1||y.shape.cols!=x.shape.cols)throw std::invalid_argument("tensor bias shape");
        charge(x.value.size());Numbers out(x.value.size());
        for(std::size_t i=0;i<out.size();++i)out[i]=x.value[i]+y.value[i%x.shape.cols];
        Node n(x.shape,Op::bias,std::move(out));n.args={a,b,0};return append(std::move(n));
    }
    // W is [output,input], matching the existing scalar transformer layout.
    Id linear(Id a,Id b){
        const auto& x=get(a);const auto& y=get(b);
        if(x.shape.cols!=y.shape.cols)throw std::invalid_argument("tensor linear shape");
        const Shape sh{x.shape.rows,y.shape.rows};const auto count=size(sh);
        if(count>work_cap/x.shape.cols)throw std::length_error("tensor linear budget");
        charge(count*x.shape.cols);Numbers out(count,0.);
        if(order_==LinearOrder::dot){
            for(std::size_t i=0;i<sh.rows;++i)for(std::size_t j=0;j<sh.cols;++j)
                for(std::size_t k=0;k<x.shape.cols;++k)out[i*sh.cols+j]+=x.value[i*x.shape.cols+k]*y.value[j*x.shape.cols+k];
        }else{
            // Packing enables independent output SIMD lanes without
            // reassociating the increasing-k accumulation of any output.
            Numbers packed(y.value.size());
            for(std::size_t j=0;j<sh.cols;++j)for(std::size_t k=0;k<x.shape.cols;++k)
                packed[k*sh.cols+j]=y.value[j*x.shape.cols+k];
            static const auto wide=skell::schedule::wide_product();
            if(wide&&sh.cols>=16)
                wide(x.value.data(),packed.data(),out.data(),{sh.rows,x.shape.cols,sh.cols});
            else matrix_rows(x.value.data(),packed.data(),out.data(),0,sh.rows,x.shape.cols,sh.cols);
        }
        Node n(sh,Op::linear,std::move(out));n.args={a,b,0};return append(std::move(n));
    }
    Id tanh(Id a){
        const auto& x=get(a);charge(x.value.size());Numbers out(x.value.size());
        for(std::size_t i=0;i<out.size();++i)out[i]=std::tanh(x.value[i]);
        Node n(x.shape,Op::tanh,std::move(out));n.args[0]=a;return append(std::move(n));
    }
    Id rms(Id a,Id b){
        const auto& x=get(a);const auto& y=get(b);
        if(y.shape.rows!=1||y.shape.cols!=x.shape.cols)throw std::invalid_argument("tensor RMS shape");
        charge(3*x.value.size());Numbers out(x.value.size()),inv(x.shape.rows);
        const auto width=x.shape.cols;const double reciprocal=1./static_cast<double>(width);
        for(std::size_t t=0;t<x.shape.rows;++t){
            double sum=0.;for(std::size_t j=0;j<width;++j){const auto z=x.value[t*width+j];sum+=z*z;}
            inv[t]=1./std::sqrt(sum*reciprocal+1e-5);
            for(std::size_t j=0;j<width;++j)out[t*width+j]=(x.value[t*width+j]*inv[t])*y.value[j];
        }
        Node n(x.shape,Op::rms,std::move(out));n.args={a,b,0};n.aux=std::move(inv);return append(std::move(n));
    }
    Id gather(Id a,const std::vector<std::size_t>& rows){
        const auto& x=get(a);const Shape sh{rows.size(),x.shape.cols};const auto count=size(sh);
        for(auto i:rows)if(i>=x.shape.rows)throw std::invalid_argument("tensor gather index");
        charge(count);Numbers out(count);
        for(std::size_t i=0;i<rows.size();++i)
            std::copy_n(x.value.data()+rows[i]*sh.cols,sh.cols,out.data()+i*sh.cols);
        Node n(sh,Op::gather,std::move(out));n.args[0]=a;n.indices=rows;return append(std::move(n));
    }
    // Causal multihead attention. Store probabilities once for the analytic
    // reverse pass. No gradient tape per dot product or per scalar multiply.
    Id attention(Id q,Id k,Id v,std::size_t heads){
        const auto& a=get(q);const auto& b=get(k);const auto& c=get(v);
        if(!same(a.shape,b.shape)||!same(a.shape,c.shape)||!heads||a.shape.cols%heads||a.shape.rows>128)
            throw std::invalid_argument("tensor attention shape");
        const auto length=a.shape.rows,width=a.shape.cols,depth=width/heads;
        if(heads*length*length>max_elements)throw std::length_error("attention probability budget");
        charge(4*length*length*width);
        Numbers out(a.value.size(),0.),p(heads*length*length,0.);
        const double scale=1./std::sqrt(static_cast<double>(depth));
        for(std::size_t h=0;h<heads;++h)for(std::size_t t=0;t<length;++t){
            auto* row=p.data()+(h*length+t)*length;
            const auto offset=h*depth;double maximum=-std::numeric_limits<double>::infinity();
            for(std::size_t u=0;u<=t;++u){
                double score=0.;
                for(std::size_t j=0;j<depth;++j)score+=a.value[t*width+offset+j]*b.value[u*width+offset+j];
                row[u]=score*scale;maximum=std::max(maximum,row[u]);
            }
            double total=0.;for(std::size_t u=0;u<=t;++u){row[u]=std::exp(row[u]-maximum);total+=row[u];}
            for(std::size_t u=0;u<=t;++u)row[u]/=total;
            for(std::size_t j=0;j<depth;++j)for(std::size_t u=0;u<=t;++u)
                out[t*width+offset+j]+=row[u]*c.value[u*width+offset+j];
        }
        Node n(a.shape,Op::attention,std::move(out));n.args={q,k,v};n.heads=heads;n.aux=std::move(p);return append(std::move(n));
    }
    // Mask token==cols, sum of stable categorical cross-entropies.
    Id loss(Id a,const std::vector<std::size_t>& labels){
        const auto& x=get(a);const auto length=x.shape.rows,vocab=x.shape.cols;
        if(labels.size()!=length)throw std::invalid_argument("tensor loss shape");
        for(auto label:labels)if(label>vocab)throw std::invalid_argument("tensor loss label");
        charge(3*x.value.size());Numbers p(x.value.size(),0.);double total=0.;
        for(std::size_t t=0;t<length;++t){
            if(labels[t]==vocab)continue;
            const auto* row=x.value.data()+t*vocab;
            const double maximum=*std::max_element(row,row+vocab);
            double sum=0.;for(std::size_t j=0;j<vocab;++j){p[t*vocab+j]=std::exp(row[j]-maximum);sum+=p[t*vocab+j];}
            total+=maximum-row[labels[t]]+std::log(sum);
            for(std::size_t j=0;j<vocab;++j)p[t*vocab+j]=p[t*vocab+j]/sum-(j==labels[t]?1.:0.);
        }
        Node n({1,1},Op::loss,{total});n.args[0]=a;n.aux=std::move(p);return append(std::move(n));
    }
    void backward(Id root){
        if(size(get(root).shape)!=1)throw std::invalid_argument("tensor backward scalar root");
        // Only ancestors are visited; repeated backward starts at zero.
        std::vector<bool> live(nodes_.size(),false);live[root]=true;
        for(std::size_t i=nodes_.size();i-- >0;)if(live[i]){
            const auto& n=nodes_[i];
            if(n.op!=Op::input)live[n.args[0]]=true;
            if(n.op==Op::add||n.op==Op::multiply||n.op==Op::subtract||n.op==Op::bias||n.op==Op::linear||n.op==Op::rms||n.op==Op::attention)live[n.args[1]]=true;
            if(n.op==Op::attention)live[n.args[2]]=true;
        }
        if(gradients_dirty_)for(auto& n:nodes_)std::fill(n.grad.begin(),n.grad.end(),0.);
        gradients_dirty_=true;
        nodes_[root].grad[0]=1.;
        for(std::size_t i=nodes_.size();i-- >0;){
            if(!live[i])continue;
            const auto& n=nodes_[i];
            if(n.op==Op::input)continue;
            auto& a=nodes_[n.args[0]];auto& b=nodes_[n.args[1]];
            const auto rows=n.shape.rows,cols=n.shape.cols;
            switch(n.op){
            case Op::input:break;
            case Op::add:
                for(std::size_t j=0;j<n.grad.size();++j){a.grad[j]+=n.grad[j];b.grad[j]+=n.grad[j];}break;
            case Op::multiply:
                for(std::size_t j=0;j<n.grad.size();++j){
                    a.grad[j]+=n.grad[j]*b.value[j];
                    b.grad[j]+=n.grad[j]*a.value[j];
                }break;
            case Op::subtract:
                for(std::size_t j=0;j<n.grad.size();++j){a.grad[j]+=n.grad[j];b.grad[j]-=n.grad[j];}break;
            case Op::sum:
                for(auto& g:a.grad)g+=n.grad[0];
                break;
            case Op::bias:
                for(std::size_t j=0;j<n.grad.size();++j){a.grad[j]+=n.grad[j];b.grad[j%cols]+=n.grad[j];}break;
            case Op::linear:
                for(std::size_t t=0;t<rows;++t)for(std::size_t j=0;j<cols;++j){
                    const auto g=n.grad[t*cols+j];
                    std::size_t k=0;
#if defined(_M_X64) || defined(__x86_64__)
                    // Shared operands must retain the two sequential updates.
                    if(order_==LinearOrder::packed && &a!=&b){
                        const auto scale=_mm_set1_pd(g);
                        for(;k+2<=a.shape.cols;k+=2){
                            const auto x=t*a.shape.cols+k,y=j*a.shape.cols+k;
                            const auto dx=_mm_mul_pd(scale,_mm_loadu_pd(b.value.data()+y));
                            const auto dy=_mm_mul_pd(scale,_mm_loadu_pd(a.value.data()+x));
                            _mm_storeu_pd(a.grad.data()+x,_mm_add_pd(_mm_loadu_pd(a.grad.data()+x),dx));
                            _mm_storeu_pd(b.grad.data()+y,_mm_add_pd(_mm_loadu_pd(b.grad.data()+y),dy));
                        }
                    }
#endif
                    for(;k<a.shape.cols;++k){
                        a.grad[t*a.shape.cols+k]+=g*b.value[j*a.shape.cols+k];
                        b.grad[j*a.shape.cols+k]+=g*a.value[t*a.shape.cols+k];
                    }
                }break;
            case Op::tanh:
                for(std::size_t j=0;j<n.grad.size();++j)a.grad[j]+=n.grad[j]*(1.-n.value[j]*n.value[j]);
                break;
            case Op::rms:
                for(std::size_t t=0;t<rows;++t){
                    const auto inv=n.aux[t];double dot_value=0.;
                    for(std::size_t j=0;j<cols;++j){
                        const auto at=t*cols+j;
                        dot_value+=n.grad[at]*b.value[j]*a.value[at];
                        b.grad[j]+=n.grad[at]*(a.value[at]*inv);
                    }
                    const auto correction=dot_value*inv*inv*inv/static_cast<double>(cols);
                    for(std::size_t j=0;j<cols;++j){const auto at=t*cols+j;a.grad[at]+=n.grad[at]*b.value[j]*inv-a.value[at]*correction;}
                }break;
            case Op::gather:
                for(std::size_t t=0;t<rows;++t)for(std::size_t j=0;j<cols;++j)a.grad[n.indices[t]*cols+j]+=n.grad[t*cols+j];
                break;
            case Op::attention:{
                auto& c=nodes_[n.args[2]];
                const auto depth=cols/n.heads;const double scale=1./std::sqrt(static_cast<double>(depth));
                Numbers dprob(rows);
                for(std::size_t h=0;h<n.heads;++h)for(std::size_t t=0;t<rows;++t){
                    const auto* p=n.aux.data()+(h*rows+t)*rows;const auto offset=h*depth;
                    double weighted=0.;
                    for(std::size_t u=0;u<=t;++u){
                        double g=0.;
                        for(std::size_t j=0;j<depth;++j){
                            const auto qi=t*cols+offset+j,vi=u*cols+offset+j;
                            g+=n.grad[qi]*c.value[vi];c.grad[vi]+=p[u]*n.grad[qi];
                        }
                        dprob[u]=g;weighted+=p[u]*g;
                    }
                    for(std::size_t u=0;u<=t;++u){
                        const auto g=p[u]*(dprob[u]-weighted)*scale;
                        for(std::size_t j=0;j<depth;++j){
                            const auto qi=t*cols+offset+j,ki=u*cols+offset+j;
                            a.grad[qi]+=g*b.value[ki];b.grad[ki]+=g*a.value[qi];
                        }
                    }
                }
                break;}
            case Op::loss:
                for(std::size_t j=0;j<a.grad.size();++j)a.grad[j]+=n.grad[0]*n.aux[j];
                break;
            }
        }
        for(const auto& n:nodes_)if(live[&n-nodes_.data()])domain(n.grad);
    }
};
}
