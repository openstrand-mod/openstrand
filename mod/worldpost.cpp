#include "worldpost.h"
#include <cmath>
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
    if(!r.postConstruction||r.carrier!=CarrierMulePost)return {};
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
std::string locker(const cargo::Record& r){
    return r.carrier==CarrierTerminal&&r.postConstruction&&r.postSlot?"term-"+std::to_string(r.postConstruction)+"-"+std::to_string(unsigned(r.postSlot)):std::string();
}
bool lockerName(const std::string& name){const auto h=holder(name);return h&&h->type==CarrierTerminal;}
namespace {
// A facility has more kinds of slots than a MULE post (its shelves for orders, supplies and what others left): each is named by its own.
bool held(const cargo::Record& r){return r.carrier==CarrierMulePost||r.carrier==CarrierTerminal;}
}
size_t annotate(const discovery::Sampler& s,std::vector<cargo::Record>& records,std::string* why){
    bool any=false;
    for(auto& r:records)if(r.carrier==CarrierSam)r.postSlot=slotOf(s,r);
    for(const auto& r:records){
#ifndef MUTANT_WORLDPOST_SENTINEL
        if(held(r)&&r.carrierId!=CarrierIdNone&&!r.postConstruction){any=true;break;}
#else
        if(held(r)&&!r.postConstruction){any=true;break;}
#endif
    }
    if(!any)return 0;
    uint64_t manager=0;
    if(!s.read(s.base+game::DSConstructionPointManager::Slot,&manager,8)||!manager||manager>=UserLimit){
        if(why)*why="the construction manager is not readable";
        return 0;}
    size_t named=0;
    for(auto& r:records){
        if(!held(r)||r.postConstruction)continue;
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
        if(!s.read(object+ConstructionIdAt/2,&id,4))continue;   // 0x18: another field
#endif
        if(!id)continue;
        r.postConstruction=id;r.postSlot=0;++named;
        if(r.carrierSlot&&r.carrierSlot<UserLimit-1){
            uint8_t kind=0;
            if(s.read(r.carrierSlot+1,&kind,1)&&(r.carrier==CarrierTerminal||slotKind(kind)))r.postSlot=kind;}
    }
    return named;
}
std::vector<Point> points(const discovery::Sampler& s,std::string* why,uint8_t wanted){
    std::vector<Point> out;uint64_t manager=0,list=0;int32_t count=0;
    if(!s.read(s.base+game::DSConstructionPointManager::Slot,&manager,8)||!manager||manager>=UserLimit
       ||!s.read(manager+game::DSConstructionPointManager::ObjectCount,&count,4)||!s.read(manager+game::DSConstructionPointManager::Objects,&list,8)){
        if(why)*why="the construction manager is not readable";return out;}
    if(count<0||uint32_t(count)>ObjectsMax||(count&&(!list||list>=UserLimit))){if(why)*why="the construction manager's object list is not readable";return out;}
    for(int32_t i=0;i<count;++i){
        uint64_t object=0,carrier=0;uint8_t type=0;
        if(!s.read(list+8ull*uint32_t(i),&object,8)||!object||object>=UserLimit)continue;
#ifndef MUTANT_WORLDPOST_POINT_ANY_CARRIER
        if(!s.read(object+ObjectCarrierAt,&carrier,8)||!carrier||carrier>=UserLimit||!s.read(carrier,&type,1)||type!=wanted)continue;
#else
        (void)carrier;(void)type;(void)wanted;
#endif
        Point p;p.object=object;p.carrier=carrier;p.type=wanted;double at[3]{};
        if(!s.read(object+ConstructionIdAt,&p.construction,4)||!p.construction||!s.read(object+ObjectPlaceAt,at,sizeof at))continue;
        bool finite=true;for(int k=0;k<3;++k){p.at[size_t(k)]=at[k];finite=finite&&std::isfinite(at[k]);}
        if(finite)out.push_back(p);}
    return out;
}
std::optional<Point> onSam(const discovery::Sampler& s,uint64_t entity){
    Point p;p.type=CarrierSam;uint64_t component=0,vtable=0;uint8_t type=0;
    if(!entity||entity>=UserLimit||!s.read(entity+game::DSPlayerEntity::CarrierComponent,&component,8)||!component||component>=UserLimit||!s.read(component,&vtable,8)||vtable!=s.base+game::DSBaggage2CarrierComponent::Vtable
       ||!s.read(component+game::DSBaggage2CarrierComponent::Carrier,&p.carrier,8)||!p.carrier||p.carrier>=UserLimit||!s.read(p.carrier,&type,1)||type!=CarrierSam)return std::nullopt;
    p.object=entity;return p;
}
uint8_t slotOf(const discovery::Sampler& s,const cargo::Record& r){
    uint8_t kind=0;return r.carrierSlot&&r.carrierSlot<UserLimit&&s.read(r.carrierSlot+game::DSBaggage2CarrierSlot::SlotType,&kind,1)?kind:uint8_t(0);
}
std::vector<uint8_t> slotKinds(const discovery::Sampler& s,uint64_t carrier){
    std::vector<uint8_t> out;int32_t count=0;uint64_t slots=0;
    if(!carrier||carrier>=UserLimit||!s.read(carrier+game::DSBaggage2Carrier::SlotCount,&count,4)||count<=0||count>64||!s.read(carrier+game::DSBaggage2Carrier::Slots,&slots,8)||!slots||slots>=UserLimit)return out;
    for(int32_t i=0;i<count;++i){uint64_t slot=0;uint8_t kind=0;
        if(s.read(slots+8ull*uint32_t(i),&slot,8)&&slot&&slot<UserLimit&&s.read(slot+game::DSBaggage2CarrierSlot::SlotType,&kind,1))out.push_back(kind);}
    return out;
}
std::optional<Holder> holder(const std::string& c){
    uint32_t construction=0;uint8_t slot=0;
    if(c.compare(0,5,"post-")==0||c.compare(0,5,"term-")==0){
        if(!parse("post-"+c.substr(5),construction,slot))return std::nullopt;
        return Holder{c[0]=='p'?CarrierMulePost:CarrierTerminal,slot,construction};}
    if(c.compare(0,4,"sam-")==0&&c.size()>4&&c.size()<8){unsigned n=0;for(size_t i=4;i<c.size();++i){if(c[i]<'0'||c[i]>'9')return std::nullopt;n=n*10+unsigned(c[i]-'0');}
        if(n&&n<256)return Holder{CarrierSam,uint8_t(n),0};}
    return std::nullopt;
}
bool parse(const std::string& c,uint32_t& construction,uint8_t& slotKind){
    if(c.size()<8||c.size()>32||c.compare(0,5,"post-")!=0)return false;
    const auto dash=c.find('-',5);if(dash==std::string::npos||dash==5||dash+1>=c.size())return false;
    uint64_t a=0,b=0;
    for(size_t i=5;i<c.size();++i){if(i==dash)continue;if(c[i]<'0'||c[i]>'9')return false;auto& v=i<dash?a:b;v=v*10+uint64_t(c[i]-'0');if(v>0xffffffffULL)return false;}
    if(!a||b>0xff)return false;
    construction=uint32_t(a);slotKind=uint8_t(b);return true;
}
std::string place(const discovery::Sampler& s,uint64_t manager,uint32_t index,uint64_t handle,const Point& post,uint8_t slotKind,const Calls& calls){
    constexpr uint64_t Records=game::DSBaggage2Manager::Records,Stride=game::DSBaggage2Manager::RecordStride;
    if(!manager||manager>=UserLimit||index>=game::DSBaggage2Manager::RecordCount)return "the cargo manager or the record index is not readable";
    if(!calls.remove||!calls.add)return "the game's calls are unavailable";
    if(!post.carrier||post.carrier>=UserLimit)return "the post has no carrier";
    const uint64_t addr=manager+Records+Stride*index;
    uint64_t h=0;uint8_t where=0;
    if(!s.read(addr+game::DSBaggage2::Handle,&h,8)||h!=handle||!s.read(addr+game::DSBaggage2::Where,&where,1))return "the record changed";
    int32_t count=0;uint64_t slots=0,target=0;
    if(!s.read(post.carrier+game::DSBaggage2Carrier::SlotCount,&count,4)||count<=0||count>64||!s.read(post.carrier+game::DSBaggage2Carrier::Slots,&slots,8)||!slots||slots>=UserLimit)return "the post's slots are not readable";
    for(int32_t i=0;i<count&&!target;++i){uint64_t slot=0;uint8_t kind=0;
        if(s.read(slots+8ull*uint32_t(i),&slot,8)&&slot&&slot<UserLimit&&s.read(slot+game::DSBaggage2CarrierSlot::SlotType,&kind,1)&&kind==slotKind)target=slot;}
    if(!target)return "the post has no slot of kind "+std::to_string(unsigned(slotKind));
    uint64_t from=0,fromCarrier=0;uint8_t fromKind=0;
    if(where==2){
        if(!s.read(addr+game::DSBaggage2::CarrierSlot,&from,8)||!from||from>=UserLimit)return "the record's slot is not readable";
        if(from==target)return "";
        if(!s.read(from+game::DSBaggage2CarrierSlot::SlotType,&fromKind,1)||!s.read(from+game::DSBaggage2CarrierSlot::Carrier,&fromCarrier,8)||!fromCarrier)return "the record's slot is not readable";
#ifndef MUTANT_WORLDPOST_PLACE_NO_REMOVE
        calls.remove(fromCarrier,addr,fromKind);
#endif
    }else if(where!=1)return "the record is neither on a carrier nor in the world (location "+std::to_string(unsigned(where))+")";
    const bool added=calls.add(post.carrier,slotKind,addr);
    uint64_t now=0;uint8_t type=0,loc=0;
    const bool in=s.read(addr+game::DSBaggage2::Where,&loc,1)&&loc==2&&s.read(addr+game::DSBaggage2::CarrierType,&type,1)&&type==post.type&&s.read(addr+game::DSBaggage2::CarrierSlot,&now,8)&&now==target;
    if(in)return "";
#ifndef MUTANT_WORLDPOST_PLACE_NOT_RESTORED
    if(where==2){uint8_t back=0;s.read(addr+game::DSBaggage2::Where,&back,1);if(back!=2)calls.add(fromCarrier,fromKind,addr);}
#endif
    return std::string("the post's add did not take it (")+(added?"it answered true":"it answered false")+(where==2?"; put back on its carrier)":")");
}
}
