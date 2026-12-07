#include "worldpost.h"
#include <cstring>
namespace mod::worldpost {
namespace {
constexpr uint64_t UserLimit=0x0000800000000000ULL;
bool slotKind(uint8_t kind){
#ifdef MUTANT_WORLDPOST_SLOT_ANY
    (void)kind;return true;
#else
    return kind==SlotPrivate||kind==SlotPublic||kind==SlotSupply;
#endif
}
}
std::string carrier(const cargo::Record& r){
    if(!r.postConstruction)return {};
#ifdef MUTANT_WORLDPOST_LOCAL_ID
    return std::to_string(r.carrierId);
#else
#ifdef MUTANT_WORLDPOST_NO_SLOT
    return "post-"+std::to_string(r.postConstruction);
#else
    return "post-"+std::to_string(r.postConstruction)+"-"+std::to_string(unsigned(r.postSlot));
#endif
#endif
}
size_t annotate(const discovery::Sampler& s,std::vector<cargo::Record>& records,std::string* why){
    bool any=false;
    for(const auto& r:records){
#ifndef MUTANT_WORLDPOST_SENTINEL
        if(r.carrier==CarrierMulePost&&r.carrierId!=CarrierIdNone&&!r.postConstruction){any=true;break;}
#else
        if(r.carrier==CarrierMulePost&&!r.postConstruction){any=true;break;}
#endif
    }
    if(!any)return 0;
    uint64_t manager=0;
    if(!s.read(s.base+game::DSConstructionPointManager::Slot,&manager,8)||!manager||manager>=UserLimit){
        if(why)*why="the construction manager is not readable";
        return 0;}
    size_t named=0;
    for(auto& r:records){
        if(r.carrier!=CarrierMulePost||r.postConstruction)continue;
#ifndef MUTANT_WORLDPOST_SENTINEL
        if(r.carrierId==CarrierIdNone)continue;
#endif
        const uint64_t index=r.carrierId&0x1fff;
        if(manager>UINT64_MAX-ArrayBase-index*Stride)continue;
        const uint64_t object=manager+ArrayBase+index*Stride;
        uint32_t id=0;
#ifndef MUTANT_WORLDPOST_ID_OFFSET
        if(!s.read(object+ConstructionIdAt,&id,4))continue;
#else
        if(!s.read(object+0x18,&id,4))continue;
#endif
        if(!id)continue;
        r.postConstruction=id;r.postSlot=0;++named;
        if(r.carrierSlot&&r.carrierSlot<UserLimit-1){
            uint8_t kind=0;
            if(s.read(r.carrierSlot+1,&kind,1)&&slotKind(kind))r.postSlot=kind;}
    }
    return named;
}
}
