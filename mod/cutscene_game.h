#pragma once
// Game-thread adapter and its game-free state machines. Native layouts: game_offsets.md, "Cutscenes".
#include "cutscene.h"
#include "cutscenevote.h"
#include "orders.h"
namespace mod::cutscene {
enum class IdSource {None,MovieUuid,SequenceUuid,StorySegment};
const char* sourceName(IdSource);
class GroupView {
public:
    void hear(const groupevents::Answer&);
    bool host=false;std::set<int64_t> gone;
private:
    std::set<int64_t> parties_;
};
struct Scene {
    uint64_t id=0,occurrence=0;Kind kind=Kind::Realtime;IdSource source=IdSource::None;
    bool active=false,loading=false,skippable=false,pageReady=false,choice=false,paused=false;   // paused: the pause state is up, its page not (opening or closing)
};
class Identify {
public:
    // A new fallback (story segment) scene counts once it held this long: see sample(). 0 counts it on its first sample.
    static constexpr uint64_t SettleMs=500;
    explicit Identify(uint64_t settleMs=0):settleMs_(settleMs){}
    void orders(const std::vector<orders::Order>&);
    Scene sample(const State&,uint64_t now=0);
private:
    std::map<uint64_t,orders::Order> orders_;uint64_t story_=0,segment_=0,occurrence_=0;
    Scene previous_;std::array<uint8_t,16> resource_{};uint64_t fingerprint_=0;bool resourceKnown_=false,loading_=false;
    uint64_t settleMs_=0,pendingAt_=0,pendingSig_=0;bool pending_=false;
};
struct Memory {
    discovery::Reader read;
    std::function<bool(uint64_t,const void*,size_t)> write;
    std::function<bool(uint64_t,size_t)> executable;
};
// A stable owner: never move this while installed. Slot -1 (MSVC RTTI) and all 17 slots are copied.
class MenuHook {
public:
    static constexpr size_t Slots=17,Update=14,Destroy=1;
    bool install(const Memory&,uint64_t object,uint64_t vtable,uint64_t update,uint64_t destroy,uint64_t thunk,uint64_t dying);
    bool restore(const Memory&);
    void died(const Memory&); // before native deleting destructor; never touch the freed object afterwards
    bool valid(const Memory&) const;
    // again: asked after the vote was cast: true lets this very request through (it was the deciding vote).
    bool request(const Memory&,uint64_t skip,uint64_t skipClass,bool allow,bool held,const std::function<void()>& vote,const std::function<bool()>& again={});
    bool dispatch(const std::function<bool()>& filter,const std::function<void()>& original);
    uint64_t object() const{return object_;}
    uint64_t original(size_t slot) const{return slot==Update?originalUpdate_:slot==Destroy?originalDestroy_:table_[slot+1];}
    uint64_t copy() const{return reinterpret_cast<uint64_t>(table_.data()+1);}
private:
    uint64_t object_=0,vtable_=0,originalUpdate_=0,originalDestroy_=0;bool busy_=false,dispatching_=false;std::array<uint64_t,Slots+1> table_{};
};
class Trigger {
public:
    struct Ops {std::function<bool()> open,skip;};
    bool ask(const Scene&);
    void tick(const Scene&,uint64_t now,const Ops&);
    void reset(){*this=Trigger{};}
    bool pending() const{return pending_;}
    bool exhausted() const{return attempts_>=2&&!pending_;}
    unsigned attempts() const{return attempts_;}
private:
    uint64_t id_=0,occurrence_=0,at_=0,busyAt_=0;unsigned attempts_=0;bool pending_=false,waiting_=false,queued_=false;
};
// The native bridge owns two instance vtables, never executable patches. All methods except shutdown are game-thread
// only. The callback returns allow-local-skip after refreshing the planner; false converts this request to a vote.
namespace native {
using Request=std::function<bool()>;
bool sync(const discovery::Sampler&,const State&,bool needed,Request,const std::function<void()>& vote);
bool healthy();
void shutdown();
bool open(const discovery::Sampler&,const Scene&);
bool skip(const discovery::Sampler&,const Scene&);
}
}
