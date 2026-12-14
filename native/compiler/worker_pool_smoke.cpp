#include "../runtime/numbers.h"
#include <array>
#include <cstdio>
int main(){
    skell::runtime::WorkerPool pool(4);
    std::array<int,4> sums{};
    for(std::size_t r=0;r<1000;++r){
        const auto count=1+r%4;
        pool.dispatch(count,[&](std::size_t i){++sums[i];});
    }
    for(std::size_t i=0;i<4;++i)if(sums[i]!=1000-static_cast<int>(i)*250)return 1;
    bool failed=false;
    try{pool.dispatch(4,[](std::size_t i){if(i==2)throw std::runtime_error("test");});}catch(const std::runtime_error&){failed=true;}
    if(!failed)return 2;
    pool.dispatch(4,[&](std::size_t i){++sums[i];});
    for(std::size_t i=0;i<4;++i)if(sums[i]!=1001-static_cast<int>(i)*250)return 3;
    for(std::size_t nested=0;nested<4;++nested){
        try{
            pool.dispatch(4,[&](std::size_t i){
                if(i==nested)pool.dispatch(1,[](std::size_t){});
            });
            return 8;
        }catch(const std::logic_error&){}
    }
    using namespace skell::runtime;
    const auto square=[](std::int64_t n,double* out,const double* in){
        for(std::int64_t i=0;i<n;++i)out[i]=in[i]*in[i];
    };
    Numbers input,output;
    for(int n:{0,1,3,17,65539,0}){
        input.resize(static_cast<std::size_t>(n));
        for(std::size_t i=0;i<input.size();++i)input[i]=static_cast<double>(i);
        map_unary(pool,output,input,square,4);
        if(output.size()!=input.size())return 4;
        for(std::size_t i=0;i<input.size();++i)if(output[i]!=input[i]*input[i])return 5;
    }
    try{map_unary(pool,input,input,square);return 6;}catch(const std::invalid_argument&){}
    try{map_unary(pool,output,input,square,0);return 7;}catch(const std::invalid_argument&){}
    std::puts("PASS: reusable bounded worker pool, repeated dispatch and exception recovery");
}
