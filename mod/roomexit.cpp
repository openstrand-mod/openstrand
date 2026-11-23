#include "roomexit.h"
#include <array>
#include <cstring>
#include <sstream>
#include <stdexcept>
namespace mod::roomexit {
namespace {
template<class T> bool read(const discovery::Sampler& s,uint64_t at,T& v){
    const bool ok=s.read(at,&v,sizeof v);
#ifdef MUTANT_ROOMEXIT_READ
    (void)ok;return true;
#else
    return ok;
#endif
}
std::string hex(uint64_t v){std::ostringstream o;o<<"0x"<<std::hex<<v;return o.str();}
constexpr uint64_t Stop=(ui::StoppingMask&~(ui::bit(3)|ui::bit(39)))|ui::LoadingMask|ui::PausedMask|
    ui::CutsceneMask|ui::MenuMask|ui::bit(15)|ui::bit(17)|ui::bit(24)|ui::bit(26)|ui::bit(30)|ui::bit(37)|ui::bit(42)|ui::bit(43);
std::string common(const Context& c){
#ifndef MUTANT_ROOMEXIT_LAB
    if(!c.enabled)return "needs puppet_probe";
#endif
#ifndef MUTANT_ROOMEXIT_THREAD
    if(!c.thread)return "not on the game thread";
#endif
#ifndef MUTANT_ROOMEXIT_REPLAY
    if(c.replay!=0||c.replayPending)return "a replay runs, is armed, or its state is unknown";
#endif
#ifndef MUTANT_ROOMEXIT_UI
    if(!c.ui.flagsKnown||((c.ui.flags|c.ui.next)&Stop))return "room/world UI is busy or unknown (close figures and menus)";
    // In the room the menu reader finds no menu object (live: "page=unknown"): only a page read as open refuses.
    if(c.ui.menuKnown&&c.ui.page)return "a menu page is open";
#endif
#ifndef MUTANT_ROOMEXIT_RIDING
    if(c.riding)return "riding a vehicle";
#endif
    return {};
}
bool signatures(const discovery::Sampler& s,uint64_t base){
    // Prepare's entire function; dispatch and receiver's entry; clear-Stay entry; native replay-id classifier.
    struct Sig {uint64_t at;std::initializer_list<uint8_t> bytes;};
    for(const auto& x:{Sig{Prepare,{0x80,0x79,0x4f,0,0x74,8,0x84,0xd2,0x74,4,0xc6,0x41,0x4f,0,0x88,0x51,0x4e,0x84,0xd2,0x75,4,0xc6,0x41,0x4f,1,0xc3}},
        Sig{Dispatch,{0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xfa,0x48,0x8b,0xf1}},
        Sig{RoomHandler,{0x48,0x83,0xec,0x48,0x48,0x8b,0x81,0x80,0,0,0,0x48,0x85,0xc0}},
        Sig{ClearStay,{0x48,0x8b,0x0d,0x31,0xb0,0x83,4,0x84,0xd2,0x74,0x27}},
        Sig{0x33cb020,{0x48,0x81,0xf9,0xa0,0x50,0,0,0x77,0x47,0x0f,0x84,0x82,0,0,0}}}){
        std::array<uint8_t,32> b{};
        if(!s.read(base+x.at,b.data(),x.bytes.size())||std::memcmp(b.data(),x.bytes.begin(),x.bytes.size()))return false;
    }
    return true;
}
}
bool parse(const std::string& text,const std::string& stamp){
    std::istringstream in(text);std::string verb,tag,extra;
    return !stamp.empty()&&(in>>verb>>tag)&&verb=="roomexit"&&tag==stamp&&!(in>>extra);
}
std::string restoreGate(const Context& c){
    if(auto why=common(c);!why.empty())return why;
#ifndef MUTANT_ROOMEXIT_RESTORE_WORLD
    if(!c.world||((c.ui.flags|c.ui.next)&(ui::bit(3)|ui::bit(39))))return "arenarestore needs settled open-world gameplay after roomexit";
#endif
    return {};
}
bool request(const discovery::Sampler& s,uint64_t base,const Context& c,const Api& api,const Log& log){
    auto refuse=[&](const std::string& why){log("ROOMEXIT refused: "+why+"\n");return false;};
    log("ROOMEXIT preflight: "+ui::describe(c.ui)+", replay "+std::to_string(c.replay)+
        ", armed "+std::to_string(c.replayPending)+", arena listed "+std::to_string(c.arenaListed)+"\n");
    if(auto why=common(c);!why.empty())return refuse(why);
#ifndef MUTANT_ROOMEXIT_ROOM
    if(!(c.ui.flags&ui::bit(3))||!(c.ui.next&ui::bit(3))||!(c.ui.flags&ui::bit(39))||!(c.ui.next&ui::bit(39)))
        return refuse("PrivateRoom and StayPrivateRoom must be present now and next frame");
#endif
#ifndef MUTANT_ROOMEXIT_ARENA
    if(c.arenaListed)return refuse("a restored or borrowed territory is still listed; keep the arena dormant until the world");
#endif
    if(!api.prepare||!api.dispatch||!api.clearStay||!api.poke||!api.replayId)return refuse("missing native adapter");
#ifndef MUTANT_ROOMEXIT_SIGNATURE
    if(!signatures(s,base))return refuse("native functions differ from the pinned image");
#else
    (void)signatures;
#endif
    uint64_t flow=0,mission=0,receiver=0,context=0,nodes=0,room=0,owner=0,vt=0,handler=0;
    uint64_t flags=0;int32_t count=0;
    if(!read(s,base+FlowSlot,flow)||!flow||!read(s,base+MissionSlot,mission)||!mission||
       !read(s,mission+0x60,receiver)||!receiver||!read(s,mission+8,context)||!context)
        return refuse("game flow or mission receiver/context unavailable");
    std::array<uint8_t,40> dispatchLock{};
    if(!read(s,receiver+0x10a0,dispatchLock))return refuse("mission dispatcher lock unreadable");
    // Dispatch(true) broadcasts through the global flow's list, not the receiver's deferred-event buffer.
    if(!read(s,flow+8,count)||count<2||count>64||!read(s,flow+0x10,nodes)||!nodes||
       !read(s,nodes+8,room)||!room||!read(s,room,vt)||!read(s,room+0x80,owner)||
       !read(s,base+RoomVtable+0x48,handler)||!read(s,flow+0x58,flags))return refuse("room listener unreadable");
#ifndef MUTANT_ROOMEXIT_RECEIVER
    if(vt!=base+RoomVtable||handler!=base+RoomHandler||owner!=flow||!(flags&ui::bit(25)))
        return refuse("room listener identity/owner/mode differs");
#endif
    uint32_t active=0,exitFlags=0,current=0,pending=0,step=0;uint8_t blackboard=0,hold=0,release=0;
    if(!read(s,room+0x14,active)||!read(s,room+0x90,exitFlags)||!read(s,room+0xac,current)||
       !read(s,room+0xb4,pending)||!read(s,room+0x8c,step)||!read(s,flow+0x8c,blackboard)||
       !read(s,flow+0x4e,hold)||!read(s,flow+0x4f,release))return refuse("room state unreadable");
    log("ROOMEXIT listener "+hex(room)+" receiver "+hex(receiver)+", active "+hex(active)+", state "+hex(current)+
        ", pending "+hex(pending)+", step "+hex(step)+", exit flags "+hex(exitFlags)+", blackboard "+std::to_string(blackboard)+
        ", latches "+std::to_string(hold)+"/"+std::to_string(release)+"\n");
#ifndef MUTANT_ROOMEXIT_IDLE
    if(!(active&1)||(active&0xc00)||current!=1||pending!=0xffff||(exitFlags&1)||blackboard)
        return refuse("room listener is not idle in state 1 (or replay blackboard still ready)");
#endif
    // Fact 12 alone misses starts waiting in the mission queues. The three lists hold 16-byte records with u64 id.
    for(uint64_t head:{0x814f0ULL,0x81500ULL,0x81530ULL}){
        int32_t n=0;uint64_t data=0;
        if(!read(s,mission+head,n)||n<0||n>4096||!read(s,mission+head+8,data)||(n&&!data))return refuse("mission queue unreadable");
        for(int32_t i=0;i<n;++i){uint64_t id=0;if(!read(s,data+16*uint64_t(i),id))return refuse("mission queue entry unreadable");
#ifndef MUTANT_ROOMEXIT_QUEUED
            if(api.replayId(id))return refuse("boss replay still running/queued: "+std::to_string(id));
#else
            (void)id;
#endif
        }
    }
    // 0x283ebe0 -> local entity; 0x2698090(entity,5) -> controls array[5]. Read rather than call unchecked getters.
    uint64_t players=0,player=0,entity=0,controls=0,control=0,table=0,list=0;uint8_t controlFlags=0;
    int32_t playersCount=0;
    if(!read(s,base+0x7bc7568,players)||!players||!read(s,players+0x38,playersCount)||playersCount<1||playersCount>16||
       !read(s,players+0x40,list)||!list)return refuse("local player list unreadable");
    for(int32_t i=0;i<playersCount;++i){uint64_t p=0;int32_t index=-1;
        if(!read(s,list+uint64_t(i)*8,p)||!p||!read(s,p+0x88,index))return refuse("local player record unreadable");
        if(index==0){player=p;break;}}
    if(!player||!read(s,player+0x70,entity)||!entity||!read(s,entity+0x330,entity)||entity<0x20)
        return refuse("local porter entity unavailable");
    entity-=0x20;
    if(!read(s,entity+0x5370,controls)||!controls||!read(s,controls+5*8,control)||!control||
       !read(s,control+8,controlFlags)||!read(s,base+PlayerSlot,player)||!player||!read(s,player+0x207c8,table))
        return refuse("porter controls/model state unreadable");
    log("ROOMEXIT porter "+hex(entity)+", control5 "+hex(control)+", flags "+hex(controlFlags)+", model table "+hex(table)+"\n");
    // All fallible reads and guards precede mutation. An acknowledged event is allowed to finish in the engine.
#ifndef MUTANT_ROOMEXIT_CONTROL
    const uint8_t prepared=controlFlags|4;api.poke(control+8,&prepared,1);
#endif
    uint8_t preparedControl=0;
    if(!read(s,control+8,preparedControl)||preparedControl!=uint8_t(controlFlags|4))
        return refuse("porter control preparation not observed; event not sent");
#ifndef MUTANT_ROOMEXIT_ORDER
    api.prepare(flow,true);
#endif
    uint8_t preparedHold=0,preparedRelease=0;
#ifndef MUTANT_ROOMEXIT_PREPARED
    if(!read(s,flow+0x4e,preparedHold)||!read(s,flow+0x4f,preparedRelease)||preparedHold!=1||preparedRelease!=0)
        return refuse("preparation did not latch 1/0; event not sent (no retry)");
#endif
    Event event;
#ifdef MUTANT_ROOMEXIT_LAYOUT
    event.delivery=1;event.source=0;
#endif
    api.dispatch(receiver,event,true);
    uint32_t afterFlags=0,afterPending=0,afterStep=0;
#ifndef MUTANT_ROOMEXIT_ACK
    if(!read(s,room+0x90,afterFlags)||!(afterFlags&1)||!read(s,room+0xb4,afterPending)||afterPending!=2||
       !read(s,room+0x8c,afterStep)||afterStep!=0)return refuse("native listener did not acknowledge exit state 2; no retry");
#endif
#ifndef MUTANT_ROOMEXIT_STAY
    api.clearStay(context,false);
#endif
    log("ROOMEXIT accepted: native listener scheduled state 2; StayPrivateRoom clear requested; world arrival unknown\n");
    return true;
}
Api native(uint64_t base){
    Api a;
#ifdef _WIN32
    a.prepare=[base](uint64_t g,bool v){reinterpret_cast<void(*)(uint64_t,bool)>(base+Prepare)(g,v);};
    a.dispatch=[base](uint64_t r,const Event& e,bool v){reinterpret_cast<void(*)(uint64_t,const Event*,bool)>(base+Dispatch)(r,&e,v);};
    a.clearStay=[base](uint64_t r,bool v){reinterpret_cast<void(*)(uint64_t,bool)>(base+ClearStay)(r,v);};
    a.poke=[](uint64_t at,const void* data,size_t n){std::memcpy(reinterpret_cast<void*>(at),data,n);};
    a.replayId=[base](uint64_t id){return reinterpret_cast<bool(*)(uint64_t)>(base+0x33cb020)(id);};
#else
    (void)base;
    throw std::runtime_error("roomexit natives require Windows");
#endif
    return a;
}
}
