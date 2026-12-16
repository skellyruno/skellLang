#include "../runtime/transformer.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <locale>
using Model=skell::math::TinyTransformer;
#ifdef SKELL_COMPILED_ADAM
extern "C" double sk_adamweight(double,double,double,double,double,double);
#endif
int main(int argc,char** argv){
    try{
        if(argc>2)return 1;
        Model model(10,3,8,2,16,43
#ifdef SKELL_COMPILED_ADAM
            ,sk_adamweight
#endif
        );
        const std::vector<Model::Example> gradient_case={{{1,3,8},{10,10,1}},{{2,5,9},{10,10,5}}};
        model.differentiate(gradient_case);
        const auto analytic=model.gradient();const auto initial=model.checkpoint();
        double error=0.;
        for(const auto at:model.parameter_groups())for(std::size_t j=0;j<3;++j){
            const auto index=at+j;
            auto cp=initial;cp.parameters[index]+=1e-5;model.restore(cp);const auto hi=model.loss(gradient_case);
            cp.parameters[index]-=2e-5;model.restore(cp);const auto lo=model.loss(gradient_case);
            error=std::max(error,std::abs((hi-lo)/2e-5-analytic[index]));
        }
        model.restore(initial);
        if(error>3e-7)return 2;
        if(model.logits({1,3,8},0)!=model.logits({1,7,9},0)||
           model.logits({1,3,8},1)!=model.logits({1,3,9},1))return 3;
        std::vector<Model::Example> training,holdout;
        for(std::size_t a=0;a<8;++a)for(std::size_t b=0;b<8;++b)for(std::size_t q=0;q<2;++q){
            Model::Example ex{{a,b,8+q},{10,10,q?b:a}};
            if((a+b)%4==0)holdout.push_back(ex);else training.push_back(ex);
        }
        // loss() supports bounded batches; evaluate these disjoint groups
        // with the same one-target weighting used during training.
        const auto evaluate=[&](const std::vector<Model::Example>& data){
            double total=0.;for(const auto& ex:data)total+=model.loss({ex});
            return total/static_cast<double>(data.size());
        };
        const auto before=evaluate(training);std::uint64_t seed=17;
        const auto begin=std::chrono::steady_clock::now();
        for(std::size_t step=0;step<900;++step){
            std::vector<Model::Example> batch;
            for(std::size_t i=0;i<8;++i){
                seed=seed*6364136223846793005ULL+1;
                batch.push_back(training[static_cast<std::size_t>((seed>>32)%training.size())]);
            }
            model.train(batch,.008);
        }
        const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
        const auto after=evaluate(training),heldout=evaluate(holdout);
        std::size_t correct=0;
        for(const auto& ex:holdout)if(model.predict(ex.input)==ex.target.back())++correct;
        const auto cp=model.checkpoint();
        std::printf("Transformer: %zu parameters, 2 heads, %llu Adam steps, train loss %.9f -> %.9f, held-out loss %.9f, retrieval %zu/%zu, gradient max error %.3g, %.3f ms\n",
            cp.parameters.size(),static_cast<unsigned long long>(cp.steps),before,after,heldout,correct,holdout.size(),error,elapsed);
        if(after>before*.25||correct*4<holdout.size()*3)return 4;
        Model resumed(10,3,8,2,16,55
#ifdef SKELL_COMPILED_ADAM
            ,sk_adamweight
#endif
        );
        resumed.restore(cp);model.train(gradient_case,.008);resumed.train(gradient_case,.008);
        if(model.parameters()!=resumed.parameters()||model.steps()!=resumed.steps())return 5;
        const auto saved=model.checkpoint();
        bool rejected=false;try{model.train({{{1,3,8},{10,10,99}}},.01);}catch(const std::invalid_argument&){rejected=true;}
        if(!rejected||model.parameters()!=saved.parameters||model.steps()!=saved.steps)return 6;
        if(argc==2){
            // CI passes a fresh path, not a user checkpoint. Never replace
            // an existing model.
            std::FILE* f=nullptr;
#ifdef _MSC_VER
            if(fopen_s(&f,argv[1],"wbx")!=0)f=nullptr;
#else
            f=std::fopen(argv[1],"wbx");
#endif
            if(!f)return 7;
            bool ok=std::fprintf(f,"skell-transformer-v1 10 3 8 2 16\n%llu %.17g %.17g\n",
                static_cast<unsigned long long>(cp.steps),cp.beta1,cp.beta2)>0;
            for(const auto* array:{&cp.parameters,&cp.first,&cp.second})for(double v:*array)if(std::fprintf(f,"%.17g\n",v)<0)ok=false;
            if(std::fclose(f)!=0||!ok)return 7;
        }
#ifdef SKELL_COMPILED_ADAM
        std::puts("PASS: trained causal transformer with SkellLang-compiled Adam weight kernel");
#else
        std::puts("PASS: trained causal transformer, attention gradients, causal masking, held-out retrieval and resumable state");
#endif
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 8;}
}
