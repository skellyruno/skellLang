#include "../runtime/transformer.h"
#include <chrono>
#include <cstdio>
#include <cstring>
using Model=skell::math::TinyTransformer;
using skell::math::TensorGraph;
static double adam(double w,double m,double v,double p,double q,double lr){
    return w-lr*(m/(1.-p))/(std::sqrt(v/(1.-q))+1e-8);
}
static double maxdiff(const Model::Values& a,const Model::Values& b){
    if(a.size()!=b.size())throw std::logic_error("test size");
    double d=0.;for(std::size_t i=0;i<a.size();++i)d=std::max(d,std::abs(a[i]-b[i]));return d;
}
static bool same(const Model::Values& a,const Model::Values& b){
    return a.size()==b.size()&&std::memcmp(a.data(),b.data(),a.size()*sizeof(double))==0;
}
static bool same(const Model::Checkpoint& a,const Model::Checkpoint& b){
    return a.steps==b.steps&&a.beta1==b.beta1&&a.beta2==b.beta2&&
        same(a.parameters,b.parameters)&&same(a.first,b.first)&&same(a.second,b.second);
}
static void check_parallel(){
    skell::runtime::WorkerPool one(1),three(3),four(4);
    Model serial(10,8,16,4,32,17,adam,true,2);
    Model parallel(10,8,16,4,32,17,adam,true,2);
    Model resumed(10,8,16,4,32,19,adam,true,2);
    std::vector<Model::Example> data={{{1,3,8},{10,10,1}},{{3},{10}},
        {{3,3,9},{3,3,3}},{{4,2},{10,2}},{{7,6,5,8},{7,10,5,10}}};
    // One live target per example makes singleton gradients unnormalized.
    // Compare a whole batch with independent fresh graphs, including the
    // storage accounting after a longer activation suffix is discarded.
    const std::vector<Model::Example> varied={{{7,6,5,8},{10,10,5,10}},data.front(),data[3]};
    Model::Values expected(serial.parameters().size());
    double total=0.;
    for(const auto& ex:varied){
        total+=serial.differentiate({ex});
        for(std::size_t j=0;j<expected.size();++j)expected[j]+=serial.gradient()[j];
    }
    const auto cells=serial.graph_cells(),nodes=serial.graph_nodes();
    for(auto& g:expected)g/=3.;
    if(serial.differentiate(varied)!=total/3.||!same(expected,serial.gradient())||
       serial.graph_cells()!=cells||serial.graph_nodes()!=nodes)
        throw std::logic_error("reused graph differs from independent examples");
    for(unsigned i=0;i<24;++i){
        std::rotate(data.begin(),data.begin()+1,data.end());
        const auto loss=serial.train(data,.003);
        if(loss!=parallel.train_parallel(data,.003,i%2?one:three)||
           !same(serial.gradient(),parallel.gradient())||!same(serial.checkpoint(),parallel.checkpoint()))
            throw std::logic_error("parallel optimizer state differs");
        if(i==11)resumed.restore(parallel.checkpoint());
        if(i>=12&&(loss!=resumed.train_parallel(data,.003,four)||!same(serial.checkpoint(),resumed.checkpoint())))
            throw std::logic_error("parallel checkpoint replay differs");
    }
    const auto stable=parallel.checkpoint();
    const auto gradient=parallel.gradient();
    data.back().target.back()=11;
    bool rejected=false;
    try{parallel.train_parallel(data,.003,three);}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected||!same(stable,parallel.checkpoint())||!same(gradient,parallel.gradient()))
        throw std::logic_error("invalid batch changed parallel state");
    std::puts("PASS: uneven masked data parallelism, exact 24-step replay across 1/3/4 workers");
}
int main(){
    try{
        check_parallel();
        Model scalar(10,3,8,2,16,43,adam),tensor(10,3,8,2,16,43,adam,true);
        const std::vector<Model::Example> sample={{{1,3,8},{10,10,1}},{{2,5,9},{10,10,5}},{{3,3,9},{3,3,3}}};
        const auto scalar_loss=scalar.differentiate(sample),tensor_loss=tensor.differentiate(sample);
        const auto gradient_error=maxdiff(scalar.gradient(),tensor.gradient());
        if(std::abs(scalar_loss-tensor_loss)>1e-12||gradient_error>1e-12)return 1;
        const auto logits_error=maxdiff(scalar.logits({1,3,8},2),tensor.logits({1,3,8},2));
        if(logits_error>1e-12||tensor.logits({1,3,8},0)!=tensor.logits({1,7,9},0))return 2;
        const auto initial=tensor.checkpoint();
        const auto analytic=tensor.gradient();double finite_error=0.;
        for(const auto at:tensor.parameter_groups()){
            auto cp=initial;cp.parameters[at]+=1e-5;tensor.restore(cp);const auto hi=tensor.loss(sample);
            cp.parameters[at]-=2e-5;tensor.restore(cp);const auto lo=tensor.loss(sample);
            finite_error=std::max(finite_error,std::abs((hi-lo)/2e-5-analytic[at]));
        }
        tensor.restore(initial);if(finite_error>3e-7)return 3;
        // Same architecture and training batch; compare trajectories.
        for(unsigned i=0;i<30;++i){scalar.train(sample,.008);tensor.train(sample,.008);}
        if(maxdiff(scalar.parameters(),tensor.parameters())>1e-8)return 4;
        const auto speed=[&](Model& m){
            const auto start=std::chrono::steady_clock::now();
            for(unsigned j=0;j<300;++j)m.differentiate(sample);
            return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        };
        double raw[5]{},fast[5]{};
        for(unsigned i=0;i<5;++i){if(i%2){fast[i]=speed(tensor);raw[i]=speed(scalar);}else{raw[i]=speed(scalar);fast[i]=speed(tensor);}}
        std::sort(raw,raw+5);std::sort(fast,fast+5);
        std::printf("Tensor graph: %zu nodes, %zu payload cells, gradient parity %.3g, independent gradient %.3g, scalar %.6f ms tensor %.6f ms speedup %.3fx\n",
            tensor.graph_nodes(),tensor.graph_cells(),gradient_error,finite_error,raw[2],fast[2],raw[2]/fast[2]);
        // A much wider decoder using the same graph operations, with
        // context and attention dimensions beyond the old scalar cap.
        Model large(10,16,64,8,128,43,adam,true);
        std::vector<Model::Example> train,holdout;
        for(std::size_t a=0;a<8;++a)for(std::size_t b=0;b<8;++b)for(std::size_t q=0;q<2;++q){
            Model::Example ex{{a,b,8+q},{10,10,q?b:a}};
            if((a+b)%4==0)holdout.push_back(ex);else train.push_back(ex);
        }
        const auto evaluate=[&](const std::vector<Model::Example>& data){
            double total=0.;for(const auto& ex:data)total+=large.loss({ex});
            return total/static_cast<double>(data.size());
        };
        const double before=evaluate(train);std::uint64_t seed=17;
        {
            skell::runtime::WorkerPool pool(4);
            const std::vector<Model::Example> batch(train.begin(),train.begin()+8);
            auto baseline=large,alternate=large;
            const bool packed=Model::default_order()==TensorGraph::LinearOrder::packed;
            Model reference(10,16,64,8,128,43,adam,true,1,
                packed?TensorGraph::LinearOrder::dot:TensorGraph::LinearOrder::packed);
            double alternative_samples[11]{};
            double samples[2][11]{};
            for(unsigned i=0;i<11;++i){
                const auto dot_start=std::chrono::steady_clock::now();
                const auto expected=reference.train(batch,.003);
                alternative_samples[i]=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-dot_start).count();
                double losses[2]{};
                for(unsigned j=0;j<2;++j){
                    const auto which=(i+j)%2;
                    const auto start=std::chrono::steady_clock::now();
                    losses[which]=which?alternate.train_parallel(batch,.003,pool):baseline.train(batch,.003);
                    samples[which][i]=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
                }
                if(expected!=losses[0]||!same(reference.checkpoint(),baseline.checkpoint())||losses[0]!=losses[1]||!same(baseline.checkpoint(),alternate.checkpoint()))return 10;
            }
            std::sort(alternative_samples+2,alternative_samples+11);
            std::printf("Alternative %s Adam median %.4f ms, default %s, wide kernel %s\n",packed?"dot":"packed",alternative_samples[6],packed?"packed":"dot",skell::schedule::wide_product()?"enabled":"portable");
            for(auto& times:samples)std::sort(times+2,times+11);
            std::printf("Adam batch 8, 35210 parameters, serial median/max %.4f/%.4f ms, four workers %.4f/%.4f ms\n",
                samples[0][6],samples[0][10],samples[1][6],samples[1][10]);
        }
        const auto begin=std::chrono::steady_clock::now();
        for(unsigned i=0;i<240;++i){
            std::vector<Model::Example> batch;
            for(unsigned j=0;j<8;++j){seed=seed*6364136223846793005ULL+1;batch.push_back(train[static_cast<std::size_t>((seed>>32)%train.size())]);}
            large.train(batch,.003);
        }
        const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
        const auto after=evaluate(train);std::size_t correct=0;
        for(const auto& ex:holdout)if(large.predict(ex.input)==ex.target.back())++correct;
        if(after>=before*.3||correct*4<holdout.size()*3)return 5;
        Model::Tokens full(16,1);full[15]=9;
        const auto context_loss=large.loss({{full,Model::Tokens(16,1)}});
        if(!std::isfinite(context_loss))return 6;
        std::printf("Tensor transformer: %zu parameters, 8 heads, 240 Adam steps, loss %.9f -> %.9f, held-out %zu/%zu, context-16 loss %.9f, %.3f ms\n",
            large.parameters().size(),before,after,correct,holdout.size(),context_loss,elapsed);
        // Alias and repeated reverse pass: a+a must accumulate both edges.
        TensorGraph g;const auto input=g.input({1,2},{1.,2.});
        const auto doubled=g.add(input,input),loss=g.loss(doubled,{0});
        g.backward(loss);const auto grad=g.gradient(input);g.backward(loss);
        if(grad!=g.gradient(input)||std::abs(grad[0]+grad[1])>1e-12)return 7;
        bool rejected=false;try{(void)g.gather(input,{1});}catch(const std::invalid_argument&){rejected=true;}
        if(!rejected)return 8;
        std::puts("PASS: tensor-level reverse differentiation, scalar parity, wider transformer training and graph alias validation");
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 9;}
}
