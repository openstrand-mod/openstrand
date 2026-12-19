#include "roads.h"
#include "image.h"
#include "gamelayout.h"
#include "codepins.h"
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
namespace mod::roads {
static bool sane(const Set& s){for(auto v:s)if(v<0||v>100000000)return false;return true;}
// One of the game's open-addressing maps: entries, count, capacity (a power of two); a used slot's first dword (its
// hash, top bit set) is not zero. The whole entry block in one read.
static bool readMap(const discovery::Sampler& s,uint64_t at,size_t stride,std::vector<uint8_t>& out){
    uint64_t entries=0;int32_t count=0,capacity=0;out.clear();
    if(!s.read(at,&entries,8)||!s.read(at+8,&count,4)||!s.read(at+12,&capacity,4))return false;
    if(!entries)return count==0;
    if(capacity<=0||capacity>65536||(capacity&(capacity-1))||count<0||count>capacity)return false;
    out.resize(size_t(capacity)*stride);return s.read(entries,out.data(),out.size());
}
Ledger readLedger(const discovery::Sampler& s,mod::ImageBase base){
    Ledger l;uint64_t holder=0,h=0;std::vector<uint8_t> shares,seen;
    if(!s.read(base+0x7c173b0,&holder,8)||!holder||!s.read(holder,&h,8)||!h||!readMap(s,h+0x300,0x18,shares)||!readMap(s,h+0x310,0x30,seen))return l;
    // H+0x300: +0x8 paver, +0xc the paver built first (-1: none), +0x10 the rate group, +0x14 the share (float).
    for(size_t at=0;at+0x18<=shares.size();at+=0x18){
        uint32_t hash=0;int32_t paver=0,after=0;float factor=0;const uint8_t* e=shares.data()+at;
        memcpy(&hash,e,4);memcpy(&paver,e+8,4);memcpy(&after,e+0xc,4);memcpy(&factor,e+0x14,4);
#ifndef MUTANT_ROAD_LEDGER_EMPTY
        if(!hash)continue;
#endif
        if(paver<=0||!(factor>=0.f&&factor<=16.f))continue;
        l.shares[uint32_t(paver)]={after,factor};
    }
    // H+0x310: +0x10 paver, +0x14 material (u16), +0x18 time of the answer, +0x20 taken, +0x28 the last total answered.
    for(size_t at=0;at+0x30<=seen.size();at+=0x30){
        uint32_t hash=0;int32_t paver=0;uint16_t kind=0;Seen v;const uint8_t* e=seen.data()+at;
        memcpy(&hash,e,4);memcpy(&paver,e+0x10,4);memcpy(&kind,e+0x14,2);memcpy(&v.time,e+0x18,8);memcpy(&v.taken,e+0x20,8);memcpy(&v.last,e+0x28,8);
#ifndef MUTANT_ROAD_LEDGER_EMPTY
        if(!hash)continue;
#endif
        if(paver<=0||kind>=Kinds)continue;
        l.seen[{uint32_t(paver),kind}]=v;
    }
    l.read=true;return l;
}
bool held(const discovery::Sampler& s,uint64_t paver,Set& out){
    Set own{},net{},pending{};int32_t count=0;uint64_t list=0;
    if(!paver||!s.read(paver+0x210,own.data(),sizeof own)||!s.read(paver+0x248,net.data(),sizeof net)||!s.read(paver+0x524,pending.data(),sizeof pending)
       ||!s.read(paver+0x228,&count,4)||!s.read(paver+0x230,&list,8)||count<0||count>1024||(count&&!list))return false;
    std::array<int64_t,Kinds> sum{};
    for(size_t k=0;k<Kinds;++k){
#ifndef MUTANT_ROAD_HELD_OTHERS
        sum[k]=int64_t(own[k])+net[k]+pending[k];
#else
        sum[k]=int64_t(net[k])+pending[k];
#endif
    }
    for(int32_t i=0;i<count;++i){Set more{};if(!s.read(list+uint64_t(i)*0x38+0x10,more.data(),sizeof more))return false;for(size_t k=0;k<Kinds;++k)sum[k]+=more[k];}
    for(size_t k=0;k<Kinds;++k){if(sum[k]<0||sum[k]>100000000)return false;out[k]=int32_t(sum[k]);}
    return true;
}
Set room(const Set& need,const Set& held,float factor,bool uncapped){
    Set out{};
    for(size_t k=0;k<Kinds;++k){
        if(uncapped||need[k]<=0){out[k]=Unlimited;continue;}
        // In single precision and rounded half away from zero, as the game does (roundf, 0x34724c0).
        const float share=float(need[k])*factor;
#ifndef MUTANT_ROAD_ROOM_FLOOR
        const int64_t cap=int64_t(std::round(share));
#else
        const int64_t cap=int64_t(share);
#endif
        out[k]=cap>held[k]?int32_t(cap-held[k]):0;
    }
    return out;
}
std::vector<Paver> readPavers(const discovery::Sampler& s,mod::ImageBase base){
    std::vector<Paver> out;uint64_t manager=0,list=0;int32_t count=0;
    if(!s.read(base+game::DSConstructionPointManager::Slot,&manager,8)||!manager||!s.read(manager+game::DSConstructionPointManager::ObjectCount,&count,4)||!s.read(manager+game::DSConstructionPointManager::Objects,&list,8)||!list||count<=0||count>8192)return out;
    std::vector<uint64_t> all;all.resize(size_t(count));if(!s.read(list,all.data(),all.size()*8))return out;
    for(auto object:all){
        uint8_t type=0;Paver p;
        if(!object||!s.read(object+0x34,&type,1)||type!=0x24)continue;
        if(!s.read(object+PointId,&p.id,4)||!s.read(object+0x84,&p.level,4)||!s.read(object+0x210,p.own.data(),sizeof p.own)||!s.read(object+0x248,p.net.data(),sizeof p.net))continue;
        if(!sane(p.own)||!sane(p.net)||p.level>16)continue;
        p.address=object;out.push_back(p);
    }
    return out;
}
int32_t queueSteps(const QueueOps& o,uint64_t manager,uint64_t object){
    // 0x2c69170: the object must be one of the manager's (a used slot of its list), else nothing (-1).
    int32_t count=0;uint64_t list=0;bool found=false;
    if(!object||!o.read(manager+game::DSConstructionPointManager::ObjectCount,&count,4)||!o.read(manager+game::DSConstructionPointManager::Objects,&list,8)||count<0||count>65536)return -1;
    for(int32_t i=0;i<count&&!found;++i){uint64_t at=0;if(!o.read(list+uint64_t(i)*8,&at,8))return -1;found=at&&at==object;}
#ifndef MUTANT_ROAD_QUEUE_ANY_OBJECT
    if(!found)return -1;
#endif
    int32_t id=-1,n=0;
    o.lock(manager+QueueLock,true);
    if(o.read(object+PointId,&id,4)&&o.read(manager+QueueArray,&n,4)&&n>=0){
        // The array's storage for n+1 ids, the id at [n], then the count (the game counts it even without storage).
        const uint64_t data=o.grow(manager+QueueArray,n+1);
        if(data)o.write(data+uint64_t(n)*4,&id,4);
#ifndef MUTANT_ROAD_QUEUE_NO_COUNT
        ++n;o.write(manager+QueueArray,&n,4);
#endif
    }
    o.lock(manager+QueueLock,false);
    return id;
}
Queue nativeQueue(discovery::Sampler& s){
#ifdef _WIN32
    if(codepins::buildName(s)!="xbox"){
        static const codepins::Table pins={{"road queue",QueueFn,{0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20},
                                                  {{"xbox",{}}}}};   // inlined at its caller on the Xbox build (below)
        static codepins::Once checked;checked.require(s,pins,"road functions differ");
        auto queue=reinterpret_cast<void(*)(uint64_t,uint64_t)>(s.base+QueueFn);
        return [queue](uint64_t manager,uint64_t object){queue(manager,object);};
    }
    // The Xbox app's build: the caller's inlined steps (its 0x2e57ac5..0x2e57b53, at the pinned caller's call of the
    // queue), and the array grow (the same steps, its allocator counts per thread).
    static const codepins::Table pins={
        {"road queue (inlined in the terminal's delivery)",QueueCaller,{0x48,0x8b,0x0d,-1,-1,-1,-1,0x49,0x8b,0xd7,0xe8,-1,-1,-1,-1},
         {{"xbox",{0x4c,0x8b,0x35,-1,-1,-1,-1,0x49,0x8b,0x8e,0x60,0xa2,0x56,0x00,0x49,0x63,0x86,0x58,0xa2,0x56,0x00,0x48,0x8d,0x14,0xc1,
                   0x48,0x3b,0xca,0x0f,0x84,-1,-1,-1,-1,0x48,0x8b,0x01,0x48,0x85,0xc0,0x74,0x05,0x48,0x3b,0xc6,0x74,0x0b,0x48,0x83,0xc1,
                   0x08,0x48,0x3b,0xca,0x75,0xea,0xeb,0x54,0x49,0x8d,0x9e,0xb8,0xa5,0x56,0x00,0x48,0x8b,0xcb,0xff,0x15,-1,-1,-1,-1,0x85,
                   0xc0,0x75,0x09,0x48,0x8b,0xcb,0xff,0x15,-1,-1,-1,-1,0x41,0x8b,0x96,0xa8,0xa2,0x56,0x00,0x49,0x8d,0x8e,0xa8,0xa2,0x56,
                   0x00,0x8b,0x76,0x30,0xff,0xc2,0xe8,-1,-1,-1,-1,0x49,0x63,0x8e,0xa8,0xa2,0x56,0x00,0x89,0x34,0x88,0x41,0xff,0x86,0xa8,
                   0xa2,0x56,0x00}}}},
        {"array grow",QueueGrow,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x8b},
         {{"xbox",{0x40,0x53,0x55,0x41,0x56,0x48,0x83,0xec,0x20,0x44,0x8b,0xf2,0x48,0x8b,0x69,0x08}}}}};
    static codepins::Once checked;checked.require(s,pins,"road functions differ");
    auto grow=reinterpret_cast<uint64_t(*)(uint64_t,int32_t)>(s.base+QueueGrow);
    auto* sp=&s;
    return [sp,grow](uint64_t manager,uint64_t object){
        QueueOps o;
        o.read=[sp](uint64_t a,void* p,size_t n){return sp->read(a,p,n);};
        o.write=[](uint64_t a,const void* p,size_t n){std::memcpy(reinterpret_cast<void*>(a),p,n);return true;};
        o.lock=[](uint64_t lock,bool enter){
            auto* cs=reinterpret_cast<CRITICAL_SECTION*>(lock);
            if(enter){if(!TryEnterCriticalSection(cs))EnterCriticalSection(cs);}else LeaveCriticalSection(cs);};
        o.grow=[grow](uint64_t array,int32_t count){return grow(array,count);};
        queueSteps(o,manager,object);
    };
#else
    (void)s;throw std::runtime_error("native roads need the game");
#endif
}
Api nativeApi(discovery::Sampler& s){
#ifdef _WIN32
    // The Xbox app's build (another compile): the same functions with their own prologues (each read whole there).
    static const codepins::Table roadPins={
        {"road give",0x2c321a0,{0x40,0x53,0x57,0x41,0x57,0x48,0x83,0xec,0x40},{{"xbox",{0x40,0x53,0x55,0x57,0x48,0x83,0xec,0x20,0x8b}}}},
        {"road status",0x2c59770,{0x40,0x55,0x53,0x56,0x57,0x41,0x56,0x48,0x8b,0xec},{{"xbox",{0x4c,0x8b,0xdc,0x55,0x53,0x56,0x49,0x8d,0x6b,0xa1}}}},
        {"road own",0x2c41540,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x54},{{"xbox",{0x48,0x8b,0xc4,0x55,0x56,0x41,0x56,0x48,0x8d,0x6c}}}}};
    static const codepins::Table highwayPins={{"highway queue",0x3473fb0,{0x40,0x53,0x48,0x83,0xec,0x60},{{"xbox",{0x40,0x53,0x55,0x57,0x41,0x56}}}}};
    static codepins::Once roadsChecked,highwayChecked;
    roadsChecked.require(s,roadPins,"road functions differ");
    highwayChecked.require(s,highwayPins,"highway queue function differs");
    auto devote=reinterpret_cast<uint8_t(*)(uint64_t,int32_t,uint16_t,int32_t)>(s.base+0x3473fb0);
    auto give=reinterpret_cast<void(*)(uint64_t,uint64_t,const int32_t*,uint8_t,void*)>(s.base+0x2c321a0);
    auto status=reinterpret_cast<uint8_t(*)(uint64_t,int32_t*,int32_t*)>(s.base+0x2c59770);
    auto own=reinterpret_cast<void(*)(uint64_t,const int32_t*)>(s.base+0x2c41540);
    auto queue=nativeQueue(s);
    auto paver=[&s](uint64_t object){uint8_t type=0;return object&&s.read(object+0x34,&type,1)&&type==0x24;};
    Api api;
    api.give=[&s,give,paver](uint64_t object,const Set& mats){
        uint64_t t=0;if(!paver(object)||!s.read(object+0x458,&t,8))return;
        Set copy=mats;give(object,t,copy.data(),1,nullptr);
    };
    api.missing=[status,paver](uint64_t object){
        Set need{},have{};if(!paver(object)||status(object,need.data(),have.data())!=1)return Set{};
        for(auto& v:need)if(v<0||v>Most)return Set{};
        return need;
    };
    api.complete=[&s,api](uint64_t object){
        // The game reports the whole requirement of the next level: what is already there is taken off.
        Set need=api.missing(object),own{},net{};bool any=false;
        if(!s.read(object+0x210,own.data(),sizeof own)||!s.read(object+0x248,net.data(),sizeof net))return;
        for(size_t k=0;k<need.size();++k){int64_t left=int64_t(need[k])-own[k]-net[k];need[k]=left>0?int32_t(left):0;any=any||need[k]>0;}
        if(any)api.give(object,need);
    };
    api.deliver=[&s,status,own,queue,paver](uint64_t object,const Set& mats){
        uint64_t manager=0;if(!paver(object)||!s.read(s.base+game::DSConstructionPointManager::Slot,&manager,8)||!manager)return;
        Set copy=mats,need{},have{};own(object,copy.data());
        if(status(object,need.data(),have.data())==0)queue(manager,object);
    };
    api.devote=[&s,devote](uint32_t paver,const Set& mats){
        // The terminal's delivery queues each material with 0x3473fb0(H, paver id, material, amount), H = **(image+0x7c173b0).
        uint64_t holder=0,h=0;if(!paver||!sane(mats)||!s.read(s.base+0x7c173b0,&holder,8)||!holder||!s.read(holder,&h,8)||!h)return false;
        for(size_t k=0;k<mats.size();++k)if(mats[k]>0&&mats[k]<=Most)devote(h,int32_t(paver),uint16_t(k),mats[k]);
        return true;
    };
    return api;
#else
    (void)s;throw std::runtime_error("native roads need the game");
#endif
}
Levels nativeLevels(discovery::Sampler& s){
#ifdef _WIN32
    static const codepins::Table levelPins={{"construction level",0x2c5d9d0,{0x40,0x55,0x56,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x48},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x48}}}}};
    static codepins::Once levelChecked;levelChecked.require(s,levelPins,"construction level function differs");
    nativeApi(s);                                                       // checks the routines shared with the pavers
    auto total=reinterpret_cast<void(*)(uint64_t,uint32_t,int32_t*)>(s.base+0x2c5d9d0);
    auto give=reinterpret_cast<void(*)(uint64_t,uint64_t,const int32_t*,uint8_t,void*)>(s.base+0x2c321a0);
    auto own=reinterpret_cast<void(*)(uint64_t,const int32_t*)>(s.base+0x2c41540);
    auto queue=nativeQueue(s);
    auto lacking=[&s,total](uint64_t object,uint32_t level,Set& need,std::string& why){
        Set have{},net{};uint64_t first=0,config=0;uint32_t most=0;bool any=false;
        if(!object||!s.read(object,&first,8)||first<s.base||!s.read(object+0x90,&config,8)||!config||!s.read(config+0x98,&most,4)){why="unreadable";return false;}
        if(level>most){why="above the structure's top level "+std::to_string(most);return false;}
        if(!s.read(object+0x210,have.data(),sizeof have)||!s.read(object+0x248,net.data(),sizeof net)||!sane(have)||!sane(net)){why="materials unreadable";return false;}
        total(object,level,need.data());
        why="needs";for(auto v:need)why+=" "+std::to_string(v);why+=", has";for(size_t k=0;k<need.size();++k)why+=" "+std::to_string(have[k]+net[k]);
        for(size_t k=0;k<need.size();++k){
            if(need[k]<0||need[k]>Most){why+=" (nonsense)";return false;}
            int64_t left=int64_t(need[k])-have[k]-net[k];need[k]=left>0?int32_t(left):0;any=any||need[k]>0;
        }
        return any;
    };
    Levels l;
    l.raise=[&s,give,own,queue,lacking](uint64_t object,uint32_t level){
        Set need{};uint64_t t=0;std::string why;
        if(!lacking(object,level,need,why)){
            // Nothing lacking (the partner's deliveries arrived first): only the level-up is still to come.
            uint32_t now=0;uint64_t manager=0;
            if(why.rfind("needs",0)==0&&why.find("nonsense")==std::string::npos&&s.read(object+0x84,&now,4)&&now<level&&s.read(s.base+game::DSConstructionPointManager::Slot,&manager,8)&&manager){
                queue(manager,object);return why+": already supplied, level-up queued";}
            return why+": nothing given";
        }
        if(!s.read(object+0x458,&t,8))return why+": nothing given";
        give(object,t,need.data(),1,nullptr);
        // A paver takes its level from the materials at once; other constructions go through the manager's
        // level-up queue, as after a delivery at the structure itself.
        uint32_t now=0;uint64_t manager=0;s.read(object+0x84,&now,4);
        if(now>=level)return why+": given, level now "+std::to_string(now);
        Set have{},net{};s.read(object+0x210,have.data(),sizeof have);s.read(object+0x248,net.data(),sizeof net);
        why+=", after giving has";for(size_t k=0;k<need.size();++k)why+=" "+std::to_string(have[k]+net[k]);
        Set still{};std::string unused;
        if(lacking(object,level,still,unused)){own(object,still.data());why+=" (not counted: delivered as this player)";}
        if(s.read(s.base+game::DSConstructionPointManager::Slot,&manager,8)&&manager){queue(manager,object);return why+": level-up queued";}
        return why+": no manager";
    };
    auto construction=[&s](uint64_t object){uint64_t first=0,config=0;return object&&s.read(object,&first,8)&&first>=s.base&&s.read(object+0x90,&config,8)&&config;};
    l.give=[&s,give,construction](uint64_t object,const Set& mats){
        uint64_t t=0;if(!construction(object)||!sane(mats)||!s.read(object+0x458,&t,8))return;
        Set copy=mats;give(object,t,copy.data(),1,nullptr);
    };
    l.deliver=[own,construction](uint64_t object,const Set& mats){if(!construction(object)||!sane(mats))return;Set copy=mats;own(object,copy.data());};
    l.upgrade=[&s,own,queue,lacking](uint64_t object,uint32_t level){
        Set need{};uint64_t manager=0;std::string why;if(!lacking(object,level,need,why)||!s.read(s.base+game::DSConstructionPointManager::Slot,&manager,8)||!manager)return why+": nothing delivered";
        own(object,need.data());queue(manager,object);return why+": delivered, level-up queued";
    };
    return l;
#else
    (void)s;throw std::runtime_error("native roads need the game");
#endif
}
}
