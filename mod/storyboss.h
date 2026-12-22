#pragma once
#include "image.h"
#include "hostile.h"
// Story bosses fought together in group play (opt-in `group_bosses`; README.md, "Story bosses together").
//
// Each player fights the story boss in his own save and story; the mod never spawns a story boss into a bystander's
// game and never ends a scripted boss with a catcher command. When players near each other on the broadcast relay are
// in the same understood story boss fight (BossBattle set, not a private-room replay unless Settings::replays), they elect one authoritative
// owner (nearest to the boss, with hysteresis hand-off and automatic takeover if the owner dies or leaves) over the
// relay's fight channel using FightInfo::kind 110..114 only:
//   110  StoryBossCatcher (BT story catcher: octopus / quad / ghost under BossBattle)
//   111  StoryBossWhale   (BT story whale: catcher type 2 under BossBattle)
//   112  StoryBossTitan   (BT story titan: catcher type 3 under BossBattle)
//   113  StoryBossHiggs   (human story boss: Higgs)
//   114  StoryBossCliff   (human story boss: Cliff)
//
// Other players' hits are sent to the owner as cumulative damage events (format 111) and applied incrementally to the
// owner's boss (never below Floor, never healing). The owner's authoritative health (format 110) is mirrored back to
// participants with a rate (MirrorEveryMs) and a threshold (MirrorThreshold), updating each participant's baseline so
// mirrored drops are never echoed back as local damage. When a story boss type is not understood (for example, a human
// boss whose entity health reader is not yet verified for this build, or an unknown catcher type), the mod refuses
// safely, logs why, writes nothing and leaves the player to fight alone. A bare BossBattle (no catcher, no known human
// boss flag), or a human boss with its group_boss_<name> flag on whose actor is not found yet, is first taken as a fight
// still starting (the game sets BossBattle and the arena flag through the loading screen and opening cutscene before
// the boss is spawned): it is refused only when still unrecognised BossStartGraceMs after the last look with loading,
// setup, pause or cutscene flags. A human boss with its flag off is refused at once.
#include "bts.h"
#include "catchfeed.h"
#include "titanfight.h"
#include "bossmirror_rules.h"
#include "../core/broadcast_client.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::storyboss {
constexpr uint8_t StateFormat=110,ReportFormat=111;
// The owner's story catcher place (catchercopy.h), its own message so a build that knows only the state skips it (an older
// decoder refuses a catcher state that carries a frame): 112 | kind | pos 3 x i32 cm | yaw u16 | vel 3 x i16 cm/s = 22 bytes.
// Sent every PlaceEveryMs while it moves (PlaceMoveM, PlaceTurnDeg), every PlaceKeepMs when it stands.
constexpr uint8_t PlaceFormat=112;constexpr size_t PlaceBytes=22;
// The bosses one entity follows by its place (PlaceFormat): the story catcher, the whale and the titan, each a visitor's asleep
// copy (catchercopy.h). Higgs and Cliff carry their place in the state (bossmirror.h).
constexpr bool placedKind(uint8_t kind){
#ifndef MUTANT_STORYBOSS_PLACED_CATCHER_ONLY
    return kind==ds::broadcast::StoryBossCatcher||kind==ds::broadcast::StoryBossWhale||kind==ds::broadcast::StoryBossTitan;
#else
    return kind==ds::broadcast::StoryBossCatcher;
#endif
}
constexpr uint64_t PlaceEveryMs=150,PlaceKeepMs=1000;constexpr double PlaceMoveM=0.25,PlaceTurnDeg=5.0;
constexpr size_t MaxParts=8;
constexpr uint16_t BossRange=300;
constexpr float FinishSlack=0.01f;       // percent: float noise in `was - due` (live: 0.0500305 for a visitor at the floor); a part this near the floor is finished
constexpr uint64_t FloorFinishMs=2000;     // a catcher this long at the floor in a shared fight is ended by its owner's game
constexpr float Floor=0.05f;               // percent: never write 0 (a catcher written to 0 cannot die)
constexpr float DamageThreshold=0.05f;     // percent: minimum damage step counted/applied
constexpr float MirrorThreshold=0.25f;     // percent: minimum delta written when mirroring owner's health
constexpr uint64_t StateEveryMs=250,StateKeepMs=1000;
constexpr uint64_t ReportEveryMs=250,ReportAgainMs=1000;
constexpr uint64_t MirrorEveryMs=200;
constexpr uint64_t HitKeepMs=3000;           // a visitor's hit rides in his reports this long (the owner takes each once)
constexpr uint64_t ElectionBaseMs=200,ElectionMaxMs=1500;
constexpr double HandOffMarginMetres=15.0;
// The story catcher hunts at its Sam's heels: a fixed 15 m would never let another Sam take it (the owner a few metres from
// it). Its margin is a quarter of the owner's distance, between 3 and 15 m, as a BT-area fight's (fights.h).
constexpr double CatcherMarginMinM=3.0,CatcherMarginShare=0.25;
inline double handOffMargin(uint8_t kind,double ownerDistance){
#ifndef MUTANT_STORYBOSS_CATCHER_FIXED_MARGIN
    if(kind==ds::broadcast::StoryBossCatcher){double m=ownerDistance*CatcherMarginShare;return m<CatcherMarginMinM?CatcherMarginMinM:m>HandOffMarginMetres?HandOffMarginMetres:m;}
#else
    (void)kind;(void)ownerDistance;
#endif
    return HandOffMarginMetres;}
constexpr uint64_t HandOffHoldMs=2000,HandOffCooldownMs=5000,HandOffLingerMs=250,VisitorFreshMs=2500;
constexpr uint64_t RejoinQuietMs=3000;
// After the owner's boss was defeated (a Defeated state, or a catcher closed at the floor), this game takes and hosts no fight
// for this long: its own boss is being finished by the glue (BOSSMIRROR) and must not be elected as a new fight meanwhile
// (live 2026-12-14: a visitor elected itself owner of a catcher that was dying). A boss still here after it is fought again.
constexpr uint64_t DefeatQuietMs=10000;
constexpr uint64_t BossStartGraceMs=30000;
// While in a fight (owner or visitor), a look that does not see it (BossBattle off without AfterBeatBoss, or the boss not
// read) is taken as a misread for this long before the fight is left: one bad read never drops a shared fight.
constexpr uint64_t MisreadGraceMs=1500;
constexpr double UnknownDistance=-1.0;

const char* kindName(uint8_t kind);
// Maps a catcher type (0 octopus, 1 quad, 2 whale, 3 titan, 4 ghost) to a story boss kind (110..112), or 0 if unknown.
uint8_t catcherStoryKind(uint8_t catcherType);

enum class Phase : uint8_t { Running=1, Defeated=2, HandOff=3 };
// Authoritative owner state (POST payload, format 110):
//   0 u8 format(110) | 1 u8 phase(1..3) | 2 u8 bossKind(110..114) | 3 u8 nParts(1..8)
//   4 u8 flags(bit 0: hasStagger, bit 1: mirror block) | 5 u8 bossPhase(0: none; Higgs: his phase + 1) | 6 u16 ownerDistanceDm(65535=unknown)
//   8 u64 handOffTo(nonzero iff phase==HandOff) | 16 nParts*u16 lives(pct*100) | [nParts*u16 stagger(pct*100)]
// The owner's human boss as the visitors' copies follow it (State flags bit 1 appends 26 bytes after the lives and the stagger):
//   0 u8 mflags (bit 0 defeated, 1 asleep, 2 hidden, 3 immune, 4 pose known) | 1 u8 state (Cliff +0x1f4) | 2 u32 flags word
//   (Cliff +0x1f8, Higgs +0x150) | 6 3*i32 position in cm (core axes: game x, z, y) | 18 u16 yaw (2^16 a turn) | 20 3*i16 velocity (cm/s)
// Only the two human bosses carry it; a catcher's copy stays asleep and follows by its life alone.
struct Mirror {
    bool defeated=false,asleep=false,hidden=false,immune=false,poseKnown=false;
    uint8_t state=0;
    uint32_t flags=0;
    std::array<double,3> pos{};            // core/relay axes (metres)
    float yaw=0;                           // radians
    std::array<float,3> vel{};             // m/s
    bool operator==(const Mirror&) const;
};
constexpr size_t MirrorBytes=26;
constexpr double MirrorCoordMax=2.0e6,MirrorVelMax=327.0;
struct State {
    Phase phase=Phase::Running;
    uint8_t kind=0;
    double ownerDistance=UnknownDistance;
    uint64_t handOffTo=0;
    uint8_t bossPhase=0;                   // the lives are percents of this boss phase's full life (bossPhaseOf)
    std::vector<float> lives;
    std::vector<float> stagger;            // empty unless hasStagger
    std::optional<Mirror> mirror;          // the human boss's frame (State flags bit 1)
    std::optional<titanfight::Frame> arena;
};
// The mirror as it travels (centimetres, 2^16 yaw steps): what the decoder gives back.
Mirror quantised(const Mirror&);
std::vector<uint8_t> encode(const State&);
std::optional<State> decodeState(const std::vector<uint8_t>&);
std::vector<uint8_t> encodePlace(uint8_t kind,const Mirror&);            // empty when out of range
std::optional<std::pair<uint8_t,Mirror>> decodePlace(const std::vector<uint8_t>&);   // the kind and the place (poseKnown)

// Participant damage report (POST payload, format 111):
//   0 u8 format(111) | 1 u8 bossKind(110..114) | 2 u8 nParts(1..8) | 3 u8 flags(bit 0: hasStagger, bit 1: alive)
//   4 u16 distanceDm(65535=unknown) | 6 u8 bossPhase (as in State) | 7 u8 reserved(0)
//   8 nParts*u32 cumulativeDamage(pct*1000) | [nParts*u32 cumulativeStagger(pct*1000)] | [u8 nHits(1..4) | nHits*21 bytes (Hit)]
//   (flags bit 2 says the hits are there)
// A hit a visitor landed on his own copy of a human boss, for the owner's game to apply through its own hit path (Report flags
// bit 2 appends a count byte and up to HitsMax of these, 21 bytes each): u32 seq | u16 attack | f32 amount | u32 part (0xffffffff
// none) | 3*i16 the point's offset from the boss's root in cm | u8 kind (0, or 6: Higgs's phase-2 scripted finish,
// MsgDSHiggsTarryDamage's entry kind). The same hit rides in several reports until the owner has taken it (the seq says which
// it has), so a lost report loses nothing.
struct Hit {
    uint32_t seq=0;
    uint16_t attack=0;
    float amount=0;
    uint32_t part=0xffffffffu;
    std::array<float,3> offset{};          // metres
    uint8_t kind=0;                        // bossmirror::HitKindHiggsFinish for Higgs's phase-2 finish, else 0
    bool operator==(const Hit&) const;
};
constexpr size_t HitsMax=4,HitBytes=21;
struct Report {
    uint8_t kind=0;
    bool alive=true;
    double distance=UnknownDistance;
    uint8_t bossPhase=0;                   // the reporter's boss phase: damage of another phase is not applied
    std::vector<float> damage;
    std::vector<float> stagger;            // empty unless hasStagger
    std::vector<Hit> hits;                 // empty unless a human boss's hits ride along
    bool operator==(const Report&) const;
};
std::vector<uint8_t> encode(const Report&);
std::optional<Report> decodeReport(const std::vector<uint8_t>&);

struct Part {
    uint64_t address=0;                    // where the life is written: BT catcher life (component+0x13c), titan life
                                           // (state+0x50), Higgs life (actor+0x158), Cliff life (actor+0x160)
    float percent=100.f;                   // current life in percent (0..100)
    bool hasStagger=false;
    float stagger=0.f;                     // stagger gauge in percent (0..100, higher = more staggered)
    uint8_t catcherType=0;                 // BT catcher type (0..4) when kind is 110..112
    uint32_t catcherId=0;                  // BT catcher record actor id (+0x20) when kind is 110..112 (local to this game)
    uint64_t titanDamage=0;                // titan: its damage component (the catcher base component is absent)
    uint64_t humanActor=0,humanEntity=0,humanUnitRva=0; // nonzero only for human parts
    uint8_t humanKind=0;
    uint8_t humanPhase=0;                  // Higgs: the phase whose full life the percent is of
    uint64_t titanEntity=0;                // titan: the entity whose damage component it is (the record's), as read
};
// The boss phase the parts' percents are of, on the wire: Higgs's phase + 1; 0 for every boss with one life.
uint8_t bossPhaseOf(const std::vector<Part>&);

// One look at this game.
struct Local {
    // The owner's catcher place goes out in its frames and visitors' copies follow it (catchercopy.h; group_boss_mirror): a
    // visitor's distance, which it reports only while its copy follows, is then to the one catcher, and the catcher is handed
    // off by distance like any story boss (the boss runs in the game of the Sam it is nearest).
    bool copiesFollow=false;
    bool inBoss=false;                     // BossBattle game-state flag is set
    bool isReplay=false;                   // fact 12: private-room Boss Battle replay (left to group_replays)
    bool understood=false;                 // recognised health layout; human layouts require explicit experimental opt-in
    uint8_t kind=0;                        // 110..114 when recognised, 0 otherwise
    std::string refusalReason;             // non-empty when inBoss && !understood
    bool starting=false;                   // bare BossBattle (no catcher, no known human-boss flag yet), or an enabled
                                           // human boss whose actor is not found yet
    bool settling=false;                   // loading, setup, pause or cutscene flags set during BossBattle
    std::vector<Part> parts;               // boss parts in deterministic order
    bool available=false;                  // porter readable, not loading/cutscene
    bool dead=false;
    bool caught=false;                     // the porter is caught (vitals.h): neither hands a boss over nor takes one
    bool attacking=false;                  // this game's catcher attacks (enemyattack.h): the owner keeps it until it is over
    bool defeated=false;                   // AfterBeatBoss flag rose
    std::array<double,3> at{};             // porter position in core/relay axes (metres)
    uint32_t area=0;
    double bossDistance=UnknownDistance;   // metres from porter to boss (UnknownDistance if unreadable)
    bool hasBossPos=false;
    std::array<double,3> bossPos{};        // boss position in core/relay axes, when known
    std::optional<Mirror> mirror;          // a human boss's frame, read each look (the owner posts it)
    float bossLife=-1;                     // a human boss's life now, in the game's own units (-1 unknown): the lethal guard's
    std::optional<titanfight::Frame> arena;
};

struct Api {
    std::function<void(const Part&,float percent)> hurt;
    std::function<void(const Part&,float stagger)> setStagger;
    // A visitor's hit on the owner's human boss, through the game's own hit path (damageapply.h): true when delivered.
    // `point`: where it landed, core axes.
    std::function<bool(const Part&,const Hit&,const std::array<double,3>& point)> applyHit;
    // A catcher's last hit: one real hematic hit through the game's own path instead of a write to its life. True when delivered.
    std::function<bool(const Part&)> finish;
    std::function<bool(const Part&,float percent)> titanHit;
};
// The owner's boss as the newest State left it (a visitor's side): what the copy follows.
struct OwnerFrame {
    bool have=false;
    Mirror mirror;
    float lifePercent=-1;
    uint8_t bossPhase=0;                   // as in State
    bool defeated=false;                   // the owner's State said Defeated
    uint64_t at=0;                         // when it arrived
    uint64_t placeAt=0;                    // when the owner's catcher place (PlaceFormat) last arrived; the mirror holds it
    std::optional<titanfight::Frame> arena;
};

struct Settings {
    uint8_t most=9;                        // max participants (1..32, default 9: ten Sams)
    // group_boss_replays: a private-room Boss Battle replay (fact 12) is shared like a story boss (each player starts
    // the same replay in his own game; the game spawns the boss). Off: replays are left to group_replays.
    bool replays=false;
    bool higgs=false,cliff=false;          // UNVERIFIED human readers: separate opt-ins, off by default
    // The visitors' copy of a human boss follows the owner's (frozen, placed, hidden and gauged as the owner's boss is), their hits
    // go to the owner's game one by one through the game's own hit path, and a catcher is finished by a real hit (group_boss_*).
    bool mirror=true,hits=true,finish=true;
    bool scale=true;                       // group_boss_scale: a relayed hit counts less the more players share the boss
    bool lethal=false;                     // group_boss_hits_lethal: a visitor's hit may take the owner's boss to 0 life
    // Exact actor-unit vtables; zero refuses, never scan arbitrary units. Higgs: measured live (Boss Battle replay 290);
    // Cliff: DSCliffGameActorUnit, measured live (Boss Battle replays 292-294).
    uint64_t higgsUnitRva=0x3e2b878,cliffUnitRva=0x3e2a8b0;
};

// UNVERIFIED for human bosses; evidence and live checklist: game_offsets.md, "Human story boss readers".
// Higgs's own health (static 2026-11-23, UNVERIFIED until a live read; game_offsets.md "Titan and Higgs health"): on
// his DSHiggsGameActor, phase index +0x154 (0..2), life +0x158, the full life of phase i at +0x160 + 4 i.
namespace higgs {
constexpr uint64_t UnitVtable=0x3e2b878,ActorVtable=0x3e2b738;   // DSHiggsGameActorUnit, DSHiggsGameActor (live, replay 290)
constexpr uint64_t Phase=0x154,Life=0x158,PhaseFull=0x160;
constexpr uint8_t Phases=3;
}
// Cliff's health (game_offsets.md "Cliff health", static 2026-11-23, UNVERIFIED until a live read): on his
// DSCliffGameActor, life +0x160 out of his config's MaxLife (*(actor+0xb8)+0x20). Unit and actor class seen live
// (replays 292-294: one actor in its own unit, body with DSCliffDamageComponent).
namespace cliff {
constexpr uint64_t UnitVtable=0x3e2a8b0,ActorVtable=0x3e2c958,Life=0x160,Config=0xb8,MaxLife=0x20;
}
// The titan's health (same section, UNVERIFIED): its DSCatcherTitanDamageComponent (vtable below, owner entity +0x48)
// points at a state block (+0x880) with life +0x50 and full life +0x54 (the resource's MainLife).
namespace titan {
constexpr uint64_t State=0x880,Life=0x50,Full=0x54;
}
bool humanEnabled(const Settings&,uint8_t kind);
// Exact unit match and exactly one live LOD-2 actor; no nearest-NPC guess. No stagger until its layout is known.
Local readHumanBoss(const discovery::Sampler&,mod::ImageBase base,uint8_t kind,uint64_t unitRva,
                    const std::array<double,3>& porterAt);
// Re-read the selected actor/entity and health before computing a downward, nonzero write: the value to store at
// part.address (the human boss's life; Higgs: in the same phase).
std::optional<float> humanWriteFor(const discovery::Sampler&,const Part&,float percent);
// The titan's new life for PERCENT, re-read from the same component and state block; never zero, never healing.
std::optional<float> titanLifeFor(const discovery::Sampler&,const Part&,float percent);
std::function<void(const Part&,float)> nativeHurt(discovery::Sampler&);

struct Counters {
    uint64_t hosted=0,joined=0,released=0,states=0,reports=0;
    uint64_t places=0,placesTaken=0;      // the owner's catcher place sent, and taken by a visitor (PlaceFormat)
    uint64_t statesTaken=0,reportsTaken=0,damageApplied=0,staggerApplied=0,writes=0,mirrorWrites=0;
    uint64_t mirrorSkippedRate=0,mirrorSkippedThreshold=0;
    uint64_t handOffsSent=0,handOffsTaken=0,merges=0,refusedUnknown=0,kindMismatch=0,malformed=0;
    uint64_t hitsSent=0,hitsDropped=0;     // a visitor's hits queued and the ones pushed out of the ring unsent
    uint64_t hitsTaken=0,hitsApplied=0,hitsRefused=0,hitsDup=0;   // the owner's: arrived, delivered, refused by a gate, seen already
    uint64_t finishes=0,finishFailed=0;    // a catcher's last hit through the game's own path
    uint64_t phaseMismatch=0;              // states and reports of another boss phase (Higgs), not applied
    uint64_t misreads=0;                   // looks in a fight that did not see it, waited out (MisreadGraceMs)
    uint64_t startWaits=0;                 // fights waited out as still starting (bare or human boss not spawned; once per fight)
    uint64_t catchDefeats=0,catchAnnihilates=0;   // matched catcher notify edges (catchfeed.h)
};

enum class Role : uint8_t { None, Owner, Visitor };

class StoryBoss {
public:
    StoryBoss(Settings,Api,std::function<void(const std::string&)> log);
    void tick(const Local&,ds::broadcast::Client&,uint64_t now);
    // Catcher notify feed edge (catchfeed.h): matched only against active BT story boss catcher ids (never human bosses).
    void onCatchEdge(const catchfeed::Edge&);
    void resetCatchEdges(){trackedCatchers_.clear();defeatedCatchers_.clear();annihilatedCatchers_.clear();}
    Role role() const {return role_;}
    uint64_t owner() const {return owner_;}
    uint32_t fight() const {return fight_;}
    uint8_t kind() const {return kind_;}
    bool joined() const {return role_==Role::Visitor&&joined_;}
    // Players currently sharing this fight when this game owns it (1 owner + fresh visitors); 0 when not owning.
    unsigned activePlayers(uint64_t now) const;
    // A4: damage scale for this owner's boss now (1.0 when not owning, scale off, or alone).
    float activeDamageScale(uint64_t now) const;
    const Counters& counters() const {return counters_;}
    const hostile::DamageLedger& damage() const {return damage_;}
    // A visitor: a hit this game's player landed on its copy (the applier detour captured it); it rides in the next reports.
    void noteHit(Hit,uint64_t now);
    void noteTitanDamage(float percent);
    void missingTitanDamage(Part&,float percent);
    // The mirror engine holds the copy's life now: this game's observation of it is not damage, and the owner's life is not written twice.
    void setLifeOwned(bool on){lifeOwned_=on;}
    const OwnerFrame& ownerFrame() const {return frame_;}
    // The owner's boss was defeated and this visitor's fight ended with it: true once (the visitor's own copy then gets the real defeat).
    bool takeOwnerDefeated(){bool v=ownerDefeated_;ownerDefeated_=false;return v;}
    // While this game's own boss is being given the owner's defeat (the mirror glue's hits), no new fight is started here.
    void holdDefeatQuiet(uint64_t now){if(defeatQuietUntil_<now+DefeatQuietMs)defeatQuietUntil_=now+DefeatQuietMs;}
    const std::vector<Part>& parts() const {return parts_;}
    std::vector<std::string> takeNotices();
private:
    hostile::DamageLedger damage_;
    void resetAll(ds::broadcast::Client&,const char* why,bool tellServer,uint64_t now,bool quiet);
    void handleNews(const Local&,ds::broadcast::Client&,uint64_t now);
    void handleReport(const ds::broadcast::FightNews&,const Local&,uint64_t now);
    void applyMirrored(const State&,const Local&,uint64_t now,bool force);
    void ownerTick(const Local&,ds::broadcast::Client&,uint64_t now);
    void visitorTick(const Local&,ds::broadcast::Client&,uint64_t now);
    void idleTick(const Local&,ds::broadcast::Client&,uint64_t now);
    void becomeOwner(const Local&,ds::broadcast::Client&,uint64_t now,const char* why);
    void becomeVisitor(uint64_t ownerId,uint32_t fightId,const Local&,ds::broadcast::Client&,uint64_t now);
    void postState(Phase,uint64_t handOffTo,const Local&,ds::broadcast::Client&,uint64_t now);
    void refuseUnknown(const Local&,ds::broadcast::Client&,uint64_t now);
    bool offerBeatsUs(const ds::broadcast::Offer&,const Local&,uint64_t selfId) const;
    uint64_t electionDelay(const Local&,uint64_t selfId) const;

    Settings settings_;
    Api api_;
    std::function<void(const std::string&)> log_;
    Counters counters_;
    std::vector<std::string> notices_;

    Role role_=Role::None;
    uint64_t owner_=0;
    uint32_t fight_=0,nextFight_=0;
    uint8_t kind_=0;
    std::vector<Part> parts_;
    bool refusedNoted_=false;
    uint64_t bossSince_=0;                 // first look in this BossBattle, or the last one with start-up flags
    uint64_t misreadSince_=0;              // the first look in a row, in a fight, that did not see it
    bool startNoted_=false;
    std::string lastRefusal_;
    bool offTold_=false;
    uint8_t visitorsTold_=0;

    // Election / hand-off coordination.
    uint64_t waitingSince_=0;
    bool becomeOwnerNow_=false;
    uint64_t handOffTarget_=0;
    uint64_t handOffTargetUntil_=0;
    std::map<std::pair<uint64_t,uint32_t>,uint64_t> leftAt_;

    // Owner state.
    ds::broadcast::FightInfo info_{};
    uint64_t ownedSince_=0,stateAt_=0;
    std::vector<float> postedLives_;
    struct VisitorInfo {
        std::vector<float> damage;
        std::vector<float> stagger;
        double distance=UnknownDistance;
        bool alive=true;
        uint64_t lastHeardAt=0;
        uint32_t hitSeq=0;                 // the newest hit of this visitor taken (a hit rides in several reports)
        mod::bossmirror::HitRate rate;
    };
    std::map<uint64_t,VisitorInfo> visitors_;
    uint64_t handOffCandidateId_=0,handOffCandidateSince_=0;
    uint64_t atFloorSince_=0;bool handingOff_=false;
    uint64_t handOffSentAt_=0,handOffSentTo_=0;

    // Visitor state.
    bool joined_=false,sentOnce_=false;
    std::vector<float> lastLives_,lastStagger_;
    Report mine_,sent_;
    std::pair<uint64_t,uint32_t> lastVisit_{0,0};
    Report lastMine_;
    uint64_t reportAt_=0,lastMirrorAt_=0;
    bool mirroredOnce_=false;
    std::optional<State> pendingMirror_;
    uint64_t placeAt_=0;Mirror placeSent_;bool placeSentOnce_=false;void postPlace(const Local&,ds::broadcast::Client&,uint64_t now);   // the owner's catcher place (PlaceFormat)
    bool lifeOwned_=false,ownerDefeated_=false,seenUnbeaten_=false;uint64_t defeatQuietUntil_=0;   // defeatQuietUntil_: DefeatQuietMs after the owner's defeat
    OwnerFrame frame_;
    uint32_t hitSeq_=0;
    std::vector<std::pair<Hit,uint64_t>> ring_;   // the last HitsMax hits and when they were landed
    std::set<uint32_t> trackedCatchers_,defeatedCatchers_,annihilatedCatchers_;   // BT story boss catcher record ids and matched notify outcomes
    void takeHits(const Report&,VisitorInfo&,uint64_t source,const Local&,uint64_t now);
};

// Native game reader for story bosses (game_offsets.md, "Story bosses in group play").
// Reads BT story bosses from the catcher manager (0x7bee060) + entity world pose (+0xc8) when BossBattle (bit 15) is
// set and not a private-room replay. Human bosses need their per-kind flag and an exact measured unit RVA;
// absent either, or on unreadable/ambiguous health, understood=false. Human offsets are UNVERIFIED for build 13300582.
struct CatcherDetail {
    bts::Catcher catcher;
    uint64_t titanDamage=0;                // titan: catcher.life is its damage component's state +0x50
    uint64_t titanEntity=0;                // titan: the record's entity (the component's owner when read)
    bool hasPos=false;
    std::array<double,3> pos{};            // core/relay axes (game x, game z, game y)
};
std::vector<CatcherDetail> readStoryCatchers(const discovery::Sampler&,mod::ImageBase base);
std::string actorUnitsSummary(const discovery::Sampler&,mod::ImageBase base);
// acceptReplays (group_boss_replays): a replay is a fight with BossBattle, catchers, or a recognised human arena flag.
Local readLocal(const discovery::Sampler&,mod::ImageBase base,const std::array<double,3>& porterAt,uint32_t area,
                bool available,bool dead,bool isReplay,uint64_t uiFlags,bool uiFlagsKnown,bool acceptReplays=false,
                const Settings& humans={});

// Game-free test sandbox representing one game's story boss fight (BT, human, or unknown).
class Sandbox {
public:
    void start(uint8_t kind,size_t parts=1,bool understood=true,bool hasStagger=false,const std::string& reason="");
    void startUnknown(const std::string& reason="unrecognised BossBattle state");
    // A bare BossBattle with no boss entity yet (as readLocal reads a fight still loading).
    void startPending();
    // An enabled human boss's arena flag with his actor not spawned yet (as readLocal reads it while the fight loads).
    void startHumanPending(uint8_t kind);
    void hit(size_t part,float percent);
    void addStagger(size_t part,float percent);
    void end(bool defeated=true);
    void lingerNoCatcher();                // BossBattle stays on (ending cutscene) after the catcher record disappears
    void lingerBeaten();                   // a human boss beaten: BossBattle stays on with AfterBeatBoss and no boss to read (live)
    void setBossPos(const std::array<double,3>& pos);
    void clearBossPos();
    bool dead=false,caught=false,attacking=false,isReplay=false;
    bool settling=false;                   // start-up flags (loading, setup, pause, cutscene) during BossBattle
    uint32_t area=0;
    Local local(const std::array<double,3>& porterAt,bool available=true) const;
    Api api(std::function<uint64_t()> nowFn=nullptr);

    bool active() const {return active_;}
    bool defeated() const {return defeated_;}
    uint8_t kind() const {return kind_;}
    const std::vector<float>& lives() const {return lives_;}
    const std::vector<float>& staggers() const {return staggers_;}
    // A human boss's frame the owner posts, and what the game's own hit path was handed (a fake of damageapply.h).
    std::optional<Mirror> mirror;
    float bossLife=-1;
    uint8_t humanPhase=0;   // the human part's Higgs phase (readLocal's parts[0].humanPhase)
    std::vector<Hit> hitsApplied;
    bool copiesFollow=false;   // Local::copiesFollow
    bool applyOk=true,finishOk=true,lingerOnFinish=false,linger_=false;   // lingerOnFinish: the ended catcher's boss flag stays on (the ending cutscene) with no catcher left (live)
    uint64_t finishesAtFloor=0;   // finishes made on a part already at the floor
    uint64_t finishes=0;
    uint64_t writes=0,staggerWrites=0,unkillable=0,heals=0;
    std::vector<uint64_t> writeTimes;
private:
    bool active_=false,understood_=false,defeated_=false,hasStagger_=false,hasBossPos_=false,starting_=false;
    uint8_t kind_=0;
    std::string reason_;
    std::array<double,3> bossPos_{};
    std::vector<float> lives_,staggers_;
};
}
