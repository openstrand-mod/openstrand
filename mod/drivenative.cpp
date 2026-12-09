#include "drivenative.h"
#include "codepatch.h"
#include "codepins.h"
#include "drivepins.h"
#include "gamelayout.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
// The game's calls of the driven follower (drivenative.h). Static research and the call recipes are Stranded Together's
// (TrollTaylor/stranded-together@937adbe native/mod/vehicle_drive.cpp); every address and byte table was checked here against the
// pinned executable and the RE atlas (mod/game_offsets.md, "Driven follower of a remote vehicle"). Not run in a game yet.
namespace mod::drivenative {
#ifndef _WIN32
Api nativeApi(discovery::Sampler&){throw std::runtime_error("the driven follower's game calls need Windows");}
#else
namespace {
constexpr uint64_t CtlCtor=0x2f51c60,CtlAttach=0x2f5a590,CtlEngine=0x2f5a310,CtlDetach=0x2f5a3d0,CtlDtor=0x2f521f0;
constexpr uint64_t InVtable=0x3e229b8,InReset=0x2f54440,SetDriverBike=0x2f7c4c0,SetDriverTruck=0x2f7c310,SetController=0x2f80310;
constexpr uint64_t CompLookup=0x22b2a60,DriveCompKey=0x4b35d30,HandleAddRef=0x191c790,HandleRelease=0x191c810;
constexpr uint64_t SetVel=0x1c34330,PhysSys=0x578c140,FirstInst=0x234dcd0,Teleport=0x2f7ca20;
// the vehicle entity
constexpr uint64_t HasDriver=0x63c,RideState=0x4cc,Input=0x528,DriverId=0x8b0,ActorRef=0x314,Npc408=0x408,Npc898=0x898;
constexpr uint32_t NoActor=0x1fffff;
// the controller block: 0x2000 bytes of the mod's own memory
constexpr size_t BlockSize=0x2000,InBufOff=0x1800,InputOff=0x30;
constexpr uint32_t Magic=0x31445453u;   // "STD1": ours, so a stray reset never reads garbage
struct InBuf {
    uint32_t magic;
    volatile LONG seq;
    volatile LONG on;
    volatile LONG calls;
    alignas(8) uint8_t data[drivefollow::InputBytes];
};
static_assert(InBufOff+sizeof(InBuf)<BlockSize,"input buffer inside the block");
InBuf* bufOf(uint64_t block){return reinterpret_cast<InBuf*>(block+InBufOff);}
uint64_t g_inReset=0;
uint64_t g_vtCopy[24]={};   // [0] the RTTI slot (vtable - 8), [1..] the slots: slot +0x08 (g_vtCopy[2]) is InUpdate
// Runs wherever the vehicle updates: the game's own reset, then the fed bytes over +0x08..+0x37 through the sequence lock.
void InUpdate(uint64_t in,float dt){
    reinterpret_cast<void(*)(uint64_t,float)>(g_inReset)(in,dt);
    InBuf* b=bufOf(in-InputOff);
    if(b->magic!=Magic)return;
    InterlockedIncrement(&b->calls);
    if(!b->on)return;
    alignas(8) uint8_t tmp[drivefollow::InputBytes];
    for(int k=0;k<4;++k){
        const LONG s1=b->seq;
        if(s1&1){YieldProcessor();continue;}
        MemoryBarrier();
        std::memcpy(tmp,b->data,sizeof tmp);
        MemoryBarrier();
        if(b->seq==s1){std::memcpy(reinterpret_cast<void*>(in+8),tmp,sizeof tmp);return;}
    }
}
void writeInputs(uint64_t block,const drivefollow::Inputs& in){
    InBuf* b=bufOf(block);
    InterlockedIncrement(&b->seq);MemoryBarrier();
    std::memcpy(b->data,in.bytes.data(),in.bytes.size());
    MemoryBarrier();InterlockedIncrement(&b->seq);
    b->on=1;
}
struct Slot { uint64_t entity=0,block=0;uint8_t kind=0;bool lite=false,pre408=true,pre48=true,leaked=false;uint64_t bodyId=0,motion=0;uint32_t id=0; };
bool q(const discovery::Sampler& s,uint64_t a,uint64_t& v){return s.read(a,&v,8);}
void rotByQuat(const float (&qt)[4],const float (&v)[3],float (&o)[3]){
    const double qx=qt[0],qy=qt[1],qz=qt[2],qw=qt[3];
    const double d=qx*v[0]+qy*v[1]+qz*v[2];
    const double cx=qy*v[2]-qz*v[1],cy=qz*v[0]-qx*v[2],cz=qx*v[1]-qy*v[0];
    const double s=2*qw*qw-1;
    o[0]=float(2*d*qx+s*v[0]+2*qw*cx);o[1]=float(2*d*qy+s*v[1]+2*qw*cy);o[2]=float(2*d*qz+s*v[2]+2*qw*cz);
}
}
Api nativeApi(discovery::Sampler& s){
    static codepins::Once ctlOnce,liteOnce,npcOnce,bodyOnce,teleOnce;
    ctlOnce.require(s,drivepins::controller(),"driven follower controller");
    teleOnce.require(s,drivepins::teleport(),"driven follower teleport");
    Api api;
    api.litePinned=liteOnce.verify(s,drivepins::lite()).empty();
    api.npcPinned=npcOnce.verify(s,drivepins::npcBits()).empty();
    api.bodyPinned=bodyOnce.verify(s,drivepins::body()).empty();
    const uint64_t b=s.base;
    // structural: the input object's vtable slots, the vehicles' SetDriver slots and the physics system global
    uint64_t g=0;
    const uint64_t want[5]={0x2f52570,InReset,0x2f5a950,0x2f6f470,0x2f6a990};
    for(unsigned i=0;i<5;++i)if(!q(s,b+InVtable+8*i,g)||g!=b+want[i])throw std::runtime_error("the input object's vtable differs from the pinned build");
    if(!q(s,b+game::DSVehicleMotorbike::Vtable+0x110,g)||g!=b+SetDriverBike||!q(s,b+game::DSVehicleTruck::Vtable+0x110,g)||g!=b+SetDriverTruck)
        throw std::runtime_error("the vehicles' SetDriver slot differs from the pinned build");
    if(!s.read(b+InVtable-8,g_vtCopy,sizeof g_vtCopy))throw std::runtime_error("the input vtable is not readable");
    g_inReset=b+InReset;g_vtCopy[2]=reinterpret_cast<uint64_t>(&InUpdate);
    auto* sp=&s;
    auto kindVtable=[b](uint8_t kind)->uint64_t{return kind==ds::Motorbike?b+game::DSVehicleMotorbike::Vtable:kind==ds::Truck?b+game::DSVehicleTruck::Vtable:0;};
    auto slots=std::make_shared<std::vector<Slot>>();
    slots->emplace_back();   // handle 0 is never given
    auto slotOf=[slots](int h)->Slot*{return h>0&&size_t(h)<slots->size()&&(*slots)[size_t(h)].block?&(*slots)[size_t(h)]:nullptr;};
    api.alive=[sp,kindVtable](uint64_t e,uint8_t kind){uint64_t v=0;return e&&kindVtable(kind)&&q(*sp,e,v)&&v==kindVtable(kind);};
    api.pose=[sp](uint64_t e)->std::optional<Transform>{
        if(!e)return std::nullopt;
        uint8_t a[game::Entity::TransformSize],c[game::Entity::TransformSize];
        if(!sp->read(e+game::Entity::Position,a,sizeof a)||!sp->read(e+game::Entity::Position,c,sizeof c)||std::memcmp(a,c,sizeof a))return std::nullopt;
        Transform t;std::memcpy(t.position.data(),a,24);std::memcpy(t.rotation.data(),a+24,36);
        for(double v:t.position)if(!std::isfinite(v)||std::fabs(v)>1e7)return std::nullopt;
        for(float v:t.rotation)if(!std::isfinite(v)||std::fabs(v)>1.5f)return std::nullopt;
        return t;};
    api.teleport=[sp,kindVtable,b](uint64_t e,const Transform& t){
        uint64_t v=0;if(!e||!q(*sp,e,v)||(v!=kindVtable(ds::Motorbike)&&v!=kindVtable(ds::Truck)))return false;
        for(double x:t.position)if(!std::isfinite(x))return false;
        reinterpret_cast<void(*)(uint64_t,const Transform*,uint8_t,uint8_t)>(b+Teleport)(e,&t,0,0);
        return true;};
    // The chassis body of a vehicle entity: its id and motion record (cached in the slot, re-checked on each read).
    auto findBody=[sp,b](uint64_t e,uint32_t& id,uint64_t& motion)->bool{
        int idx=-1;const uint64_t inst=reinterpret_cast<uint64_t(*)(uint64_t,int*)>(b+FirstInst)(e,&idx);
        auto inImage=[&](uint64_t p){for(auto& sec:sp->sections)if(p>=sec.address&&p-sec.address<sec.size)return true;return false;};
        auto inText=[&](uint64_t p){for(auto& sec:sp->sections)if(sec.executable&&p>=sec.address&&p-sec.address<sec.size)return true;return false;};
        uint64_t vt=0,act=0;
        if(!inst||!q(*sp,inst,vt)||!inImage(vt)||!q(*sp,vt+0xe0,act)||!inText(act))return false;
        uint8_t db=1;
        if(!sp->read(inst+0xdb,&db,1)||db!=0||!sp->read(inst+0x90,&id,4)||(id&0xffffffu)==0xffffffu)return false;
        uint64_t sys=0,w=0,bodies=0,motions=0;
        if(!q(*sp,b+PhysSys,sys)||!sys||!q(*sp,sys+0x20,w)||!w||!q(*sp,w+0x28,bodies)||!q(*sp,w+0x158,motions)||!bodies||!motions)return false;
        const uint64_t rec=bodies+uint64_t(id&0xffffffu)*0xb0;
        uint32_t bid=0,fl=0,mi=0;
        if(!sp->read(rec+0x70,&bid,4)||bid!=id||!sp->read(rec+0x44,&fl,4)||!(fl&2u)||!sp->read(rec+0x40,&mi,4)||mi>(1u<<20))return false;
        motion=motions+uint64_t(mi)*0x80;return true;};
    // lin / ang world of a motion record, read twice and equal, finite and plausible
    auto readMotion=[sp](uint64_t motion,Body& out)->bool{
        float m1[20],m2[20];
        if(!motion||!sp->read(motion+0x10,m1,sizeof m1)||!sp->read(motion+0x10,m2,sizeof m2)||std::memcmp(m1,m2,sizeof m1))return false;
        for(float x:m1)if(!std::isfinite(x))return false;
        const float qt[4]={m1[0],m1[1],m1[2],m1[3]};
        const double qn=double(qt[0])*qt[0]+double(qt[1])*qt[1]+double(qt[2])*qt[2]+double(qt[3])*qt[3];
        if(qn<0.9||qn>1.1)return false;
        const float al[3]={m1[16],m1[17],m1[18]};float aw[3];
        for(int i=0;i<3;++i){out.vel[size_t(i)]=m1[12+i];if(std::fabs(m1[12+i])>150.0f||std::fabs(al[i])>100.0f)return false;}
        rotByQuat(qt,al,aw);for(int i=0;i<3;++i)out.ang[size_t(i)]=aw[size_t(i)];
        return true;};
    api.attach=[=](uint64_t e,uint8_t kind,std::string& why)->int{
        why.clear();
        uint64_t vt=0;
        if(!kindVtable(kind)||!q(*sp,e,vt)||vt!=kindVtable(kind)){why="not a vehicle of that kind";return 0;}
        uint64_t sd=0;
        if(!q(*sp,vt+0x110,sd)||(sd!=b+SetDriverBike&&sd!=b+SetDriverTruck)){why="the vehicle's SetDriver differs";return 0;}
        int32_t has=0,st=0;
        if(!sp->read(e+HasDriver,&has,4)||!sp->read(e+RideState,&st,4)||has!=0||st==5){why="somebody holds the seat, or it is broken";return 0;}
        // Attach calls into the vehicle's AI drive component unchecked (0x242d660, then [+0x30]): only a vehicle whose component holds
        // a route source takes the full Attach; one without it takes the lite one, or none.
        const uint64_t comp=reinterpret_cast<uint64_t(*)(uint64_t,uint64_t)>(b+CompLookup)(e+0x90,b+DriveCompKey);
        bool full=false;
        if(comp){
            uint64_t r78=0,r88=0,q30=0;uint8_t b98=0;
            if(!q(*sp,comp+0x78,r78)||!sp->read(comp+0x98,&b98,1)||!q(*sp,comp+0x88,r88)){why="the drive component is not readable";return 0;}
            const uint64_t src=r78?comp+0x50:b98?r88:0;
            full=src&&q(*sp,src+0x30,q30);
        }
        if(!full&&!api.litePinned){why="no AI drive component and the lite attach is not pinned";return 0;}
        Slot sl;sl.entity=e;sl.kind=kind;sl.lite=!full;
        {uint8_t b408=0;uint32_t f48=0;uint64_t s898=0;q(*sp,e+Npc898,s898);   // the NPC bits before ours: only those it sets are cleared later
         sl.pre408=sp->read(e+Npc408,&b408,1)?(b408&0x10)!=0:true;sl.pre48=s898&&sp->read(s898+0x48,&f48,4)?(f48&2)!=0:true;}
        auto* blk=codepatch::dataPages(BlockSize);
        if(!blk){why="no memory for the controller";return 0;}
        const uint64_t block=reinterpret_cast<uint64_t>(blk);
        InBuf* ib=bufOf(block);ib->magic=Magic;ib->on=0;
        reinterpret_cast<void*(*)(void*)>(b+CtlCtor)(blk);
        uint32_t id=NoActor;bool ok=false;
        if(full){ok=reinterpret_cast<uint8_t(*)(void*,uint64_t,uint32_t*)>(b+CtlAttach)(blk,e,&id)!=0;}
        else{
            // Attach without its route part, as Attach writes it before that part (the pinned lite sites)
            const uint64_t setDriver=sd;
            ok=reinterpret_cast<uint8_t(*)(uint64_t,uint32_t*,uint8_t,uint8_t)>(setDriver)(e,&id,1,0)!=0;
            if(ok){
                auto* handle=reinterpret_cast<uint64_t*>(blk);
                if(*handle!=e+0x20){reinterpret_cast<void(*)(void*)>(b+HandleRelease)(handle);*handle=e+0x20;reinterpret_cast<void(*)(void*)>(b+HandleAddRef)(handle);}
                reinterpret_cast<void(*)(uint64_t,uint64_t)>(b+SetController)(e,block+InputOff);
                *reinterpret_cast<uint64_t*>(block+0x100)=0;
                uint32_t actor=0;sp->read(e+ActorRef,&actor,4);
                *reinterpret_cast<uint32_t*>(block+0x1c)=actor;*reinterpret_cast<uint32_t*>(block+0x18)=2;*reinterpret_cast<uint32_t*>(block+0x20)=id;
                *reinterpret_cast<uint8_t*>(block+InputOff+0x38)=0;   // the vehicle feeds the inputs only while this is 0 (0x2f8da1b)
            }
        }
        if(!ok){reinterpret_cast<void(*)(void*)>(b+CtlDtor)(blk);codepatch::releasePages(blk);why="the controller refused the attach";return 0;}
        reinterpret_cast<void(*)(void*,uint8_t)>(b+CtlEngine)(blk,1);
        const uint64_t in=block+InputOff;uint64_t cur=0,seat=0;
        const bool vtOk=q(*sp,in,cur)&&cur==b+InVtable;
        if(vtOk)*reinterpret_cast<uint64_t*>(in)=reinterpret_cast<uint64_t>(&g_vtCopy[1]);
        writeInputs(block,drivefollow::idleInputs());
        const bool seatOk=q(*sp,e+Input,seat)&&seat==in;
        if(!vtOk||!seatOk){
            why="the input object is not as expected";
            // let go the way a detach does, then report the failure
            ib->on=0;if(vtOk)*reinterpret_cast<uint64_t*>(in)=b+InVtable;
            reinterpret_cast<void(*)(void*,uint8_t)>(b+CtlEngine)(blk,0);reinterpret_cast<void(*)(void*)>(b+CtlDetach)(blk);reinterpret_cast<void(*)(void*)>(b+CtlDtor)(blk);
            codepatch::releasePages(blk);return 0;}
        sl.block=block;sl.id=id;
        slots->push_back(sl);return int(slots->size()-1);};
    api.feed=[slotOf](int h,const drivefollow::Inputs& in){if(auto* sl=slotOf(h))if(in.valid)writeInputs(sl->block,in);};
    api.steer=[slotOf](int h)->double{auto* sl=slotOf(h);if(!sl)return 0;float f=0;std::memcpy(&f,reinterpret_cast<const void*>(sl->block+InputOff+0x0c),4);return std::isfinite(f)?f:0;};
    api.inputUpdates=[slotOf](int h)->uint64_t{auto* sl=slotOf(h);return sl?uint64_t(bufOf(sl->block)->calls):0;};
    api.body=[=](int h)->std::optional<Body>{
        auto* sl=slotOf(h);if(!sl||!api.bodyPinned)return std::nullopt;
        uint32_t id=0;uint64_t motion=0;
        if(!findBody(sl->entity,id,motion))return std::nullopt;
        sl->id=id;sl->motion=motion;Body out;if(!readMotion(motion,out))return std::nullopt;return out;};
    api.setVelocity=[=](int h,const std::array<float,3>& v,double wz){
        auto* sl=slotOf(h);if(!sl||!api.bodyPinned)return false;
        uint32_t id=0;uint64_t motion=0;Body cur;
        if(!findBody(sl->entity,id,motion)||!readMotion(motion,cur))return false;
        const float lin[3]={v[0],v[1],v[2]};const float ang[3]={cur.ang[0],cur.ang[1],float(wz)};
        for(float x:lin)if(!std::isfinite(x)||std::fabs(x)>150.0f)return false;
        reinterpret_cast<void(*)(uint32_t,const float*,const float*)>(b+SetVel)(id,lin,ang);
        return true;};
    api.detach=[=](int h,bool live){
        auto* sl=slotOf(h);if(!sl)return;
        InBuf* ib=bufOf(sl->block);ib->on=0;
        const uint64_t in=sl->block+InputOff,e=sl->entity;uint64_t cur=0;
        if(q(*sp,in,cur)&&cur==reinterpret_cast<uint64_t>(&g_vtCopy[1]))*reinterpret_cast<uint64_t*>(in)=b+InVtable;
        // The game's Detach and dtor only on a vehicle still alive (a world being torn down, an entity streamed out): otherwise the block
        // stays allocated with its inputs off, never freed under a reference we cannot see.
        if(!live){sl->leaked=true;sl->entity=0;sl->block=0;return;}
        void* blk=reinterpret_cast<void*>(sl->block);
        reinterpret_cast<void(*)(void*,uint8_t)>(b+CtlEngine)(blk,0);reinterpret_cast<void(*)(void*)>(b+CtlDetach)(blk);reinterpret_cast<void(*)(void*)>(b+CtlDtor)(blk);
        if(api.npcPinned){   // the NPC-driven bits SetDriver set, as the game's own get-off clears them (only on a vehicle nobody drives)
            int32_t has=0;uint32_t drv=0;
            if(sp->read(e+HasDriver,&has,4)&&has==0&&sp->read(e+DriverId,&drv,4)&&drv==NoActor){
                uint8_t b408=0;uint32_t f48=0;uint64_t s898=0;
                if(sp->read(e+Npc408,&b408,1)&&(b408&0x10)&&!sl->pre408)__sync_fetch_and_and(reinterpret_cast<volatile uint8_t*>(e+Npc408),uint8_t(~0x10u));
                if(q(*sp,e+Npc898,s898)&&s898&&sp->read(s898+0x48,&f48,4)&&(f48&2)&&!sl->pre48)__sync_fetch_and_and(reinterpret_cast<volatile uint32_t*>(s898+0x48),~2u);
            }
        }
        codepatch::releasePages(blk);sl->block=0;sl->entity=0;};
    api.own=[=](uint64_t e)->std::optional<Own>{
        // the local porter's own vehicle: the 48 input bytes [vehicle+0x528]+0x08.. read twice and equal, and the chassis velocities
        uint64_t ptr=0;if(!e||!q(*sp,e+Input,ptr)||!ptr)return std::nullopt;
        Own o;uint8_t a[drivefollow::InputBytes],c[drivefollow::InputBytes];
        if(!sp->read(ptr+8,a,sizeof a)||!sp->read(ptr+8,c,sizeof c)||std::memcmp(a,c,sizeof a))return std::nullopt;
        std::memcpy(o.inputs.bytes.data(),a,sizeof a);o.inputs.bytes[47]=0;o.inputs.valid=drivefollow::inputsOk(o.inputs);
        if(!o.inputs.valid)return std::nullopt;
        if(api.bodyPinned){uint32_t id=0;uint64_t motion=0;Body bd;if(findBody(e,id,motion)&&readMotion(motion,bd))o.body=bd;}
        return o;};
    return api;
}
#endif
}
