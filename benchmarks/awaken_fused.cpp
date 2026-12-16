#include "../native/runtime/transformer.h"
#include "../native/compiler/awaken_training.h"
#include <chrono>
#include <cstdio>

int main(){
    using Model=skell::math::TinyTransformer;
    using Clock=std::chrono::steady_clock;
    std::puts("width,trial,fused,rounds,mean_loss,correct,graph_cells,elapsed_ms");
    for(unsigned width:{8u,16u}){
        Model model(10,3,width,2,width*2,371,skell::awaken::adam,true);
        std::vector<Model::Example> batch;
        for(unsigned i=0;i<32;++i)batch.push_back({{i/8,i%8,8+i%2},{10,10,i%2?i%8:i/8}});
        auto invalid=batch;
        invalid[0].target[1]=0;
        try{model.score_last(invalid);return 2;}catch(const std::invalid_argument&){}
        for(unsigned trial=0;trial<8;++trial){
            if(trial==4)model.train(batch,.006);
            std::pair<double,std::size_t> baseline{};
            for(unsigned order=0;order<2;++order){
                const bool fused=((trial+order)%2)==1;
                const auto start=Clock::now();
                std::pair<double,std::size_t> result{};
                for(unsigned round=0;round<32;++round){
                    if(fused)result=model.score_last(batch);
                    else{
                        result={};
                        for(const auto& ex:batch){
                            result.second+=model.predict(ex.input)==ex.target.back();
                            result.first+=model.loss({ex});
                        }
                        result.first/=batch.size();
                    }
                }
                const double ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
                if(!order)baseline=result;
                else if(baseline!=result)return 1;
                std::printf("%u,%u,%d,32,%.17g,%zu,%zu,%.6f\n",width,trial,int(fused),
                            result.first,result.second,model.graph_cells(),ms);
            }
        }
    }
}
