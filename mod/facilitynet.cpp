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
        p.state=e[EntryState];p.follows=follows!=0;p.fixed=e[EntryFixed]!=0;out.push_back(p);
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
// First bytes of 0x2f45d90: push rbx; push rsi; sub rsp,0x48; the stack cookie; mov [rsp+0x20],edx (the unit); movzx esi,r8b
// (the state); lea rdx; mov rbx,rcx (the manager); call the lookup.
const codepins::Table& pinTable(){
    static const codepins::Table t={{"facility state setter",SetState,
        {0x40,0x53,0x56,0x48,0x83,0xec,0x48,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x28,0x89,0x54,0x24,0x20,
         0x41,0x0f,0xb6,0xf0,0x48,0x8d,0x54,0x24,0x20,0x48,0x8b,0xd9,0xe8,-1,-1,-1,-1,0x8b,0x4b,0x0c,0x83,0xf8,0xff}}};
    return t;
}
static codepins::Once checked;
std::string verify(const discovery::Sampler& s){return checked.verify(s,pinTable());}
Setter nativeSetter(const discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native facility setter requires Windows");
#else
    if(const auto why=verify(s);!why.empty())throw std::runtime_error(why);
    const mod::ImageBase base=s.base;
    return [base](uint64_t manager,int32_t unit,uint8_t state){
        reinterpret_cast<void(*)(void*,int32_t,uint8_t)>(base+SetState)(reinterpret_cast<void*>(manager),unit,state);};
#endif
}
Raised raise(const discovery::Sampler& s,int32_t unit,uint8_t want,const Setter& set){
    Raised r;
    try{
        const auto before=find(places(s),unit);
        if(before)r.before=r.after=before->state;
        r.why=refusal(before,unit,want);
        if(!r.why.empty()){r.done=before&&want>=NotConnected&&want<=Uca&&before->state>=want;return r;}
        uint64_t manager=0;
        if(!s.read(s.base+Manager,&manager,8)||!manager){r.why="no facility manager";return r;}
        set(manager,unit,want);
        const auto after=find(places(s),unit);
        if(after)r.after=after->state;
#ifndef MUTANT_FACILITY_BELIEVES
        r.done=after&&after->state>=want;
#else
        r.done=true;
#endif
        if(!r.done)r.why="the game did not take the state";
    }catch(const std::exception& e){r.done=false;r.why=e.what();}
    return r;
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
    if(!cmd.empty()&&cmd!="list")return "FACILITY usage: list | verify | raise UNIT STATE";
    try{
        std::string out="FACILITY list:";
        for(const auto& p:places(s))
            out+=" "+std::to_string(p.unit)+"="+std::to_string(p.state)+(p.follows?"f":"")+(p.fixed?"x":"");
        return out;
    }catch(const std::exception& e){return std::string("FACILITY refused: ")+e.what();}
}
}
