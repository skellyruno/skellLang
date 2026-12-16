#pragma once
// Single-owner, single-thread numerical block pool. Construct and destroy
// on a control thread. Acquire/read/write/release do not allocate or block.
// Handles are valid only during the lifetime of this pool.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>
namespace skell::runtime {
class RealtimeNumberPool {
public:
    struct Handle {
        const RealtimeNumberPool* pool=nullptr;
        std::size_t slot=0;
        std::uint64_t generation=0;
    };
private:
    struct Slot {std::uint64_t generation=0;bool live=false;};
    std::size_t cells_;
    std::vector<double> values_;
    std::vector<Slot> slots_;
    std::vector<std::size_t> free_;
    std::size_t available_;
    static std::size_t checked_cells(std::size_t blocks,std::size_t cells){
        if(!blocks||blocks>4096||!cells||cells>65536||blocks>1048576/cells)
            throw std::invalid_argument("preallocated pool budget");
        return cells;
    }
    bool valid(Handle h) const noexcept{
        return h.pool==this&&h.slot<slots_.size()&&slots_[h.slot].live&&
               slots_[h.slot].generation==h.generation;
    }
public:
    RealtimeNumberPool(std::size_t blocks,std::size_t cells)
        :cells_(checked_cells(blocks,cells)),values_(blocks*cells_,0.),slots_(blocks),
         free_(blocks),available_(blocks){
        for(std::size_t i=0;i<blocks;++i)free_[i]=blocks-1-i;
    }
    RealtimeNumberPool(const RealtimeNumberPool&)=delete;
    RealtimeNumberPool& operator=(const RealtimeNumberPool&)=delete;
    std::size_t available() const noexcept{return available_;}
    std::size_t block_size() const noexcept{return cells_;}
    bool acquire(Handle& handle) noexcept{
        // Only empty handles may receive a new lease; never overwrite a
        // live foreign handle or implicitly consume a stale handle.
        if(handle.pool!=nullptr||!available_)return false;
        const auto index=free_[--available_];
        auto& slot=slots_[index];
        ++slot.generation;slot.live=true;
        // Bounded work; no old samples exposed on recycling.
        std::fill_n(values_.data()+index*cells_,cells_,0.);
        handle={this,index,slot.generation};
        return true;
    }
    bool release(Handle& handle) noexcept{
        if(!valid(handle))return false;
        auto& slot=slots_[handle.slot];slot.live=false;
        // Retire before generation wrap to prevent stale-handle resurrection.
        if(slot.generation!=std::numeric_limits<std::uint64_t>::max())
            free_[available_++]=handle.slot;
        handle={};return true;
    }
    bool read(Handle handle,std::size_t index,double& result) const noexcept{
        if(!valid(handle)||index>=cells_)return false;
        result=values_[handle.slot*cells_+index];return true;
    }
    bool write(Handle handle,std::size_t index,double value) noexcept{
        if(!valid(handle)||index>=cells_||!std::isfinite(value))return false;
        values_[handle.slot*cells_+index]=value;return true;
    }
};
}
