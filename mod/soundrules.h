#pragma once
// Sound and voice from other players' bodies: the pure rules (docs/reference/features/sound-sync.md; the game side is soundsync.h).
// From Stranded Together's partner_sound.cpp and partner_voice.cpp (same build; their event ids and lists, the joint slots, the
// ownership rule, the late and distance limits), rebuilt here for N players: nothing is a pair, every state is per source.
//
//   Payload   what one SOUND datagram carries (core/broadcast.h type 120): event items (the game's sound event id, the joint it
//             sounded near, the offset from it, up to MaxRtpc parameter values) and voice items (a sentence GUID). No audio data
//             crosses the wire: the receiver's own game plays its own banks. A strict decoder: a payload with anything unknown is
//             refused whole.
//   Lists     the events a body may be heard making (seed ids learned in Stranded Together's runs, plus the ids this game posted on
//             its own Sam this session) and the events never sent or posted (voice presets, the camera's, the fixed global posts).
//   Owner     which Wwise game object is our Sam's: the component that registered it (his own custom sound component, a weapon or
//             cargo entity under him), or, for footsteps, the position of an object no component registered.
//   Send      a token bucket, a repeat suppressor and the in-play gate, so a busy foot-fall or a cargo creak cannot flood N players.
//   Receive   the ordered admission verdict, a fair per-source queue with a per-tick play cap, the pool of Wwise objects bound to a
//             (source, joint), and the tracker that stops what plays too long or whose source has gone.
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <set>
#include <vector>
namespace mod::soundrules {
constexpr uint8_t Version=1;
constexpr unsigned MaxItems=16,MaxRtpc=4;
constexpr size_t HeaderBytes=4,EventBytes=16,RtpcBytes=8,VoiceBytes=20;
constexpr size_t MaxPayload=HeaderBytes+MaxItems*(EventBytes+MaxRtpc*RtpcBytes);   // the largest payload encode() makes
// ---- Joints: the seven places a sound can sound at on Sam's 77-joint layout (slot 6, the hips, is the default) ----------------------
constexpr unsigned Slots=7;
extern const uint8_t SlotJoint[Slots];        // head 31, left foot 68, right foot 63, right hand 9, left hand 38, back 4, hips 1
extern const double SlotFallbackZ[Slots];     // metres over the root when the model's joints cannot be read
extern const char* const SlotName[Slots];
enum Cat:uint8_t{Foley,Steps,Weapon,Cargo,Gear,Bb,CatCount};
extern const char* const CatName[CatCount];
// ---- Payload ---------------------------------------------------------------------------------------------------------------------
enum class Kind:uint8_t{event=1,voice=2};
struct Rtpc{uint32_t id=0;float value=0;};
struct Item{
    Kind kind=Kind::event;
    uint8_t slot=6,cat=0,nrtpc=0;uint32_t event=0;uint16_t ageMs=0;int16_t offCm[3]{};Rtpc rtpc[MaxRtpc]{};   // event
    uint8_t guid[16]{};                                                                                  // voice (ageMs too)
};
// Empty when n is 0 or above MaxItems or an item would not decode (an unknown slot or category, a non-finite RTPC value, an event id of 0).
std::vector<uint8_t> encode(const Item*,size_t n);
bool decode(const uint8_t*,size_t,std::vector<Item>&);   // false, `out` untouched: version, count, an unknown kind, a reserved byte, a length that is not exact
// ---- Event lists -----------------------------------------------------------------------------------------------------------------
// Seed and deny ids that fall in the image-RVA range (32-bit sound event hashes, not addresses): named so layout_audit.py
// does not count them as raw RVAs. The first two foley, the first three footsteps/movement, the last camera event, the
// fixed post on game object ~0.
constexpr uint32_t SeedFoley1=0x0C7CEF35,SeedFoley2=0x0D308F5C,SeedSteps1=0x04A0FA03,SeedSteps2=0x0B509EF4,
    SeedSteps3=0x0C053F73,DenyCameraLast=0x0623267B,DenyFixedPost=0x0AF4925B;
extern const uint32_t SeedEvents[];extern const size_t SeedCount;   // foley, footsteps and movement, weapon (Stranded Together's runs)
extern const uint32_t DenyEvents[];extern const size_t DenyCount;   // never sent, never posted: voice presets, BB, the camera, the fixed global posts
bool denied(uint32_t ev);
bool seeded(uint32_t ev);
class Allow{
public:
    static constexpr size_t Max=4096;
    bool learn(uint32_t ev);                 // this game posted `ev` on its own Sam's owned object: the receiver may post it. false: denied, known or full
    bool known(uint32_t ev) const{return learned_.count(ev)!=0;}
    bool sendOk(uint32_t ev) const{return ev!=0&&!denied(ev);}                    // the owner decides what is Sam's; the lists only veto
    bool playOk(uint32_t ev) const{return ev!=0&&!denied(ev)&&(seeded(ev)||known(ev));}
    size_t learned() const{return learned_.size();}
    void clear(){learned_.clear();}
private:
    std::set<uint32_t> learned_;
};
// ---- Whose object -----------------------------------------------------------------------------------------------------------------
struct OwnerFacts{
    bool emitter=false;           // registered outside any sound component's play path (the material emitters: footsteps, movement)
    int depth=-1;                 // the registering component's owner chain reaches our Sam at this depth (0: Sam himself); -1: not ours
    bool customSound=false,talk=false,camera=false,odradek=false,weapon=false,cargo=false,bb=false,gear=false;   // type names on the component and the chain
};
struct Policy{bool steps=true,bb=false,gear=false;};   // BB and gear sounds are held back until a live run shows they can be told apart
enum class Own:uint8_t{none,component,emitter,denied};
struct Class{Own own=Own::none;uint8_t cat=0;const char* why="";};
Class classify(const OwnerFacts&,const Policy&);
constexpr double OwnRootM=1.0,OwnFootM=0.5;
bool emitterOwned(double rootM,double footM);   // a footstep: the post lies within OwnRootM of the root or OwnFootM of a foot joint (an unreadable one: huge)
// ---- Places ----------------------------------------------------------------------------------------------------------------------
unsigned nearestSlot(const double (&joints)[Slots][3],const double (&p)[3],double& metres);
bool offsetCm(const double (&joint)[3],const double (&p)[3],int16_t (&off)[3]);   // false: more than MaxOffsetM away or not finite
constexpr double MaxOffsetM=50.0,MaxPlaceOffsetM=2.0;
// Where a received item sounds: the joint plus the offset, the offset's length capped (a sender that lies cannot move a sound far from the body).
bool placeOf(const double (&joint)[3],const int16_t (&off)[3],double (&out)[3]);
void fallbackJoint(unsigned slot,const double (&root)[3],double (&out)[3]);
// ---- Send ------------------------------------------------------------------------------------------------------------------------
class Bucket{
public:
    Bucket(double perSecond,double burst):rate_(perSecond),burst_(burst),tokens_(burst){}
    bool take(double nowMs);
    void reset(double nowMs){tokens_=burst_;at_=nowMs;started_=true;}
private:
    double rate_,burst_,tokens_;double at_=0;bool started_=false;
};
constexpr double SendItemsPerSecond=40,SendBurst=16,SendVoicePerSecond=3,SendVoiceBurst=3,RepeatMs=30;
class Repeat{   // the same event at the same slot within RepeatMs of the last is one sound
public:
    bool fresh(uint32_t ev,uint8_t slot,double nowMs);
private:
    std::map<uint64_t,double> last_;
};
struct SendFacts{bool on=false,online=false,inPlay=false;};
enum class Send{yes,off,offline,gated,denied,notOwned,rate,repeat,unplaced};
const char* name(Send);
// ---- Receive ---------------------------------------------------------------------------------------------------------------------
constexpr double MaxM=100,MaxLateMs=1500,StopAfterMs=8000;
constexpr double SourceItemsPerSecond=32,SourceBurst=16,SourceVoicePerSecond=3,SourceVoiceBurst=3;
constexpr unsigned PlaysPerTick=12,VoicesPerTick=2,PerSourceQueue=24,SourcesKept=64,PlayingMax=64,PerSourcePlaying=12,PoolSize=24;
struct AdmitIn{
    bool on=true,gated=false,haveBody=true,allowed=true,slotOk=true;
    double bodyM=0,ageMs=0;   // the drawn body's distance to us; the item's age (sent age plus the wait here)
};
enum class Admit{yes,off,gated,noBody,tooFar,late,notAllowed,slot};
Admit admit(const AdmitIn&);
const char* name(Admit);
struct VoiceIn{bool on=true,gated=false,haveBody=true,resolved=true,haveTalker=true;double bodyM=0,ageMs=0;};
enum class AdmitVoice{yes,off,gated,noBody,tooFar,late,unresolved,noTalker};
AdmitVoice admitVoice(const VoiceIn&);
const char* name(AdmitVoice);
// A sender's voice line: only the local Sam's own talk, a start (not a stop), one to four sentences.
bool talkOk(bool ownerIsLocal,uint8_t stopByte,int sentences);
struct Queued{uint64_t source=0;Item item;double recvMs=0;};
class Pending{   // per source, fair: one item per source in turn
public:
    bool push(uint64_t source,const Item&,double nowMs);     // false: the source's queue or the number of sources is full
    // Up to maxEvents events and maxVoices voice items, in turn across sources; items older than MaxLateMs counted in `late`.
    std::vector<Queued> take(double nowMs,unsigned maxEvents,unsigned maxVoices,unsigned& late);
    void forget(uint64_t source){q_.erase(source);}
    void clear(){q_.clear();next_=0;}
    size_t size() const;
    size_t sources() const{return q_.size();}
private:
    std::map<uint64_t,std::deque<Queued>> q_;uint64_t next_=0;
};
// What plays: (pid, source, started). Everything older than StopAfterMs is to be stopped, and a source's when it goes.
struct Playing{uint32_t pid=0;uint64_t source=0;double startMs=0;};
class Tracker{
public:
    std::vector<uint32_t> add(uint32_t pid,uint64_t source,double nowMs);   // the pids to stop to make room (the oldest, a source over PerSourcePlaying)
    std::vector<uint32_t> expired(double nowMs);                            // stopped and forgotten
    std::vector<uint32_t> dropSource(uint64_t source);
    std::vector<uint32_t> dropAll();
    size_t size() const{return p_.size();}
private:
    std::deque<Playing> p_;
};
// The Wwise objects the receiver owns, bound to (source, slot): the same body's same joint keeps its object, a new binding takes the one unused the longest.
class Pool{
public:
    // The index to use and whether it was a fresh binding (the object's RTPCs are then reset); evicted: the source it took it from, 0 when idle.
    unsigned acquire(uint64_t source,uint8_t slot,double nowMs,bool& fresh);
    bool bound(unsigned i,uint64_t& source,uint8_t& slot) const;
    void release(uint64_t source);
    void touch(unsigned i,double nowMs);
private:
    struct O{uint64_t source=0;uint8_t slot=0;bool used=false;double lastMs=-1e18;};
    std::array<O,PoolSize> o_{};
};
// ---- Voice -----------------------------------------------------------------------------------------------------------------------
constexpr double VoiceDedupeMs=300;
class VoiceDedupe{   // the same sentence from the same source twice within VoiceDedupeMs is one line (a talk message seen on two threads)
public:
    bool fresh(uint64_t source,const uint8_t (&guid)[16],double nowMs);
private:
    std::map<uint64_t,std::pair<std::array<uint8_t,16>,double>> last_;
};
}
