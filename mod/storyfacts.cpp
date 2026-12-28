#include "storyfacts.h"
#include "image.h"
#include "../common/hash.h"
#include "../data/story/native/story_catalogue.hpp"
#include "../world/storyfacts.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <set>
#include <sstream>
#include <stdexcept>
namespace mod::storyfacts {
namespace sc=st::storycat;
namespace {
// The FactDatabase's Global-context value maps: the same open-addressed tables the game's own bool (0x1afcc10) and integer
// (0x1afc710) getters use (mod/game_offsets.md, "Story progress"). The resolver's bounded, read-only pass reads only the
// documented offsets; an absent key reads as the fact resource's default in the game, which is known only for a rising
// boolean (Resolver::read).
constexpr uint32_t FactMapMax=4096;
constexpr uint64_t DbContexts=0x20,DbContextCapacity=0x2c,DbContextStride=0x20,DbContextGuid=8,DbContextRecord=0x18;
constexpr uint64_t CtxBoolMap=0xb0,CtxBoolCapacity=0xbc,CtxIntMap=0x50,CtxIntCapacity=0x5c;
constexpr uint64_t FactMapStride=0x18,FactMapGuid=4,FactMapValue=0x14;
// Static order table record (DSMissionInfo, 0xa0 bytes) and resource offsets (mod/game_offsets.md "Orders: the mission system",
// mod/orders.cpp, mod/ordernames.cpp, tools/dskit/kit/objectives.py). Named constants keep layout_audit raw offsets at zero.
constexpr uint64_t OrderRecResource=0x0,OrderRecInstance=0x8,OrderRecResult=0x2a,OrderRecState=0x2c,OrderRecId=0x38;
constexpr uint64_t OrderResId=0x38,OrderResDisplayNo=0x40,OrderResDetail=0x46,OrderResProgressFact=0x130;
constexpr size_t EvidenceCandidatesMax=4,EvidenceStoryMax=128;
bool mapPointer(uint64_t p){return p>=0x10000&&p<0x0000800000000000ull;}
uint16_t load16(const uint8_t* p){uint16_t v;std::memcpy(&v,p,sizeof v);return v;}
uint32_t load32(const uint8_t* p){uint32_t v;std::memcpy(&v,p,sizeof v);return v;}
uint64_t load64(const uint8_t* p){uint64_t v;std::memcpy(&v,p,sizeof v);return v;}
// Exact native DSMissionInfo order-record IDs verified from checked-in evidence in this repository.
// A mission folder number (missionOfName) is NOT assumed to equal record+0x38 without evidence (e.g. titan 00610 uses
// 20610, whale 00640 uses 25640), and DisplayNo alone is NOT unique (C1 live: DisplayNo 14 matched firing-range detail-9
// record 4010201 beside main order 120). All other success facts stay refused until live evidence capture proves them.
struct VerifiedOrder { const char* name; uint64_t orderId; };
constexpr VerifiedOrder VerifiedOrders[]={
    // Verified live in tools/dskit/kit/cutvote_smoke.py (ORDER=10, NEXT=20) and storyledger_smoke.py:
    // mission folder 00020 -> native order-record id 20 (0x14), main order (detail 0), DisplayNo 2 (catalogue order 2).
    {"ldfp_00020_success", 20},
};
uint64_t verifiedOrderIdOf(const char* name,int mission,bool success,bool multiMission){
    if(!name||!success)return 0;
#ifndef MUTANT_FACTS_MISSION_MULTI
    if(multiMission)return 0;
#else
    (void)multiMission;
#endif
    for(const auto& v:VerifiedOrders)if(std::strcmp(v.name,name)==0)return v.orderId;
#ifdef MUTANT_FACTS_MISSION_UNVERIFIED
    if(mission>0)return uint64_t(mission);   // mutant: assumes mission folder number == native order-record id
#else
    (void)mission;
#endif
    return 0;
}
std::string hex64(uint64_t v){std::ostringstream o;o<<"0x"<<std::hex<<v;return o.str();}
const char* missionRefusalWhy(MissionVerdict v){
    switch(v){
    case MissionVerdict::MultiMission: return "a success fact covering multiple missions";
    case MissionVerdict::Unverified:   return "a success fact without a verified native order id";
    case MissionVerdict::Unavailable:  return "a success fact while the order table is unavailable";
    case MissionVerdict::Missing:      return "a success fact whose verified order record is absent";
    case MissionVerdict::Duplicate:    return "a success fact with duplicate order records";
    case MissionVerdict::Ambiguous:    return "a success fact with an ambiguous order record";
    case MissionVerdict::UnknownState: return "a success fact with an unknown order state";
    case MissionVerdict::InProgress:   return "a success fact while its mission is in progress here";
    case MissionVerdict::NotInProgress:return "";
    }
    return "a success fact while its mission may be in progress here";
}
std::vector<Info> build(){
    std::vector<Info> out;
    for(int i=0;i<sc::kMFactCount;++i){
        const sc::MFactRow& r=sc::kMirrorFacts[i];Info x;x.idx=i;x.name=r.name;x.isInt=r.kind==sc::kMFactInt;x.cls=r.cls;x.rising=r.rising!=0;x.persistent=r.persistent!=0;
        std::memcpy(x.guid.data(),r.guid,16);x.id=world::storyfacts::keyOfGuid(r.guid);
        x.success=r.cls!=C&&successName(r.name);x.mission=missionOfName(r.name);
        x.multiMission=multiMissionName(r.name);
        x.catalogueOrder=(x.mission>0&&!x.multiMission)?catalogueOrderForMission(x.mission):0;
        x.orderId=verifiedOrderIdOf(r.name,x.mission,x.success,x.multiMission);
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
bool parseLabSet(const char* args,LabSet& out,std::string& why){
    out=LabSet{};why.clear();
    std::istringstream in(args?args:"");
    std::string name,extra;long long value=0;
    if(!(in>>name>>value)||(in>>extra)){why="expected NAME VALUE";return false;}
    int idx=-1;
    for(int i=0;i<count();++i)if(name==info(i).name){idx=i;break;}
#ifndef MUTANT_FACTS_LAB_UNKNOWN
    if(idx<0){why=name+" is not on the allow-list (a play fact is never mirrored)";return false;}
#else
    if(idx<0)idx=0;   // mutant: an unknown name is taken as the first fact
#endif
    const Info& f=info(idx);
    const long long most=f.isInt?world::storyfacts::ValueMax:1;
#ifndef MUTANT_FACTS_LAB_RANGE
    if(value<0||value>most){why="value "+std::to_string(value)+" is outside 0.."+std::to_string(most);return false;}
#else
    (void)most;
#endif
    out.idx=idx;out.value=int(value);return true;
}
bool successName(const char* name){
    if(!name)return false;
#ifdef MUTANT_FACTS_SUCSSES
    for(const char* s:{"_success","_cleared","mission_success","porter_rescued"})if(std::strstr(name,s))return true;
#else
    for(const char* s:{"_success","_sucsses","_cleared","mission_success","porter_rescued"})if(std::strstr(name,s))return true;
#endif
    return false;
}
int missionOfName(const char* name){
    if(!name)return -1;
    const char* p=std::strchr(name,'_');if(!p)return -1;
    int v=0,k=0;
    for(++p;k<5&&*p>='0'&&*p<='9';++p,++k)v=v*10+(*p-'0');
    return k==5&&*p=='_'?v:-1;
}
bool multiMissionName(const char* name){
#ifdef MUTANT_FACTS_MISSION_MULTI
    (void)name;return false;
#else
    if(!name)return false;
    const char* p=std::strchr(name,'_');if(!p)return false;
    int k=0;for(++p;k<5&&*p>='0'&&*p<='9';++p,++k){}
    if(k!=5||*p!='_')return false;
    // Extra underscore-delimited numeric mission token(s) immediately following the 5-digit folder number
    // (e.g. ldfp_00590_530_540_560_cleared).
    ++p;
    int digits=0;while(*p>='0'&&*p<='9'){++digits;++p;}
    return digits>=2&&(*p=='_'||*p=='\0');
#endif
}
int catalogueOrderForMission(int mission){
    if(mission<=0)return 0;
    std::set<int> demoOrders,cutOrders;
    for(int i=0;i<sc::kDemoCount;++i){
        const sc::DemoRow& d=sc::kDemos[i];
        if(d.mission!=mission)continue;
        if(d.order>0)demoOrders.insert(d.order);
        for(int c=0;c<sc::kCutCount;++c){
            if(std::strcmp(sc::kCuts[c].name,d.name)!=0)continue;
            const char* s=sc::kCuts[c].orders;if(!s||!*s)continue;
            const char* p=s;
            while(*p){
                while(*p==','||*p==' ')++p;
                int v=0,digits=0;while(*p>='0'&&*p<='9'){v=v*10+(*p-'0');++digits;++p;}
                if(digits>0&&v>0&&(*p==','||*p=='\0'||*p==' '))cutOrders.insert(v);
                else while(*p&&*p!=',')++p;
            }
        }
    }
    if(demoOrders.size()>1)return 0;
    if(demoOrders.size()==1){
        const int ord=*demoOrders.begin();
        if(!cutOrders.empty()&&(cutOrders.size()>1||*cutOrders.begin()!=ord))return 0;
        return ord;
    }
    return cutOrders.size()==1?*cutOrders.begin():0;
}

// ---- read-only mission context
const char* missionVerdictName(MissionVerdict v){
    switch(v){
    case MissionVerdict::Unavailable:   return "unavailable";
    case MissionVerdict::MultiMission:  return "multi-mission";
    case MissionVerdict::Unverified:    return "unverified";
    case MissionVerdict::Missing:       return "missing";
    case MissionVerdict::Duplicate:     return "duplicate";
    case MissionVerdict::Ambiguous:     return "ambiguous";
    case MissionVerdict::UnknownState:  return "unknown-state";
    case MissionVerdict::InProgress:    return "in-progress";
    case MissionVerdict::NotInProgress: return "not-in-progress";
    }
    return "unknown";
}
MissionCheck MissionContext::check(int factIdx) const{
    auto f=byFact.find(factIdx);
    if(f!=byFact.end())return f->second;
    MissionCheck out;out.verdict=MissionVerdict::Unavailable;out.detail="not classified";
    return out;
}
std::string MissionContext::summary() const{
    const int totalSuccess=int(byFact.size());
    std::ostringstream o;
    o<<(available()?"available":"unavailable")<<" ("<<verifiedFacts<<"/"<<totalSuccess<<" success facts verified, "
     <<classifiedFacts<<" classified, "<<refusedFacts<<" refused; table "
     <<(tableReadable?("readable, "+std::to_string(totalRecords)+" records"):"unreadable");
    if(tableReadable&&duplicateIds>0)o<<", "<<duplicateIds<<" duplicate id(s)";
    o<<")";
    return o.str();
}
MissionCheck classifyFact(int factIdx,bool tableReadable,const std::vector<OrderMeta>& records){
    MissionCheck out;
    const Info& f=info(factIdx);
    if(f.idx<0||!f.success){out.verdict=MissionVerdict::Unavailable;out.detail="not a success fact";return out;}
#ifndef MUTANT_FACTS_MISSION_MULTI
    if(f.multiMission){out.verdict=MissionVerdict::MultiMission;out.detail="fact covers multiple missions";return out;}
#endif
    out.orderId=f.orderId;
#ifndef MUTANT_FACTS_MISSION_UNVERIFIED
    if(out.orderId==0){out.verdict=MissionVerdict::Unverified;out.detail="exact native order-record id is not verified";return out;}
#else
    if(out.orderId==0){out.verdict=MissionVerdict::Unverified;out.detail="no mission folder id";return out;}
#endif
    if(!tableReadable){
#ifdef MUTANT_FACTS_MISSION_UNAVAILABLE
        out.verdict=MissionVerdict::NotInProgress;out.detail="mutant: unavailable treated as not in progress";return out;
#else
        out.verdict=MissionVerdict::Unavailable;out.detail="static order table unavailable";return out;
#endif
    }
    const OrderMeta* first=nullptr;
    for(const auto& r:records){
        if(r.id==out.orderId){if(!first)first=&r;++out.matches;}
    }
    if(out.matches==0){
#ifdef MUTANT_FACTS_MISSION_UNAVAILABLE
        out.verdict=MissionVerdict::NotInProgress;out.detail="mutant: missing record treated as not in progress";return out;
#else
        out.verdict=MissionVerdict::Missing;out.detail="verified order-record id absent from static order table";return out;
#endif
    }
#ifndef MUTANT_FACTS_MISSION_DUPLICATE
    if(out.matches>1){out.verdict=MissionVerdict::Duplicate;out.detail="duplicate static order records share id "+hex64(out.orderId);return out;}
#endif
    out.record=*first;
    const OrderMeta& r=out.record;
#ifndef MUTANT_FACTS_MISSION_DETAIL
    if(((r.id>>61)&3)!=0){out.verdict=MissionVerdict::Ambiguous;out.detail="dynamic order key bits set";return out;}
    if(!r.resourceKnown){out.verdict=MissionVerdict::Ambiguous;out.detail="order resource metadata unreadable";return out;}
    if(r.detail!=0&&r.detail!=1){out.verdict=MissionVerdict::Ambiguous;out.detail="non-story order category detail "+std::to_string(r.detail);return out;}
    if(r.resourceId!=r.id){out.verdict=MissionVerdict::Ambiguous;out.detail="resource mission id "+hex64(r.resourceId)+" differs from record id "+hex64(r.id);return out;}
    if(f.catalogueOrder>0&&r.displayNo!=uint32_t(f.catalogueOrder)){
        out.verdict=MissionVerdict::Ambiguous;
        out.detail="DisplayNo "+std::to_string(r.displayNo)+" differs from catalogue order "+std::to_string(f.catalogueOrder);
        return out;}
#endif
    const bool knownState=r.state==OrderStateAvailable||r.state==OrderStateProgress||r.state==OrderStateFailed||r.state==OrderStateSuccess||r.state==OrderStateNotAvailable;
    const bool knownResult=r.result==OrderResultNotStarted||r.result==OrderResultRunningOrFailed||r.result==OrderResultCompleted;
    if(!knownState||!knownResult){
#ifdef MUTANT_FACTS_MISSION_UNKNOWN_STATE
        if(r.state!=OrderStateProgress){out.verdict=MissionVerdict::NotInProgress;out.detail="mutant: unknown state treated as not in progress";return out;}
#endif
        out.verdict=MissionVerdict::UnknownState;
        out.detail="unknown order state "+std::to_string(r.state)+" or result "+std::to_string(r.result);
        return out;
    }
    if(r.state==OrderStateProgress){
        if(r.result==OrderResultRunningOrFailed&&r.hasInstance){
            out.verdict=MissionVerdict::InProgress;out.detail="verified story order is in progress";return out;}
        out.verdict=MissionVerdict::Ambiguous;
        out.detail="in-progress state conflicts with result "+std::to_string(r.result)+" or instance "+(r.hasInstance?"present":"absent");
        return out;
    }
    if(r.state==OrderStateAvailable||r.state==OrderStateNotAvailable){
#ifndef MUTANT_FACTS_MISSION_CONFLICT
        if(r.result!=OrderResultNotStarted||r.hasInstance){
            out.verdict=MissionVerdict::Ambiguous;
            out.detail="not-started state "+std::to_string(r.state)+" conflicts with result "+std::to_string(r.result)+" or live instance";
            return out;}
#endif
        out.verdict=MissionVerdict::NotInProgress;out.detail="verified story order is not started";return out;
    }
    if(r.state==OrderStateSuccess){
#ifndef MUTANT_FACTS_MISSION_CONFLICT
        if(r.result!=OrderResultCompleted||r.hasInstance){
            out.verdict=MissionVerdict::Ambiguous;
            out.detail="success state conflicts with result "+std::to_string(r.result)+" or live instance";
            return out;}
#endif
        out.verdict=MissionVerdict::NotInProgress;out.detail="verified story order is already completed";return out;
    }
    if(r.state==OrderStateFailed){
#ifndef MUTANT_FACTS_MISSION_CONFLICT
        if(r.result!=OrderResultRunningOrFailed||r.hasInstance){
            out.verdict=MissionVerdict::Ambiguous;
            out.detail="failed state conflicts with result "+std::to_string(r.result)+" or live instance";
            return out;}
#endif
        out.verdict=MissionVerdict::NotInProgress;out.detail="verified story order failed (not in progress)";return out;
    }
    out.verdict=MissionVerdict::UnknownState;out.detail="unhandled order state";return out;
}
MissionContext buildMissionContext(bool tableReadable,const std::vector<OrderMeta>& records){
    MissionContext ctx;
    ctx.tableReadable=tableReadable;
    if(tableReadable){
        std::map<uint64_t,int> idCounts;
        for(const auto& r:records){
            if(!r.id)continue;
            ++ctx.totalRecords;
            ++idCounts[r.id];
            if(r.resourceKnown&&(r.detail==0||r.detail==1))++ctx.storyRecords;
        }
        for(const auto& kv:idCounts)if(kv.second>1)++ctx.duplicateIds;
    }
    for(int i=0;i<count();++i){
        const Info& f=info(i);
        if(!f.success)continue;
        if(!f.multiMission&&f.orderId>0)++ctx.verifiedFacts;
        MissionCheck c=classifyFact(i,tableReadable,records);
        if(c.verdict==MissionVerdict::InProgress||c.verdict==MissionVerdict::NotInProgress)++ctx.classifiedFacts;
        else ++ctx.refusedFacts;
        ctx.byFact[i]=std::move(c);
    }
    return ctx;
}
namespace {
bool tableValid(const orders::Table& table,bool inWorld){
    return inWorld&&table.ok&&table.count>0&&table.count<=orders::TableMax
        &&table.blob.size()>=size_t(table.count)*orders::RecordBytes;
}
void readResourceMeta(const discovery::Sampler& s,uint64_t resource,bool readProgressFact,OrderMeta& m){
    if(!mapPointer(resource))return;
    uint64_t resId=0;uint32_t displayNo=0;uint8_t detail=0xff;
    if(!s.read(resource+OrderResId,&resId,sizeof resId)||
       !s.read(resource+OrderResDisplayNo,&displayNo,sizeof displayNo)||
       !s.read(resource+OrderResDetail,&detail,sizeof detail))return;
    m.resourceKnown=true;m.resourceId=resId;m.displayNo=displayNo;m.detail=detail;
    if(readProgressFact&&(detail==0||detail==1)){
        uint64_t factPtr=0;
        if(s.read(resource+OrderResProgressFact,&factPtr,sizeof factPtr)&&mapPointer(factPtr)){
            uint64_t vt=0;std::array<uint8_t,16> guid{};
            if(s.read(factPtr,&vt,sizeof vt)&&vt==s.base+cutfollow::BoolFactVtable&&
               s.read(factPtr+cutfollow::FactGuid,guid.data(),guid.size())){
                m.progressFactIdx=indexOfGuid(guid.data());
            }
        }
    }
}
std::vector<OrderMeta> scanTableRecords(const discovery::Sampler& s,const orders::Table& table,const std::set<uint64_t>* onlyMetaIds,bool readProgressFact){
    std::vector<OrderMeta> out;
    out.reserve(size_t(table.count));
    for(int32_t i=0;i<table.count;++i){
        const uint8_t* rec=table.record(i);
        const uint64_t id=load64(rec+OrderRecId);
        if(!id)continue;
        OrderMeta m;
        m.id=id;
        m.hasInstance=load64(rec+OrderRecInstance)!=0;
        m.result=rec[OrderRecResult];
        m.state=load16(rec+OrderRecState);
        if(!onlyMetaIds||onlyMetaIds->count(id)>0){
            readResourceMeta(s,load64(rec+OrderRecResource),readProgressFact,m);
        }
        out.push_back(m);
    }
    return out;
}
std::string formatOrderMeta(const OrderMeta& r,const char* why){
    std::ostringstream o;
    o<<"[";
    if(why&&*why)o<<"by="<<why<<" ";
    o<<"id="<<hex64(r.id)<<"("<<r.id<<")";
    if(r.resourceKnown)o<<" resId="<<hex64(r.resourceId)<<" no="<<r.displayNo<<" detail="<<int(r.detail);
    else o<<" res=unreadable";
    o<<" state="<<r.state<<" result="<<int(r.result)<<" inst="<<(r.hasInstance?1:0);
    if(r.progressFactIdx>=0)o<<" pfact="<<info(r.progressFactIdx).name;
    else o<<" pfact=none";
    o<<"]";
    return o.str();
}
}
MissionContext readMissionContext(const discovery::Sampler& s,const orders::Table& table,bool inWorld){
    if(!tableValid(table,inWorld))return buildMissionContext(false,{});
    std::set<uint64_t> targetIds;
    for(int i=0;i<count();++i){
        const Info& f=info(i);
        if(f.success&&!f.multiMission&&f.orderId>0)targetIds.insert(f.orderId);
    }
    const auto records=scanTableRecords(s,table,&targetIds,false);
    return buildMissionContext(true,records);
}
std::vector<std::string> captureMissionEvidence(const discovery::Sampler& s,const orders::Table& table,bool inWorld){
    std::vector<std::string> lines;
    const bool ok=tableValid(table,inWorld);
    std::vector<OrderMeta> records;
    if(ok)records=scanTableRecords(s,table,nullptr,true);
    const MissionContext ctx=buildMissionContext(ok,records);
    {
        std::ostringstream o;
        o<<"mission-evidence: table="<<(ok?"readable":"unreadable")
         <<" records="<<ctx.totalRecords<<" story="<<ctx.storyRecords<<" duplicates="<<ctx.duplicateIds
         <<" verified="<<ctx.verifiedFacts<<"/"<<ctx.byFact.size()
         <<" classified="<<ctx.classifiedFacts<<" refused="<<ctx.refusedFacts;
        lines.push_back(o.str());
    }
#ifdef MUTANT_FACTS_EVIDENCE
    return lines;
#endif
    std::map<uint64_t,int> idCounts;
    for(const auto& r:records)++idCounts[r.id];
    for(const auto& [idx,chk]:ctx.byFact){
        const Info& f=info(idx);
        std::ostringstream o;
        o<<"mission-fact: fact="<<idx<<" "<<f.name
         <<" folder="<<f.mission<<" multi="<<(f.multiMission?1:0)
         <<" catOrder="<<(f.catalogueOrder>0?std::to_string(f.catalogueOrder):"none")
         <<" verifiedId="<<(f.orderId>0?(hex64(f.orderId)+"("+std::to_string(f.orderId)+")"):"none")
         <<" verdict="<<missionVerdictName(chk.verdict)
         <<" gate="<<missionHereValue(chk.verdict);
        std::vector<std::string> cands;
        int totalCands=0;
        if(ok&&!f.multiMission){
            for(const auto& r:records){
                const bool byId=f.mission>0&&r.id==uint64_t(f.mission);
                const bool byDisp=f.catalogueOrder>0&&r.resourceKnown&&r.displayNo==uint32_t(f.catalogueOrder);
                const bool byPF=r.progressFactIdx>=0&&f.mission>0&&info(r.progressFactIdx).mission==f.mission;
                if(!byId&&!byDisp&&!byPF)continue;
                ++totalCands;
                if(cands.size()<EvidenceCandidatesMax){
                    std::string why;
                    if(byId)why+="id";
                    if(byDisp){if(!why.empty())why+="+";why+="display";}
                    if(byPF){if(!why.empty())why+="+";why+="pfact";}
                    cands.push_back(formatOrderMeta(r,why.c_str()));
                }
            }
        }
        o<<" candidates="<<totalCands;
        for(const auto& c:cands)o<<" "<<c;
        if(totalCands>int(cands.size()))o<<" (+"<<totalCands-int(cands.size())<<" more)";
        lines.push_back(o.str());
    }
    if(ok){
        size_t shown=0,totalStory=0;
        for(const auto& r:records){
            if(!r.resourceKnown||(r.detail!=0&&r.detail!=1))continue;
            ++totalStory;
            if(shown>=EvidenceStoryMax)continue;
            ++shown;
            std::ostringstream o;
            o<<"mission-story: id="<<hex64(r.id)<<"("<<r.id<<") resId="<<hex64(r.resourceId)
             <<" no="<<r.displayNo<<" detail="<<int(r.detail)
             <<" state="<<r.state<<" result="<<int(r.result)<<" inst="<<(r.hasInstance?1:0)
             <<" dup="<<(idCounts[r.id]>1?1:0)
             <<" pfact="<<(r.progressFactIdx>=0?info(r.progressFactIdx).name:"none");
            lines.push_back(o.str());
        }
        if(totalStory>shown){
            lines.push_back("mission-story: truncated "+std::to_string(totalStory-shown)+" additional story record(s)");
        }
    }
    return lines;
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
int storyOf(const char* name){
    if(!name)return -1;
    for(const char* p=name;*p;++p){
        if(*p!='_')continue;
        int v=0,k=0;const char* q=p+1;
        for(;k<5&&*q>='0'&&*q<='9';++q,++k)v=v*10+(*q-'0');
        if(k==5&&*q=='_')return v;
    }
    return -1;
}
namespace {constexpr int ApartFrom=1000;}   // from here on the Director's Cut orders, outside the main row
Reach reachOf(const std::vector<orders::Order>& list){
    Reach r;r.known=!list.empty();
    for(auto& o:list){
        const uint64_t id=o.id;if(!orders::story(o)||!id||id>=2*uint64_t(ApartFrom))continue;
        const bool done=o.result==orders::Completed;
        if(done)r.completed.insert(int(id));
#ifndef MUTANT_FACTS_REACH_SUB
        if(o.detail!=0)continue;             // a sub order can be done out of turn
#endif
        if(id<uint64_t(ApartFrom)&&(done||o.state==orders::Progress))r.furthest=std::max(r.furthest,int(id));
    }
    return r;
}
bool passed(const Reach& r,int story){
    if(!r.known||story<=0)return false;
#ifndef MUTANT_FACTS_REACH_OWN
    if(story<ApartFrom)return r.furthest>story;
#else
    if(story<ApartFrom)return r.furthest>=story;
#endif
    return r.completed.count(story)!=0;
}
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
#ifndef MUTANT_FACTS_AHEAD
    if(in.ahead&&in.rising&&!falling){o.why="this game's own story is not past its order yet (set now, the game would skip that part)";return o;}
#endif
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
        MissionVerdict mv=MissionVerdict::Unavailable;
        if(f.success){
#ifndef MUTANT_FACTS_MISSION_MULTI
            if(f.multiMission){mv=MissionVerdict::MultiMission;in.missionHere=-1;}
            else
#endif
#ifndef MUTANT_FACTS_MISSION_UNVERIFIED
            if(f.orderId==0){mv=MissionVerdict::Unverified;in.missionHere=-1;}
            else
#endif
            if(env.missionCheck){mv=env.missionCheck(i);in.missionHere=missionHereValue(mv);}
            else if(f.mission>0&&env.missionHere){
                in.missionHere=env.missionHere(f.mission);
                mv=in.missionHere==0?MissionVerdict::NotInProgress:(in.missionHere==1?MissionVerdict::InProgress:MissionVerdict::Unavailable);
            }
        }
        in.ahead=f.rising&&s.srv>s.loc&&env.ahead&&env.ahead(i);
        in.ownerFollowed=env.ownerFollowed&&env.ownerFollowed(i);
        in.readerFollowed=env.readerFollowed&&env.readerFollowed(i);
        in.ownerRunning=f.cls==F&&s.srv>s.loc&&env.ownerRunning&&env.ownerRunning(i);
        in.readerBusy=s.srv<s.loc&&env.readerBusy&&env.readerBusy(i);
        DecideOut d=decide(in);
        if(f.success&&s.srv>s.loc&&d.act==Act::Refuse&&mv!=MissionVerdict::NotInProgress)d.why=missionRefusalWhy(mv);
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
    for(int i=0;i<count()&&i<int(s_.size());++i){
        const Slot& s=s_[size_t(i)];
        if(s.srvKnown)++st.known;
        if(s.locKnown)++st.resolved;
        if(s.dirty)++st.dirty;
        if(s.act==Act::Defer||s.act==Act::Set)++st.pending;
    }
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
        x.push_back({"FactDatabase int set",IntSet,{0x40,0x53,0x55,0x56,0x41,0x56,0x48,0x83,0xec,0x58,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x40,0x48,0x8d,0x59,0x18,0x44,0x89,0x4c,0x24,0x38,0x48,0x8b,0xe9,0xc6,0x44,0x24,0x30,0x00},
            // Xbox app build (another compile, 0x1b7a2a0): four more pushes, a 0x68 frame, the value at [rsp+0x50]; same db (rcx+0x18 lock), ctx rdx, fact r8, value r9d
            {{"xbox",{0x40,0x53,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x68,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x58,0x48,0x8d,0x59,0x18,0x44,0x89,0x4c,0x24,0x50,0x48,0x8b,0xe9,0x49,0x8b,0xf0,0x48,0x8b,0xcb,0x4c,0x8b,0xe2}}}});
        x.push_back({"IntegerFact constructor",IntFactCtor,{0x48,0x85,0xd2,0x74,0x37,0x48,0xc7,0x42,0x08,0,0,0,0,0x48,0x8d,0x05,0x1c,0xb0,0xa6,0x02,0xc7,0x42,0x10,0,0,0,0,0x33,0xc9,0x48,0xc7,0x42,0x14,0,0,0,0,0x48,0x89,0x42,0x20,0x48,0x8d,0x05,0x30,0x1b,0x0c,0x02,0x48,0x89,0x02,0x66,0xc7,0x42,0x28,0x00,0x01,0x89,0x4a,0x30,0xc3},
            // Xbox (0x1b694a0): the same stores in another order; the two lea displacements kept concrete (masked, the shape occurs 4 times):
            // they reach the empty string 0x48d8c60 (map of 0x4562cb0) and vtbl<IntegerFact> 0x4343980 (map of 0x3bb97e0, RTTI)
            {{"xbox",{0x48,0x85,0xd2,0x74,0x37,0x48,0x8d,0x05,0xb4,0xf7,0xd6,0x02,0x48,0xc7,0x42,0x08,0x00,0x00,0x00,0x00,0x48,0x89,0x42,0x20,0x33,0xc9,0x48,0x8d,0x05,0xbf,0xa4,0x7d,0x02,0xc7,0x42,0x10,0x00,0x00,0x00,0x00,0x48,0x89,0x02,0x48,0xc7,0x42,0x14,0x00,0x00,0x00,0x00,0x66,0xc7,0x42,0x28,0x00,0x01,0x89,0x4a,0x30,0xc3}}}});
        x.push_back({"BooleanFact constructor",BoolFactCtor,{0x48,0x85,0xd2,0x74,0x36,0x48,0xc7,0x42,0x08,0,0,0,0,0x48,0x8d,0x05,0xdc,0xa2,0xa6,0x02,0xc7,0x42,0x10,0,0,0,0,0x48,0xc7,0x42,0x14,0,0,0,0,0x48,0x89,0x42,0x20,0x48,0x8d,0x05,0x6a,0x25,0x0c,0x02,0x48,0x89,0x02,0x66,0xc7,0x42,0x28,0x00,0x01,0xc6,0x42,0x30,0x00,0xc3},
            // Xbox (0x1b69790): the same stores in another order; displacements concrete as above (the masked shape occurs 3 times): the
            // empty string 0x48d8c60 and vtbl<BooleanFact> 0x43436a0 (map of 0x3bbaf58, RTTI)
            {{"xbox",{0x48,0x85,0xd2,0x74,0x36,0x48,0x8d,0x05,0xc4,0xf4,0xd6,0x02,0x48,0xc7,0x42,0x08,0x00,0x00,0x00,0x00,0x48,0x89,0x42,0x20,0x48,0x8d,0x05,0xf1,0x9e,0x7d,0x02,0x48,0x89,0x02,0xc7,0x42,0x10,0x00,0x00,0x00,0x00,0x48,0xc7,0x42,0x14,0x00,0x00,0x00,0x00,0x66,0xc7,0x42,0x28,0x00,0x01,0xc6,0x42,0x30,0x00,0xc3}}}});
        return x;}();
    return t;
}
StandIn standIn(mod::ImageBase imageBase,const Info& f){
    StandIn o{};
    auto q=[&](size_t at,uint64_t v){std::memcpy(o.data()+at,&v,8);};
    q(0,imageBase+cutfollow::BoolFactVtable);std::memcpy(o.data()+cutfollow::FactGuid,f.guid.data(),16);
    std::memcpy(o.data()+StandInRefsAt,&StandInRefs,4);q(StandInNameAt,imageBase+EmptyString);
#ifndef MUTANT_FACTS_STANDIN_SAVED
    o[StandInPersistentAt]=f.persistent?1:0;   // Fact.Persistent: a saved fact lasts in this player's own save
#endif
    o[0x29]=1;o[0x30]=0;        // as the constructor leaves them; DefaultValue 0: a rising fact starts low
    return o;
}
StandIn intStandIn(mod::ImageBase imageBase,const uint8_t guid16[16],bool persistent){return guidStandIn(imageBase,guid16,persistent,true);}
StandIn guidStandIn(mod::ImageBase imageBase,const uint8_t guid16[16],bool persistent,bool integer){
    StandIn o{};
    auto q=[&](size_t at,uint64_t v){std::memcpy(o.data()+at,&v,8);};
    q(0,imageBase+(integer?IntFactVtable:cutfollow::BoolFactVtable));std::memcpy(o.data()+cutfollow::FactGuid,guid16,16);
    std::memcpy(o.data()+StandInRefsAt,&StandInRefs,4);q(StandInNameAt,imageBase+EmptyString);
    o[StandInPersistentAt]=persistent?1:0;
    o[0x29]=1;   // as both constructors leave it (the word 0x100 at +0x28); DefaultValue (+0x30: 4 bytes, or 1) 0
    return o;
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
    const mod::ImageBase B=s.base;Api a;
    auto db=[B]()->uint64_t{return *reinterpret_cast<uint64_t*>(B+cutfollow::FactDatabase);};
    a.getBool=[B,db](uint64_t fact){const uint64_t d=db();if(!d||!fact)return -1;return reinterpret_cast<bool(*)(uint64_t,uint64_t,uint64_t)>(B+cutfollow::BoolGet)(d,B+cutfollow::FactContext,fact)?1:0;};
    a.setBool=[B,db](uint64_t fact,bool v){const uint64_t d=db();if(!d||!fact)return false;reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,uint8_t)>(B+cutfollow::BoolSet)(d,B+cutfollow::FactContext,fact,v?1:0);return true;};
    a.standIn=[B](const Info& f)->uint64_t{   // one for each fact, never freed: a listener may hold the pointer after the call
        alignas(16) static std::array<std::array<uint8_t,64>,512> kept;static std::array<bool,512> made{};
        if(f.idx<0||size_t(f.idx)>=kept.size())return 0;
        auto& k=kept[size_t(f.idx)];
        if(!made[size_t(f.idx)]){const StandIn o=standIn(B,f);std::memcpy(k.data(),o.data(),o.size());made[size_t(f.idx)]=true;}
        return reinterpret_cast<uint64_t>(k.data());};
    a.guidStandIn=[B](const uint8_t* guid16,bool persistent,bool integer)->uint64_t{   // one for each GUID, never freed (a listener may hold it)
        alignas(16) static std::array<std::array<uint8_t,64>,32> kept;static std::array<std::array<uint8_t,16>,32> keys{};static size_t used=0;
        if(!guid16)return 0;
        for(size_t i=0;i<used;++i)if(std::memcmp(keys[i].data(),guid16,16)==0)return reinterpret_cast<uint64_t>(kept[i].data());
        if(used>=kept.size())return 0;
        const StandIn o=guidStandIn(B,guid16,persistent,integer);std::memcpy(kept[used].data(),o.data(),o.size());std::memcpy(keys[used].data(),guid16,16);
        return reinterpret_cast<uint64_t>(kept[used++].data());};
    a.getInt=[B,db](uint64_t fact)->int64_t{const uint64_t d=db();if(!d||!fact)return INT64_MIN;return reinterpret_cast<int32_t(*)(uint64_t,uint64_t,uint64_t)>(B+IntGet)(d,B+cutfollow::FactContext,fact);};
    a.setIntIn=[B,db](uint64_t contextAt,uint64_t fact,int32_t v){const uint64_t d=db();if(!d||!fact)return false;reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,int32_t)>(B+IntSet)(d,B+contextAt,fact,v);return true;};
    a.setInt=[set=a.setIntIn](uint64_t fact,int32_t v){return set(cutfollow::FactContext,fact,v);};
    return a;
#endif
}
bool Resolver::valid(int idx,uint64_t fact) const{
    uint64_t vt=0;std::array<uint8_t,16> g{};
    return fact&&s_->read(fact,&vt,8)&&vt==s_->base+cutfollow::BoolFactVtable&&s_->read(fact+cutfollow::FactGuid,g.data(),16)&&g==info(idx).guid;
}
Resolver::MapSource Resolver::readMaps() const{
    MapSource m;
    const mod::ImageBase base=s_->base;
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
        m.readable=true;if(!integer)m.bools=true;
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
namespace {
// One key of a context's bool or integer value map (the context whose GUID the image holds at `contextAt`): 1 found (value), 0 the readable map does not hold it, -1 unreadable.
int mapLookup(const discovery::Sampler& s,const uint8_t guid16[16],bool integer,uint64_t contextAt,int64_t& value){
    const mod::ImageBase base=s.base;
    uint64_t db=0;
    if(!s.read(base+cutfollow::FactDatabase,&db,8)||!mapPointer(db))return -1;
    uint64_t contexts=0;uint32_t cap=0;
    if(!s.read(db+DbContexts,&contexts,8)||!mapPointer(contexts)||
       !s.read(db+DbContextCapacity,&cap,4)||cap==0||cap>FactMapMax||(cap&(cap-1))!=0)return -1;
    std::vector<uint8_t> table(size_t(cap)*DbContextStride);
    if(!s.read(contexts,table.data(),table.size()))return -1;
    std::array<uint8_t,16> key{};
    if(!s.read(base+contextAt,key.data(),key.size()))return -1;
    uint64_t context=0;
    for(uint32_t i=0;i<cap;++i){
        const uint8_t* e=table.data()+size_t(i)*DbContextStride;
        if(load32(e)==0)continue;
        if(std::memcmp(e+DbContextGuid,key.data(),16)==0){context=load64(e+DbContextRecord);break;}}
    if(!mapPointer(context))return -1;
    uint64_t entries=0;uint32_t n=0;
    const uint64_t mapAt=integer?CtxIntMap:CtxBoolMap,capAt=integer?CtxIntCapacity:CtxBoolCapacity;
    if(!s.read(context+mapAt,&entries,8)||!mapPointer(entries)||
       !s.read(context+capAt,&n,4)||n==0||n>FactMapMax||(n&(n-1))!=0)return -1;
    std::vector<uint8_t> rows(size_t(n)*FactMapStride);
    if(!s.read(entries,rows.data(),rows.size()))return -1;
    for(uint32_t i=0;i<n;++i){
        const uint8_t* e=rows.data()+size_t(i)*FactMapStride;
        if(load32(e)==0)continue;
        if(std::memcmp(e+FactMapGuid,guid16,16)==0){value=integer?int64_t(int32_t(load32(e+FactMapValue))):int64_t(e[FactMapValue]);return 1;}}
    return 0;
}
}
int readBoolFact(const discovery::Sampler& s,const uint8_t guid16[16],int absent){
    // An unreadable database/context/map is unknown, never the resource default: a false baseline must be positive.
    auto unreadable=[](){
#ifdef MUTANT_FACTS_GUID_UNREADABLE
        return 0;   // MUTANT_FACTS_GUID_UNREADABLE: an unreadable map reads as a positive default
#else
        return -1;
#endif
    };
    if(!guid16)return unreadable();
    int64_t v=0;
    const int found=mapLookup(s,guid16,false,cutfollow::FactContext,v);
    if(found<0)return unreadable();
    if(found==0)return absent;   // the game reads the fact resource's DefaultValue for a key it does not hold
    return v==0||v==1?int(v):unreadable();
}
std::optional<int64_t> readIntFact(const discovery::Sampler& s,const uint8_t guid16[16],int64_t absent,uint64_t contextAt){
    if(!guid16)return std::nullopt;
    int64_t v=0;
    const int found=mapLookup(s,guid16,true,contextAt,v);
    if(found<0)return std::nullopt;
    return found?v:absent;
}
void Resolver::refresh(){
    const auto facts=reader_->boolFacts();
    std::map<int,uint64_t> now;
    for(int i=0;i<count();++i){
        if(info(i).isInt)continue;
        auto f=facts.find(info(i).guid);if(f!=facts.end())now[i]=f->second;}
    fact_.swap(now);refreshMaps();
}
void Resolver::refreshMaps(){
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
    if(m!=map_.values.end()){l.known=true;l.value=m->second;return l;}
#ifndef MUTANT_FACTS_ABSENT_TWOWAY
    if(map_.bools&&idx>=0&&idx<count()&&!info(idx).isInt&&info(idx).rising){l.known=true;l.value=0;}
#else
    if(map_.bools&&idx>=0&&idx<count()){l.known=true;l.value=0;}
#endif
    return l;
}
int Resolver::resolved() const{
    int n=int(fact_.size());
    for(const auto& f:map_.values)if(fact_.find(f.first)==fact_.end())++n;
    return n;
}
bool Resolver::set(int idx,int value){
    auto f=fact_.find(idx);
    if(!api_.setBool||(value!=0&&value!=1))return false;
    if(f!=fact_.end()&&valid(idx,f->second))return api_.setBool(f->second,value==1);
    // No object of the game's here: only a readable map that shows the rising fact low may be raised, through our own.
    if(idx<0||idx>=count()||!api_.standIn)return false;
    const Info& x=info(idx);
    if(x.isInt||!map_.bools)return false;
#ifndef MUTANT_FACTS_STANDIN_RISING
    if(!x.rising||value!=1)return false;
#endif
    const uint64_t own=api_.standIn(x);
    if(!own||!api_.setBool(own,value==1))return false;
    refreshMaps();   // read back from the game's map, not assumed
    return read(idx).value==value;
}
Resolver::Diagnosis Resolver::diagnose(const MissionContext& mission) const{
    Diagnosis d=diagnose(mission.available());
    d.missionSummary=mission.summary();
    const std::string marker="; mission context ";
    const auto pos=d.detail.rfind(marker);
    if(pos!=std::string::npos)d.detail.erase(pos);
    d.detail+=marker+d.missionSummary;
    return d;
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
