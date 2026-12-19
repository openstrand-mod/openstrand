#include "entityspawn.h"
#include "codepins.h"
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::entityspawn {
#ifdef _WIN32
namespace {
bool q(const discovery::Sampler& s,uint64_t a,uint64_t& v){v=0;return a&&a<0x800000000000ULL&&s.read(a,&v,8);}
}
#endif
Api nativeApi(discovery::Sampler& s,std::function<uint64_t()> porter,std::function<void(const std::string&)> log,const char* tag){
#ifndef _WIN32
    (void)s;(void)porter;(void)log;(void)tag;throw std::runtime_error("native entity spawner requires Windows");
#else
    // Every address was checked against the executable and in the RE atlas (game_offsets.md, "Held items and weapons on
    // other players' bodies"). The calls run without a guard (no structured exceptions here), so every pointer a call reads
    // is checked first.
    // Xbox (docs/design/xbox.md): start spawner, reference copy and register are the same functions with other registers
    // (the same +0x16a/+0x150/+0x18 spawner fields, the same streaming manager +0x68 lock and +0xa0 table).
    static const codepins::Table entries={
        {"create spawner",0x2380870,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x41,0x56,0x48,0x83,0xec,0x30,0x33,0xc0,0x48,0x8b,0xd9,0x48}},
        {"start spawner",0x237df80,{0x4c,0x8b,0xdc,0x53,0x41,0x56,0x48,0x83,0xec,0x58,0x48,0x8b,0x05,0x9f,0x30,0xbe,0x02,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x38,0x80,0xb9,0x6a,0x01,0x00,0x00,0x00},
            {{"xbox",{0x4c,0x8b,0xdc,0x57,0x41,0x57,0x48,0x83,0xec,0x58,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x30,0x80,0xb9,0x6a,0x01,0x00,0x00,0x00}}}},
        {"realize spawner",0x2375ba0,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0xc2,0xbc,0xff,0xff,0x48,0x8b,0x8b,0x70,0x01,0x00,0x00,0x33,0xd2,0x48,0x85,0xc9,0x48,0x8d,0x41,0xe0,0x48,0x0f}},
        {"cancel spawner",0x2372cb0,{0x40,0x57,0x48,0x83,0xec,0x30,0x80,0xb9,0x69,0x01,0x00,0x00,0x00,0x48,0x8b,0xf9,0x0f,0x85,0x25,0x01,0x00,0x00,0x48,0x8b,0x81,0x50,0x01,0x00,0x00,0x48,0x85,0xc0}},
        {"remove entity",0x235b8f0,{0x48,0x8b,0xd1,0x45,0x33,0xc9,0x48,0x8b,0x0d,0x73,0x95,0x86,0x05,0x45,0x33,0xc0,0x48,0x8b,0x01,0x48,0xff,0x60,0x20}},
        {"string constructor",0x190aa00,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0xc7,0x01,0x00,0x00,0x00,0x00}},
        {"string destructor",0x190ad20,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x19,0x48,0x8d,0x05,0x70,0x7f,0xc5,0x02,0x48,0x83,0xeb,0x10,0x48,0x3b,0xd8,0x74,0x27,0xb8,0xff,0xff,0xff,0xff,0xf0,0x0f}},
        {"streaming reference copy",0x1ddb460,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x7c,0x24,0x18,0x41,0x56,0x48,0x83,0xec,0x20,0x48,0x8b,0x02,0x4c,0x8b,0xf2,0x48,0x8b,0xd9,0x48,0x8b,0x38,0x48,0x8b,0x01,0x48},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x02,0x48,0x8b,0xf2,0x48,0x8b,0xd9,0x48,0x8b,0x38,0x48,0x8b,0x01,0x48,0x39}}}},
        {"streaming register",0x1de3f30,{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x50,0x48,0x8d,0x59,0x68,0x48,0x8b,0xe9,0x48,0x8b,0xcb,0x4d,0x8b},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x50,0x48,0x8d,0x59,0x68,0x4c,0x8b,0xe9,0x48,0x8b,0xcb,0x49,0x8b}}}},
        {"spawner constructor vtable",0x236cfce,{0x48,0x8d,0x05,-1,-1,-1,-1,0x44,0x89,0x71,0x18}},
        {"spawner constructor copies the reference",0x236d15c,{0x48,0x8d,0x8b,0x88,0x01,0x00,0x00,0xe8}},
    };
    static codepins::Once checkedPins;checkedPins.require(s,entries,"entity spawner functions");
    constexpr uint64_t WorldGlobal=game::World::Slot;
    {   // the spawner constructor's vtable store and the world global the removal reads
        // decoded where the instruction is in the running build (codepins.h reaches): a mapped build moves the rel32
        if(!codepins::reaches(s,"spawner constructor vtable",SpawnerCtorStore,3,7,SpawnerVtable).empty())throw std::runtime_error("entity spawner functions: the spawner constructor stores another vtable");
        if(!codepins::reaches(s,"removal world global",bosstrap::leave::RemoveEntity+6,3,7,WorldGlobal).empty())throw std::runtime_error("entity spawner functions: the removal reads another world global");
    }
    using CreateFn=void*(*)(void**,const void*,void*,void*,const void*);using SpawnerFn=void(*)(void*,void*);using RealizeFn=void*(*)(void*);
    using EntityFn=void(*)(void*);using StrCtorFn=void(*)(void*,const char*);using StrDtorFn=void(*)(void*);
    auto create=reinterpret_cast<CreateFn>(s.base+CreateSpawner);auto start=reinterpret_cast<SpawnerFn>(s.base+StartSpawner);auto realize=reinterpret_cast<RealizeFn>(s.base+RealizeSpawner);
    auto cancel=reinterpret_cast<EntityFn>(s.base+CancelSpawner);auto removeEntity=reinterpret_cast<EntityFn>(s.base+bosstrap::leave::RemoveEntity);
    auto strCtor=reinterpret_cast<StrCtorFn>(s.base+StrCtor);auto strDtor=reinterpret_cast<StrDtorFn>(s.base+StrDtor);
    auto* sp=&s;
    const std::string name=tag?tag:"HELD";
    struct Made {bool realized=false;uint64_t entity=0,vtable=0,resourceRef=0;};
    auto made=std::make_shared<std::map<uint64_t,Made>>();   // by token (the spawner)
    auto say=[log](const std::string& row){if(log)log(row);};
    auto identity=[sp,made](uint64_t e){
        if(!e)return false;
        for(auto& [t,m]:*made)if(m.entity==e){uint64_t v=0,r=0;return q(*sp,e,v)&&v==m.vtable&&q(*sp,e+ResourceRef,r)&&r==m.resourceRef;}
        return false;};
    Api a;
    a.begin=[sp,porter,made,create,start,strCtor,strDtor](const char* path,const uint8_t* guid,const puppet::Transform& at)->uint64_t{
        if(!path||!guid)return 0;
        // The streaming manager is the local porter's own resource reference's.
        uint64_t me=porter?porter():0,box=0,blk[2]{},mgr=0,vt=0;uint8_t stop=0;
        if(!me||!q(*sp,me+ResourceRef,box)||!box||!sp->readOnce(box,blk,sizeof blk))return 0;
        mgr=blk[1]&0xfffffffffffffull;
        if(!mgr||!q(*sp,mgr,vt)||vt!=sp->base+StreamManagerVtable||(sp->readOnce(mgr+StreamStop,&stop,1)&&stop))return 0;
        // A temporary entry {String path, i32 hash -1, GUID, object 0, count 0} and a handle {entry, manager | priority << 52}
        // that reads as registered and not loaded: the spawner's own reference copy registers the path and GUID with the
        // manager and queues the load. Priority 0: any other makes the spawn come back cancelled (partner, live).
        struct Entry {void* str;int32_t hash;uint32_t pad;uint8_t guid[16];uint64_t object;int32_t count;int32_t pad2;};
        static_assert(sizeof(Entry)==0x30,"entry layout");
        Entry entry{};entry.hash=-1;std::memcpy(entry.guid,guid,16);
        strCtor(&entry.str,path);
        if(!entry.str)return 0;
        uint64_t handle[2]={reinterpret_cast<uint64_t>(&entry),mgr};uint64_t field=reinterpret_cast<uint64_t>(handle);
        struct Xf {double position[3];float rotation[9];float pad;} xf{};
        for(unsigned i=0;i<3;++i)xf.position[i]=at.position[i];
        for(unsigned i=0;i<9;++i)xf.rotation[i]=at.rotation[i];
        static const uint8_t zeroGuid[16]={};
        void* spawner=nullptr;
        create(&spawner,&xf,&field,nullptr,zeroGuid);
        uint64_t token=reinterpret_cast<uint64_t>(spawner),svt=0;
        if(token&&(!q(*sp,token,svt)||svt!=sp->base+SpawnerVtable)){strDtor(&entry.str);return 0;}   // not the object we made: left alone
        if(token)start(spawner,nullptr);
        strDtor(&entry.str);   // the manager copied the string
        if(token)(*made)[token]=Made{};
        return token;};
    a.poll=[sp,made,realize,say,name](uint64_t token,uint64_t& entity)->Poll{
        auto it=made->find(token);if(it==made->end())return Poll::Failed;
        Made& m=it->second;
        if(m.realized){entity=m.entity;return Poll::Ready;}
        uint8_t flags[2]{};
        if(!sp->readOnce(token+SpawnerLoaded,flags,2))return Poll::Failed;
        if(flags[1])return Poll::Failed;      // the game cancelled the load
        if(!flags[0])return Poll::Loading;
        uint64_t e=reinterpret_cast<uint64_t>(realize(reinterpret_cast<void*>(token)));
        m.realized=true;
        uint64_t vt=0,res=0;
        if(!e||!q(*sp,e,vt)||!sp->region(vt,8,true)||!q(*sp,e+ResourceRef,res)){say(name+" a spawn was loaded and realized no entity\n");return Poll::Failed;}
        m.entity=e;m.vtable=vt;m.resourceRef=res;entity=e;return Poll::Ready;};
    a.alive=identity;
    a.forgetWorld=[made]{made->clear();};
    a.end=[sp,made,identity,realize,cancel,removeEntity,say,name](uint64_t token,uint64_t entity){
        auto it=made->find(token);if(it==made->end())return;
        const Made m=it->second;
        const bool alive=m.realized&&(entity?m.entity==entity:true)&&identity(m.entity);
        made->erase(it);
        uint64_t svt=0;int32_t rc=0;uint8_t flags[2]{};
        if(!q(*sp,token,svt)||svt!=sp->base+SpawnerVtable||!sp->readOnce(token+SpawnerRefCount,&rc,4)||rc<1){say(name+" a spawner no longer looks like ours: left alone\n");return;}
        sp->readOnce(token+SpawnerLoaded,flags,2);
        // RemoveEntity reads the world's vtable unchecked: only with a world and a code slot.
        uint64_t world=0,wvt=0,slot=0;
        using namespace bosstrap::leave;
        const bool canRemove=q(*sp,sp->base+WorldGlobal,world)&&world&&q(*sp,world,wvt)&&
            wvt==sp->base+WorldClass&&q(*sp,wvt+WorldRemove,slot)&&slot==sp->base+WorldRemoveImpl;
        bool release=true;
        const Teardown plan=teardownPlan(m.realized,alive,flags[0]!=0,canRemove,&release);
        switch(plan){
        case Teardown::RemoveEntity:{
            removeEntity(reinterpret_cast<void*>(m.entity));
            uint64_t eflags=0;
            if(q(*sp,m.entity+EntityFlags,eflags)&&!(eflags&InWorld))say(name+" native entity left the world\n");
            else say(name+" native entity removal requested\n");
            break;}
        case Teardown::RealizeAndRemove:{
            void* e=realize(reinterpret_cast<void*>(token));uint64_t vt=0;
            if(e&&q(*sp,reinterpret_cast<uint64_t>(e),vt)&&sp->region(vt,8,true))removeEntity(e);
            break;}
        case Teardown::Cancel:cancel(reinterpret_cast<void*>(token));break;
        default:break;
        }
        if(!release){say(name+" a spawn could not be removed: it and its spawner are left\n");return;}
        // Our one reference to the spawner: the last one destroys it.
        auto* count=reinterpret_cast<volatile LONG*>(token+SpawnerRefCount);
        const LONG prev=InterlockedExchangeAdd(count,-1);
        if(prev==1)(*reinterpret_cast<void(**)(void*,int)>(svt))(reinterpret_cast<void*>(token),1);};
    return a;
#endif
}
}
