#pragma once
// BTs (bts.cpp): the gazers (the floating BT) found by their locator UUID, which is the same in every player's game,
// the catcher (boss) fight state and the catchers' life, and the game's own calls that destroy a gazer, hurt a catcher
// or send one away. game_offsets.md, "BTs".
#include "codepins.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::census { class Census; }
namespace mod::bts {
constexpr uint8_t WireType=13;                       // the ordered event stream's type for BT news
constexpr double FightRange=300;                     // a fight starts for a player within this many metres
constexpr size_t MassDeath=12;                       // more gazers than this gone in one look is a reset, not kills
struct Gazer { uint64_t address=0; std::array<uint8_t,16> uuid{}; float life=0; uint32_t flags=0,lod=0,cause=0; };   // cause: +0xcc, below
// A gazer's defeat cause (actor +0xcc): the game sends it with its defeat notify (MsgMissionGameActorNotify 0x70961472,
// DSGazerGameActor::vfunc_28 at 0x2995dd2) when the life falls to zero, and a mission's script matches it (order 15 counts a
// kill only with the hematic cause 0x523d4dc0; kit re/findings-order15-todo01.md). It travels between the games as a small
// code (the server's event value is 0..1000): 1 unknown, 2 hematic, 3..5 the other causes the update compares.
constexpr uint32_t CauseHematic=0x523d4dc0;
int64_t causeCode(uint32_t cause);
uint32_t causeOf(int64_t code);   // 0: unknown (the game's own cause is left as it is)
// Flag bit 20: a gazer the game made for the moment (it removes those itself when the rain stops): not shared.
inline bool dynamic(uint32_t flags){return flags&(1u<<20);}
uint64_t key(const std::array<uint8_t,16>& uuid);
// Every live gazer actor with a locator whose UUID is not zero (actor manager image+0x7bbb8c0; life +0x180, flags
// +0x1b4). dynamicToo: those without one too (made by the mod or for the moment; uuid all zero). The census form reads
// nothing the census has read already (census.h).
std::vector<Gazer> readGazers(const census::Census&,bool dynamicToo=false);
std::vector<Gazer> readGazers(const discovery::Sampler&,mod::ImageBase base,bool dynamicToo=false);
class GazerSync {
public:
    // Gazers seen alive at the last look and destroyed now (the first look learns).
    std::vector<uint64_t> observe(const std::vector<Gazer>&);
    // On joining: every gazer of the world that is destroyed now (the game's short-lived ones left out).
    static std::vector<uint64_t> everything(const std::vector<Gazer>&);
    // The partner destroyed a gazer: the local one, or null when unknown here or already gone.
    static const Gazer* wanted(const std::vector<Gazer>&,uint64_t key);
    void applied(uint64_t key){applied_.insert(key);}
private:
    std::map<uint64_t,bool> alive_;std::set<uint64_t> applied_;bool primed_=false;
};
// A hurt gazer's life shared with the players who have the same gazer (Stranded Together's BTHP, TrollTaylor@781ee2a and @316aa91 bt_sync.cpp, bt_rules.hpp
// HpObserve/HpApplyGate): a drop of HpStep (2 %) of the most life seen for a gazer, at most every HpGapMs, is said as the life's permille of that
// most; a game that has the gazer and heard it (the one that runs it under group_gazer_authority too) lowers its copy to the same share, never raises it, never to 0 (a death is the destroy event's), and
// its own write is not said back. What two players do at the same time adds up: with the life goes `dealt`, how much of it this game's player took
// altogether (permille, not what was written here), and the server answers with what is left after everyone's (world/api.cpp). No authority needed. The transport is the server's `bosslife` event with HpKeyBit set in the key (the server keeps
// one entry per key, replaced by the next say; a server or mod that knows no gazer life ignores a key it has no boss for), said only while another
// player is near and again every HpRefreshMs while the gazer is below its full life (a player who comes later hears it). A copy that
// the authority scheme (group_gazer_authority) lets another game run is `mute`: its blows go there as hits, so none is counted twice.
constexpr uint64_t HpKeyBit=uint64_t(1)<<52;
constexpr float HpStep=0.02f,HpApplyLeast=0.005f;
constexpr uint64_t HpGapMs=500,HpRefreshMs=5000,HpHoldMs=30000,HpSettleMs=3000;
class GazerHp {
public:
    struct Say { uint64_t key=0;uint16_t permille=1000,dealt=0; };
    struct Write { uint64_t key=0,address=0;float life=0,was=0; };
    using Skip=std::function<bool(uint64_t key)>;
    // This game's gazers: the lowered ones to say (nothing while nobody is near; a rise only moves the baseline; the first look learns).
    // `skip`: not looked at at all. `mute`: looked at (full and baseline learned, a later apply works) but never said: a copy that is not
    // the authority's, whose lost life goes to its authority as a hit and comes back as the authority's share.
    std::vector<Say> observe(const std::vector<Gazer>&,uint64_t now,bool nearby,const Skip& skip={},const Skip& mute={});
    // A say heard (the key without HpKeyBit): kept for HpHoldMs until this game has the gazer.
    void heard(uint64_t key,uint16_t permille,uint64_t now);
    // The copies to lower now (their baselines move, so they are not said back); a heard say whose gazer is dead or refused leaves.
    // `mute` as above: a blow not said yet is not kept as this player's.
    std::vector<Write> apply(const std::vector<Gazer>&,uint64_t now,const Skip& skip={},const Skip& mute={});
    size_t pending() const {return heard_.size();}
    float fullOf(uint64_t key) const {auto t=track_.find(key);return t==track_.end()||!t->second.have?0.f:t->second.full;}   // the most life seen for it (0: not learned)
    struct Counters { uint64_t said=0,heard=0,written=0,held=0; };
    const Counters& counters() const {return c_;}
private:
    // wrote, was, wroteAt: a life written here for the others and not seen in the game's list yet. The list is read before it is written, so the next
    // looks still show the old life: that is no recovery, and the written life, once it shows, is no blow of this player (live gzh1: it was, and ran on by itself).
    struct Track { float full=0,base=0,wrote=0,was=0;uint64_t sentAt=0,wroteAt=0;bool have=false,sent=false; };
    struct Heard { uint16_t permille=1000;uint64_t at=0; };
    struct Own { float dealt=0,told=0; };                 // of the most life, in permille: taken by this game's player, and said
    std::map<uint64_t,Own> own_;                            // kept while the gazer is out of sight, until it dies
    std::map<uint64_t,Track> track_;std::map<uint64_t,Heard> heard_;bool near_=false;Counters c_;
};
// The catcher manager (image+0x7bee060): fights running now and the spheres cleared so far.
struct Fights { bool readable=false; int32_t active=0,cleared=0; };
Fights readFights(const discovery::Sampler&,mod::ImageBase base);
// One catcher of the running fight: its life in percent of its full life (the unit the game keeps, so it compares
// across difficulties) and where that number lives (the catcher component's life, +0x13c).
// `id`: the fight record's actor id (+0x20), this game's own (the ids differ between games): it stays while the catcher
// lives, so it says which catcher is which from one look to the next. `key`: the same catcher in every game (catcherKey).
struct Catcher { uint64_t life=0; float percent=0; uint8_t type=0; uint32_t id=0; uint64_t key=0; };
// A catcher's identity across games: its territory's UUID (the record's +0x30 -> DSCatcherTerritoryLocator +0x8,
// authored, the same in every game: live 2026-12-07) and its type, folded to 44 bits, then `nth`, the catchers of that
// territory and type before it in record order. Below 2^52. A territory not read is all zero: then the type and `nth`.
uint64_t catcherKey(const std::array<uint8_t,16>& territory,uint8_t type,uint8_t nth);
// The running fight's catchers that have a body, in the manager's record order.
std::vector<Catcher> readCatchers(const discovery::Sampler&,mod::ImageBase base);
// One health bar for both players' catchers: what a player takes off its own is taken off the partner's. Catchers
// are matched by key, never by their place in the list: a record not read for one look moves nothing.
class HealthSync {
public:
    struct Hurt { uint64_t key=0; float percent=0; };
    // The life each catcher lost since the last look (a catcher seen for the first time learns; a look with no catcher
    // forgets them all).
    std::vector<Hurt> observe(const std::vector<Catcher>&);
    // The partner's catcher lost life: the life to write to the local one, or nothing when it is not there or is
    // already going down. Never zero or less: the game only lets a catcher die on a hit of its own (Floor is left).
    std::optional<float> applied(const std::vector<Catcher>&,const Hurt&);
    static constexpr float Floor=0.05f,Least=0.01f,FinishSlack=0.01f;   // FinishSlack: float noise in `was - due` (live 0.0500305 for a visitor at the floor)
private:
    std::map<uint64_t,float> last_;
};
// The catcher with this key in the list, or none.
std::optional<size_t> indexOf(const std::vector<Catcher>&,uint64_t key);
// A fight's catchers at fixed places: each catcher (by its id) keeps the place it was first seen at, in record order,
// while the fight runs. place() gives this look's list in that order; a catcher not read this look stays at its place
// as a gap (life 0, its last percent). forget() when the fight is over.
class Slots {
public:
    static constexpr size_t MaxSlots=32;
    std::vector<Catcher> place(const std::vector<Catcher>&);
    void forget(){slots_.clear();}
private:
    std::vector<Catcher> slots_;
};
std::function<void(const Catcher&,float percent)> nativeHurt(discovery::Sampler&);
// Writes the gazer's life to zero; the game's own actor update does the rest (flag, record, the body's reaction).
std::function<void(uint64_t actor)> nativeDestroy(discovery::Sampler&);
// The same with the killer's cause written first (0 leaves the game's own) and this game's player as the killer (+0xd0), so
// this game's damage notify carries the cause and its death notify is sent (game_offsets.md, "A gazer's defeat cause").
std::function<void(uint64_t actor,uint32_t cause)> nativeDestroyAs(discovery::Sampler&);
// The game's catcher control command (0x2a928c0): 0 brings a catcher to the player, 1 returns it (area cleared).
std::function<void(uint8_t command)> nativeCatcher(discovery::Sampler&);
// The pinned prologues of the catcher bring's calls and of the catcher command, each with the Xbox app's own bytes (bts.cpp).
const codepins::Table& bringTable();
const codepins::Pin& commandPin();
std::string bringPins(const discovery::Sampler&);   // "" when the four bring functions read as pinned for this build
// The catcher command 0 (BringCatcher) at a place of the caller's (the game's axes: x, y flat, z up) instead of at this
// porter: the same checks (no fight runs, the place is in no cleared sphere), the same start (0x29fafb0 with type 8 "any",
// source 1, the default rotation) and the same marks on the actor and the manager. The game picks the territory that holds
// the place; with none nothing starts. Returns whether a catcher actor came of it (game_offsets.md, "A shown fight brought
// at the owner's place").
enum class Bring : uint8_t { Started, Running, Cleared, NoTerritory };
std::function<Bring(const std::array<double,3>& place)> nativeBring(discovery::Sampler&);
const char* bringText(Bring);
}
