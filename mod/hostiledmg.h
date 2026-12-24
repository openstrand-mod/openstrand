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
#include <optional>
#include <string>
namespace mod::hostiledmg {
// How hard players can hurt each other: the server's rule hostile_damage. Stamina (what players were promised): a hit costs stamina
// at most, never blood or cargo; replayed gunfire does nothing, because its damage message is dropped and the stamina path belongs to
// the shove and to the strikes the victim's game decides itself. Full: replayed gunfire and strikes cost blood, within the caps below.
// Job: what the job says (docs/design/shootout.md): full in a job whose players may shoot each other, stamina in every other. As a rule and as a consent
// only: what applies in a run is one of the first two (of).
enum class Level : uint8_t { Stamina, Full, Job };
const char* levelName(Level);
std::optional<Level> levelOf(const std::string&);   // "stamina", "full", "job"; nullopt for anything else (an older server's silence is the caller's: stamina)
// The level a player's consent allows: consent to full covers all; consent to what the job says covers that and stamina; consent to stamina covers stamina only.
bool covers(Level consent,Level server);
Level of(Level rule,bool jobShoots);
constexpr float AmountCap=100.0f;               // the default of the server's hostile_hit_cap: one hit never takes more than this (the game's own tackle knock-down amount)
constexpr float BudgetPerWindow=150.0f;         // the default of hostile_budget: all hostile hits together in BudgetWindowMs
constexpr double BudgetWindowMs=1000.0;
constexpr double SamRadiusM=1.5,SamCentreUpM=1.0;   // a hit point is our Sam's within SamRadiusM of his root plus SamCentreUpM
float capAmount(float amount,float cap=AmountCap);   // NaN, negative and infinite become 0; above the cap (a non-finite or non-positive cap is the default) becomes the cap
void samCentre(const double (&root)[3],double (&out)[3]);
bool hitIsSams(const double (&hit)[3],const double (&centre)[3]);   // false for a non-finite point
class Budget {
public:
    // The part of `amount` still allowed in the window ending at now (0 once it is used up). A clock that went back starts over.
    float take(double now,float amount,float limit=BudgetPerWindow);
    void reset(){start_=-1e18;used_=0;}
private:
    double start_=-1e18;float used_=0;
};
struct Facts {bool optedIn=false,hostileRun=false,running=false,inWorld=false,down=false,safeZone=false;
    Level level=Level::Stamina;float hitCap=AmountCap,budget=BudgetPerWindow,roundBlood=0;};   // roundBlood: the server's hostile_round_blood (0: the game's own effect only)   // the server's hostile_damage, hostile_hit_cap and hostile_budget (once it said them)
enum class Verdict : uint8_t { keep, drop, cap };
struct In {
    bool replay=false;      // the hit's bullet (or tackle) is a replay of another player's
    bool onSam=true;        // its hit point is our Sam's
    bool hostileOn=false;   // hostile mode is on here (config, server policy, run)
    Facts facts;float amount=0;
};
// Why a replay did not land (Out::reason), counted in the SHOTS line: 0 landed or not ours to judge, then these.
enum Reason : uint8_t { ReasonLanded=0, ReasonNotSam=1, ReasonOff=2, ReasonLevel=3, ReasonRun=4, ReasonBudget=5, ReasonUnread=6, ReasonNoSam=7, ReasonNoAmount=8, ReasonCount=9 };
struct Out {Verdict verdict=Verdict::keep;float amount=0;float blood=0;   // blood: what the victim's game takes on top of the game's own effect (hostile_round_blood, within the cap and the budget)
   const char* why="";uint8_t reason=ReasonLanded;};
// The blood a round's loss leaves: value - loss, never below BloodFloorShare of the maximum (a round of the mod never downs a player: the game's own down rule
// is not read here and stands as the game has it). nullopt: not a gauge (not finite, maximum not in (0, 1e6], value not in (0, maximum]), no loss, or
// the blood is at the floor already.
constexpr float BloodFloorShare=0.2f;
std::optional<float> bloodAfter(float value,float maximum,float loss);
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
