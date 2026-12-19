#include "ride.h"
#include "image.h"
#include "codepatch.h"
#include "providers.h"
#include "gear.h"
#include "codepins.h"
#include "gamelayout.h"
#include <memory>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
namespace mod::ride {
bool supported(uint8_t kind){return kind==ds::Motorbike||kind==ds::Truck;}
Look paint(uint8_t kind,Look w){
    Look out;
#ifndef MUTANT_RIDE_PAINT
    bool ordinary=(kind==ds::Truck&&w.variant==0)||(kind==ds::Motorbike&&(w.variant==0||w.variant==1));
    if(!ordinary)return out;
    out.variant=w.variant;
    if((w.paint&0x3f)<30&&((w.paint>>6)&0x3f)<30&&!(w.paint>>12))out.paint=w.paint;
#else
    out=w;
#endif
    return out;
}
Transform vehicleTransform(const std::array<double,3>& p,const std::array<double,3>& offset,const std::array<double,3>& angles){
    Transform t;
    // Adapter axes (x, up, y) to game axes (x, y, z up).
    t.position={p[0]+offset[0],p[2]+offset[2],p[1]+offset[1]};
    t.rotation=rotationFromAngles(angles);
    return t;
}
namespace {
std::string hex(uint64_t v){std::ostringstream o;o<<"0x"<<std::hex<<v;return o.str();}
}
void PartnerVehicle::forget(const char* why){
    if(entity_)log_(std::string("RIDE partner vehicle forgotten (")+why+")\n");
    entity_=0;kind_=0;moved_=false;
}
void PartnerVehicle::drop(const char* why){
    if(!entity_)return;
#ifndef MUTANT_RIDE_LEAK
    api_.remove(entity_);
#endif
    log_("RIDE partner vehicle removed ("+std::string(why)+") "+hex(entity_)+"\n");
    entity_=0;kind_=0;moved_=false;
}
void PartnerVehicle::tick(uint64_t now,bool permitted,uint8_t kind,const Transform* at,Look look){
    if(!permitted){drop("partner gone");return;}
#ifndef MUTANT_RIDE_IDENTITY
    if(entity_&&!api_.alive(entity_,kind_)){forget("no longer the vehicle made");}
#endif
    if(!kind||!at)return;   // on foot: the vehicle stays where the partner left it
    if(entity_&&kind_!=kind)drop("partner rides another kind");
    look=paint(kind,look);
    if(entity_&&!(look_==look))drop("partner's vehicle looks different");
    if(!entity_){
        if(!supported(kind)||failures_>=MaxFailures||now<nextTry_)return;
        entity_=api_.spawn(kind,*at,look);
        if(!entity_){++failures_;nextTry_=now+RetryMs;log_("RIDE partner vehicle not made (kind "+std::to_string(kind)+", failure "+std::to_string(failures_)+")\n");return;}
        kind_=kind;look_=look;failures_=0;moved_=false;
        std::ostringstream o;o<<std::setprecision(10)<<"RIDE partner vehicle made kind="<<int(kind)<<" entity="<<hex(entity_)
            <<" at="<<at->position[0]<<","<<at->position[1]<<","<<at->position[2]<<"\n";log_(o.str());
    }
    bool ok=api_.place(entity_,*at);
    if(!ok){drop("no mover to drive");++failures_;nextTry_=now+RetryMs;return;}
    if(!moved_){moved_=true;log_("RIDE partner vehicle driven\n");}
}
#ifdef _WIN32
namespace {
void require(bool ok,const char* m){if(!ok)throw std::runtime_error(m);}
bool q(const discovery::Sampler& s,uint64_t a,uint64_t& v){return s.read(a,&v,8);}
// An empty cargo carrier with a slot for every slot type (0..255): the gear copies' layout (gear.h, EmptyCarrier), wide
// enough for a vehicle. The porter's cargo logic near a truck asks for slot type 0x45 and writes the slot it gets
// (0x279e228..0x279e232, live 2026-11-09: a 32-type carrier returned none and the game faulted).
struct VehicleCarrier {
    static constexpr unsigned Types=256;
    alignas(16) unsigned char carrier[0x100]{};
    uint64_t slots[Types]{};
    alignas(16) unsigned char slot[Types][0x100]{};
    VehicleCarrier(){
        int32_t count=int32_t(Types);uint64_t array=reinterpret_cast<uint64_t>(slots);
        std::memcpy(carrier+0x10,&count,4);std::memcpy(carrier+0x18,&array,8);
        for(unsigned i=0;i<Types;++i){slot[i][1]=uint8_t(i);slots[i]=reinterpret_cast<uint64_t>(slot[i]);}
        static_assert(sizeof(CRITICAL_SECTION)==gear::LockSize,"CRITICAL_SECTION size");
        InitializeCriticalSection(reinterpret_cast<CRITICAL_SECTION*>(carrier+gear::CarrierLock));
        for(auto& one:slot)InitializeCriticalSection(reinterpret_cast<CRITICAL_SECTION*>(one+gear::SlotLock));
    }
    uint64_t address() const {return reinterpret_cast<uint64_t>(carrier);}
};
}
#endif
const codepins::Table& nativePins(){static const codepins::Table t={
    // Pooled vehicle creator wrapper (pool, descriptor word*, WorldTransform*, float): resource from the unit table.
    {"vehicle creator",Creator,{0x40,0x53,0x55,0x56,0x57,0x48,0x83,0xec,0x48,0x48,0x8b,0xf2,0xc5,0xf8,0x29,0x74,0x24,0x30,0x0f,0xb7,0x12,0x48,0x8b,0xd9},
     {{"xbox",{0x40,0x53,0x55,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x58,0x48,0x8b,0x35,0x1c,0x71,0x01,0x02,0x4c,0x8b,0xf1,0x0f}}}},
    // Matching pooled removal (pool, entity): the same bytes in the Xbox build.
    {"vehicle removal",Removal,{0x40,0x57,0x48,0x83,0xec,0x20,0x45,0x33,0xc0,0x48,0x8b,0xf9,0x33,0xc0,0x66,0x90,0x48,0x39,0x14,0xc1,0x74,0x12,0x41,0xff}},
    // VehicleMover: mode 1 and target transform (mover, WorldTransform*).
    {"vehicle mover target",MoverTarget,{0xc7,0x81,0x28,0x01,0x00,0x00,0x01,0x00,0x00,0x00,0xc5,0xf8,0x10,0x02,0xc5,0xf8,0x11,0x81,0x30,0x01,0x00,0x00,0xc5,0xfb},
     {{"xbox",{0xc7,0x81,0x28,0x01,0x00,0x00,0x01,0x00,0x00,0x00,0x48,0x8d,0x42,0x18,0xc5,0xf8,0x10,0x02,0xc5,0xf8,0x11,0x81,0x30,0x01}}}},
    // Pool record constructor (record); the Xbox build's inlined copy in its pool constructor (record 0 at rax+0x40).
    {"vehicle pool record",RecordCtor,{0x48,0x8d,0x05,0x79,0x0a,0xed,0x00,0xc7,0x41,0x08,0x00,0x00,0x7a,0x44,0x48,0x89,0x01,0x33,0xc0,0x48,0x89,0x41,0x30,0x48},
     {{"xbox",{0xc7,0x40,0x48,0x00,0x00,0x7a,0x44,0x48,0x8d,0x0d,0xc9,0xed,0x09,0x01,0x48,0x89,0x48,0x40,0xc7,0x40,0x4c,0x00,0x00,0x7a,0x44,0x40,0x88,0x78,0x54,
               0x48,0x89,0x78,0x70,0x48,0x89,0x78,0x78,0x48,0x89,0xb8,0x80,0x00,0x00,0x00,0x89,0xb8,0x88,0x00,0x00,0x00}}}}};
    return t;}
bool recordByHand(const std::string& build){
#ifndef MUTANT_RIDE_RECORD_PINNED
    return build=="xbox";
#else
    (void)build;return false;
#endif
}
void writeRecord(uint64_t record,uint64_t vtable){
    auto put=[record](uint64_t at,const void* v,size_t n){std::memcpy(reinterpret_cast<void*>(record+at),v,n);};
    const float away=1000.0f;const uint64_t zero=0;const uint32_t none=0;const uint8_t off=0;
    put(0,&vtable,8);put(8,&away,4);
#ifndef MUTANT_RIDE_RECORD_FIELDS
    put(0xc,&away,4);
#endif
    put(0x14,&off,1);put(0x30,&zero,8);put(0x38,&zero,8);put(0x40,&zero,8);put(0x48,&none,4);
}
Api nativeApi(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native ride API requires Windows");
#else
    // Checked by their first bytes once per image (codepins.h): a scan of the whole code section here cost about 200 ms
    // on the game thread for every new display vehicle (each Fleet pool).
    const codepins::Table& entries=nativePins();
    static codepins::Once checked;checked.require(s,entries,"ride functions");
    const uint64_t bike=s.base+game::DSVehicleMotorbike::Vtable,truck=s.base+game::DSVehicleTruck::Vtable,mover=s.base+MoverVtable;uint64_t g=0;
    require(q(s,bike,g)&&g==s.base+game::DSVehicleMotorbike::GetRTTI&&q(s,truck,g)&&g==s.base+game::DSVehicleTruck::GetRTTI&&q(s,mover,g)&&g==s.base+MoverRtti,"vehicle vtables differ from pinned image");
    const bool hand=recordByHand(codepins::buildName(s));
    using CreateFn=uint64_t(*)(uint64_t,const uint16_t*,const Transform*,float);using RemoveFn=void(*)(uint64_t,uint64_t);
    using TargetFn=void(*)(uint64_t,const Transform*);using RecordFn=void(*)(uint64_t);
    auto create=reinterpret_cast<CreateFn>(s.base+Creator);auto remove=reinterpret_cast<RemoveFn>(s.base+Removal);
    auto target=reinterpret_cast<TargetFn>(s.base+MoverTarget);
    // The mod's own four-slot pool, laid out like the game's (0x2f5af30): entities +0, sources +0x20, records +0x40
    // (0x50 each). Never freed: entities point at their record (+0x898) for as long as they exist.
    auto pool=reinterpret_cast<uint64_t>(codepatch::dataPages(0x1000));
    require(pool!=0,"ride pool allocation failed");
    // The Xbox build has no record constructor (inlined into its pool constructor): the same writes by hand there.
    for(unsigned i=0;i<4;++i){const uint64_t rec=pool+RecordsAt+RecordBytes*i;
        if(hand)writeRecord(rec,s.base+RecordVtable);else reinterpret_cast<RecordFn>(s.base+RecordCtor)(rec);}
    auto table=[bike,truck](uint8_t kind){return kind==ds::Motorbike?bike:kind==ds::Truck?truck:0;};
    auto* sp=&s;
    // The display vehicle skips the game's vehicle setup and has no cargo carrier (its DSBaggage2CarrierComponent +0x50
    // is null); the porter's cargo logic near a vehicle reads it (0x2796646 -> 0x2f66d80 -> 0x2c52010) and faulted live
    // (2026-11-09). Each carrier component gets an empty carrier the mod owns, as the gear copies do (gear.h), with every
    // slot type.
    auto carriers=std::make_shared<std::vector<std::unique_ptr<VehicleCarrier>>>();   // kept for the process
    auto giveCarriers=[sp,carriers](uint64_t e){
        uint32_t count=0;uint64_t list=0;unsigned given=0;
        if(!sp->read(e+gear::ComponentCount,&count,4)||count>gear::MaxComponents||!q(*sp,e+gear::ComponentArray,list))return -1;
        for(uint32_t i=0;i<count;++i){uint64_t c=0,v=0,current=1;
            if(q(*sp,list+8*i,c)&&c&&q(*sp,c,v)&&v==sp->base+gear::CarrierComponentVtable&&q(*sp,c+gear::ComponentCarrier,current)&&!current){
                carriers->push_back(std::make_unique<VehicleCarrier>());
                *reinterpret_cast<uint64_t*>(c+gear::ComponentCarrier)=carriers->back()->address();++given;}}
        return int(given);};
    Api api;
    api.spawn=[create,pool,table,sp,giveCarriers](uint8_t kind,const Transform& t,Look look)->uint64_t{
        if(!table(kind))return 0;
        unsigned used=0;for(unsigned i=0;i<4;++i)if(*reinterpret_cast<uint64_t*>(pool+8*i))++used;
        if(used==4)return 0;   // the creator does not check capacity itself
        // The wrapper reads the unit table without null checks (0x2f6c86f, 0x2f532f3): before the story unlocks a vehicle
        // its unit (or the table) can be missing. Require the manager, the unit of the right class and its resource.
        uint64_t manager=0,unit=0,unitVtable=0,unitResource=0;
        if(!q(*sp,sp->base+game::VehicleManager::Slot,manager)||!manager||!q(*sp,manager+game::VehicleManager::Units+8ull*game::vehicleTypeValue(kind==ds::Motorbike?ds::Motorbike:ds::Truck),unit)||!unit
           ||!q(*sp,unit,unitVtable)||unitVtable!=sp->base+(kind==ds::Motorbike?game::DSVehicleMotorbikeGameActorUnit::Vtable:game::DSVehicleTruckGameActorUnit::Vtable)||!q(*sp,unit+game::GameActorUnit::Resource,unitResource)||!unitResource)return 0;
        // Unit type (truck 2, motorbike 3) | variant << 6, then the paint word (static: 0x2f532d2..0x2f5333c; the game's own
        // copy wrapper 0x2f533a0 passes a vehicle's actor variant and paint the same way).
        alignas(8) uint16_t descriptor[2]={uint16_t(game::vehicleTypeValue(kind==ds::Motorbike?ds::Motorbike:ds::Truck)|(uint16_t(look.variant&0x3f)<<6)),look.paint};
        auto e=create(pool,descriptor,&t,0.f);
        uint64_t v=0;if(!e||!q(*sp,e,v)||v!=table(kind))return 0;
        if(giveCarriers(e)<0)return 0;
        // Occupied (+0x63c, written only by the driver registration 0x2f7c4c0/release): the vehicle update then keeps its
        // "free" bit (+0x560 bit 1) clear (0x2f7920b..0x2f79222), so the porter's use/load checks skip it; a free display
        // vehicle reached its missing GameActor (+0x8a8) through 0x2f6f700 and faulted live (2026-11-09).
        *reinterpret_cast<uint32_t*>(e+0x63c)=1;*reinterpret_cast<uint32_t*>(e+0x560)&=~2u;
        return e;};
    api.remove=[remove,pool](uint64_t e){remove(pool,e);};
    api.alive=[table,sp,pool](uint64_t e,uint8_t kind){
        bool inPool=false;for(unsigned i=0;i<4;++i)if(*reinterpret_cast<uint64_t*>(pool+8*i)==e)inPool=true;
        uint64_t v=0;return inPool&&q(*sp,e,v)&&v==table(kind);};
    auto moverCache=std::make_shared<std::pair<uint64_t,uint64_t>>(0,0);   // vehicle, its VehicleMover
    api.place=[target,sp,mover,moverCache](uint64_t e,const Transform& t){
        // The VehicleMover among the entity's components (count +0x90, array +0x98), owned by it (+0x48); the one
        // found last time is re-checked (2 reads) instead of walking every component each tick.
        uint64_t v=0,owner=0;
        if(moverCache->first==e&&moverCache->second&&q(*sp,moverCache->second,v)&&v==mover&&q(*sp,moverCache->second+game::EntityComponent::Owner,owner)&&owner==e){
            target(moverCache->second,&t);return true;}
        uint32_t count=0;uint64_t list=0;
        if(!sp->read(e+game::Entity::ComponentCount,&count,4)||!count||count>512||!q(*sp,e+game::Entity::Components,list))return false;
        for(uint32_t i=0;i<count;++i){uint64_t c=0;
            if(q(*sp,list+8*i,c)&&q(*sp,c,v)&&v==mover&&q(*sp,c+game::EntityComponent::Owner,owner)&&owner==e){*moverCache={e,c};target(c,&t);return true;}}
        return false;};
    return api;
#endif
}
}
