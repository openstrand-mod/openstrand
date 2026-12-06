#include "cargo.h"
#include <algorithm>
#include <cstring>
#include <cmath>
namespace mod::cargo {
namespace {
constexpr uint64_t Records=0x20,Stride=0x240;constexpr unsigned Chunk=512;   // 295 KB per copy
}
namespace { KnownItem known_; }
void setKnownItem(KnownItem k){known_=std::move(k);}
bool knownItem(uint32_t id){
#ifdef MUTANT_CARGO_KNOWN_ALL
    return true;
#endif
    return !known_||known_(id);}
uint32_t makeId(uint32_t c8,uint32_t own,bool orderCargo){
    if(!c8)return own;
#ifndef MUTANT_CARGO_UNKNOWN_KEPT
    if(!orderCargo&&own&&!knownItem(c8)&&knownItem(own))return own;
#endif
    return c8;}
bool Refusals::tell(uint32_t id){const auto n=++count[id];return !(n&(n-1));}
unsigned scanLimit(const std::vector<Record>& full){
    unsigned high=0;for(auto& r:full)high=std::max(high,r.index+1);
    return std::min(MaxRecords,std::max(FirstRecords,high+64));
}
bool readRecordField(const discovery::Sampler& s,uint64_t manager,unsigned index,unsigned offset,void* out,size_t size){
#ifndef MUTANT_CARGOSNAPSHOT_BOUNDS
    if(!manager||index>=MaxRecords||offset>Stride||size>Stride-offset||manager>UINT64_MAX-Records-Stride*MaxRecords)return false;
#endif
    return s.read(manager+Records+Stride*index+offset,out,size);
}
std::vector<Record> readRecords(const discovery::Sampler& s,uint64_t manager,uint64_t vtable,unsigned limit,std::vector<unsigned>* unreadable,std::vector<uint8_t>* buffer){
    std::vector<Record> out;uint64_t v=0;
    if(!manager||!s.read(manager,&v,8)||v!=vtable)return out;
#ifndef MUTANT_CARGO_FIRST511
    limit=std::min(limit,MaxRecords);
#else
    limit=std::min(limit,FirstRecords);
#endif
    std::vector<uint8_t> own;std::vector<uint8_t>& chunk=buffer?*buffer:own;chunk.resize(Stride*Chunk);
    for(unsigned at=0;at<limit;at+=Chunk){
        unsigned n=std::min(Chunk,limit-at);
        // One copy per chunk (readOnce): a full double-checked scan cost 126 ms on the game thread (live 2026-11-09).
        if(manager>UINT64_MAX-Records-Stride*MaxRecords)break;
        bool copied=s.readOnce(manager+Records+Stride*at,chunk.data(),Stride*n);
        if(!copied&&!unreadable)break;
      for(unsigned k=0;k<n;++k){unsigned i=at+k;const uint8_t* block=chunk.data()+Stride*k;
        if(!copied){
#ifdef MUTANT_CARGOSNAPSHOT_STOP
            break;
#endif
            // Leave the optional id copies (+84, +f8) and condition (+30, +34) out of recovery reads. One inaccessible field must not
            // hide the rest of this record or the records after it. Empty records need only the item pointer.
            uint64_t item=0;
            if(!readRecordField(s,manager,i,0x28,&item,8)){unreadable->push_back(i);continue;}
            if(!item)continue;
            auto b=chunk.data()+Stride*k;std::memset(b,0,Stride);
            bool ok=true;
            for(auto range:{std::pair<unsigned,unsigned>{0x18,0x18},{0x38,0x18},{0x80,0x88},{0x100,5},{0x204,8}})
                if(!readRecordField(s,manager,i,range.first,b+range.first,range.second))ok=false;
            if(!ok){unreadable->push_back(i);continue;}
        }
        uint64_t item=0;std::memcpy(&item,block+0x28,8);if(!item)continue;
        Record r;std::memcpy(&r.slot,block+0x18,8);
#ifdef MUTANT_CARGO_SLOT32
        r.slot=uint32_t(r.slot);
#endif
std::memcpy(&r.state,block+0x20,4);std::memcpy(&r.hash,block+0xc8,4);
#ifndef MUTANT_CARGO_POINT
        std::memcpy(&r.point,block+0xa0,4);
#endif
        std::memcpy(r.position.data(),block+0x38,24);std::memcpy(&r.holder,block+0x1c,4);r.index=i;std::memcpy(&r.mission,block+0xb0,8);r.unit=block[0xdc];r.def=item;
        std::memcpy(&r.amount,block+0x100,4);
        // A shared crate the game made from an online mission (claimed from a Share Locker; handle 0x40000000..., flags bit 26) has
        // no hash at +0xc8: its item's own hash (+0x34, what addMissions sends as `nm`) is the same value (live wulw9b: Resins
        // 0x782598d). Without it the ledger could never make a case of it (the server refuses hash 0).
#ifndef MUTANT_CARGO_NO_ITEM_HASH
        // The same for a case of no order whose +c8 no item has (a terminal's case: makeId).
#ifndef MUTANT_CARGO_ITEM_HASH_MATERIALS
        if(shareable(r)&&(!r.hash||(!r.mission&&!knownItem(r.hash)))){
#else
        if(kind(r)==SharedKind&&(!r.hash||(!r.mission&&!knownItem(r.hash)))){
#endif
            uint32_t own=0;if(item<=UINT64_MAX-0x38&&s.read(item+0x34,&own,4))r.hash=makeId(r.hash,own,r.mission!=0);}
#endif
        #ifndef MUTANT_CARGO_ORIGIN
        std::memcpy(r.origin.data(),block+0xde,16);
#endif
        r.type=block[0x104];
        std::memcpy(&r.source,block+0xf0,4);std::memcpy(&r.actorName,block+0xf4,4);std::memcpy(&r.carrierName,block+0x88,4);
        r.carrier=block[0x80];
        std::memcpy(&r.carrierId,block+0x84,4);
        std::memcpy(&r.carrierSlot,block+0x90,8);
        // +0x90 is a slot object, not the carrier: the carrier component is *(slot+0x28) (RE of the carrier add 0x2c2b530), the
        // same object as *(actor+0xe58) of the MULE that holds it.
        if(r.carrierSlot&&r.carrier==8&&block[0x21]==2&&r.carrierSlot<=UINT64_MAX-0x28&&!s.read(r.carrierSlot+0x28,&r.slotCarrier,8))r.slotCarrier=0;
#ifndef MUTANT_CARGO_MULE_FIELDS
        std::memcpy(&r.originActor,block+0xf8,4);std::memcpy(&r.originName,block+0xfc,4);
        r.type=block[0x104];
#endif
        if(r.mission||shareable(r)||r.type==4||r.type==5||r.type==16||std::any_of(r.origin.begin(),r.origin.end(),[](auto b){return b!=0;})||unreadable)std::memcpy(r.life,block+0x30,8);
        if(r.mission||unreadable){r.type=block[0x104];std::memcpy(&r.flags,block+0x204,4);std::memcpy(&r.flags2,block+0x208,4);
            if((unreadable&&item>UINT64_MAX-0x38)||!s.read(item+0x34,&r.item,4))r.item=0;}
        out.push_back(r);
      }
    }
    return out;
}
const std::vector<Record>& Snapshot::take(const discovery::Sampler& s,uint64_t manager,uint64_t vtable,uint64_t now,uint64_t fullMs,bool* full){
#ifndef MUTANT_CARGO_SNAPSHOT_EVERY
    if(read_&&manager==manager_&&now>=readAt_&&now-readAt_<FreshMs){if(full)*full=full_;return records_;}
#endif
    const bool whole=!read_||manager!=manager_||now<fullAt_||now-fullAt_>=fullMs;
    if(manager!=manager_)limit_=FirstRecords;
    records_=readRecords(s,manager,vtable,whole?MaxRecords:limit_,nullptr,&buffer_);
    if(whole){fullAt_=now;if(!records_.empty())limit_=scanLimit(records_);}
    manager_=manager;readAt_=now;read_=true;full_=whole;++reads_;if(whole)++fulls_;
    if(full)*full=full_;
    return records_;
}
}
