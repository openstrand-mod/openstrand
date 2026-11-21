#pragma once
// Carrying another player in group play (config `group_carry`, opt-in; README "Carrying another player"). Standing within
// ReachMetres of another player whose presence says Down or Caught (vitals.h, the flags every porter already sends), the
// hand-over key (H) asks to carry him. His game agrees only while its own porter is down or caught by its own reading,
// it is in play and holds nothing else; from then on his porter is held at the carrier's back with the passenger code's
// "hold at a place" (passenger.h Api hold/move, game_offsets.md "Riding along"), moved there every tick and frame from
// where the carrier's body is drawn in his game. The carrier's game draws the carried player's body at his own back
// (the body the mod already draws for that player, placed there instead of where his presence says). Either key press
// ends it: the carried player gets down, the carrier sets him down. Both games agree through the relay's broadcast mode
// (core/broadcast.h SIGNAL kinds 73..76, each naming one player; world/README.md "Pings and likes"):
//
//   73 Ask     carrier -> the player to carry; serial: the carry's serial (low 24 bits)
//   74 Accept  carried -> carrier; the ask's serial: from now on they carry/are carried
//   75 End     either way; serial: why (high byte) and the carry's serial (low 24 bits). A refusal is an End too.
//   76 Hold    carrier -> carried every HoldEveryMs while he carries: a carried player who hears none for HoldLostMs
//              gets down by himself, and one who hears a Hold for a carry he is not in answers End (a lost End heals).
//
// Each End is sent twice, EndAgainMs apart (a datagram can be lost). Either side ends it by itself when the other is not
// shown for GoneMs, or a game event starts here. Sends that the client's rate refuses (one signal every 500 ms, 20 a
// minute, shared with pings and likes) wait in a small outbox and go on a later tick, dropped after OutboxMs.
//
// This file holds what the mod decides, without a game: whom the key asks, the Link (both roles), the place at the
// back, the lines. mod.cpp sends and receives, holds the porter and places the body.
#include "puppet.h"
#include "../core/core.h"
#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <utility>
#include <vector>
namespace mod::carryplayer {
constexpr unsigned Key=0x48;                    // H: the hand-over key (handover.h); a down or caught player near takes the press first
constexpr double ReachMetres=3;                 // the key's reach (the server allows broadcast::CarryReachMetres)
constexpr uint64_t AnswerWaitMs=5000;           // an ask with no answer by then is over
constexpr uint64_t HoldEveryMs=8000,HoldLostMs=20000;
constexpr uint64_t GoneMs=3000;                 // the other not shown this long: over
constexpr uint64_t EndAgainMs=1000;             // each End once more after this
constexpr uint64_t OutboxMs=5000;               // a send the rate held back is dropped after this
constexpr size_t OutboxMax=8,Remembered=64;
// Where the carried porter is held, from the carrier's transform: behind him and up, facing as he does (metres). The
// values are a first guess for a body on the back; the live check tunes them (README "Carrying another player").
constexpr double BackBehind=0.35,BackUp=0.25;
enum class Msg:uint8_t{Ask=73,Accept=74,End=75,Hold=76};
bool isCarryKind(uint8_t kind);
// Why a carry ended or was refused (an End's high byte).
enum class Why:uint8_t{GotDown=1,SetDown=2,Lost=3,NotDown=4,Busy=5,Event=6,Gone=7,NoAnswer=8};
const char* whyName(Why);
uint32_t endSerial(Why,uint32_t carry);
struct EndInfo { Why why=Why::Lost; uint32_t carry=0; };
std::optional<EndInfo> parseEnd(uint32_t serial);
inline uint32_t carrySerial(uint32_t s){return s&0xffffffu;}
// A player shown here: his relay id, where he is (the core's State axes), whether he is shown now, his presence flags.
struct Candidate { uint64_t id=0; std::array<double,3> at{}; bool shown=false; uint16_t flags=0; };
bool needsCarry(uint16_t flags);   // Down or Caught
std::optional<uint64_t> target(const std::array<double,3>& here,const std::vector<Candidate>&,double range=ReachMetres);
// The carried porter's hold place from the carrier's transform (game axes, rows right, forward, up).
puppet::Transform backPlace(const puppet::Transform& carrier,double behind=BackBehind,double up=BackUp);
// The same place in the core's State axes (y up) from the carrier's State position and yaw (double.h fromState's axes):
// where the carrier's game draws the carried player's body.
std::array<double,3> backState(const std::array<double,3>& carrier,double yaw,double behind=BackBehind,double up=BackUp);
enum class Role:uint8_t{None,Asking,Carrying,Carried};
const char* roleName(Role);
// H is the hand-over's key too (handover.h; handover_key is H by default). With both on and the same key, each press
// goes to exactly one of them, decided once before either looks at the key: to carrying while a carry goes on here
// (asking, carrying or carried: H again ends it) or while a player near is down or caught (target() names him), to the
// hand-over otherwise. Neither ever takes the press the other was given.
enum class KeyOwner:uint8_t{None,Carry,Handover};
KeyOwner keyOwner(bool carryOn,bool handoverOn,Role role,bool carryTarget);
const char* keyOwnerName(KeyOwner);
// What one call asks of the game: lines to tell (with the other player's id), whether to start or stop holding this
// porter at the carrier's back, rows for the mod log.
struct Line { enum Kind:uint8_t{Carrying,Carried,SetDown,GotDown,TheyGotDown,SetYouDown,Refused,NoAnswer,LostThem,LostCarrier,Nobody,NotNow} kind=Nobody; uint64_t id=0; Why why=Why::Lost; };
struct Step { std::vector<Line> lines; bool hold=false,release=false; std::vector<std::string> log; };
struct Send { Msg msg=Msg::Ask; uint64_t to=0; uint32_t serial=0; uint64_t at=0; };
class Link {
public:
    // The key was pressed. target: whom it would carry (none: nobody down or caught near); free: this porter may carry
    // (in play, on foot, no game event, not riding along). serial: a fresh serial (not 0).
    Step press(uint64_t now,std::optional<uint64_t> target,bool free,uint32_t serial);
    // A signal of a carry kind arrived from `from`. down: this porter is down or caught by its own reading; free: it
    // may be held (in play, no game event, not riding along, the hold available).
    Step receive(uint64_t now,Msg,uint64_t from,uint32_t serial,bool down,bool free);
    // Every tick: whether the other player is shown here now, whether a game event runs here.
    Step tick(uint64_t now,bool otherShown,bool event);
    // The outbox: the next send due, the one queued for the earliest time (the caller sends it and calls sent(), or
    // leaves it for a later tick). A send not made within OutboxMs of its time is dropped.
    std::optional<Send> next(uint64_t now);
    void sent();
    size_t queued() const {return out_.size();}
    Role role() const {return role_;}
    uint64_t other() const {return other_;}
    uint32_t serial() const {return serial_;}
    // Counters for the status block.
    struct Counts { uint64_t asked=0,carried=0,beenCarried=0,ended=0,refused=0,dropped=0; };
    const Counts& counts() const {return n_;}
private:
    void queue(Msg,uint64_t to,uint32_t serial,uint64_t now);
    std::deque<Send>::iterator earliest();
    void end(Step&,Why,uint64_t now,Line::Kind told);   // ends the carry now and tells the other (twice)
    Role role_=Role::None;uint64_t other_=0;uint32_t serial_=0;uint64_t since_=0,heard_=0,sentHold_=0,goneSince_=0;bool gone_=false;
    std::deque<Send> out_;std::deque<std::pair<uint64_t,uint32_t>> asks_;Counts n_;
};
// The info-log lines: "You are carrying Ann." / "Bob is carrying you. Press H to get down." / ... The name is cleaned
// like the name tag's; "A player" without one.
std::u16string line(const Line&,const std::string& name);
}
