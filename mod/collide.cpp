#include "collide.h"
#include "image.h"
#include "codepins.h"
#include "codepatch.h"
#include "gamelayout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
namespace mod::collide {
namespace {
double across(const std::array<double,3>& a,const std::array<double,3>& b){return std::hypot(a[0]-b[0],a[1]-b[1]);}
}
std::vector<Verdict> Gate::step(const Sam& sam,const std::vector<Body>& bodies,uint64_t now){
    // A body not given is forgotten (its player left or its body was made again: the next one starts clean).
    for(auto it=recs_.begin();it!=recs_.end();){
        const bool listed=std::any_of(bodies.begin(),bodies.end(),[&](const Body& b){return b.key==it->first;});
#ifndef MUTANT_COLLIDE_FORGET
        if(listed)++it;else it=recs_.erase(it);
#else
        (void)listed;++it;
#endif
    }
    std::vector<Verdict> out;out.reserve(bodies.size());
    std::vector<size_t> candidates;
    for(auto& b:bodies){
        auto& r=recs_[b.key];
        // Another entity under the same key (the body was made again): nothing known about it carries over.
        if(r.entity&&r.entity!=b.entity)r=Rec{};
        r.entity=b.entity;
        Verdict v;v.key=b.key;
        double d=1e9,dz=0;
        if(sam.ok&&b.posOk){d=across(b.at,sam.at);dz=b.at[2]-sam.at[2];v.distance=d;}
        // Near with hysteresis: in within Near, out beyond Far (or too far above or below).
#ifndef MUTANT_COLLIDE_FAR
        if(d<Near&&std::fabs(dz)<NearDz)r.close=true;else if(d>Far||std::fabs(dz)>=NearDz)r.close=false;
#else
        r.close=d<Near&&std::fabs(dz)<NearDz;
#endif
        if(b.posOk){
            if(r.have&&now>r.lastMs){
                const double step=std::sqrt(std::pow(b.at[0]-r.last[0],2)+std::pow(b.at[1]-r.last[1],2)+std::pow(b.at[2]-r.last[2],2));
#ifndef MUTANT_COLLIDE_JUMP
                if(step>JumpM)r.holdUntil=now+HoldMs;
#endif
                r.speed=r.speed*0.8+step*1000.0/double(now-r.lastMs)*0.2;
            }
            r.last=b.at;r.lastMs=now;r.have=true;
        }
        const char* why=nullptr;
        if(!sam.ok)why="off: the local porter is not read";
#ifndef MUTANT_COLLIDE_LADDER
        else if(sam.blocked)why=sam.blocked;
#endif
        else if(!b.posOk)why="off: the body's place is not read";
        else if(!b.shown)why="off: the body is hidden";
#ifndef MUTANT_COLLIDE_VEHICLE
        else if(b.inVehicle)why="off: the player is in a vehicle";
#endif
#ifndef MUTANT_COLLIDE_FAST
        else if(r.speed>FastMps)why="off: the body moves fast (a vehicle?)";
#endif
        else if(now<r.holdUntil)why="off: the body just jumped";
#ifndef MUTANT_COLLIDE_ABOVE
        else if(-dz>SamAbove)why="off: the porter is above the body";
#endif
#ifndef MUTANT_COLLIDE_NEAR
        else if(!r.close)why="off: the body is not near";
#endif
        if(!why){
            const bool overlap=d<Overlap&&std::fabs(dz)<OverlapDz;
            const bool separated=d>Separated||std::fabs(dz)>SeparatedDz;
            (void)overlap;(void)separated;
#ifndef MUTANT_COLLIDE_OVERLAP
            if(overlap)why="off: overlapping the porter";
            else
#endif
#ifndef MUTANT_COLLIDE_SEPARATED
            if(!r.on&&!separated)why="waiting: too close to come back";
#else
            {}
#endif
        }
        v.why=why?why:"on: the body blocks the porter";
        v.on=!why;
        out.push_back(v);
        if(v.on)candidates.push_back(out.size()-1);
    }
    // Only the nearest few get a capsule (a body already on keeps its place against one just as near).
#ifndef MUTANT_COLLIDE_CAP
    if(candidates.size()>cap_){
        std::stable_sort(candidates.begin(),candidates.end(),[&](size_t a,size_t b){
            const double da=out[a].distance-(recs_[out[a].key].on?0.5:0),db=out[b].distance-(recs_[out[b].key].on?0.5:0);return da<db;});
        for(size_t i=cap_;i<candidates.size();++i){out[candidates[i]].on=false;out[candidates[i]].why="off: nearer bodies have the capsules";}
    }
#else
    (void)cap_;
#endif
    for(auto& v:out)recs_[v.key].on=v.on;
    return out;
}

void Capsules::tick(const Sam& sam,const std::vector<Body>& bodies,const std::function<std::optional<puppet::Transform>(uint64_t)>& at,Api& api,uint64_t now,
                    const std::function<void(const std::string&)>& log){
    auto say=[&](uint64_t key,const std::string& what){if(log)log("COLLIDE player "+std::to_string(key)+" "+what+"\n");};
    // A body that is gone (its player left, or it is being removed this tick): its capsule leaves the world first, while the
    // entity is still live, so a removal that cannot take the capsule leaves no invisible wall.
    for(auto it=recs_.begin();it!=recs_.end();){
        const bool listed=std::any_of(bodies.begin(),bodies.end(),[&](const Body& b){return b.key==it->first;});
        if(listed){++it;continue;}
        auto& r=it->second;
#ifndef MUTANT_COLLIDE_GONE
        if(r.comp&&r.enabled&&api.valid&&api.valid(r.entity,r.comp)&&api.disable&&api.disable(r.comp)){++n_.disables;say(it->first,"body going: the capsule is out of the world first");}
#endif
        ++n_.gone;it=recs_.erase(it);
    }
    const auto verdicts=gate_.step(sam,bodies,now);
    for(size_t i=0;i<bodies.size();++i){
        const Body& b=bodies[i];const Verdict& v=verdicts[i];
        auto& r=recs_[b.key];
        // The body was made again under this key: the old capsule went with the old entity (nothing is called on it).
        if(r.entity&&r.entity!=b.entity){if(r.comp)say(b.key,"another body: the old capsule went with it");r=Rec{};}
        r.entity=b.entity;
        if(r.comp&&!(api.valid&&api.valid(b.entity,r.comp))){say(b.key,"the capsule is no longer the body's component: forgotten");r.comp=0;r.enabled=false;r.failed=true;}
        auto t=b.posOk?at(b.entity):std::nullopt;
        const bool want=v.on&&!r.failed&&t;
        std::string why=v.why;
        if(want&&!r.comp){
            if(n_.attachFailures>=MaxAttachFailures){why="off: attaching failed too often this session";}
            else{
                Made m=api.attach?api.attach(b.entity,*t):Made{};
                if(m.comp&&m.ok){r.comp=m.comp;r.enabled=true;++n_.attaches;
                    if(m.standing>0)standing_=m.standing;
                    if(m.radius>0)radius_=m.radius;}
                else{
                    ++n_.attachFailures;why="off: attaching the capsule failed";
#ifndef MUTANT_COLLIDE_RETRY
                    r.failed=true;
#endif
                    if(m.comp){r.comp=m.comp;if(api.valid&&api.valid(b.entity,m.comp)&&api.disable)api.disable(m.comp);r.enabled=false;}
                }
            }
        }
        else if(r.comp){
            if(!want&&r.enabled){
                // Placed at the body first: leaving the world writes the capsule's place back into the entity.
#ifndef MUTANT_COLLIDE_PLACE_FIRST
                if(t&&api.place)api.place(r.comp,*t);
#endif
                if(api.disable&&api.disable(r.comp)){r.enabled=false;++n_.disables;}
            }
            else if(want&&!r.enabled){
                if(api.enable&&api.enable(r.comp)){r.enabled=true;++n_.enables;if(t&&api.place)api.place(r.comp,*t);}
                else{r.failed=true;why="off: the capsule could not be put back";}
            }
            else if(want&&r.enabled){
                if(api.place&&api.place(r.comp,*t))++n_.places;
                else{++n_.placeFailures;r.failed=true;if(api.disable)api.disable(r.comp);r.enabled=false;why="off: placing the capsule failed";}
            }
        }
        if(r.failed&&v.on&&!want&&why==v.why)why="off: the capsule failed on this body";
        const bool on=r.comp&&r.enabled;
        const std::string state=on?std::string("on: the body blocks the porter"):why;
        if(state!=r.why){r.why=state;char m[32];std::snprintf(m,sizeof m," (%.1f m)",v.distance<1e8?v.distance:-1.0);say(b.key,state+m);}
    }
}
void Capsules::releaseAll(Api& api){
    for(auto& [key,r]:recs_)
        if(r.comp&&r.enabled&&api.valid&&api.valid(r.entity,r.comp)&&api.disable&&api.disable(r.comp)){r.enabled=false;++n_.disables;}
}
size_t Capsules::inWorld() const {size_t n=0;for(auto& [k,r]:recs_)n+=r.comp&&r.enabled;return n;}
size_t Capsules::made() const {size_t n=0;for(auto& [k,r]:recs_)n+=r.comp!=0;return n;}

bool samCapsuleInWorld(const discovery::Sampler& s,uint64_t porter){
    uint64_t ref=0,vt=0,owner=0;uint8_t in=0;int32_t disabled=0;
    if(!porter||!s.read(porter+SamCapsuleRef,&ref,8)||!ref)return false;
    const uint64_t c=ref-WeakBias;
    return s.read(c,&vt,8)&&vt==s.base+CapsuleVtable&&s.read(c+CapOwner,&owner,8)&&owner==porter&&s.read(c+CapInWorld,&in,1)&&in==1&&s.read(c+CapDisable,&disabled,4)&&disabled<=0;
}

Api nativeApi(discovery::Sampler& s,std::function<uint64_t()> porter,std::function<void(const std::string&)> log){
#ifndef _WIN32
    (void)s;(void)porter;(void)log;throw std::runtime_error("native collision API requires Windows");
#else
    static const codepins::Table entries={
        {"new guid",NewGuid,{0x40,0x53,0x48,0x83,0xec,0x40,0x48,0x8b,0x05}},
        {"create component",CreateComponent,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x41,0x54,0x41,0x56}},
        {"add component thunk",AddComponentThunk,{0xe9,0x0b,0x00,0x00,0x00}},
        {"add component",AddComponent,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x60}},
        {"capsule configure",Configure,{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x32,0x48,0x8b,0xd9,0x48,0x8b,0x49}},
        {"capsule set transform",SetTransform,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x60,0x48,0x8b,0xd9,0x48,0x8b,0xfa,0x48,0x8b,0x49,0x60,0x48,0x85,0xc9,0x74}},
        {"capsule set velocity",SetVelocity,{0x48,0x8b,0x49,0x60,0x48,0x85,0xc9,0x74,0x0a,0x48,0x8b,0x01,0x48,0xff,0xa0,0x28,0x01,0x00,0x00,0xc3}},
        {"capsule disable",Disable,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x83,0xc1,0x58,0xe8}},
        {"capsule enable",Enable,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x83,0xc1,0x58,0xe8}},
        {"capsule add or remove",AddRemoveWorld,{0x40,0x57,0x48,0x83,0xec,0x60,0x48,0x8b,0x05}},
        {"humanoid contact filter",HumanoidFilter,{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xda,0x48,0x8b,0xf9,0x48,0x85,0xd2,0x74,0x5a,0x48,0x8b,0x02}},
        {"capsule listener thunk",ListenerFilterThunk,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0x4a,0x08,0xe8,-1,-1,-1,-1,0x4c,0x8b,0x43,0x20}},
        // Humanoid::Init: call NewGuid; mov rdx,[name]; lea r9,[rsp+40]; xor r8d,r8d; lea rcx,[RTTI]; call CreateComponent; mov rdx,rax;
        // mov rcx,rdi; mov rsi,rax; call AddComponent
        {"humanoid capsule sequence",HumanoidInit,{0xe8,-1,-1,-1,-1,0x48,0x8b,0x15,-1,-1,-1,-1,0x4c,0x8d,0x4c,0x24,0x40,0x45,0x33,0xc0,0x48,0x8d,0x0d,-1,-1,-1,-1,
            0xe8,-1,-1,-1,-1,0x48,0x8b,0xd0,0x48,0x8b,0xcf,0x48,0x8b,0xf0,0xe8}},
        {"humanoid configure call",HumanoidConfigureCall,{0xe8}}};
    static codepins::Once checked;checked.require(s,entries,"collision functions");
    // Humanoid::Init's own calls lead where the sequence below takes them (the contract is the game's, not a guess).
    auto rip=[&s](uint64_t at,unsigned op,unsigned len)->uint64_t{int32_t d=0;return s.read(s.base+at+op,&d,4)?s.base+at+len+int64_t(d):0;};
    if(rip(HumanoidInit,1,5)!=s.base+NewGuid||rip(HumanoidInit+HumanoidRttiLea,3,7)!=s.base+CapsuleRtti||rip(HumanoidInit+HumanoidCreateCall,1,5)!=s.base+CreateComponent
       ||rip(HumanoidInit+HumanoidAddCall,1,5)!=s.base+AddComponentThunk||rip(HumanoidInit+5,3,7)!=s.base+NoneNameGlobal||rip(HumanoidConfigureCall,1,5)!=s.base+Configure
       ||rip(AddComponentThunk,1,5)!=s.base+AddComponent)throw std::runtime_error("collision: Humanoid::Init's capsule calls do not lead where expected");
    uint64_t slot=0,name=0,vt=0;
    if(!s.read(s.base+ListenerVtable+8,&slot,8)||slot!=s.base+ListenerFilterThunk||!s.read(s.base+NoneNameGlobal,&name,8)||!name)throw std::runtime_error("collision: the capsule listener or the component name differ");
    (void)vt;
    using GuidFn=void(*)(void*);using CreateFn=uint64_t(*)(const void*,const void*,void*,const void*);using AddFn=void(*)(uint64_t,uint64_t);
    using ConfigureFn=void(*)(uint64_t,const Cfg*);using PlaceFn=void(*)(uint64_t,const void*);using CompFn=void(*)(uint64_t);
    const mod::ImageBase base=s.base;auto* sp=&s;
    auto q=[sp](uint64_t a,uint64_t& v){v=0;return a&&a<0x800000000000ULL&&sp->read(a,&v,8);};
    // The body: one of our Sam bodies (a DSPlayerAKukanEntity), the capsule one of its own components.
    auto valid=[sp,base,q](uint64_t body,uint64_t comp)->bool{
        uint64_t vt=0,owner=0,array=0;int32_t n=0;
        if(!body||!comp||!q(body,vt)||vt!=base+game::DSPlayerAKukanEntity::Vtable||!q(comp,vt)||vt!=base+CapsuleVtable||!q(comp+CapOwner,owner)||owner!=body)return false;
        if(!sp->read(body+game::Entity::ComponentCount,&n,4)||n<=0||n>512||!q(body+game::Entity::Components,array)||!array)return false;
        for(int32_t i=0;i<n;++i){uint64_t c=0;if(q(array+8ull*uint64_t(i),c)&&c==comp)return true;}
        return false;};
    // A copy of the porter's mover resource with the tall standing height: plain data, its refcount far above anything the game
    // adds or releases (so the game's release never frees it), one reference of ours on the material it points to. At most
    // MaxResourceCopies, one page, kept for the session; reused while the source still holds the same bytes.
    struct Copy {uint64_t source=0,copy=0;};
    auto copies=std::make_shared<std::vector<Copy>>();auto page=std::make_shared<uint8_t*>(nullptr);
    auto tall=[sp,base,q,copies,page,log](uint64_t res)->uint64_t{
        uint64_t vt=0;float standing=0;
        if(!res||!q(res,vt)||vt!=base+MoverResourceVtable||!sp->read(res+ResStanding,&standing,4)||!std::isfinite(standing))return 0;
        if(!(StandingHeight>standing+0.05f))return res;
        alignas(16) uint8_t raw[ResSize];if(!sp->read(res,raw,sizeof raw))return 0;
        for(auto& c:*copies){
            if(c.source!=res)continue;
            const auto* now=reinterpret_cast<const uint8_t*>(c.copy);bool same=true;
            for(size_t k=0;k<sizeof raw&&same;++k){const bool skip=(k>=ResStanding&&k<ResStanding+4)||(k>=ResRefcount&&k<ResRefcount+4);same=skip||now[k]==raw[k];}
            if(same)return c.copy;
        }
        if(copies->size()>=MaxResourceCopies)return 0;
        uint64_t material=0;std::memcpy(&material,raw+ResMaterial,8);uint32_t count=0;
        if(material&&(!sp->read(material+ResRefcount,&count,4)||(count&RefcountMask)==0||(count&RefcountMask)>0x100000))return 0;
        if(!*page){*page=codepatch::dataPages(4096);if(!*page)return 0;}
        uint8_t* to=*page+copies->size()*0x80;
        std::memcpy(to,raw,sizeof raw);std::memcpy(to+ResStanding,&StandingHeight,4);
        uint32_t rc=0;std::memcpy(&rc,raw+ResRefcount,4);rc=(rc&~RefcountMask)|OurRefcount;std::memcpy(to+ResRefcount,&rc,4);
        if(material)__atomic_fetch_add(reinterpret_cast<int32_t*>(material+ResRefcount),1,__ATOMIC_SEQ_CST);   // the copy's own reference
        copies->push_back({res,reinterpret_cast<uint64_t>(to)});
        if(log)log("COLLIDE a copy of the porter's mover resource with standing height "+std::to_string(StandingHeight)+" m (their own "+std::to_string(standing)+" m)\n");
        return reinterpret_cast<uint64_t>(to);};
    struct World {double position[3];float rotation[9];};
    auto world=[](const puppet::Transform& t){alignas(16) World w{};for(int k=0;k<3;++k)w.position[k]=t.position[size_t(k)];for(int k=0;k<9;++k)w.rotation[k]=t.rotation[size_t(k)];return w;};
    auto placeAt=[base](uint64_t comp,const puppet::Transform& t){
        alignas(16) World w{};for(int k=0;k<3;++k)w.position[k]=t.position[size_t(k)];for(int k=0;k<9;++k)w.rotation[k]=t.rotation[size_t(k)];
        alignas(16) static const float zero[4]={0,0,0,0};
        reinterpret_cast<PlaceFn>(base+SetTransform)(comp,&w);reinterpret_cast<PlaceFn>(base+SetVelocity)(comp,zero);};
    (void)world;
    auto loggedSelf=std::make_shared<bool>(false);
    Api a;
    a.valid=valid;
    a.attach=[sp,base,q,porter,tall,placeAt,valid,log,loggedSelf](uint64_t body,const puppet::Transform& at)->Made{
        const uint64_t sam=porter?porter():0;uint64_t ref=0,res=0,vt=0,flags=0;
        if(!sam||!q(sam+SamCapsuleRef,ref)||!ref||!q(ref-WeakBias+CapResource,res)||!res)return {};
        if(!q(body+game::Entity::Flags,flags)||!(flags&FlagInWorld)||!(flags&FlagInitialized))return {};
        if(!*loggedSelf){*loggedSelf=true;int32_t type=-1,layer=-1,group=-1;float radius=0;const uint64_t c=ref-WeakBias;
            sp->read(c+CapType,&type,4);sp->read(c+CapLayer,&layer,4);sp->read(c+CapGroup,&group,4);sp->read(res+ResRadius,&radius,4);
            if(log)log("COLLIDE the porter's own capsule: type "+std::to_string(type)+" layer "+std::to_string(layer)+" group "+std::to_string(group)+" radius "+std::to_string(radius)+" m\n");}
        const uint64_t use=tall(res);if(!use)return {};
        float usedStanding=0,usedRadius=0;
        sp->read(use+ResStanding,&usedStanding,4);sp->read(use+ResRadius,&usedRadius,4);
        alignas(16) uint8_t guid[16]{};reinterpret_cast<GuidFn>(base+NewGuid)(guid);
        uint64_t nameText=0;if(!q(base+NoneNameGlobal,nameText)||!nameText)return {};
        const uint64_t comp=reinterpret_cast<CreateFn>(base+CreateComponent)(reinterpret_cast<const void*>(base+CapsuleRtti),reinterpret_cast<const void*>(nameText),nullptr,guid);
        if(!comp)return {};
        if(!q(comp,vt)||vt!=base+CapsuleVtable||!q(comp+CapListener,vt)||vt!=base+ListenerVtable)return {};   // not added: left alone
        // The contact filter the capsule's listener jumps to (Humanoid::Init stores its own here).
        const uint64_t filter=base+HumanoidFilter;std::memcpy(reinterpret_cast<void*>(comp+CapFilter),&filter,8);
        reinterpret_cast<AddFn>(base+AddComponent)(body,comp);
        if(!valid(body,comp))return {};
        Cfg cfg;cfg.resource=use;
        reinterpret_cast<ConfigureFn>(base+Configure)(comp,&cfg);
        uint64_t mover=0;uint8_t in=0;
        if(!q(comp+CapMover,mover)||!mover||!q(mover,vt)||vt!=base+MoverRigidVtable)return Made{comp,false};
        placeAt(comp,at);
        if(!sp->read(comp+CapInWorld,&in,1)||in!=1)return Made{comp,false,usedStanding,usedRadius};
        return Made{comp,true,usedStanding,usedRadius};};
    a.place=[base,placeAt](uint64_t comp,const puppet::Transform& t){placeAt(comp,t);return true;};
    a.enable=[base](uint64_t comp){reinterpret_cast<CompFn>(base+Enable)(comp);return true;};
    a.disable=[base](uint64_t comp){reinterpret_cast<CompFn>(base+Disable)(comp);return true;};
    return a;
#endif
}
}
