#include "../native/runtime/sparse.h"
#include <chrono>
#include <cstdio>
using namespace skell::math;
int main(){
    for(std::size_t width : {1u,16u,64u}){
        CSR a;
        a.n=4096;
        Numbers rhs(a.n);
        for(std::size_t i=0;i<a.n;++i){
            rhs[i]=double(i%17);
            a.rows.push_back(a.values.size());
            for(auto j=i>width?i-width:0;j<=i+width && j<a.n;++j){
                a.columns.push_back(j);
                a.values.push_back(i==j?4.*width:-1.);
            }
        }
        a.rows.push_back(a.values.size());
        for(int trial=0;trial<8;++trial){
            const auto start=std::chrono::steady_clock::now();
            const auto result=conjugate_gradient(a,rhs,1e-10,128);
            const auto elapsed=std::chrono::steady_clock::now()-start;
            if(!result.converged)return 1;
            if(trial)std::printf("%zu,%zu,%.17g,%.17g,%.3f\n",width,result.iterations,
                result.relative_residual,result.x[100],std::chrono::duration<double,std::milli>(elapsed).count());
        }
    }
}
