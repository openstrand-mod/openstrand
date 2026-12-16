#pragma once
// Whether a catcher is attacking: it is at its Sam or charging at it, or its animation records name an attack. From its
// animation records (the MorphemeAnimationManager's, enemyanim.h's layout: 48
// bytes each, the kind at +0xd: 0 bool, 1 float; the value at +0x20). One catcher entity (fights.h, storyboss.h): the
// catcher runs in the game of the Sam it engages, and is handed to a nearer Sam only while it hunts. An attack once begun
// is never handed over: a hand-over starts the catcher's AI again in the other game, and a wind-up there would begin anew.
//
// Live (2026-12-15, a BT-area catcher, no godmode, sampled every 15 ms): it hunts with Move and Step and searches with
// gestures (Gesture_Type 3, 4, 7 with Gesture_Continue, no attack); its attack is a crouch (Squat) and a pounce (a
// one-frame Jump), twice, and the grab 2 s after the first crouch. Rush, Long_Range_Attack, Spit, Dive, Annihilation,
// Disallow_Interruption_Stop and Gesture_Hit are the records' other attack names. Their pulses last a frame: they are
// read every frame, and a lock holds TailMs after the last one.
//
// Live (2026-12-15, the in-game look every 250 ms): each attack is a charge from about 21 m to 3 m in 1.5 s (about 12 m/s),
// then the catcher circles its Sam at 3 to 7 m and goes for it again; hunting, it walks at about 3.5 m/s. The look reads the
// records only 13 to 16 times a second, so a one-frame pulse is mostly missed: the distance and its closing speed are the
// main signal, the records a second one.
//
// Pure: the caller reads the records and the distance.
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace mod::enemyattack {
constexpr std::array<const char*,9> AttackNames{"Squat","Jump","Rush","Long_Range_Attack","Spit","Dive","Annihilation",
    "Disallow_Interruption_Stop","Gesture_Hit"};
// The story catcher (order 16, 54 records, a set of its own; live 2026-12-15, no godmode): it acts by gestures held 1 to
// 2 s (Gesture with Gesture_Type_1 3, 15, 11, 1 or 5) every 6 to 8 s, all of them its fight's wind-ups and blows; the
// grab that ended the run was type 5, then Gesture_Target_Enable. Its gesture is an attack; a BT-area catcher gestures
// while it searches too, so its own list leaves Gesture out.
constexpr std::array<const char*,5> StoryAttackNames{"Gesture","Gesture_Target_Enable","Continuous_Gesture","CaptureWait","Jump_Warp_Enabled"};
// The walking enemies (MULEs; 2026-12-15 live, mulesam engage/switch, read every frame): Combat is set for one frame as
// an attack starts (a jog attack at 3.6 m with CombatID 1 and JogAttack, a melee swing at 0.8 m with CombatID 3);
// Posture_Fire is its fighting stance, held for seconds while it strafes, not an attack. A shot (the weapon's per-frame
// count) is one too: the caller adds it.
constexpr std::array<const char*,1> HumanAttackNames{"Combat"};
// Cliff (the replay 292, 2026-12-15, 101 records): he fights from 80 to 100 m, aiming (Posture_Fire, held about 4 s: his
// wind-up) and by gestures held 2 to 8 s; a walker's Combat too. The whale's set is the story catcher's (Gesture with
// Gesture_Type_1 9 live).
constexpr std::array<const char*,3> CliffAttackNames{"Combat","Posture_Fire","Gesture"};
// The titan (the replay 289, 2026-12-15, 44 or 45 records): its combos, its grab (Annihilation: held from when it goes
// for a Sam until the grab ends, a minute or more, the Sam lifted up to it), the grab's wind-up, and the hunters and
// jellyfish it calls. Not Tentacle (held the whole fight until the titan is down: a stance). Its grab is never cut short
// (Lock::uncapped): handed over mid-grab, the held Sam read 0 m from it and took the titan back (live 2026-12-16).
constexpr std::array<const char*,5> TitanAttackNames{"Combo","Prepare_Annihilation","Annihilation","Spawn_Hunter","Spawn_Jellyfish"};
// Higgs (the replay 290, 2026-12-15, 85 records, no Combat): he shoots in bursts of about 4 s (Fire_Primary held),
// reloads about 7 s, inside a Posture_Fire stance that lasts the whole volley.
constexpr std::array<const char*,1> HiggsAttackNames{"Fire_Primary"};
enum class Set : uint8_t {BtCatcher,StoryCatcher,Human,Cliff,Titan,Higgs};
constexpr size_t RecordBytes=48,KindAt=0xd,ValueAt=0x20;
// The animation manager (btprobe::animationManagerOf): its record count and the address of its records.
constexpr uint64_t ManagerRecordsAt=0x50,ManagerSlotsAt=0x58;
constexpr uint64_t TailMs=2500;
// The indices of the attack records among a manager's record names (empty: none of them; its records lock nothing).
// set: whose names (AttackNames a BT-area catcher's, StoryAttackNames the story catcher's, HumanAttackNames a walker's).
std::vector<size_t> attackRecords(const std::vector<std::string>& names,Set set=Set::BtCatcher);
// Whether any of those records is set in `records` (count records of RecordBytes): a bool not 0, a float not 0 (and
// finite). A record of another kind (a vector) or past the end counts as not set.
bool attacking(const uint8_t* records,size_t count,const std::vector<size_t>& at);
// The first of `at` set (its place in `at`, for the log's "by" a record's name), or -1.
int attackingBy(const uint8_t* records,size_t count,const std::vector<size_t>& at);
constexpr double CloseM=10;          // at its Sam: circling it, going for it
constexpr double ChargeMps=7;        // closing faster than this: a charge (hunting is about 3.5 m/s)
constexpr double ChargeFromM=30;     // a charge starts within this
constexpr uint64_t ChargeSpanMinMs=100;
// The catcher's distance to the Sam whose game runs it, read at each look: at that Sam or charging at it.
class Engage {
public:
    void see(double distance,uint64_t now);   // a negative distance: unknown (forgets the last)
    bool engaged() const {return engaged_;}
private:
    double last_=-1;uint64_t lastAt_=0;bool engaged_=false;
};
// Locked while an attack is seen and TailMs after the last sight, at most MaxHoldMs in a row: then it opens for
// ReleaseMs whatever is seen (long enough for a nearer Sam to take the enemy: the hold and the heard word), so an enemy
// that never stops (a Demens fires every 0.9 s, live 2026-12-15, at a Sam 40 m off) is not kept from the Sam beside it.
constexpr uint64_t MaxHoldMs=8000,ReleaseMs=3000;
class Lock {
public:
    // capped (the default): held MaxHoldMs, then open ReleaseMs (a gunner that never stops); uncapped: held while it attacks
    // (a titan's grab, which must end in the game it began in).
    void setCapped(bool capped){
#ifndef MUTANT_ENEMYATTACK_ALWAYS_CAPPED
        capped_=capped;
#else
        (void)capped;
#endif
    }
    void see(bool attackingNow,uint64_t now);
    bool locked(uint64_t now) const;
    uint64_t lastSeen() const {return seen_;}
private:
    uint64_t seen_=0,since_=0,openUntil_=0;bool ever_=false,capped_=true;
};
}
