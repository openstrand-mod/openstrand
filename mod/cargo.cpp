#include "cargo.h"
#include "gamelayout.h"
#include <algorithm>
#include <cstring>
#include <cmath>
namespace mod::cargo {
namespace {
namespace baggage=game::DSBaggage2;namespace manager_=game::DSBaggage2Manager;
constexpr unsigned Chunk=512;   // 295 KB per copy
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
    if(!manager||index>=MaxRecords||offset>manager_::RecordStride||size>manager_::RecordStride-offset||manager>UINT64_MAX-manager_::Records-manager_::RecordStride*MaxRecords)return false;
#endif
    return s.read(manager+manager_::Records+manager_::RecordStride*index+offset,out,size);
}
std::vector<Record> readRecords(const discovery::Sampler& s,uint64_t manager,uint64_t vtable,unsigned limit,std::vector<unsigned>* unreadable,std::vector<uint8_t>* buffer){
    std::vector<Record> out;uint64_t v=0;
    if(!manager||!s.read(manager,&v,8)||v!=vtable)return out;
#ifndef MUTANT_CARGO_FIRST511
    limit=std::min(limit,MaxRecords);
#else
    limit=std::min(limit,FirstRecords);
#endif
    std::vector<uint8_t> own;std::vector<uint8_t>& chunk=buffer?*buffer:own;chunk.resize(manager_::RecordStride*Chunk);
    for(unsigned at=0;at<limit;at+=Chunk){
        unsigned n=std::min(Chunk,limit-at);
        // One copy per chunk (readOnce): a full double-checked scan cost 126 ms on the game thread (live 2026-11-09).
        if(manager>UINT64_MAX-manager_::Records-manager_::RecordStride*MaxRecords)break;
        bool copied=s.readOnce(manager+manager_::Records+manager_::RecordStride*at,chunk.data(),manager_::RecordStride*n);
        if(!copied&&!unreadable)break;
      for(unsigned k=0;k<n;++k){unsigned i=at+k;const uint8_t* block=chunk.data()+manager_::RecordStride*k;
        if(!copied){
#ifdef MUTANT_CARGOSNAPSHOT_STOP
            break;
#endif
            // Leave the optional id copies (+84, +f8) and condition (+30, +34) out of recovery reads. One inaccessible field must not
            // hide the rest of this record or the records after it. Empty records need only the item pointer.
            uint64_t item=0;
            if(!readRecordField(s,manager,i,baggage::Item,&item,8)){unreadable->push_back(i);continue;}
            if(!item)continue;
            auto b=chunk.data()+manager_::RecordStride*k;std::memset(b,0,manager_::RecordStride);
            bool ok=true;
            for(auto range:{std::pair<unsigned,unsigned>{baggage::Handle,0x18},{baggage::Position,0x18},{baggage::CarrierType,0x88},{baggage::Amount,5},{baggage::Flags,8}})
                if(!readRecordField(s,manager,i,range.first,b+range.first,range.second))ok=false;
            if(!ok){unreadable->push_back(i);continue;}
        }
        uint64_t item=0;std::memcpy(&item,block+baggage::Item,8);if(!item)continue;
        Record r;std::memcpy(&r.slot,block+baggage::Handle,8);
#ifdef MUTANT_CARGO_SLOT32
        r.slot=uint32_t(r.slot);
#endif
std::memcpy(&r.state,block+baggage::Kind,4);std::memcpy(&r.hash,block+baggage::Hash,4);
#ifndef MUTANT_CARGO_POINT
        std::memcpy(&r.point,block+baggage::Point,4);
#endif
        std::memcpy(r.position.data(),block+baggage::Position,24);std::memcpy(&r.holder,block+baggage::Holder,4);r.index=i;std::memcpy(&r.mission,block+baggage::Mission,8);r.unit=block[baggage::Unit];
#ifndef MUTANT_CARGO_LOST_OWN
        // A lost package gets an order of its own, its key the package's own id (bit 61), when a cargo menu opens within 4 m of it or it is
        // first picked up (0x33af510): it is no order's cargo and is shared as before (Stranded Together v1.0.18: taken for order cargo, both kept one).
        if(r.mission==r.slot&&(r.mission>>61)==1)r.mission=0;
#endif
       r.def=item;
        std::memcpy(&r.amount,block+baggage::Amount,4);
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
            uint32_t own=0;if(item<=UINT64_MAX-game::DSGameBaggageListItem::NameCode-4&&s.read(item+game::DSGameBaggageListItem::NameCode,&own,4))r.hash=makeId(r.hash,own,r.mission!=0);}
#endif
        #ifndef MUTANT_CARGO_ORIGIN
        std::memcpy(r.origin.data(),block+baggage::Origin,16);
#endif
        r.type=block[baggage::Category];
        std::memcpy(&r.source,block+baggage::Source,4);std::memcpy(&r.actorName,block+baggage::ActorName,4);std::memcpy(&r.carrierName,block+baggage::CarrierName,4);
        r.carrier=block[baggage::CarrierType];
        std::memcpy(&r.carrierId,block+baggage::CarrierId,4);
        std::memcpy(&r.carrierSlot,block+baggage::CarrierSlot,8);
        // +0x90 is a slot object, not the carrier: the carrier component is *(slot+0x28) (RE of the carrier add 0x2c2b530), the
        // same object as *(actor+0xe58) of the MULE that holds it.
        if(r.carrierSlot&&r.carrier==8&&block[baggage::Where]==2&&r.carrierSlot<=UINT64_MAX-game::DSBaggage2CarrierSlot::Carrier&&!s.read(r.carrierSlot+game::DSBaggage2CarrierSlot::Carrier,&r.slotCarrier,8))r.slotCarrier=0;
#ifndef MUTANT_CARGO_MULE_FIELDS
        std::memcpy(&r.originActor,block+baggage::OriginActor,4);std::memcpy(&r.originName,block+baggage::OriginName,4);
        r.type=block[baggage::Category];
#endif
        if(r.mission||shareable(r)||r.type==4||r.type==5||r.type==16||std::any_of(r.origin.begin(),r.origin.end(),[](auto b){return b!=0;})||unreadable)std::memcpy(r.life,block+baggage::Life,8);
        if(r.mission||unreadable){r.type=block[baggage::Category];std::memcpy(&r.flags,block+baggage::Flags,4);std::memcpy(&r.flags2,block+baggage::Flags2,4);
            if((unreadable&&item>UINT64_MAX-game::DSGameBaggageListItem::NameCode-4)||!s.read(item+game::DSGameBaggageListItem::NameCode,&r.item,4))r.item=0;}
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
