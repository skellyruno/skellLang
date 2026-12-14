#pragma once
// Reusable synchronous worker pool, outside realtime processing.
#include <algorithm>
#include <condition_variable>
#include <cstddef>
#include <exception>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

namespace skell::runtime {
class WorkerPool {
    std::mutex submission_,mutex_;
    std::condition_variable wake_,done_;
    std::vector<std::thread> workers_;
    std::function<void(std::size_t)> task_;
    std::exception_ptr failure_;
    std::size_t generation_=0,active_=0,remaining_=0;
    bool stopping_=false;
    unsigned capacity_=1;
    inline static thread_local const WorkerPool* executing_=nullptr;
    std::exception_ptr invoke(std::size_t index) noexcept{
        const auto previous=executing_;
        executing_=this;
        std::exception_ptr failed;
        try{task_(index);}catch(...){failed=std::current_exception();}
        executing_=previous;
        return failed;
    }
    void worker(std::size_t index){
        std::size_t seen=0;
        std::unique_lock<std::mutex> lock(mutex_);
        for(;;){
            wake_.wait(lock,[&]{return stopping_||generation_!=seen;});
            if(stopping_)return;
            seen=generation_;
            if(index>=active_)continue;
            lock.unlock();
            const auto failed=invoke(index);
            lock.lock();
            if(failed&&!failure_)failure_=failed;
            if(--remaining_==0)done_.notify_one();
        }
    }
    void stop(){
        {std::lock_guard<std::mutex> lock(mutex_);stopping_=true;}
        wake_.notify_all();
        for(auto& t:workers_)if(t.joinable())t.join();
    }
public:
    explicit WorkerPool(unsigned count=0){
        capacity_=std::min(8u,count?count:std::max(1u,std::thread::hardware_concurrency()));
        // The submitting thread handles chunk zero; only N-1 workers wait.
        try{for(unsigned i=1;i<capacity_;++i)workers_.emplace_back([this,i]{worker(i);});}
        catch(...){stop();throw;}
    }
    WorkerPool(const WorkerPool&)=delete;
    WorkerPool& operator=(const WorkerPool&)=delete;
    ~WorkerPool(){stop();}
    std::size_t size() const noexcept{return capacity_;}
    // No nested dispatch on this same pool; destruction must not race dispatch.
    void dispatch(std::size_t count,std::function<void(std::size_t)> task){
        if(!count||count>size()||!task)throw std::invalid_argument("invalid worker dispatch");
        if(executing_==this)throw std::logic_error("recursive worker dispatch");
        std::lock_guard<std::mutex> submission(submission_);
        std::unique_lock<std::mutex> lock(mutex_);
        task_=std::move(task);active_=remaining_=count;failure_=nullptr;++generation_;
        if(count>1)wake_.notify_all();
        lock.unlock();
        const auto failed=invoke(0);
        lock.lock();
        if(failed&&!failure_)failure_=failed;
        --remaining_;
        done_.wait(lock,[&]{return remaining_==0;});
        task_={};
        if(failure_)std::rethrow_exception(failure_);
    }
};
}
