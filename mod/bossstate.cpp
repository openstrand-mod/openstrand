#include "bossstate.h"
#include "census.h"
#include "codepins.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <sstream>
namespace mod::bossstate {
// The three boss functions that identify the build: the catcher actor's vtable slot 23, the titan damage component's entity-update body
// and the catcher message handler. The Xbox build's own first bytes (the same functions, other prologues).
const codepins::Table& pinTable(){
    static const codepins::Table expected=[]{
    codepins::Table t={
        {"boss function 1",0x2a0db30,{0x40,0x53,0x56,0x57,0x41,0x54,0x48,0x81,0xec,0x48,0x01,0x00,0x00,0x48,0x8b,0x05},
            {{"xbox",{0x40,0x53,0x56,0x57,0x41,0x55,0x41,0x56,0x48,0x81,0xec,0x20,0x01,0x00,0x00,0x48}}}},
        {"boss function 2",0x2a5ec50,{0x4c,0x8b,0xdc,0x53,0x57,0x48,0x81,0xec,0x08,0x06,0x00,0x00,0xc4,0xc1,0x78,0x29},
            {{"xbox",{0x48,0x8b,0xc4,0x48,0x89,0x58,0x10,0x48,0x89,0x70,0x18,0x57,0x41,0x54,0x41,0x55}}}},
        {"boss function 3",0x2a68da0,{0x40,0x55,0x53,0x41,0x55,0x41,0x56,0x48,0x8d,0xac,0x24,0x58,0xff,0xff,0xff,0x48},
            {{"xbox",{0x40,0x55,0x53,0x56,0x41,0x55,0x48,0x8d,0xac,0x24,0x28,0xff,0xff,0xff,0x48,0x81}}}}};
#ifdef MUTANT_BOSSSTATE_XBOX_BYTES
    for(auto& p:t)p.builds.clear();   // the mutant: the Xbox build is held to the pinned bytes
#endif
    return t;}();
    return expected;
}
namespace {
template<class T> std::optional<T> value(const discovery::Sampler& s,uint64_t at){T v{};if(!s.read(at,&v,sizeof v))return {};return v;}
uint64_t pointer(const discovery::Sampler& s,uint64_t at){return value<uint64_t>(s,at).value_or(0);}
std::optional<float> number(const discovery::Sampler& s,uint64_t at){auto v=value<float>(s,at);return v&&std::isfinite(*v)?v:std::nullopt;}
std::optional<Life> life(const discovery::Sampler& s,uint64_t current,uint64_t full){
    auto c=number(s,current),f=number(s,full);
#ifndef MUTANT_BOSSSTATE_LIFE
    if(!c||!f||*c<0||!(*f>0)||*c>*f)return {};
#endif
    return Life{c.value_or(0),f.value_or(1)};
}
std::string hex(uint64_t n){std::ostringstream o;o<<"0x"<<std::hex<<n;return o.str();}
bool pins(const discovery::Sampler& s){
#ifndef MUTANT_BOSSSTATE_PINS
    return codepins::check(s,pinTable()).empty();
#else
    (void)s;return true;
#endif
}
void components(const discovery::Sampler& s,Actor& a){
    auto n=value<int32_t>(s,a.entity+game::Entity::ComponentCount);uint64_t list=pointer(s,a.entity+game::Entity::Components);
    if(!n||*n<0||*n>512||(*n&&!list))return;
    a.componentsKnown=true;
    for(int32_t i=0;i<*n;++i){
        uint64_t c=pointer(s,list+8*uint64_t(i)),vt=pointer(s,c);if(!c||!vt){a.componentsKnown=false;continue;}
        a.componentVtables.push_back(vt>=s.base?vt-s.base:vt);
        if(vt!=s.base+game::DSCatcherBaseComponent::Vtable&&vt!=s.base+game::DSCatcherTitanDamageComponent::Vtable)continue;
#ifndef MUTANT_BOSSSTATE_OWNER
        if(pointer(s,c+game::EntityComponent::Owner)!=a.entity)continue;
        if(vt==s.base+game::DSCatcherBaseComponent::Vtable&&value<uint32_t>(s,c+0x58)!=std::optional<uint32_t>(a.id))continue;
#endif
        if(vt==s.base+game::DSCatcherTitanDamageComponent::Vtable&&a.kind==3){
            if(a.component){a.life.reset();a.lifeAddress=0;a.componentsKnown=false;return;}
            a.component=c;a.state=pointer(s,c+0x880);
            if(!a.state)continue;
            a.lifeAddress=a.state+0x50;a.life=life(s,a.lifeAddress,a.state+0x54);
            a.phaseFlags=value<uint32_t>(s,a.state+0x134);
            for(unsigned j=0;j<18;++j)a.parts.push_back(life(s,a.state+0x5c+12*j,a.state+0x60+12*j));
        }else if(vt==s.base+game::DSCatcherBaseComponent::Vtable&&a.kind!=3){
            if(a.component){a.life.reset();a.lifeAddress=0;a.componentsKnown=false;return;}
            a.component=c;a.lifeAddress=c+game::DSCatcherBaseComponent::Life;a.life=life(s,a.lifeAddress,c+game::DSCatcherBaseComponent::Full);
            // 0x2a6d110 saves the MsgDsAiAction hash and result pointer in either of two 0x18-byte slots.
            // +0x10 is an action wait timer (-1 sentinel), not a proven attack cooldown.
            for(unsigned j=0;j<2;++j){uint64_t slot=c+0x160+0x18*j;
                auto id=value<uint32_t>(s,slot);auto result=value<uint64_t>(s,slot+8);
                if(id&&result)a.actions.push_back({*id,*result,number(s,slot+0x10)});}
        }
    }
}
}
std::optional<Command> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string s;in>>s;)w.push_back(s);
#ifndef MUTANT_BOSSSTATE_STAMP
    if(stamp.empty()||w.empty()||w.back()!=stamp)return {};
#endif
    if(w.empty())return {};
    w.pop_back();if(w.empty())return {};
    Command c;if(w[0]=="bosshit")c.hit=true;else if(w[0]!="bossstate")return {};
#ifndef MUTANT_BOSSSTATE_ARITY
    if(w.size()!=(c.hit?2u:1u))return {};
#else
    if(w.size()<(c.hit?2u:1u))return {};
#endif
    if(c.hit){
        if(w[1].empty()||w[1].find_first_not_of("0123456789")!=std::string::npos)return {};
        try{auto n=std::stoul(w[1]);
#ifndef MUTANT_BOSSSTATE_RANGE
            if(!n||n>100)return {};
#endif
            c.damage=unsigned(n);
        }catch(...){return {};}
    }return c;
}
std::string refusal(const Gate& g,bool hit){
#ifndef MUTANT_BOSSSTATE_LAB
    if(!g.lab)return "needs puppet_probe and command files";
#endif
#ifndef MUTANT_BOSSSTATE_THREAD
    if(!g.thread)return "not on the game thread";
#endif
#ifndef MUTANT_BOSSSTATE_WORLD
    if(!g.loaded)return "no settled loaded world";
    if(hit&&(!g.inWorld||g.event||g.riding))return "not in open-world play (event or vehicle)";
#else
    (void)hit;
#endif
    return {};
}
Snapshot read(const discovery::Sampler& s,uint64_t porter){return read(census::Census::take(s,s.base),porter);}
Snapshot read(const census::Census& c,uint64_t porter){
    Snapshot out;out.porter.entity=porter;if(!c.sampler())return out;
    const auto& s=*c.sampler();
    if(porter){
        auto& p=out.porter;p.id=value<uint32_t>(s,porter+game::Entity::ActorId);p.destructibility=value<uint64_t>(s,porter+game::Entity::Destructibility);
        if(p.destructibility&&*p.destructibility){
            p.damage=number(s,*p.destructibility+0x68);p.extraLife=number(s,*p.destructibility+0x6c);
            uint64_t r=pointer(s,*p.destructibility+0x30);if(r)p.destructibilityFull=number(s,r+0x24);
        }
#ifndef MUTANT_BOSSSTATE_BLOOD
        uint64_t status=pointer(s,porter+game::DSPlayerEntity::LifeComponent);if(status)p.blood=life(s,status+game::DSPlayerLifeComponent::Blood,status+game::DSPlayerLifeComponent::BloodMax);
#else
        if(p.destructibility&&*p.destructibility){uint64_t status=pointer(s,porter+game::DSPlayerEntity::LifeComponent);if(status)p.blood=life(s,status+game::DSPlayerLifeComponent::Blood,status+game::DSPlayerLifeComponent::BloodMax);}
#endif
    }
    uint64_t cm=pointer(s,s.base+game::DSCatcherManager::Slot),records=cm?pointer(s,cm+game::DSCatcherManager::Records):0;auto nr=cm?value<int32_t>(s,cm+game::DSCatcherManager::RecordCount):std::nullopt;
    if(nr&&*nr>=0&&*nr<=64&&(!*nr||records)){
        out.recordsKnown=true;
        for(int32_t i=0;i<*nr;++i){uint64_t at=records+uint64_t(i)*game::CatcherRecord::Stride;Record r;r.address=at;
            auto id=value<uint32_t>(s,at+game::CatcherRecord::Id);auto kind=value<uint8_t>(s,at+game::CatcherRecord::Type);auto inactive=value<uint8_t>(s,at+game::CatcherRecord::Ended);auto weak=value<uint64_t>(s,at);
            if(!id||!kind||!inactive||!weak){out.recordsKnown=false;continue;}
            r.territory=pointer(s,at+game::CatcherRecord::Territory);r.id=*id;r.kind=*kind;r.active=!*inactive;r.entity=*weak>=game::WeakPtrRTTITarget::Bias?*weak-game::WeakPtrRTTITarget::Bias:0;r.percent=number(s,at+game::CatcherRecord::Percent);out.records.push_back(r);
        }
    }
    // The catcher units of the actor census (census.h: the list read once, its one bound).
#ifndef MUTANT_BOSSSTATE_BOUNDS
    if(!c.readable()||c.units().empty())return out;
#endif
    out.actorsKnown=true;
    for(size_t i=0;i<c.units().size();++i){
        const auto& u=c.units()[i];if(!u.address)continue;
        if(!u.vtableKnown){out.actorsKnown=false;continue;}if(u.kind!=census::Kind::Catcher)continue;
        const uint64_t r=pointer(s,u.address+game::GameActorUnit::Resource);auto kind=r?value<uint8_t>(s,r+game::BtUnitResource::CatcherType):std::nullopt;
        const auto& pool=c.pool(i);   // the pool's own bound: first id + count <= 0x2000 (census::IdSpan)
        if(!pool.known||!kind){out.actorsKnown=false;continue;}
        for(uint32_t j=0;j<pool.count;++j){
            const uint64_t at=pool.actors[j];if(!at)continue;
            auto live=value<uint8_t>(s,at+game::GameActor::Live);if(!live){out.actorsKnown=false;continue;}
#ifndef MUTANT_BOSSSTATE_ACTIVE
            if(!*live)continue;
#endif
            Actor a;a.address=at;a.unit=u.address;a.kind=*kind;
            auto id=value<uint32_t>(s,at+game::GameActor::Id);
#ifndef MUTANT_BOSSSTATE_CLASS
            if(pointer(s,at)!=s.base+game::DSCatcherGameActor::Vtable||!id||(*id&NoActor)!=((7u<<13)|(pool.first+j))){out.actorsKnown=false;continue;}
#endif
            a.id=id.value_or(NoActor);a.lod=value<uint32_t>(s,at+game::GameActor::Lod);a.realizationFlags=value<uint64_t>(s,at+0xe0);
            std::array<double,3> pos{};
#ifndef MUTANT_BOSSSTATE_POSITION
            if(s.read(at+game::GameActor::Place,pos.data(),24)&&std::all_of(pos.begin(),pos.end(),[](double x){return std::isfinite(x)&&std::fabs(x)<=100000;}))a.position=pos;
#else
            a.position=pos;
#endif
            uint64_t weak=pointer(s,at+game::GameActor::EntityWeak);if(weak>=0x10000&&!(weak&7))a.entity=weak-game::WeakPtrRTTITarget::Bias;
            if(a.entity)components(s,a);
            if(a.entity&&a.kind==3)a.mind=multiboss::titanMind(s,a.entity);
            out.actors.push_back(std::move(a));
        }
    }
    return out;
}
namespace {
template<class T> void opt(std::ostream& o,const std::optional<T>& v){if(v)o<<*v;else o<<"null";}
void health(std::ostream& o,const std::optional<Life>& l){if(l)o<<"{\"current\":"<<l->current<<",\"full\":"<<l->full<<"}";else o<<"null";}
const char* kind(unsigned k){switch(k){case 0:return "catcher";case 1:return "quad";case 2:return "whale";case 3:return "titan";case 4:return "ghost";default:return "unknown";}}
}
std::string json(const Snapshot& s){
    std::ostringstream o;o<<std::setprecision(12)<<"{\"actors_known\":"<<(s.actorsKnown?"true":"false")<<",\"records_known\":"<<(s.recordsKnown?"true":"false")<<",\"position_axes\":\"native_xyz_z_up\",\"actors\":[";
    bool comma=false;for(auto& a:s.actors){if(comma)o<<",";comma=true;
        o<<"{\"id\":"<<a.id<<",\"address\":\""<<hex(a.address)<<"\",\"entity\":\""<<hex(a.entity)<<"\",\"kind\":\""<<kind(a.kind)<<"\",\"type\":"<<a.kind<<",\"position\":";
        if(a.position)o<<"["<<(*a.position)[0]<<","<<(*a.position)[1]<<","<<(*a.position)[2]<<"]";else o<<"null";
        o<<",\"lod\":";opt(o,a.lod);o<<",\"realization_flags\":";opt(o,a.realizationFlags);
        o<<",\"components_known\":"<<(a.componentsKnown?"true":"false")<<",\"component_vtables\":[";
        for(size_t j=0;j<a.componentVtables.size();++j){if(j)o<<",";o<<"\""<<hex(a.componentVtables[j])<<"\"";}o<<"]";
        o<<",\"life\":";health(o,a.life);o<<",\"damage_component\":\""<<hex(a.component)<<"\",\"damage_state\":\""<<hex(a.state)<<"\",\"phase_flags\":";opt(o,a.phaseFlags);
        o<<",\"accepts_combat_damage\":null,\"invulnerable\":null,\"ai\":{\"behaviour_id\":null,\"state_id\":null,\"target\":";
        const bool mind=a.mind&&a.mind->known;
        if(mind)o<<"["<<a.mind->target[0]<<","<<a.mind->target[1]<<","<<a.mind->target[2]<<"]";else o<<"null";
        o<<",\"targets_porter\":null,\"attack_cooldown\":null,\"last_attack_time\":null,\"titan_controller\":";
        if(!a.mind)o<<"null";
        else{auto& m=*a.mind;o<<"{\"component\":\""<<hex(m.component)<<"\",\"known\":"<<(m.known?"true":"false");
            if(m.known){o<<",\"target_distance\":"<<m.distance<<",\"flags\":"<<m.flags<<",\"no_move\":"<<((m.flags&multiboss::TitanNoMove)?"true":"false")
                <<",\"move_flag\":";if(m.moving)o<<(*m.moving?"true":"false");else o<<"null";
                o<<",\"start_move_distance\":";opt(o,m.startMove);o<<",\"end_move_distance\":";opt(o,m.endMove);}
            // The move helper and the path it names (path=hold: its own ring, not the global titan path).
            o<<",\"move_helper\":";if(m.helper)o<<"\""<<hex(m.helper)<<"\"";else o<<"null";
            o<<",\"path\":";if(m.helper&&m.helperPath)o<<"\""<<hex(m.helperPath)<<"\"";else o<<"null";
            o<<",\"own_path\":"<<(m.helper&&m.own?"true":"false")<<",\"path_nodes\":"<<m.helperPlaces.size();
            o<<"}";}
        o<<",\"actions\":[";
        for(size_t j=0;j<a.actions.size();++j){if(j)o<<",";auto& x=a.actions[j];o<<"{\"id\":"<<x.id<<",\"result_address\":\""<<hex(x.result)<<"\",\"wait_timer\":";opt(o,x.timer);o<<"}";}
        o<<"],\"unknown_reason\":\"target, behaviour node and attack timing layouts not established\"},\"part_lives\":[";
        for(size_t j=0;j<a.parts.size();++j){if(j)o<<",";health(o,a.parts[j]);}o<<"]}";
    }
    o<<"],\"records\":[";comma=false;for(auto& r:s.records){if(comma)o<<",";comma=true;
        o<<"{\"address\":\""<<hex(r.address)<<"\",\"id\":"<<r.id<<",\"entity\":\""<<hex(r.entity)<<"\",\"type\":"<<r.kind<<",\"active\":"<<(r.active?"true":"false")<<",\"percent\":";opt(o,r.percent);o<<"}";}
    auto& p=s.porter;o<<"],\"porter\":{\"entity\":\""<<hex(p.entity)<<"\",\"id\":";opt(o,p.id);o<<",\"destructibility\":";
    if(p.destructibility)o<<"\""<<hex(*p.destructibility)<<"\"";else o<<"null";
    o<<",\"destructibility_state\":\""<<(!p.destructibility?"unreadable":!*p.destructibility?"absent":"present")<<"\",\"damage\":";opt(o,p.damage);o<<",\"extra_life\":";opt(o,p.extraLife);o<<",\"full\":";opt(o,p.destructibilityFull);o<<",\"blood\":";health(o,p.blood);o<<"}}";return o.str();
}
Hit hit(const discovery::Sampler& s,uint64_t porter,const Gate& gate,const Owned& owned,unsigned damage,const Hurt& hurt){
    auto no=[](const std::string& why){return Hit{false,"refused: "+why};};
    if(auto why=refusal(gate,true);!why.empty())return no(why);
    if(!damage||damage>100)return no("N must be 1..100 percentage points");
#ifndef MUTANT_BOSSSTATE_OWNED
    if(!owned.farFight||owned.id==NoActor||!owned.territory||!porter||owned.porter!=porter||!owned.manager||owned.manager!=pointer(s,s.base+game::DSCatcherManager::Slot))return no("no owned far boss in this world");
#endif
    if(!pins(s))return no("pinned boss functions differ");
    auto before=read(s,porter);const Actor* chosen=nullptr;
    for(auto& a:before.actors)if((a.id&NoActor)==(owned.id&NoActor)){if(chosen)return no("ambiguous actor id");chosen=&a;}
    if(!before.actorsKnown||!before.recordsKnown||!chosen)return no("actor/records unavailable");
    const Actor& a=*chosen;
    if(a.kind>4||!a.lod||*a.lod!=2||!a.entity||!a.life||!a.lifeAddress||!a.componentsKnown)return no("boss not realized with understood life");
#ifndef MUTANT_BOSSSTATE_RECORD
    unsigned matched=0;
    for(auto& r:before.records)if(r.active&&(r.id&NoActor)==(a.id&NoActor)&&r.entity==a.entity&&r.kind==a.kind&&r.territory==owned.territory)++matched;
    if(matched!=1)return no("owned actor has no unique active far fight record");
#endif
    float percent=a.life->current/a.life->full*100.f,next=std::max(0.05f,percent-float(damage));
#ifndef MUTANT_BOSSSTATE_FLOOR
    if(!(next<percent)||!(a.life->full*next/100.f>0))return no("life at floor");
#else
    next=percent-float(damage);
#endif
    // Re-read immediately before invoking the existing storybosshit writer. A replacement entity/state must not
    // receive an old observation. The native writer itself validates the life block again.
    auto fresh=read(s,porter);auto same=std::find_if(fresh.actors.begin(),fresh.actors.end(),[&](const Actor& b){return b.id==a.id&&b.address==a.address&&b.entity==a.entity&&b.component==a.component&&b.state==a.state&&b.lifeAddress==a.lifeAddress&&b.life&&b.life->current==a.life->current&&b.life->full==a.life->full&&b.lod==a.lod;});
#ifndef MUTANT_BOSSSTATE_STALE
    unsigned freshRecord=0;
    for(auto& r:fresh.records)if(r.active&&(r.id&NoActor)==(a.id&NoActor)&&r.entity==a.entity&&r.kind==a.kind&&r.territory==owned.territory&&value<uint8_t>(s,r.address+game::CatcherRecord::Ended)==std::optional<uint8_t>(0))++freshRecord;
    bool recordOkay=freshRecord==1;
#ifdef MUTANT_BOSSSTATE_RECORD
    recordOkay=true;
#endif
    if(!fresh.actorsKnown||!fresh.recordsKnown||same==fresh.actors.end()||!recordOkay||pointer(s,s.base+game::DSCatcherManager::Slot)!=owned.manager)return no("boss changed since read");
#else
    (void)same;
#endif
    if(!hurt)return no("no story boss writer");
    hurt(a,next);
    auto after=read(s,porter);auto b=std::find_if(after.actors.begin(),after.actors.end(),[&](const Actor& x){return x.id==a.id&&x.address==a.address&&x.entity==a.entity&&x.lifeAddress==a.lifeAddress&&x.life;});
    if(b==after.actors.end())return {false,"unverified: actor/life unavailable after writer"};
    bool changed=b->life->current<a.life->current;
    return {changed,"actor "+hex(a.id)+" "+hex(a.address)+" life "+std::to_string(a.life->current)+" -> "+std::to_string(b->life->current)+(changed?" (replay health writer; combat acceptance unknown)":" (unchanged: writer refused)")};
}
}
