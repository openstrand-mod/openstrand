#pragma once
// Thrown items seen on the other players' screens, and the war sections' shells (docs/reference/features/enemies.md "Thrown items"): the pure
// rules. A grenade, a blood grenade, a smoke or EX grenade, a launcher's shell, a MULE's spear or a war section's shell is an entity of its
// own, not a bullet, so the shot replay (shotrules.h) does not carry it. The thrower's game sees every throwable its world makes (one detour on
// DSThrowable's MsgEntityInit handler 0x292cb20, the DSShell one 0x2dfb8e0) and streams its flight as samples; the other games draw each as a
// collision-off prop of the same model along the streamed arc. The blast, the smoke and the damage stay in the thrower's world: nothing here
// creates a throwable or an explosion, so nothing here can hurt a receiver.
//
// The samples ride the shot channel (SHOT 118 / SHOTTED 119, core/broadcast.h; the relay never reads the payload): the payload's magic is
// "TH", where a shot's is "SH" (shotrules.h), so no new wire type is needed. A game that does not know "TH" refuses the payload as it refuses
// any unknown one.
//
// Also here: who a throwable's hit belongs to when the game names no attacker (a thrown case, a grenade), and the launcher authority rule
// of the war sections (WW1 500, WW2 510, Vietnam 520): the game whose porter is nearest to a shell launcher runs it, every other game's launcher
// makes no shell and draws the authority's shells.
//
// Design and the kind table from Stranded Together (native/mod/throw_rules.hpp, war_rules.hpp, enemy_rules.hpp ThrownOurs@937adbe),
// rewritten for N players: one table per source, a payload that carries several samples, the launcher's authority by distance.
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>
namespace mod::throwrules {
// DSThrowable +0x430 is the EDSWeaponId the ejector wrote (0x291a750: mov [throwable+0x430],weapon+0x12); +0x431 the mode's ammo byte. A
// DSJavelin (a MULE's pole) is its own class; a DSShell (the war sections' launchers and airplanes) too.
enum class Kind:uint8_t{None=0,Lethal,Hematic,Electric,Smoke,Ex,Shell,Spear,Enemy,Other,WarShell};
constexpr uint8_t KindMax=10;
Kind kindOfWeapon(uint8_t weapon);
Kind kindOf(uint8_t weapon,bool javelin,bool warShell);
bool drawn(Kind);
const char* kindName(Kind);
// The cutscene prop drawn for a kind (the player's own grenade parts are exact; the rest stand in with the grenade's shape: exact false).
const char* propKey(Kind,bool* exact=nullptr);
// ---- The payload -----------------------------------------------------------------------------------------------------------------------
// Little endian. Header 8 bytes: 'T' 'H' | u8 version 1 | u8 samples (1..MaxSamples) | u32 reserved, zero. Then `samples` x SampleBytes:
//    0 u8 type (1 sample, 2 end)   1 u8 kind   2 u8 flags   3 u8 weapon id   4 u16 throw id (the sender's)   6 u16 seq within the throw
//    8 u16 age (ms, capped)   10 u8 ammo byte   11 u8 0   12 f32 x3 position   24 f32 x3 velocity (m/s)   36 i16 x4 rotation (x y z w / 32767)
constexpr uint8_t Version=1;
constexpr size_t HeaderBytes=8,SampleBytes=44;
constexpr unsigned MaxSamples=16;
constexpr size_t MaxPayload=HeaderBytes+MaxSamples*SampleBytes;
enum class Type:uint8_t{Sample=1,End=2};
constexpr uint8_t FlagEnemy=1,FlagTest=2,FlagGone=4,FlagImpact=8,FlagMask=15;   // an enemy threw it; a test throw; end: the game removed it (a burst), else lost track;
                                                                                // end: the thrower's game saw it burst (a war shell's fuse ran out) at this sample's place
// A war shell's sample carries its launcher's tag in the weapon and ammo bytes (a war shell has neither): the low and high byte of a hash
// of the launcher locator's ObjectUUID, the same in every game that loaded the war section (warshell.h launcherTag). 0: not known.

constexpr float MaxCoord=1.0e6f,MaxSpeed=400.0f;
struct Sample {
    Type type=Type::Sample;Kind kind=Kind::None;uint8_t flags=0,weapon=0,ammo=0;uint16_t id=0,seq=0,ageMs=0;
    float pos[3]={},vel[3]={},q[4]={0,0,0,1};
};
bool valid(const Sample&);
// A war shell's sample carries its launcher's tag in the weapon and ammo bytes (a war shell has neither): the low and high byte of a hash
// of the launcher locator's ObjectUUID, the same in every game that loaded the war section (warshell.h launcherTag). 0: not known.
uint16_t warTag(const Sample&);
void setWarTag(Sample&,uint16_t);
// The payload of 1..MaxSamples samples, or empty when one does not encode (a kind not drawn, an unknown flag, a value out of range or not finite).
std::vector<uint8_t> encode(const Sample*,size_t n);
// Strict: the magic, the version, the count, the exact size, the reserved bytes zero, every sample valid. false: nothing is taken.
bool decode(const uint8_t* data,size_t n,std::vector<Sample>& out);
// ---- The sender --------------------------------------------------------------------------------------------------------------------------
// Whose throw goes out: a porter's (this game's own Sam), or an enemy's that this game runs (never a puppet's: the authority sends its own).
enum class Thrower:uint8_t{Unknown=0,OurSam,Enemy};
enum class SendWhy:uint8_t{Send,NoKind,NotOurs,Puppet,TooFar,Full};
constexpr double SendRangeM=200.0;
constexpr unsigned LiveMax=16;
SendWhy sendVerdict(Kind,Thrower,bool puppet,bool runsHere,double distFromSamM,unsigned live,unsigned liveMax=LiveMax);
const char* sendWhyText(SendWhy);
constexpr double SampleMs=100.0,StillResendMs=500.0,MaxLifeMs=60000.0,MovedM=0.02;
bool sampleDue(double lastMs,double nowMs,double movedM);
void velocityFrom(const double (&p0)[3],double t0Ms,const double (&p1)[3],double t1Ms,float (&v)[3]);
uint16_t ageOf(double ageMs);
// ---- The receiver ------------------------------------------------------------------------------------------------------------------------
// Where a throw is drawn now: the newest sample moved on by its velocity for the time since it came (at most PredictCapS ahead), under
// gravity while it flies (a throw slower than RestSpeed lies or rolls: no fall).
constexpr double Gravity=9.81,PredictCapS=0.15,RestSpeed=1.0;
void predict(const float (&pos)[3],const float (&vel)[3],double dtS,double (&out)[3]);
constexpr double StaleMs=1500.0,DrawM=250.0;
bool drawnHere(double distFromOurSamM);
constexpr unsigned PerSourceMax=16,SourcesMax=32;
// The receiver's bounded lifecycle, on the same game-thread clock apply/expire take. A prop drawer does not exist yet, so a
// throw's row must retire by itself or a source's 16 slots fill with finished throws and every later throw is Full:
//   RetainMs     an ended throw keeps its final sample this long (a drawer reads the end and plays its effect, then frees the slot)
//   TombstoneMs  an ended id is remembered this long, so a late frame is refused instead of restarting the retired throw
//   SourceIdleMs an owner with no rows left is forgotten after this long without a frame, freeing one of SourcesMax for a new owner
// The windows are bounds, not wire fields: a frame older than TombstoneMs may be taken as a new throw rather than remembered forever.
constexpr double RetainMs=1000.0,TombstoneMs=60000.0,SourceIdleMs=60000.0;
enum class Rx:uint8_t{None,Started,Updated,Ended,Dup,Full,Stale};   // Stale: a frame of a throw that went stale (lost) before it arrived
struct Throw {
    bool used=false;uint16_t id=0,lastSeq=0;Kind kind=Kind::None;uint8_t flags=0,weapon=0,ammo=0;float pos[3]={},vel[3]={},q[4]={0,0,0,1};
    double rxMs=0,startMs=0,endedMs=0;unsigned samples=0;bool ended=false,gone=false,impact=false;   // impact: its End said FlagImpact (it burst there)
};
uint16_t warTag(const Throw&);   // the launcher tag of a war shell's first sample (0: not a war shell, or not known)
// Every source's throws, each source with its own ids and sequence (two players' throw 1 are two throws).
class Table {
public:
    // The throw touched (null when none) and what happened. An older or repeated sequence is a Dup; an end of a throw never
    // seen is a Dup; a frame after the throw ended is a Dup (impact) or Stale (lost); an owner id of 0 is not a player: Dup.
    Rx apply(uint64_t source,const Sample&,double nowMs,const Throw** touched=nullptr);
    // The game thread calls this every tick, online or not. Throws whose samples stopped (StaleMs) end as lost and are counted;
    // ended rows are retained RetainMs, then their slots are freed; ended ids are remembered TombstoneMs; an owner with no rows
    // left is forgotten SourceIdleMs after its last frame. Returns how many throws ended as lost now.
    unsigned expire(double nowMs);
    void drop(uint64_t source,uint16_t id);               // the prop is gone: the slot is free (the ended id stays remembered)
    void forget(uint64_t source);                         // a player left
    size_t live() const;                                  // used and not ended
    std::vector<std::pair<uint64_t,const Throw*>> all() const;   // every retained throw, ended ones included (their final sample)
    size_t sources() const {return by_.size();}
private:
    static constexpr unsigned TombstonesMax=PerSourceMax;
    struct Tomb {bool used=false,impact=false;uint16_t id=0;double at=0;};   // impact: a received End; else it went stale
    struct Source {std::array<Throw,PerSourceMax> throws{};std::array<Tomb,TombstonesMax> ends{};uint8_t next=0;double lastMs=0;};
    static Rx endedFrame(const Source&,uint16_t,double nowMs);   // None: not ended; Dup: after impact; Stale: after it was lost
    static void remember(Source&,uint16_t,double nowMs,bool impact);
    std::map<uint64_t,Source> by_;
};
// ---- On the shot channel ----------------------------------------------------------------------------------------------------------------
// Both payloads travel as SHOT 118 / SHOTTED 119 and are told apart by their magic. One client rate serves both ("SH" and "TH"), so the two
// senders take turns: a shot payload goes first unless a throw is waiting and the last payload sent was a shot.
bool isThrowPayload(const uint8_t* data,size_t n);
enum class Sent:uint8_t{None,Shot,Throw};
bool shotMaySend(bool throwWaiting,Sent last);
// What a game does with throws on the channel: the samples its own world made waiting to go out, and every other player's throws taken in.
// The detour on the throwables (not built yet) calls queue(); the prop drawing (not built yet) reads table(), which retires its own
// rows in expire() so it stays bounded without one.
struct ChannelCounters {uint64_t queued=0,queueFull=0,sentSamples=0,badPayload=0,heardSamples=0,started=0,ended=0,dups=0,full=0,stale=0;};
class Channel {
public:
    static constexpr size_t OutMax=64;
    bool queue(const Sample&);                                  // false when the queue is full (the oldest stays; the new sample is lost)
    bool waiting() const {return !out_.empty();}
    std::vector<uint8_t> peek(size_t& samples) const;           // the payload of the next up to MaxSamples samples (empty: none, or they do not encode)
    void sent(size_t samples);                                  // the client took them
    void dropUnencodable();                                     // peek() found the next samples do not encode: they never will
    void clearOut(){out_.clear();}
    // One SHOTTED payload from `source` whose magic is "TH": decoded strictly and applied. false: not taken.
    bool receive(uint64_t source,const uint8_t* data,size_t n,double nowMs);
    unsigned expire(double nowMs){return table_.expire(nowMs);}
    void forget(uint64_t source){table_.forget(source);}
    const Table& table() const {return table_;}
    const ChannelCounters& counters() const {return c_;}
private:
    std::vector<Sample> out_;Table table_;ChannelCounters c_;
};
// ---- Whose hit is it ------------------------------------------------------------------------------------------------------------------------
// The game names no attacker for a thrown case or a grenade's blast. Cargo attacks 0x104..0x106 (a swung or thrown case): the porter within
// CargoM of the target. A throwable's blast: the porter whose throw came within BlastM of the target in the last BlastMs. When two porters
// fit about equally (the second within AmbiguousM of the first) nobody is credited: a wrong credit is worse than none.
constexpr bool cargoAttack(uint16_t a){return a>=0x104&&a<=0x106;}
bool throwableAttack(uint16_t a);   // the player throwables' attack ids (grenades, blood and electric grenades, smoke, the launchers' shells, the blast bodies)
constexpr double CargoM=40.0,BlastM=30.0,BlastMs=15000.0,AmbiguousM=10.0;
struct Candidate {uint64_t player=0;double distM=-1,msSince=-1;};   // distM: the porter to the target (cargo) or his throw's last place to the target (blast)
// 0: no one.
uint64_t creditedTo(uint16_t attack,bool attackerIsCargo,const std::vector<Candidate>&);
// ---- The war sections ------------------------------------------------------------------------------------------------------------------------
constexpr bool warArea(int area){return area==500||area==510||area==520;}
const char* warName(int area);
// A shell launcher's authority: the porter nearest to it within RangeM; the current authority keeps it until another is nearer by HoldM (no
// flapping while two porters stand about as far); the player id breaks an exact tie. 0: nobody in range.
constexpr double LauncherRangeM=600.0,HoldM=40.0,ShellSendM=400.0;
struct Porter {uint64_t player=0;double distM=-1;};
uint64_t launcherAuthority(const std::vector<Porter>&,uint64_t current);
// What this game does with a launcher in a war section: it fires as the game wants (Own), it makes no shell (Frozen: another game runs it and
// its shells are drawn here), or nothing is known yet (Native: the game's own, as before).
enum class Launcher:uint8_t{Native,Own,Frozen};
Launcher launcherMode(bool on,bool hooked,int area,uint64_t authority,uint64_t self);
// A war shell goes out only from the game that runs its launcher (its shell is the real one), to the players near within SendRangeM.
bool shellSent(uint64_t authority,uint64_t self,double distFromSamM,unsigned live,unsigned liveMax=LiveMax);
}
