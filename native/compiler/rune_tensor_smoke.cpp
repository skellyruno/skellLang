#include "rune_tensor.h"
#include "polynomial_synthesis.h"
#include <cstdio>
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
        std::printf("PASS: %zu synthesized values, symbolic and reverse-mode derivatives, %zu lowered instructions\n",count,poly.instructions());
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 7;}
}
