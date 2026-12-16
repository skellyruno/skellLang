#pragma once
// Bounded native supervised neural-network training. Dense tanh hidden
// layers, stable categorical cross entropy, analytic backpropagation,
// full-batch/mini-batch Adam. No external dependency or hidden allocation
// per example. CPU binary64 baseline, not a general autograd framework.
#include "scientific.h"
namespace skell::math {
class DenseNetwork {
    struct Layer {std::size_t in,out,weights,bias,activation;};
    std::vector<std::size_t> dims_;
    std::vector<Layer> layers_;
    Numbers weights_,first_,second_,gradient_,activations_,delta_,next_delta_;
    Numbers proposal_,new_first_,new_second_;
    double beta1_power_=1.,beta2_power_=1.;
    std::uint64_t steps_=0;
    static constexpr std::size_t parameter_cap=1048576;
    static void bounded(const Numbers& v,double bound){
        for(double x:v)if(!std::isfinite(x)||std::abs(x)>bound)throw std::domain_error("network numeric domain");
    }
    void validate_batch(const Numbers& input,const std::vector<std::size_t>& labels) const{
        if(labels.empty()||labels.size()>1024||input.size()!=labels.size()*dims_.front()||
           weights_.size()>16777216/labels.size())throw std::invalid_argument("network batch budget");
        bounded(input,100.);
        for(auto label:labels)if(label>=dims_.back())throw std::invalid_argument("network label");
    }
    void forward(const double* input){
        std::copy(input,input+dims_.front(),activations_.begin());
        std::size_t previous=0;
        for(std::size_t k=0;k<layers_.size();++k){
            const auto& l=layers_[k];
            for(std::size_t j=0;j<l.out;++j){
                double z=weights_[l.bias+j];
                for(std::size_t i=0;i<l.in;++i)z+=weights_[l.weights+j*l.in+i]*activations_[previous+i];
                activations_[l.activation+j]=k+1==layers_.size()?finite(z):std::tanh(z);
            }
            previous=l.activation;
        }
    }
    double objective(const Numbers& input,const std::vector<std::size_t>& labels,bool backprop){
        validate_batch(input,labels);
        if(backprop)std::fill(gradient_.begin(),gradient_.end(),0.);
        double total=0.;
        const auto& out=layers_.back();
        for(std::size_t sample=0;sample<labels.size();++sample){
            forward(input.data()+sample*dims_.front());
            const auto* logits=activations_.data()+out.activation;
            const double max_logit=*std::max_element(logits,logits+out.out);
            double normalizer=0.;
            for(std::size_t j=0;j<out.out;++j){delta_[j]=std::exp(logits[j]-max_logit);normalizer+=delta_[j];}
            total+=max_logit-logits[labels[sample]]+std::log(normalizer);
            if(!backprop)continue;
            for(std::size_t j=0;j<out.out;++j)delta_[j]=delta_[j]/normalizer-(j==labels[sample]?1.:0.);
            for(std::size_t k=layers_.size();k-- >0;){
                const auto& l=layers_[k];
                const std::size_t previous=k?layers_[k-1].activation:0;
                std::fill(next_delta_.begin(),next_delta_.begin()+static_cast<std::ptrdiff_t>(l.in),0.);
                for(std::size_t j=0;j<l.out;++j){
                    const double g=delta_[j];
                    gradient_[l.bias+j]+=g;
                    for(std::size_t i=0;i<l.in;++i){
                        const auto p=l.weights+j*l.in+i;
                        gradient_[p]+=g*activations_[previous+i];
                        if(k)next_delta_[i]+=g*weights_[p];
                    }
                }
                if(k)for(std::size_t i=0;i<l.in;++i){
                    const double a=activations_[previous+i];
                    delta_[i]=next_delta_[i]*(1.-a*a);
                }
            }
        }
        if(backprop){
            const double inv=1./static_cast<double>(labels.size());
            for(double& g:gradient_)g=finite(g*inv);
        }
        return finite(total/static_cast<double>(labels.size()));
    }
public:
    explicit DenseNetwork(std::vector<std::size_t> dims,std::uint64_t seed=1):dims_(std::move(dims)){
        if(dims_.size()<2||dims_.size()>16||!seed)throw std::invalid_argument("network topology");
        for(auto n:dims_)if(!n||n>1024)throw std::length_error("network dimension");
        if(dims_.back()<2)throw std::invalid_argument("classification needs two outputs");
        std::size_t count=0,activation=dims_[0];
        for(std::size_t k=1;k<dims_.size();++k){
            const auto in=dims_[k-1],out=dims_[k];
            const auto added=in*out+out;
            if(added>parameter_cap-count)throw std::length_error("network parameter budget");
            layers_.push_back({in,out,count,count+in*out,activation});
            count+=added;activation+=out;
        }
        weights_.resize(count);first_.resize(count);second_.resize(count);gradient_.resize(count);
        proposal_.resize(count);new_first_.resize(count);new_second_.resize(count);
        activations_.resize(activation);
        const auto max_width=*std::max_element(dims_.begin(),dims_.end());
        delta_.resize(max_width);next_delta_.resize(max_width);
        for(const auto& l:layers_){
            const double limit=std::sqrt(6./static_cast<double>(l.in+l.out));
            for(std::size_t i=0;i<l.in*l.out;++i){
                seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;
                const double uniform=static_cast<double>(seed>>11)*0x1p-53;
                weights_[l.weights+i]=(2.*uniform-1.)*limit;
            }
        }
    }
    const Numbers& parameters() const noexcept{return weights_;}
    const Numbers& gradient() const noexcept{return gradient_;}
    std::uint64_t steps() const noexcept{return steps_;}
    void set_parameters(const Numbers& values){
        if(values.size()!=weights_.size())throw std::invalid_argument("network parameter shape");
        bounded(values,1000000.);weights_=values;
        std::fill(first_.begin(),first_.end(),0.);std::fill(second_.begin(),second_.end(),0.);
        beta1_power_=beta2_power_=1.;steps_=0;
    }
    double loss(const Numbers& input,const std::vector<std::size_t>& labels){return objective(input,labels,false);}
    double differentiate(const Numbers& input,const std::vector<std::size_t>& labels){return objective(input,labels,true);}
    std::size_t predict(const Numbers& input){
        if(input.size()!=dims_.front())throw std::invalid_argument("network input shape");
        bounded(input,100.);forward(input.data());
        const auto& l=layers_.back();const auto* begin=activations_.data()+l.activation;
        return static_cast<std::size_t>(std::max_element(begin,begin+l.out)-begin);
    }
    // Compute the entire proposed update before publishing any parameter
    // or optimizer state. Invalid batches leave trained weights unchanged.
    template<class Update>
    double train_with(const Numbers& input,const std::vector<std::size_t>& labels,double rate,Update update,
                      double b1,double a1,double b2,double a2){
        if(!std::isfinite(rate)||rate<=0.||rate>1.||steps_>=10000000||
           !(b1>=0.&&b1<1.&&a1>0.&&a1<=1.&&b2>=0.&&b2<1.&&a2>0.&&a2<=1.)||
           std::abs(b1+a1-1.)>1e-12||std::abs(b2+a2-1.)>1e-12)
            throw std::invalid_argument("network optimizer budget");
        const auto value=differentiate(input,labels);
        const double p1=beta1_power_*b1,p2=beta2_power_*b2;
        for(std::size_t i=0;i<weights_.size();++i){
            const double g=gradient_[i];
            new_first_[i]=finite(b1*first_[i]+a1*g);
            new_second_[i]=finite(b2*second_[i]+a2*g*g);
            proposal_[i]=finite(update(weights_[i],new_first_[i],new_second_[i],p1,p2,rate));
        }
        bounded(proposal_,1000000.);
        weights_.swap(proposal_);first_.swap(new_first_);second_.swap(new_second_);
        beta1_power_=p1;beta2_power_=p2;++steps_;return value;
    }
    double train(const Numbers& input,const std::vector<std::size_t>& labels,double rate){
        return train_with(input,labels,rate,[](double w,double m,double v,double p,double q,double lr){
            const double delta=(m/(1.-p))/(std::sqrt(v/(1.-q))+1e-8);
            return w-lr*delta;
        },.9,.1,.999,.001);
    }
};
}
