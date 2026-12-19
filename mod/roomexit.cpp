#include "roomexit.h"
#include "codepins.h"
#include "image.h"
#include "localplayer.h"
#include <array>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <vector>
#include <sstream>
#ifdef _WIN32
// windows.h defines `near`, which this file uses as a name: declare the three lock calls the Xbox dispatch makes.
extern "C" {
__declspec(dllimport) int __stdcall TryEnterCriticalSection(void*);
__declspec(dllimport) void __stdcall EnterCriticalSection(void*);
__declspec(dllimport) void __stdcall LeaveCriticalSection(void*);
}
#endif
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
// Xbox build: the prepare, dispatch and clear-Stay functions are inlined into their callers there, so their own bytes do not
// exist; the code the mod reproduces is pinned at its real places instead (the helpers dispatch calls, the flag clearer
// clear-Stay calls, and the prepare inline).
const std::vector<mod::codepins::Pin>& xboxHelpers(){
    static const std::vector<mod::codepins::Pin> v={
        {"room exit dispatch ready",ReadyHelper,{},{{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1,-1}}}},
        {"room exit dispatch queued",QueuedHelper,{},{{"xbox",{0x48,0x83,0xec,0x58,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x40}}}},
        {"room exit flag clearer",FlagClearer,{},{{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x59,0x20}}}}};
    return v;
}
const std::vector<mod::codepins::OnlyPin>& xboxPrepareInline(){
    static const std::vector<mod::codepins::OnlyPin> v={{"room exit prepare inline",{"xbox",XboxPrepareInline},
        {0x80,0x78,0x4f,0x00,0x74,0x04,0xc6,0x40,0x4f,0x00,0xc6,0x40,0x4e,0x01}}};
    return v;
}
const mod::codepins::Table& nativePins(){
    // The Xbox build inlines Prepare, Dispatch and ClearStay (xboxHelpers, xboxPrepareInline check that code): absent there by design.
    static const mod::codepins::Table t{
        {"room exit prepare",Prepare,{0x80,0x79,0x4f,0,0x74,8,0x84,0xd2,0x74,4,0xc6,0x41,0x4f,0,0x88,0x51,0x4e,0x84,0xd2,0x75,4,0xc6,0x41,0x4f,1,0xc3},{{"xbox",{}}}},
        {"room exit dispatch",Dispatch,{0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xfa,0x48,0x8b,0xf1},{{"xbox",{}}}},
        {"room exit handler (both)",RoomHandler,{0x48,0x83,0xec,0x48,0x48,0x8b,0x81,0x80,0,0,0,0x48,0x85,0xc0},
            {{"xbox",{0x48,0x83,0xec,0x38,0x48,0x8b,0x81,0x80,0,0,0,0x4c,0x8b,0xda}}}},
        {"room exit clear stay",ClearStay,{0x48,0x8b,0x0d,0x31,0xb0,0x83,4,0x84,0xd2,0x74,0x27},{{"xbox",{}}}},
        {"room exit replay classifier (both)",ReplayClassifier,{0x48,0x81,0xf9,0xa0,0x50,0,0,0x77,0x47,0x0f,0x84,0x82,0,0,0}}};
    return t;
}
bool signatures(const discovery::Sampler& s,mod::ImageBase base){
    (void)base;   // the sampler's own image (codepins.h): on a mapped build a moved rip displacement is the same code
#ifndef MUTANT_ROOMEXIT_XBOX_AS_PINNED
    const bool xbox=mod::codepins::buildName(s)=="xbox";
#else
    const bool xbox=false;
#endif
    if(xbox){
        for(const auto& p:xboxHelpers())if(!mod::codepins::compare(s,p).empty())return false;
        for(const auto& p:xboxPrepareInline())if(!mod::codepins::compare(s,p).empty())return false;
        for(const auto& p:nativePins()){
            if(std::string(p.name).find("(both)")==std::string::npos)continue;
            if(!mod::codepins::differs(s,p).empty())return false;}
        return true;
    }
    // Prepare's entire function; dispatch and receiver's entry; clear-Stay entry; native replay-id classifier.
    for(const auto& p:nativePins())if(!mod::codepins::differs(s,p).empty())return false;
    return true;
}
}
bool nativeSignaturesOk(const discovery::Sampler& s,mod::ImageBase base){return signatures(s,base);}
bool inBounds(const Vec3& p){
    for(double v:p)if(!std::isfinite(v))return false;
#ifdef MUTANT_ROOMEXIT_BOUNDS
    return true;
#else
    return std::fabs(p[0])<=MaxHorizontal&&std::fabs(p[1])<=MaxHorizontal&&p[2]>=MinHeight&&p[2]<=MaxHeight;
#endif
}
std::optional<Request> parse(const std::string& text,const std::string& stamp){
    std::istringstream in(text);std::string verb;std::vector<std::string> words;
    if(stamp.empty()||!(in>>verb))return std::nullopt;
    for(std::string w;in>>w;)words.push_back(w);
    if(words.empty()||words.back()!=stamp)return std::nullopt;
    words.pop_back();
    Request r;
    if(verb=="roomexit_state"){if(!words.empty())return std::nullopt;r.state=true;return r;}
    if(verb=="roomload"){
        if(words.size()!=1||words[0].empty()||words[0].size()>4||words[0].find_first_not_of("0123456789")!=std::string::npos)return std::nullopt;
        const int n=std::stoi(words[0]),type=n/100,slot=n%100;
#ifndef MUTANT_ROOMEXIT_LOAD_SLOT
        if((type!=1&&type!=2&&type!=4)||slot>22)return std::nullopt;   // ESaveGameType Manual/Quick/Automatic, Slot0..22
#endif
        r.load=n;return r;}
    if(verb!="roomexit")return std::nullopt;
    if(words.empty())return r;
    if(words.size()!=3)return std::nullopt;
    for(size_t i=0;i<3;++i){
        size_t used=0;
        try{r.at[i]=std::stod(words[i],&used);}catch(const std::exception&){return std::nullopt;}
        if(used!=words[i].size())return std::nullopt;
    }
    if(!inBounds(r.at))return std::nullopt;
    r.hasAt=true;return r;
}
std::string restoreGate(const Context& c){
    if(auto why=common(c);!why.empty())return why;
#ifndef MUTANT_ROOMEXIT_RESTORE_WORLD
    if(!c.world||((c.ui.flags|c.ui.next)&(ui::bit(3)|ui::bit(39))))return "arenarestore needs settled open-world gameplay after roomexit";
#endif
    return {};
}
std::string loadGate(const Context& c){
    if(auto why=common(c);!why.empty())return why;
#ifndef MUTANT_ROOMEXIT_LOAD_ROOM
    if(!(c.ui.flags&ui::bit(3))||!(c.ui.next&ui::bit(3))||!(c.ui.flags&ui::bit(39))||!(c.ui.next&ui::bit(39)))
        return "PrivateRoom and StayPrivateRoom must be present now and next frame (in the world: puppet.story load)";
#endif
#ifndef MUTANT_ROOMEXIT_LOAD_ARENA
    if(c.arenaListed)return "a restored or borrowed territory is still listed; a load takes a held arena dormant only (arenadrop or catcherfar_drop 0 first)";
#endif
#ifndef MUTANT_ROOMEXIT_LOAD_SAVING
    if(c.saving)return "the save system is unread or busy (a save or a load is under way), or no game runs";
#endif
    return {};
}
bool request(const discovery::Sampler& s,mod::ImageBase base,const Context& c,const Api& api,const Log& log){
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
#ifndef MUTANT_ROOMEXIT_DESTINATION
    // The event alone leaves the porter at the room's physical place, under the map (live re4, re5: he died there twice).
    if(!c.hasDestination)return refuse("no destination: the room's facility is not recorded or not found; give roomexit X Y Z");
#endif
    if(c.hasDestination&&!inBounds(c.destination))return refuse("the destination is not finite or outside the map's bounds");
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
    uint64_t player=0,entity=0,controls=0,control=0,table=0;uint8_t controlFlags=0;
    const auto local=localplayer::resolve(s);
    if(!local.list)return refuse("local player list unreadable");
    player=local.record;
    if(!player||!local.entity||!read(s,local.entity+0x330,entity)||entity<0x20)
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
Facility roomFacility(const discovery::Sampler& s,mod::ImageBase base){
    Facility f;uint64_t player=0,manager=0,list=0;int32_t count=0;
    if(!read(s,base+PlayerSlot,player)||!player||!read(s,player+RoomFacilityId,f.id)||!read(s,player+RoomFacilityHandle,f.handle))return f;
    f.recorded=f.id!=0xffffffff;
    if(!f.recorded)return f;
    if(!read(s,base+FacilityManagerSlot,manager)||!manager||!read(s,manager+FacilityCount,count)||count<=0||count>MaxFacilities||
       !read(s,manager+FacilityArray,list)||!list)return f;
    for(int32_t i=0;i<count;++i){
        uint64_t object=0;uint32_t id=0;
        if(!read(s,list+uint64_t(i)*8,object)||!object||!read(s,object+FacilityId,id))return f;
#ifndef MUTANT_ROOMEXIT_FACILITY
        if(id!=f.id)continue;
#endif
        Vec3 at{};
        if(!read(s,object+FacilityPosition,at)||!read(s,object+FacilityType,f.type)||!read(s,object+FacilityArea,f.area)||!inBounds(at))return f;
        f.object=object;f.at=at;f.found=true;return f;
    }
    return f;
}
namespace {
// zlib crc32(0, id, 4): 0x1975790 hashes the four bytes of the id exactly as they are in memory.
uint32_t crc32(const void* data,size_t n){
    const uint8_t* p=static_cast<const uint8_t*>(data);
    uint32_t c=0xffffffffu;
    for(size_t i=0;i<n;++i){
        c^=p[i];
        for(int k=0;k<8;++k)c=(c>>1)^(0xedb88320u&uint32_t(0u-uint32_t(c&1u)));
    }
    return ~c;
}
// 0x1975790: the construction manager's id hash. -1 on a miss; `readable` false when its structures are not.
int64_t hashIndex(const discovery::Sampler& s,uint64_t manager,uint32_t id,uint64_t& table,bool& readable){
    readable=false;table=0;
    if(!s.read(manager+HashTableOffset,&table,8))return -1;
    if(!table){readable=true;return -1;}
    uint32_t capacity=0;
    if(!s.read(manager+HashMaskOffset,&capacity,4)||capacity<2||capacity>uint32_t(MaxHashBuckets))return -1;
    readable=true;
    const uint32_t mask=capacity-1u;
    const uint32_t hash=crc32(&id,sizeof id)|0x80000000u;
    const uint32_t start=hash&mask;
    uint32_t at=start,word=0;
    for(uint32_t steps=0;steps<capacity;++steps){
        if(!s.read(table+uint64_t(at)*HashStride,&word,4)){readable=false;return -1;}
        if(word&&int32_t(start)<int32_t(word&mask)){
            at=(at+1)&mask;
            if(at==start)return -1;
            continue;
        }
        break;
    }
    if(!word)return -1;
    for(uint32_t steps=0;steps<capacity;++steps){
        if(int32_t(start)<int32_t(word&mask))return -1;
        if(word==hash){
            uint32_t key=0;
            if(!s.read(table+uint64_t(at)*HashStride+HashKeyOffset,&key,4)){readable=false;return -1;}
            if(key==id)return int64_t(at);
        }
        at=(at+1)&mask;
        if(at==start)return -1;
        if(!s.read(table+uint64_t(at)*HashStride,&word,4)){readable=false;return -1;}
        if(!word)return -1;
    }
    return -1;
}
}
RoomRecord roomRecord(const discovery::Sampler& s,mod::ImageBase base){
    RoomRecord r;uint64_t manager=0,player=0;
    if(read(s,base+PlayerSlot,player)&&player&&read(s,player+RoomFacilityId,r.id)){
        r.recorded=r.id!=0xffffffff;
    }else{
        r.id=0xffffffff;
    }
    if(r.recorded&&read(s,base+FacilityManagerSlot,manager)&&manager){
        uint64_t table=0;int64_t hit=hashIndex(s,manager,r.id,table,r.hash_readable);
#ifdef MUTANT_ROOMEXIT_RECORD_HASH
        hit=-1;   // pretend the id hash missed so only the list scan can find the record
#endif
#ifdef MUTANT_ROOMEXIT_RECORD_UNKNOWN_HASH
        r.hash_readable=true;
#endif
        if(hit>=0){
            r.lookup="hash";
            // The native lookup returns this value even when it is zero: no list fallback after a hash hit.
            if(read(s,table+uint64_t(hit)*HashStride+HashValueOffset,r.object))r.found=r.object!=0;
        }else if(r.hash_readable){
            r.lookup="array";
            int32_t count=0;uint64_t list=0;
            if(read(s,manager+FacilityCount,count)&&count>0&&count<=MaxFacilities&&
               read(s,manager+FacilityArray,list)&&list){
                for(int32_t i=0;i<count;++i){
                    uint64_t object=0;uint32_t id=0;
                    if(!read(s,list+uint64_t(i)*8,object)||!object||!read(s,object+FacilityId,id))break;
                    if(id==r.id){r.object=object;r.found=true;break;}
                }
            }
        }
    }
    if(r.found){
        r.object_id_readable=read(s,r.object+FacilityId,r.object_id);
        r.id_matches=r.object_id_readable&&r.object_id==r.id;
#ifdef MUTANT_ROOMEXIT_RECORD_UNKNOWN_ID
        if(!r.object_id_readable)r.id_matches=true;
#endif
        r.flags_readable=read(s,r.object+RoomFlagsOffset,r.flags);
#ifdef MUTANT_ROOMEXIT_RECORD_WAKE
        r.flags_readable=true;r.wake_bit=true;   // never observe a clear wake bit
#else
        if(r.flags_readable)r.wake_bit=(r.flags&WakeBit)!=0;
#endif
    }
    uint64_t flow=0,modes=0;
    if(read(s,base+FlowSlot,flow)&&flow&&read(s,flow+ModeTableOffset,modes)&&modes&&
       read(s,modes+Mode1EntryOffset,r.mode)&&r.mode){
        if(read(s,r.mode+ModeActiveOffset,r.mode_active))r.mode_readable=true;
        r.mode1_active=r.mode_readable&&(r.mode_active&1)!=0;
        r.state_readable=read(s,r.mode+ModeStateOffset,r.mode_state);
    }
    return r;
}
namespace {
// 0x2414450: the node and every child at state 3. -1 unreadable, 0 not yet, 1 loaded.
int treeLoaded(const discovery::Sampler& s,uint64_t node,unsigned depth,unsigned& budget){
    if(!node||depth>MaxTreeDepth||!budget)return -1;
    --budget;
    uint8_t stateByte=0;int32_t count=0;uint64_t children=0;
    if(!read(s,node+TreeState,stateByte))return -1;
    if(stateByte!=3)return 0;
    if(!read(s,node+TreeChildren,count)||count<0||count>int32_t(MaxTreeNodes))return -1;
    if(!count)return 1;
    if(!read(s,node+TreeChildArray,children)||!children)return -1;
    for(int32_t i=0;i<count;++i){
        uint64_t child=0;if(!read(s,children+uint64_t(i)*8,child))return -1;
        if(const int r=treeLoaded(s,child,depth+1,budget);r!=1)return r;
    }
    return 1;
}
uint64_t sceneRoot(const discovery::Sampler& s,mod::ImageBase base){
    uint64_t scene=0,holder=0,data=0,root=0;int32_t count=0;
    if(!read(s,base+SceneSlot,scene)||!scene||!read(s,scene+0x28,holder)||!holder||!read(s,holder+0x30,count)||count<1||
       !read(s,holder+0x38,data)||!data||!read(s,data,root))return 0;
    return root;
}
}
LandLook landLook(const discovery::Sampler& s,mod::ImageBase base){
    LandLook l;uint64_t flow=0,flags=0,player=0;uint8_t busy=0;
    if(!read(s,base+FlowSlot,flow)||!flow||!read(s,flow+0x58,flags)||!read(s,base+PlayerSlot,player)||!player||
       !read(s,player+PlayerBusy,busy))return l;
    const uint64_t root=sceneRoot(s,base);unsigned budget=MaxTreeNodes;
    const int tree=treeLoaded(s,root,0,budget);
    if(tree<0)return l;
    l.readable=true;l.room=(flags&ui::bit(25))!=0;l.busy=(busy&4)!=0;l.loaded=tree==1;
    return l;
}
Landing::Step Landing::step(const LandLook& l,const ui::State& u,uint64_t now){
    if(fired_){
        if(!reportAt_)return Step::Off;
        if(now<reportAt_||!u.flagsKnown||((u.flags|u.next)&ui::LoadingMask))return Step::Wait;
        reportAt_=0;fired_=false;return Step::Report;
    }
    if(!until_)return Step::Off;
#ifndef MUTANT_ROOMEXIT_LAND_EXPIRE
    if(now>=until_){until_=0;return Step::Expired;}
#endif
    // The game's own wait (0x33e64be .. 0x33e6520), and nothing while the UI still shows the room, a load, a death or
    // a Game Over: a dead porter is not moved.
    bool ready=l.readable;
#ifndef MUTANT_ROOMEXIT_LAND_ROOM
    ready=ready&&!l.room;
#endif
#ifndef MUTANT_ROOMEXIT_LAND_BUSY
    ready=ready&&!l.busy;
#endif
#ifndef MUTANT_ROOMEXIT_LAND_LOADED
    ready=ready&&l.loaded;
#endif
#ifndef MUTANT_ROOMEXIT_LAND_UI
    ready=ready&&u.flagsKnown&&!((u.flags|u.next)&(ui::bit(3)|ui::bit(39)|ui::LoadingMask|ui::bit(13)|ui::bit(42)|ui::bit(43)));
#endif
    if(!ready)return Step::Wait;
#ifndef MUTANT_ROOMEXIT_LAND_ONCE
    until_=0;fired_=true;
#endif
    reportAt_=now+LandReportMs;
    return Step::Fire;
}
Arrival arrival(const Vec3& asked,const Vec3& porter){
    Arrival a;a.flat=std::hypot(porter[0]-asked[0],porter[1]-asked[1]);a.up=porter[2]-asked[2];
    a.near=a.flat<=LandNearMetres;
#ifndef MUTANT_ROOMEXIT_LAND_LIFT
    a.lifted=a.up>LandLiftMetres;
#endif
    return a;
}
std::string describe(const Arrival& a,const Vec3& p){
    std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);
    o<<"ROOMEXIT landed: porter at "<<p[0]<<","<<p[1]<<","<<p[2]<<", "<<a.flat<<" m from the destination, "<<(a.up>=0?"+":"")<<a.up<<" m in height: "
     <<(!a.near?"NOT at the destination":a.lifted?"NOT on the ground (lifted or hanging)":std::fabs(a.up)>LandLiftMetres?"below the asked height (ground placement or a fall)":"at the destination")<<"\n";
    return o.str();
}
void state(const discovery::Sampler& s,mod::ImageBase base,const ui::State& u,const Log& log){
    auto value=[&](uint64_t at,unsigned size)->std::string{
        if(!at)return "?";
        uint64_t v=0;if(!s.read(at,&v,size))return "?";
        return hex(v);};
    auto pointer=[&](uint64_t at)->uint64_t{uint64_t v=0;return at&&s.read(at,&v,8)?v:0;};
    log("ROOMEXIT state: "+ui::describe(u)+"\n");
    const uint64_t flow=pointer(base+FlowSlot),nodes=flow?pointer(flow+0x10):0,room=nodes?pointer(nodes+8):0;
    log("ROOMEXIT state flow "+hex(flow)+": modes (GF+0x58) "+value(flow?flow+0x58:0,8)+" (bit 25 room, bit 0 terminal), latches "+value(flow?flow+0x4e:0,1)+"/"+value(flow?flow+0x4f:0,1)
        +", blackboard "+value(flow?flow+0x8c:0,1)+"; room listener "+hex(room)+" active "+value(room?room+0x14:0,4)+", state "+value(room?room+0xac:0,4)
        +", pending "+value(room?room+0xb4:0,4)+", step "+value(room?room+0x8c:0,4)+", exit flags "+value(room?room+0x90:0,4)+"\n");
    const uint64_t global=pointer(base+PlayerSlot);
    const Facility f=roomFacility(s,base);
    {std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);
        o<<"ROOMEXIT state room facility: id (P+0xfeb0) "<<value(global?global+RoomFacilityId:0,4)<<", actor handle (P+0xfeb4) "<<value(global?global+RoomFacilityHandle:0,4);
        if(f.found)o<<", object "<<hex(f.object)<<" type "<<unsigned(f.type)<<" area "<<f.area<<" at "<<f.at[0]<<","<<f.at[1]<<","<<f.at[2]<<" (roomexit's destination without X Y Z)";
        else o<<(f.recorded?", NOT in the construction list":", none recorded")<<" (roomexit needs X Y Z)";
        log(o.str()+"\n");}
    {const RoomRecord r=roomRecord(s,base);std::ostringstream o;
        o<<"ROOMEXIT state room record: id (P+0xfeb0) "<<(r.recorded?hex(r.id):hex(uint64_t(0xffffffff)))
         <<", lookup "<<r.lookup<<", object "<<(r.found?hex(r.object):"none")
         <<(r.object_id_readable?" (id "+hex(r.object_id)+")":std::string())
         <<", flags (+0xa8) "<<(r.flags_readable?hex(r.flags):"?")
         <<", wake bit "<<(!r.flags_readable?"?":r.wake_bit?"1":"0")
         <<", private-room mode (GF+0x10[1]) "<<(r.mode?hex(r.mode):"?")
         <<", active "<<(r.mode_readable?hex(r.mode_active):"?")
         <<", state (+0x70) "<<(r.state_readable?hex(r.mode_state):"?");
        log(o.str()+"\n");}
    log("ROOMEXIT state player data "+hex(global)+": busy (P+0x206d3) "+value(global?global+PlayerBusy:0,1)+" (bit 2 holds the game's own landing), +0x560e "
        +value(global?global+0x560e:0,1)+", +0x560f "+value(global?global+0x560f:0,2)+", +0x10380 "+value(global?global+0x10380:0,1)+", model table (P+0x207c8) "+value(global?global+0x207c8:0,8)+"\n");
    // The local player record (index 0), its entity (+0x70) and the object that holds its control states.
    const auto local=localplayer::resolve(s);
    const uint64_t player=local.record,entity=local.entity;uint64_t holder=entity?pointer(entity+0x330):0;if(holder>=0x20)holder-=0x20;else holder=0;
    const uint64_t controls=holder?pointer(holder+0x5370):0,control5=controls?pointer(controls+5*8):0;
    {std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);
        o<<"ROOMEXIT state porter: player "<<hex(player)<<" entity "<<hex(entity)<<", room/terminal flag (entity+0x322) "<<value(entity?entity+0x322:0,1)
         <<", teleport mode (player+0x16c) "<<value(player?player+0x16c:0,4)<<", control state index (+0x54b8) "<<value(holder?holder+0x54b8:0,4)
         <<", room control (controls[5]) "<<hex(control5)<<" +8 "<<value(control5?control5+8:0,1)<<" +0x164 "<<value(control5?control5+0x164:0,1);
        Vec3 at{};
        if(entity&&s.read(entity+0xc8,at.data(),24))o<<", at "<<at[0]<<","<<at[1]<<","<<at[2];else o<<", position ?";
        log(o.str()+"\n");}
    const uint64_t streaming=pointer(base+0x7ae90e8),root=sceneRoot(s,base);
    const LandLook l=landLook(s,base);
    log("ROOMEXIT state world: streaming "+hex(streaming)+" area (+0x48) "+value(streaming?streaming+0x48:0,2)+", +0x98 "+value(streaming?streaming+0x98:0,1)
        +", +0xa0 "+value(streaming?streaming+0xa0:0,4)+"; scene tree root "+hex(root)+" state (+0x2e8) "+value(root?root+TreeState:0,1)+", children "+value(root?root+TreeChildren:0,4)
        +"; the landing would "+(!l.readable?"wait: state unreadable":l.room?"wait: room mode still on":l.busy?"wait: player busy bit":!l.loaded?"wait: scene tree not loaded":"fire")+"\n");
}
// The inlined prepare: with the release latch set it clears it when the hold is raised, stores the hold, and sets the release
// latch when the hold is dropped (the pinned function's body, and the inline bytes at their own place).
void xboxPrepare(uint8_t* flow,bool hold){
#ifndef MUTANT_ROOMEXIT_XBOX_PREPARE
    if(!hold)throw std::runtime_error("roomexit drops the hold only inside the game's own code on this build");
#endif
    if(flow[0x4f]&&hold)flow[0x4f]=0;
    flow[0x4e]=hold?1:0;
    if(!hold)flow[0x4f]=1;
}
bool xboxEventQueued(const Event* e){
#ifndef MUTANT_ROOMEXIT_XBOX_QUEUE
    return e->delivery>1;
#else
    return e->delivery>0;
#endif
}
Api native(mod::ImageBase base){
    Api a;
#ifdef _WIN32
    if((base.map()&&base.map()->name&&std::string(base.map()->name)=="xbox")){
        // Prepare, Dispatch and ClearStay are inlined there: the same writes and the helpers they call, made here (xboxHelpers).
        a.prepare=[](uint64_t g,bool v){xboxPrepare(reinterpret_cast<uint8_t*>(g),v);};
        a.dispatch=[base](uint64_t r,const Event& e,bool v){
            if(!v)return;
            void* lock=reinterpret_cast<void*>(r+DispatchLock);
            if(!TryEnterCriticalSection(lock))EnterCriticalSection(lock);
            reinterpret_cast<void(*)(uint64_t,const Event*)>(base+(xboxEventQueued(&e)?QueuedHelper:ReadyHelper))(r,&e);
            LeaveCriticalSection(lock);};
        a.clearStay=[base](uint64_t,bool v){
            if(v)throw std::runtime_error("roomexit sets Stay only inside the game's own code on this build");
            reinterpret_cast<void(*)(uint64_t,uint64_t)>(base+FlagClearer)(*reinterpret_cast<uint64_t*>(base+game::DSGameState::Slot),0x8000000000ULL);};
    }else{
    a.prepare=[base](uint64_t g,bool v){reinterpret_cast<void(*)(uint64_t,bool)>(base+Prepare)(g,v);};
    a.dispatch=[base](uint64_t r,const Event& e,bool v){reinterpret_cast<void(*)(uint64_t,const Event*,bool)>(base+Dispatch)(r,&e,v);};
    a.clearStay=[base](uint64_t r,bool v){reinterpret_cast<void(*)(uint64_t,bool)>(base+ClearStay)(r,v);};
    }
    a.poke=[](uint64_t at,const void* data,size_t n){std::memcpy(reinterpret_cast<void*>(at),data,n);};
    a.replayId=[base](uint64_t id){return reinterpret_cast<bool(*)(uint64_t)>(base+0x33cb020)(id);};
#else
    (void)base;
    throw std::runtime_error("roomexit natives require Windows");
#endif
    return a;
}
}
