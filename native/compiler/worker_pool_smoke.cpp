#include "../runtime/worker_pool.h"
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
    std::puts("PASS: reusable bounded worker pool, repeated dispatch and exception recovery");
}
