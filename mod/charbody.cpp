#include "charbody.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <cstdio>
#include <sstream>
#ifdef _WIN32
#include "actor_layout.h"
#include "codepins.h"
#include "enemyanim.h"
#include "posehook.h"
#include <cstring>
#include <memory>
#endif
namespace mod::charbody {
const char* refusalText(Refusal r){
    switch(r){
    case Refusal::Ok:return "ok";
    case Refusal::Unreadable:return "the entity does not read";
    case Refusal::Guid:return "its resource GUID differs from the requested body";
    case Refusal::NotControlled:return "its resource is not a DSControlledEntityResource";
    case Refusal::Humanoid:return "a Humanoid or player entity";
    case Refusal::Controller:return "carries AI, body or controller components";
    case Refusal::NoModel:return "no SkinnedModel at the model slot";
    case Refusal::Joints:return "its skeleton is not a 77-joint skeleton";
    case Refusal::Names:return "its joint names do not match Sam's skeleton";
    case Refusal::Collision:return "its collision would not turn off";
    }
    return "?";
}
Refusal judge(const Facts& f){
#ifdef MUTANT_CHARBODY_NO_VALIDATE
    (void)f;return Refusal::Ok;
#else
    if(!f.read)return Refusal::Unreadable;
    if(!f.guidMatches)return Refusal::Guid;
    if(!f.controlledResource)return Refusal::NotControlled;
    if(f.humanoid)return Refusal::Humanoid;
    if(f.controller)return Refusal::Controller;
    if(!f.skinnedModel)return Refusal::NoModel;
    if(f.joints!=int(JointCount))return Refusal::Joints;
    if(!f.namesMatch)return Refusal::Names;
    return Refusal::Ok;
#endif
}
Refusal judge(const Facts& f,const Collision& c){
    const Refusal r=judge(f);
    if(r!=Refusal::Ok)return r;
#ifdef MUTANT_CHARBODY_COLLISION_ON
    (void)c;return Refusal::Ok;
#else
    return c.off&&!c.flag&&c.physics==0?Refusal::Ok:Refusal::Collision;
#endif
}
namespace {
std::string fixed(double v){char b[32];std::snprintf(b,sizeof b,"%.1f",v);return b;}
}
size_t Bodies::live() const {size_t n=0;for(const auto& [p,s]:slots_)n+=s.state==State::Live;return n;}
State Bodies::state(uint64_t player) const {auto it=slots_.find(player);return it==slots_.end()?State::None:it->second.state;}
uint64_t Bodies::entity(uint64_t player) const {auto it=slots_.find(player);return it==slots_.end()?0:it->second.entity;}
uint64_t Bodies::shownEntity(uint64_t player) const {auto it=slots_.find(player);return it!=slots_.end()&&it->second.state==State::Live&&it->second.visible?it->second.entity:0;}
bool Bodies::follow(uint64_t player,const puppet::Transform& at){
    auto it=slots_.find(player);
#ifndef MUTANT_CHARBODY_FOLLOW_HIDDEN
    if(it==slots_.end()||it->second.state!=State::Live||!it->second.visible||!it->second.entity)return false;
#else
    if(it==slots_.end()||!it->second.entity)return false;
#endif
#ifndef MUTANT_CHARBODY_FOLLOW_DEAD
    if(api_.alive&&!api_.alive(it->second.entity))return false;   // the next tick forgets it
#endif
    if(!api_.place)return false;
    api_.place(it->second.entity,at);return true;}
bool Bodies::samHidden(uint64_t player) const {
#ifdef MUTANT_CHARBODY_NO_FALLBACK
    return slots_.count(player)!=0||failedPlayers_.count(player)!=0;   // the mutant: a failed or loading body leaves the player without one
#else
    auto it=slots_.find(player);
    return it!=slots_.end()&&it->second.state==State::Live;
#endif
}
void Bodies::remove(uint64_t player,Slot& s,const char* why){
    // One `end` per body: the token is the spawner, the entity the body (0 while it still loads). The teardown steps are
    // entityspawn::teardownPlan's, taken by the native side from what it knows of the spawner.
#ifndef MUTANT_CHARPOSE_DETACH_SKIPPED
    if(api_.detach&&s.entity)api_.detach(s.entity);   // the pose hook lets go of the model before the entity can be freed
#endif
#ifndef MUTANT_CHARBODY_LEAK_ON_REMOVE
    if(api_.end)api_.end(s.token,s.entity);
#ifdef MUTANT_CHARBODY_DOUBLE_RELEASE
    if(api_.end)api_.end(s.token,s.entity);
#endif
#endif
    ++n_.removed;
    say("CHARACTER removed "+s.key+" for player "+std::to_string(player)+": "+why+"\n");
}
void Bodies::fail(uint64_t player,Slot& s,const char* why,bool session){
    const uint8_t id=s.id;
    ladder_.failed(id,settings_,lastNow_);
    if(session){refused_.insert(id);++n_.refusedBodies;}
    ++n_.failed;failedPlayers_.insert(player);
    remove(player,s,why);
    std::string t="CHARACTER refused "+s.key+" for player "+std::to_string(player)+": "+why;
    if(session)t+="; not tried again in this world";
    else if(ladder_.givenUp(id))t+="; given up for this world";
    else t+="; tried again later";
    say(t+"; the player stays Sam\n");
}
void Bodies::clear(){
    for(auto& [p,s]:slots_)remove(p,s,"character bodies are off");
    slots_.clear();
}
void Bodies::tick(const Context& c,const std::vector<Want>& wants){
    const uint64_t dt=ticked_?std::min<uint64_t>(c.now>=lastNow_?c.now-lastNow_:0,5000):0;
    ticked_=true;lastNow_=c.now;
    // A new world: the old entities are gone with it. Nothing is called; the ladder starts again.
    if(c.world!=world_){
        if(!slots_.empty()){n_.forgotten+=unsigned(slots_.size());say("CHARACTER forgot "+std::to_string(slots_.size())+" bodies: a new world\n");}
        slots_.clear();failedPlayers_.clear();ladder_.reset();world_=c.world;
#ifndef MUTANT_CHARBODY_REFUSAL_SESSION
        // A body that loaded but did not pass the checks is tried again in a new world: a check read while the body was
        // still streaming in (its joints, names or collision) must not leave the player as Sam for the rest of the session.
        refused_.clear();
#endif
        if(api_.forgetWorld)api_.forgetWorld();
        quietUntil_=c.now+QuietMs;
    }
    if(c.event)quietUntil_=c.now+QuietMs;
    std::map<uint64_t,const Want*> by;
    for(const Want& w:wants)by[w.player]=&w;
    for(auto it=failedPlayers_.begin();it!=failedPlayers_.end();){
        auto w=by.find(*it);
        if(w!=by.end()&&w->second->id!=characters::SamId)++it;else it=failedPlayers_.erase(it);}
    // Who keeps a body: the player is listed, wants this character, and it is not Sam.
    for(auto it=slots_.begin();it!=slots_.end();){
        auto w=by.find(it->first);
        const bool keep=w!=by.end()&&w->second->id==it->second.id&&w->second->id!=characters::SamId&&characters::findById(w->second->id);
        if(!keep){
            std::string why=w==by.end()?(c.event?"a cutscene or other event is on":"the player is gone"):w->second->id==characters::SamId?"the player is Sam again":"the player picked another character";
            // Sam only because of this game's budget, not the player's choice: say which limit.
            if(w!=by.end()&&w->second->id==characters::SamId){
                if(w->second->limit==Want::Limit::Distance)
                    why="the player is "+std::to_string(long(std::lround(w->second->metres)))+" m away, beyond character_metres ("+std::to_string(long(std::lround(w->second->edge)))+" m); drawn as Sam until nearer";
                else if(w->second->limit==Want::Limit::Budget)
                    why="other players are nearer (character_bodies / character_kinds); drawn as Sam until a place is free";
            }
            remove(it->first,it->second,why.c_str());it=slots_.erase(it);
        }else ++it;
    }
    // The bodies that exist.
    for(auto it=slots_.begin();it!=slots_.end();){
        const uint64_t player=it->first;Slot& s=it->second;const Want& w=*by[player];
        bool gone=false;
        if(s.state==State::Loading){
#ifdef MUTANT_CHARBODY_TIMEOUT_COUNTS_PAUSE
            s.playedMs+=dt;
#else
            if(!c.stopped)s.playedMs+=dt;
#endif
            uint64_t entity=0;
            entityspawn::Poll p=entityspawn::Poll::Loading;
            if(!c.stopped)p=api_.poll?api_.poll(s.token,entity):entityspawn::Poll::Failed;   // nothing is realized while the game is stopped
            if(p==entityspawn::Poll::Failed){++n_.lost;fail(player,s,"the load failed",false);gone=true;}
            else if(p==entityspawn::Poll::Loading){
                if(s.playedMs>=uint64_t(settings_.loadMs)){++n_.timeouts;fail(player,s,"the load timed out",false);gone=true;}
            }else{
                s.entity=entity;
                {std::ostringstream e;e<<"CHARACTER spawned "<<s.key<<" for player "<<player<<" in "<<(c.now-s.startedAt)<<" ms (entity 0x"<<std::hex<<entity<<")\n";say(e.str());}
                const Facts f=api_.inspect?api_.inspect(entity,*characters::findById(s.id)):Facts{};
                // The collision goes off before the body is placed: a body that keeps its physics shapes can push a player standing in it.
                Collision col;
#ifndef MUTANT_CHARBODY_COLLISION_ON
                if(judge(f)==Refusal::Ok&&api_.collisionOff)col=api_.collisionOff(entity);
#endif
                const Refusal r=judge(f,col);
                std::ostringstream o;
                o<<"CHARACTER validation "<<s.key<<" for player "<<player<<": "<<(r==Refusal::Ok?"ok":"refused")<<" ("<<refusalText(r)<<"; joints "<<f.joints
                 <<", layout "<<std::hex<<f.layout<<std::dec<<", names "<<(f.namesMatch?"match Sam's":"differ")<<")\n";
                say(o.str());
                {std::ostringstream q;
                 q<<"CHARACTER census "<<s.key<<" for player "<<player<<": MsgModifyAnimatedPose handlers "<<f.handlers<<", physics instances "<<(col.physics>=0?col.physics:f.physics)
                  <<", collision flag "<<(col.off||col.physics>=0?int(col.flag):int(f.collisionFlag))<<"\n";say(q.str());}
                if(api_.privateMb){const double after=api_.privateMb();
                    say("CHARACTER memory "+s.key+" for player "+std::to_string(player)+": private memory "+fixed(s.mbBefore)+" MB before, "+fixed(after)+" MB after (+"+fixed(after-s.mbBefore)+" MB)\n");}
                if(r!=Refusal::Ok){fail(player,s,refusalText(r),true);gone=true;}
                else{s.state=State::Live;ladder_.succeeded(s.id);failedPlayers_.erase(player);s.hiddenSince=0;}
            }
        }
        if(!gone&&s.state==State::Live&&s.entity){
            if(api_.alive&&!api_.alive(s.entity)){++n_.lost;fail(player,s,"the game took the body",false);gone=true;}
            else if(w.shown){
                s.hiddenSince=0;
                if(!c.stopped){
                    if(api_.place)api_.place(s.entity,w.at);
                    if(!s.visible){if(api_.visible)api_.visible(s.entity,true);s.visible=true;++n_.shown;}
                }
            }else{
                if(s.visible){if(api_.visible)api_.visible(s.entity,false);s.visible=false;}
                if(!s.hiddenSince||w.waits)s.hiddenSince=c.now;   // behind this player's own menu the clock stands
                if(c.now-s.hiddenSince>=uint64_t(settings_.hideS)*1000){remove(player,s,"the player has been hidden too long");gone=true;}
            }
        }
        if(gone)it=slots_.erase(it);else ++it;
    }
    // New bodies: not while stopped, in an event, or in the quiet time after one; one per tick and per gap.
    if(c.stopped||c.event||c.now<quietUntil_||c.now<nextBeginAt_||!api_.begin)return;
    unsigned begins=0;
    for(const Want& w:wants){
        if(begins>=BeginsPerTick)break;
        if(w.id==characters::SamId||!w.shown||slots_.count(w.player))continue;   // a hidden player gets no new body
        const characters::Body* body=characters::findById(w.id);
        if(!body||!mayTry(w.id,c.now))continue;
        puppet::Transform below=w.at;below.position[2]-=SpawnBelowMetres;
        Slot s;s.id=w.id;s.key=body->key;s.startedAt=c.now;s.mbBefore=api_.privateMb?api_.privateMb():0;
        s.token=api_.begin(*body,below);
        if(!s.token){
            ladder_.failed(w.id,settings_,c.now);++n_.failed;failedPlayers_.insert(w.player);
            say("CHARACTER refused "+s.key+" for player "+std::to_string(w.player)+": the game would not start the load; the player stays Sam\n");
            nextBeginAt_=c.now+SpawnGapMs;++begins;continue;
        }
        ++n_.begun;++begins;nextBeginAt_=c.now+SpawnGapMs;
        say("CHARACTER begun "+s.key+" for player "+std::to_string(w.player)+" ("+body->path+")\n");
        slots_[w.player]=s;
    }
}

Api nativeApi(discovery::Sampler& s,std::function<uint64_t()> porter,std::function<void(const std::string&)> log,std::function<double()> privateMb){
#ifndef _WIN32
    (void)s;(void)porter;(void)log;(void)privateMb;throw std::runtime_error("native character bodies require Windows");
#else
    // The spawner's pinned calls are entityspawn.cpp's. The collision switch (Entity::SetCollisionEnabled, the base
    // function in DSControlledEntity's vtable slot +0xF0: clears the collision flag and sends MsgDestroyCollisionVolume
    // to the entity's components), the placement and the visibility are pinned here. From Stranded Together
    // (TrollTaylor/stranded-together@781ee2a, native/mod/vehicle_sync.cpp CollisionOff, kSetCollSig); the RE atlas checked it.
    static const codepins::Table pins={
        {"set collision enabled",SetCollisionEnabled,{0x40,0x53,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x40,0x48,0x8b,0x81,0x88,0x00,0x00,0x00,0x48,0x8b,0xd9,0x48,0xc1,0xe8,0x0e,0x24,0x01,0x3a,0xc2,0x0f,0x84}},
        {"set world transform",SetWorldTransform,{0x48,0x85,0xc9,0x74,0x1c,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0xce,0xe0,0xf7,0xff,0x33,0xd2,0x48,0x8b,0xcb,0xe8,0xa4,0xa0,0xff,0xff}},
        {"set visible",SetVisibleCall,{0x48,0x85,0xc9,0x0f,0x85,0xa7,0xd7,0xff,0xff,0xc3}},
    };
    static codepins::Once checked;checked.require(s,pins,"character body functions");
    auto spawn=std::make_shared<entityspawn::Api>(entityspawn::nativeApi(s,porter,log,"CHARACTER"));
    using CollisionFn=void(*)(void*,bool);using PlaceFn=void(*)(uint64_t,const puppet::Transform*);using VisibleFn=void(*)(uint64_t,bool);
    auto setCollision=reinterpret_cast<CollisionFn>(s.base+SetCollisionEnabled);auto place=reinterpret_cast<PlaceFn>(s.base+SetWorldTransform);
    auto setVisible=reinterpret_cast<VisibleFn>(s.base+SetVisibleCall);
    auto* sp=&s;
    auto q=[sp](uint64_t a,uint64_t& v){v=0;return a&&a<0x800000000000ULL&&sp->read(a,&v,8);};
    auto name=[sp](uint64_t at){   // a printable C string of 1..MaxName characters ("" when any byte is not)
        char text[MaxName+1]{};std::string out;
        if(!at||at>=0x800000000000ULL||!sp->readOnce(at,text,MaxName+1))return out;
        for(unsigned i=0;i<=MaxName;++i){if(!text[i])return out;if(text[i]<32||text[i]>126)return std::string();out+=text[i];}
        return std::string();};
    auto klass=[sp](uint64_t object)->std::string{uint64_t vt=0;
        if(!object||object>=0x800000000000ULL||!sp->read(object,&vt,8))return {};
        auto n=actorlayout::className(*sp,sp->base,vt);return n?*n:std::string();};
    // The skeleton of an entity's SkinnedModel: its address and the joint names in order (empty: it does not read as one).
    struct Rig {bool model=false;uint64_t skeleton=0;int joints=0;std::vector<std::string> names;};
    auto rigOf=[sp,q,name](uint64_t e){
        Rig r;uint64_t m=0,back=0,vt=0;int32_t k=0,n=0;
        if(!q(e+game::Entity::Model,m)||!m||!q(m,vt)||vt!=sp->base+SkinnedModelVtable||!q(m+ModelEntity,back)||back!=e)return r;
        r.model=true;
        if(!sp->read(m+ModelPoseIndex,&k,4)||k<0||k>1||!q(m+ModelPoseBase+ModelPoseStride*uint64_t(k),r.skeleton)||!r.skeleton||!sp->read(r.skeleton+SkeletonCount,&n,4)||n<=0||n>512)return r;
        r.joints=n;
        uint64_t list=0;if(!q(r.skeleton+SkeletonJoints,list)||!list)return r;
        for(int32_t j=0;j<n&&j<int32_t(JointCount);++j){uint64_t p=0;if(!q(list+JointStride*uint64_t(j),p))break;r.names.push_back(name(p));}
        return r;};
    // The collision flag and how many of the model's parts hold a physics instance (-1: unreadable).
    auto collisionOf=[sp,q](uint64_t e,bool& flag,int& physics){
        uint64_t fl=0;flag=false;physics=-1;
        if(!sp->read(e+EntityFlags,&fl,8))return false;
        flag=(fl&EntityCollisionFlag)!=0;
        uint64_t m=0,arr=0,back=0;int32_t n=-1;
        if(!q(e+game::Entity::Model,m)||!m||!q(m+ModelEntity,back)||back!=e||!sp->read(m+ModelParts,&n,4)||n<0||n>int32_t(MaxParts))return true;
        if(n&&(!q(m+ModelPartArray,arr)||!arr))return true;
        int count=0;
        for(int32_t i=0;i<n;++i){uint64_t inst=0;if(!q(arr+PartStride*uint64_t(i)+PartPhysics,inst))return true;if(inst)++count;}
        physics=count;return true;};
    Api a;
    a.begin=[spawn](const characters::Body& b,const puppet::Transform& at)->uint64_t{
        uint8_t guid[16];
        if(!characters::parseGuid(b.guid,guid))return 0;
        return spawn->begin(b.path,guid,at);};
    a.poll=[spawn](uint64_t token,uint64_t& entity){return spawn->poll(token,entity);};
    a.alive=[spawn](uint64_t e){return spawn->alive(e);};
    a.end=[spawn](uint64_t token,uint64_t entity){spawn->end(token,entity);};
    a.forgetWorld=[spawn]{spawn->forgetWorld();};
    a.privateMb=std::move(privateMb);
    a.place=[spawn,place](uint64_t e,const puppet::Transform& t){if(spawn->alive(e))place(e,&t);};
    a.visible=[spawn,setVisible](uint64_t e,bool on){if(spawn->alive(e))setVisible(e,on);};
    a.collisionOff=[sp,spawn,setCollision,collisionOf,q](uint64_t e)->Collision{
        Collision c;bool flag=false;int physics=-1;
        if(!spawn->alive(e)||!collisionOf(e,flag,physics))return c;
        if(flag||physics!=0){
            uint64_t vt=0,slot=0;
            if(!q(e,vt)||!q(vt+SetCollisionSlot,slot)||slot!=sp->base+SetCollisionEnabled)return c;   // its class overrides the switch: not thrown
            setCollision(reinterpret_cast<void*>(e),false);
            if(!collisionOf(e,flag,physics))return c;
        }
        c.flag=flag;c.physics=physics;c.off=!flag&&physics==0;return c;};
    a.inspect=[sp,porter,spawn,klass,q,rigOf,collisionOf](uint64_t e,const characters::Body& body)->Facts{
        Facts f;uint8_t want[16];
        if(!spawn->alive(e)||!characters::parseGuid(body.guid,want))return f;
        const std::string cls=klass(e);
        if(cls.empty())return f;
        f.read=true;
        f.humanoid=cls.find("Humanoid")!=std::string::npos||cls.find("Player")!=std::string::npos;
        // The resource reference: entity +0x58 -> handle {entry, manager | priority << 52} -> entry {String, hash, GUID, object}.
        uint64_t box=0,blk[2]{},obj=0;uint8_t guid[16]{};
        if(q(e+entityspawn::ResourceRef,box)&&box&&sp->readOnce(box,blk,sizeof blk)&&blk[0]&&sp->readOnce(blk[0]+entityspawn::EntryGuid,guid,16)){
            f.guidMatches=std::memcmp(guid,want,16)==0;
            if(q(blk[0]+entityspawn::EntryObject,obj))f.controlledResource=klass(obj)=="DSControlledEntityResource";}
        uint32_t count=0;uint64_t list=0;
        if(sp->read(e+game::Entity::ComponentCount,&count,4)&&count<=256&&q(e+game::Entity::Components,list)&&list){
            static const char* const bad[]={"AIIndividualComponent","DSAIIndividualComponent","AIBodyComponent","DSPlayerControllerComponent","HumanoidController"};
            for(uint32_t i=0;i<count;++i){uint64_t c=0;if(!q(list+8*uint64_t(i),c)||!c)continue;const std::string n=klass(c);
                for(const char* b:bad)if(n==b)f.controller=true;}}
        const Rig mine=rigOf(e);
        f.skinnedModel=mine.model;f.joints=mine.joints;
        std::vector<std::string> names=mine.names;
        f.layout=enemyanim::layoutHash(names);
        const uint64_t me=porter?porter():0;
        const Rig sam=me?rigOf(me):Rig{};
        f.namesMatch=mine.model&&sam.model&&mine.joints==int(JointCount)&&sam.joints==int(JointCount)&&
            (mine.skeleton==sam.skeleton||(names.size()==JointCount&&names==sam.names));
        for(const auto& n:names)if(n.empty())f.namesMatch=false;
        bool flag=false;int physics=-1;
        if(collisionOf(e,flag,physics)){f.collisionFlag=flag;f.physics=physics;}
        uint16_t id=0;
        if(sp->read(sp->base+posehook::Descriptor,&id,2)&&id){
            auto rd=[sp](uint64_t at,void* out,size_t n){return sp->read(at,out,n);};
            f.handlers=int(posehook::handlers(e,id,rd).size());}
        return f;};
    return a;
#endif
}
}
