#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <new>
namespace {std::atomic<std::size_t> allocations{0};}
std::size_t scientific_allocation_count() noexcept{return allocations.load();}
void* operator new(std::size_t n){
    ++allocations;
    if(auto* p=std::malloc(n?n:1))return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept{std::free(p);}
void operator delete(void* p,std::size_t) noexcept{std::free(p);}
