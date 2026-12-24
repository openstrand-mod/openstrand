#pragma once
// Shots in group play (docs/reference/features/shot-sync.md): the pure rules. A player's own gunfire is captured at the game's bullet
// queue, sent through the server to the players near, and replayed there with the game's own CreateBullet at the shooter's drawn
// body, so the others see the muzzle flash, the tracer and the impacts. A replay is visual only: the shooter's own game decides
// the real damage, so every hit a replay makes is dropped before anything of the receiver's world sees it (except on the
// receiver's own Sam, where hostile mode may keep it: hostiledmg.h). The dangerous part is telling a replay's bullet from every
// other: the replay set (the attack references of our replays' bullets, each kept while the bullet can fly) and the owner check
// (every CreateBullet bullet's owner is the bullet system's dummy entity) are exact, and a replay that cannot be told is refused.
//
// Everything here is game-free and tested (shotrules_test.cpp, with mutants). The game side is shotsync.h.
// Design and the replay-set identity rule from Stranded Together (native/mod/shot_wire.hpp, shot_sync.cpp@937adbe), rewritten for N
// players: one dedupe window, rate cap and pending queue per source, interest culling, a bounded set.
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <vector>
namespace mod::shotrules {
// ---- The wire payload (inside the server's SHOT / SHOTTED datagram, core/broadcast.h; the relay never reads it) -------------------
// Little endian. Header 8 bytes: 'S' 'H' | u8 version 2 | u8 shots (1..MaxShots) | u32 reserved, zero. Then `shots` x ShotBytes:
//    0 u32 id (the sender's running count)   4 u16 attack id   6 u8 weapon id (0: no muzzle)   7 u8 magazine id (0: none)
//    8 i32 x3 origin (mm, the game's axes)   20 i16 x3 direction (q15, unit)   26 u16 speed (dm/s, > 0)
//   28 u8 rec04   29 u8 rec05   30 u8 rec06   31 u8 rec58   32 u8 rec5A (category)   33 u8 recD0 (flag byte)   34 u8 recD1 (0 or 1)
//   35 u8 flags (bit0 muzzle: the first shot of a pull; bit1 anchor valid)   36 u16 age (ms from capture to send)
//   38 u32 rec84   42 f32 rec94   46 i16 x3 anchor (mm: the origin from the shooter's drawn root, in the shooter's yaw frame: x forward,
//   y left, z up)   52 u16 yaw (the shooter's heading, 2^16 a turn)   54 u64 the player it was turned onto (shotaim.h), 0 none: his game judges it (shothit.h)
constexpr uint64_t RefDelta=0x20;   // a reference points this far past the object it names
constexpr uint8_t Version=2;
constexpr size_t HeaderBytes=8,ShotBytes=62;
constexpr unsigned MaxShots=14;
constexpr size_t MaxPayload=HeaderBytes+MaxShots*ShotBytes;
enum Flag : uint8_t { Muzzle=1, Anchored=2 };
struct Shot {
    uint32_t id=0;uint16_t attack=0;uint8_t weapon=0,magazine=0;
    double origin[3]={};float dir[3]={1,0,0};float speed=0;
    uint8_t rec04=0,rec05=0,rec06=0,rec58=0,rec5A=0,recD0=0,recD1=0,flags=0;
    uint16_t ageMs=0;uint32_t rec84=0;float rec94=0;float anchor[3]={};float yaw=0;uint64_t target=0;
};
// The payload of 1..MaxShots shots, or empty when one does not encode (a shot the decoder would refuse).
std::vector<uint8_t> encode(const Shot* shots,size_t n);
// Strict: the magic, the version, the count, the exact size, zero reserved bytes, every shot valid (finite values, a direction of
// length 0.9..1.1, speed > 0, an attack the game's table can have, recD1 no more than 1). false: nothing is taken.
bool decode(const uint8_t* data,size_t n,std::vector<Shot>& out);
bool valid(const Shot&);
// ---- Which attacks may be replayed ------------------------------------------------------------------------------------------------
// EDSAttackId has 264 entries up to 0x194. Sam's own records carry attack 0 and a category (CreateBullet refuses 0), so the sender
// resolves the category's attack. 0x5F and 0x60 take CreateBullet's projectile-entity path (0x14294C870), not the queue: never
// replayed. 0x18D is the enum's placeholder. Ids above 0x18C are replayed only when the receiver's own attack registry lists them.
constexpr uint16_t NarrowAttackMax=0x18C,WideAttackMax=0x194,AttackPlaceholder=0x18D,AttackEntityA=0x5F,AttackEntityB=0x60;
bool attackReplayable(uint16_t attack,bool wide=false);
// `listed`: a 0x200-bit set of the ids the registry holds (nullptr: not read, then only the narrow range).
bool attackAllowed(uint16_t attack,const uint8_t* listed);
// The attack a captured record stands for: its own +0x5C when set, else its category's (found in the registry: at38 or, with
// recD1 bit 0, at3A), else 0.
uint16_t recordAttack(uint16_t rec5C,uint8_t rec5A,bool categoryFound,uint16_t at38,uint16_t at3A,uint8_t recD1);
// The Enqueue reads the category from the registry while it holds the bullet system's lock and reads list[-1] for a missing one: a
// fault there leaves the lock held. So a category the registry does not list is never replayed, and +0xD1 keeps only bit 0 (bit 1
// adds a context path that looks the category up again).
constexpr uint8_t D1Mask=1;
uint8_t maskD1(uint8_t d1);
bool categoryOk(uint8_t rec5A,uint8_t recD1,bool listed);
// CreateBullet's flag byte (+0xD0): bit0 = p8, bit2 = p9, bit5 = p12, bit6 = p11, bit7 = p10; bits 1, 3 and 4 (mask 0x1A) stay as they were
// and cannot be set through the call.
struct D0Args {uint8_t p8=0,p9=0,p10=0,p11=0,p12=0;};
D0Args unpackD0(uint8_t d0);
uint8_t packD0(const D0Args&,uint8_t old=0);
// A weapon or magazine id is passed only when the registry lists it (a weapon also needs its +0x80 child list, 0..64 entries); a
// refused id becomes 0 (no muzzle flash, no magazine effect; the bullet still flies).
struct IdCheck {bool listed=false,childOk=true;};
uint8_t validId(uint8_t id,const IdCheck&);
// ---- The replay set ----------------------------------------------------------------------------------------------------------------
// The attack references our replays' bullets carry (read from the bullet system's slot after the enqueue: the handle and the words beside
// it), each kept while its bullet can still fly: ttlMs (150 m / speed + 1 s, at least 4 s, at most 10 s). A damage detour drops a hit whose
// reference is one of them, give or take the 0x20 an entity and its reference differ by. A replay that would push out a live entry is
// refused (hasRoom): a bullet whose references are gone could hurt the receiver. 2048 entries hold 512 replays a second at 4 s, far above
// the caps below, and the set never grows: it is the bound that keeps 200 replays from leaking.
constexpr unsigned SetSize=2048,SetRefs=4;
constexpr double TtlMinMs=4000,TtlMaxMs=10000,RangeM=150;
constexpr float MinSpeed=20.0f;                 // m/s: a slower shot is refused (150 m would take over 7.5 s)
double ttlMs(float speed);
struct ReplaySet {
    struct Entry {uint64_t ref[SetRefs]={};double t=-1e18,ttl=TtlMinMs;uint64_t who=0;uint8_t kind=0;bool live(double now) const;};
    Entry e[SetSize];unsigned head=0;
    bool hasRoom(double now) const;
    void clear();                                   // a load: the old world's references can come back on the new world's bullets
    void add(const uint64_t* refs,unsigned n,double t,uint64_t who,uint8_t kind,double ttl=TtlMinMs);
    // how: 0 exact, 1 the value is the entry + 0x20, 2 the entry is the value + 0x20.
    bool find(uint64_t v,double now,uint64_t* who=nullptr,uint8_t* kind=nullptr,int* how=nullptr) const;
    unsigned live(double now) const;
};
constexpr uint8_t KindPeer=1,KindTest=3;
// A damage message or a bullet is one of our replays only when its reference is in the set AND (for a message) its attacker is the bullet
// system's dummy, known (non-zero), give or take the 0x20 an entity and its reference differ by. A game round whose reference reuses a
// replay's is never one.
bool replayHit(bool refMatch,uint64_t attacker,uint64_t dummy);
// The drop at the bullet: every bullet hands its damage to what it hit through BulletDamageA or B. A replay (its owner the dummy and its
// reference in the set) is dropped before any receiver sees it, except on the receiver's own Sam, whose damage message goes on to the
// Sam filter (hostile mode may keep it). `keepTest`: a hidden-run control. A bullet of the game's own is never dropped.
enum class BulletVerdict : uint8_t {pass,drop};
BulletVerdict bulletRule(bool replay,bool ownerDummy,bool ourSam,bool keepTest);
// A bullet's owner is the dummy when it names the dummy (the dummy unknown, 0: no bullet is anyone's replay and nothing is replayed).
bool ownerIsDummy(uint64_t owner,uint64_t dummy);
// ---- Receiver: dedupe, rate, queue, admission ---------------------------------------------------------------------------------------
// A 256-id window behind the newest id taken from one source.
struct Dedupe {
    uint32_t newest=0;uint64_t seen[4]={};bool have=false;
    bool accept(uint32_t id);          // true: new, taken; false: a repeat, or older than the window
    void reset(){*this=Dedupe{};}
private:
    bool bit(unsigned k) const;void set(unsigned k);void shift(unsigned by);
};
// N takes per 100 ms (a sliding window).
constexpr double CapWindowMs=100;
constexpr unsigned SenderCap=32,SourceCap=24;     // shots per 100 ms: the shooter's own game sends at most 32, a receiver takes 24 from one source
class RateCap {
public:
    explicit RateCap(unsigned n=SenderCap):n_(n){}
    bool take(double now);          // false: n takes already within the last 100 ms
private:
    unsigned n_;std::deque<double> t_;
};
// Trigger pulls: shots within 16 ms of one another with the same weapon are one pull; only the first carries the muzzle flash.
constexpr double PullMs=16;
struct PullGroup {
    double last=-1e18;uint8_t weapon=0;
    bool first(double now,uint8_t w);
};
// Shots wait here between the datagram and the game thread's tick: at most 32 per source, 32 sources, late ones (over 500 ms from their
// arrival) dropped and counted, each tick taking from the sources in turn so one busy source cannot starve the others.
constexpr size_t PerSourceMax=32,SourcesMax=32;
constexpr double LateMs=500;
struct Pending {
    struct Item {uint64_t source=0;Shot shot;double rx=0;};
    std::map<uint64_t,std::deque<Item>> by;std::vector<uint64_t> order;size_t turn=0;
    unsigned overflow=0,late=0,refusedSources=0;
    bool push(uint64_t source,const Shot&,double now);   // false: the source's queue was full (its oldest dropped) or there were too many sources
    std::vector<Item> take(double now,size_t budget);
    size_t size() const;
    void forget(uint64_t source);
};
// The verdict on one shot at the moment it would be replayed. The order is the order of the refusals (the cheap and the safe first).
enum class Admit : uint8_t {yes,off,dummyUnknown,noBody,farFromUs,originFar,attack,speed,category,setFull,duplicate,stale};
const char* name(Admit);
constexpr double InterestM=250;                  // a body farther than this from our Sam is not on screen: nothing of it is replayed
constexpr double OriginMaxM=30;                  // the shot's own origin more than this from the shooter's drawn body: refused (another place, not spawned)
constexpr double AnchorMaxM=1.5;                 // the anchored origin stays within this of the sent origin
struct AdmitIn {
    bool on=true;bool dummyKnown=true;bool haveBody=true;
    double bodyToUsM=0;                           // the shooter's drawn body to our Sam
    double originToBodyM=0;                       // the sent origin to the drawn body
    bool attackOk=true;float speed=100;bool categoryOk=true;bool setRoom=true;bool duplicate=false;double ageMs=0;
};
Admit admit(const AdmitIn&);
// Where the replay starts: the shooter's drawn root plus the sent anchor in the drawn yaw frame when the shot carries one and the result
// stays within AnchorMaxM of the sent origin (the drawn body lags and is another character: its gun is where the flash belongs, never far
// from the shot); else the sent origin. true: anchored.
bool anchored(const Shot&,const double (&root)[3],float bodyYaw,double (&out)[3]);
void toYawFrame(const double (&delta)[3],float yaw,float (&out)[3]);
void fromYawFrame(const float (&rel)[3],float yaw,const double (&base)[3],double (&out)[3]);
float yawOf(const float (&forward)[3]);
// The replay's target: 150 m along the shot.
void targetOf(const Shot&,double (&out)[3]);
}
