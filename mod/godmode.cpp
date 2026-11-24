#include "godmode.h"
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
    if(vt!=s.base+vtable||!q(s,c+ComponentOwner,owner)||owner!=entity)return 0;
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
    struct Pin{uint64_t rva;std::vector<unsigned char> bytes;};
    static const Pin expected[]={
        // the blood setter: S+0x98, NEVER_DEAD (bt 0x19) and NEVER_DEAD_ONCE, then NO_DAMAGE (bt 0x17)
        {0x27400f0,{0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,0x81,0x98,0x00,0x00,0x00,0x48,0x8b,0xd9,0x8b,0x88,0xc8,0x05,
                    0x00,0x00,0x0f,0xba,0xe1,0x19,0x72,0x0c,0xf7,0x80,0xcc,0x05,0x00,0x00,0x00,0x00,0x00,0x08,0x74,0x08,
                    0xc5,0xf2,0x5f,0x0d,0x74,0x7e,0x44,0x01,0x0f,0xba,0xe1,0x17}},
        // the damage handler: test dword [rax+0x5c8], NO_DAMAGE_HIT
        {0x271c20c,{0xf7,0x80,0xc8,0x05,0x00,0x00,0x00,0x00,0x00,0x01}},
        // the flag helper: *(state+0x50)+0x428 (the parameter component) ... and [r8+0x5b0], the bitset
        {0x27ed4f0,{0x48,0x8b,0x41,0x50,0x48,0x8b,0x88,0x28,0x04,0x00,0x00,0x48,0x85,0xc9,0x74,0x20}},
        {0x27ed519,{0x41,0x21,0x80,0xb0,0x05,0x00,0x00}},
        // the state scheduler runs a slot's exit (+0x50) when bit 2 of its +8 is set
        {0x2993f4c,{0xf6,0x41,0x08,0x04,0x74,0x06,0x48,0x8b,0x01,0xff,0x50,0x50}},
        // a catcher's "do I hold him": slot 16 (*(C+0x5370)+0x80), its context *(T+0xd8)+0x4a0, handle +0xc
        {0x26eb6aa,{0x48,0x8b,0x87,0x70,0x53,0x00,0x00,0x48,0x85,0xc0,0x74,0x1c,0x48,0x8b,0x88,0x80,0x00,0x00,0x00,0x48,0x85,0xc9,0x74,0x10}},
        {0x27a6320,{0x48,0x8b,0x81,0xd8,0x00,0x00,0x00,0x48,0x05,0xa0,0x04,0x00,0x00,0xc3}},
        {0x28c6795,{0x44,0x8b,0x48,0x0c,0x41,0x81,0xf9,0xff,0xff,0x1f,0x00}},
        // the engine's IsGodMode: mov rax,[rip -> 0x7be6a50]; cmp dword [rax+0x24],1
        {0x34f6efe,{0x48,0x8b,0x05,0x4b,0xfb,0x6e,0x04,0x83,0x78,0x24,0x01}}};
    for(auto& p:expected){std::vector<unsigned char> got(p.bytes.size());
#ifndef MUTANT_GODMODE_PINS
        if(!s.read(s.base+p.rva,got.data(),got.size())||got!=p.bytes)return false;
#else
        (void)s;(void)got;
#endif
    }
    return true;
}
std::optional<Porter> porter(const discovery::Sampler& s,uint64_t entity){
    uint64_t vt=0,link=0;
#ifndef MUTANT_GODMODE_PORTER
    if(!entity||!q(s,entity,vt)||vt!=s.base+PorterVtable)return std::nullopt;
#else
    (void)vt;if(!entity)return std::nullopt;
#endif
    Porter p;p.entity=entity;
    p.params=component(s,entity,PorterParams,ParamsVtable);p.life=component(s,entity,PorterLife,LifeVtable);
    if(!p.params||!p.life)return std::nullopt;
#ifndef MUTANT_GODMODE_LINK
    if(!q(s,p.life+LifeParams,link)||link!=p.params)return std::nullopt;   // the blood setter's own route to the flags
#else
    (void)link;
#endif
    if(!s.read(p.params+FlagWord,&p.flags,4)||!s.read(p.life+BloodValue,&p.blood,4)||!s.read(p.life+BloodMax,&p.full,4))return std::nullopt;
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
    if(out.handle==NoHandle||out.handle==0)return std::nullopt;   // the slot holds no catcher (a cord cut, a recovery)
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
std::string Holder::on(const discovery::Sampler& s,uint64_t entity,const Gate& g,const Api& api){
    if(auto why=refusal(g);!why.empty())return why;
    if(on_)return "already on";
    if(!pins(s))return "the pinned code differs (not build 13300582?)";
    const auto p=porter(s,entity);if(!p)return "the porter's parameter or life component not found";
    if((p->flags&Held)!=Held&&!(api.word&&api.word(p->params+FlagWord,p->flags|Held)))return "the flag word was not written";
    had_=p->flags&Held;entity_=entity;params_=p->params;on_=true;dead_=false;godBefore_.reset();
    if(const auto gd=god(s)){godBefore_=gd->value;if(gd->value<GodOn&&api.setGod&&api.setGod(gd->at,GodOn))++godWrites;}
    return {};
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
#ifndef MUTANT_GODMODE_GOD_RESTORE
    if(godBefore_&&*godBefore_<GodOn){const auto gd=god(s);if(gd&&gd->value==GodOn&&api.setGod)api.setGod(gd->at,*godBefore_);}
#endif
    return done+", god mode "+(godBefore_?std::to_string(*godBefore_):std::string("unknown"))+" ("+why+")";
}
std::string Holder::state(const discovery::Sampler& s) const {
    std::ostringstream o;o<<(on_?"on":"off");
    if(on_){const auto p=porter(s,entity_);
        if(p&&p->params==params_)o<<": flags 0x"<<std::hex<<(p->flags&Held)<<std::dec<<" of 0x"<<std::hex<<Held<<std::dec<<", blood "<<p->blood<<"/"<<p->full;
        else o<<": porter not readable";}
    if(const auto gd=god(s))o<<", god mode "<<gd->value;else o<<", god mode unreadable";
    o<<", reasserts "<<reasserts<<", refills "<<refills<<", catches ended "<<letGos<<", releases "<<releases<<", blood-0 deaths "<<deaths;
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
    const auto p=g.loaded&&entity==entity_?porter(s,entity):std::nullopt;
#ifndef MUTANT_GODMODE_WORLD
    if(!p||p->params!=params_){
        on_=false;lastOff="world changed";   // the old porter's memory is not touched again
        if(godBefore_&&*godBefore_<GodOn){const auto gd=god(s);if(gd&&gd->value==GodOn&&api.setGod)api.setGod(gd->at,*godBefore_);}
        if(log)log("GODMODE off: world changed");
        return;
    }
#else
    if(!p)return;
#endif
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
    if(api.letGo&&api.letGo(entity)){++letGos;if(log)log("GODMODE a catch ended: the porter's caught state asked to exit");return;}
    if(api.release&&api.release(entity)){++releases;if(log)log("GODMODE a BT drag let go at its release threshold");}
}
std::string Holder::json(const discovery::Sampler& s) const {
    std::ostringstream o;o<<"{\"on\":"<<(on_?"true":"false")<<",\"auto\":"<<(auto_?"true":"false");
    const auto p=on_?porter(s,entity_):std::nullopt;
    if(p&&p->params==params_)o<<",\"flags\":"<<(p->flags&Held)<<",\"blood\":"<<p->blood<<",\"full\":"<<p->full;
    else o<<",\"flags\":null,\"blood\":null,\"full\":null";
    const auto gd=god(s);o<<",\"god\":";if(gd)o<<gd->value;else o<<"null";
    o<<",\"reasserts\":"<<reasserts<<",\"refills\":"<<refills<<",\"releases\":"<<releases<<",\"catches_ended\":"<<letGos<<",\"god_writes\":"<<godWrites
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
        if(!life||!sp->read(life+BloodValue,&v,4)||!sp->read(life+BloodMax,&m,4)||!std::isfinite(v)||!std::isfinite(m))return false;
        if(!(v>0)||!(value>v)||value>m||m>GaugeCeiling)return false;   // never the setter's zero path, never above the maximum
        set(life,value,0,0);return true;};
    a.release=[sp](uint64_t entity){return release(*sp,entity,[](uint64_t at,float v){return poke(at,v);});};
    a.letGo=[sp](uint64_t entity){return letGo(*sp,entity,[](uint64_t at,uint8_t v){return poke(at,v);});};
    return a;
}
#endif
}
