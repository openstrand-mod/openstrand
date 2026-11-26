// The spawn registry's wire form (spawnwire.h) and the registry's save/restore (spawnreg.h).
#include "spawnwire.h"
#include <cstring>
namespace mod::spawnreg {
namespace wire {
namespace {
constexpr uint32_t Magic=0x31475253;   // "SRG1": a registry's state
constexpr uint32_t MaxGroups=1u<<20,MaxMembers=1u<<20,MaxOptions=256,MaxLoads=4096;
}
void Out::f64(double v){uint64_t b=0;std::memcpy(&b,&v,8);u64(b);}
uint8_t In::u8(){if(!need(1))return 0;return uint8_t(b_[at_++]);}
uint32_t In::u32(){if(!need(4))return 0;uint32_t v=0;for(int i=0;i<4;++i)v|=uint32_t(uint8_t(b_[at_++]))<<(8*i);return v;}
uint64_t In::u64(){if(!need(8))return 0;uint64_t v=0;for(int i=0;i<8;++i)v|=uint64_t(uint8_t(b_[at_++]))<<(8*i);return v;}
double In::f64(){const uint64_t b=u64();double v=0;std::memcpy(&v,&b,8);return v;}
std::string In::str(size_t max){const uint32_t n=u32();if(!ok||n>max||!need(n)){ok=false;return {};}std::string s=b_.substr(at_,n);at_+=n;return s;}
void put(Out& o,const Placement& p){
    o.str(p.kind);for(double v:p.at)o.f64(v);o.u32(p.count);o.f64(p.spread);o.u8(uint8_t(p.behaviour));o.f64(double(p.yaw));o.str(p.owner);
    o.u8(p.force);o.u8(p.zGiven);
    o.u32(uint32_t(p.options.set.size()));for(const auto& [n,v]:p.options.set){o.str(n);o.str(v);}
    o.u32(uint32_t(p.route.size()));for(const auto& q:p.route)for(double v:q)o.f64(v);
    o.str(p.routeMode);
}
bool get(In& i,Placement& p){
    p=Placement{};
    p.kind=i.str(256);for(auto& v:p.at)v=i.f64();p.count=i.u32();p.spread=i.f64();
    const uint8_t b=i.u8();if(b>2)i.ok=false;p.behaviour=Behaviour(b);
    p.yaw=float(i.f64());p.owner=i.str(256);p.force=i.u8()!=0;p.zGiven=i.u8()!=0;
    const uint32_t n=i.count(MaxOptions);for(uint32_t k=0;k<n&&i.ok;++k){auto name=i.str(256);auto value=i.str(4096);p.options.set.emplace_back(name,value);}
    const uint32_t r=i.count(uint32_t(MaxRoutePoints));for(uint32_t k=0;k<r&&i.ok;++k){Vec3 q{};for(auto& v:q)v=i.f64();p.route.push_back(q);}
    p.routeMode=i.str(32);
    return i.ok;
}
void put(Out& o,const Group& g){
    o.u32(g.key);put(o,g.p);o.u8(uint8_t(g.state));o.str(g.why);
    o.u32(uint32_t(g.members.size()));for(auto m:g.members)o.u64(m);
    o.u32(g.alive);o.u32(g.coming);o.u64(g.since);o.u64(g.retry);o.u64(g.releasing);
    o.u64(g.born);o.u64(g.notBefore);o.u64(g.offset);o.u32(g.respawns);o.u8(g.beaten?(g.byLife?2:1):0);o.u8(g.expired);o.u8(g.despawned);   // beaten: 2 by its members' life
    o.u64(g.asked);o.u8(g.told);
}
bool get(In& i,Group& g){
    g=Group{};
    g.key=i.u32();if(!get(i,g.p))return false;
    const uint8_t s=i.u8();if(s>uint8_t(State::Refused))i.ok=false;g.state=State(s);g.why=i.str(1<<16);
    const uint32_t n=i.count(MaxMembers);g.members.reserve(n);for(uint32_t k=0;k<n&&i.ok;++k)g.members.push_back(i.u64());
    g.alive=i.u32();g.coming=i.u32();g.since=i.u64();g.retry=i.u64();g.releasing=i.u64();
#ifndef MUTANT_SPAWNWIRE_TIMES_LOST
    g.born=i.u64();g.notBefore=i.u64();g.offset=i.u64();
#else
    i.u64();i.u64();i.u64();   // the mutant: a group's lifetime, wave and respawn times lost across a reload
#endif
    g.respawns=i.u32();{const uint8_t b=i.u8();g.beaten=b!=0;
#ifndef MUTANT_SPAWNWIRE_LIFE_LOST
     g.byLife=b==2;
#endif
    }g.expired=i.u8()!=0;g.despawned=i.u8()!=0;
    g.asked=i.u64();g.told=i.u8()!=0;
    return i.ok;
}
void put(Out& o,const Look& l){
    o.u8(l.loaded);o.u64(l.porter);o.u64(l.manager);o.u8(l.gameOver);o.u8(l.loading);o.u8(l.porterKnown);for(double v:l.porterAt)o.f64(v);
}
bool get(In& i,Look& l){
    l=Look{};
    l.loaded=i.u8()!=0;l.porter=i.u64();l.manager=i.u64();l.gameOver=i.u8()!=0;l.loading=i.u8()!=0;l.porterKnown=i.u8()!=0;for(auto& v:l.porterAt)v=i.f64();
    return i.ok;
}
void put(Out& o,const Command& c){
    o.u8(uint8_t(c.verb));put(o,c.placement);o.u8(c.key.has_value());o.u32(c.key.value_or(0));o.u8(c.tag.has_value());o.u32(c.tag.value_or(0));o.u8(c.all);
}
bool get(In& i,Command& c){
    c=Command{};
    const uint8_t v=i.u8();if(v>uint8_t(Verb::Despawn))i.ok=false;c.verb=Verb(v);
    if(!get(i,c.placement))return false;
    const bool hasKey=i.u8()!=0;const uint32_t key=i.u32();if(hasKey)c.key=key;
    const bool hasTag=i.u8()!=0;const uint32_t tag=i.u32();if(hasTag)c.tag=tag;
    c.all=i.u8()!=0;
    return i.ok;
}
std::string encode(const Request& r){Out o;o.str(r.kind);o.u32(r.pool);o.u8(r.hasGroup);if(r.hasGroup)put(o,r.group);o.str(r.why);return o.take();}
bool decode(const std::string& b,Request& r){
    In i(b);r=Request{};r.kind=i.str(256);r.pool=i.u32();r.hasGroup=i.u8()!=0;if(r.hasGroup)get(i,r.group);r.why=i.str(1<<16);return i.done();}
std::string encode(const Reply& r){
    Out o;o.u8(uint8_t(r.result));o.u32(r.value);o.u32(uint32_t(r.members.size()));for(auto m:r.members)o.u64(m);o.str(r.text);return o.take();}
bool decode(const std::string& b,Reply& r){
    In i(b);r=Reply{};const uint8_t x=i.u8();if(x>uint8_t(Result::Refused))i.ok=false;r.result=Result(x);r.value=i.u32();
    const uint32_t n=i.count(MaxMembers);for(uint32_t k=0;k<n&&i.ok;++k)r.members.push_back(i.u64());
    r.text=i.str(1<<16);return i.done();}
}
std::string Registry::save()const{
    wire::Out o;o.u32(wire::Magic);
    o.u32(uint32_t(groups_.size()));for(const auto& [key,g]:groups_)wire::put(o,g);
    o.u32(uint32_t(loads_.size()));
    for(const auto& [kind,l]:loads_){o.str(kind);o.u8(uint8_t(l.state));o.u32(l.pool);o.u64(l.since);o.u64(l.retry);o.u64(l.idle);o.u8(l.stale);}
    o.u32(uint32_t(preloads_.size()));for(const auto& [kind,until]:preloads_){o.str(kind);o.u64(until);}
    o.u8(dropIdle_);o.u32(next_);o.u64(porter_);o.u64(manager_);o.u64(settled_);o.u8(seen_);o.u8(between_);
    o.u64(lingerMs);o.u32(holdPool);
    return o.take();
}
bool Registry::restore(const std::string& bytes,std::string& why){
    wire::In i(bytes);
    if(i.u32()!=wire::Magic){why="not a spawn registry's state";return false;}
    std::map<uint32_t,Group> groups;std::map<std::string,Load> loads;std::map<std::string,uint64_t> preloads;
    const uint32_t n=i.count(wire::MaxGroups);
    for(uint32_t k=0;k<n&&i.ok;++k){Group g;if(!wire::get(i,g))break;if(groups.count(g.key)){i.ok=false;break;}groups[g.key]=g;}
    const uint32_t m=i.count(wire::MaxLoads);
    for(uint32_t k=0;k<m&&i.ok;++k){auto kind=i.str(256);Load l;const uint8_t s=i.u8();if(s>uint8_t(Load::Ready))i.ok=false;l.state=Load::S(s);
        l.pool=i.u32();l.since=i.u64();l.retry=i.u64();l.idle=i.u64();l.stale=i.u8()!=0;loads[kind]=l;}
    const uint32_t p=i.count(wire::MaxLoads);
    for(uint32_t k=0;k<p&&i.ok;++k){auto kind=i.str(256);preloads[kind]=i.u64();}
    const bool dropIdle=i.u8()!=0;const uint32_t next=i.u32();const uint64_t porter=i.u64(),manager=i.u64(),settled=i.u64();
    const bool seen=i.u8()!=0,between=i.u8()!=0;const uint64_t linger=i.u64();const uint32_t hold=i.u32();
    if(!i.done()){why="a spawn registry's state that does not read (cut short, or another layout)";return false;}
    groups_=std::move(groups);loads_=std::move(loads);preloads_=std::move(preloads);
    dropIdle_=dropIdle;next_=next;porter_=porter;manager_=manager;settled_=settled;seen_=seen;between_=between;lingerMs=linger;holdPool=hold;
    return true;
}
}
