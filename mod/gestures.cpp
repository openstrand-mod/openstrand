#include "gestures.h"
#include "image.h"
#include "controls.h"
#include "codepins.h"
#include "gamelayout.h"
#include <cmath>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <vector>
namespace mod::gestures {
// The three messages the player's message handler (0x27e0750) turns into a gesture request (game_offsets.md "Gestures"):
// 0x26c38479 -> request 7 (the gesture action's sub-state 4, InGameGesture_Type 4); 0x46fe4b26 -> request 6 with the
// argument as its variant (1 -> 1.0, 2 -> 2.0, else 0; sub-state 3, type 3, the variant in Temporary_Float0);
// 0x42b1876c -> request 5 (sub-state 3 without the hold flag; the type it sets is not known statically).
const std::array<Gesture,Count> Table={{
#ifndef MUTANT_GESTURES_TABLE
    {FirstKey+0,0x26c38479u,0,7,4.f,"gesture 1"},
#else
    {FirstKey+0,0x42b1876cu,0,7,4.f,"gesture 1"},
#endif
    {FirstKey+1,0x46fe4b26u,0,6,3.f,"gesture 2"},
    {FirstKey+2,0x46fe4b26u,1,6,3.f,"gesture 3"},
    {FirstKey+3,0x46fe4b26u,2,6,3.f,"gesture 4"},
    {FirstKey+4,0x42b1876cu,0,5,-1.f,"gesture 5"},
}};
const Gesture* forKey(unsigned vk){for(auto& g:Table)if(g.key==vk)return &g;return nullptr;}
int indexOf(const Gesture* g){for(size_t i=0;i<Table.size();++i)if(g==&Table[i])return int(i);return -1;}

namespace {
unsigned boolIndex(const char* name){
    for(unsigned i=0;i<controls::BoolCount;++i)if(controls::BoolNames[i]&&!std::strcmp(controls::BoolNames[i],name))return i;
    return controls::BoolCount;}
unsigned floatIndex(const char* name){
    for(unsigned i=0;i<controls::FloatCount;++i)if(controls::FloatNames[i]&&!std::strcmp(controls::FloatNames[i],name))return i;
    return controls::FloatCount;}
// What the porter is doing that a gesture must not interrupt (or that the gesture action does not start from): riding,
// in the air, down or caught, resting, in a private room, already gesturing, being hit, picking up, using something,
// holding a gun, drinking, playing the harmonica.
const char* const Busy[]={"Is_Vehicle","Is_Dead","Is_Fall","Is_Jump","Is_Drag","Int_Is_GazerCatch","Is_Down_To_Getup","Is_PrivateRoom",
    "Is_InGameGesture","Is_TakeABreak","Is_Slide","Is_Damage","Is_Elude","Is_Tackle","Is_Pickup","Is_Interactive","Is_Levitate",
    "Gun_Hold","Is_Drink","Is_Harmonica"};
}
const char* busy(const std::array<uint8_t,ds::AnimationBoolBytes>& held){
#ifndef MUTANT_GESTURES_BUSY
    for(auto name:Busy){unsigned i=boolIndex(name);if(i<controls::BoolCount&&controls::bit(held,i))return name;}
#else
    (void)held;
#endif
    return nullptr;
}
bool Pacer::accept(uint64_t now){
    while(!sent_.empty()&&(now<sent_.front()||now-sent_.front()>=60000))sent_.pop_front();
#ifndef MUTANT_GESTURES_GAP
    if(!sent_.empty()&&now>=sent_.back()&&now-sent_.back()<MinGapMs)return false;
#endif
#ifndef MUTANT_GESTURES_MINUTE
    if(sent_.size()>=PerMinute)return false;
#endif
    sent_.push_back(now);return true;
}
Decision decide(const Gesture& g,const Situation& s,Pacer& pacer,uint64_t now){
    (void)g;
    if(!s.inPlay)return {false,"not in play"};
#ifndef MUTANT_GESTURES_UNREAD
    if(!s.controlsRead)return {false,"the porter's controls are unreadable"};
#endif
    if(auto why=busy(s.held))return {false,std::string("the porter is busy (")+why+")"};
    if(!pacer.accept(now))return {false,"at most one every 2 s and 10 a minute"};
    return {true,{}};
}
std::optional<Outcome> Watch::sample(const std::array<uint8_t,ds::AnimationBoolBytes>& held,const std::array<float,ds::AnimationFloats>& floats,uint64_t now){
    if(pending_<0)return std::nullopt;
    static const unsigned on=boolIndex("Is_InGameGesture"),type=floatIndex("InGameGesture_Type"),variant=floatIndex("Temporary_Float0");
    const uint64_t after=now>=since_?now-since_:0;
#ifndef MUTANT_GESTURES_WATCH_LATE
    if(after>WatchMs){Outcome o{pending_,false,0,0,after};pending_=-1;return o;}
#endif
    if(on<controls::BoolCount&&controls::bit(held,on)){
        Outcome o{pending_,true,type<controls::FloatCount?floats[type]:0.f,variant<controls::FloatCount?floats[variant]:0.f,after};
        pending_=-1;return o;}
    if(after>=WatchMs){Outcome o{pending_,false,0,0,after};pending_=-1;return o;}
    return std::nullopt;
}
std::optional<float> Seen::feed(uint64_t player,const ds::Animation& a){
    static const unsigned on=boolIndex("Is_InGameGesture"),type=floatIndex("InGameGesture_Type");
    if(on>=controls::BoolCount||type>=controls::FloatCount)return std::nullopt;
    const bool now=controls::bit(a.held,on);bool& was=on_[player];
#ifndef MUTANT_GESTURES_SEEN
    const bool started=(now&&!was)||controls::bit(a.rose,on);
#else
    const bool started=now;
#endif
    was=now;
    if(!started)return std::nullopt;
    return a.floats[type];
}
std::string line(const Outcome& o){
    std::ostringstream s;s<<"GESTURE "<<(o.gesture+1);
    if(o.played)s<<" played after "<<o.afterMs<<" ms: InGameGesture_Type "<<o.type<<", Temporary_Float0 "<<o.variant;
    else s<<" not played within "<<o.afterMs<<" ms (the game did not start its gesture action)";
    return s.str();
}

Api nativeApi(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native gestures API requires Windows");
#else
    // The export's implementation (0x26e7120): (u32 message, i32 arg, float, void*, void*). It finds the local player
    // itself (0x283ec30) after checking the player system global (0x7be7980), and hands the message to the player's
    // handler through 0x2737db0. The handler's three comparisons and the three requests they make are checked too, so
    // the messages mean what the table says.
    const uint64_t system=game::DSPlayerSystem::Slot;
    // The Xbox app's compile (docs/design/xbox.md): the export's body (its export is a jmp to it) finds the local player
    // in the player list itself and has the handler inlined: [entity+0x520] (DSPlayerState), its type tested, then the
    // same dispatch. The dispatch compares the same messages (in edx, not a copy in ebx). Steam's request wrapper
    // (0x273fba0: [action+0x2c0]+0xc8, the 0x1fffff mask, -1.0, the variant) is inlined into each request, which calls the
    // same request function with the same arguments; 1.0 and 2.0 are the same variants.
    static const codepins::Table pins={
        {"gesture send",0x26e7120,{0x40,0x53,0x55,0x56,0x57,0x48,0x83,0xec,0x48,0x48,0x83,0x3d,0x4f,0x08,0x50,0x05,0x00,0x49,0x8b,0xf1,0x48,0x8b,0xac,0x24},
            {{"xbox",{0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x40,0x48,0x83,0x3d,0x69,0x37,0xd3,0x02,0x00,0x49,0x8b,0xe9}}}},
        {"gesture handler",0x2737db0,{0x40,0x53,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x40,0x48,0x8b,0x99,0x20,0x05,0x00,0x00,0x41,0x8b,0xf0,0x48,0x8b,0xac},
            {{"xbox",{0x48,0x8b,0x99,0x20,0x05,0x00,0x00,0x48,0x85,0xdb,0x0f,0x84,0x83,0x00,0x00,0x00,0x48,0x8b,0x03,0x48,0x8b,0xcb,0xff,0x10}}}},   // inlined in the send
        {"gesture dispatch",0x27e0750,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0xb4,0x24,0x80,0x00,0x00,0x00,0x8b,0xda,0xc5,0xf8,0x29,0x74,0x24,0x40,0x48},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x20,0x41,0x56,0x48,0x83,0xec,0x50,0xc5,0xf8,0x29,0x74,0x24,0x40,0x4c,0x8b,0xc9,0xc5,0xf8,0x28,0xf3,0x81,0xfa,0x6c,0x87,0xb1,0x42,0x0f,0x87}}}},
        {"gesture compare 1",0x27e0776,{0x81,0xfa,0x6c,0x87,0xb1,0x42,0x0f,0x87,0x07,0x05,0x00,0x00,0x0f,0x84,0xd2,0x04},   // cmp edx,0x42b1876c
            {{"xbox",{0x81,0xfa,0x6c,0x87,0xb1,0x42,0x0f,0x87,0x95,0x04,0x00,0x00,0x0f,0x84,0x56,0x04,0x00,0x00}}}},
        {"gesture compare 2",0x27e09a2,{0x81,0xfb,0x79,0x84,0xc3,0x26,0x0f,0x84,0x75,0x02,0x00,0x00,0x81,0xfb,0x70,0xcf},   // cmp ebx,0x26c38479
            {{"xbox",{0x81,0xfa,0x79,0x84,0xc3,0x26,0x0f,0x84,0x4b,0x01,0x00,0x00,0x81,0xfa,0x70,0xcf,0xe1,0x31}}}},
        {"gesture compare 3",0x27e0cb9,{0x81,0xfb,0x26,0x4b,0xfe,0x46,0x74,0x36,0x81,0xfb,0x7c,0x36,0xe7,0x52,0x0f,0x85},   // cmp ebx,0x46fe4b26
            {{"xbox",{0x81,0xfa,0x26,0x4b,0xfe,0x46,0x74,0x46,0x81,0xfa,0x7c,0x36,0xe7,0x52,0x0f,0x85}}}},
        {"gesture request 7",0x27e0c39,{0x44,0x8b,0x05,0x10,0x05,0x31,0x02,0xba,0x07,0x00,0x00,0x00,0x48,0x8b,0x8f,0x28,0x04,0x00,0x00,0xc5,0xe0,0x57,0xdb,0xe8},   // request 7
            {{"xbox",{0x49,0x8b,0x89,0x28,0x04,0x00,0x00,0xba,0x07,0x00,0x00,0x00,0xc5,0xfa,0x10,0x0d,0x63,0x11,0xd5,0x01,0x44,0x8b,0x0d,0x1c,0x2a,0x74,0x02,0xc5,0xf8,0x57,0xc0}}}},
        {"gesture request 5",0x27e0c5a,{0x48,0x8b,0x89,0x28,0x04,0x00,0x00,0x41,0x83,0xf8,0x01,0x44,0x8b,0x05,0xe4,0x04,0x31,0x02,0xba,0x05,0x00,0x00,0x00,0x0f,0x85,0xca,0x00,0x00,0x00,0xc5,0xfa,0x10},   // request 5
            {{"xbox",{0x48,0x8b,0x89,0x28,0x04,0x00,0x00,0x41,0x83,0xf8,0x01,0xc5,0xfa,0x10,0x0d,0x11,0x11,0xd5,0x01,0x44,0x8b,0x0d,0xca,0x29,0x74,0x02,0xba,0x05,0x00,0x00,0x00,
                0x4c,0x8b,0x81,0xc0,0x02,0x00,0x00,0x0f,0x85,0xd4,0x00,0x00,0x00}}}},
        {"gesture request 6",0x27e0cf7,{0x48,0x8b,0x89,0x28,0x04,0x00,0x00,0xba,0x06,0x00,0x00,0x00,0x41,0x83,0xf8,0x01,0x75,0x19,0xc5,0xfa,0x10,0x1d,0x83,0x72,0x3a,0x01,0x44,0x8b,0x05,0x38,0x04,0x31,0x02},   // request 6
            {{"xbox",{0x48,0x8b,0x89,0x28,0x04,0x00,0x00,0xba,0x06,0x00,0x00,0x00,0x44,0x8b,0x0d,0x1a,0x29,0x74,0x02,0xc5,0xfa,0x10,0x0d,0x52,0x10,0xd5,0x01,0x41,0x83,0xf8,0x01,0x75,0x11,
                0x4c,0x8b,0x81,0xc0,0x02}}}},
    };
    static codepins::Once checked;checked.require(s,pins,"gestures functions");
    using SendFn=void(*)(uint32_t,int32_t,float,void*,void*);
    auto fn=reinterpret_cast<SendFn>(s.base+pins[0].rva);auto* sp=&s;const uint64_t global=s.base+system;
    Api a;
    a.send=[fn,sp,global](uint32_t message,int32_t arg){
        bool known=false;for(auto& g:Table)known=known||(g.message==message&&g.arg==arg);
        uint64_t players=0;if(!known||!sp->read(global,&players,8)||!players)return false;
        fn(message,arg,0.f,nullptr,nullptr);return true;};
    return a;
#endif
}
}
