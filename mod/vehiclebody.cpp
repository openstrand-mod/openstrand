#include "vehiclebody.h"
#include "codepins.h"
#include "image.h"
#include "gamelayout.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>
#include <stdexcept>
namespace mod::vehiclebody {
// The Xbox app's build (its own bytes, the third list; empty: the same bytes, moved displacements accepted): Promote,
// the pending bit clear (0x2f690ba) are its inlined copies (the map's hand sites), Resolve its own resolver 0x1e79ab0,
// the creator, its +0x100 caller and the scene getter the same steps compiled otherwise.
// The same fingerprints as literal pins (tools/buildmap.py --check counts them in both builds).
const codepins::Table& fingerprintPins(){
    static const codepins::Table values={
        {"vehicle body promote",0x22f6e90,{0x40,0x53,0x48,0x83,0xec,0x20,0x80,0x79,0x20,0x00,0x48,0x8b,0xd9,0x74,0x14,0x48,0x8b,0x01,0xff,0x90,0x00,0x01,0x00,0x00,
        0x84,0xc0,0x74,0x07,0xc7,0x43,0x24,0x02,0x00,0x00,0x00,0x48,0x83,0xc4,0x20,0x5b,0xc3},
         {{"xbox",{0x44,0x38,0x73,0x20,0x74,0x19,0x48,0x8b,0x03,0x33,0xd2,0x48,0x8b,0xcb,0xff,0x90,0x00,0x01,0x00,0x00,0x84,0xc0,0x74,0x07,
        0xc7,0x43,0x24,0x02,0x00,0x00,0x00}}}},
        {"vehicle body create caller",0x2f72cc0,{0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x41,0x68,0x33,0xff,0x48,0x8b,0xd9,0x48,0x85,0xc0,0x48,0x8d,
        0x48,0xe0,0x48,0x0f,0x44,0xcf,0x48,0x85,0xc9,0x75,0x33,0x48,0x8b,0xcb,0xe8,0x85,0x5e,0xff,0xff},
         {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x41,0x68,0x33,0xff,0x48,0x85,0xc0,0x48,0x8b,0xd9,0x48,0x8d,
        0x50,0xe0,0x48,0x0f,0x44,0xd7,0x48,0x85,0xd2,0x75,0x30,0xe8,0x68,0xf5,0xff,0xff,0x48,0x8b,0x43}}}},
        {"vehicle body creator",0x2f68b70,{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x41,0x54,0x41,0x56,0x48,0x81,0xec,0xa0,0x01,0x00,0x00,0x48,0x8b,
        0x05,0xa3,0x84,0xff,0x01,0x48,0x33,0xc4,0x48,0x89,0x84,0x24,0x40,0x01,0x00,0x00,0x48,0x8b,0x41,0x10,0x45,0x33,0xe4,0x48,
        0x8b,0x79,0x18,0x48,0x8b,0xd9,0x41,0x8b,0xf4,0x4c,0x8b,0xb0,0x80,0x00,0x00,0x00},
         {{"xbox",{0x40,0x53,0x56,0x48,0x81,0xec,0x98,0x01,0x00,0x00,0x48,0x8b,0x05,0x3f,0xc2,0x3e,0x01,0x48,0x33,0xc4,0x48,0x89,0x84,0x24,
        0x40,0x01,0x00,0x00,0x48,0x8b,0x51,0x18,0x48,0x8b,0xd9,0xe8,0x68,0xcf,0xff,0xff,0x48,0x8b,0xf0,0x48,0x85,0xc0,0x0f,0x84,
        0x60,0x09,0x00,0x00,0x48,0x8b,0x0d,0xb5,0x8d,0xfb,0x01,0xe8,0x00,0x05,0x1d,0xff}}}},
        {"vehicle body creator actor call",0x2f69051,{0xff,0x90,0xc0,0x00,0x00,0x00,0x48,0x8b,0xf8,0x48,0x89,0x98,0xa8,0x08,0x00,0x00},
         {{"xbox",{0xff,0x90,0xc0,0x00,0x00,0x00,0x45,0x33,0xe4,0x48,0x8b,0xf8,0x48,0x89,0x98,0xa8,0x08,0x00,0x00}}}},
        {"vehicle body spawn publish (bike)",0x2f6cce3,{0xb1,0x04,0xe8,0x96,0x7f,0xd6,0xff,0x8b,0x53,0x08,0x48,0x89,0x83,0x40,0x01,0x00,0x00,0x89,0x50,0x38}},
        {"vehicle body spawn publish (truck)",0x2f6d753,{0xb1,0x03,0xe8,0x26,0x75,0xd6,0xff,0x8b,0x4b,0x08,0x48,0x89,0x83,0x40,0x01,0x00,0x00,0x89,0x48,0x38},
         {{"xbox",{0xb1,0x03,0xe8,0x06,0x1f,0x8e,0xff,0x8b,0x53,0x08,0x48,0x89,0x83,0x40,0x01,0x00,0x00,0x89,0x50,0x38}}}},
        {"vehicle body pending bit clear",0x2f690ba,{0x41,0xb8,0x02,0x00,0x00,0x00,0xb2,0x01,0xe8,0xd9,0x96,0xd4,0xff},
         {{"xbox",{0x44,0x8b,0x81,0x8c,0x00,0x00,0x00,0x45,0x85,0xc0,0x0f,0x94,0xc2,0x41,0x83,0xe0,0xfb,0x44,0x89,0x81,0x8c,0x00,0x00,0x00}}}},
        {"vehicle body scene getter",0x262a860,{0x48,0x83,0xec,0x28,0x48,0x8b,0x05,0x7d,0xe8,0x4b,0x05,0x48,0x85,0xc0,0x74,0x12,0x80,0xb8,0xa8,0x00,0x00,0x00,0x00,0x74,
        0x09,0x0f,0xb7,0x40,0x48,0x48,0x83,0xc4,0x28,0xc3,0x48,0x8b,0x89,0x20,0x04,0x00,0x00,0x48,0x85,0xc9,0x74,0x11,0xe8,0xbd,
        0x31,0x7b,0xff,0x0f,0xb7,0xc8,0x48,0x83,0xc4,0x28,0xe9,0xd1,0xfd,0xc9,0x00,0xb8,0xff,0xff,0x00,0x00,0x0f,0xb7,0xc8,0x48,
        0x83,0xc4,0x28,0xe9,0xc0,0xfd,0xc9,0x00},
         {{"xbox",{0x48,0x83,0xec,0x28,0x48,0x8b,0x05,0x25,0x29,0xde,0x02,0x48,0x85,0xc0,0x74,0x12,0x80,0xb8,0xa8,0x00,0x00,0x00,0x00,0x74,
        0x09,0x0f,0xb7,0x40,0x48,0x48,0x83,0xc4,0x28,0xc3,0x48,0x8b,0x89,0x20,0x04,0x00,0x00,0x48,0x85,0xc9,0x74,0x11,0xe8,0x3d,
        0x6f,0x7b,0xff,0x0f,0xb7,0xc8,0x48,0x83,0xc4,0x28,0xe9,0x81,0x97,0x1d,0x01,0xb8,0xff,0xff,0x00,0x00,0x0f,0xb7,0xc8,0x48,
        0x83,0xc4,0x28,0xe9,0x70,0x97,0x1d,0x01}}}},
        {"vehicle body resolver",0x1dde990,{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x01,0x33,0xc9,0x89,0x4c,0x24,0x30,0x48,0x89,0x74,0x24,0x40,
        0x48,0x8b,0x38,0x48,0x85,0xff,0x74,0x33,0x48,0x8b,0x40,0x08,0x48,0xc1,0xe8,0x34,0x84,0xc0,0x79,0x27,0x48,0x8b,0x7f,0x20},
         {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x01,0x48,0x8b,0x18,0x48,0x85,0xdb,0x74,0x2f,0x48,0x8b,0x40,0x08,0x48,0xc1,0xe8,
        0x34,0x84,0xc0,0x79,0x23,0x48,0x8b,0x5b,0x20,0x48,0x85,0xdb,0x74,0x11,0xf0,0xff,0x43,0x18,0x48,0x85,0xdb,0x74,0x08,0x48,
        0x8b,0xcb,0xe8,0x09,0x31,0xbd,0xff,0x48,0x8b,0xc3,0x48,0x83,0xc4,0x20,0x5b,0xc3,0x33,0xc0,0x48,0x83,0xc4,0x20,0x5b,0xc3}}}},
    };return values;
}
const std::vector<Fingerprint>& fingerprints(){
    static const std::vector<Fingerprint> values=[]{std::vector<Fingerprint> v;
        for(const auto& p:fingerprintPins()){
            Fingerprint f{p.rva,{},{}};
            for(int16_t b:p.bytes)f.bytes.push_back(uint8_t(b));
            for(const auto& x:p.builds)if(std::string(x.build)=="xbox")f.xbox=x.bytes;
            v.push_back(f);}
        return v;}();
    return values;
}
std::string gate(const Gate& g){
#ifndef MUTANT_VBODY_GATE
    if(!g.enabled||!g.probe||!g.thread||!g.world||!g.safe)return "vehicle body needs the opt-in, puppet_probe, game thread, and a safe world on foot";
#else
    (void)g;
#endif
    return {};
}
namespace {
// The vehicle manager's unit-table slot of a vehicle kind (the game numbers them by EVehicleType).
constexpr uint64_t unitSlot(ds::VehicleKind k){return game::VehicleManager::Units+8*uint64_t(game::vehicleTypeValue(k));}
void need(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
template<class T>T read(const discovery::Sampler& s,uint64_t at){T v{};
    const bool ok=s.read(at,&v,sizeof v);
#ifndef MUTANT_VBODY_READ
    need(ok,"vehicle body memory unreadable");
#else
    (void)ok;
#endif
    return v;
}
uint64_t ptr(const discovery::Sampler& s,uint64_t at){auto p=read<uint64_t>(s,at);
#ifndef MUTANT_VBODY_BOUNDS
    need(p>=0x10000&&p<0x0000800000000000ull&&!(p&7),"vehicle body pointer missing or invalid");
#endif
    return p;}
std::string actorId(const discovery::Sampler& s,uint64_t a){auto p=ptr(s,a+0x1b8);auto n=read<uint32_t>(s,p-8);
#ifndef MUTANT_VBODY_BOUNDS
    need(n>0&&n<=64,"vehicle body id length invalid");
#endif
    std::string id(n,'\0');need(s.read(p,id.data(),n),"vehicle body id unreadable");return id;}
std::string state(const parked::UnitActor* a){
    if(!a)return "actor unknown, LOD unknown, entity unknown, source bits unknown";
    std::ostringstream o;o<<"actor 0x"<<std::hex<<a->actor;
    if(!a->readable)return o.str()+", LOD unknown, entity unknown, source bits unknown (unreadable)";
    o<<", LOD "<<std::dec<<a->lod<<", entity 0x"<<std::hex<<a->entity<<", reference 0x"<<a->reference<<", source bits 0x"<<a->flags<<", id '"<<a->id<<"'";
    // The save filter's other inputs (0x2f70020), bounded: live, release-pending and the carrier record at +0x140.
    const char* carrier=a->carrier.read==mod::vehicleextra::CarrierRead::Known?"known":
                        a->carrier.read==mod::vehicleextra::CarrierRead::Absent?"absent":"unknown";
    o<<", live "<<(a->live?"yes":"no")<<", release-pending "<<(a->releasePending.has_value()?(*a->releasePending?"yes":"no"):"unknown")
     <<", carrier "<<carrier;
    if(a->carrier.read==mod::vehicleextra::CarrierRead::Known)
        o<<" type "<<unsigned(a->carrier.type)<<" used 0x"<<std::hex<<a->carrier.usedRaw<<std::dec
         <<" used_f32 "<<a->carrier.used<<(a->carrier.usedPositive?" (>0)":" (not >0)");
    return o.str();
}
std::string field(const char* name,const char* offset,uint64_t value){
    std::ostringstream o;o<<name<<" "<<offset<<"=0x"<<std::hex<<value;return o.str();
}
// Spawn allocates this record before the body: bike type 4, truck type 3. The creator binds its +0x20
// entity reference and clears +0x8c bit 2. This is not evidence of a restored/saved vehicle on its own.
std::string pendingState(const discovery::Sampler& s,uint64_t a,uint64_t p,uint8_t kind,uint32_t flags){
#ifndef MUTANT_VBODY_STATE
    if(p<0x10000||p>=0x0000800000000000ull||(p&7))return "missing or invalid pending record";
    std::array<uint8_t,0xc8> storage{};
    if(!s.read(p,storage.data(),storage.size()))return "pending record unreadable";
    const auto type=read<uint8_t>(s,p);const auto count=read<uint32_t>(s,p+8),used=read<uint32_t>(s,p+0xc);
    const auto entity=read<uint64_t>(s,p+0x20);const auto owner=read<uint32_t>(s,p+0x38);
    const auto bits=read<uint8_t>(s,p+0x88);const auto pending=read<uint32_t>(s,p+0x8c);
    const auto variant=(flags>>22)&63;
    bool transform=true;for(size_t i=0;i<0x3c;++i)if(read<uint8_t>(s,p+0x40+i)!=read<uint8_t>(s,a+game::GameActor::Place+i))transform=false;
    if(type==(kind==ds::Motorbike?4:3)&&count==(kind==ds::Motorbike?(variant==8?44u:12u):266u)&&!used&&!entity
       &&owner==read<uint32_t>(s,a+game::GameActor::Id)&&bits==(kind==ds::Motorbike?(variant==8?0x28:0x20):0)&&pending==4&&transform)return {};
    std::ostringstream o;o<<field("type","state+0x0",type)<<", "<<field("count","state+0x8",count)
        <<", "<<field("used","state+0xc",used)<<", "<<field("entity reference","state+0x20",entity)
        <<", "<<field("actor id","state+0x38",owner)<<", "<<field("flags","state+0x88",bits)
        <<", "<<field("pending mask","state+0x8c",pending)<<", transform state+0x40 vs actor+0x28 "<<(transform?"matches":"differs");
    return o.str();
#else
    (void)s;(void)a;(void)p;(void)kind;(void)flags;return {};
#endif
}
}
std::string promote(const discovery::Sampler& s,const parked::Vehicle& v,const parked::UnitActor& observed,const Calls& f,const Log& log){
    try{
#ifndef MUTANT_VBODY_CALLS
        need(bool(f.resolve)&&bool(f.scene)&&bool(f.create)&&bool(f.promote),"vehicle body native calls missing");
#endif
#ifndef MUTANT_VBODY_SIGNATURE
        for(const auto& pin:fingerprintPins())need(codepins::differs(s,pin).empty(),"vehicle body instruction fingerprint differs");
#endif
#ifndef MUTANT_VBODY_IDENTITY
        need(v.kind==ds::Motorbike||v.kind==ds::Truck,"vehicle body kind unsupported");
#endif
        const mod::ImageBase b=s.base;const uint64_t a=observed.actor;
        const auto manager=ptr(s,b+game::VehicleManager::Slot),u=ptr(s,manager+(v.kind==ds::Motorbike?unitSlot(ds::Motorbike):unitSlot(ds::Truck)));
        const uint64_t unitTable=b+(v.kind==ds::Motorbike?game::DSVehicleMotorbikeGameActorUnit::Vtable:game::DSVehicleTruckGameActorUnit::Vtable),actorTable=b+(v.kind==ds::Motorbike?game::DSVehicleMotorbikeGameActor::Vtable:game::DSVehicleTruckGameActor::Vtable);
#ifndef MUTANT_VBODY_CLASS
        need(read<uint64_t>(s,u)==unitTable&&read<uint64_t>(s,a)==actorTable&&read<uint64_t>(s,a+game::GameActor::Unit)==u,"vehicle body unit/actor class or owner differs");
        need(read<uint64_t>(s,actorTable+0x100)==b+0x2f72cc0&&read<uint64_t>(s,actorTable+0x148)==b+(v.kind==ds::Motorbike?0x2f6c740:0x2f6c780)
             &&read<uint64_t>(s,unitTable+0xc0)==b+0x22f71e0&&read<uint64_t>(s,unitTable+0x118)==b+0x22f72d0,"vehicle body virtual call chain differs");
#else
        (void)unitTable;(void)actorTable;
#endif
        const auto count=read<uint32_t>(s,u+game::GameActorUnit::ActorCount);
#ifndef MUTANT_VBODY_BOUNDS
        need(count>0&&count<=512,"vehicle body pool count invalid");
#endif
        const auto array=ptr(s,u+game::GameActorUnit::Actors);bool member=false;
        for(uint32_t i=0;i<count;++i)if(read<uint64_t>(s,array+8ull*i)==a)member=true;
#ifndef MUTANT_VBODY_MEMBER
        need(member,"vehicle body actor no longer in the unit pool");
#else
        (void)member;
#endif
        const auto flags=read<uint32_t>(s,a+0x198),lod=read<uint32_t>(s,a+game::GameActor::Lod);
#ifndef MUTANT_VBODY_IDENTITY
        need(!v.id.empty()&&actorId(s,a)==v.id&&read<uint8_t>(s,a+game::GameActor::Live)&&!read<uint64_t>(s,a+game::GameActor::EntityWeak)&&lod<2
             &&(flags&0x80001800u)==0x1000&&((flags>>22)&63)!=7,"vehicle body id, live state, source, LOD or variant changed");
#else
        (void)lod;
#endif
        const auto locator=read<uint64_t>(s,a+game::GameActor::Locator),record=read<uint64_t>(s,a+0x140),parking=read<uint64_t>(s,a+0x148);
        const auto attachments=read<uint32_t>(s,a+0x160),attachmentId=read<uint32_t>(s,a+0x158);
        const auto release=read<uint8_t>(s,a+0x19e);
        const auto context=field("locator","actor+0x18",locator)+", "+field("state","actor+0x140",record)+", "
            +field("parking","actor+0x148",parking)+", "+field("attachments count","actor+0x160",attachments)+", "
            +field("attachment id","actor+0x158",attachmentId)+", "+field("release pending (mask 0x8)","actor+0x19e",release);
#ifndef MUTANT_VBODY_DIAGNOSTICS
        log("preconditions: "+context);
#endif
        const auto recordWhy=pendingState(s,a,record,v.kind,flags);
        std::string unsafe;
        auto reject=[&](bool bad,const std::string& detail){if(bad){if(!unsafe.empty())unsafe+="; ";unsafe+=detail;}};
        reject(locator,field("locator","actor+0x18",locator));
        reject(!recordWhy.empty(),field("state","actor+0x140",record)+" ("+recordWhy+")");
        reject(parking,field("parking","actor+0x148",parking));
        reject(attachments,field("attachments count","actor+0x160",attachments));
        reject(attachmentId!=0x1fffff,field("attachment id","actor+0x158",attachmentId));
        reject(release&8,field("release pending (mask 0x8)","actor+0x19e",release));
#ifndef MUTANT_VBODY_CONTEXT
        if(!unsafe.empty())throw std::runtime_error("vehicle body unsafe preconditions: "+unsafe);
#endif
        log("state actor+0x140 accepted: matching unbound pending body record (state+0x8c=0x4)");
        double distance=0;for(size_t k=0;k<3;++k){auto p=read<double>(s,a+game::GameActor::Place+8*k);distance+=(p-v.at.position[k])*(p-v.at.position[k]);}
#ifndef MUTANT_VBODY_PLACE
        need(std::isfinite(distance)&&distance<=parked::ArrivalMetres*parked::ArrivalMetres,"vehicle body moved away from the request");
#endif
        const auto res=ptr(s,u+game::GameActorUnit::Resource),ref=ptr(s,res+0x38);
        // ResolveReference dereferences this header, then the loaded object's +0x20. Never call it on an absent header.
        const auto owner=ptr(s,ref);const auto tagged=read<uint64_t>(s,ref+8);
#ifndef MUTANT_VBODY_RESOURCE
        need((tagged&(1ull<<59))&&read<uint64_t>(s,owner+0x20),"vehicle body DefaultSpecificData not loaded");
#else
        (void)tagged;
#endif
        const auto loaded=ptr(s,owner+0x20);
        // The resolver temporarily touches the resource's reference count. Establish readable storage before entering it.
        std::array<uint8_t,0x40> storage{};need(s.read(loaded,storage.data(),storage.size()),"vehicle body loaded resource unreadable");
        const auto data=f.resolve(res+0x38);need(data>=0x10000&&!(data&7),"vehicle body DefaultSpecificData unresolved");
#ifndef MUTANT_VBODY_RESOURCE
        need(data==read<uint64_t>(s,owner+0x20),"vehicle body DefaultSpecificData changed while resolving");
#endif
        const auto entityResource=ptr(s,data+0x38);
#ifndef MUTANT_VBODY_RESOURCE
        need(read<uint64_t>(s,entityResource)==b+(v.kind==ds::Motorbike?0x3e246b8:0x3e266b8),"vehicle body EntityResource class differs");
#endif
        const auto sceneManager=ptr(s,b+game::GameModule::Slot);const auto current=f.scene(sceneManager),actorScene=read<uint16_t>(s,a+0x1a4);
#ifndef MUTANT_VBODY_SCENE
        need(current!=0xffff&&current==actorScene,"vehicle body scene differs or unavailable");
#endif
        std::ostringstream o;o<<"resources ready: unit 0x"<<std::hex<<u<<", DefaultSpecificData 0x"<<data<<", EntityResource 0x"<<entityResource<<", source bits 0x"<<flags<<std::dec<<", scene "<<current<<"/"<<actorScene;
        log(o.str());log("calling UNVERIFIED actor body creator RVA 0x2f68b70 once");
        f.create(a);
        const auto createdRef=read<uint64_t>(s,a+game::GameActor::EntityWeak);bool created=false;
        if(createdRef>=0x10020&&!(createdRef&7)){const auto e=createdRef-game::WeakPtrRTTITarget::Bias;
            created=read<uint64_t>(s,e)==b+(v.kind==ds::Motorbike?game::DSVehicleMotorbike::Vtable:game::DSVehicleTruck::Vtable)&&read<uint64_t>(s,e+0x8a8)==a&&read<uint64_t>(s,e+0x898)==a+0xb0;}
        std::ostringstream made;made<<"creator returned: LOD "<<read<uint32_t>(s,a+game::GameActor::Lod)<<", reference 0x"<<std::hex<<createdRef
            <<", entity 0x"<<(createdRef>=0x10020?createdRef-game::WeakPtrRTTITarget::Bias:0)<<", source bits 0x"<<read<uint32_t>(s,a+0x198)<<", typed body/back-links "<<(created?"yes":"no");log(made.str());
        // The native +0x100 returns true even on failed creation; invoking its wrapper then would publish LOD 2 with
        // a null body. Enter the wrapper only AFTER the creator published a typed, linked entity.
#ifndef MUTANT_VBODY_CREATE
        need(created,"vehicle body creator returned without a typed, linked body; LOD promotion refused; no retry");
#endif
        log("calling UNVERIFIED native LOD promotion RVA 0x22f6e90 once; body already linked");
        f.promote(a);
        // Do not treat the wrapper's LOD write as success: the vehicle's +0x100 returns true even if creation failed.
        const auto afterLod=read<uint32_t>(s,a+game::GameActor::Lod),afterFlags=read<uint32_t>(s,a+0x198);const auto refAfter=read<uint64_t>(s,a+game::GameActor::EntityWeak);
        bool linked=false;uint64_t entity=0;
        if(refAfter>=0x10020&&!(refAfter&7)){entity=refAfter-game::WeakPtrRTTITarget::Bias;
            linked=read<uint64_t>(s,entity)==b+(v.kind==ds::Motorbike?game::DSVehicleMotorbike::Vtable:game::DSVehicleTruck::Vtable)&&read<uint64_t>(s,entity+0x8a8)==a&&read<uint64_t>(s,entity+0x898)==a+0xb0;}
        std::ostringstream after;after<<"returned: LOD "<<afterLod<<", entity 0x"<<std::hex<<entity<<", reference 0x"<<refAfter<<", source bits 0x"<<afterFlags<<", typed body/back-links "<<(linked?"yes":"no");log(after.str());
#ifndef MUTANT_VBODY_READBACK
        need(linked&&afterLod==2,"vehicle body promotion returned without LOD 2 and a typed, linked body; no retry");
#endif
        return {};
    }catch(const std::exception& e){return e.what();}
}
static_assert(ActorLive==game::GameActor::Live&&ActorLod==game::GameActor::Lod,"the actor's live byte and LOD");
bool promoteByHand(const std::string& build){
#ifndef MUTANT_VBODY_PROMOTE_PINNED
    return build=="xbox";
#else
    (void)build;return false;
#endif
}
Calls nativeCalls(mod::ImageBase b){
#ifdef _WIN32
    Calls c{reinterpret_cast<uint64_t(*)(uint64_t)>(b+Resolve),reinterpret_cast<uint16_t(*)(uint64_t)>(b+game::GameModule::AreaId),
            reinterpret_cast<void(*)(uint64_t)>(b+Create),reinterpret_cast<void(*)(uint64_t)>(b+Promote)};
    // The Xbox build has no Promote function (inlined): its steps by hand, the actor's own vt+0x100 (checked by promote()
    // to be the vehicle actor's 0x2f72cc0) called with 0 as the game's inlined copy does.
    if(promoteByHand(b.map()&&b.map()->name?b.map()->name:""))
        c.promote=[](uint64_t a){promoteLod(a,[](uint64_t actor){
            const uint64_t vt=*reinterpret_cast<const uint64_t*>(actor);
            return reinterpret_cast<uint8_t(*)(uint64_t,uint64_t)>(*reinterpret_cast<const uint64_t*>(vt+ActorCreateBody))(actor,0)!=0;});};
    return c;
#else
    (void)b;return {};
#endif
}
void Probe::step(uint64_t now,const Gate& g,const parked::Api& api,const Log& log){
    if(done_)return;
    const uint64_t elapsed=now>=since_?now-since_:DurationMs;
#ifndef MUTANT_VBODY_PERIOD
    if(now<next_&&elapsed<DurationMs)return;
#endif
    next_=now+PeriodMs;
    auto say=[&](const std::string& t){log("VEHICLEBODY "+vehicle_.id+" t="+std::to_string(elapsed/1000)+"s "+t);};
    std::string why=gate(g);
    if(!why.empty()&&!attempted_){attempted_=true;say("refused: "+why+"; promotion cancelled");}
    auto actors=api.unitActors?api.unitActors(vehicle_.kind):std::vector<parked::UnitActor>{};
    const parked::UnitActor* found=nullptr;unsigned matches=0;
    for(auto& a:actors){
#ifndef MUTANT_VBODY_OWNED
        if(before_.count(a.actor)||a.id!=vehicle_.id)continue;
#endif
        if(actor_&&a.actor!=actor_)continue;
        double d=0;for(size_t k=0;k<3;++k)d+=(a.at[k]-vehicle_.at.position[k])*(a.at[k]-vehicle_.at.position[k]);
        if(!actor_&&(!std::isfinite(d)||d>parked::ArrivalMetres*parked::ArrivalMetres))continue;
        found=&a;++matches;
    }
    if(matches!=1)found=nullptr;
    if(found)actor_=found->actor;
    say("sample: "+state(found));
    if(found&&!attempted_&&elapsed<DurationMs){
        if(!found->readable){say("refused: actor fields unreadable");attempted_=true;}
        else if(found->entity){attempted_=true;say("body already present; no promotion");}
        else {
#ifndef MUTANT_VBODY_ONCE
            attempted_=true;
#endif
            if(found->lod>=2||(found->flags&0x80001800u)!=0x1000)say("refused: actor LOD/source not eligible");
            else if(!api.promote)say("refused: native promotion unavailable");
            else {why=api.promote(vehicle_,*found,say);say(why.empty()?"promotion sequence returned; rendering/driving unknown":"refused: "+why);
                // Re-read immediately after the call, as well as on the following one-second samples.
                auto after=api.unitActors(vehicle_.kind);const parked::UnitActor* same=nullptr;
                for(auto& a:after)if(a.actor==found->actor&&a.id==vehicle_.id)same=&a;
                say("readback: "+state(same));}
        }
    }
#ifndef MUTANT_VBODY_DEADLINE
    if(elapsed>=DurationMs){done_=true;say("observation complete (20 s); no further promotion");}
#endif
}
}
