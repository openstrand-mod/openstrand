#include "online.h"
#include "image.h"
#include "fast_timers.h"
#include "codepins.h"
#include <algorithm>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <vector>
#include "codepatch.h"
namespace mod::online {
bool Requester::tick(uint64_t now,const State& s){
    if(!s.present)return false;
#ifndef MUTANT_ONLINE_ASK_BUSY
    if(s.busy()||s.signedIn())return false;
#endif
#ifndef MUTANT_ONLINE_ASK_FOREVER
    if(asks_>=MaxAsks)return false;
#endif
#ifndef MUTANT_ONLINE_ASK_GAP
    if(asks_&&now>=last_&&now-last_<mod::activeTimers().onlineRequestEveryMs)return false;
#endif
    last_=now;++asks_;return true;
}
bool Resumer::tick(const State& s){
    if(s.signedIn()){signedIn_=true;return false;}
#ifndef MUTANT_ONLINE_RESUME_NEVER_SIGNED
    if(!signedIn_)return false;   // never signed in here: a first sign-in runs its own course
#endif
#ifndef MUTANT_ONLINE_RESUME_ANY_STEP
    if(!s.knocked())return false;
#endif
#ifndef MUTANT_ONLINE_RESUME_FOREVER
    if(resumes_>=MaxResumes)return false;
#endif
    signedIn_=false;++resumes_;return true;   // asked again only after the game reads signed in once more
}
void skipToken(uint8_t* task,const uint8_t* settings){
#ifndef MUTANT_ONLINE_TOKEN_SETTING
    task[TaskOffline]=settings[SettingsOffline];
#endif
#ifndef MUTANT_ONLINE_TOKEN_STEP
    task[TaskStep]=3;
#else
    task[TaskStep]=2;   // the step that waits for Xbox Live's answer
#endif
}
#ifdef _WIN32
namespace {
// The game's string assignment (destination, source), and the replacement for both body functions: the body goes
// through as it is. Same calling convention as the functions it replaces (mode, in, out) -> success.
void(*assignString)(void*,void*)=nullptr;
bool plainBody(int,void* in,void* out){assignString(out,in);return true;}
bool same(discovery::Sampler& s,const codepins::Pin& p){return codepins::differs(s,p).empty();}
// The Xbox build's places (its login task class, vtable 0x45fcde0; the network settings object's pointer).
constexpr image::BuildOnly XboxTokenSlot={"xbox",0x45fce30},XboxSettings={"xbox",0x54a4dc8};
const uint8_t* const* settingsSlot=nullptr;
void withoutToken(uint8_t* task){skipToken(task,*settingsSlot);}
// Both body functions become `mov rax, plainBody; jmp rax`, and on the Xbox build the token step's slot becomes withoutToken,
// all together or not at all. tokenSlot 0: the build has none.
bool redirectBoth(uint64_t a,uint64_t b,uint64_t tokenSlot,uint64_t tokenStep){
    static codepatch::Group group("online plain bodies");
    const uint64_t to=reinterpret_cast<uint64_t>(&plainBody);
    std::vector<codepatch::Item> items{codepatch::code("read body",a,codepatch::jump(codepatch::Jump::Rax12,a,to)),codepatch::code("write body",b,codepatch::jump(codepatch::Jump::Rax12,b,to))};
    if(tokenSlot)items.push_back(codepatch::slot("sign-in token step",tokenSlot,reinterpret_cast<uint64_t>(&withoutToken),tokenStep));
    std::string why;return group.apply(items,why);}
}
#endif
Api nativeApi(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native online API requires Windows");
#else
    // The login task's request function (task, force): what the title menu's OnLogin handler (0x322f830) calls.
    // The Xbox app's build (docs/design/xbox.md) has the same function (DSNetLoginManager, the same task members +0x38,
    // +0x309, +0x30c, +0x318, +0x320) at the map's place, called the same way by its OnLogin handler and its retry; the
    // task slot and the address slot are the map's data places (each read through the same static pointer / holding a
    // pointer to the same address string), the task's state +8, step +0x38 and error +0x2a8 as here.
    const uint64_t requestRva=0x346f690,taskSlot=0x7c16740,addressSlot=0x4dfa130;
    static const codepins::Table pins={{"login request",0x346f690,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x0f,0xb6,0xfa,0x48,0x8b,0x0d,0x39,0x4b,0x7a,0x04,0x48},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x0f,0xb6,0xfa,0x48,0x8b,0x0d,-1,-1,-1,-1,0x48}}}}};
    static codepins::Once checked;checked.require(s,pins,"login request");
    // The address string the sign-in request is built from: a pointer to the characters, with the engine's string
    // header in front (reference count, hash or 0xffffffff for "not computed", length, capacity).
    const char* stock="https://prod-pc-15.wws-gs2.com/auth/ds";
    uint64_t chars=0;char seen[40]={};
    if(!s.read(s.base+addressSlot,&chars,8)||!s.read(chars,seen,std::strlen(stock)+1)||std::strcmp(seen,stock)!=0)throw std::runtime_error("sign-in address string not found");
    // The two functions every gateway body passes through (0x19da0e0 incoming, 0x19da6a0 outgoing; one caller each,
    // always mode 2: base64 of an authenticated cipher under a key in the image) and the string assignment they use.
    // Xbox build: both are compiled for mode 2 only (the mode argument dropped, the body still in rdx and the result in
    // r8; the incoming one, at the map's place, has a second caller, the other receive path; the outgoing one is the
    // other user of the same key's schedule, 0x1a2d2a0, its base64 encoder the pair of this one's): `plainBody` takes the same
    // registers there and ignores rcx. The string assignment is the map's (same code).
    const uint64_t readRva=0x19da0e0,writeRva=0x19da6a0,assignRva=0x190adf0;
    static const codepins::Pin readPin{"online body read",readRva,{0x48,0x89,0x5c,0x24,0x08,0x55,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,0x39,0x6f,0x58,0x03,0x48},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x20,0x56,0x57,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x70,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4}}}};
    static const codepins::Pin writePin{"online body write",writeRva,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x20,0x55,0x57,0x41,0x56,0x48,0x8b,0xec,0x48,0x81,0xec,0x80,0x00,0x00,0x00},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8b,0xec,0x48,0x81,0xec,0x80,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4}}}};
    static const codepins::Pin assignPin{"online string assignment",assignRva,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x39,0x48,0x8b,0xf2,0x48,0x8b,0xd9}};
    if(!same(s,readPin)||!same(s,writePin)||!same(s,assignPin))
        throw std::runtime_error("gateway body functions differ");
    const bool xbox=codepins::buildName(s)=="xbox";
    static const codepins::OnlyPin tokenPin{"sign-in token step",image::BuildOnly{"xbox",0x3a68a70},
        {0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1,-1,
         0x48,0x8b,0xe9,0x0f,0xb6,0x48,0x59,0x88,0x8d,0x30,0x03,0x00,0x00}};
    uint64_t tokenSlot=0,tokenStep=0;
    if(xbox){
        if(auto why=codepins::compare(s,tokenPin);!why.empty())throw std::runtime_error(why);
        tokenSlot=s.base.only(XboxTokenSlot);tokenStep=s.base.only(tokenPin.at);settingsSlot=reinterpret_cast<const uint8_t* const*>(s.base.only(XboxSettings));}
    using RequestFn=void(*)(void*,uint8_t);
    auto request=reinterpret_cast<RequestFn>(s.base+requestRva);auto* sp=&s;const mod::ImageBase base=s.base;
    auto buffer=std::make_shared<std::vector<uint8_t>>();
    Api a;
    a.state=[sp,base,taskSlot]{
        State st;uint64_t task=0;
        if(!sp->read(base+taskSlot,&task,8)||!task)return st;
        uint32_t ts=0,err=0;uint8_t step=0;
        if(!sp->read(task+8,&ts,4)||!sp->read(task+0x38,&step,1)||!sp->read(task+0x2a8,&err,4))return st;
        st.present=true;st.taskState=ts;st.step=step;st.error=err;return st;};
    a.point=[sp,base,addressSlot,buffer](const std::string& url){
        if(url.empty()||url.size()>OnlineAddressMax)return false;
        if(buffer->empty()){
            buffer->assign(16+OnlineAddressMax+1,0);
            uint32_t header[4]={0x1000,0xffffffffu,uint32_t(url.size()),uint32_t(url.size())};
            std::memcpy(buffer->data(),header,16);std::memcpy(buffer->data()+16,url.data(),url.size());}
        uint64_t now=0;if(!sp->read(base+addressSlot,&now,8))return false;
        *reinterpret_cast<uint64_t*>(base+addressSlot)=reinterpret_cast<uint64_t>(buffer->data()+16);
        return true;};
    a.plain=[base,readRva,writeRva,assignRva,tokenSlot,tokenStep]{
        assignString=reinterpret_cast<void(*)(void*,void*)>(base+assignRva);
        return redirectBoth(base+readRva,base+writeRva,tokenSlot,tokenStep);};
    a.resume=[sp,base,taskSlot]{
        uint64_t task=0;uint32_t ts=0;uint8_t step=0;
        if(!sp->read(base+taskSlot,&task,8)||!task||!sp->read(task+8,&ts,4)||!sp->read(task+0x38,&step,1)||ts!=3||step!=3)return false;
        *reinterpret_cast<volatile uint8_t*>(task+0x38)=7;return true;};
    a.request=[sp,base,taskSlot,request]{
        uint64_t task=0;if(!sp->read(base+taskSlot,&task,8)||!task)return false;
        request(reinterpret_cast<void*>(task),0);return true;};
    return a;
#endif
}
}
