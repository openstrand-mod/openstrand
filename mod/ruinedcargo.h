#pragma once
// A ruined package of a main order does not end the order (docs/reference/features/ruined-cargo.md; config `replace_ruined_cargo`).
//
// The game: when the contents of an order's case reach 0, its damage routine (0x2c2c1c0) calls FUN_1433AEC00(mission system,
// record, 1, 0, hit), which writes the case into the order's delivery table as destroyed (state 3). For a main order that is
// "Order failed" and Game Over. A case that goes out of the world (tar, below the ground) is destroyed outright by
// FUN_142C35670(record, reason, x): the same damage, then the break routine.
//
// Here both are kept from a case of a main order: its contents stay at 0, the game itself says "Cargo ruined" and that the order
// lacks a case, and Sam plays on. Any terminal gives a new package for it (Desk): the case he has with him is as new, one he left
// behind lies next to him. What still ends the order as in the game: a bomb, a person he carries, a voidout.
//
// The hooks decide on the game's own threads from the record alone and from the main orders the game thread published (Mains).
#include "cargo.h"
#include "codepins.h"
#include "discovery.h"
#include "image.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::ruinedcargo {
constexpr uint64_t RuinedRva=0x33aec00,DestroyRva=0x2c35670;
// The Xbox build has no second routine: its callers do the damage themselves and then call the break routine's small front (record,
// reason), which other work calls too; there only these two reasons count.
constexpr uint64_t XboxRuinedRva=0x39575a0,XboxBreakRva=0x2d8c070;
constexpr uint32_t OutOfWorld=0x25d62d,OutOfArea=0x4dcd4a9d;
constexpr uint32_t HitVoidout=0x4b222bf4;                      // the damage kind of a crater being made (0x2cf8e10)
constexpr uint32_t ThermonuclearWeapon=0x7f58da62,AntimatterBomb=0x441d9721;
constexpr uint8_t PersonCase=6;                                // DSGameBaggageListItem::TypeOfCase BodyBag: the Chiral Artist, Mama
// What the hook reads of the record it is given.
struct Piece {uint64_t mission=0;uint8_t unit=0;uint32_t item=0,name=0;uint8_t caseType=0;};   // item: the list item's id; name: the record's (+c8)
struct Mains {
    static constexpr unsigned Max=64;
    std::array<std::atomic<uint64_t>,Max> ids{};
    void set(const std::set<uint64_t>&);
    bool has(uint64_t mission) const;
};
bool explosive(uint32_t item);
bool outOfWorld(uint32_t reason);
bool kept(const Piece&,uint32_t hit,const Mains&);             // the order goes on without this case
// ---- At a terminal ----------------------------------------------------------------------------------------------------
struct Give {uint32_t index=0;uint64_t slot=0;uint32_t name=0;float life[2]{},amount=0;bool bring=false;std::array<double,3> at{};};   // bring: put it at `at`
struct Wear {float box=0,contents=0;};                         // a new one's (DSGameBaggageListItem +58, +54), in the record's order (+30, +34)
// What may happen at this moment. An open terminal is a scene to the game (TerminalOperation with Cutscene), so "Sam is in play" is
// false exactly while the desk is wanted. In the private room there is no floor of the world to put a case on: read from the game's own
// state, for this porter's PrivateRoom presence flag is up in every scene.
struct Moment {bool arm=false,desk=false;};
Moment moment(bool inPlay,bool worldKnown,bool terminal,uint64_t gameState);
struct Desk {
    // Each tick: the terminal's menu is open, what this world holds. The ruined cases of `mains` as new ones, once for each case and visit;
    // `others`: the record is a friend's case (it is replaced in that friend's game), `fresh`: what a new one's condition is.
    std::vector<Give> step(bool terminal,const std::vector<cargo::Record>&,const std::set<uint64_t>& mains,const std::array<double,3>& porter,
                           const std::function<bool(uint64_t slot)>& others,const std::function<std::optional<Wear>(const cargo::Record&)>& fresh);
    bool due(bool terminal) const {return terminal&&tries_<Tries;}   // the records are wanted this tick
    static constexpr unsigned Tries=20;                        // looks in one visit: a case can turn up a moment after the menu opens
private:
    std::set<uint64_t> given_;unsigned tries_=0;
};
// What the player reads.
std::string ruinedLine();                                      // the game itself has just named the package
std::string newLine(const std::string& name,bool brought);
// ---- The hooks --------------------------------------------------------------------------------------------------------
struct Event {uint64_t mission=0;uint8_t unit=0;bool destroyed=false;};   // destroyed: by the second routine
// What the hooks saw, for the game thread: each case once until it is read. Never blocks; a full one drops (the case is kept all the same).
class Told {
public:
    static constexpr unsigned Max=32;
    void add(const Event&) noexcept;
    std::vector<Event> take();
private:
    std::array<std::atomic<uint64_t>,Max> cells_{};
};
codepins::Table pins();std::vector<codepins::OnlyPin> xboxPins();
std::string verify(const discovery::Sampler&);                 // "" when this game is the one the routines were read in
Mains& mains();
void install(discovery::Sampler&);                             // throws with the reason; nothing is left changed then
bool installed();
void arm(bool);                                                // off: the hooks pass everything
std::vector<Event> drain();
void uninstall();
}
