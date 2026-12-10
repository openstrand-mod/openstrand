#include "storyfacts.h"
#include "../common/hash.h"
#include "../data/story/native/story_catalogue.hpp"
#include "../world/storyfacts.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <stdexcept>
namespace mod::storyfacts {
namespace sc=st::storycat;
namespace {
// The FactDatabase's Global-context value maps: the same open-addressed tables the game's own bool (0x1afcc10) and integer
// (0x1afc710) getters use (mod/game_offsets.md, "Story progress"). The resolver's bounded, read-only pass reads only the
// documented offsets; an absent key reads as the fact resource's default in the game, which is not known here, so it stays
// unresolved instead of being guessed.
constexpr uint32_t FactMapMax=4096;
constexpr uint64_t DbContexts=0x20,DbContextCapacity=0x2c,DbContextStride=0x20,DbContextGuid=8,DbContextRecord=0x18;
constexpr uint64_t CtxBoolMap=0xb0,CtxBoolCapacity=0xbc,CtxIntMap=0x50,CtxIntCapacity=0x5c;
constexpr uint64_t FactMapStride=0x18,FactMapGuid=4,FactMapValue=0x14;
bool mapPointer(uint64_t p){return p>=0x10000&&p<0x0000800000000000ull;}
uint32_t load32(const uint8_t* p){uint32_t v;std::memcpy(&v,p,sizeof v);return v;}
uint64_t load64(const uint8_t* p){uint64_t v;std::memcpy(&v,p,sizeof v);return v;}
std::vector<Info> build(){
    std::vector<Info> out;
    for(int i=0;i<sc::kMFactCount;++i){
        const sc::MFactRow& r=sc::kMirrorFacts[i];Info x;x.idx=i;x.name=r.name;x.isInt=r.kind==sc::kMFactInt;x.cls=r.cls;x.rising=r.rising!=0;
        std::memcpy(x.guid.data(),r.guid,16);x.id=world::storyfacts::keyOfGuid(r.guid);
        x.success=r.cls!=C&&successName(r.name);x.mission=missionOfName(r.name);
        out.push_back(x);}
    return out;
}
const std::vector<Info>& all(){static const std::vector<Info> v=build();return v;}
const std::map<int64_t,int>& byId(){static const std::map<int64_t,int> m=[]{std::map<int64_t,int> x;for(auto& i:all())x.emplace(i.id,i.idx);return x;}();return m;}
}
int count(){return int(all().size());}
const Info& info(int idx){static const Info none;return idx>=0&&idx<count()?all()[size_t(idx)]:none;}
int indexOfId(int64_t id){auto f=byId().find(id);return f==byId().end()?-1:f->second;}
int indexOfGuid(const uint8_t* g){
    if(!g)return -1;
    static const std::map<std::array<uint8_t,16>,int> m=[]{std::map<std::array<uint8_t,16>,int> x;for(auto& i:all())x.emplace(i.guid,i.idx);return x;}();
    std::array<uint8_t,16> key{};std::memcpy(key.data(),g,16);
    auto f=m.find(key);return f==m.end()?-1:f->second;
}
bool successName(const char* name){
    if(!name)return false;
    for(const char* s:{"_success","_cleared","mission_success","porter_rescued"})if(std::strstr(name,s))return true;
    return false;
}
int missionOfName(const char* name){
    if(!name)return -1;
    const char* p=std::strchr(name,'_');if(!p)return -1;
    int v=0,k=0;
    for(++p;k<5&&*p>='0'&&*p<='9';++p,++k)v=v*10+(*p-'0');
    return k==5&&*p=='_'?v:-1;
}

// ---- wire
groupevents::Event toEvent(int idx,int value){
    groupevents::Event e;const Info& i=info(idx);
    if(i.idx<0)return e;
    e.kind="fact";e.key=i.id;e.value=value;
    return e;
}
Heard fromEvent(const groupevents::Event& e){
    Heard h;
    if(e.kind!="fact"||e.key<1)return h;
    const int idx=indexOfId(e.key);
    if(idx<0)return h;
    const Info& i=info(idx);
#ifndef MUTANT_FACTS_WIRE
    if(i.isInt?(e.value<0||e.value>world::storyfacts::ValueMax):(e.value!=0&&e.value!=1))return h;
#endif
    h.idx=idx;h.value=int(e.value);h.own=e.own;h.leader=e.leader;h.name=e.name;h.ageMs=double(std::max<int64_t>(0,e.age))*1000.0;h.ok=true;
    return h;
}

// ---- rules
DecideOut decide(const DecideIn& in){
    DecideOut o;
    if(in.srv==in.loc){o.why="equal";return o;}
    const bool falling=in.srv<in.loc;
    o.act=Act::Refuse;
#ifndef MUTANT_FACTS_RISING_ONLY
    if(falling&&in.rising){o.why="rising only: this game's value stays (it is said to the server)";return o;}
#endif
#ifndef MUTANT_FACTS_SUCCESS
    if(in.success&&!falling&&in.missionHere!=0){o.why="a success fact while its mission may be in progress here";return o;}
#endif
    o.act=Act::Defer;
#ifndef MUTANT_FACTS_FOLLOWED
    if(in.ownerFollowed){o.why="its cutscene is followed here (its own facts wait until it has ended)";return o;}
#endif
#ifndef MUTANT_FACTS_SCENE_READER
    if(in.cls==C&&!in.readerFollowed){o.why="a scene condition: it is applied only for a cutscene followed here that reads it";return o;}
#endif
    if(in.cls==F&&!falling&&in.ownerRunning){o.why="its cutscene's network runs here";return o;}
#ifndef MUTANT_FACTS_FALLING
    if(falling&&in.readerBusy){o.why="a falling edge of a fact a busy scene here reads";return o;}
#endif
    o.act=Act::Set;o.why="";
    return o;
}

void Mirror::hear(const Heard& h,double nowMs){
    if(!h.ok||h.idx<0||h.idx>=int(s_.size()))return;
    Slot& s=s_[size_t(h.idx)];
    if(!s.srvKnown||s.srv!=h.value)s.logged=false;
    s.srvKnown=true;s.srv=h.value;s.leader=h.leader;
    // This game's change is settled when the server holds it, or when the server's entry is newer than this game's say (another
    // value won: a higher one for a rising fact, the leader's or a later writer's for a scene condition): it is not said again.
    // An entry older than the say means the say is still on its way, or was lost: it is said again after ResayMs.
#ifndef MUTANT_FACTS_SETTLED
    if(s.dirty&&(s.srv==s.loc||(info(h.idx).rising&&s.srv>=s.loc)||(s.saidValue==s.loc&&nowMs-h.ageMs+1500>=s.saidAt)))s.dirty=false;
#else
    if(s.dirty&&s.srv==s.loc)s.dirty=false;
#endif
}
void Mirror::newWorld(){for(auto& s:s_){s.locKnown=false;s.dirty=false;s.saidValue=-1;s.appliedTo=-1;s.retries=0;}far_=false;farTold_=false;}
void Mirror::applied(int idx,bool ok,double nowMs){
    if(idx<0||idx>=int(s_.size()))return;
    Slot& s=s_[size_t(idx)];
    if(!ok){++refused_;s.act=Act::Refuse;s.why="the set did not go through";s.appliedTo=-1;s.appliedAt=-1e18;return;}
    s.appliedAt=nowMs;s.loc=s.appliedTo;s.locKnown=true;++applied_;
}
Step Mirror::step(const Env& env,double now){
    Step out;
    if(!env.enabled||!env.inWorld||env.areaChanging||env.loading||!env.read)return out;
    const int n=std::min<int>(count(),int(s_.size()));
    std::vector<int> pending;int risingSets=0;
    for(int i=0;i<n;++i){
        const Info& f=info(i);Slot& s=s_[size_t(i)];
        const Look look=env.read(i);
        if(!look.known){s.locKnown=false;s.act=Act::None;continue;}
        // ---- this game's own changes
        if(!s.locKnown){
            // The first sight of a fact in this world: a baseline, not an edge; progress this game already holds is said.
            s.loc=look.value;s.locKnown=true;
            if(f.rising&&look.value>(s.srvKnown?s.srv:0))s.dirty=true;
        }else if(look.value!=s.loc){
            const bool ours=s.appliedTo==look.value&&now-s.appliedAt<ApplySettleMs*2;      // read back what this game set
            const bool putBack=now-s.appliedAt<ApplySettleMs;                                 // the game's own code undid or redid it
#ifndef MUTANT_FACTS_ECHO
            if(!ours&&!putBack)
#endif
            {if(!f.rising||look.value>s.loc)s.dirty=true;}
            s.loc=look.value;
        }
        // A rising fact this game holds above the server's (a say that was lost): said again.
        if(!s.dirty&&f.rising&&s.srvKnown&&s.loc>s.srv&&now-s.saidAt>=ResayMs)s.dirty=true;
        // ---- what to say
        if(s.dirty&&(!s.srvKnown||s.loc!=s.srv)&&(s.saidValue!=s.loc||now-s.saidAt>=ResayMs)){
            bool held=false;
#ifndef MUTANT_FACTS_SAY_FOLLOWED
            held=env.ownerFollowed&&env.ownerFollowed(i);   // its cutscene is followed here: its own facts wait
#endif
            if(!held){out.say.push_back({i,s.loc});s.saidAt=now;s.saidValue=s.loc;++said_;}
        }else if(s.dirty&&s.srvKnown&&s.loc==s.srv)s.dirty=false;
        // ---- what to set
        s.act=Act::None;s.why="";
        if(s.dirty||!s.srvKnown)continue;
        DecideIn in;in.cls=f.cls;in.rising=f.rising;in.isInt=f.isInt;in.srv=s.srv;in.loc=s.loc;in.success=f.success;
        if(s.srv==s.loc)continue;
        if(f.success&&f.mission>0&&env.missionHere)in.missionHere=env.missionHere(f.mission);
        in.ownerFollowed=env.ownerFollowed&&env.ownerFollowed(i);
        in.readerFollowed=env.readerFollowed&&env.readerFollowed(i);
        in.ownerRunning=f.cls==F&&s.srv>s.loc&&env.ownerRunning&&env.ownerRunning(i);
        in.readerBusy=s.srv<s.loc&&env.readerBusy&&env.readerBusy(i);
        DecideOut d=decide(in);
        if(d.act==Act::Set){
            // Set already: it did not read back yet, or the game keeps putting it back.
            if(s.appliedTo==s.srv&&s.appliedAt>=0){
                if(now-s.appliedAt<RetryMs)d={Act::None,"set: it reads back soon"};
                else if(s.retries>=RetryMax)d={Act::Refuse,"set several times: the game puts it back here"};
                else ++s.retries;}
        }else if(d.act==Act::None)s.retries=0;
        s.act=d.act;s.why=d.why;
        if(d.act==Act::Set){pending.push_back(i);if(f.cls!=C)++risingSets;}
        else if(d.act==Act::Defer)++deferred_;
        else if(d.act==Act::Refuse)++refused_;
        if(d.act!=Act::None&&d.act!=Act::Set&&!s.logged&&std::strcmp(d.why,"equal")!=0){
            s.logged=true;
            out.log.push_back(std::string("story fact ")+f.name+" "+std::to_string(s.loc)+" here, "+std::to_string(s.srv)+" in the group: "+(d.act==Act::Defer?"waits: ":"kept: ")+d.why);}
    }
    // ---- sets
#ifndef MUTANT_FACTS_FAR
    far_=risingSets>FarBehind;
#else
    far_=false;
#endif
    if(far_&&!farTold_){farTold_=true;out.log.push_back("story facts: this game is far behind the group's story ("+std::to_string(risingSets)+" facts differ): none is set; the group's save brings it up to date");}
    if(!far_)farTold_=false;
    int made=0;
    for(int i:pending){
        if(made>=SetsPerTick)break;
        const Info& f=info(i);Slot& s=s_[size_t(i)];
        if(far_&&f.cls!=C){s.act=Act::Defer;s.why="far behind the group's story: held";continue;}
        if(!env.apply){s.act=Act::Defer;s.why="the writes are off here";continue;}
        out.set.push_back({i,s.srv,s.loc,s.why});s.appliedTo=s.srv;++made;
    }
    return out;
}
Status Mirror::status() const{
    Status st;st.said=said_;st.applied=applied_;st.deferred=deferred_;st.refused=refused_;st.farBehind=far_;
    for(int i=0;i<count()&&i<int(s_.size());++i){const Slot& s=s_[size_t(i)];
        if(s.srvKnown)++st.known;if(s.locKnown)++st.resolved;if(s.dirty)++st.dirty;if(s.act==Act::Defer||s.act==Act::Set)++st.pending;}
    return st;
}
std::vector<std::string> Mirror::describe() const{
    std::vector<std::string> out;
    for(int i=0;i<count()&&i<int(s_.size());++i){const Slot& s=s_[size_t(i)];
        if(!s.srvKnown&&!s.locKnown)continue;
        out.push_back(std::to_string(i)+" "+info(i).name+": group "+(s.srvKnown?std::to_string(s.srv):"?")+", here "+(s.locKnown?std::to_string(s.loc):"not resolved")+
                      (s.dirty?", to say":"")+(s.act==Act::Set?", to set":s.act==Act::Defer?", waits":s.act==Act::Refuse?", kept":"")+(*s.why?(std::string(": ")+s.why):""));}
    return out;
}

// ---- the game
const codepins::Table& pins(){
    static const codepins::Table t=[]{
        codepins::Table x=cutfollow::pins();
        x.push_back({"FactDatabase int get",IntGet,{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x59,0x18,0x48,0x8b,0xf9,0x48,0x8b,0xcb,0x49,0x8b,0xf0,0x48,0x8b,0xea,0xff,0x15,-1,-1,-1,-1,0x84,0xc0,0x75,0x09,0x48,0x8b,0xcb}});
        x.push_back({"FactDatabase int set",IntSet,{0x40,0x53,0x55,0x56,0x41,0x56,0x48,0x83,0xec,0x58,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x40,0x48,0x8d,0x59,0x18,0x44,0x89,0x4c,0x24,0x38,0x48,0x8b,0xe9,0xc6,0x44,0x24,0x30,0x00}});
        return x;}();
    return t;
}
std::string verify(const discovery::Sampler& s){
    static codepins::Once once;
    return once.verify(s,pins());
}
Api nativeApi(const discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the story fact mirror needs the game (Windows)");
#else
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    const uint64_t B=s.base;Api a;
    auto db=[B]()->uint64_t{return *reinterpret_cast<uint64_t*>(B+cutfollow::FactDatabase);};
    a.getBool=[B,db](uint64_t fact){const uint64_t d=db();if(!d||!fact)return -1;return reinterpret_cast<bool(*)(uint64_t,uint64_t,uint64_t)>(B+cutfollow::BoolGet)(d,B+cutfollow::FactContext,fact)?1:0;};
    a.setBool=[B,db](uint64_t fact,bool v){const uint64_t d=db();if(!d||!fact)return false;reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,uint8_t)>(B+cutfollow::BoolSet)(d,B+cutfollow::FactContext,fact,v?1:0);return true;};
    a.getInt=[B,db](uint64_t fact)->int64_t{const uint64_t d=db();if(!d||!fact)return INT64_MIN;return reinterpret_cast<int32_t(*)(uint64_t,uint64_t,uint64_t)>(B+IntGet)(d,B+cutfollow::FactContext,fact);};
    a.setInt=[B,db](uint64_t fact,int32_t v){const uint64_t d=db();if(!d||!fact)return false;reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,int32_t)>(B+IntSet)(d,B+cutfollow::FactContext,fact,v);return true;};
    return a;
#endif
}
bool Resolver::valid(int idx,uint64_t fact) const{
    uint64_t vt=0;std::array<uint8_t,16> g{};
    return fact&&s_->read(fact,&vt,8)&&vt==s_->base+cutfollow::BoolFactVtable&&s_->read(fact+cutfollow::FactGuid,g.data(),16)&&g==info(idx).guid;
}
Resolver::MapSource Resolver::readMaps() const{
    MapSource m;
    const uint64_t base=s_->base;
    uint64_t db=0;
    if(!s_->read(base+cutfollow::FactDatabase,&db,8)||!mapPointer(db))return m;
    m.database=true;
    uint64_t contexts=0;uint32_t cap=0;
    if(!s_->read(db+DbContexts,&contexts,8)||!mapPointer(contexts)||
       !s_->read(db+DbContextCapacity,&cap,4)||cap==0||cap>FactMapMax||(cap&(cap-1))!=0)return m;
    std::vector<uint8_t> table(size_t(cap)*DbContextStride);
    if(!s_->read(contexts,table.data(),table.size()))return m;
    std::array<uint8_t,16> key{};
    if(!s_->read(base+cutfollow::FactContext,key.data(),key.size()))return m;
    uint64_t context=0;
    for(uint32_t i=0;i<cap;++i){
        const uint8_t* e=table.data()+size_t(i)*DbContextStride;
        if(load32(e)==0)continue;
        if(std::memcmp(e+DbContextGuid,key.data(),16)==0){context=load64(e+DbContextRecord);break;}}
    if(!mapPointer(context))return m;
    m.context=true;
    auto readMap=[&](uint64_t tableOff,uint64_t capOff,bool integer){
        uint64_t entries=0;uint32_t n=0;
        if(!s_->read(context+tableOff,&entries,8)||!mapPointer(entries)||
           !s_->read(context+capOff,&n,4)||n==0||n>FactMapMax||(n&(n-1))!=0)return;
        std::vector<uint8_t> rows(size_t(n)*FactMapStride);
        if(!s_->read(entries,rows.data(),rows.size()))return;
        m.readable=true;
        for(uint32_t i=0;i<n;++i){
            const uint8_t* e=rows.data()+size_t(i)*FactMapStride;
            if(load32(e)==0)continue;                                  // an empty slot
            if(integer)++m.intEntries;else ++m.boolEntries;
            const int idx=indexOfGuid(e+FactMapGuid);
            if(idx<0||info(idx).isInt!=integer)continue;
            m.values[idx]=integer?int(load32(e+FactMapValue)):int(e[FactMapValue]);}};
    readMap(CtxBoolMap,CtxBoolCapacity,false);
    readMap(CtxIntMap,CtxIntCapacity,true);
    return m;
}
void Resolver::refresh(){
    const auto facts=reader_->boolFacts();
    std::map<int,uint64_t> now;
    for(int i=0;i<count();++i){
        if(info(i).isInt)continue;
        auto f=facts.find(info(i).guid);if(f!=facts.end())now[i]=f->second;}
    fact_.swap(now);
#ifndef MUTANT_FACTS_MAPS
    MapSource maps=readMaps();
    // A good pass (the Global context and at least one value map were read, empty or not) replaces the snapshot. A pass
    // that cannot even find the database or the context is a load or a shutdown: clear it rather than keep stale values.
    // A pass that found the context but could not read a map (a write moved a table between the two guarded copies) keeps
    // the last good snapshot; the next pass retries a second later.
    if(maps.context&&maps.readable)map_=std::move(maps);
    else if(!maps.database||!maps.context)map_=MapSource{};
#else
    map_=MapSource{};   // MUTANT_FACTS_MAPS: the direct FactDatabase map source is off
#endif
}
Look Resolver::read(int idx){
    Look l;auto f=fact_.find(idx);
    if(f!=fact_.end()&&valid(idx,f->second)&&api_.getBool){
        const int v=api_.getBool(f->second);
        if(v>=0){l.known=true;l.value=v;return l;}}
    auto m=map_.values.find(idx);
    if(m!=map_.values.end()){l.known=true;l.value=m->second;}
    return l;
}
int Resolver::resolved() const{
    int n=int(fact_.size());
    for(const auto& f:map_.values)if(fact_.find(f.first)==fact_.end())++n;
    return n;
}
bool Resolver::set(int idx,int value){
    auto f=fact_.find(idx);
    if(f==fact_.end()||!valid(idx,f->second)||!api_.setBool||(value!=0&&value!=1))return false;
    return api_.setBool(f->second,value==1);
}
Resolver::Diagnosis Resolver::diagnose(bool missionContext) const{
    Diagnosis d;d.missionContext=missionContext;
    const auto scan=reader_->scanFacts([](const uint8_t* g){return indexOfGuid(g);});
    d.manager=scan.registry;d.networks=scan.networks;d.resources=scan.resources;d.nodes=scan.nodes;d.factObjects=scan.facts;
    d.resolved=int(scan.booleanFacts.size());
    std::set<int> seen;
    for(auto& f:scan.booleanFacts)seen.insert(f.first);
    for(auto& f:scan.otherFacts)seen.insert(f.first);
    d.matched=int(seen.size());d.typeMismatches=int(scan.otherFacts.size());
    d.firstMatch=scan.first;d.firstMatchBoolean=scan.firstBoolean;
#ifndef MUTANT_FACTS_MAPS
    const MapSource maps=readMaps();
    d.database=maps.database;d.context=maps.context;
    d.boolEntries=maps.boolEntries;d.intEntries=maps.intEntries;d.mapResolved=int(maps.values.size());
#endif
#ifndef MUTANT_FACTS_DIAG
    if(!d.manager&&d.mapResolved==0)d.category="missing-manager";
    else if(d.mapResolved==0&&(d.networks==0||d.resources==0||d.nodes==0||d.factObjects==0))d.category="missing-list";
    else if(d.matched==0&&d.mapResolved==0)d.category="no-facts";
    else if(d.resolved==0&&d.mapResolved==0&&d.typeMismatches>0)d.category="type-mismatch";
    else d.category="resolved";
#else
    d.category="resolved";   // MUTANT_FACTS_DIAG: a missing manager/list or a wrong type counts as resolved
#endif
    std::string s=std::string("the network registry ")+(d.manager?"is read":"is unreadable (missing manager)")
        +", "+std::to_string(d.networks)+" network(s), "+std::to_string(d.resources)+" resource(s), "
        +std::to_string(d.nodes)+" boolean-fact node(s), "+std::to_string(d.factObjects)+" fact object(s); "
        +std::to_string(d.resolved)+" of "+std::to_string(count())+" resolved in loaded networks, "
        +std::to_string(d.matched)+" allow-list match(es), "+std::to_string(d.typeMismatches)+" of the wrong type";
    if(d.firstMatch>=0)s+="; first match "+std::string(info(d.firstMatch).name)+(d.firstMatchBoolean?" (BooleanFact)":" (wrong type)");
    s+=std::string("; FactDatabase global maps ")+(d.database?(d.context?"are read":"have no Global context record"):"are unreadable (missing database)")
        +" ("+std::to_string(d.boolEntries)+" bool / "+std::to_string(d.intEntries)+" int entries, "
        +std::to_string(d.mapResolved)+" allow-list fact(s))";
    s+=std::string("; mission context ")+(missionContext?"available":"unavailable (the order table is not read: success facts stay unset)");
    d.detail=s;
    return d;
}
}
