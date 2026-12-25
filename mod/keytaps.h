#pragma once
// A key or a mouse button pressed and let go between two looks at it. The mod looks about every 55 ms, and while files come in the next look
// can be 280 ms later: a short press fell in between and nothing came of it (live 2026-12-26: the first Tab of the first flight). The
// window's messages tell of every press, so one that no look saw counts once, at the next look. Pure: the caller hands over what the messages
// say (Queue, in the window's thread) and what the keyboard says (Reader, where the keys are read).
#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>
namespace mod::keytaps {
struct Tap { uint8_t vk=0;uint32_t at=0; };   // at: the message's own time, the machine's milliseconds (they begin anew after 49 days)
constexpr uint32_t RepeatMs=1100;             // a held key tells of itself again within this: the longest wait before the first time is a second
constexpr size_t Most=64;
inline bool later(uint32_t a,uint32_t b){return int32_t(a-b)>0;}
class Queue {
public:
    void down(unsigned vk,uint32_t at){
        if(!vk||vk>0xfe)return;
#ifndef MUTANT_KEYTAPS_REPEATS
        const bool held=held_[vk]&&at-last_[vk]<RepeatMs;   // a key let go in another window tells this one nothing: not waited for
#else
        const bool held=false;
#endif
        held_[vk]=true;last_[vk]=at;
        if(!held&&count_<Most)taps_[count_++]={uint8_t(vk),at};}
    void up(unsigned vk){if(vk<=0xfe)held_[vk]=false;}
    std::vector<Tap> take(){std::vector<Tap> v(taps_.begin(),taps_.begin()+std::ptrdiff_t(count_));count_=0;return v;}
    void clear(){count_=0;held_.fill(false);}
private:
    std::array<bool,256> held_{};std::array<uint32_t,256> last_{};std::array<Tap,Most> taps_{};size_t count_=0;
};
class Reader {
public:
    // A new look: the presses told of since the last one. They count until the next.
    void begin(const std::vector<Tap>& taps){
        for(unsigned k=0;k<tapped_.size();++k)if(tapped_[k]){saw(k,at_[k]);tapped_[k]=false;}
        for(const auto& t:taps){tapped_[t.vk]=true;at_[t.vk]=t.at;}}
    // held: the keyboard says it is down now. A press that a look saw while it was held is told of late sometimes: that one is no second press.
    bool down(unsigned vk,bool held,uint32_t now){
        if(!vk||vk>0xfe)return held;
        if(held){saw(vk,now);return true;}
#ifndef MUTANT_KEYTAPS_LATE
        return tapped_[vk]&&(!looked_[vk]||later(at_[vk],seen_[vk]));
#else
        return tapped_[vk];
#endif
    }
private:
    void saw(unsigned vk,uint32_t at){if(!looked_[vk]||later(at,seen_[vk]))seen_[vk]=at;looked_[vk]=true;}
    std::array<bool,256> tapped_{},looked_{};std::array<uint32_t,256> at_{},seen_{};
};
// The messages pass through two hooks of the mod (a flight's and the typing's), and the first one may keep them: both tell this one queue.
struct Shared { std::mutex lock;Queue queue; };
inline Shared& shared(){static Shared s;return s;}
inline void told(unsigned vk,bool down,uint32_t at){auto& s=shared();std::lock_guard<std::mutex> g(s.lock);if(down)s.queue.down(vk,at);else s.queue.up(vk);}
inline std::vector<Tap> taken(){auto& s=shared();std::lock_guard<std::mutex> g(s.lock);return s.queue.take();}
inline void forget(){auto& s=shared();std::lock_guard<std::mutex> g(s.lock);s.queue.clear();}
}
