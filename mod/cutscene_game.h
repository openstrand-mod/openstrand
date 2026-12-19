#pragma once
// Game-thread adapter and its game-free state machines. Native layouts: game_offsets.md, "Cutscenes".
#include "cutscene.h"
#include "cutstate.h"
#include <map>
#include "cutscenevote.h"
#include "orders.h"
namespace mod::cutscene {
enum class IdSource {None,MovieUuid,SequenceUuid,StorySegment};
const char* sourceName(IdSource);
class GroupView {
public:
    void hear(const groupevents::Answer&,double nowMs=0);
    bool host=false;std::set<int64_t> gone;
    // Who is in which cutscene (cutstate.h): every player whose cutscene entry says he is in one, by the entry's key, first heard at that key.
    cutstate::Together together;
    static constexpr double StaleMs=20000;   // an entry not said again (the mod says it every 5 s) is not in the cutscene any more
private:
    std::set<int64_t> parties_;std::map<int64_t,std::pair<uint64_t,double>> first_;
};
struct Scene {
    uint64_t id=0,occurrence=0;Kind kind=Kind::Realtime;IdSource source=IdSource::None;
    bool active=false,loading=false,skippable=false,pageReady=false,choice=false,paused=false;   // paused: the pause state is up, its page not (opening or closing)
};
// The wire key of a scene that has a GUID (a movie's resource or the root of the player's sequence) and its kind. The same on every game.
uint64_t sequenceId(const std::array<uint8_t,16>&,Kind);
class Identify {
public:
    // A new fallback (story segment) scene counts once it held this long: see sample(). 0 counts it on its first sample.
    static constexpr uint64_t SettleMs=500;
    explicit Identify(uint64_t settleMs=0):settleMs_(settleMs){}
    void orders(const std::vector<orders::Order>&);
    // The root GUID of the sequence behind this player's entity (cutstate.h), read this tick; null when it was not read. The last non-zero
    // one stays until the scene ends. With it a real-time scene's identity is the same on every game that plays it.
    void root(const std::array<uint8_t,16>*);
    // With the reader on, a real-time scene waits this long (on top of SettleMs) for its root before the fallback id is used: the root of
    // a scene's first moments is often not loaded, and an id that changes after it was said would split the vote.
    void expectRoot(uint64_t waitMs);
    Scene sample(const State&,uint64_t now=0);
private:
    std::map<uint64_t,orders::Order> orders_;uint64_t story_=0,segment_=0,occurrence_=0;
    Scene previous_;std::array<uint8_t,16> resource_{},root_{};bool rootKnown_=false;uint64_t fingerprint_=0;bool resourceKnown_=false,loading_=false;
    uint64_t settleMs_=0,rootWaitMs_=0,pendingAt_=0,pendingSig_=0;bool pending_=false;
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
// The game's two skips (game_offsets.md, "Cutscenes"): a demo's (demo, mode), and the story hub's, whose calls reach the hub
// getter and, in the Xbox app's build by a jump, the function that marks the skip.
constexpr uint64_t DemoSkip=0x3112570,HubSkip=0x327b090,HubSkipGetterCall=0x327b094,HubSkipJump=0x327b0a4;
// The game's skip call (the pause menu's skip function: the UI hub's skip object gets its +0x20 bit 2 set, then the hub's
// pending fields are cleared): "" when this build's function is the one the mod calls, else why not. On the Xbox app's
// build it is DSUISkipMenuFunction::OnSkip, a call to the hub getter and a jump to a function of its own that marks the object it is
// given and then clears the fields.
std::string skipWhy(const discovery::Sampler&);
// The demo page's skip function the mod calls: "" when this build holds it at the mapped place, else why not.
std::string demoSkipWhy(const discovery::Sampler&);
using Request=std::function<bool()>;
bool sync(const discovery::Sampler&,const State&,bool needed,Request,const std::function<void()>& vote);
bool healthy();
void shutdown();
bool open(const discovery::Sampler&,const Scene&);
bool skip(const discovery::Sampler&,const Scene&);
}
}
