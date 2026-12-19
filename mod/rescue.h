#pragma once
// Help a player who is down or caught by BTs, in group play (config `group_rescue`, opt-in; README "Blood for a downed
// or caught player"). Standing within ReachMetres of another player whose presence says Down or Caught (vitals.h, the
// flags every porter already sends), the rescue key gives him blood from this porter's own: a transfusion, like the
// game's blood bags. It travels through the relay's broadcast mode as a SIGNAL of kind BloodGive to the one player it
// names; his game applies it only when his own porter is down or caught by its own reading, at most one transfusion in
// ReceiveEveryMs from anyone, and answers with BloodGiven naming the helper and how much it gave; only that answer costs
// the helper the same share of his blood, and never below DonorFloorRate (core/broadcast.h; world/README.md "Pings and
// likes" for the server's checks). This file holds what the mod decides, without a game:
//
//   target       whom the key helps: the nearest shown player within ReachMetres who is down or caught;
//   Asker        the helper's side: one ask every AskEveryMs, only with enough blood, each answer matched once to an ask
//                of the last PendingMs (an answer nobody asked for costs nothing);
//   Gate         the helped player's side: each (sender, serial) once, only while his porter is down or caught, one
//                transfusion in ReceiveEveryMs from all senders (never stacking), PerSenderPerMinute from one sender;
//   transfused   his blood after a transfusion (never above the maximum) and the share given;
//   donated      the helper's blood after paying a share (never below DonorFloorRate of his maximum);
//   answerSerial the answer's serial: the share given (percent, high byte) and the ask's serial (low 24 bits);
//   lines        the info-log lines that name the other player, on both sides.
//
// In the game (rescue.cpp nativeApi): blood is the float S+0xc0 of S+0xc4, S = *(entity + 0x54e0) (testmode.h); it is
// set with the game's own blood setter 0x27400f0(S, value, 0, 0), which the full recovery and the cryptobiotes use
// (game_offsets.md, "Blood for a downed or caught player"), on the game thread, checked by its signature first.
// group_pull_free adds bounded struggle progress in the active drag, leaving escape and cleanup to the game.
// See game_offsets.md, "Assisting the BT struggle"; the cord-cut sub-state is never requested.
#include "codepins.h"
#include "vitals.h"
#include "gamelayout.h"
#include "../core/core.h"
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
namespace mod::rescue {
constexpr unsigned Key=0x4e;                    // N: free in the recorded default bindings, not one of the mod's keys
constexpr double ReachMetres=3;                 // the key's reach (the server allows broadcast::RescueReachMetres)
constexpr double GiveRate=0.25;                 // a transfusion: a quarter of the maximum
constexpr double DonorMinRate=0.5;              // the helper needs at least half his blood to give
constexpr double DonorFloorRate=0.25;           // and is never left with less than a quarter
constexpr float GaugeCeiling=1e6f;              // a maximum above this is not a blood gauge
constexpr uint64_t AskEveryMs=3000,PendingMs=15000,ReceiveEveryMs=10000,MinuteMs=60000;
constexpr unsigned PerSenderPerMinute=3;
constexpr size_t Remembered=256;
// A player shown here: his relay id, where he is (the core's State axes), whether he is shown now, his presence flags.
struct Candidate { uint64_t id=0; std::array<double,3> at{}; bool shown=false; uint16_t flags=0; };
bool needsHelp(uint16_t flags);   // Down or Caught
std::optional<uint64_t> target(const std::array<double,3>& here,const std::vector<Candidate>&,double range=ReachMetres);
// The helper's blood as a share of its maximum, or nothing when it is not a gauge (not finite, maximum <= 0 or above
// GaugeCeiling, value below 0 or above the maximum).
std::optional<double> rate(float value,float maximum);
// The answer's serial: percent (1..100) in the high byte, the ask's serial in the low 24 bits; and back.
uint32_t answerSerial(unsigned percent,uint32_t askSerial);
struct Answer { unsigned percent=0; uint32_t ask=0; };
std::optional<Answer> parseAnswer(uint32_t serial);
class Asker {
public:
    struct Ask { uint64_t target=0; uint32_t serial=0; };
    // The key was pressed with `target` (none: nobody near needs help) and the helper's blood rate (none: unknown).
    // Returns the ask to send, or why not ("" never).
    struct Press { std::optional<Ask> ask; std::string refused; };
    Press press(uint64_t now,std::optional<uint64_t> target,std::optional<double> bloodRate,uint32_t serial);
    // An answer arrived from `source`: the share given when it answers an ask of the last PendingMs to that player (each
    // ask is answered once), else nothing.
    std::optional<unsigned> answered(uint64_t source,uint32_t serial,uint64_t now);
    size_t pending(uint64_t now);
private:
    struct Pending { uint64_t target=0; uint32_t serial=0; uint64_t at=0; };
    std::deque<Pending> pending_;uint64_t last_=0;bool asked_=false;
};
class Gate {
public:
    // A transfusion asked by `sender`: "" when it may be applied now (and it is counted), else why not. `down`: this
    // porter is down or caught by his own reading (the lasting presence flags).
    std::string accept(uint64_t sender,uint32_t serial,uint64_t now,bool down);
private:
    std::deque<std::pair<uint64_t,uint32_t>> seen_;std::map<uint64_t,std::deque<uint64_t>> by_;uint64_t last_=0;bool any_=false;
};
// The helped porter's blood after a transfusion of GiveRate of the maximum, never above it, and the share given in percent
// (1..100); nothing when the gauge is not one or is full.
struct Transfusion { float value=0; unsigned percent=0; };
std::optional<Transfusion> transfused(float value,float maximum,double give=GiveRate);
// The helper's blood after paying `percent` of his maximum, never below DonorFloorRate of it; nothing when the gauge is
// not one, the share is not 1..100 or nothing can be taken.
std::optional<float> donated(float value,float maximum,unsigned percent);
// "You gave Ann blood (25%)." / "Bob gave you blood (25%)." / "Nobody near you is down or caught." The name is
// cleaned like the name tag's; "A player" without one.
std::u16string givenLine(const std::string& name,unsigned percent);
std::u16string receivedLine(const std::string& name,unsigned percent);
std::u16string refusedLine(const std::string& why);
// The game's side, on the game thread: the porter's status component (testmode::statusComponent), his blood and its
// maximum, and the game's setter.
struct Api {
    std::function<uint64_t(uint64_t entity)> status;                             // 0: not this porter's
    std::function<bool(uint64_t status,float& value,float& maximum)> read;
    std::function<bool(uint64_t status,float value)> set;
};
// The blood setter's first bytes and the drag routine's pull increment and release test, per build (codepins.h).
const codepins::Table& bloodPins();
const codepins::Table& pullPins();
Api nativeApi(discovery::Sampler&);   // throws when the setter's signature is not where the pinned build has it
}

namespace mod::rescue {
// One native kick, capped at a quarter of the release threshold. Only the caught porter's game writes this float;
// it never changes a phase, animation flag, target, timer or catcher. All addresses are re-read on the game thread.
// The drag state T is reached through the porter's controller (game_offsets.md, "Assisting the BT struggle", read live
// 2026-11-22): porter entity E, controller C = *(E+0x5460), player state P = *(C+0x54a0), T = *(P+0x8a0) (state slot 16
// of P's slots at +0x820), each by its vtable; back links P+0x30 = E, P+0x418 = C, T+0x28 = C, T+0x30 = E and
// T+0x38 = *(E+0x54c0) (the porter's parameters, where the threshold is). E+0x54c8 is the inventory, not P.
// Aliases of the layout header: godmode and its test use these names.
constexpr uint64_t PorterVtable=game::DSPlayerEntity::Vtable,ControllerVtable=game::DSPlayerController::Vtable,StateVtable=game::DSPlayerState::Vtable;
constexpr uint64_t PorterController=game::DSPlayerEntity::Controller,ControllerState=game::DSPlayerController::State;
constexpr uint64_t StatePorter=0x30,StateController=0x418,StateDrag=0x8a0;
constexpr uint64_t DragController=0x28,DragPorter=0x30,DragParams=0x38;
constexpr uint64_t PullVtable=0x3d841f8,DragRoutine=0x287f250,PullProgress=0x3c8;
struct Struggle {uint64_t entity=0,state=0;float before=0,after=0,threshold=0;};
std::optional<float> assisted(float progress,float threshold,float kick,float scale);
std::optional<Struggle> struggle(const discovery::Sampler&,uint64_t entity);
using PullWrite=std::function<bool(uint64_t,float)>;
// Re-read the entire guard and require the same snapshot before the single bounded write.
bool assist(const discovery::Sampler&,const Struggle&,const PullWrite&);
struct PullApi {
    std::function<std::optional<Struggle>(uint64_t)> read;
    std::function<bool(const Struggle&)> apply;
};
PullApi nativePullApi(discovery::Sampler&);
}
