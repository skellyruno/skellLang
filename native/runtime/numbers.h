#pragma once
// Host-side owned numerical collection and bounded synchronous dispatch.
// Not suitable for realtime audio callbacks: workers are created on demand.
#include <algorithm>
#include <cstdint>
#include <exception>
#include <future>
#include <limits>
#include <stdexcept>
#include <thread>
#include <vector>
#include "worker_pool.h"

namespace skell::runtime {
using Numbers=std::vector<double>;
using UniformBinary=void(*)(std::int64_t,double*,const double*,const double*,double);

// Output ownership and length validation keep the generated noalias ABI safe.
// The inputs remain immutable for the duration of this synchronous call.
inline void map_uniform(Numbers& output,const Numbers& a,const Numbers& b,double held,
                        UniformBinary kernel,unsigned max_workers=0,std::size_t grain=65536){
    if(!kernel||!grain||a.size()!=b.size()||&output==&a||&output==&b||
       a.size()>static_cast<std::size_t>(std::numeric_limits<std::int64_t>::max()))
        throw std::invalid_argument("invalid numerical collection map");
    const auto count=a.size();
    output.resize(count);
    if(!count)return;
    const auto available=std::max(1u,std::thread::hardware_concurrency());
    const auto limit=std::min(8u,max_workers?max_workers:available);
    const auto chunks=1+(count-1)/grain;
    const auto workers=std::min<std::size_t>(limit,chunks);
    const auto run=[&](std::size_t i){
        const auto base=count/workers,extra=count%workers;
        const auto begin=i*base+std::min(i,extra),size=base+(i<extra?1:0);
        kernel(static_cast<std::int64_t>(size),output.data()+begin,a.data()+begin,b.data()+begin,held);
    };
    if(workers==1){run(0);return;}
    std::vector<std::future<void>> pending;pending.reserve(workers-1);
    for(std::size_t i=1;i<workers;++i)pending.push_back(std::async(std::launch::async,[&,i]{run(i);}));
    std::exception_ptr failure;
    try{run(0);}catch(...){failure=std::current_exception();}
    for(auto& task:pending)try{task.get();}catch(...){if(!failure)failure=std::current_exception();}
    if(failure)std::rethrow_exception(failure);
}
inline void map_uniform(WorkerPool& pool,Numbers& output,const Numbers& a,const Numbers& b,
                        double held,UniformBinary kernel,std::size_t grain=65536){
    if(!kernel||!grain||a.size()!=b.size()||&output==&a||&output==&b||
       a.size()>static_cast<std::size_t>(std::numeric_limits<std::int64_t>::max()))
        throw std::invalid_argument("invalid numerical collection map");
    const auto count=a.size();output.resize(count);
    if(!count)return;
    const auto workers=std::min(pool.size(),1+(count-1)/grain);
    if(workers==1){kernel(static_cast<std::int64_t>(count),output.data(),a.data(),b.data(),held);return;}
    pool.dispatch(workers,[&](std::size_t i){
        const auto base=count/workers,extra=count%workers;
        const auto begin=i*base+std::min(i,extra),size=base+(i<extra?1:0);
        kernel(static_cast<std::int64_t>(size),output.data()+begin,a.data()+begin,b.data()+begin,held);
    });
}

// Unary skell_batch_NAME ABI. The caller owns both buffers and the pool.
using UnaryBatch=void(*)(std::int64_t,double*,const double*);
inline void map_unary(WorkerPool& pool,Numbers& output,const Numbers& input,
                      UnaryBatch kernel,std::size_t grain=65536){
    if(!kernel||!grain||&output==&input||
       input.size()>static_cast<std::size_t>(std::numeric_limits<std::int64_t>::max()))
        throw std::invalid_argument("invalid unary collection map");
    const auto count=input.size();
    output.resize(count);
    if(!count)return;
    const auto workers=std::min(pool.size(),1+(count-1)/grain);
    const auto run=[&](std::size_t i){
        const auto base=count/workers,extra=count%workers;
        const auto begin=i*base+std::min(i,extra),size=base+(i<extra?1:0);
        kernel(static_cast<std::int64_t>(size),output.data()+begin,input.data()+begin);
    };
    if(workers==1)run(0);
    else pool.dispatch(workers,run);
}
}
