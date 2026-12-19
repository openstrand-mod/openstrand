#include "groupsupply.h"
#include "codepins.h"
#include "image.h"
#include "gamelayout.h"
#include "groupevents.h"
#include "own_strand.h"
#include "roads.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>
#include <stdexcept>
namespace mod::groupsupply {
bool sane(const Set& s){for(auto v:s)if(v<0||v>Most)return false;return true;}
static Set plus(const Set& a,const Set& b){Set o{};for(int k=0;k<Kinds;++k)o[size_t(k)]=int32_t(std::min<int64_t>(int64_t(a[size_t(k)])+b[size_t(k)],Most));return o;}
static bool any(const Set& s){for(auto v:s)if(v>0)return true;return false;}
Totals mine(const Structure& s){
    Totals t;
#ifndef MUTANT_GROUPSUPPLY_LIST_ANY
    t.materials=s.owner==1?plus(s.own,s.listed):s.own;   // a Net copy's list came with the builder's upload: his, not ours
#else
    t.materials=plus(s.own,s.listed);
#endif
    t.repairs=s.repair;return t;
}
Set Ledger::applied(int64_t key) const {auto it=applied_.find(key);return it==applied_.end()?Set{}:it->second;}
std::string Ledger::dump() const {std::ostringstream o;for(auto& [k,s]:applied_){o<<k;for(auto v:s)o<<" "<<v;o<<"\n";}return o.str();}
Ledger Ledger::load(const std::string& text){
    Ledger l;std::istringstream in(text);std::string line;
    while(std::getline(in,line)){
        std::istringstream row(line);int64_t key=0;Set s{};bool ok=bool(row>>key);
        for(auto& v:s)ok=ok&&bool(row>>v);
        if(ok&&sane(s))l.applied_[key]=s;}
    return l;
}
std::vector<Said> Supply::say(const std::vector<Structure>& all){
    std::vector<Said> out;if(!ready_)return out;
    for(auto& s:all){
        if(!s.key||!s.built||s.type==PaverType)continue;
        Totals t=mine(s);if(!sane(t.materials)||!sane(t.repairs))continue;
        if(!any(t.materials)&&!any(t.repairs))continue;    // nothing put in: nothing to say
        auto it=said_.find(s.key);
#ifndef MUTANT_GROUPSUPPLY_SAY_AGAIN
        if(it!=said_.end()&&it->second==t)continue;
#endif
        said_[s.key]=t;out.push_back({s.key,t});
        if(out.size()>=SayPerLook)break;}
    return out;
}
void Supply::answer(bool full){
    quiet_=full&&full_;   // a later full answer (the server started again, a reset) lists old totals: no credit for them
    if(full){heard_.clear();said_.clear();full_=true;}
}
void Supply::heard(int64_t key,int64_t party,const Totals& t){
    if(!key||party<=0||!sane(t.materials)||!sane(t.repairs))return;
    auto& was=heard_[{key,party}];
#ifndef MUTANT_GROUPSUPPLY_CREDIT_FIRST
    if(primed_&&!quiet_){
#else
    {
#endif
        bool more=false,fix=false;
        for(int k=0;k<Kinds;++k){more=more||t.materials[size_t(k)]>was.materials[size_t(k)];fix=fix||t.repairs[size_t(k)]>was.repairs[size_t(k)];}
        if(more||fix){auto& c=fresh_[key];c.key=key;c.materials=c.materials||more;c.repairs=c.repairs||fix;}}
    was=t;
}
Totals Supply::others(int64_t key) const {
    Totals t;
    for(auto it=heard_.lower_bound({key,0});it!=heard_.end()&&it->first.first==key;++it){t.materials=plus(t.materials,it->second.materials);t.repairs=plus(t.repairs,it->second.repairs);}
    return t;
}
Plan Supply::plan(const std::vector<Structure>& all,const std::function<std::optional<Set>(uint64_t)>& room,Ledger& ledger){
    Plan p;
    for(auto& s:all){
        if(!s.key||!s.built||s.type==PaverType||!s.object)continue;
        const Totals t=others(s.key);
        // Materials: up to what the others put in, counting what this game holds from others already.
#ifndef MUTANT_GROUPSUPPLY_TOP
        if(s.top&&s.level<s.top)
#endif
        {
            Give g;g.object=s.object;g.key=s.key;g.level=s.level;g.top=s.top;bool due=false;
            for(int k=0;k<Kinds;++k){
#ifndef MUTANT_GROUPSUPPLY_ADDS
                // What this game counts of the others' already: what was given (net) and, on another player's structure,
                // the contributors list its upload brought (the builder says it with his totals). On his own, the list is
                // his save's (strangers of the original service), which no one here says: not theirs.
#ifndef MUTANT_GROUPSUPPLY_OWN_LIST
                const int64_t counted=int64_t(s.net[size_t(k)])+(s.owner==1?0:s.listed[size_t(k)]);
#else
                const int64_t counted=int64_t(s.net[size_t(k)])+s.listed[size_t(k)];
#endif
                int64_t d=int64_t(t.materials[size_t(k)])-counted;
#else
                int64_t d=t.materials[size_t(k)];
#endif
                if(d>0){g.set[size_t(k)]=int32_t(d);due=true;}}
            if(due){
                auto left=room(s.object);
                if(left){
#ifndef MUTANT_GROUPSUPPLY_PAST_TOP
                    for(int k=0;k<Kinds;++k)g.set[size_t(k)]=std::max(0,std::min(g.set[size_t(k)],(*left)[size_t(k)]));
#endif
                    if(any(g.set))p.gives.push_back(g);}}
        }
        // Repairs: the others' repair counts not turned into durability here before.
        Set done=ledger.applied(s.key),next=done;Repair r;r.object=s.object;r.key=s.key;bool fix=false;
        for(int k=0;k<Kinds;++k){
            int64_t d=int64_t(t.repairs[size_t(k)])-done[size_t(k)];
            if(d>0){r.counts[size_t(k)]=int32_t(d);fix=true;next[size_t(k)]=t.repairs[size_t(k)];}}
        if(fix){
#ifndef MUTANT_GROUPSUPPLY_TWICE
            ledger.set(s.key,next);
#endif
            p.repairs.push_back(r);}
        // Credits: what others added to this porter's own structure since the last look.
        auto f=fresh_.find(s.key);
        if(f!=fresh_.end()){
#ifndef MUTANT_GROUPSUPPLY_CREDIT_ANY
            if(s.owner==1)
#endif
                p.credits.push_back(f->second);
            fresh_.erase(f);}
    }
    fresh_.clear();   // credits for structures not here are dropped (another player's, or one not loaded)
    if(full_)primed_=true;
    return p;
}
void take(Supply& s,const std::vector<groupevents::Answer>& reads,Counters& n){
    for(auto& a:reads){
        s.answer(a.full);
        for(auto& e:a.events){
            if(e.kind!="supply"||e.data.size()!=size_t(2*Kinds))continue;
            Totals t;for(int k=0;k<Kinds;++k){t.materials[size_t(k)]=int32_t(e.data[size_t(k)]);t.repairs[size_t(k)]=int32_t(e.data[size_t(Kinds+k)]);}
            s.heard(e.key,e.party,t);++n.heard;}}
}
static std::string counts(const Set& s){std::string o;for(auto v:s)o+=" "+std::to_string(v);return o;}
Step step(Supply& s,Ledger& ledger,const std::vector<Structure>& all,const Api& api,Counters& n){
    Step out;
    for(auto& said:s.say(all)){
        groupevents::Event e;e.kind="supply";e.key=said.key;
        for(auto v:said.totals.materials)e.data.push_back(v);
        for(auto v:said.totals.repairs)e.data.push_back(v);
        out.say.push_back(e);++n.said;
        out.notes.push_back("SUPPLY "+std::to_string(said.key)+" this porter put in"+counts(said.totals.materials)+", repairs"+counts(said.totals.repairs)+" -> server\n");}
    auto plan=s.plan(all,api.room,ledger);
    for(auto& g:plan.gives){
        api.give(g.object,g.set);++n.given;
        std::string line="SUPPLY "+std::to_string(g.key)+" the others' materials given here:"+counts(g.set);
        if(g.level<g.top&&api.supplied(g.object)
#ifndef MUTANT_GROUPSUPPLY_QUEUE_AGAIN
           &&s.queueOnce(g.key,g.level)
#endif
          ){api.levelUp(g.object);++n.levelUps;line+=", the next level supplied: level-up queued";}
        out.notes.push_back(line+"\n");}
    for(auto& r:plan.repairs){
        const float a=api.repair(r.object,r.counts);++n.repaired;out.ledgerChanged=true;
        out.notes.push_back("SUPPLY "+std::to_string(r.key)+" the others' repairs"+counts(r.counts)+": "+(a>0?"durability +"+std::to_string(int(a)):std::string("nothing worn here"))+"\n");}
    for(auto& c:plan.credits){
        ++n.credits;
        if(out.lines.size()<3)out.lines.push_back(c.materials&&c.repairs?u"A porter put materials into one of your structures and repaired it.":
                                                  c.materials?u"A porter put materials into one of your structures.":u"A porter repaired one of your structures.");}
    return out;
}
bool fields(const discovery::Sampler& s,uint64_t object,Structure& x){
    unsigned char b[ObjectBytes];uint64_t config=0;uint32_t level=0,top=0;float dur=0;uint8_t type=0;
    if(!object||!s.read(object+ObjectRead,b,sizeof b)||!s.read(object+LevelAt,&level,4)||!s.read(object+ConfigAt,&config,8)||!config
       ||!s.read(config+TopAt,&top,4)||!s.read(object+DurabilityAt,&dur,4)||!s.read(object+0x34,&type,1))return false;
    std::memcpy(x.own.data(),b+(OwnAt-ObjectRead),sizeof x.own);std::memcpy(x.net.data(),b+(NetAt-ObjectRead),sizeof x.net);
    std::memcpy(x.repair.data(),b+(RepairAt-ObjectRead),sizeof x.repair);
    int32_t count=0;uint64_t list=0;std::memcpy(&count,b+(ListCountAt-ObjectRead),4);std::memcpy(&list,b+(ListAt-ObjectRead),8);
    x.listed={};
    if(count<0||size_t(count)>ListMost)return false;
    for(int32_t i=0;i<count;++i){Set m{};if(!list||!s.read(list+uint64_t(i)*ListStride+ListMats,m.data(),sizeof m)||!sane(m))return false;x.listed=plus(x.listed,m);}
    if(!sane(x.own)||!sane(x.net)||!sane(x.repair)||level>16||top>16||!std::isfinite(dur))return false;
    x.object=object;x.level=level;x.top=top;x.durability=dur;x.type=type;return true;
}
std::vector<Structure> read(const discovery::Sampler& s,mod::ImageBase base,uint64_t imageSize){
    std::vector<Structure> out;
    for(auto& o:own_strand::readStructures(s,base,imageSize)){
        if(o.online.empty()||(o.record.state!=1&&o.record.state!=2))continue;
        Structure x;x.key=groupevents::levelKey(o.online);x.owner=o.owner;x.built=true;x.position=o.record.at.position;
        if(fields(s,o.record.object,x))out.push_back(x);}
    return out;
}
Api nativeApi(discovery::Sampler& s){
#ifdef _WIN32
    // The routines shared with roads.cpp (give, status, the level totals), the repair method and this porter's repair.
    // The Xbox app's build (another compile; docs/design/xbox.md): the same functions with their own prologues, read
    // whole; give there has no "forced" fourth argument (its callers all passed 1: it always stores the delivery), so the
    // same call does the same. The level-up queue is roads::nativeQueue (on the Xbox build the game has it only inlined).
    static const codepins::Table pins={
        {"supply give",0x2c321a0,{0x40,0x53,0x57,0x41,0x57,0x48,0x83,0xec,0x40},
         {{"xbox",{0x40,0x53,0x55,0x57,0x48,0x83,0xec,0x20,0x8b,0xa9,0x84,0x00,0x00,0x00,0x49,0x8b,0xf8,0x48,0x89,0x91,0x58,0x04,0x00,0x00}}}},
        {"supply status",0x2c59770,{0x40,0x55,0x53,0x56,0x57,0x41,0x56,0x48,0x8b,0xec},
         {{"xbox",{0x4c,0x8b,0xdc,0x55,0x53,0x56,0x49,0x8d,0x6b,0xa1,0x48,0x81,0xec,0x90,0x00,0x00,0x00}}}},
        {"supply totals",0x2c5d9d0,{0x40,0x55,0x56,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x48},
         {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7c,0x24,0x18,0x41,0x56,0x48,0x83,0xec,0x20,0x33,0xc0,0x49,0x8b,0xf8}}}},
        {"supply repair method",0x2ca2d30,{0x48,0x83,0xec,0x48,0x8b,0x81,0x84,0x00,0x00,0x00,0xba,0x01,0x00,0x00,0x00,0x4c,0x8b,0x81,0x90,0x00}},
        {"supply own repair",0x2c41cb0,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0x6c,0x24,0x80,0x48,0x81,0xec,0x80,0x01,0x00,0x00,
                          0x48,0x8b,0x05,0x5d,0xf3,0x31,0x02,0x48,0x33,0xc4,0x48,0x89,0x45,0x68,0x8b,0x02,0x41,0xbd,0x01,0x00,0x00,0x00,0x01,0x81,0x60,0x02,0x00,0x00},
         {{"xbox",{0x4c,0x8b,0xdc,0x55,0x57,0x41,0x57,0x48,0x8d,0x6c,0x24,0x90,0x48,0x81,0xec,0x70,0x01,0x00,0x00,0x8b,0x02,0x48,0x8b,0xf9,0x01,0x81,0x60,0x02,0x00,0x00,
                   0x8b,0x42,0x04}}}}};
    if(!codepins::check(s,pins).empty())throw std::runtime_error("structure material functions differ");
    auto give=reinterpret_cast<void(*)(uint64_t,uint64_t,const int32_t*,uint8_t,void*)>(s.base+0x2c321a0);
    auto status=reinterpret_cast<uint8_t(*)(uint64_t,int32_t*,int32_t*)>(s.base+0x2c59770);
    const roads::Queue queue=roads::nativeQueue(s);
    auto total=reinterpret_cast<void(*)(uint64_t,uint32_t,int32_t*)>(s.base+0x2c5d9d0);
    auto ownRepair=reinterpret_cast<void(*)(uint64_t,const int32_t*)>(s.base+0x2c41cb0);
    const uint64_t repairMethod=s.base+0x2ca2d30;
    // A construction object: its class pointer in the image, a config, and the repair method in its table's slot.
    auto construction=[&s,repairMethod](uint64_t object){
        uint64_t table=0,config=0,slot=0;
        return object&&s.read(object,&table,8)&&table>=s.base&&s.read(object+ConfigAt,&config,8)&&config&&s.read(table+0x140,&slot,8)&&slot==repairMethod;};
    Api api;
    api.give=[&s,give,construction](uint64_t object,const Set& mats){
        uint64_t t=0;if(!construction(object)||!sane(mats)||!s.read(object+0x458,&t,8))return;
        Set copy=mats;give(object,t,copy.data(),1,nullptr);};
    api.room=[&s,total,construction](uint64_t object)->std::optional<Set>{
        Structure x;uint64_t config=0;uint32_t top=0;
        if(!construction(object)||!fields(s,object,x)||!s.read(object+ConfigAt,&config,8)||!s.read(config+TopAt,&top,4)||!top||top>16)return std::nullopt;
        Set need{};total(object,top,need.data());if(!sane(need))return std::nullopt;
        Set left{};for(int k=0;k<Kinds;++k){int64_t l=int64_t(need[size_t(k)])-x.own[size_t(k)]-x.listed[size_t(k)]-x.net[size_t(k)];left[size_t(k)]=l>0?int32_t(l):0;}
        return left;};
    api.supplied=[status,construction](uint64_t object){Set need{},have{};return construction(object)&&status(object,need.data(),have.data())==0;};
    api.levelUp=[&s,queue,construction](uint64_t object){uint64_t manager=0;if(construction(object)&&s.read(s.base+game::DSConstructionPointManager::Slot,&manager,8)&&manager)queue(manager,object);};
    auto amount=[&s](uint64_t object,const Set& counts)->float{
        uint64_t config=0;float values[Kinds]{};
        if(!sane(counts)||!s.read(object+ConfigAt,&config,8)||!config||!s.read(config+RepairValueAt,values,sizeof values))return 0;
        double a=0;for(int k=0;k<Kinds;++k){if(!std::isfinite(values[k])||values[k]<0||values[k]>1e6f)return 0;a+=double(counts[size_t(k)])*values[k];}
        return float(a);};
    // Only where the structure wears at its level (config +0xa0 + 4 * (level - 1), at most the fifth) and is worn: the
    // method caps at that durability, and a structure that does not wear has none (it would be set to 0).
    auto worn=[&s](uint64_t object){
        uint64_t config=0;uint32_t level=0;float most=0,now=0;
        if(!s.read(object+ConfigAt,&config,8)||!config||!s.read(object+LevelAt,&level,4)||!s.read(object+DurabilityAt,&now,4))return false;
        const uint32_t i=std::min<uint32_t>(std::max<uint32_t>(level,1)-1,4);
        return s.read(config+MaxDurabilityAt+4*i,&most,4)&&std::isfinite(most)&&most>0&&std::isfinite(now)&&now<most;};
    api.repair=[construction,amount,worn,repairMethod](uint64_t object,const Set& counts)->float{
        if(!construction(object)||!worn(object)){return 0;}
        const float a=amount(object,counts);if(!(a>0))return 0;
        reinterpret_cast<void(*)(uint64_t,float)>(repairMethod)(object,a);return a;};
    api.deliverRepair=[construction,amount,worn,ownRepair,repairMethod](uint64_t object,const Set& counts)->float{
        if(!construction(object)||!worn(object)){return 0;}   // the menu offers no repair then
        const float a=amount(object,counts);
        if(a>0)reinterpret_cast<void(*)(uint64_t,float)>(repairMethod)(object,a);
        Set copy=counts;ownRepair(object,copy.data());return a;};
    return api;
#else
    (void)s;throw std::runtime_error("structure materials need the game");
#endif
}
// --- the fake world ---
void Sandbox::add(int64_t key,uint8_t owner,uint32_t level,uint32_t top,const Set& need,float durability){
    Thing t;t.s.key=key;t.s.owner=owner;t.s.level=level;t.s.top=top;t.s.durability=durability;t.s.object=0x5000000+uint64_t(things_.size()+1)*0x1000;t.s.type=6;
    t.need=need;t.maxDurability=1000;t.values={1,1,2,2,3,3};things_[key]=t;
}
std::vector<Structure> Sandbox::read() const {std::vector<Structure> out;for(auto& [k,t]:things_)out.push_back(t.s);return out;}
Sandbox::Thing* Sandbox::at(uint64_t object){for(auto& [k,t]:things_)if(t.s.object==object)return &t;return nullptr;}
const Sandbox::Thing* Sandbox::find(int64_t key) const {auto it=things_.find(key);return it==things_.end()?nullptr:&it->second;}
// The fake level rule: level L needs L thirds (of `top`) of the top level's need in every material.
static uint32_t levelOf(const Sandbox::Thing& t){
    const Set have=plus(plus(t.s.own,t.s.listed),t.s.net);uint32_t l=1;
    for(uint32_t lv=2;lv<=t.s.top;++lv){
        bool all=true;for(int k=0;k<Kinds;++k)all=all&&int64_t(have[size_t(k)])*t.s.top>=int64_t(t.need[size_t(k)])*lv;
        if(!all)break;
        l=lv;}
    return l;
}
Api Sandbox::api(){
    Api a;
    a.give=[this](uint64_t o,const Set& m){if(auto* t=at(o))if(t->s.level<t->s.top)t->s.net=plus(t->s.net,m);};
    a.room=[this](uint64_t o)->std::optional<Set>{auto* t=at(o);if(!t)return std::nullopt;Set have=plus(plus(t->s.own,t->s.listed),t->s.net),left{};
        for(int k=0;k<Kinds;++k){left[size_t(k)]=std::max(0,t->need[size_t(k)]-have[size_t(k)]);}
        return left;};
    a.supplied=[this](uint64_t o){auto* t=at(o);return t&&levelOf(*t)>t->s.level;};
    a.levelUp=[this](uint64_t o){if(auto* t=at(o)){if(!slow)t->s.level=std::max(t->s.level,levelOf(*t));++levelUps;}};
    a.repair=[this](uint64_t o,const Set& c)->float{auto* t=at(o);if(!t)return 0;float x=0;for(int k=0;k<Kinds;++k){x+=float(c[size_t(k)])*float(t->values[size_t(k)]);}
        t->s.durability=std::min(t->maxDurability,t->s.durability+x);return x;};
    a.deliverRepair=a.repair;
    return a;
}
bool Sandbox::deliver(int64_t key,const Set& m){auto it=things_.find(key);if(it==things_.end()||!sane(m))return false;auto& t=it->second;t.s.own=plus(t.s.own,m);t.s.level=std::max(t.s.level,levelOf(t));return true;}
bool Sandbox::repairHere(int64_t key,const Set& c){auto it=things_.find(key);if(it==things_.end()||!sane(c))return false;auto& t=it->second;t.s.repair=plus(t.s.repair,c);
    float x=0;for(int k=0;k<Kinds;++k){x+=float(c[size_t(k)])*float(t.values[size_t(k)]);}
    t.s.durability=std::min(t.maxDurability,t.s.durability+x);return true;}
bool Sandbox::wear(int64_t key,float d){auto it=things_.find(key);if(it==things_.end())return false;it->second.s.durability=d;return true;}
}
