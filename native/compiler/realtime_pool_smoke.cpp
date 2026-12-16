#include "../runtime/realtime_pool.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <type_traits>
using skell::runtime::RealtimeNumberPool;
static std::size_t allocations=0;
void* operator new(std::size_t n){
    ++allocations;
    if(auto* p=std::malloc(n?n:1))return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept{std::free(p);}
void operator delete(void* p,std::size_t) noexcept{std::free(p);}
static_assert(!std::is_copy_constructible<RealtimeNumberPool>::value,"pool identity");
int main(){
    RealtimeNumberPool pool(4,256),other(1,256);
    std::array<RealtimeNumberPool::Handle,4> handles{};
    const auto before=allocations;
    for(int r=0;r<10000;++r){
        for(auto& h:handles)if(!pool.acquire(h))return 1;
        RealtimeNumberPool::Handle extra{};
        if(pool.acquire(extra)||pool.acquire(handles[0]))return 2;
        for(auto& h:handles){
            double v=99;
            if(!pool.read(h,255,v)||v!=0||!pool.write(h,255,r))return 3;
            if(other.acquire(h)||other.read(h,0,v)||pool.write(h,256,0)||pool.write(h,0,std::numeric_limits<double>::infinity()))return 4;
            const auto stale=h;
            if(!pool.release(h)||pool.release(h)||pool.read(stale,255,v))return 5;
            if(!pool.acquire(h)||pool.read(stale,255,v)||!pool.read(h,255,v)||v!=0||!pool.release(h))return 6;
        }
        if(pool.available()!=4)return 7;
    }
    if(allocations!=before)return 8;
    std::puts("PASS: 80000 preallocated block leases, stale handles, capacity and zero operator-new calls");
}
