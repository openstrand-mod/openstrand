#include "godmode.h"
#include "codepatch.h"
#include "codepins.h"
#include "buildsel.h"
#include "rescue.h"
#include <array>
#include <cmath>
#include <cstring>
#include <sstream>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::godmode {
namespace {
bool q(const discovery::Sampler& s,uint64_t at,uint64_t& out){return at&&at<0x800000000000ULL&&s.read(at,&out,8);}
std::string hex(uint64_t n){std::ostringstream o;o<<"0x"<<std::hex<<n;return o.str();}
// An owned component of the porter: its pointer at E+slot, its vtable and its owner E (EntityComponent +0x48; the
// engine's EntityComponent_ExportedRemove 0x23618c0 reads it there).
uint64_t component(const discovery::Sampler& s,uint64_t entity,uint64_t slot,uint64_t vtable){
    uint64_t c=0,vt=0,owner=0;
    if(!q(s,entity+slot,c)||!q(s,c,vt))return 0;
#ifndef MUTANT_GODMODE_PARAMS
    if(vt!=s.base+vtable||!q(s,c+game::EntityComponent::Owner,owner)||owner!=entity)return 0;
#else
    (void)vtable;(void)owner;
#endif
    return c;
}
}
std::optional<Verb> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);
#ifndef MUTANT_GODMODE_STAMP
    if(stamp.empty()||w.empty()||w.back()!=stamp)return std::nullopt;
#endif
    if(w.empty())return std::nullopt;
    w.pop_back();
    if(w.empty()||w[0]!="godmode"||w.size()>2)return std::nullopt;
    if(w.size()==1||w[1]=="state")return Verb::State;
    if(w[1]=="on")return Verb::On;
    if(w[1]=="off")return Verb::Off;
    return std::nullopt;
}
std::string refusal(const Gate& g){
#ifndef MUTANT_GODMODE_LAB
    if(!g.lab)return "needs puppet_probe and command files";
#endif
#ifndef MUTANT_GODMODE_THREAD
    if(!g.thread)return "not on the game thread";
#endif
#ifndef MUTANT_GODMODE_LOADED
    if(!g.loaded)return "no settled loaded world";
#endif
    return {};
}
bool pins(const discovery::Sampler& s){
    static const codepins::Table expected={
        // the blood setter: S+0x98, NEVER_DEAD (bt 0x19) and NEVER_DEAD_ONCE, then NO_DAMAGE (bt 0x17)
        {"blood setter",0x27400f0,{0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,0x81,0x98,0x00,0x00,0x00,0x48,0x8b,0xd9,0x8b,0x88,0xc8,0x05,
                    0x00,0x00,0x0f,0xba,0xe1,0x19,0x72,0x0c,0xf7,0x80,0xcc,0x05,0x00,0x00,0x00,0x00,0x00,0x08,0x74,0x08,
                    0xc5,0xf2,0x5f,0x0d,0x74,0x7e,0x44,0x01,0x0f,0xba,0xe1,0x17},
            // Xbox: no frame, the flags in edx (rescue.cpp bloodPins)
            {{"xbox",{0x48,0x8b,0x81,0x98,0x00,0x00,0x00,0x8b,0x90,0xc8,0x05,0x00,0x00,0x0f,0xba,0xe2,0x19,0x72,0x0c,0xf7,0x80,0xcc,0x05,
                      0x00,0x00,0x00,0x00,0x00,0x08,0x74,0x08,0xc5,0xf2,0x5f,0x0d,0x51,0xcb,0xe1,0x01,0x0f,0xba,0xe2,0x17,0x72,0x0c,0xf7,0x80,
                      0xcc,0x05,0x00,0x00,0x00}}}},
        // the damage handler: test dword [rax+0x5c8], NO_DAMAGE_HIT
        {"damage handler no-damage test",0x271c20c,{0xf7,0x80,0xc8,0x05,0x00,0x00,0x00,0x00,0x00,0x01}},
        // the flag helper: *(state+0x50)+0x428 (the parameter component) ... and [r8+0x5b0], the bitset
        {"flag helper",0x27ed4f0,{0x48,0x8b,0x41,0x50,0x48,0x8b,0x88,0x28,0x04,0x00,0x00,0x48,0x85,0xc9,0x74,0x20}},
        {"flag helper bitset",0x27ed519,{0x41,0x21,0x80,0xb0,0x05,0x00,0x00}},
        // the state scheduler runs a slot's exit (+0x50) when bit 2 of its +8 is set
        {"state scheduler exit",0x2993f4c,{0xf6,0x41,0x08,0x04,0x74,0x06,0x48,0x8b,0x01,0xff,0x50,0x50}},
        // a catcher's "do I hold him": slot 16 (*(C+0x5370)+0x80), its context *(T+0xd8)+0x4a0, handle +0xc
        {"catcher holds porter slot",0x26eb6aa,{0x48,0x8b,0x87,0x70,0x53,0x00,0x00,0x48,0x85,0xc0,0x74,0x1c,0x48,0x8b,0x88,0x80,0x00,0x00,0x00,0x48,0x85,0xc9,0x74,0x10},
            // Xbox: the same loads into rdi, the context and handle code inlined after them
            {{"xbox",{0x48,0x8b,0xbf,0x70,0x53,0x00,0x00,0x48,0x85,0xff,0x74,0x41,0x48,0x8b,0xbf,0x80,0x00,0x00,0x00,0x48,0x85,0xff,0x74,0x35}}}},
        // Xbox: no context function (inlined everywhere); its place is that inline in the holds-porter code, and the
        // handle test is the first of the function it calls with the context
        {"catcher context",0x27a6320,{0x48,0x8b,0x81,0xd8,0x00,0x00,0x00,0x48,0x05,0xa0,0x04,0x00,0x00,0xc3},
            {{"xbox",{0x48,0x8b,0x8f,0xd8,0x00,0x00,0x00,0x48,0x81,0xc1,0xa0,0x04,0x00,0x00}}}},
        {"catcher handle",0x28c6795,{0x44,0x8b,0x48,0x0c,0x41,0x81,0xf9,0xff,0xff,0x1f,0x00},
            {{"xbox",{0x8b,0x41,0x0c,0x48,0x8b,0xd1,0x3d,0xff,0xff,0x1f,0x00}}}},
        // the catcher's eat event: cmp byte [rcx+0x262],0 (it holds the porter), then the branch eatBranch checks
        {"catcher eat event",0x2a2cb91,{0x80,0xb9,0x62,0x02,0x00,0x00,0x00}},
        // the engine's IsGodMode: mov rax,[rip -> 0x7be6a50]; cmp dword [rax+0x24],1
        {"IsGodMode",0x34f6efe,{0x48,0x8b,0x05,0x4b,0xfb,0x6e,0x04,0x83,0x78,0x24,0x01},
            {{"xbox",{0x48,0x8b,0x05,0x4b,0x4d,0x03,0x04,0x83,0x78,0x24,0x01}}}}};
#ifndef MUTANT_GODMODE_PINS
    return codepins::check(s,expected).empty();
#else
    (void)s;(void)expected;return true;
#endif
}
std::optional<Porter> porter(const discovery::Sampler& s,uint64_t entity){
    uint64_t vt=0,link=0;
#ifndef MUTANT_GODMODE_PORTER
    if(!entity||!q(s,entity,vt)||vt!=s.base+game::DSPlayerEntity::Vtable)return std::nullopt;
#else
    (void)vt;if(!entity)return std::nullopt;
#endif
    Porter p;p.entity=entity;
    p.params=component(s,entity,game::DSPlayerEntity::ParamComponent,game::DSPlayerParamComponent::Vtable);p.life=component(s,entity,game::DSPlayerEntity::LifeComponent,game::DSPlayerLifeComponent::Vtable);
    if(!p.params||!p.life)return std::nullopt;
#ifndef MUTANT_GODMODE_LINK
    if(!q(s,p.life+LifeParams,link)||link!=p.params)return std::nullopt;   // the blood setter's own route to the flags
#else
    (void)link;
#endif
    if(!s.read(p.params+FlagWord,&p.flags,4)||!s.read(p.life+game::DSPlayerLifeComponent::Blood,&p.blood,4)||!s.read(p.life+game::DSPlayerLifeComponent::BloodMax,&p.full,4))return std::nullopt;
    if(!std::isfinite(p.blood)||!std::isfinite(p.full)||!(p.full>0)||p.full>GaugeCeiling||p.blood<0||p.blood>p.full)return std::nullopt;
    return p;
}
std::optional<God> god(const discovery::Sampler& s){
    God g;uint64_t object=0;
    if(!q(s,s.base+GodSlot,object)||!object)return std::nullopt;
    g.at=object+GodField;if(!s.read(g.at,&g.value,4))return std::nullopt;
#ifndef MUTANT_GODMODE_GOD_RANGE
    if(g.value<GodOff||g.value>GodInvulnerable)return std::nullopt;   // EGodMode: Off, On, Invulnerable
#endif
    return g;
}
bool release(const discovery::Sampler& s,uint64_t entity,const FloatWrite& write){
    const auto first=rescue::struggle(s,entity);if(!first||!(first->before<first->threshold))return false;
#ifndef MUTANT_GODMODE_RELEASE_GUARD
    const auto again=rescue::struggle(s,entity);
    if(!again||again->state!=first->state||again->before!=first->before||again->threshold!=first->threshold)return false;
#endif
    return write&&write(first->state+rescue::PullProgress,first->threshold);
}

std::optional<Catch> caught(const discovery::Sampler& s,uint64_t entity){
    namespace r=rescue;uint64_t vt=0,c=0,p=0,t=0,link=0,ctx=0;
    if(!entity||!q(s,entity,vt)||vt!=s.base+r::PorterVtable||!q(s,entity+r::PorterController,c)||!q(s,c,vt)||vt!=s.base+r::ControllerVtable
       ||!q(s,c+r::ControllerState,p)||!q(s,p,vt)||vt!=s.base+r::StateVtable||!q(s,p+r::StateDrag,t)||!q(s,t,vt)||vt!=s.base+r::PullVtable)
        return std::nullopt;
#ifndef MUTANT_GODMODE_LETGO_CHAIN
    if(!q(s,p+r::StatePorter,link)||link!=entity||!q(s,p+r::StateController,link)||link!=c
       ||!q(s,t+r::DragController,link)||link!=c||!q(s,t+r::DragPorter,link)||link!=entity)return std::nullopt;
#endif
    Catch out;out.state=t;
    if(!s.read(t+8,&out.flags,1)||(out.flags&5)!=1)return std::nullopt;   // active, its exit not asked yet
    if(!q(s,t+DragContext,ctx)||!s.read(ctx+ContextOffset+ContextHandle,&out.handle,4))return std::nullopt;
#ifndef MUTANT_GODMODE_LETGO_HANDLE
    if(out.handle==game::GameActor::NoActor||out.handle==0)return std::nullopt;   // the slot holds no catcher (a cord cut, a recovery)
#endif
    return out;
}
bool letGo(const discovery::Sampler& s,uint64_t entity,const ByteWrite& write){
    const auto first=caught(s,entity);if(!first)return false;
#ifndef MUTANT_GODMODE_LETGO_GUARD
    const auto again=caught(s,entity);
    if(!again||again->state!=first->state||again->handle!=first->handle||again->flags!=first->flags)return false;
#endif
    return write&&write(first->state+8,uint8_t(first->flags|4));
}
const unsigned char* eatOriginal(const discovery::Sampler& s){
#ifndef MUTANT_GODMODE_XBOX_EAT
    if(buildsel::xbox(s))return XboxEatOriginal;
#endif
    return EatOriginal;
}
const unsigned char* eatPatched(const discovery::Sampler& s){
#ifndef MUTANT_GODMODE_XBOX_PATCH
    if(buildsel::xbox(s))return XboxEatPatched;
#endif
    return EatPatched;
}
Branch eatBranch(const discovery::Sampler& s){
    unsigned char b[6]{};if(!s.read(s.base+EatBranch,b,6))return Branch::Other;
    if(!std::memcmp(b,eatOriginal(s),6))return Branch::Original;
    if(!std::memcmp(b,eatPatched(s),6))return Branch::Patched;
    return Branch::Other;
}
std::string annihilationSource(const discovery::Sampler& s){
    std::ostringstream o;uint64_t g=0,m=0,cur=0,req=0;uint32_t speed=0;float weight=0;uint8_t flag=0;
    if(q(s,s.base+game::DSGameState::Slot,g)&&g&&s.read(g+8,&cur,8)&&s.read(g+game::DSGameState::Bits,&req,8))
        o<<"game state 0x"<<std::hex<<cur<<" requests 0x"<<req<<std::dec<<" (Game Over "<<(((cur|req)&GameOverBit)?"yes":"no")<<")";
    else o<<"game state unreadable";
    if(q(s,s.base+game::DSCatcherManager::Slot,m)&&m&&s.read(m+0x2c0,&speed,4)&&s.read(m+0x2c4,&weight,4)&&s.read(m+0x2cc,&flag,1))
        o<<"; catcher manager +0x2c0 0x"<<std::hex<<speed<<std::dec<<" +0x2c4 "<<weight<<" +0x2cc "<<unsigned(flag)
         <<(speed==0x3a83126f?" (the catcher's eat path wrote these)":" (not the catcher's eat values)");
    else o<<"; catcher manager unreadable";
    return o.str();
}
void Holder::stop(const discovery::Sampler& s,const Api& api){
#ifndef MUTANT_GODMODE_GOD_RESTORE
    if(godBefore_&&*godBefore_<GodOn){const auto gd=god(s);if(gd&&gd->value==GodOn&&api.setGod)api.setGod(gd->at,*godBefore_);}
#endif
#ifndef MUTANT_GODMODE_PATCH_RESTORE
    if(patched_&&eatBranch(s)==Branch::Patched&&api.eat)api.eat(s.base+EatBranch,eatOriginal(s));
#endif
    patched_=false;annihilating_=false;
}
std::string Holder::on(const discovery::Sampler& s,uint64_t entity,const Gate& g,const Api& api){
    if(auto why=refusal(g);!why.empty())return why;
    if(on_)return "already on";
    if(!pins(s))return "the pinned code differs (not build 13300582?)";
    const auto p=porter(s,entity);if(!p)return "the porter's parameter or life component not found";
    if((p->flags&Held)!=Held&&!(api.word&&api.word(p->params+FlagWord,p->flags|Held)))return "the flag word was not written";
    had_=p->flags&Held;entity_=entity;params_=p->params;on_=true;dead_=false;godBefore_.reset();
    if(const auto gd=god(s)){godBefore_=gd->value;if(gd->value<GodOn&&api.setGod&&api.setGod(gd->at,GodOn))++godWrites;}
    patch(s,api);
    return {};
}
void Holder::patch(const discovery::Sampler& s,const Api& api){
    const auto b=eatBranch(s);
    if(b==Branch::Patched){patched_=true;return;}
#ifndef MUTANT_GODMODE_PATCH_CHECK
    if(b!=Branch::Original)return;   // another build or another patch: never written
#endif
    if(api.eat&&api.eat(s.base+EatBranch,eatPatched(s))){patched_=true;++eatPatches;}
}
std::string Holder::off(const discovery::Sampler& s,const Api& api,const std::string& why){
    if(!on_)return "already off";
    on_=false;lastOff=why;std::string done="flags";
    // Only the bits it added, and only on the parameter component it set them on.
    const auto p=porter(s,entity_);
    if(p&&p->params==params_){
#ifndef MUTANT_GODMODE_KEEP
        const uint32_t clear=Held&~had_;
#else
        const uint32_t clear=Held;
#endif
        if((p->flags&clear)&&!(api.word&&api.word(p->params+FlagWord,p->flags&~clear)))done="flags not cleared";
    }else done="flags left (porter not found)";
    stop(s,api);
    return done+", god mode "+(godBefore_?std::to_string(*godBefore_):std::string("unknown"))+" ("+why+")";
}
std::string Holder::state(const discovery::Sampler& s) const {
    std::ostringstream o;o<<(on_?"on":"off");
    if(on_){const auto p=porter(s,entity_);
        if(p&&p->params==params_)o<<": flags 0x"<<std::hex<<(p->flags&Held)<<std::dec<<" of 0x"<<std::hex<<Held<<std::dec<<", blood "<<p->blood<<"/"<<p->full;
        else o<<": porter not readable";}
    if(const auto gd=god(s))o<<", god mode "<<gd->value;else o<<", god mode unreadable";
    o<<", eat branch "<<(eatBranch(s)==Branch::Patched?"patched":eatBranch(s)==Branch::Original?"original":"unknown")<<", reasserts "<<reasserts<<", refills "<<refills<<", catches ended "<<letGos<<", annihilations "<<annihilations<<", releases "<<releases<<", blood-0 deaths "<<deaths;
    if(!on_&&!lastOff.empty())o<<", last off: "<<lastOff;
    return o.str();
}
void Holder::tick(const discovery::Sampler& s,uint64_t entity,const Gate& g,const Api& api,const Log& log){
    if(!on_){
        if(!auto_)return;
        const auto why=on(s,entity,g,api);
        if(why.empty()){autoWhy_.clear();if(log)log("GODMODE on (lab_godmode): "+state(s));}
        else if(why!=autoWhy_){autoWhy_=why;if(log)log("GODMODE lab_godmode waits: "+why);}
        return;
    }
    if(!g.thread)return;
    // Which path asked an Annihilation: logged once each time the bit rises (the patch stays on through it).
    {uint64_t gs=0,cur=0,req=0;
     const bool ann=q(s,s.base+game::DSGameState::Slot,gs)&&gs&&s.read(gs+8,&cur,8)&&s.read(gs+game::DSGameState::Bits,&req,8)&&((cur|req)&AnnihilationBit);
     if(ann&&!annihilating_){++annihilations;if(log)log("GODMODE Annihilation asked, eat branch "+std::string(eatBranch(s)==Branch::Patched?"patched":"NOT patched")+": "+annihilationSource(s));}
     annihilating_=ann;}
    // A world change is a load or another porter; an unreadable porter (an Annihilation or a cutscene) only skips.
    const auto p=entity?porter(s,entity):std::nullopt;
#ifndef MUTANT_GODMODE_WORLD
#ifndef MUTANT_GODMODE_STAY
    const bool gone=g.loading||(entity&&entity!=entity_)||(p&&p->params!=params_);
#else
    const bool gone=!g.loaded||(entity&&entity!=entity_)||(p&&p->params!=params_);
#endif
    if(gone){
        on_=false;lastOff=g.loading?"world changed (load)":"world changed (another porter)";   // the old porter is not written again
        stop(s,api);
        if(log)log("GODMODE off: "+lastOff);
        return;
    }
#endif
    if(!p||entity!=entity_)return;
    if(eatBranch(s)==Branch::Original)patch(s,api);   // put back by someone else: patched again
#ifndef MUTANT_GODMODE_HOLD
    if((p->flags&Held)!=Held&&api.word&&api.word(p->params+FlagWord,p->flags|Held)){
        if(!reasserts++&&log)log("GODMODE the game cleared a flag (0x"+[&]{std::ostringstream o;o<<std::hex<<(~p->flags&Held);return o.str();}()+"): set again (counted from now)");}
#endif
    if(const auto gd=god(s);gd&&gd->value<GodOn&&api.setGod&&api.setGod(gd->at,GodOn))++godWrites;
#ifndef MUTANT_GODMODE_REFILL_ZERO
    if(p->blood<=0){if(!dead_){dead_=true;++deaths;if(log)log("GODMODE blood 0: a death the flags did not stop (porter "+hex(entity)+")");}}
    else
#endif
    {dead_=false;
        if(p->blood<p->full&&api.blood&&api.blood(p->life,p->full)){
            if(!refills++&&log)log("GODMODE blood "+std::to_string(p->blood)+" below "+std::to_string(p->full)+": refilled (backup; counted from now)");}}
    const auto held=caught(s,entity);
#ifndef MUTANT_GODMODE_SPARE
    if(held&&api.spare&&api.spare(held->handle)){
        if(held->handle!=sparedHandle_){sparedHandle_=held->handle;++spared;
            if(log)log("GODMODE a catch kept: its catcher (handle "+hex(held->handle)+") is a placed boss whose fight is the catch; the eat branch stays patched");}
        return;}
#endif
    if(api.letGo&&api.letGo(entity)){++letGos;if(log)log("GODMODE a catch ended: the porter's caught state asked to exit (catcher handle "+hex(held?held->handle:game::GameActor::NoActor)+")");return;}
    if(api.release&&api.release(entity)){++releases;if(log)log("GODMODE a BT drag let go at its release threshold");}
}
std::string Holder::json(const discovery::Sampler& s) const {
    std::ostringstream o;o<<"{\"on\":"<<(on_?"true":"false")<<",\"auto\":"<<(auto_?"true":"false");
    const auto p=on_?porter(s,entity_):std::nullopt;
    if(p&&p->params==params_)o<<",\"flags\":"<<(p->flags&Held)<<",\"blood\":"<<p->blood<<",\"full\":"<<p->full;
    else o<<",\"flags\":null,\"blood\":null,\"full\":null";
    const auto gd=god(s);o<<",\"god\":";if(gd)o<<gd->value;else o<<"null";
    o<<",\"reasserts\":"<<reasserts<<",\"refills\":"<<refills<<",\"releases\":"<<releases<<",\"catches_ended\":"<<letGos<<",\"eat_patched\":"<<(patched_?"true":"false")<<",\"annihilations\":"<<annihilations<<",\"god_writes\":"<<godWrites
     <<",\"deaths\":"<<deaths<<",\"last_off\":\""<<lastOff<<"\"}";
    return o.str();
}
#ifdef _WIN32
namespace {
template<class T> bool poke(uint64_t at,T value){
    MEMORY_BASIC_INFORMATION m{};
    if(!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof m)||m.State!=MEM_COMMIT
       ||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS))||!(m.Protect&(PAGE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))
       ||at+sizeof value>reinterpret_cast<uint64_t>(m.BaseAddress)+m.RegionSize)return false;
    std::memcpy(reinterpret_cast<void*>(at),&value,sizeof value);return true;
}
}
Api nativeApi(discovery::Sampler& s){
    if(!pins(s))throw std::runtime_error("the pinned code differs");
    // 0x27400f0(status, value, mode 0, noStat 0): the game's blood setter, as rescue.cpp calls it; raising only.
    auto set=reinterpret_cast<void(*)(uint64_t,float,int32_t,int32_t)>(s.base+0x27400f0);auto* sp=&s;
    Api a;
    a.word=[](uint64_t at,uint32_t v){return poke(at,v);};
    a.setGod=[](uint64_t at,int32_t v){return poke(at,v);};
    a.blood=[sp,set](uint64_t life,float value){
        float v=0,m=0;
        if(!life||!sp->read(life+game::DSPlayerLifeComponent::Blood,&v,4)||!sp->read(life+game::DSPlayerLifeComponent::BloodMax,&m,4)||!std::isfinite(v)||!std::isfinite(m))return false;
        if(!(v>0)||!(value>v)||value>m||m>GaugeCeiling)return false;   // never the setter's zero path, never above the maximum
        set(life,value,0,0);return true;};
    a.release=[sp](uint64_t entity){return release(*sp,entity,[](uint64_t at,float v){return poke(at,v);});};
    a.letGo=[sp](uint64_t entity){return letGo(*sp,entity,[](uint64_t at,uint8_t v){return poke(at,v);});};
    // The six branch bytes in one aligned 8-byte exchange (on Steam EatBranch is 8-aligned, on Xbox at +1 of one; codepatch refuses bytes outside one word), so no
    // thread can see half of them. Ours is put back first (forgotten when the game's bytes are there already); bytes that
    // differ from what is there then go in as the group's one patch.
    a.eat=[](uint64_t at,const unsigned char* bytes){
        static codepatch::Group group("godmode eat branch");
        std::string why;if(!group.restore(why))return false;
        unsigned char now[6]{};if(!codepatch::process().read(at,now,6))return false;
        if(!std::memcmp(now,bytes,6))return true;
        codepatch::Item item=codepatch::code("branch",at,std::vector<uint8_t>(bytes,bytes+6));item.atomic=true;
        return group.apply({item},why);};
    return a;
}
#endif
}
