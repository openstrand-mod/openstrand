#include "codepins.h"
#include "image.h"
#include "btprobe.h"
#include "../common/hash.h"
#include "codepatch.h"
#include "bts.h"
#include "enemyanim.h"
#include "moverclamp.h"
#include "mule_goal.h"
#include "actor_layout.h"
#include "mstate.h"
#include "posehook.h"
#include "wrapguard.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::btprobe {
namespace {
bool pointerLike(uint64_t p){return p>=0x10000&&p<0x0000800000000000ULL&&!(p&7);}
template<class T> std::optional<T> get(const discovery::Sampler& s,uint64_t at){T v{};if(!at||!s.read(at,&v,sizeof v))return std::nullopt;return v;}
std::optional<uint64_t> q(const discovery::Sampler& s,uint64_t at){return get<uint64_t>(s,at);}
std::string hex(uint64_t v){char t[24];std::snprintf(t,sizeof t,"0x%llx",(unsigned long long)v);return t;}
bool sane(const Vec3& v){for(double x:v)if(!std::isfinite(x)||std::fabs(x)>PlaceMaxM)return false;return true;}
double dist3(const Vec3& a,const Vec3& b){double d=0;for(int i=0;i<3;++i)d+=(a[size_t(i)]-b[size_t(i)])*(a[size_t(i)]-b[size_t(i)]);return std::sqrt(d);}
std::optional<Vec3> vec(const discovery::Sampler& s,uint64_t at){Vec3 v{};if(!at||!s.read(at,v.data(),24)||!sane(v))return std::nullopt;return v;}
// The entity of an actor: the weak link +0x68 less 0x20.
uint64_t entityOf(const discovery::Sampler& s,uint64_t actor){return actorlayout::actorEntity(s,actor);}
}
const char* kindName(Kind k){return k==Kind::Gazer?"gazer":k==Kind::Catcher?"catcher":"hands";}

// ---- enumerate ----
std::vector<Ref> enumerate(const discovery::Sampler& s,mod::ImageBase base,const CatcherActor& catcherActor){
    std::vector<Ref> out;
    for(const auto& g:bts::readGazers(s,base,true)){Ref r;r.kind=Kind::Gazer;r.actor=g.address;r.entity=entityOf(s,g.address);r.uuid=g.uuid;r.hasUuid=g.uuid!=std::array<uint8_t,16>{};out.push_back(r);}
    uint64_t C=0,records=0;int32_t n=0;
    if(s.read(base+game::DSCatcherManager::Slot,&C,8)&&C&&s.read(C+game::DSCatcherManager::RecordCount,&n,4)&&s.read(C+game::DSCatcherManager::Records,&records,8)&&records&&n>0&&n<=64)
        for(int32_t i=0;i<n;++i){uint8_t rec[game::CatcherRecord::Stride];if(!s.read(records+game::CatcherRecord::Stride*uint64_t(i),rec,sizeof rec)||rec[game::CatcherRecord::Ended])continue;
            uint64_t weak=0;uint32_t id=0;std::memcpy(&weak,rec,8);std::memcpy(&id,rec+game::CatcherRecord::Id,4);
            if(weak<game::WeakPtrRTTITarget::Bias||!pointerLike(weak-game::WeakPtrRTTITarget::Bias))continue;
            Ref r;r.kind=Kind::Catcher;r.entity=weak-game::WeakPtrRTTITarget::Bias;r.id=id;r.type=rec[game::CatcherRecord::Type];r.actor=catcherActor?catcherActor(id,r.type):0;
            out.push_back(r);}
    uint64_t H=0,weak=0;
    if(s.read(base+game::HunterManager::Slot,&H,8)&&H&&s.read(H+game::HunterManager::CrowdWeak,&weak,8)&&weak>game::WeakPtrRTTITarget::Bias&&pointerLike(weak-game::WeakPtrRTTITarget::Bias)){Ref r;r.kind=Kind::Hands;r.entity=weak-game::WeakPtrRTTITarget::Bias;out.push_back(r);}
    return out;
}
std::optional<Vec3> placeOf(const discovery::Sampler& s,const Ref& r){
    if(r.actor)if(auto p=vec(s,r.actor+game::GameActor::Place))return p;
    if(r.entity)return vec(s,r.entity+game::Entity::Position);
    return std::nullopt;
}

// ---- read ----
double yawOf(const float* m){return std::atan2(double(m[3]),double(m[0]))*180/3.14159265358979323846;}
std::array<float,9> basisOf(double yawDeg){
    const double a=yawDeg*3.14159265358979323846/180;const float c=float(std::cos(a)),sn=float(std::sin(a));
    return {c,-sn,0,sn,c,0,0,0,1};
}
std::optional<Skeleton> skeletonOf(const discovery::Sampler& s,uint64_t entity){
    uint64_t m=0,sk=0,b=0;int32_t k=0,n=0;
    if(!entity||!s.read(entity+game::Entity::Model,&m,8)||!pointerLike(m)||!s.read(m+0x250,&k,4)||k<0||k>1||!s.read(m+0x190+0x70ull*uint64_t(k),&sk,8)||!pointerLike(sk)
       ||!s.read(sk+0x20,&n,4)||n<=0||n>int32_t(MaxJoints)||!s.read(m+0x1a0+0x70ull*uint64_t(k),&b,8)||!pointerLike(b))return std::nullopt;
    return Skeleton{uint32_t(n),b};
}
uint32_t poseHash(const std::vector<float>& j){
    uint32_t h=common::Fnv32Basis;
    for(size_t i=0;i+3<j.size();i+=12)for(size_t c=0;c<4;++c){const long v=std::lround(double(j[i+c])*128);const uint8_t b=uint8_t(int8_t(std::max(-128L,std::min(127L,v))));h=common::fnv1a32Bytes(&b,1,h);}
    return h;
}
namespace {
std::optional<std::vector<float>> jointsOf(const discovery::Sampler& s,uint64_t entity,uint32_t* count=nullptr){
    const auto sk=skeletonOf(s,entity);if(!sk)return std::nullopt;
    std::vector<float> v(size_t(sk->joints)*12);if(!s.read(sk->at,v.data(),v.size()*4))return std::nullopt;
    if(count){*count=sk->joints;}
    return v;}
}
std::optional<std::pair<double,double>> poseDiff(const discovery::Sampler& s,uint64_t e1,uint64_t e2){
    const auto x=jointsOf(s,e1),y=jointsOf(s,e2);if(!x||!y||x->size()!=y->size())return std::nullopt;
    double sum=0,mx=0;unsigned used=0;
    for(size_t j=0;j*12<x->size();++j){const float* u=&(*x)[j*12];const float* v=&(*y)[j*12];
        const double nu=std::sqrt(double(u[0])*u[0]+double(u[1])*u[1]+double(u[2])*u[2]+double(u[3])*u[3]),nv=std::sqrt(double(v[0])*v[0]+double(v[1])*v[1]+double(v[2])*v[2]+double(v[3])*v[3]);
        if(!(nu>0.5&&nu<1.5&&nv>0.5&&nv<1.5))continue;
        const double d=std::min(1.0,std::fabs((double(u[0])*v[0]+double(u[1])*v[1]+double(u[2])*v[2]+double(u[3])*v[3])/(nu*nv)));
        const double ang=2*std::acos(d)*180/3.14159265358979;sum+=ang;mx=std::max(mx,ang);++used;}
    if(!used)return std::nullopt;
    return std::make_pair(sum/used,mx);
}
namespace {
std::optional<std::vector<Comp>> componentsOf(const discovery::Sampler& s,mod::ImageBase base,uint64_t entity){
    uint32_t n=0;auto array=q(s,entity+game::Entity::Components);
    if(!s.read(entity+game::Entity::ComponentCount,&n,4)||!array||(n&&!pointerLike(*array))||n>256)return std::nullopt;
    std::vector<Comp> out;
    for(uint32_t i=0;i<n;++i){auto p=q(s,*array+8*uint64_t(i));if(!p||!pointerLike(*p))continue;
        Comp c;c.address=*p;if(auto v=q(s,*p)){c.vtable=*v;if(auto name=actorlayout::className(s,base,*v))c.name=*name;}out.push_back(c);}
    return out;
}
const Comp* byName(const std::vector<Comp>& v,const char* name){for(const auto& c:v)if(c.name==name)return &c;return nullptr;}
std::optional<Anim> animOf(const discovery::Sampler& s,uint64_t entity,const std::vector<Comp>& comps){
    for(const auto& c:comps){
        if(c.name.find("AnimationManager")==std::string::npos)continue;
        uint32_t n=0;uint64_t slots=0,owner=0;
        if(!s.read(c.address+0x50,&n,4)||!n||n>MaxRecords||!s.read(c.address+0x58,&slots,8)||!pointerLike(slots)||!s.read(c.address+game::EntityComponent::Owner,&owner,8)||owner!=entity)continue;
        Anim a;a.manager=c.address;a.name=c.name;a.records=n;std::vector<std::string> names(n);
        for(uint32_t i=0;i<n;++i){uint64_t nm=0;char t[48]{};uint32_t raw=0;
            if(q(s,slots+48ull*i).has_value()){nm=*q(s,slots+48ull*i);if(pointerLike(nm))s.read(nm,t,sizeof t-1);}
            names[i]=t;
            if(s.read(slots+48ull*i+0x20,&raw,4)){if(raw==0)++a.zeros;else if(raw==1)++a.bools;else if(raw&0xffffff00u)++a.floats;else ++a.other;}}
        for(uint32_t i=0;i<n&&a.first.size()<6;++i)if(!names[i].empty())a.first.push_back(names[i]);
        a.layout=enemyanim::layoutHash(names);
        return a;}
    return std::nullopt;
}
Ai aiOf(const discovery::Sampler& s,mod::ImageBase base,uint64_t entity,const std::vector<Comp>& comps){
    Ai a;
    const Comp* c=nullptr;
    for(const auto& k:comps)if(k.vtable==base+mulegoal::DsComponentVtable){c=&k;break;}
    if(!c){a.why=byName(comps,"AIIndividualComponent")?"only the base AIIndividualComponent (not the DS class)":"the entity has no DSAIIndividualComponent";return a;}
    a.component=c->address;
    a.owner=q(s,c->address+actorlayout::ComponentOwner)==std::optional<uint64_t>(entity);
    a.ai=q(s,c->address+mulegoal::ComponentAi);a.aiAgain=q(s,c->address+mulegoal::ComponentAiAgain);
    if(!a.ai||!pointerLike(*a.ai)){a.why="the AI pointer does not read";return a;}
#ifndef MUTANT_BTPROBE_AGREE
    a.agree=a.aiAgain&&*a.aiAgain==*a.ai;
#else
    a.agree=true;
#endif
    const auto vt=q(s,*a.ai);
#ifndef MUTANT_BTPROBE_AI_CLASS
    a.classOk=vt&&*vt==base+mulegoal::AiVtable;
#else
    a.classOk=true;
#endif
    a.sleep=get<uint8_t>(s,*a.ai+mulegoal::AiState);
    a.alert=get<int32_t>(s,*a.ai+actorlayout::AiAlert);a.wanted=get<int32_t>(s,*a.ai+actorlayout::AiWanted);a.target=q(s,*a.ai+actorlayout::AiTarget);
    if(!a.owner)a.why="the component's owner is not this entity";
    else if(!a.agree)a.why="the component's two AI pointers differ";
    else if(!a.classOk)a.why="the AI is not a DSAIIndividual";
    else if(!a.sleep)a.why="the AI's state byte does not read";
    return a;
}
}
Ai aiOfEntity(const discovery::Sampler& s,mod::ImageBase base,uint64_t entity){
    const auto comps=componentsOf(s,base,entity);
    if(!comps){Ai a;a.why="the entity's components do not read";return a;}
    return aiOf(s,base,entity,*comps);
}
Bt read(const discovery::Sampler& s,mod::ImageBase base,const Ref& r,const Vec3& porter,bool porterKnown){
    Bt b;b.ref=r;
    if(r.actor){b.actorPlace=vec(s,r.actor+game::GameActor::Place);b.live=get<uint8_t>(s,r.actor+game::GameActor::Live);b.lod=get<uint32_t>(s,r.actor+game::GameActor::Lod);
        float basis[9]{};if(s.read(r.actor+ActorBasis,basis,sizeof basis)&&std::isfinite(basis[0])&&std::isfinite(basis[3]))b.yaw=yawOf(basis);}
    if(r.entity){b.entityPlace=vec(s,r.entity+game::Entity::Position);
        if(!b.yaw){float basis[9]{};if(s.read(r.entity+game::Entity::Rotation,basis,sizeof basis)&&std::isfinite(basis[0])&&std::isfinite(basis[3]))b.yaw=yawOf(basis);}}
    if(porterKnown)if(const auto p=placeOf(s,r))b.distance=dist3(*p,porter);
    if(r.entity)b.components=componentsOf(s,base,r.entity);
    if(r.entity&&b.components){b.anim=animOf(s,r.entity,*b.components);b.ai=aiOf(s,base,r.entity,*b.components);}
    if(r.entity){b.skeleton=skeletonOf(s,r.entity);
        if(b.skeleton){std::vector<float> j(size_t(b.skeleton->joints)*12);if(s.read(b.skeleton->at,j.data(),j.size()*4))b.poseHash=poseHash(j);}
        uint16_t id=0;
        if(s.read(base+posehook::Descriptor,&id,2)&&id){
            auto rd=[&](uint64_t at,void* out,size_t n){return s.read(at,out,n);};
            const auto hs=posehook::handlers(r.entity,id,rd);b.handlers=uint32_t(hs.size());
            for(const auto& h:hs){std::string name="?";if(const auto vt=q(s,h.object))if(const auto c=actorlayout::className(s,base,*vt))name=*c;
                b.handlerClasses.push_back(name+"@"+(h.fn>=base?hex(h.fn-base):hex(h.fn)));}}}
    if(r.kind==Kind::Gazer&&r.actor){
        const uint64_t a=r.actor;
        b.suspended=get<uint32_t>(s,a+ActorSuspend)?std::optional<uint8_t>(uint8_t(*get<uint32_t>(s,a+ActorSuspend)>>1&1)):std::nullopt;
        b.life=get<float>(s,a+ActorLife);b.phase=get<uint8_t>(s,a+ActorPhase);b.timer=get<float>(s,a+ActorPhaseTimer);b.npc=get<uint32_t>(s,a+ActorNpc);
        b.flags=get<uint32_t>(s,a+ActorFlags);b.dist=get<float>(s,a+ActorDistance);b.state120=get<float>(s,a+ActorState120);b.state12c=get<uint8_t>(s,a+ActorState12c);
        if(b.components)if(const Comp* k=byName(*b.components,"DSGazerNoPerceptionKnowledgeComponent")){
            b.k=k->address;
            const auto owner=q(s,k->address+KOwner);
#ifndef MUTANT_BTPROBE_OWNER
            b.kValid=k->vtable==base+KnowledgeVtable&&owner==std::optional<uint64_t>(r.entity);
#else
            b.kValid=k->vtable==base+KnowledgeVtable;   // the mutant: a K of another entity is taken
#endif
            if(b.kValid){b.rate=get<float>(s,k->address+KRate);b.source=get<uint8_t>(s,k->address+KSource);b.kState=q(s,k->address+KState);
                b.kStateIsActor=b.kState&&*b.kState==a+ActorState;b.kParam=q(s,k->address+KParam);b.kHistory=q(s,k->address+KHistory);
                b.kRaw.resize(KRawBytes);if(!s.read(k->address,b.kRaw.data(),KRawBytes))b.kRaw.clear();}}}
    if(r.kind==Kind::Catcher&&r.entity&&b.components)if(const Comp* c=[&]()->const Comp*{for(const auto& k:*b.components)if(k.vtable==base+game::DSCatcherBaseComponent::Vtable)return &k;return nullptr;}()){
        const auto owner=q(s,c->address+game::EntityComponent::Owner);
        if(owner==std::optional<uint64_t>(r.entity)){b.baseComponent=c->address;b.full=get<float>(s,c->address+game::DSCatcherBaseComponent::Full);b.life=get<float>(s,c->address+game::DSCatcherBaseComponent::Life);
            b.shown=get<float>(s,c->address+game::DSCatcherBaseComponent::Bar);b.target=vec(s,c->address+game::DSCatcherBaseComponent::Target);}}
    if(r.kind==Kind::Catcher&&r.actor){b.lod=get<uint32_t>(s,r.actor+game::GameActor::Lod);}
    if(r.kind==Kind::Hands&&r.entity&&b.components)for(const auto& c:*b.components)if(c.name=="DSHunterCrowdComponent"){
        b.baseComponent=c.address;b.crowdState=get<uint8_t>(s,c.address+CrowdState);b.centre=vec(s,c.address+CrowdCentre);break;}
    return b;
}

// ---- lines ----
namespace {
using Value=std::optional<std::string>;
Value num(double v,int digits=2){if(!std::isfinite(v))return std::nullopt;char t[40];std::snprintf(t,sizeof t,"%.*f",digits,v);return std::string(t);}
template<class T> Value n(const std::optional<T>& v){return v?Value(std::to_string(*v)):std::nullopt;}
Value f(const std::optional<float>& v,int digits=3){return v?num(double(*v),digits):std::nullopt;}
Value h(const std::optional<uint64_t>& v){return v?Value(hex(*v)):std::nullopt;}
Value h32(const std::optional<uint32_t>& v){return v?Value(hex(*v)):std::nullopt;}
Value pos(const std::optional<Vec3>& v){if(!v)return std::nullopt;return *num((*v)[0])+","+*num((*v)[1])+","+*num((*v)[2]);}
Value yawv(const std::optional<double>& v){return v?num(*v,1):std::nullopt;}
std::string uuidText(const Ref& r){if(!r.hasUuid)return {};char t[40];for(size_t i=0;i<16;++i)std::snprintf(t+2*i,3,"%02x",r.uuid[i]);return t;}
}
std::string listLine(unsigned row,const Bt& b,mod::ImageBase base){
    mstate::Words w;const Ref& r=b.ref;
    w.put("row",std::string("bt")).put("id",std::to_string(row)).put("kind",std::string(kindName(r.kind))).put("actor",r.actor?Value(hex(r.actor)):std::nullopt)
     .put("fight_id",r.kind==Kind::Catcher?Value(std::to_string(r.id)):std::nullopt).put("type",r.kind==Kind::Catcher?Value(std::to_string(r.type)):std::nullopt)
     .put("uuid",r.hasUuid?Value(uuidText(r)):std::nullopt).put("entity",r.entity?Value(hex(r.entity)):std::nullopt)
     .put("dist",b.distance?num(*b.distance,1):std::nullopt).put("actor_place",pos(b.actorPlace)).put("entity_place",pos(b.entityPlace)).put("yaw",yawv(b.yaw))
     .put("live",n(b.live)).put("lod",n(b.lod)).put("flags",h32(b.flags)).put("suspended",n(b.suspended)).put("life",f(b.life)).put("phase",n(b.phase)).put("phase_timer",f(b.timer))
     .put("npc",h32(b.npc)).put("dist_to_sam",f(b.dist,1)).put("state120",f(b.state120)).put("state12c",n(b.state12c));
    w.put("k",h(b.k)).put("k_valid",b.k?Value(b.kValid?"1":"0"):std::nullopt).put("k_rate",f(b.rate)).put("k_source",n(b.source)).put("k_state",h(b.kState))
     .put("kstate_is_actor_e8",b.kState?Value(b.kStateIsActor?"1":"0"):std::nullopt).put("k_param",h(b.kParam)).put("k_history",h(b.kHistory));
    if(!b.kRaw.empty()){std::string t;for(size_t i=0;i+4<=b.kRaw.size();i+=4){uint32_t v;std::memcpy(&v,&b.kRaw[i],4);if(i)t+=",";char x[12];std::snprintf(x,sizeof x,"%x",v);t+=x;}w.put("k_raw",t);}
    w.put("full",f(b.full)).put("shown",f(b.shown)).put("target",pos(b.target)).put("crowd_state",n(b.crowdState)).put("crowd_centre",pos(b.centre));
    if(b.components){std::string t;for(const auto& c:*b.components){if(!t.empty())t+=",";t+=(c.name.empty()?"?":c.name)+"@"+(c.vtable>=base?hex(c.vtable-base):hex(c.vtable));}w.put("components",t.empty()?Value(std::string("none")):Value(t));}
    else w.put("components",std::nullopt);
    if(b.anim){std::string t=b.anim->name+":"+std::to_string(b.anim->records)+" bool~"+std::to_string(b.anim->bools)+" float~"+std::to_string(b.anim->floats)+" zero~"+std::to_string(b.anim->zeros)+" other~"+std::to_string(b.anim->other);
        for(auto& c:t){if(c==' ')c='_';}
        w.put("anim",t).put("anim_layout",h32(b.anim->layout));
        std::string names;for(const auto& x:b.anim->first){if(!names.empty())names+=",";names+=x;}w.put("anim_first",names);}
    else w.put("anim",std::string("none"));
    w.put("ai",h(b.ai.ai)).put("ai_sleep",n(b.ai.sleep)).put("ai_class_ok",b.ai.ai?Value(b.ai.classOk?"1":"0"):std::nullopt).put("ai_agree",b.ai.ai?Value(b.ai.agree?"1":"0"):std::nullopt)
     .put("ai_alert",n(b.ai.alert)).put("ai_wanted",n(b.ai.wanted)).put("ai_target",h(b.ai.target)).put("ai_why",b.ai.why.empty()?std::nullopt:Value(b.ai.why));
    w.put("joints",b.skeleton?Value(std::to_string(b.skeleton->joints)):std::nullopt).put("pose_hash",h32(b.poseHash)).put("pose_handlers",n(b.handlers));
    if(!b.handlerClasses.empty()){std::string t;for(const auto& x:b.handlerClasses){if(!t.empty())t+=",";t+=x;}w.put("handler_classes",t);}
    return w.line("BTPROBE");
}
std::string watchLine(const Bt& b,mod::ImageBase,uint32_t ms,const std::optional<uint32_t>& hash){
    mstate::Words w;const Ref& r=b.ref;
    w.put("row",std::string("watch")).put("ms",std::to_string(ms)).put("kind",std::string(kindName(r.kind))).put("actor",r.actor?Value(hex(r.actor)):std::nullopt)
     .put("actor_place",pos(b.actorPlace)).put("entity_place",pos(b.entityPlace)).put("yaw",yawv(b.yaw)).put("lod",n(b.lod)).put("phase",n(b.phase)).put("phase_timer",f(b.timer))
     .put("state12c",n(b.state12c)).put("crowd_state",n(b.crowdState)).put("rate",f(b.rate)).put("source",n(b.source)).put("npc",h32(b.npc)).put("state120",f(b.state120))
     .put("life",f(b.life)).put("ai_sleep",n(b.ai.sleep)).put("alert",n(b.ai.alert)).put("wanted",n(b.ai.wanted)).put("ai_target",h(b.ai.target)).put("target",pos(b.target))
     .put("suspended",n(b.suspended)).put("pose_hash",h32(hash)).put("sam_dist",f(b.dist,1)).put("dist",b.distance?num(*b.distance,1):std::nullopt);
    return w.line("BTPROBE");
}

// ---- pins ----
// The leading bytes of each function, per build [dis, read from both executables]: -1 is a displacement the other
// build or a rebuild moves. The Xbox build's own copies are recompiled, so their bytes differ.
const codepins::Table& pauseTable(){
    static const codepins::Table t={
        {"knowledge update",FnKnowledgeUpdate,{0x4c,0x8b,0xdc,0x41,0x56,0x48,0x81,0xec,0xe0,0x02,0x00,0x00,0x48,0x8b,0x05,0x5d},
#ifndef MUTANT_BTPROBE_PIN_STEAM_BYTES
            {{"xbox",{0x4c,0x8b,0xdc,0x41,0x55,0x48,0x81,0xec,0x50,0x03,0x00,0x00,0x48,0x8b,0x05,-1}}}
#endif
        },
        {"actor update",FnActorUpdate,{0x41,0x56,0x48,0x81,0xec,0xc0,0x01,0x00,0x00,0xc5,0xf8,0x29,0xbc,0x24,0x80,0x01},
#ifndef MUTANT_BTPROBE_PIN_STEAM_BYTES
            {{"xbox",{0x41,0x56,0x48,0x81,0xec,0x20,0x02,0x00,0x00,0xc5,0x78,0x29,0xac,0x24,0x80,0x01}}}
#endif
        },
        {"suspended test",FnSuspended,{0x8b,0x81,0x88,0x00,0x00,0x00,0xd1,0xe8,0x24,0x01,0xc3}}};   // the same bytes on the Xbox build
    return t;
}
const codepins::Table& placeTable(){
    static const codepins::Table t={
        {"actor transform setter",FnActorPlace,{moverclamp::ActorSetBytes.begin(),moverclamp::ActorSetBytes.end()},
#ifndef MUTANT_BTPROBE_PIN_STEAM_BYTES
            {{"xbox",{moverclamp::XboxActorSetBytes.begin(),moverclamp::XboxActorSetBytes.end()}}}
#endif
        },
        {"entity transform setter",FnEntityPlace,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x99,0x88,0x02,0x00,0x00},
#ifndef MUTANT_BTPROBE_PIN_STEAM_BYTES
            {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x99,0x88,0x02,0x00,0x00}}}
#endif
        }};
    return t;
}
std::string pauseCheck(const discovery::Sampler& s,mod::ImageBase base){
    uint64_t v=0;
    if(!s.read(base+KnowledgeVtable+SlotKnowledgeUpdate,&v,8))return "the knowledge class's vtable is unreadable";
    if(v!=base+FnKnowledgeUpdate)return "the knowledge update slot holds another function";
    if(!s.read(base+game::DSGazerGameActor::Vtable+SlotActorUpdate,&v,8))return "the gazer actor's vtable is unreadable";
    if(v!=base+FnActorUpdate)return "the gazer actor update slot holds another function";
    if(!s.read(base+game::DSGazerGameActor::Vtable+SlotActorSuspended,&v,8))return "the gazer actor's vtable is unreadable";
    if(v!=base+FnSuspended)return "the suspended-test slot holds another function";
#ifndef MUTANT_BTPROBE_PINS
    if(!codepins::differs(s,pauseTable()[0]).empty())return "the knowledge update's bytes differ from the supported builds";
    if(!codepins::differs(s,pauseTable()[1]).empty())return "the actor update's bytes differ from the supported builds";
    if(!codepins::differs(s,pauseTable()[2]).empty())return "the suspended test's bytes differ from the supported builds";
#endif
    return {};
}
std::string placeCheck(const discovery::Sampler& s,mod::ImageBase base,uint64_t actor){
    uint64_t vt=0,slot=0;
    if(!actor||!s.read(actor,&vt,8)||!pointerLike(vt)||!s.read(vt+SlotActorPlace,&slot,8))return "the actor's vtable is unreadable";
    if(slot!=base+FnActorPlace)return "the actor's placement slot holds another function (a detour is installed?)";
#ifndef MUTANT_BTPROBE_PINS
    if(!codepins::differs(s,placeTable()[0]).empty())return "the actor transform setter 0x22f8aa0 differs from the supported builds";
    if(!codepins::differs(s,placeTable()[1]).empty())return "the entity transform setter 0x22dff80 differs from the supported builds";
#endif
    return {};
}

// ---- lines ----
namespace {
std::vector<std::string> split(const std::string& t){std::istringstream in(t);std::vector<std::string> w;for(std::string x;in>>x;)w.push_back(x);return w;}
std::optional<uint32_t> whole(const std::string& t,uint32_t lo,uint32_t hi){
    if(t.empty()||t.size()>9||t.find_first_not_of("0123456789")!=std::string::npos)return std::nullopt;
    const unsigned long v=std::stoul(t);if(v<lo||v>hi)return std::nullopt;return uint32_t(v);}
std::optional<double> real(const std::string& t){
    if(t.empty()||t.size()>16||t.find_first_not_of("-.0123456789")!=std::string::npos)return std::nullopt;
    char* end=nullptr;const double v=std::strtod(t.c_str(),&end);if(!end||*end||!std::isfinite(v))return std::nullopt;return v;}
bool idToken(const std::string& t){
    if(t.size()>2&&t[0]=='0'&&t[1]=='x')return t.size()<=18&&t.find_first_not_of("0123456789abcdefABCDEF",2)==std::string::npos;
    return whole(t,1,9999).has_value();}
}
std::optional<Command> parse(const std::string& line,const std::string& stamp){
    auto w=split(line);
    if(stamp.empty()||w.size()<3||w[0]!="btprobe"||w.back()!=stamp)return std::nullopt;
    w.pop_back();Command c;const std::string& v=w[1];
    if(v=="list"||v=="off"){if(w.size()!=2)return std::nullopt;c.verb=v=="list"?Verb::List:Verb::Off;return c;}
    if(v=="sleep"||v=="wake"||v=="hold"){if(w.size()!=3||!idToken(w[2]))return std::nullopt;c.verb=v=="sleep"?Verb::Sleep:v=="wake"?Verb::Wake:Verb::Hold;c.id=w[2];return c;}
    if(v=="watch"){if(w.size()!=4||!idToken(w[2]))return std::nullopt;const auto s=whole(w[3],1,WatchMaxS);if(!s)return std::nullopt;c.verb=Verb::Watch;c.id=w[2];c.seconds=*s;return c;}
    if(v=="pause"){
        if(w.size()<4||w.size()>5||!idToken(w[2])||(w[3]!="on"&&w[3]!="off"))return std::nullopt;
        if(w.size()==5){if(w[4]!="actor"||w[3]!="on")return std::nullopt;c.actor=true;}
        c.verb=Verb::Pause;c.id=w[2];c.on=w[3]=="on";return c;}
    if(v=="place"){
        if(w.size()<6||w.size()>7||!idToken(w[2]))return std::nullopt;
        for(size_t i=0;i<3;++i){const auto x=real(w[3+i]);if(!x)return std::nullopt;c.at[i]=*x;}
        if(w.size()==7){const auto y=real(w[6]);if(!y)return std::nullopt;c.yaw=*y;}
        c.verb=Verb::Place;c.id=w[2];return c;}
    if(v=="pose"){
        if(w.size()<4||w.size()>6||!idToken(w[2])||(w[3]!="on"&&w[3]!="off"))return std::nullopt;
        c.verb=Verb::Pose;c.id=w[2];c.on=w[3]=="on";
        if(w.size()==6){if(w[4]!="bend"||!c.on)return std::nullopt;const auto j=whole(w[5],0,MaxJoints-1);if(!j)return std::nullopt;c.bend=int(*j);}
        else if(w.size()==5)return std::nullopt;
        return c;}
    if(v=="copy"){if(w.size()!=4||!idToken(w[2])||!idToken(w[3])||w[2]==w[3])return std::nullopt;c.verb=Verb::Copy;c.id=w[2];c.id2=w[3];return c;}
    return std::nullopt;
}
const char* refusal(const Gate& g){
#ifndef MUTANT_BTPROBE_GATE
    if(g.release)return "refused in a release build (lab only)";
#endif
    if(!g.lab)return "needs puppet_probe (the lab's command files)";
    return "";
}

// ---- the pose table ----
std::array<float,4> bend(const std::array<float,4>& q,double deg){
#ifndef MUTANT_BTPROBE_BEND
    const double h=deg*3.14159265358979323846/360;
#else
    const double h=deg*3.14159265358979323846/180;   // the mutant: the full angle in the half-angle slot
#endif
    const double rx=std::sin(h),rw=std::cos(h);
    const double x=q[0],y=q[1],z=q[2],w=q[3];
    std::array<double,4> r{w*rx+x*rw,y*rw+z*rx,z*rw-y*rx,w*rw-x*rx};   // q * (rx,0,0,rw)
    const double len=std::sqrt(r[0]*r[0]+r[1]*r[1]+r[2]*r[2]+r[3]*r[3]);
    if(!(len>0))return q;
    return {float(r[0]/len),float(r[1]/len),float(r[2]/len),float(r[3]/len)};
}
namespace {
struct PoseSlot {
    std::atomic<uint64_t> entity{0};std::atomic<int32_t> bend{-1};std::atomic<float> deg{float(BendDeg)};std::atomic<uint8_t> copy{0};
    std::atomic<uint64_t> calls{0},bent{0},copied{0},skipped{0};std::atomic<uint32_t> seq{0},count{0};
    std::atomic<uint32_t> last[4]{};std::atomic<uint32_t> haveLast{0};
    std::atomic<uint32_t> buf[MaxJoints*12];
};
PoseSlot* poseSlots(){static PoseSlot s[PoseSlots];return s;}
PoseSlot* poseSlotOf(uint64_t entity){if(!entity)return nullptr;PoseSlot* s=poseSlots();for(size_t i=0;i<PoseSlots;++i)if(s[i].entity.load(std::memory_order_acquire)==entity)return &s[i];return nullptr;}
}
void poseWatch(const std::vector<PoseSpec>& specs){
    PoseSlot* s=poseSlots();
    for(size_t i=0;i<PoseSlots;++i){const uint64_t e=s[i].entity.load(std::memory_order_relaxed);bool keep=false;for(const auto& p:specs)keep=keep||(p.entity==e&&e);if(!keep&&e){s[i].entity.store(0,std::memory_order_release);}}
    for(const auto& p:specs){
        if(!p.entity){continue;}
        PoseSlot* t=poseSlotOf(p.entity);
        if(!t)for(size_t i=0;i<PoseSlots;++i)if(!s[i].entity.load(std::memory_order_relaxed)){t=&s[i];
            t->calls=0;t->bent=0;t->copied=0;t->skipped=0;t->count=0;t->haveLast=0;t->entity.store(p.entity,std::memory_order_release);break;}
        if(!t)continue;
        t->bend.store(p.bend,std::memory_order_relaxed);t->deg.store(p.deg,std::memory_order_relaxed);t->copy.store(p.copy?1:0,std::memory_order_relaxed);
        if(!p.copy)t->count.store(0,std::memory_order_relaxed);}
}
void poseCopyPublish(uint64_t entity,const uint8_t* joints,uint32_t count){
    PoseSlot* s=poseSlotOf(entity);if(!s||!joints||!count||count>MaxJoints)return;
    const uint32_t a=s->seq.load(std::memory_order_relaxed);s->seq.store(a|1,std::memory_order_release);
    for(size_t i=0;i<size_t(count)*12;++i){uint32_t w;std::memcpy(&w,joints+4*i,4);s->buf[i].store(w,std::memory_order_relaxed);}
    s->count.store(count,std::memory_order_relaxed);
    s->seq.store((a|1)+1,std::memory_order_release);
}
PoseCounts poseCounts(uint64_t entity){
    PoseCounts c;if(PoseSlot* s=poseSlotOf(entity)){c.calls=s->calls;c.bent=s->bent;c.copied=s->copied;c.skipped=s->skipped;}return c;}
std::optional<std::array<float,4>> poseLastBend(uint64_t entity){
    PoseSlot* s=poseSlotOf(entity);if(!s||!s->haveLast.load(std::memory_order_acquire))return std::nullopt;
    std::array<float,4> q{};for(size_t i=0;i<4;++i){uint32_t w=s->last[i].load(std::memory_order_relaxed);std::memcpy(&q[i],&w,4);}return q;}
void applyPose(uint64_t entity,void* joints,uint32_t room){
    PoseSlot* s=poseSlotOf(entity);if(!s||!joints)return;
    s->calls.fetch_add(1,std::memory_order_relaxed);
    auto* j=static_cast<uint8_t*>(joints);
    if(s->copy.load(std::memory_order_relaxed)){
        thread_local std::vector<uint32_t> tmp(MaxJoints*12);bool done=false;
        for(int attempt=0;attempt<3&&!done;++attempt){
            const uint32_t a=s->seq.load(std::memory_order_acquire);if(a&1)continue;
            const uint32_t n=s->count.load(std::memory_order_relaxed);
            if(!n||n>MaxJoints)break;
            for(size_t i=0;i<size_t(n)*12;++i)tmp[i]=s->buf[i].load(std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_acquire);
            if(s->seq.load(std::memory_order_relaxed)!=a)continue;
#ifndef MUTANT_BTPROBE_COPY_COUNT
            if(n>room)break;   // a pose of more joints than this block holds: nothing written
#endif
            for(uint32_t k=1;k<n;++k)std::memcpy(j+size_t(k)*posehook::JointBytes,&tmp[size_t(k)*12],posehook::JointBytes);   // the root is the receiver's own
            s->copied.fetch_add(1,std::memory_order_relaxed);done=true;}
        if(!done)s->skipped.fetch_add(1,std::memory_order_relaxed);}
    const int b=s->bend.load(std::memory_order_relaxed);
    if(b>=0&&uint32_t(b)<room){
        std::array<float,4> q{};std::memcpy(q.data(),j+size_t(b)*posehook::JointBytes,16);
        const double len=std::sqrt(double(q[0])*q[0]+double(q[1])*q[1]+double(q[2])*q[2]+double(q[3])*q[3]);
        if(len>0.5&&len<1.5){const auto r=bend(q,double(s->deg.load(std::memory_order_relaxed)));std::memcpy(j+size_t(b)*posehook::JointBytes,r.data(),16);
            for(size_t i=0;i<4;++i){uint32_t w;std::memcpy(&w,&r[i],4);s->last[i].store(w,std::memory_order_relaxed);}
            s->haveLast.store(1,std::memory_order_release);s->bent.fetch_add(1,std::memory_order_relaxed);}}
}

// ---- the skip set and the knowledge wrap ----
void SkipSet::set(const std::vector<uint64_t>& v){
    for(auto& a:a_)a.store(0,std::memory_order_release);
    size_t i=0;for(uint64_t x:v)if(x&&i<Size)a_[i++].store(x,std::memory_order_release);}
bool SkipSet::has(uint64_t x) const {if(!x)return false;for(const auto& a:a_)if(a.load(std::memory_order_acquire)==x)return true;return false;}
size_t SkipSet::used() const {size_t n=0;for(const auto& a:a_)n+=a.load(std::memory_order_relaxed)!=0;return n;}
SkipSet& knowledgeSkips(){static SkipSet s;return s;}
namespace {std::atomic<uint64_t> skipped_{0};}
uint64_t knowledgeSkipped(){return skipped_.load(std::memory_order_relaxed);}
#ifdef _WIN32
namespace {
using KnowledgeFn=void(*)(uint64_t,float,uint64_t);
KnowledgeFn origKnowledge=nullptr;bool pauseInstalled=false;
// [dis 0x29a84c0] void f(K, float dt, longlong* p3): returns nothing; skipped whole for the K of a paused gazer.
void wrapKnowledge(uint64_t k,float dt,uint64_t p3){
    const wrapguard::Scope inside;
#ifndef MUTANT_BTPROBE_ALL_SKIP
    if(knowledgeSkips().has(k)){skipped_.fetch_add(1,std::memory_order_relaxed);return;}
#else
    skipped_.fetch_add(1,std::memory_order_relaxed);return;   // the mutant: every gazer's knowledge frozen
#endif
    origKnowledge(k,dt,p3);}
// The knowledge update slot of the gazers' vtable (codepatch.h).
codepatch::Group& pauseSlot(){static codepatch::Group g("btprobe pause");return g;}
bool safeRead(uint64_t at,void* out,size_t n){SIZE_T got=0;return at>=0x10000&&at<0x800000000000ULL&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(at),out,n,&got)&&got==n;}
}
std::string installPause(mod::ImageBase base){
    if(pauseInstalled)return {};
    discovery::Sampler s([](uint64_t a,void* o,size_t n){return safeRead(a,o,n);},base);
    const std::string why=pauseCheck(s,base);if(!why.empty())return why;
    origKnowledge=reinterpret_cast<KnowledgeFn>(base+FnKnowledgeUpdate);
    std::string no;
    if(!pauseSlot().apply({codepatch::slot("knowledge update",base+KnowledgeVtable+SlotKnowledgeUpdate,reinterpret_cast<uint64_t>(&wrapKnowledge))},no))return no;
    pauseInstalled=true;return {};
}
std::string uninstallPause(mod::ImageBase base){
    if(!pauseInstalled)return {};
    auto* slot=reinterpret_cast<std::atomic<uint64_t>*>(base+KnowledgeVtable+SlotKnowledgeUpdate);
    const uint64_t now=slot->load(std::memory_order_acquire);
    if(now!=reinterpret_cast<uint64_t>(&wrapKnowledge)&&now!=base+FnKnowledgeUpdate)return "the knowledge slot holds another function than this module's wrap";
    if(std::string no;!pauseSlot().restore(no))return no;
    knowledgeSkips().set({});pauseInstalled=false;return {};
}
Native native(discovery::Sampler& sm){
    Native n;const mod::ImageBase B=sm.base;
    n.setEntity=[B](uint64_t e,const bossapi::Transform* t){reinterpret_cast<void(*)(uint64_t,const bossapi::Transform*)>(B+FnEntityPlace)(e,t);};
    n.setActor=[B](uint64_t a,const bossapi::Transform* t){reinterpret_cast<void(*)(uint64_t,const bossapi::Transform*)>(B+FnActorPlace)(a,t);};
    try{auto aware=mulegoal::nativeAware(sm);n.sleep=aware.sleep;n.wake=aware.wake;}catch(const std::exception& e){n.unavailable=e.what();}
    n.pauseInstall=[B](){return installPause(B);};
    n.pauseSet=[](const std::vector<uint64_t>& v){knowledgeSkips().set(v);};
    n.bit=[](uint64_t at,uint32_t mask,bool on){
        MEMORY_BASIC_INFORMATION m{};
        if(!at||(at&3)||!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof m)||m.State!=MEM_COMMIT||!(m.Protect&(PAGE_READWRITE|PAGE_EXECUTE_READWRITE)))return false;
        auto* a=reinterpret_cast<std::atomic<uint32_t>*>(at);if(on)a->fetch_or(mask);else a->fetch_and(~mask);return true;};
    return n;
}
#else
std::string installPause(uint64_t){return "Windows only";}
std::string uninstallPause(uint64_t){return {};}
Native native(discovery::Sampler&){throw std::runtime_error("btprobe needs Windows");}
#endif

// ---- the probe ----
namespace {
std::string say(const char* verb,bool ok,const std::string& text){
    mstate::Words w;w.put("row",std::string("answer")).put("verb",std::string(verb)).put("result",std::string(ok?"ok":"refused")).put(ok?"info":"why",text.empty()?std::nullopt:std::optional<std::string>(text));
    return w.line("BTPROBE");}
bossapi::Transform transformOf(const Vec3& at,const std::array<float,9>& m){bossapi::Transform t{};for(size_t i=0;i<3;++i)t.position[i]=at[i];for(size_t i=0;i<9;++i)t.basis[i]=m[i];return t;}
std::optional<std::array<float,9>> basisAt(const discovery::Sampler& s,uint64_t at){std::array<float,9> m{};if(!at||!s.read(at,m.data(),36))return std::nullopt;for(float x:m)if(!std::isfinite(x)||std::fabs(x)>1.01f)return std::nullopt;return m;}
bool sameRef(const Ref& a,const Ref& b){return a.kind==b.kind&&a.actor==b.actor&&a.entity==b.entity;}
}
bool Probe::active() const {return !placed_.empty()||!slept_.empty()||!paused_.empty()||!held_.empty()||!pose_.empty()||copy_.on||watch_.on;}

std::optional<Ref> Probe::resolve(const std::string& id,const Frame& f,std::string& why){
    const auto now=enumerate(*f.s,f.base,n_.catcherActor);
    if(id.size()>2&&id[0]=='0'&&id[1]=='x'){
        const uint64_t a=std::strtoull(id.c_str()+2,nullptr,16);
        for(const auto& r:now)if(a&&(r.actor==a||r.entity==a))return r;
        why="no BT has that actor or entity address now";return std::nullopt;}
    const uint32_t row=uint32_t(std::stoul(id));
    if(row<1||row>list_.size()){why="no such row: run `btprobe list` first";return std::nullopt;}
    const Ref& old=list_[row-1];
    for(const auto& r:now)if(sameRef(r,old))return r;
    why="that BT is gone since the list (re-list)";return std::nullopt;
}
std::string Probe::validate(const Ref& r,const Frame& f,bool needActor){
    const auto& s=*f.s;
    if(r.kind==Kind::Hands){if(needActor)return "the hunters' crowd has no actor here: no write is justified";}
    else if(needActor&&!r.actor)return "the actor is not known (a catcher's actor is found by its fight id)";
    if(r.actor){
        uint8_t live=0;uint64_t vt=0;
        if(!s.read(r.actor+game::GameActor::Live,&live,1)||!live)return "the actor is not live";
        if(!s.read(r.actor,&vt,8)||vt!=f.base+(r.kind==Kind::Catcher?game::DSCatcherGameActor::Vtable:game::DSGazerGameActor::Vtable))return "the actor's class is not the expected one";
#ifndef MUTANT_BTPROBE_STALE
        if(entityOf(s,r.actor)!=r.entity||!r.entity)return "the actor no longer owns that entity";
#endif
    }
    uint64_t evt=0;if(!r.entity||!s.read(r.entity,&evt,8)||!pointerLike(evt))return "the entity does not read";
    return {};
}
std::string Probe::sleepOf(const Ref& r,const Frame& f,uint64_t& ai,uint8_t& state){
    const auto comps=componentsOf(*f.s,f.base,r.entity);if(!comps)return "the entity's components do not read";
    const Ai a=aiOf(*f.s,f.base,r.entity,*comps);
    if(!a.why.empty())return a.why;
    ai=*a.ai;state=*a.sleep;return {};
}
namespace {
bool readTransform(const discovery::Sampler& s,uint64_t place,uint64_t basis,bossapi::Transform& t){
    return s.read(place,t.position,24)&&s.read(basis,t.basis,36);}
}
std::string Probe::doPlace(const Ref& r,const bossapi::Transform& t,const Frame& f,bool remember){
    if(!n_.setEntity||!n_.setActor)return "the placement calls are not available";
    if(std::string why=validate(r,f,true);!why.empty())return why;
    if(std::string why=placeCheck(*f.s,f.base,r.actor);!why.empty())return why;
#ifndef MUTANT_BTPROBE_RANGE
    for(double v:t.position)if(!std::isfinite(v)||std::fabs(v)>PlaceMaxM)return "the point is out of range";
#endif
    for(float v:t.basis)if(!std::isfinite(v)||std::fabs(v)>1.01f)return "the basis is out of range";
    if(remember){bool known=false;for(const auto& p:placed_)known=known||sameRef(p.ref,r);
        if(!known){Placed p;p.ref=r;
            p.actorOk=readTransform(*f.s,r.actor+game::GameActor::Place,r.actor+ActorBasis,p.actorT);
            p.entityOk=readTransform(*f.s,r.entity+game::Entity::Position,r.entity+game::Entity::Rotation,p.entityT);
            placed_.push_back(p);}}
    n_.setEntity(r.entity,&t);n_.setActor(r.actor,&t);   // the entity first: the actor update copies the entity's place into the actor
    return {};
}
std::string Probe::doPause(const Ref& r,bool on,bool actorBit,const Frame& f){
    auto it=std::find_if(paused_.begin(),paused_.end(),[&](const Paused& p){return sameRef(p.ref,r);});
    if(!on){if(it==paused_.end())return "that BT is not paused by the probe";
        undoPause(*it,true);paused_.erase(it);publishPauses();return {};}
    if(r.kind!=Kind::Gazer)return "pause is justified for gazers only (no early-out or knowledge wrap is read for catchers or hands)";
    if(std::string why=validate(r,f,true);!why.empty())return why;
    if(std::string why=pauseCheck(*f.s,f.base);!why.empty())return why;
    const Bt b=read(*f.s,f.base,r,f.porter,f.porterKnown);
    if(!b.k||!b.kValid)return "no DSGazerNoPerceptionKnowledgeComponent of this entity reads as the knowledge class";
    if(!n_.pauseInstall||!n_.pauseSet)return "the wraps are not available";
    if(actorBit){
        if(!n_.bit)return "the flag write is not available";
        uint32_t word=0;if(!f.s->read(r.actor+ActorSuspend,&word,4))return "the actor's flags do not read";
        if(word&SuspendBit)return "the actor's suspended bit is already set by the game";}
    if(std::string why=n_.pauseInstall();!why.empty())return why;
    if(it==paused_.end()){Paused p;p.ref=r;p.k=*b.k;paused_.push_back(p);it=paused_.end()-1;}
    it->k=*b.k;
    if(actorBit&&!it->actorBit){if(!n_.bit(r.actor+ActorSuspend,SuspendBit,true))return "the flag write was refused";it->actorBit=true;}
    publishPauses();
    return {};
}
void Probe::publishPauses(){
    std::vector<uint64_t> ks;for(const auto& p:paused_)ks.push_back(p.k);
    if(n_.pauseSet)n_.pauseSet(ks);
}
void Probe::undoPause(const Paused& p,bool alive){
#ifndef MUTANT_BTPROBE_UNDO
    if(alive&&p.actorBit&&n_.bit)n_.bit(p.ref.actor+ActorSuspend,SuspendBit,false);
#else
    (void)p;(void)alive;
#endif
}
std::string Probe::startPose(const Ref& r,int bendJoint,const Frame& f){
    if(!n_.poseAttach||!n_.poseDetach)return "the pose hook is not available";
    if(std::string why=validate(r,f,false);!why.empty())return why;
    const auto sk=skeletonOf(*f.s,r.entity);if(!sk)return "the entity's skeleton does not read";
    if(bendJoint>=0&&uint32_t(bendJoint)>=sk->joints)return "joint "+std::to_string(bendJoint)+" is not in the skeleton ("+std::to_string(sk->joints)+" joints)";
    auto it=std::find_if(pose_.begin(),pose_.end(),[&](const PoseOn& p){return sameRef(p.ref,r);});
    if(it==pose_.end()){PoseOn p;p.ref=r;pose_.push_back(p);it=pose_.end()-1;}
    it->bend=bendJoint;it->lastAttach=0;
    return {};
}
void Probe::stopPose(const Ref& r,bool alive){
    if(n_.poseDetach)n_.poseDetach(r.entity,alive);
}
namespace {
void rebuildPose(const std::vector<std::pair<Ref,int>>& want,const Ref* copyDst){
    std::vector<PoseSpec> specs;
    for(const auto& [r,b]:want){PoseSpec p;p.entity=r.entity;p.bend=b;specs.push_back(p);}
    if(copyDst){bool found=false;for(auto& p:specs)if(p.entity==copyDst->entity){p.copy=true;found=true;}
        if(!found){PoseSpec p;p.entity=copyDst->entity;p.copy=true;specs.push_back(p);}}
    poseWatch(specs);}
}
std::vector<std::string> Probe::run(const Command& c,const Gate& g,const Frame& f){
    std::vector<std::string> out;
    const char* verb=c.verb==Verb::List?"list":c.verb==Verb::Watch?"watch":c.verb==Verb::Sleep?"sleep":c.verb==Verb::Wake?"wake":c.verb==Verb::Pause?"pause":c.verb==Verb::Place?"place":
        c.verb==Verb::Hold?"hold":c.verb==Verb::Pose?"pose":c.verb==Verb::Copy?"copy":"off";
    if(const char* why=refusal(g);*why){out.push_back(say(verb,false,why));return out;}
    if(!f.s||!f.inWorld||!f.world){out.push_back(say(verb,false,"not in a world with a porter"));return out;}
    if(c.verb==Verb::Off){return off(f,"asked");}
    if(world_&&world_!=f.world){auto o=off(f,"world change",false);out.insert(out.end(),o.begin(),o.end());}
    world_=f.world;
    const auto& s=*f.s;
    if(c.verb==Verb::List){
        auto refs=enumerate(s,f.base,n_.catcherActor);
        std::vector<std::pair<double,Ref>> within;unsigned unplaced=0;
        for(const auto& r:refs){const auto p=placeOf(s,r);if(!p||!f.porterKnown){++unplaced;continue;}
            const double d=dist3(*p,f.porter);
#ifndef MUTANT_BTPROBE_NEAR
            if(d>NearM)continue;
#endif
            within.push_back({d,r});}
        std::sort(within.begin(),within.end(),[](const auto& a,const auto& b){return a.first<b.first;});
        list_.clear();unsigned row=0;
        for(const auto& [d,r]:within){list_.push_back(r);out.push_back(listLine(++row,read(s,f.base,r,f.porter,f.porterKnown),f.base));}
        mstate::Words e;e.put("row",std::string("end")).put("bts",std::to_string(within.size())).put("all",std::to_string(refs.size())).put("unplaced",std::to_string(unplaced))
            .put("near_m",num(NearM,0)).put("porter",f.porterKnown?pos(f.porter):std::nullopt);
        out.push_back(e.line("BTPROBE"));return out;}
    std::string why;
    if(c.verb==Verb::Copy){
        auto a=resolve(c.id,f,why);if(!a){out.push_back(say(verb,false,why));return out;}
        auto b=resolve(c.id2,f,why);if(!b){out.push_back(say(verb,false,why));return out;}
        if(copy_.on){out.push_back(say(verb,false,"a copy is running: btprobe off first"));return out;}
        if(sameRef(*a,*b)){out.push_back(say(verb,false,"SRC and DST are the same BT"));return out;}
        for(const Ref* r:{&*a,&*b})if(std::string w=validate(*r,f,true);!w.empty()){out.push_back(say(verb,false,w));return out;}
        const auto sa=skeletonOf(s,a->entity),sb=skeletonOf(s,b->entity);
        if(!sa||!sb){out.push_back(say(verb,false,"a skeleton does not read"));return out;}
#ifndef MUTANT_BTPROBE_COPY_JOINTS
        if(sa->joints!=sb->joints){out.push_back(say(verb,false,"the skeletons differ ("+std::to_string(sa->joints)+" and "+std::to_string(sb->joints)+" joints)"));return out;}
#endif
        if(std::string w=doPause(*b,true,true,f);!w.empty()){out.push_back(say(verb,false,"DST cannot be paused: "+w));return out;}
        uint64_t ai=0;uint8_t state=0;std::string asleep;
        if(std::string w=sleepOf(*b,f,ai,state);!w.empty())asleep="no: "+w;
        else if(state!=0)asleep="already state "+std::to_string(state);
        else if(!n_.sleep)asleep="no: "+n_.unavailable;
        else{n_.sleep(ai);slept_.push_back({*b,ai,state});asleep="yes";}
        if(std::string w=startPose(*b,-1,f);!w.empty()){out.push_back(say(verb,false,"DST's pose hook: "+w));return out;}
        copy_=Copy{};copy_.on=true;copy_.src=*a;copy_.dst=*b;copy_.joints=sa->joints;copy_.buf.resize(size_t(sa->joints)*0x30);
        // The place DST has now is put back by off.
        {Placed p;p.ref=*b;p.actorOk=readTransform(s,b->actor+game::GameActor::Place,b->actor+ActorBasis,p.actorT);p.entityOk=readTransform(s,b->entity+game::Entity::Position,b->entity+game::Entity::Rotation,p.entityT);placed_.push_back(p);}
        std::vector<std::pair<Ref,int>> want;for(const auto& p:pose_)want.push_back({p.ref,p.bend});rebuildPose(want,&copy_.dst);
        out.push_back(say(verb,true,"DST paused (knowledge and actor), asleep "+asleep+"; copying "+std::to_string(sa->joints)+" joints each frame, offset "+*num(CopyOffsetM,1)+" m east"));
        return out;}
    auto r=resolve(c.id,f,why);if(!r){out.push_back(say(verb,false,why));return out;}
    switch(c.verb){
    case Verb::Watch:{
        if(std::string w=validate(*r,f,false);!w.empty()){out.push_back(say(verb,false,w));return out;}
        watch_=Watch{};watch_.on=true;watch_.ref=*r;watch_.start=f.nowMs;watch_.until=f.nowMs+uint64_t(c.seconds)*1000;watch_.next=f.nowMs;hash_.clear();
        out.push_back(say(verb,true,"every "+std::to_string(WatchEveryMs)+" ms for "+std::to_string(c.seconds)+" s"));break;}
    case Verb::Sleep:case Verb::Wake:{
        if(std::string w=validate(*r,f,false);!w.empty()){out.push_back(say(verb,false,w));break;}
        uint64_t ai=0;uint8_t state=0;if(std::string w=sleepOf(*r,f,ai,state);!w.empty()){out.push_back(say(verb,false,w));break;}
        if(!(c.verb==Verb::Sleep?n_.sleep:n_.wake)){out.push_back(say(verb,false,"the AI calls are not available: "+n_.unavailable));break;}
        if(c.verb==Verb::Sleep){
            if(state!=0){out.push_back(say(verb,false,"the AI is not running (state byte "+std::to_string(state)+")"));break;}
            n_.sleep(ai);slept_.push_back({*r,ai,state});}
        else{
            if(state==0){out.push_back(say(verb,false,"the AI is running already"));break;}
            n_.wake(ai);slept_.erase(std::remove_if(slept_.begin(),slept_.end(),[&](const Slept& x){return sameRef(x.ref,*r);}),slept_.end());}
        uint8_t after=0;s.read(ai+mulegoal::AiState,&after,1);
        out.push_back(say(verb,true,"AI state byte "+std::to_string(state)+" -> "+std::to_string(after)));break;}
    case Verb::Pause:{
        const std::string w=doPause(*r,c.on,c.actor,f);
        out.push_back(say(verb,w.empty(),w.empty()?std::string(c.on?(c.actor?"knowledge update skipped and the actor's suspended bit set":"knowledge update skipped"):"lifted"):w));break;}
    case Verb::Place:{
        const auto cur=basisAt(s,r->actor?r->actor+ActorBasis:r->entity+game::Entity::Rotation);
        if(!c.yaw&&!cur){out.push_back(say(verb,false,"the current basis does not read"));break;}
        const auto t=transformOf(c.at,c.yaw?basisOf(*c.yaw):*cur);
        const std::string w=doPlace(*r,t,f,true);
        if(!w.empty()){out.push_back(say(verb,false,w));break;}
        const auto ap=vec(s,r->actor+game::GameActor::Place),ep=vec(s,r->entity+game::Entity::Position);
        std::string info="actor "+(ap?*pos(ap):std::string("unreadable"))+" entity "+(ep?*pos(ep):std::string("unreadable"));
        const bool ok=ap&&ep&&dist3(*ap,c.at)<0.01&&dist3(*ep,c.at)<0.01;
        out.push_back(say(verb,ok,ok?info:"read back differs from the point: "+info));break;}
    case Verb::Hold:{
        const auto p=vec(s,r->actor?r->actor+game::GameActor::Place:r->entity+game::Entity::Position);const auto m=basisAt(s,r->actor?r->actor+ActorBasis:r->entity+game::Entity::Rotation);
        if(!p||!m){out.push_back(say(verb,false,"the place does not read"));break;}
        const auto t=transformOf(*p,*m);
        if(std::string w=doPlace(*r,t,f,true);!w.empty()){out.push_back(say(verb,false,w));break;}
        Held h;h.ref=*r;h.want=t;held_.push_back(h);
        out.push_back(say(verb,true,"placed every frame at "+*pos(p)));break;}
    case Verb::Pose:{
        if(!c.on){
            auto it=std::find_if(pose_.begin(),pose_.end(),[&](const PoseOn& x){return sameRef(x.ref,*r);});
            if(it==pose_.end()){out.push_back(say(verb,false,"no pose hook of the probe on that BT"));break;}
            stopPose(*r,true);pose_.erase(it);}
        else if(std::string w=startPose(*r,c.bend,f);!w.empty()){out.push_back(say(verb,false,w));break;}
        std::vector<std::pair<Ref,int>> want;for(const auto& p:pose_)want.push_back({p.ref,p.bend});rebuildPose(want,copy_.on?&copy_.dst:nullptr);
        out.push_back(say(verb,true,c.on?"hooking (attached within "+std::to_string(AttachEveryMs)+" ms)"+(c.bend>=0?" and bending joint "+std::to_string(c.bend)+" by "+*num(BendDeg,0)+" degrees":""):"detached"));break;}
    default:break;}
    return out;
}
std::vector<std::string> Probe::off(const Frame& f,const char* why,bool alive){
    std::vector<std::string> out;unsigned places=0,wakes=0,pauses=0,poses=0;
    const bool can=alive&&f.s;
    for(const auto& p:pose_){stopPose(p.ref,can);++poses;}
    if(copy_.on){stopPose(copy_.dst,can);if(can)++poses;}
    pose_.clear();poseWatch({});
    for(const auto& p:paused_){undoPause(p,can);++pauses;}
    paused_.clear();if(n_.pauseSet)n_.pauseSet({});
    for(const auto& sl:slept_){
        if(!can||!n_.wake)continue;
        uint64_t ai=0;uint8_t state=0;if(validate(sl.ref,f,false).empty()&&sleepOf(sl.ref,f,ai,state).empty()&&ai==sl.ai&&state!=0){n_.wake(ai);++wakes;}}
    slept_.clear();
    for(const auto& p:placed_){
        if(!can||validate(p.ref,f,true)!=""||placeCheck(*f.s,f.base,p.ref.actor)!="")continue;
        if(p.entityOk&&n_.setEntity)n_.setEntity(p.ref.entity,&p.entityT);
        if(p.actorOk&&n_.setActor)n_.setActor(p.ref.actor,&p.actorT);
        ++places;}
    placed_.clear();held_.clear();copy_=Copy{};watch_=Watch{};hash_.clear();
    if(!alive)list_.clear();
    mstate::Words w;w.put("row",std::string("off")).put("why",std::string(why)).put("alive",std::string(can?"1":"0")).put("places_restored",std::to_string(places)).put("ais_woken",std::to_string(wakes))
        .put("pauses_lifted",std::to_string(pauses)).put("pose_hooks_detached",std::to_string(poses));
    out.push_back(w.line("BTPROBE"));return out;
}
std::vector<std::string> Probe::frame(const Frame& f){
    std::vector<std::string> out;
    if(!f.s)return out;
    if(!active()){world_=f.inWorld?f.world:0;return out;}
    if(!f.inWorld||!f.world||f.world!=world_){auto o=off(f,"world change",false);out.insert(out.end(),o.begin(),o.end());world_=f.inWorld?f.world:0;return out;}
    const auto& s=*f.s;bool status=f.nowMs>=statusAt_+StatusEveryMs;if(status)statusAt_=f.nowMs;
    // The holds.
    for(auto it=held_.begin();it!=held_.end();){
        if(std::string w=validate(it->ref,f,true);!w.empty()){out.push_back(say("hold",false,"stopped: "+w));
            placed_.erase(std::remove_if(placed_.begin(),placed_.end(),[&](const Placed& p){return sameRef(p.ref,it->ref);}),placed_.end());it=held_.erase(it);continue;}
        const auto ap=vec(s,it->ref.actor+game::GameActor::Place),ep=vec(s,it->ref.entity+game::Entity::Position);
        const Vec3 want{it->want.position[0],it->want.position[1],it->want.position[2]};
        const double da=ap?dist3(*ap,want):1e9,de=ep?dist3(*ep,want):1e9;
        ++it->frames;
        if(da>MoveEpsM||de>MoveEpsM){++it->moves;if(da>MoveEpsM)++it->actorMoves;if(de>MoveEpsM)++it->entityMoves;it->maxDev=std::max(it->maxDev,std::max(da>1e8?0:da,de>1e8?0:de));}
        n_.setEntity(it->ref.entity,&it->want);n_.setActor(it->ref.actor,&it->want);
        if(status){mstate::Words w;w.put("row",std::string("hold")).put("actor",hex(it->ref.actor)).put("frames",std::to_string(it->frames)).put("moved_frames",std::to_string(it->moves))
            .put("actor_moved",std::to_string(it->actorMoves)).put("entity_moved",std::to_string(it->entityMoves)).put("max_dev_m",num(it->maxDev,3));out.push_back(w.line("BTPROBE"));
            it->frames=it->moves=it->actorMoves=it->entityMoves=0;it->maxDev=0;}
        ++it;}
    // The pose hooks: attached again each AttachEveryMs (handlers come and go).
    auto attach=[&](const Ref& r,uint64_t& lastAttach,size_t& wrapped,std::string& why){
        if(f.nowMs<lastAttach+AttachEveryMs){return;}
        lastAttach=f.nowMs;std::string w;const size_t n=n_.poseAttach?n_.poseAttach(r.entity,w):0;
        if(n!=wrapped||(n==0&&w!=why)){mstate::Words x;x.put("row",std::string("pose_hook")).put("actor",hex(r.actor)).put("wrapped",std::to_string(n)).put("why",w.empty()?std::nullopt:std::optional<std::string>(w));out.push_back(x.line("BTPROBE"));}
        wrapped=n;why=w;};
    for(auto it=pose_.begin();it!=pose_.end();){
        if(std::string w=validate(it->ref,f,false);!w.empty()){out.push_back(say("pose",false,"stopped: "+w));stopPose(it->ref,false);it=pose_.erase(it);
            std::vector<std::pair<Ref,int>> want;for(const auto& p:pose_)want.push_back({p.ref,p.bend});rebuildPose(want,copy_.on?&copy_.dst:nullptr);continue;}
        attach(it->ref,it->lastAttach,it->wrapped,it->why);
        if(status){const auto c=poseCounts(it->ref.entity);mstate::Words w;w.put("row",std::string("pose")).put("actor",hex(it->ref.actor)).put("hooks",std::to_string(it->wrapped)).put("calls",std::to_string(c.calls))
            .put("bent",std::to_string(c.bent));
            if(it->bend>=0){const auto last=poseLastBend(it->ref.entity);std::optional<std::string> reach;
                if(last){const auto sk=skeletonOf(s,it->ref.entity);std::array<float,4> m{};
                    if(sk&&s.read(sk->at+size_t(it->bend)*posehook::JointBytes,m.data(),16)){const double d=std::min(1.0,std::fabs(double(m[0])*(*last)[0]+double(m[1])*(*last)[1]+double(m[2])*(*last)[2]+double(m[3])*(*last)[3]));reach=*num(2*std::acos(d)*180/3.14159265358979,2);}}
                w.put("joint",std::to_string(it->bend)).put("model_vs_written_deg",reach);}
            out.push_back(w.line("BTPROBE"));}
        ++it;}
    // The copy.
    if(copy_.on){
        std::string w=validate(copy_.src,f,true);if(w.empty())w=validate(copy_.dst,f,true);
        if(!w.empty()){out.push_back(say("copy",false,"stopped: "+w));
            auto o=off(f,"copy stopped",false);out.insert(out.end(),o.begin(),o.end());return out;}
        const auto sp=vec(s,copy_.src.actor+game::GameActor::Place);const auto sm=basisAt(s,copy_.src.actor+ActorBasis);
        if(!sp||!sm){++copy_.fails;}
        else{
            const Vec3 target{(*sp)[0]+CopyOffsetM,(*sp)[1],(*sp)[2]};
            if(const auto dp=vec(s,copy_.dst.actor+game::GameActor::Place);dp&&copy_.frames)copy_.maxDrift=std::max(copy_.maxDrift,dist3(*dp,copy_.last));
            const auto t=transformOf(target,*sm);copy_.last=target;
            if(const std::string e=doPlace(copy_.dst,t,f,false);!e.empty())++copy_.fails;
            const auto sk=skeletonOf(s,copy_.src.entity);
            if(sk&&sk->joints==copy_.joints&&s.read(sk->at,copy_.buf.data(),copy_.buf.size()))poseCopyPublish(copy_.dst.entity,copy_.buf.data(),copy_.joints);
            else ++copy_.fails;
            ++copy_.frames;}
        if(status){const auto d=poseDiff(s,copy_.src.entity,copy_.dst.entity);const auto c=poseCounts(copy_.dst.entity);
            mstate::Words x;x.put("row",std::string("copy")).put("frames",std::to_string(copy_.frames)).put("fails",std::to_string(copy_.fails))
                .put("pose_diff_mean_deg",d?num(d->first,2):std::nullopt).put("pose_diff_max_deg",d?num(d->second,2):std::nullopt).put("drift_max_m",num(copy_.maxDrift,3))
                .put("pose_calls",std::to_string(c.calls)).put("copied",std::to_string(c.copied)).put("skipped",std::to_string(c.skipped));
            out.push_back(x.line("BTPROBE"));copy_.maxDrift=0;}}
    // The watch.
    if(watch_.on&&f.nowMs>=watch_.next){
        watch_.next=f.nowMs+WatchEveryMs;
        if(std::string w=validate(watch_.ref,f,false);!w.empty()){out.push_back(say("watch",false,"stopped: "+w));watch_=Watch{};}
        else{const Bt b=read(s,f.base,watch_.ref,f.porter,f.porterKnown);
            out.push_back(watchLine(b,f.base,uint32_t(f.nowMs-watch_.start),b.poseHash));
            if(f.nowMs>=watch_.until){out.push_back(say("watch",true,"finished"));watch_=Watch{};}}}
    return out;
}
std::optional<std::pair<uint64_t,uint32_t>> animationManagerOf(const discovery::Sampler& s,mod::ImageBase base,uint64_t entity){
    const auto comps=componentsOf(s,base,entity);if(!comps)return std::nullopt;
    const auto a=animOf(s,entity,*comps);if(!a)return std::nullopt;
    return std::make_pair(a->manager,a->records);
}
}
