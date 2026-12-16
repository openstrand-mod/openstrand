#pragma once
#include "image.h"
// Sound and voice from other players' bodies, the game side (docs/reference/features/sound-sync.md; the rules are soundrules.h).
// From Stranded Together's partner_sound.cpp, partner_voice.cpp and self_voice.cpp (same build). Two capture-only detours see our own
// Sam's Wwise posts (PostEvent, RegisterGameObj, UnregisterGameObj, SetRTPCValue) with the SoundComponent play paths as the "who
// registers this game object" context, and a third sees his talk lines (the MsgDSStartTalk handler of DSTalkComponent). Each forwards to
// the game's own function first and only copies a few words into a lock-free ring. Nothing is written into the game's data. The
// receiving side calls the game's own Wwise (PostEvent on game objects of this DLL placed at the drawn body's joint) and PlaySentence
// on the drawn body's own talk component; every call is pinned by its bytes and refused when the pin differs.
//
// No exception handling exists here (MinGW): every game read goes through the fault-safe copy and every pointer a call is given was
// type-checked (the vtable or the RTTI descriptor) first. Everything that reads the game does so through a Reader, so the pure side
// (the ring, ownership, joints, the talk read, the sentence map, the capture and the receive plan) runs in the tests on a byte map.
// Windows only: install, hooks, the calls.
//
// Native writes are behind the `_apply` keys (others_sound_apply, others_voice_apply; off): with them off the module sends nothing, installs
// no detour and calls nothing; it only receives, decodes and counts what it would have played.
#include "codepins.h"
#include "detour.h"
#include "soundrules.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>
namespace mod::soundsync {
using Reader=std::function<bool(uint64_t,void*,size_t)>;
// ---- The game (RVAs of build 13300582; the atlas verdicts and the pins are in game_offsets.md) ------------------------------------------
constexpr uint64_t RvaPostEvent=0x3A1A5C0,RvaRegister=0x3A1CF50,RvaUnregister=0x3A21640,RvaSetPosition=0x3A1FA50,RvaSetRtpc=0x3A1FC10,RvaStopPlaying=0x3A20B20,
    RvaPlay1=0x235A460,RvaPlay2=0x235AAC0,RvaPlay3=0x23493E0,RvaTalk=0x22D4F70,RvaPlaySentence=0x22D3FE0,RvaTalkVtable=0x3CF65E0,RvaSkinnedVtable=0x3D0ADB8,
    RvaRttiSentence=0x4ADC440,RvaRttiGroup=0x4BE0370;
constexpr uint64_t EntParent=0x70,EntModel=0xB8,EntRoot=0xC8,EntComponents=0x90,CompOwner=0x48,ObjPos=0x20,
    SmEntity=0x48,SmPoses=0x170,SmPoseIdx=0x250,PoseSize=0x70,PoseState=0x28,PoseModel=0x40,PoseModelEnd=0x48,PoseStateModel=4,JointCount=77,
    JointMatrixSize=0x40,JointTranslation=0x30,RepComponent=0x20,
    VoiceManager=0x4500,ManagerGroup=0x28,GroupSituations=0x20,SituationSentences=0x20,PlayerSentenceRef=0x20,ObjectGuid=0x08,
    MsgCount=0x30,MsgEntries=0x38,MsgStop=0x40,EntrySize=0x18,TalkVtableSlot=0x68;
extern const detour::Spec PostEventSite,RegisterSite,UnregisterSite,SetRtpcSite,Play1Site,Play2Site,Play3Site,TalkSite;
extern const codepins::Table Pins;   // the call sites that tie a play path to its meaning, and the functions the receiver calls
// ---- The hot ring: any thread writes, the game thread reads ---------------------------------------------------------------------------
enum class Hot:uint8_t{post=1,reg,unreg,rtpc,voice,recapture};
struct HotRec{
    Hot kind=Hot::post;uint32_t a=0,b=0;uint64_t obj=0,w3=0,w4=0,qpc=0;
    // post: a event, b playing id (0: the game's own post failed), obj the game object, w3/w4 its position bits (x,y | z,have)
    // reg: obj, w3 the context (the play path's `this`, 0 none), a=1 when inside the emitter path (unused: no emitter hook); unreg: obj
    // rtpc: a id, b value bits, obj; voice: a sentence count, w3/w4 unused, the GUIDs travel in a TalkRec
    // recapture: a event of one of our own replay posts that reached the capture detour; it is provenance, never sent
};
class HotRing{   // many producers, one consumer, lap-safe: an overrun costs the oldest records, counted
public:
    static constexpr uint32_t Cap=8192,Mask=Cap-1;
    void push(const HotRec&);
    bool pop(HotRec&);                   // false: nothing ready (or a writer still in the middle: next call)
    uint64_t dropped() const{return dropped_;}
    uint64_t pushed() const{return head_.load(std::memory_order_relaxed);}
private:
    struct Slot{std::atomic<uint32_t> seq{0};std::atomic<uint64_t> w[7];Slot(){for(auto& x:w)x.store(0,std::memory_order_relaxed);}};
    Slot slots_[Cap];std::atomic<uint32_t> head_{0};uint32_t tail_=0;uint64_t dropped_=0;
};
// ---- Reading the game (pure over a Reader) -------------------------------------------------------------------------------------------
// A Decima object's RTTI descriptor through its vtable's slot 0 (`lea rax,[rip+X]; ret`): 0 when it does not decode. imageEnd: the image's size.
uint64_t rttiOf(const Reader&,mod::ImageBase base,uint64_t imageEnd,uint64_t obj);
bool rttiName(const Reader&,mod::ImageBase base,uint64_t imageEnd,uint64_t rtti,std::string& name);   // the type's name (descriptor +0x40)
struct Joints{bool ok=false;unsigned fromModel=0;double root[3]{};double p[soundrules::Slots][3]{};};
// The entity's world root and the seven joints (the pose's model matrices of the 77-joint layout; a joint that does not read is the fallback
// height over the root). ok: the root read. The root is refused twice-read torn, a joint farther than 3 m from it is refused.
bool readJoints(const Reader&,mod::ImageBase base,uint64_t entity,Joints&);
// The entity's talk component (a component whose vtable is DSTalkComponent's), 0 when it has none.
uint64_t talkOf(const Reader&,mod::ImageBase base,uint64_t entity);
// The registering component's owner chain and type names, as the ownership rule's facts. `ctx` is the play path's `this` (the component's
// representation, whose +0x20 is the component when its type name ends in "Rep") or the component itself; `local` our Sam.
soundrules::OwnerFacts ownerFacts(const Reader&,mod::ImageBase base,uint64_t imageEnd,uint64_t ctx,uint64_t local,std::string* label=nullptr);
// ---- The talk line (the handler's message) -----------------------------------------------------------------------------------------------
struct Talk{bool ok=false,ours=false;unsigned n=0;uint8_t guid[4][16]{};};
// The handler's component and message: owner == local, the start byte, 1..4 entries whose sentence is a SentenceResource; the GUIDs.
Talk readTalk(const Reader&,mod::ImageBase base,uint64_t imageEnd,uint64_t comp,uint64_t msg,uint64_t local);
// Our resident sentence group: GUID -> SentenceResource, every one checked to be a SentenceResource. `why` when the group is not there.
struct SentenceMap{std::map<std::array<uint8_t,16>,uint64_t> by;unsigned situations=0,sentences=0,bad=0;std::string why;};
SentenceMap sentencesOf(const Reader&,mod::ImageBase base,uint64_t imageEnd,uint64_t local);
// ---- Capture: what our own Sam sounded, as items to send ------------------------------------------------------------------------------
struct CaptureEnv{
    Reader read;mod::ImageBase base={};uint64_t imageEnd=0,local=0;
    Joints joints;                  // our Sam's, this tick
    double nowMs=0,qpcPerMs=1;      // the drain's clock and the ring's
    bool inPlay=false;              // not paused, in a menu, a cutscene or loading
    soundrules::Policy policy;
};
struct CaptureStats{
    uint64_t posts=0,unowned=0,denied=0,gated=0,farOff=0,noPid=0,repeat=0,rate=0,sent=0,learned=0,voices=0,voiceDropped=0,regs=0,rtpcs=0,noJoints=0;
    uint64_t sentSeeded=0,sentUnseeded=0;
    uint64_t recaptured=0;   // our own replay posts seen at the detour: provenance only, never added to `sent`
    std::array<uint64_t,soundrules::CatCount> sentByCat{};
    std::array<uint64_t,soundrules::Slots> sentBySlot{};
    std::map<uint32_t,uint64_t> sentEvents;   // bounded at 64 distinct event ids
    std::map<uint32_t,uint64_t> recapturedEvents;   // the same, by event: what a hash overlap alone cannot tell apart
    std::map<std::string,uint64_t> labels;   // posts per ownership label (what the sender found Sam's and what not)
};
class Capture{
public:
    explicit Capture(soundrules::Allow& allow):allow_(allow){}
    // One drained record; a sent event is appended to `out` (the caller bounds it at MaxItems and sends).
    void feed(const HotRec&,const CaptureEnv&,std::vector<soundrules::Item>& out);
    void line(const Talk&,double ageMs,double nowMs,std::vector<soundrules::Item>& out);   // a captured talk as voice items (under the voice bucket)
    const CaptureStats& stats() const{return s_;}
    void forgetAll(){objs_.clear();}
private:
    struct Obj{soundrules::Own own=soundrules::Own::none;uint8_t cat=0;uint64_t ctx=0;uint8_t nr=0;soundrules::Rtpc rt[soundrules::MaxRtpc]{};std::string label;};
    soundrules::Allow& allow_;std::map<uint64_t,Obj> objs_;std::map<uint64_t,soundrules::Class> ctxCache_;
    soundrules::Bucket items_{soundrules::SendItemsPerSecond,soundrules::SendBurst},voices_{soundrules::SendVoicePerSecond,soundrules::SendVoiceBurst};
    soundrules::Repeat repeat_;CaptureStats s_;
};
// ---- Receive: what the payloads of other players ask for here --------------------------------------------------------------------------
struct SourceView{   // the drawn body of one player, as this tick sees it
    bool haveBody=false;uint64_t entity=0;double bodyM=0;Joints joints;bool haveTalker=false;
};
struct PostPlan{uint64_t source=0;uint8_t slot=0;unsigned pool=0;bool fresh=false;double at[3]{};uint32_t event=0;uint8_t nrtpc=0;soundrules::Rtpc rtpc[soundrules::MaxRtpc]{};uint8_t cat=0;};
struct VoicePlan{uint64_t source=0;uint8_t guid[16]{};uint64_t sentence=0;uint64_t entity=0;};
struct Plan{std::vector<PostPlan> posts;std::vector<VoicePlan> voices;std::vector<uint32_t> stops;};
struct ReceiveStats{
    uint64_t payloads=0,bad=0,items=0,voiceItems=0,queued=0,queueFull=0,rate=0,late=0,planned=0,voicePlanned=0,dupes=0;
    uint64_t plannedSeeded=0,plannedUnseeded=0;
    std::array<uint64_t,soundrules::CatCount> plannedByCat{};
    std::array<uint64_t,soundrules::Slots> plannedBySlot{};
    std::map<uint32_t,uint64_t> plannedEvents;      // bounded at 64 distinct event ids
    std::map<uint64_t,uint64_t> heardBySource;      // payloads taken per source (bounded at 64)
    std::map<uint64_t,uint64_t> plannedBySource;    // event posts planned per source (bounded at 64)
    // A posted play attributed to the source that asked for it: the receiver-side provenance (bounded, 64 sources x 64 events).
    std::map<uint64_t,std::map<uint32_t,uint64_t>> playedEventsBySource;
    std::map<std::string,uint64_t> refused;
};
class Receive{
public:
    explicit Receive(soundrules::Allow& allow):allow_(allow){}
    // A SOUNDED payload from `source`. false: it did not decode (the whole payload is refused).
    bool take(uint64_t source,const uint8_t* payload,size_t n,double nowMs);
    // One tick: the due items to play now, in turn across sources, under the per-tick caps, and the pids to stop.
    // sentence: our resident map's lookup (0: not there).
    Plan plan(double nowMs,bool gated,bool soundOn,bool voiceOn,const std::function<SourceView(uint64_t)>& view,const SentenceMap* sentences);
    void posted(uint32_t pid,uint64_t source,uint32_t event,double nowMs,Plan& stopsOut);   // a post the game accepted: tracked, the oldest stopped to make room
    void gone(uint64_t source,Plan& stopsOut);                                // a player left: his sounds stop, his pool objects are free
    void stopAll(Plan& stopsOut);
    const ReceiveStats& stats() const{return s_;}
    soundrules::Pool& pool(){return pool_;}
    size_t playing() const{return track_.size();}
    void expire(double nowMs,Plan& out){for(auto p:track_.expired(nowMs))out.stops.push_back(p);}
private:
    struct Source{soundrules::Bucket items{soundrules::SourceItemsPerSecond,soundrules::SourceBurst},voices{soundrules::SourceVoicePerSecond,soundrules::SourceVoiceBurst};};
    soundrules::Allow& allow_;soundrules::Pending pending_;soundrules::Tracker track_;soundrules::Pool pool_;soundrules::VoiceDedupe dedupe_;
    std::map<uint64_t,Source> sources_;ReceiveStats s_;
};
// No-echo pool address check (pure: tested with a mutant in soundsync_test.cpp and used by the Windows hooks).
bool isPoolAddr(uint64_t obj,uint64_t poolStart,size_t poolBytes);
// A PostEvent the capture detour sees is our own replay when the call is inside the replay scope (thread-local, so it holds on the
// posting thread) or lands on the placement pool (address range, so it holds after the scope ended, on another thread or for a
// foreign post). Either alone leaves a hole; together they are the provenance that separates a re-capture from a native post of the
// same event hash. Pure, tested with a mutant; the Windows hook uses it.
enum class PostOrigin:uint8_t{native=0,replay=1};
PostOrigin postOrigin(bool inReplay,uint64_t obj,uint64_t poolStart,size_t poolBytes);
// ---- Windows ----------------------------------------------------------------------------------------------------------------------------
struct Stats{uint64_t posted=0,postFailed=0,positioned=0,stopped=0,voicesPlayed=0,voiceRefused=0,faults=0,poolIgnored=0,extIgnored=0,globalIgnored=0;};
bool install(discovery::Sampler&,bool sound,bool voice,std::string& why);   // pins, the detours, all or none; idempotent. sound: the Wwise detours; voice: the talk detour
bool installed();
bool uninstall(std::string& why);
void setCapture(bool on);                   // the hooks copy into the rings while on
void setLocal(uint64_t samEntity);          // whose posts and talks are ours
bool popHot(HotRec&);
uint64_t ringDropped();
double qpcPerMs();
double clockMs();                           // the ring's clock in milliseconds (steady): CaptureEnv::nowMs and the receiver's times use it
struct TalkRec{Talk t;uint64_t qpc=0;};
bool popTalk(TalkRec&);
// The game thread's calls (each refuses when its pin or its argument check failed).
bool post(const PostPlan&,uint32_t& pid,std::string& why);     // registers the pool object when fresh, places it, resets and sets the RTPCs, posts
void stop(uint32_t pid);
bool playSentence(uint64_t talkComp,uint64_t sentence,std::string& why);
Stats stats();
bool readSafe(uint64_t,void*,size_t);Reader liveReader();
uint64_t imageEnd();
}
