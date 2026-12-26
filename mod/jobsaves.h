#pragma once
// The crates a job gives or lays out never get into the player's save. The game writes all its cargo records with one call per
// record (0x2cce9e9 in 0x2cce980, of the writer 0x2ca7140), each into its own place in the save, the free ones too. For a record that
// is a run's own the writer gets a free record instead, so the save says that there is nothing at that place, and a save loaded
// without the job has none of its cargo. The records themselves are not touched: he goes on carrying what he carries.
// Which records those are is said by the game thread (Kept::now), by index and handle; the writer asks from the thread that saves.
#include "gamelayout.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>
namespace mod::discovery { class Sampler; }
namespace mod::jobsaves {
constexpr uint32_t WriteSite=0x2cce9e9,Write=0x2ca7140;
inline bool freeRecord(const uint8_t* r){namespace B=mod::game::DSBaggage2;uint64_t handle=0,item=0;std::memcpy(&handle,r+B::Handle,8);std::memcpy(&item,r+B::Item,8);return !handle&&!item&&!r[B::Where];}
class Kept {
public:
    using One=std::pair<uint32_t,uint64_t>;                     // a record's index and handle
    void now(const std::vector<One>& all){                      // one caller at a time
        for(auto& o:said_)if(o.first<at_.size()){bool still=false;for(auto& n:all)still|=n==o;if(!still)at_[o.first].store(0,std::memory_order_release);}
        for(auto& n:all)if(n.first<at_.size())at_[n.first].store(n.second,std::memory_order_release);
        said_=all;}
    bool has(uint32_t index,uint64_t handle) const {return handle&&index<at_.size()&&at_[index].load(std::memory_order_acquire)==handle;}
    size_t size() const {return said_.size();}
    // The record the writer is to write in place of this one of the table: itself, or a free one.
    const uint8_t* instead(const uint8_t* table,const uint8_t* record) const {
        namespace M=mod::game::DSBaggage2Manager;
        if(record<table||(record-table)%ptrdiff_t(M::RecordStride))return record;
        const auto index=uint64_t(record-table)/M::RecordStride;uint64_t handle=0;
        if(index>=M::RecordCount)return record;
        std::memcpy(&handle,record+mod::game::DSBaggage2::Handle,8);
#ifndef MUTANT_JOBSAVES_BY_PLACE
        if(!has(uint32_t(index),handle))return record;          // its place used again is somebody else's cargo
#else
        if(!at_[index].load(std::memory_order_acquire))return record;
#endif
        for(unsigned i=M::RecordCount;i--;)if(const auto* r=table+uint64_t(i)*M::RecordStride;freeRecord(r))return r;
        return record;}
private:
    std::array<std::atomic<uint64_t>,mod::game::DSBaggage2Manager::RecordCount> at_{};std::vector<One> said_;
};
Kept& kept();
struct Stats { uint64_t saves=0,leftOut=0; };                   // leftOut: in the last save
Stats stats();
std::string install(discovery::Sampler&);                       // "" or why not
}
