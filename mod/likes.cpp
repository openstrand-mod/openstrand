#include "likes.h"
#include "image.h"
#include "codepins.h"
#include <stdexcept>
#include <vector>
namespace mod::likes {
ds::CargoEvent encode(uint32_t count,uint32_t serial){
    ds::CargoEvent e;e.type=WireType;e.item=count;e.ref=serial;return e;
}
std::optional<uint32_t> decode(const ds::CargoEvent& e){
    if(e.type!=WireType||e.ref>>32||e.item==0||e.item>MaxPerEvent)return std::nullopt;
    return e.item;
}
std::optional<ds::CargoEvent> Sender::press(uint64_t now,bool connected){
    if(!connected)return std::nullopt;
#ifndef MUTANT_LIKES_GAP
    if(sent_&&now>=last_&&now-last_<MinGapMs)return std::nullopt;
#endif
    sent_=true;last_=now;return encode(1,++serial_);
}
bool Receiver::accept(uint64_t now){
    while(!given_.empty()&&(now<given_.front()||now-given_.front()>=60000))given_.pop_front();
    if(!given_.empty()&&now>=given_.back()&&now-given_.back()<MinGapMs)return false;
#ifndef MUTANT_LIKES_CAP
    if(given_.size()>=PerMinute)return false;
#endif
    given_.push_back(now);return true;
}
Api nativeApi(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native likes API requires Windows");
#else
    // DSLikeCommand_sReceiveLike (script entry 0x2e4d770 jumps here): (amount, person, reason). With no person it gives
    // the likes to the local porter through the likes state at 0x7bf83b0 (0x2e138e0), flags 7: the counter popup.
    static const codepins::Table pins={{"likes receive",0x2e4eeb0,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x50,0x41,0x0f,0xb7,0xf8,0x8b,0xd9,0x48,0x85,0xd2,0x74,0x52,0x48,0x8b,0x0d},
        // Xbox app build (0x2fabf50, reached the same way: the "DSLikeCommand_sReceiveLike" binding's jmp thunk 0x2fac6d0): rbx only,
        // a 0x50 frame; the same (amount ecx, person rdx, reason r8w) call. With no person it calls 0x2f7fbe0 (Steam's 0x2e138e0),
        // which reads the likes state (0x54a3e68, the map of 0x7bf83b0) itself. EDSTakeLikeReason Other is 17 in both builds (RTTI).
        {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x50,0x41,0x0f,0xb7,0xd8,0x44,0x8b,0xd9,0x48,0x85,0xd2,0x0f,0x84,-1,-1,-1,-1,0x48,0x8b,0x05,-1,-1,-1,-1}}}}};
    static codepins::Once checked;checked.require(s,pins,"likes function");
    using ReceiveFn=void(*)(int32_t,void*,uint16_t);
    auto receive=reinterpret_cast<ReceiveFn>(s.base+pins[0].rva);const uint64_t state=s.base+0x7bf83b0;auto* sp=&s;
    Api a;
    a.give=[receive,state,sp](uint32_t n){
        uint64_t likes=0;if(!sp->read(state,&likes,8)||!likes||!n||n>MaxPerEvent)return false;
        receive(int32_t(n),nullptr,17);   // reason 17: Other (no person, no connection level, no online record)
        return true;};
    return a;
#endif
}
}
