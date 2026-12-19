#include "codepins.h"
#include "image.h"
#include "replayhooks.h"
#include "gamelayout.h"
#include "buildsel.h"
#include "orders.h"
#include <atomic>
#include <cstring>
#include <mutex>
#include <stdexcept>
#include "codepatch.h"
namespace mod::replayhooks {
static bool xboxBuild(const discovery::Sampler& s){
#ifndef MUTANT_REPLAYHOOKS_XBOX_AS_PINNED
    return buildsel::xbox(s);
#else
    (void)s;return false;
#endif
}
namespace {
std::atomic<bool> on{false};std::atomic<int64_t> mission{-1};std::atomic<int32_t> code{-1};
std::mutex lock;std::vector<Record> ring;
[[maybe_unused]] void keep(const Record& r){std::lock_guard<std::mutex> g(lock);if(ring.size()>=Ring)ring.erase(ring.begin());ring.push_back(r);}
#ifdef _WIN32
mod::ImageBase imageBase={};
using Fn=uint64_t(*)(uint64_t,uint64_t,uint64_t,uint64_t);
Fn acceptFn=nullptr,blackboardFn=nullptr,scriptFn=nullptr,startFn=nullptr;
uint32_t word(uint64_t at){uint32_t v=0;if(at)std::memcpy(&v,reinterpret_cast<void*>(at),4);return v;}
uint64_t qword(uint64_t at){uint64_t v=0;if(at)std::memcpy(&v,reinterpret_cast<void*>(at),8);return v;}
uint64_t menuData(){const uint64_t owner=qword(imageBase+game::UIHub::Slot);return owner?qword(owner+game::UIHub::MenuData):0;}
uint64_t accept(uint64_t d,uint64_t r2,uint64_t r8,uint64_t r9){
    if(d){const uint32_t c=word(d+0x20);code.store(int32_t(c));keep({Kind::Accept,c,word(d+0x30),0});}
    return acceptFn(d,r2,r8,r9);}
uint64_t blackboard(uint64_t rcx,uint64_t index,uint64_t r8,uint64_t r9){
    const uint64_t d=menuData();keep({Kind::Blackboard,d?word(d+0x20):0xffffffffu,rcx,index&0xffffffffu});
    return blackboardFn(rcx,index,r8,r9);}
uint64_t script(uint64_t list,uint64_t resource,uint64_t r8,uint64_t r9){
    const uint64_t found=scriptFn(list,resource,r8,r9);keep({Kind::Script,resource,found,found?qword(found+0x38):0});
    return found;}
uint64_t start(uint64_t s,uint64_t id,uint64_t r8,uint64_t r9){
    const uint64_t result=startFn(s,id,r8,r9);const bool ok=(result&0xff)!=0;
    if(ok)mission.store(int64_t(id));
    keep({Kind::Start,id,ok?1u:0u,0});
    return result;}
codepatch::Group patches("replayhooks");
struct Hook { Fn* original; void* hook; };
#endif
}
namespace {
// The calls the group replay and the private room trigger make themselves: the mission start (the order table's pin: the same
// function), the mission fact check, the porter's replay flag writer (the Xbox build's has three parameters, the fourth the
// mod passes is ignored there), the private room request (the Xbox build's is the enter case alone: its callers all pass the
// enter event, and it takes the facility in r9 as the pinned build's does) and the facility look.
const codepins::Pin& factPin(){
    static const codepins::Pin p{"mission fact",at::MissionFact,{0x48,0x83,0xec,0x28,0x0f,0xb6,0xc2,0xff,0xc8,0x83,0xf8,0x0c},
        {{"xbox",{0x48,0x83,0xec,0x48,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4}}}};
    return p;
}
const codepins::Pin& flagWriterPin(){
    static const codepins::Pin p{"replay flag writer",at::FlagWriter,{0x40,0x53,0x56,0x57,0x48,0x83,0xec,0x20},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x30}}}};
    return p;
}
const codepins::Pin& roomRequestPin(){
    static const codepins::Pin p{"private room request",at::RoomRequest,{0x40,0x53,0x48,0x83,0xec,0x40,0x48,0x8b,0xd9,0x81,0xfa,0xf9,0x67,0x37,0x30,0x74},
        {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,0x1d,-1,-1,-1,-1,0x48,0x8b,0x43,0x10}}}};
    return p;
}
const codepins::Pin& roomLookPin(){
    static const codepins::Pin p{"private room look",at::RoomLook,{0x40,0x53,0x48,0x83,0xec,0x20,0x81,0xfa,0xff,0xff,0x1f,0x00,0x74,0x3a,0x8b,0xc2},
        {{"xbox",{0x81,0xfa,0xff,0xff,0x1f,0x00,0x74,0x4b,0x8b,0xc2,0x25,0xff,0x1f,0x00,0x00,0x4c}}}};
    return p;
}
}
std::string missionCallsDiffer(const discovery::Sampler& s){
    if(auto why=codepins::compare(s,orders::requestSites().front());!why.empty())return why;
    return codepins::compare(s,factPin());
}
std::string flagWriterDiffers(const discovery::Sampler& s){return codepins::compare(s,flagWriterPin());}
std::string roomRequestDiffers(const discovery::Sampler& s,bool enter){
#ifndef MUTANT_REPLAYHOOKS_XBOX_EXIT
    if(!enter&&xboxBuild(s))return "the private room exit request is not a function of this build (its only request function is the enter case)";
#endif
    if(auto why=codepins::compare(s,roomRequestPin());!why.empty())return why;
    return codepins::compare(s,roomLookPin());
}
bool installed(){return on.load();}
int64_t lastMission(){return mission.load();}
int32_t lastCode(){return code.load();}
std::vector<Record> drain(){std::lock_guard<std::mutex> g(lock);std::vector<Record> out;out.swap(ring);return out;}
const std::vector<Place>& places(bool xbox){
    // Xbox: the build's own places (image.h BuildOnly), because the build inlines the small getter the menu's accept calls (the
    // hook takes the next call that gets the same hub and sees the same menu data in rcx), and hands the record table by the
    // mission system itself (the hook passes every argument on untouched, so that is the game's business).
    static const std::vector<Place> pinned={
        {"accept",at::AcceptCall,at::AcceptTarget,at::AcceptPad,{0x48,0x83,0xec,0x28,0xe8,0xa7,0x80,0xf9}},
        {"blackboard",at::BlackboardCall,at::BlackboardTarget,at::BlackboardPad,{0x40,0x53,0x56,0x57,0x48,0x83,0xec,0x20}},
        {"script",at::ScriptCall,at::ScriptTarget,at::ScriptPad,{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83}},
        {"start",at::StartCall,at::StartTarget,at::StartPad,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57}}};
    static const std::vector<Place> xboxPlaces={
        {"accept",at::XboxAcceptCall,at::XboxAcceptTarget,at::XboxAcceptPad,{0x48,0x81,0xec,0xe8,0x00,0x00,0x00,0x48}},
        {"blackboard",at::XboxBlackboardCall,at::XboxBlackboardTarget,at::XboxBlackboardPad,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74}},
        {"script",at::XboxScriptCall,at::XboxScriptTarget,at::XboxScriptPad,{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83}},
        {"start",at::XboxStartCall,at::XboxStartTarget,at::XboxStartPad,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57}}};
    return xbox?xboxPlaces:pinned;
}
static uint64_t where(const discovery::Sampler& s,bool xbox,uint64_t v){return xbox?s.base.only({"xbox",v}):uint64_t(s.base+v);}
// "" when the place's call, its target's first bytes and the padding behind are as expected, else why not.
static std::string verifyPlace(const discovery::Sampler& s,const Place& p,bool xbox){
    const std::string name=std::string("replay ")+p.name;
    if(!xbox){
        if(!codepins::differs(s,"replay call",p.call,std::vector<int16_t>{0xe8}).empty())return "a replay call site differs";
        if(!codepins::reaches(s,"replay call",p.call,1,5,p.target).empty())return "a replay call's target differs";
        if(!codepins::differs(s,"replay function",p.target,p.head).empty())return "a replay function differs";
    }else{
        const uint64_t call=where(s,true,p.call),target=where(s,true,p.target);
        if(image::unmapped(call)||image::unmapped(target))return name+" has no place in this build";
        uint8_t c[5]{};
        if(!codepins::read(s,call,c,5)||c[0]!=0xe8)return "a replay call site differs";
        int32_t rel;std::memcpy(&rel,c+1,4);
#ifndef MUTANT_REPLAYHOOKS_XBOX_TARGET
        if(call+5+int64_t(rel)!=target)return "a replay call's target differs";
#endif
        std::vector<uint8_t> got(p.head.size());
        if(!codepins::read(s,target,got.data(),got.size()))return "a replay function differs";
        for(size_t i=0;i<got.size();++i)if(got[i]!=uint8_t(p.head[i]))return "a replay function differs";
    }
    uint8_t pad[12]{};const uint64_t at=where(s,xbox,p.pad);
    if(image::unmapped(at)||!s.read(at,pad,12))return "padding unreadable";
#ifndef MUTANT_REPLAYHOOKS_PAD
    for(auto b:pad)if(b!=0xcc)return "padding in use";
#endif
    return {};
}
std::string verify(const discovery::Sampler& s){
    const bool xbox=xboxBuild(s);
    for(const auto& p:places(xbox))if(auto why=verifyPlace(s,p,xbox);!why.empty())return why;
    return {};
}
#ifdef _WIN32
void install(discovery::Sampler& s){
    if(on.load())return;
    const bool xbox=xboxBuild(s);
    const auto& list=places(xbox);
    Hook hooks[4]={{&acceptFn,reinterpret_cast<void*>(accept)},{&blackboardFn,reinterpret_cast<void*>(blackboard)},
        {&scriptFn,reinterpret_cast<void*>(script)},{&startFn,reinterpret_cast<void*>(start)}};
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    imageBase=s.base;
    std::vector<codepatch::Item> items;
    for(size_t i=0;i<4;++i){
        const uint64_t call=where(s,xbox,list[i].call),target=where(s,xbox,list[i].target),pad=where(s,xbox,list[i].pad);
        *hooks[i].original=reinterpret_cast<Fn>(target);
        const auto to=codepatch::rel32(call+5,pad);if(!to)throw std::runtime_error("code cannot be written");
        items.push_back(codepatch::code("replay stub",pad,codepatch::jump(codepatch::Jump::Rax12,pad,reinterpret_cast<uint64_t>(hooks[i].hook))));
        items.push_back(codepatch::code("replay call",call+1,codepatch::bytesOf(*to)));}
    std::string why;if(!patches.apply(items,why))throw std::runtime_error(why);
    on.store(true);
}
#else
void install(discovery::Sampler&){throw std::runtime_error("the replay hooks need the game");}
#endif
}
