#pragma once
// Shared BTs (bts.cpp). Each game simulates its own BTs; the area itself is shared through the rain (weather.h). What
// is shared here: a gazer (the floating BT) one player destroys is destroyed in the partner's game, found by its
// locator UUID, which is the same in every player's game; a catcher (boss) fight one player is pulled into starts in
// the partner's game when the partner is near; and when one player's fight ends with the area cleared, the partner's
// ends the same way. game_offsets.md, "BTs".
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <vector>
namespace mod::bts {
constexpr uint8_t WireType=13;                       // the ordered event stream's type for BT news
constexpr uint32_t GazerDead=1,FightOn=2,AreaCleared=3,CatcherHurt=4;   // the event's item
constexpr double FightRange=300;                     // a fight starts for a partner within this many metres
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
// Every live gazer actor with a locator (actor manager image+0x7bbb8c0; life +0x180, flags +0x1b4).
// dynamicToo: those without a locator too (made by the mod or for the moment; uuid all zero).
std::vector<Gazer> readGazers(const discovery::Sampler&,uint64_t base,bool dynamicToo=false);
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
// The catcher manager (image+0x7bee060): fights running now and the spheres cleared so far.
struct Fights { bool readable=false; int32_t active=0,cleared=0; };
Fights readFights(const discovery::Sampler&,uint64_t base);
class FightSync {
public:
    // One call per look: FightOn when a fight starts and again every RepeatLooks while it runs (a partner who comes
    // near later joins it), AreaCleared when a sphere was cleared since the last look. The first look learns.
    // A fight that stops here without a cleared sphere (the porter voided out, died or got away) is lost: for LostQuietMs
    // after it the partner's fight news starts none here, or his fight, still running, would pull this porter straight
    // back into one (seen live 2026-11-14: a voidout, then a new fight here from the partner's repeat).
    std::vector<uint32_t> observe(const Fights&,uint64_t nowMs=0);
    bool resting(uint64_t nowMs) const {return lostAt_&&nowMs-lostAt_<LostQuietMs;}
    static constexpr int RepeatLooks=20;static constexpr uint64_t LostQuietMs=120000;
    // What the partner's news asks of this game: FightOn = start one (none runs here and the partner is in range),
    // AreaCleared = end the one running here. Otherwise nothing.
    static bool wanted(const Fights&,uint32_t what,double partnerDistance);
private:
    bool primed_=false;int32_t cleared_=0;bool active_=false;int looks_=0;uint64_t lostAt_=0;
};
// One catcher of the running fight: its life in percent of its full life (the unit the game keeps, so it compares
// across difficulties) and where that number lives (the catcher component's life, +0x13c).
struct Catcher { uint64_t life=0; float percent=0; uint8_t type=0; };
// The running fight's catchers that have a body, in the manager's record order.
std::vector<Catcher> readCatchers(const discovery::Sampler&,uint64_t base);
// One health bar for both players' catchers: what a player takes off its own is taken off the partner's.
class HealthSync {
public:
    struct Hurt { uint32_t ordinal=0; float percent=0; };
    // The life each catcher lost since the last look (the first look of a fight learns).
    std::vector<Hurt> observe(const std::vector<Catcher>&);
    // The partner's catcher lost life: the life to write to the local one, or nothing when it is not there or is
    // already going down. Never zero or less: the game only lets a catcher die on a hit of its own (Floor is left).
    std::optional<float> applied(const std::vector<Catcher>&,const Hurt&);
    static constexpr float Floor=0.05f,Least=0.01f;
private:
    std::vector<float> last_;
};
std::function<void(const Catcher&,float percent)> nativeHurt(discovery::Sampler&);
// Writes the gazer's life to zero; the game's own actor update does the rest (flag, record, the body's reaction).
std::function<void(uint64_t actor)> nativeDestroy(discovery::Sampler&);
// The same with the killer's cause written first (0 leaves the game's own) and this game's player as the killer (+0xd0), so
// this game's damage notify carries the cause and its death notify is sent (game_offsets.md, "A gazer's defeat cause").
std::function<void(uint64_t actor,uint32_t cause)> nativeDestroyAs(discovery::Sampler&);
// The game's catcher control command (0x2a928c0): 0 brings a catcher to the player, 1 returns it (area cleared).
std::function<void(uint8_t command)> nativeCatcher(discovery::Sampler&);
// The catcher command 0 (BringCatcher) at a place of the caller's (the game's axes: x, y flat, z up) instead of at this
// porter: the same checks (no fight runs, the place is in no cleared sphere), the same start (0x29fafb0 with type 8 "any",
// source 1, the default rotation) and the same marks on the actor and the manager. The game picks the territory that holds
// the place; with none nothing starts. Returns whether a catcher actor came of it (game_offsets.md, "A shown fight brought
// at the owner's place").
enum class Bring : uint8_t { Started, Running, Cleared, NoTerritory };
std::function<Bring(const std::array<double,3>& place)> nativeBring(discovery::Sampler&);
const char* bringText(Bring);
}
