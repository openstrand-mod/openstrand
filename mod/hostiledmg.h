#pragma once
// Victim-decides damage on our own Sam, for hostile mode (extraction D5, from Stranded Together's sam_damage and tackle_rules):
// another player's shot or vehicle reaches our game as a replay, and our game decides whether it lands. These are the pure
// rules the Sam MsgDamage filter (samdamage.h) and shotsync use: the amount cap, a short budget, whether a hit point is our
// Sam's, the gate (the same facts hostile.h's Gate reads), and which tackle slot and attack a vehicle uses.
//
// Off unless hostile mode is on: outside it every replayed hit on our Sam is dropped, and so is everything this module does
// not know to be a replay. The game's own damage (MULEs, falls, vehicles it drives) always passes untouched.
#include <array>
#include <cstdint>
namespace mod::hostiledmg {
constexpr float AmountCap=100.0f;               // one hit never takes more than this (the game's own tackle knock-down amount)
constexpr float BudgetPerWindow=150.0f;         // all hostile hits together in BudgetWindowMs
constexpr double BudgetWindowMs=1000.0;
constexpr double SamRadiusM=1.5,SamCentreUpM=1.0;   // a hit point is our Sam's within SamRadiusM of his root plus SamCentreUpM
float capAmount(float amount);                  // NaN, negative and infinite become 0; above AmountCap becomes AmountCap
void samCentre(const double (&root)[3],double (&out)[3]);
bool hitIsSams(const double (&hit)[3],const double (&centre)[3]);   // false for a non-finite point
class Budget {
public:
    // The part of `amount` still allowed in the window ending at now (0 once it is used up). A clock that went back starts over.
    float take(double now,float amount);
    void reset(){start_=-1e18;used_=0;}
private:
    double start_=-1e18;float used_=0;
};
struct Facts {bool optedIn=false,hostileRun=false,running=false,inWorld=false,down=false,safeZone=false;};
enum class Verdict : uint8_t { keep, drop, cap };
struct In {
    bool replay=false;      // the hit's bullet (or tackle) is a replay of another player's
    bool onSam=true;        // its hit point is our Sam's
    bool hostileOn=false;   // hostile mode is on here (config, server policy, run)
    Facts facts;float amount=0;
};
struct Out {Verdict verdict=Verdict::keep;float amount=0;const char* why="";};
// keep: not ours to judge (the game's own damage). drop: a replay that may not land. cap: lands with `amount`.
Out decide(const In&,Budget&,double now);
// ---- vehicle tackles (partner_tackle.cpp, atlas: the add-to-world sites 0x2F7500D and 0x2F751E3 store 0x157 into +0x9E0 and
// 0x158 into +0xA00; the emitter 0x2F8ACB9 chooses +0x9E0 for an NPC driver and a truck's slot, else +0xA00) ----------------------------
constexpr uint16_t AttackTackleMule=0x157,AttackTacklePlayer=0x158;
constexpr uint32_t SlotTackleMule=0x9E0,SlotTacklePlayer=0xA00;
constexpr double TackleMinKmh=15.0;
uint32_t tackleSlot(bool npcDriver,bool hasMuleSlot);
uint16_t tackleAttack(uint32_t slot);   // 0 for any other slot
bool tackleAttackIs(uint16_t attack);
}
