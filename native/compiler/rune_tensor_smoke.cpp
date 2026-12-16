#include "rune_tensor.h"
#include "polynomial_synthesis.h"
#include <cstdio>
#include <chrono>
#ifdef SKELL_NATIVE_POLY
extern "C" double sk_poly(double,double);
extern "C" double sk_dx(double,double);
extern "C" double sk_dy(double,double);
#endif
using Graph=skell::math::TensorGraph;
using skell::TensorRecipe;
int main(int argc,char** argv){
    try{
        const auto module=skell::parse_module(polynomial_synthesis::run(false));
        const TensorRecipe poly(module.functions.at(module.find("poly")));
        const TensorRecipe dx(module.functions.at(module.find("dx")));
        const TensorRecipe dy(module.functions.at(module.find("dy")));
        if(argc==2){
            const std::string name=argv[1];
            if(name!="poly"&&name!="dx"&&name!="dy")return 8;
            const auto shader=(name=="poly"?poly:name=="dx"?dx:dy).packed_shader();
            return shader.empty()||std::fputs(shader.c_str(),stdout)<0?9:0;
        }
        std::size_t count=0;
        for(const auto side:{1u,3u,16u,65u,127u}){
            const auto cells=side*side;
            skell::math::Numbers x(cells),y(cells);
            for(unsigned i=0;i<cells;++i){
                x[i]=(static_cast<int>(i%127)-63)/8.;
                y[i]=(static_cast<int>(i/127)-63)/8.;
            }
            Graph g;
            const auto a=g.input({side,side},x),b=g.input({side,side},y);
            const auto z=poly.apply(g,{a,b});
            const auto u=dx.apply(g,{a,b}),v=dy.apply(g,{a,b});
            const auto root=g.sum(z);
            g.backward(root);
            for(unsigned i=0;i<cells;++i){
                const double p=x[i]*x[i]+x[i]*y[i]+y[i]*y[i];
                const double q=2*x[i]+y[i],r=x[i]+2*y[i];
                if(g.value(z)[i]!=p||g.value(u)[i]!=q||g.value(v)[i]!=r||
                   g.gradient(a)[i]!=q||g.gradient(b)[i]!=r)return 1;
#ifdef SKELL_NATIVE_POLY
                if(sk_poly(x[i],y[i])!=p||sk_dx(x[i],y[i])!=q||sk_dy(x[i],y[i])!=r)return 2;
#endif
                ++count;
            }
        }
        const auto parse=[](const std::string& expr){
            const auto m=skell::parse_module("skelly rune 2\nskell recipe f with x as number, y as number yields number\nskell return "+expr+"\nskell end\nreveal f\nawaken\n");
            return TensorRecipe(m.functions.at(0));
        };
        const auto shared=parse("(x-y)*(x-y)");
        if(shared.instructions()!=2||!shared.packed_shader().empty()||
           !parse("x*x*x").packed_shader().empty()||!parse("x+0.5").packed_shader().empty())return 3;
        Graph graph;
        const auto a=graph.input({1,2},{3.,4.}),b=graph.input({1,2},{2.,7.});
        graph.backward(graph.sum(shared.apply(graph,{a,b})));
        if(graph.gradient(a)!=skell::math::Numbers{2.,-6.}||graph.gradient(b)!=skell::math::Numbers{-2.,6.})return 4;
        try{(void)parse("x/y");return 5;}catch(const std::invalid_argument&){}
        const auto c=graph.input({2,1},{1.,2.});
        try{(void)shared.apply(graph,{a,c});return 6;}catch(const std::invalid_argument&){}
        // Independent fused lowering uses the parsed, synthesized recipe,
        // not a hard-coded polynomial or altered numerical precision.
        const auto fused=poly.fused();
        std::size_t checked=0;
        // Keep both axes inside matrix_size's existing 1024 limit.
        const std::array<Graph::Shape,5> shapes{{{1,1},{1,3},{1,65},{5,205},{99,331}}};
        for(const auto shape:shapes){
            const auto cells=shape.rows*shape.cols;
            std::vector<skell::math::Numbers> inputs(2,skell::math::Numbers(cells));
            unsigned seed=43;
            for(auto& input:inputs)for(auto& x:input){
                seed=seed*1664525u+1013904223u;
                x=static_cast<double>(static_cast<int>((seed>>24)%127)-63)/67.;
            }
            const auto evaluate_graph=[&](){
                Graph eager;
                const auto x=eager.input(shape,inputs[0]),y=eager.input(shape,inputs[1]);
                const auto result=poly.apply(eager,{x,y});
                eager.backward(eager.sum(result));
                return skell::math::ElementwiseProgram::Result{eager.value(result),{eager.gradient(x),eager.gradient(y)}};
            };
            const auto expected=evaluate_graph(),actual=fused.evaluate(inputs,true);
            const auto vectorized=fused.evaluate_simd(inputs,true);
            if(vectorized.values!=expected.values||vectorized.gradients!=expected.gradients)return 16;
            if(actual.values!=expected.values||actual.gradients!=expected.gradients||
               fused.evaluate(inputs).values!=expected.values)return 10;
            checked+=cells;
            if(cells==32769){
                const auto measure=[&](bool fast){
                    const auto begin=std::chrono::steady_clock::now();
                    double checksum=0.;
                    for(unsigned repeat=0;repeat<12;++repeat){
                        const auto r=fast?fused.evaluate(inputs,true):evaluate_graph();
                        checksum+=r.values[repeat]+r.gradients[0][repeat];
                    }
                    return std::pair<double,double>{std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count(),checksum};
                };
                std::array<double,5> eager{},compact{};
                for(std::size_t trial=0;trial<eager.size();++trial){
                    const auto first=measure(trial%2!=0),second=measure(trial%2==0);
                    if(first.second!=second.second)return 11;
                    eager[trial]=trial%2?second.first:first.first;
                    compact[trial]=trial%2?first.first:second.first;
                }
                std::sort(eager.begin(),eager.end());std::sort(compact.begin(),compact.end());
                std::printf("Fused recipe forward+reverse: eager %.6f ms fused %.6f ms, 12 calls, 5 paired trials, %zu scalar scratch bytes\n",
                    eager[2],compact[2],fused.scratch_bytes());
                const auto vector_measure=[&](){
                    const auto begin=std::chrono::steady_clock::now();
                    double checksum=0.;
                    for(unsigned repeat=0;repeat<12;++repeat){
                        const auto r=fused.evaluate_simd(inputs,true);
                        checksum+=r.values[repeat]+r.gradients[0][repeat];
                    }
                    return std::pair<double,double>{std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count(),checksum};
                };
                std::array<double,5> scalar_reference{},vectorized_time{};
                for(std::size_t trial=0;trial<scalar_reference.size();++trial){
                    const auto first=trial%2?vector_measure():measure(false);
                    const auto second=trial%2?measure(false):vector_measure();
                    if(first.second!=second.second)return 17;
                    scalar_reference[trial]=trial%2?second.first:first.first;
                    vectorized_time[trial]=trial%2?first.first:second.first;
                }
                std::sort(scalar_reference.begin(),scalar_reference.end());std::sort(vectorized_time.begin(),vectorized_time.end());
                std::printf("Fused SIMD versus eager: %.6f ms vs %.6f ms, 12 calls, 5 paired trials\n",vectorized_time[2],scalar_reference[2]);
            }
        }
        const auto alias=shared.fused().evaluate({{3.,4.},{2.,7.}},true);
        if(alias.gradients[0]!=skell::math::Numbers{2.,-6.}||alias.gradients[1]!=skell::math::Numbers{-2.,6.})return 12;
        const auto identity=parse("x").fused().evaluate({{1.,-2.},{3.,4.}},true);
        if(identity.values!=skell::math::Numbers{1.,-2.}||identity.gradients[0]!=skell::math::Numbers{1.,1.}||
           identity.gradients[1]!=skell::math::Numbers{0.,0.})return 13;
        try{(void)fused.evaluate({{1.},{2.,3.}},true);return 14;}catch(const std::invalid_argument&){}
        try{(void)fused.evaluate({{std::ldexp(1.,300)},{0.}});return 15;}catch(const std::domain_error&){}
        const auto parse_body=[](const std::string& body){
            const auto m=skell::parse_module("skelly rune 2\nskell recipe f with x as number, y as number yields number\n"+body+"\nskell end\nreveal f\nawaken\n");
            return TensorRecipe(m.functions.at(0));
        };
        const auto bound=parse_body("skell let delta = x-y\nskell let sq = delta*delta\nskell return sq+x");
        if(bound.instructions()!=3)return 18;
        const auto lowered=bound.fused().evaluate_simd({{3.,4.,0.},{2.,7.,-1.}},true);
        if(lowered.values!=skell::math::Numbers{4.,13.,1.}||
           lowered.gradients[0]!=skell::math::Numbers{3.,-5.,3.}||
           lowered.gradients[1]!=skell::math::Numbers{-2.,6.,-2.})return 19;
        const auto unused=parse_body("skell let bad = x*x\nskell return y");
        try{(void)unused.fused().evaluate_simd({{std::ldexp(1.,300)},{0.}});return 20;}catch(const std::domain_error&){}
        try{(void)parse_body("skell var v = x\nskell return v");return 21;}catch(const std::invalid_argument&){}
        auto adaptive=bound.adaptive({{1.,2.,3.},{2.,4.,6.}},{{-1.,0.,1.},{2.,-3.,4.}},true);
        const auto chosen=adaptive.execute({{3.,4.,0.},{2.,7.,-1.}});
        if(chosen.values!=lowered.values||chosen.gradients!=lowered.gradients)return 22;
        auto short_plan=bound.adaptive({{1.,2.,3.},{2.,4.,6.}},{{-1.,0.,1.},{2.,-3.,4.}},true,64u*1024u*1024u,1);
        const auto short_result=short_plan.execute({{3.,4.,0.},{2.,7.,-1.}});
        if(short_plan.cost_report().tuned||short_plan.cost_report().calibration_calls||
           short_result.values!=lowered.values||short_result.gradients!=lowered.gradients)return 23;
        auto profiled=bound.adaptive({{1.,2.,3.},{2.,4.,6.}},{{-1.,0.,1.},{2.,-3.,4.}},true,64u*1024u*1024u,1000,"typed-fixture-v1");
        using Adaptive=skell::math::AdaptiveElementwiseProgram;
        const auto stored=Adaptive::decode_profile(Adaptive::encode_profile(profiled.profile()));
        auto reused=bound.adaptive({{2.,3.,4.},{1.,2.,3.}},{{1.,0.,-1.},{3.,4.,5.}},true,64u*1024u*1024u,1000,"typed-fixture-v1",&stored);
        const auto reused_result=reused.execute({{3.,4.,0.},{2.,7.,-1.}});
        if(!reused.cost_report().profile_reused||reused.cost_report().calibration_calls!=4||
           reused_result.values!=lowered.values||reused_result.gradients!=lowered.gradients)return 24;
        std::puts("PASS: typed adaptive profile round trip and fresh qualification");
        std::puts("PASS: typed one-shot plan skips calibration and preserves gradients");
        std::puts("PASS: adaptive typed binding plan on independent inputs");
        std::puts("PASS: immutable numeric binding lowering, shared gradients and unused-domain rejection");
        std::printf("PASS: %zu fused typed recipe values and ordered gradients match eager graph\n",checked);
        std::printf("PASS: %zu synthesized values, symbolic and reverse-mode derivatives, %zu lowered instructions\n",count,poly.instructions());
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 7;}
}
