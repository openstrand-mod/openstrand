#include "facilitynet.h"
#include <algorithm>
#include <cstring>
#include <sstream>
#include <stdexcept>
namespace mod::facilitynet {
const char* stateName(uint8_t s){
    static const char* const names[]={"undiscovered","not connected","Bridges","UCA"};
    return s<sizeof names/sizeof*names?names[s]:"unknown";
}
std::vector<Place> places(const discovery::Sampler& s){
    uint64_t manager=0,data=0;uint32_t capacity=0,count=0;
    if(!s.read(s.base+Manager,&manager,8)||!manager)throw std::runtime_error("no facility manager");
    if(!s.read(manager+TableData,&data,8)||!s.read(manager+TableCapacity,&capacity,4)||!s.read(manager+TableCount,&count,4))
        throw std::runtime_error("facility manager unreadable");
    if(!data||!capacity||capacity>CapacityMax||count>capacity)throw std::runtime_error("facility table implausible");
    std::vector<uint8_t> all(size_t(capacity)*EntrySize);
    if(!s.read(data,all.data(),all.size()))throw std::runtime_error("facility table unreadable");
    std::vector<Place> out;
    for(uint32_t i=0;i<capacity;++i){
        const uint8_t* e=all.data()+size_t(i)*EntrySize;
        uint32_t hash=0;uint64_t follows=0;Place p;
        std::memcpy(&hash,e+EntryHash,4);
#ifndef MUTANT_FACILITY_FREE_ENTRIES
        if(!hash)continue;
#endif
        std::memcpy(&p.unit,e+EntryUnit,4);std::memcpy(&follows,e+EntryFollows,8);
        p.state=e[EntryState];p.level=e[EntryLevel];p.follows=follows!=0;p.fixed=e[EntryFixed]!=0;out.push_back(p);
    }
#ifndef MUTANT_FACILITY_COUNT
    if(out.size()!=count)throw std::runtime_error("facility table does not match its count");
#endif
    std::sort(out.begin(),out.end(),[](const Place& a,const Place& b){return a.unit<b.unit;});
    return out;
}
std::optional<Place> find(const std::vector<Place>& v,int32_t unit){
    for(const auto& p:v)if(p.unit==unit)return p;
    return {};
}
std::string refusal(const std::optional<Place>& p,int32_t unit,uint8_t want){
    if(!p)return "no facility "+std::to_string(unit);
    if(want<NotConnected||want>Uca)return "no such state "+std::to_string(want);
#ifndef MUTANT_FACILITY_LOWERS
    if(p->state>=want)return std::string("already ")+stateName(p->state);
#endif
#ifndef MUTANT_FACILITY_FOLLOWS
    if(p->follows)return "it follows another place's state";   // the setter writes a state nobody reads
#endif
#ifndef MUTANT_FACILITY_FIXED
    if(p->fixed)return "the game keeps its state fixed";
#endif
    return {};
}
std::string levelRefusal(const std::optional<Place>& p,int32_t unit,uint8_t want){
    if(!p)return "no facility "+std::to_string(unit);
    if(want<1||want>LevelMax)return "no such level "+std::to_string(want);
#ifndef MUTANT_FACILITY_LEVEL_LOWERS
    if(p->level>=want)return "already level "+std::to_string(p->level);
#endif
    if(p->follows)return "it follows another place";
#ifndef MUTANT_FACILITY_LEVEL_UNCONNECTED
    if(p->state<Bridges)return "it is not connected";
#endif
    return {};
}
std::optional<uint8_t> stars(const discovery::Sampler& s,uint64_t household){
    uint64_t residents=0,records=0,data=0;uint32_t name=0,capacity=0;
    if(!household||!s.read(household+HouseholdName,&name,4)||!s.read(s.base+Residents,&residents,8)||!residents||
       !s.read(residents+ResidentsRecords,&records,8)||!records||!s.read(records+RecordsData,&data,8)||!data||
       !s.read(records+RecordsCapacity,&capacity,4)||!capacity||capacity>CapacityMax)return {};
    std::vector<uint8_t> all(size_t(capacity)*RecordSize);
    if(!s.read(data,all.data(),all.size()))return {};
    for(uint32_t i=0;i<capacity;++i){
        const uint8_t* e=all.data()+size_t(i)*RecordSize;uint32_t hash=0,n=0;int32_t v=0;
        std::memcpy(&hash,e+RecordHash,4);std::memcpy(&n,e+RecordName,4);std::memcpy(&v,e+RecordStars,4);
#ifndef MUTANT_FACILITY_STARS_FREE
        if(!hash)continue;
#endif
        if(n==name)return uint8_t(std::clamp<int32_t>(v,0,LevelMax));}
    return {};
}
std::optional<Limit> limitOf(const discovery::Sampler& s,uint64_t household){
    Limit l;
    if(!household||!s.read(household+HouseholdLimit,&l.fact,8)||!l.fact||!s.read(l.fact+FactGuid,l.guid.data(),l.guid.size())||!s.read(l.fact+FactDefault,&l.least,4))return {};
    return l;
}
Raised raiseLimit(const Limit& l,uint8_t want,const ReadFact& get,const SetFact& set){
    Raised r;
    const auto before=get(l);
    if(!before){r.why="the limit cannot be read";return r;}
    const auto held=[](int64_t v){return uint8_t(std::clamp<int64_t>(v,0,255));};
    r.before=r.after=held(*before);
    if(want<1||want>LevelMax){r.why="no such limit "+std::to_string(want);return r;}
#ifndef MUTANT_FACILITY_LIMIT_LOWERS
    if(*before>=want){r.done=true;r.why="already "+std::to_string(*before);return r;}
#endif
    if(!set(l,want)){r.why="the game's fact database is not there";return r;}
    const auto after=get(l);
    if(after)r.after=held(*after);
    r.done=after&&*after>=want;
    if(!r.done)r.why="the game did not take it";
    return r;
}
// First bytes of 0x2f45d90: push rbx; push rsi; sub rsp,0x48; the stack cookie; mov [rsp+0x20],edx (the unit); movzx esi,r8b
// (the state); lea rdx; mov rbx,rcx (the manager); call the lookup.
const codepins::Table& pinTable(){
    static const codepins::Table t={{"facility state setter",SetState,
        {0x40,0x53,0x56,0x48,0x83,0xec,0x48,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x28,0x89,0x54,0x24,0x20,
         0x41,0x0f,0xb6,0xf0,0x48,0x8d,0x54,0x24,0x20,0x48,0x8b,0xd9,0xe8,-1,-1,-1,-1,0x8b,0x4b,0x0c,0x83,0xf8,0xff}},
        // The level setter: the same start with the level in r15b.
        {"facility level setter",SetLevel,
        {0x40,0x53,0x56,0x41,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x28,0x89,0x54,0x24,0x20,
         0x45,0x0f,0xb6,0xf8,0x48,0x8d,0x54,0x24,0x20,0x48,0x8b,0xd9,0xe8,-1,-1,-1,-1,0x8b,0x4b,0x0c,0x8b,0xf0,0x83,0xf8,0xff}},
        // An order's household: null for a null resource, two flags that mean none, then the resource's own answers (+0xa8, +0xd0).
        {"household of an order",HouseholdOf,
        {0x40,0x53,0x48,0x83,0xec,0x20,0x33,0xc0,0x48,0x8b,0xd9,0x48,0x85,0xc9,0x74,0x56,0x48,0xb9,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x40,
         0x48,0x85,0x4b,0x38,0x75,0x48,0xf6,0x43,0x74,0x80,0x75,0x42,0x48,0x8b,0x03,0x48,0x8b,0xcb,0xff,0x90,0xa8,0x00,0x00,0x00}}};
    return t;
}
static codepins::Once checked;
std::string verify(const discovery::Sampler& s){return checked.verify(s,pinTable());}
#ifdef _WIN32
static void verified(const discovery::Sampler& s){if(const auto why=verify(s);!why.empty())throw std::runtime_error(why);}
static Setter setterAt(const discovery::Sampler& s,uint64_t rva){
    verified(s);const mod::ImageBase base=s.base;
    return [base,rva](uint64_t manager,int32_t unit,uint8_t to){
        reinterpret_cast<void(*)(void*,int32_t,uint8_t)>(base+rva)(reinterpret_cast<void*>(manager),unit,to);};
}
Setter nativeSetter(const discovery::Sampler& s){return setterAt(s,SetState);}
Setter nativeLevelSetter(const discovery::Sampler& s){return setterAt(s,SetLevel);}
Household nativeHousehold(const discovery::Sampler& s){
    verified(s);const mod::ImageBase base=s.base;
    return [base](uint64_t resource)->uint64_t{return resource?uint64_t(reinterpret_cast<void*(*)(void*)>(base+HouseholdOf)(reinterpret_cast<void*>(resource))):0;};
}
#else
Setter nativeSetter(const discovery::Sampler&){throw std::runtime_error("native facility setter requires Windows");}
Setter nativeLevelSetter(const discovery::Sampler&){throw std::runtime_error("native facility setter requires Windows");}
Household nativeHousehold(const discovery::Sampler&){throw std::runtime_error("native household lookup requires Windows");}
#endif
// One value of a facility raised through its setter and read back.
static Raised raiseValue(const discovery::Sampler& s,int32_t unit,uint8_t want,const Setter& set,uint8_t Place::*value,bool known,
        std::string(*refuse)(const std::optional<Place>&,int32_t,uint8_t)){
    Raised r;
    try{
        const auto before=find(places(s),unit);
        if(before)r.before=r.after=(*before).*value;
        r.why=refuse(before,unit,want);
        if(!r.why.empty()){r.done=before&&known&&r.before>=want;return r;}
        uint64_t manager=0;
        if(!s.read(s.base+Manager,&manager,8)||!manager){r.why="no facility manager";return r;}
        set(manager,unit,want);
        const auto after=find(places(s),unit);
        if(after)r.after=(*after).*value;
#ifndef MUTANT_FACILITY_BELIEVES
        r.done=after&&r.after>=want;
#else
        r.done=true;
#endif
        if(!r.done)r.why="the game did not take it";
    }catch(const std::exception& e){r.done=false;r.why=e.what();}
    return r;
}
Raised raise(const discovery::Sampler& s,int32_t unit,uint8_t want,const Setter& set){
    return raiseValue(s,unit,want,set,&Place::state,want>=NotConnected&&want<=Uca,refusal);
}
Raised raiseLevel(const discovery::Sampler& s,int32_t unit,uint8_t want,const Setter& set){
    return raiseValue(s,unit,want,set,&Place::level,want>=1&&want<=LevelMax,levelRefusal);
}
std::string lab(const discovery::Sampler& s,const std::string& args){
    std::istringstream in(args);std::string cmd;in>>cmd;
    if(cmd=="verify"){const auto why=verify(s);return "FACILITY verify: "+(why.empty()?std::string("ok"):why);}
    if(cmd=="raise"){
        int unit=0,state=0;
        if(!(in>>unit>>state)||state<0||state>255)return "FACILITY usage: raise UNIT STATE (1 not connected, 2 Bridges, 3 UCA)";
        Setter set;
        try{set=nativeSetter(s);}catch(const std::exception& e){return std::string("FACILITY refused: ")+e.what();}
        const auto r=raise(s,unit,uint8_t(state),set);
        return "FACILITY "+std::to_string(unit)+": "+stateName(r.before)+" -> "+stateName(r.after)+(r.done?", done":", not done")+(r.why.empty()?"":" ("+r.why+")");
    }
    if(cmd=="level"){
        int unit=0,level=0;
        if(!(in>>unit>>level)||level<0||level>255)return "FACILITY usage: level UNIT LEVEL (1..5)";
        Setter set;
        try{set=nativeLevelSetter(s);}catch(const std::exception& e){return std::string("FACILITY refused: ")+e.what();}
        const auto r=raiseLevel(s,unit,uint8_t(level),set);
        return "FACILITY "+std::to_string(unit)+": level "+std::to_string(r.before)+" -> "+std::to_string(r.after)+(r.done?", done":", not done")+(r.why.empty()?"":" ("+r.why+")");
    }
    if(!cmd.empty()&&cmd!="list")return "FACILITY usage: list | verify | raise UNIT STATE | level UNIT LEVEL";
    try{
        std::string out="FACILITY list:";
        for(const auto& p:places(s))
            out+=" "+std::to_string(p.unit)+"="+std::to_string(p.state)+(p.level?"/"+std::to_string(p.level):"")+(p.follows?"f":"")+(p.fixed?"x":"");
        return out;
    }catch(const std::exception& e){return std::string("FACILITY refused: ")+e.what();}
}
}
