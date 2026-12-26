#pragma once
// Shared MULEs (enemies.cpp). Each game simulates its own enemies; what is shared is who is down. The game keeps every
// MULE as a persistent actor (game_offsets.md, "Enemies"), placed by a locator with a UUID that is the same in every
// player's game, so a MULE one player knocks out is found in the partner's game by that UUID and put down there with
// the game's own defeat function. Positions and fights are not shared.
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>
namespace mod::census { class Census; }
namespace mod::enemies {
constexpr uint8_t WireType=11;                       // the ordered event stream's type for a MULE going down
// How a MULE is down (the game's defeat kinds, the argument of its defeat function); Up = standing.
constexpr uint8_t Knocked=0,Fainted=1,Asleep=2,Dead=3,Up=255;
// `clone`: one of the mod's own MULEs (muleat.cpp: a locator UUID "openstra" + a serial counted in each game). Its
// first 8 bytes, so its key(), are the same for every clone, and it is not the same MULE in another game: the
// UUID-keyed features (Sync, the positions, worldmules) leave clones out; trap members share their state by the
// trap's own keys (trapsteer, enemyhit).
struct Mule { uint64_t address=0; uint32_t id=0; std::array<uint8_t,16> uuid{}; uint32_t state=0,flags=0,lod=0; std::array<double,3> position{}; std::array<float,9> rotation{}; bool rides=false,clone=false; };
bool isClone(const std::array<uint8_t,16>& uuid);
// A MULE that rides: its entity (the actor's pointer at +0x68, less 0x20) has a parent entity (+0x70), the truck.
// Live 2026-11-16: the five MULEs of a truck patrol had one, the same in each game, and no other MULE had any; the
// actor's teleport does not move such a MULE. `entityRef` = the actor's +0x68; false when it has no body.
bool rides(const discovery::Sampler&,uint64_t entityRef);
// Life state +0xea0 (1, 2 up; 4 down with the kind in flag bits 19..21; 3 dead; 5 removed) and flags +0xea4.
uint8_t condition(uint32_t state,uint32_t flags);
// The wire key: 52 bits of the locator UUID (wire ids stay below 2^53).
uint64_t key(const std::array<uint8_t,16>& uuid);
// Every live MULE actor of the game's actor manager (image+0x7bbb8c0) with a locator; empty when it is not there or
// unreadable. The census form reads nothing the census has read already (census.h); the sampler form takes one.
std::vector<Mule> readMules(const census::Census&);
std::vector<Mule> readMules(const discovery::Sampler&,mod::ImageBase base);
struct Down { uint64_t key=0; uint8_t kind=Knocked; };
// A MULE camp: its phase (the game's EDSMulePhase at +0x214: 0 normal, 1 return, 2 pre-caution, 3 caution, 4 evasion,
// 5 alert). From caution up the camp knows someone is there: that is what is shared. The game's force function
// asked for alert gives caution when nobody is near the camp and alert when someone is.
constexpr uint8_t CampAlert=100;                     // the event's kind for "this camp went on alert"
constexpr uint32_t AlertPhase=5,AlarmedFrom=2;   // a camp's or a MULE's phase from which somebody is looked for (2 pre-caution, 3 caution, 4 evasion, 5 alert)
inline bool alarmed(uint32_t phase){return phase>=3&&phase<=5;}
constexpr uint64_t CampWantedPhase=0x210;           // the phase the game's camp logic asks for: the one the force call looks at, the current one follows it
// Some camps are always wary: with this flag the game's camp update (0x2b614d0) puts a phase of 0 or 2 to 3 (caution) again
// at every look, so caution is where such a camp rests.
constexpr uint64_t CampFlags=0x249;constexpr uint8_t CampWary=4;
inline uint32_t restPhase(uint8_t flags){return flags&CampWary?3:0;}
// Somebody is looked for: more than what the camp does by itself.
inline bool upset(uint32_t phase,uint8_t flags){
#ifndef MUTANT_ENEMY_CAMP_WARY
    return phase>=AlarmedFrom&&phase>restPhase(flags);
#else
    (void)flags;return phase>=AlarmedFrom;
#endif
}
struct Camp { uint64_t address=0; std::array<uint8_t,16> uuid{}; uint32_t phase=0; };
std::vector<Camp> readCamps(const census::Census&);
std::vector<Camp> readCamps(const discovery::Sampler&,mod::ImageBase base);
class CampSync {
public:
    // Camps that went on alert since the last look (the first look learns), except those alerted for the partner.
    std::vector<uint64_t> observe(const std::vector<Camp>&);
    // The partner's camp went on alert: the local camp to alert, or null when unknown or already on alert.
    const Camp* wanted(const std::vector<Camp>&,uint64_t key) const;
    void applied(uint64_t key){applied_[key]=false;}
private:
    std::map<uint64_t,uint32_t> seen_;std::map<uint64_t,bool> applied_;bool primed_=false;
};
// The game's own script function that forces a camp's phase (0x2b649a0), here to alert.
std::function<void(const std::array<uint8_t,16>& uuid)> nativeAlert(discovery::Sampler&);
// The same call with phase 0: a camp in phase 2 to 5 is back to normal and tells its members so.
std::function<void(const std::array<uint8_t,16>& uuid)> nativeSettle(discovery::Sampler&);
class Sync {
public:
    // One call per look. The first look only learns. Returns the MULEs that went down since the last look, except
    // those this side put down for the partner (applied()).
    std::vector<Down> observe(const std::vector<Mule>&);
    // On joining: every MULE that is down in this game now, so the partner's game has them down too.
    static std::vector<Down> everything(const std::vector<Mule>&);
    // The partner reports a MULE down: the local actor to put down, or null when it is unknown here or already down.
    const Mule* wanted(const std::vector<Mule>&,const Down&) const;
    void applied(uint64_t key){applied_[key]=false;}
private:
    std::map<uint64_t,uint8_t> seen_,pending_;std::map<uint64_t,bool> applied_;bool primed_=false;
};
// The game's own defeat (0x2aa8000): through the damage component when the MULE has a body, by state otherwise.
std::function<void(uint64_t actor,uint8_t kind)> nativeDefeat(discovery::Sampler&);
// The native calls' code and members: the camp phase (the export's body), the defeat, the damage queue (component,
// kind+1, by the player) and its step (what the queue's flush 0x2af97d0 runs until the queue is empty); the MULE actor's
// damage component, the component's queue (count, records of 0x90 bytes) and a record's source.
constexpr uint64_t CampPhaseFn=0x2b649a0,DefeatFn=0x2aa8000,DamageQueueFn=0x2af6930,DamageStepFn=0x2b23440;
constexpr uint64_t DamageComponent=0xe90,QueueCount=0x50,QueueData=0x58,QueueRecord=0x90,RecordSource=0x64;
// "" when the pinned code nativeAlert / nativeDefeat call is there, else why not; direct: the damage queue and its step
// are there too (else the defeat goes through the game's own function only).
std::string checkAlert(const discovery::Sampler&);
std::string checkDefeat(const discovery::Sampler&,bool& direct);
// The source member of the record the damage queue appended last on `component` (0 when its queue is unreadable or empty).
uint64_t lastRecordSource(const discovery::Sampler&,uint64_t component);
}
