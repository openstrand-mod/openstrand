#include "orders.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <cstring>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::orders {
std::vector<Order> readOrders(const discovery::Sampler& s,uint64_t base,std::map<uint64_t,uint8_t>& details){return readOrders(s,readTable(s,base),details);}
std::vector<Order> readOrders(const discovery::Sampler& s,const Table& t,std::map<uint64_t,uint8_t>& details){
    std::vector<Order> out;if(!t.ok)return out;
    for(int32_t i=0;i<t.count;++i){
        const uint8_t* e=t.record(i);Order o;uint64_t resource=0;
        std::memcpy(&o.id,e+0x38,8);if(!o.id)continue;
        std::memcpy(&o.state,e+0x2c,2);o.result=e[0x2a];std::memcpy(&resource,e,8);
        auto known=details.find(o.id);
        if(known!=details.end())o.detail=known->second;
        else{uint8_t d=255;if(resource&&s.read(resource+0x46,&d,1))details[o.id]=d;o.detail=d;}
        out.push_back(o);
    }
    return out;
}
std::vector<Unit> readUnits(const discovery::Sampler& s,uint64_t base){
    std::vector<Unit> out;uint64_t system=0,table=0,rows=0;uint32_t capacity=0;
    if(!s.read(base+0x7c0aff8,&system,8)||!system||!s.read(system+0x18,&table,8)||!table||!s.read(table+8,&rows,8)||!rows||!s.read(table+0x14,&capacity,4)||!capacity||capacity>65536)return out;
    std::vector<uint8_t> blob(size_t(capacity)*0x38);
    if(!s.readOnce(rows,blob.data(),blob.size()))return out;
    for(uint32_t i=0;i<capacity;++i){
        const uint8_t* r=blob.data()+size_t(i)*0x38;uint32_t hash=0;uint64_t key=0;std::memcpy(&hash,r,4);if(!hash)continue;
        std::memcpy(&key,r+8,8);Unit u;u.mission=key&0xffc0ffffffffffffull;u.unit=uint8_t(key>>48&0x3f);std::memcpy(&u.state,r+0x18,2);u.stateAt=rows+uint64_t(i)*0x38+0x18;std::memcpy(&u.packed,r+0x1c,4);std::memcpy(u.life,r+0x28,8);
        out.push_back(u);
    }
    return out;
}
std::vector<Unit> UnitSync::observe(const std::vector<Unit>& units,const std::vector<uint64_t>& missions){
    std::vector<Unit> out;std::map<uint64_t,uint16_t> next;
    for(auto& u:units){
        bool shared=false;for(auto m:missions)shared=shared||m==u.mission;
#ifndef MUTANT_ORDER_UNIT_ANY
        if(!shared)continue;
#endif
        uint64_t k=key(u.mission,u.unit);next[k]=u.state;
        auto old=seen_.find(k);
        if(u.state!=Delivered){applied_.erase(k);continue;}
        if(!primed_||old==seen_.end()||old->second!=NotDelivered)continue;
#ifndef MUTANT_ORDER_UNIT_ECHO
        if(applied_.count(k))continue;
#endif
        out.push_back(u);
    }
    seen_.swap(next);primed_=true;
    return out;
}
const Unit* UnitSync::wanted(const std::vector<Unit>& units,uint64_t mission,uint8_t unit) const {
    for(auto& u:units)if(u.mission==mission&&u.unit==unit)return u.state==NotDelivered?&u:nullptr;
    return nullptr;
}
std::vector<Change> Sync::observe(const std::vector<Order>& orders){
    std::vector<Change> out;std::map<uint64_t,Order> next;
    for(auto& o:orders){
#ifndef MUTANT_ORDER_STORY
        if(!sends(scope,o))continue;
#endif
        next[o.id]=o;
        auto old=seen_.find(o.id);bool was=old!=seen_.end()&&old->second.state==Progress,is=o.state==Progress;
        uint8_t what=0;
        if(is&&(!primed_||!was))what=Start;
        else if(primed_&&was&&!is)what=o.state==16||(o.state!=8&&o.result==Completed)?Success:Fail;   // 16 success, 8 failed
        if(!what)continue;
        auto mine=applied_.find(o.id);
#ifndef MUTANT_ORDER_ECHO
        if(mine!=applied_.end()&&mine->second==what){applied_.erase(mine);continue;}   // done here for the partner: not news
#endif
        if(mine!=applied_.end())applied_.erase(mine);
        out.push_back({o.id,what});
    }
    seen_.swap(next);primed_=true;
    return out;
}
bool Sync::wanted(const std::vector<Order>& orders,const Change& c) const {
    for(auto& o:orders)if(o.id==c.id){
        if(!takes(scope,o))return false;
#ifdef MUTANT_ORDER_ANY_STATE
        return true;
#endif
        return c.what==Start?o.state==Available:(c.what==Success||c.what==Fail)&&o.state==Progress;
    }
    return false;
}
std::vector<StoryMove> StoryWatch::observe(const std::vector<Order>& orders){
    std::vector<StoryMove> out;std::map<uint64_t,Order> next;
    for(auto& o:orders){
        if(!story(o))continue;
        next[o.id]=o;auto old=seen_.find(o.id);
        if(!primed_||old==seen_.end()||(old->second.state==o.state&&old->second.result==o.result))continue;
        out.push_back({old->second,o});
#ifndef MUTANT_ORDER_WATCH_ANY
        if(o.result==Completed&&old->second.result!=Completed)
#endif
            ++completed_;
    }
    seen_.swap(next);primed_=true;
    return out;
}
std::function<bool(uint64_t,uint8_t)> nativeRequest(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native order API requires Windows");
#else
    struct Site{uint64_t rva;uint8_t bytes[16];};
    const Site sites[]={{0x33b80a0,{0x40,0x53,0x56,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x48,0x45,0x0f,0xb6,0xf8,0x45}},
                        {0x33b82d0,{0x40,0x53,0x55,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x40,0x45,0x0f,0xb6}},
                        {0x33b75e0,{0x48,0x89,0x5c,0x24,0x18,0x56,0x48,0x83,0xec,0x30,0x48,0x8b,0xf1,0x48,0x85,0xd2}}};
    for(auto& site:sites){uint8_t got[16]{};if(!s.read(s.base+site.rva,got,16)||std::memcmp(got,site.bytes,16))throw std::runtime_error("order request function differs");}
    const uint64_t base=s.base;auto* sp=&s;
    return [base,sp](uint64_t id,uint8_t what)->bool{
        uint64_t system=0;if(!sp->read(base+0x7c0aff8,&system,8)||!system||!id)return false;
        auto* sys=reinterpret_cast<void*>(system);
        if(what==Start)return reinterpret_cast<uint8_t(*)(void*,uint64_t,uint8_t,uint8_t)>(base+0x33b80a0)(sys,id,0,0)!=0;
        if(what==Success){reinterpret_cast<void(*)(void*,uint64_t,uint8_t,uint8_t)>(base+0x33b82d0)(sys,id,0,0);return true;}
        if(what==Fail){uint8_t info[0xa0]{};std::memcpy(info+0x38,&id,8);   // the fail request reads only the id of the record
            reinterpret_cast<void(*)(void*,void*)>(base+0x33b75e0)(sys,info);return true;}
        return false;};
#endif
}

// First bytes of 0x333d700 (build 13300582): mov [rsp+8],rbx; push rdi; sub rsp,0x20; mov rbx,rcx; mov rdi,rdx.
static const uint8_t GoalBytes[16]={0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0xfa};
bool goalSiteOk(const discovery::Sampler& s){
#ifdef MUTANT_ORDER_GOAL_BYTES
    (void)s;return true;
#endif
    uint8_t got[16]{};return s.read(s.base+0x333d700,got,16)&&!std::memcmp(got,GoalBytes,16);
}
namespace {
// The resource class decides where its delivery points array is: virtual +0xd0 is one of three functions, each reading
// the first element of an array (count i32 at the offset, data pointer 8 later). Main and sub orders (0x336b250): +0xd8;
// delivery and collection orders (0x3366180): +0xc0; the dynamic lost cargo order (0x336d2e0): +0xd0.
struct Layout { uint64_t slot26;uint32_t array; };
const Layout Layouts[]={{0x336b250,0xd8},{0x3366180,0xc0},{0x336d2e0,0xd0}};
constexpr uint64_t ExOptionalGoal=0x336bd40;     // virtual +0x1a8 of a main or sub order: returns this+0x168
bool inImage(const discovery::Sampler& s,uint64_t a){return a&&s.region(a,1);}
// An object whose virtual +0x80 will be called: it has a vtable in data and the slot points into the image.
bool pointOk(const discovery::Sampler& s,uint64_t point,std::string& why){
    uint64_t vt=0,slot=0;
    if(!s.read(point,&vt,8)||!vt||!s.region(vt,0x88,true)){why="delivery point vtable unreadable";return false;}
    if(!s.read(vt+0x80,&slot,8)||!inImage(s,slot)){why="delivery point position slot outside the image";return false;}
    return true;
}
}
std::vector<Goal> readGoals(const discovery::Sampler& s,uint64_t base,uint64_t id,const GoalCall& call){return readGoals(s,base,readTable(s,base),id,call);}
std::vector<Goal> readGoals(const discovery::Sampler& s,uint64_t base,const Table& t,uint64_t id,const GoalCall& call){
    std::vector<Goal> out;
    if(!t.ok||!t.count){Goal g;g.id=id;g.reason="mission system not readable";out.push_back(g);return out;}
    for(int32_t i=0;i<t.count;++i){
        const uint8_t* e=t.record(i);Goal g;uint64_t resource=0;
        std::memcpy(&g.id,e+0x38,8);if(!g.id)continue;
        std::memcpy(&g.state,e+0x2c,2);g.result=e[0x2a];std::memcpy(&resource,e,8);
        if(id&&g.id!=id)continue;
        uint8_t d=255;if(resource&&s.read(resource+0x46,&d,1))g.detail=d;
        if(resource)s.read(resource+0x40,&g.no,4);
#ifndef MUTANT_ORDER_GOAL_FILTER
        if(!id&&!(g.detail==0||g.state==Progress))continue;
#endif
        auto fail=[&](const char* why){g.reason=why;out.push_back(g);};
#ifndef MUTANT_ORDER_GOAL_NULL
        if(!resource){fail("order has no resource");continue;}
#else
        if(resource){
#endif
        uint64_t vt=0,slot26=0,slot53=0;
        if(!s.read(resource,&vt,8)||!vt||!s.region(vt,0x1b0,true)){fail("resource vtable unreadable");continue;}
        if(!s.read(vt+0xd0,&slot26,8)||!s.read(vt+0x1a8,&slot53,8)||!inImage(s,slot26)||!inImage(s,slot53)){fail("resource virtual slots outside the image");continue;}
        std::string why;bool bad=false;
        for(auto& l:Layouts)if(slot26==base+l.slot26){
            int32_t n=0;uint64_t points=0,first=0;
            if(!s.read(resource+l.array,&n,4)||n<0||n>64){why="delivery point count unreadable";bad=true;break;}
            g.points=n;
            if(n>0){if(!s.read(resource+l.array+8,&points,8)||!points||!s.read(points,&first,8)){why="delivery points unreadable";bad=true;break;}
                    if(first&&!pointOk(s,first,why)){bad=true;break;}}
            else if(slot53==base+ExOptionalGoal){uint64_t optional=0;
                if(!s.read(resource+0x168,&optional,8)){why="optional goal point unreadable";bad=true;break;}
                if(optional&&!pointOk(s,optional,why)){bad=true;break;}}
        }
        if(bad){fail(why.c_str());continue;}
#ifdef MUTANT_ORDER_GOAL_NULL
        }
#endif
        const uint64_t holder=resource;double at[3]{};
#ifdef MUTANT_ORDER_GOAL_NONE
        call(&holder,at);if(false)
#else
        if(!call(&holder,at))
#endif
        {fail("the game has no goal delivery point for it (not loaded or none)");continue;}
        if(!std::isfinite(at[0])||!std::isfinite(at[1])||!std::isfinite(at[2])){fail("position is not finite");continue;}
        g.found=true;std::memcpy(g.at,at,sizeof at);out.push_back(g);
    }
    if(id&&out.empty()){Goal g;g.id=id;g.reason="no such static order";out.push_back(g);}
    return out;
}
std::string goalLine(const Goal& g){
    std::ostringstream o;o<<"ORDER goal id "<<std::hex<<g.id<<std::dec<<" no "<<g.no<<" state "<<g.state<<" result "<<int(g.result);
    if(g.found)o<<std::fixed<<std::setprecision(2)<<" at "<<g.at[0]<<","<<g.at[1]<<","<<g.at[2];else o<<" none: "<<g.reason;
    if(g.points>=0)o<<" points "<<g.points;
    return o.str();
}
GoalCall nativeGoal(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native goal function requires Windows");
#else
    if(!goalSiteOk(s))throw std::runtime_error("goal position function differs");
    const uint64_t base=s.base;
    return [base](const uint64_t* holder,double* out)->bool{
        return reinterpret_cast<uint8_t(*)(const uint64_t*,double*)>(base+0x333d700)(holder,out)!=0;};
#endif
}

namespace {
// First bytes (before any rip-relative operand) of the functions finishOrder calls, build 13300582.
struct FinishSite { uint64_t rva; size_t n; uint8_t bytes[16]; };
const FinishSite FinishSites[]={
    {0x333b210,12,{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x40,0x48,0x8b}},
    {0x33a5400,12,{0x40,0x53,0x55,0x57,0x41,0x56,0x48,0x83,0xec,0x58,0x48,0x8b}},
    {0x33a6ab0,12,{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x40,0x48,0x8b}},
    {0x33b7700,16,{0x40,0x53,0x57,0x48,0x83,0xec,0x28,0x48,0x8b,0xfa,0x48,0x8b,0xd9,0x48,0x8b,0x12}}};
std::string hex(uint64_t v){std::ostringstream o;o<<std::hex<<v;return o.str();}
}
bool finishSitesOk(const discovery::Sampler& s){
#ifdef MUTANT_FINISH_SIGNATURE
    (void)s;return true;
#endif
    for(auto& site:FinishSites){uint8_t got[16]{};if(!s.read(s.base+site.rva,got,site.n)||std::memcmp(got,site.bytes,site.n))return false;}
    return true;
}
FinishResult finishOrder(const discovery::Sampler& s,uint64_t base,const FinishAsk& ask,const FinishCalls& calls){
    FinishResult r;auto refuse=[&](const std::string& why){r.reason=why;r.steps.push_back("refused: "+why);return r;};
    const uint64_t id=ask.id;
    if(!id)return refuse("no order id");
    if(!finishSitesOk(s))return refuse("a function's first bytes differ from this build's");
    uint64_t system=0,graphs=0;
    if(!s.read(base+0x7c0aff8,&system,8)||!system||!s.read(system+0x30,&graphs,8)||!graphs)return refuse("mission system or graph manager not readable");
    uint64_t rec=calls.record(system+0xa8,id);
    if(!rec)return refuse("no such order");
    uint64_t key=0,resource=0,instance=0;uint16_t state=0;
    if(!s.read(rec+0x38,&key,8)||key!=id)return refuse("the record does not carry that id");
    if(!s.read(rec,&resource,8)||!s.read(rec+8,&instance,8)||!s.read(rec+0x2c,&state,2))return refuse("order record unreadable");
    if(!resource)return refuse("order has no resource");
    uint8_t category=255;uint16_t kind44=0,kind48=0;uint32_t flags=0;
    if(!s.read(resource+0x46,&category,1)||!s.read(resource+0x44,&kind44,2)||!s.read(resource+0x48,&kind48,2)||!s.read(resource+0x74,&flags,4))return refuse("order resource unreadable");
#ifndef MUTANT_FINISH_CATEGORY
    if(category>1)return refuse("not a main or sub order (category "+std::to_string(category)+")");
#endif
    if(key>>61&3)return refuse("dynamic order key (bits 61 or 62)");
    {std::ostringstream o;o<<"order "<<hex(id)<<" record "<<hex(rec)<<" instance "<<hex(instance)<<" state "<<state<<" category "<<int(category)<<" resource +0x44 "<<kind44<<" +0x48 "<<kind48<<" +0x74 0x"<<hex(flags)
                          <<" graphs "<<hex(graphs)<<(ask.graph?" (with the graph event)":" (no graph event)");r.steps.push_back(o.str());}
#ifndef MUTANT_FINISH_STATE
    if(state!=Progress)return refuse("not in progress (state "+std::to_string(state)+")");
#endif
#ifndef MUTANT_FINISH_INSTANCE
    if(!instance)return refuse("the order has no instance");
#endif
    uint16_t marks=0;
#ifndef MUTANT_FINISH_REMARK
    if(instance&&(!s.read(instance+0x20,&marks,2)||(marks&2)))return refuse(marks&2?"the order's instance is marked already (a finish is pending)":"instance flags unreadable");
#endif
#ifndef MUTANT_FINISH_BRANCH
    if((flags&8)||(kind44==2&&kind48!=3)||((flags>>7&1)&&kind48==3))return refuse("the resource takes the terminal's other branch (not modelled)");
#endif
#ifndef MUTANT_FINISH_UNITS
    {unsigned rows=0,open=0;for(auto& u:readUnits(s,base))if(u.mission==id){++rows;if(u.state!=Delivered)++open;}
     if(!rows)return refuse("no unit rows for the order");
     if(open)return refuse(std::to_string(open)+" of "+std::to_string(rows)+" units are not delivered");
     r.steps.push_back(std::to_string(rows)+" unit rows, all delivered");}
#endif
    // The terminal's own order: the graph event, the instance mark, the completion entry.
    const uint32_t terminal=0xffffffffu;const uint8_t actors[16]{};   // no terminal, an empty actor id list (count, capacity, data)
    bool allowed=true;
#ifdef MUTANT_FINISH_ORDER
    uint8_t entry[0x18]{};std::memcpy(entry,&key,8);std::memcpy(entry+8,&terminal,4);entry[0xc]=2;
    if(!calls.push(system,entry))return refuse("the game refused the completion entry");
    r.steps.push_back("completion entry queued");
#endif
    if(ask.graph){
        calls.trigger(graphs,rec,terminal,actors);r.steps.push_back("graph event sent (baggage args: order id, empty actor list, terminal -1)");
#ifndef MUTANT_FINISH_ASK
        if(flags>>11&1){allowed=calls.decides(graphs,rec);r.steps.push_back(allowed?"the order's graph accepts the completion":"the order's graph declines: the instance is not marked");}
#endif
    }
    if(allowed){
#ifdef MUTANT_FINISH_MARK
        r.steps.push_back("instance mark skipped");
#else
        if(!calls.mark(instance+0x20,2))return refuse("the instance's flags are not writable memory");
        r.steps.push_back("instance +0x20 |= 2");
#endif
    }
#ifndef MUTANT_FINISH_ORDER
    uint8_t entry[0x18]{};std::memcpy(entry,&key,8);std::memcpy(entry+8,&terminal,4);entry[0xc]=2;
    if(!calls.push(system,entry))return refuse("the game refused the completion entry");
    r.steps.push_back("completion entry queued: the mission system's next update completes the order");
#endif
    r.done=true;return r;
}
FinishCalls nativeFinish(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native finish functions require Windows");
#else
    if(!finishSitesOk(s))throw std::runtime_error("finish functions differ");
    const uint64_t base=s.base;FinishCalls c;
    c.record=[base](uint64_t table,uint64_t id)->uint64_t{return reinterpret_cast<uint64_t(*)(uint64_t,uint64_t,uint8_t)>(base+0x333b210)(table,id,0xff);};
    c.trigger=[base](uint64_t graphs,uint64_t record,uint32_t terminal,const void* actors){
        reinterpret_cast<void(*)(uint64_t,uint64_t,uint32_t,const void*,uint8_t)>(base+0x33a5400)(graphs,record,terminal,actors,0);};
    c.decides=[base](uint64_t graphs,uint64_t record)->bool{return (reinterpret_cast<uint64_t(*)(uint64_t,uint64_t)>(base+0x33a6ab0)(graphs,record)&0xff)!=0;};
    c.mark=[](uint64_t at,uint16_t mask)->bool{MEMORY_BASIC_INFORMATION info{};
        if(!at||at>=0x800000000000ULL||VirtualQuery(reinterpret_cast<void*>(at),&info,sizeof info)!=sizeof info||info.State!=MEM_COMMIT||info.Protect!=PAGE_READWRITE
           ||2>info.RegionSize||at-reinterpret_cast<uint64_t>(info.BaseAddress)>info.RegionSize-2)return false;
        *reinterpret_cast<volatile uint16_t*>(at)|=mask;return true;};
    c.push=[base](uint64_t system,const void* entry)->bool{return (reinterpret_cast<uint64_t(*)(uint64_t,const void*)>(base+0x33b7700)(system,entry)&0xff)!=0;};
    return c;
#endif
}
const Table& Snapshot::table(const discovery::Sampler& s,uint64_t base,uint64_t now,uint64_t maxAge){
#ifndef MUTANT_ORDER_SNAPSHOT_EVERY
    if(tableRead_&&now>=tableAt_&&now-tableAt_<std::min(maxAge,FreshMs))return table_;
#endif
    table_=readTable(s,base);tableAt_=now;tableRead_=true;++tableReads_;
    if(table_.ok&&table_.system!=detailsOf_){details_.clear();detailsOf_=table_.system;}   // another mission system: a load
    return table_;
}
std::vector<Order> Snapshot::orders(const discovery::Sampler& s,uint64_t base,uint64_t now){return readOrders(s,table(s,base,now),details_);}
const std::vector<Unit>& Snapshot::units(const discovery::Sampler& s,uint64_t base,uint64_t now){
#ifndef MUTANT_ORDER_SNAPSHOT_EVERY
    if(unitsRead_&&now>=unitsAt_&&now-unitsAt_<FreshMs)return units_;
#endif
    units_=readUnits(s,base);unitsAt_=now;unitsRead_=true;++unitReads_;
    return units_;
}
}
