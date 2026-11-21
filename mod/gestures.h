#pragma once
// Gestures (config `gestures`, opt-in; README "Gestures"). The game has no gesture menu outdoors: its in-game gestures
// are a player action of their own (InGameGesture, action 21), which the game's scripts start by a player message
// (the script export DSPlayerSystem_sExportedSendDSPlayerMessage). A gesture key here sends this porter one of those
// messages, the game's own way, on the game thread; nothing else is written. The porter then plays the gesture with his
// own animation network, and the animation controls every player already mirrors (controls.h: Is_InGameGesture,
// InGameGesture_Type, the Action_Rewind pulses) carry it to the partner's and the other players' games, where it plays
// on his body. game_offsets.md "Gestures" has the static record; what each message looks like is known only live.
//
//   Table    the quick keys (NumPad 1-5): the message, its argument, the request the game makes of it
//   busy     why this porter cannot gesture now (riding, falling, down, resting, already gesturing...), from his own
//            animation controls; the game's own action rules decide the rest
//   Pacer    at most one request every MinGapMs and PerMinute a minute, whatever is pressed
//   Watch    whether the game played the last request: Is_InGameGesture rose within WatchMs, and its type
#include "../core/core.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>
namespace mod::gestures {
// One quick gesture. message: the player message's name hash (CRC-32C, init 0, no final xor; the names are not in the
// executable); arg: its integer argument; kind: the request the game's message handler makes of it (0x27e0750 ->
// 0x273fba0); type: InGameGesture_Type the gesture action sets for that request (-1: not known statically).
struct Gesture { unsigned key; uint32_t message; int32_t arg; uint8_t kind; float type; const char* label; };
constexpr unsigned FirstKey=0x61;   // VK_NUMPAD1: no default game binding and none of the mod's keys
constexpr size_t Count=5;
extern const std::array<Gesture,Count> Table;
const Gesture* forKey(unsigned vk);   // nullptr: not a gesture key
int indexOf(const Gesture*);

// The porter's controls (held bools, as controls::readPorter reads them): nullptr when he may gesture, else the first
// busy control's name. Unreadable controls are busy too ("controls unreadable").
const char* busy(const std::array<uint8_t,ds::AnimationBoolBytes>& held);

class Pacer {
public:
    static constexpr uint64_t MinGapMs=2000;static constexpr unsigned PerMinute=10;
    bool accept(uint64_t now);
private:
    std::deque<uint64_t> sent_;
};

// What one key press does: request (send the message) or not, and why not.
struct Situation { bool inPlay=false; bool controlsRead=false; std::array<uint8_t,ds::AnimationBoolBytes> held{}; };
struct Decision { bool request=false; std::string why; };
Decision decide(const Gesture&,const Situation&,Pacer&,uint64_t now);

// After a request: Is_InGameGesture held within WatchMs is "played" (with the type and Temporary_Float0 the game set),
// none is "not played". One request is watched at a time; a newer one replaces it.
struct Outcome { int gesture=-1; bool played=false; float type=0, variant=0; uint64_t afterMs=0; };
class Watch {
public:
    static constexpr uint64_t WatchMs=2000;
    void requested(int gesture,uint64_t now){pending_=gesture;since_=now;}
    bool pending() const {return pending_>=0;}
    std::optional<Outcome> sample(const std::array<uint8_t,ds::AnimationBoolBytes>& held,const std::array<float,ds::AnimationFloats>& floats,uint64_t now);
private:
    int pending_=-1;uint64_t since_=0;
};
// The log line of an outcome: "GESTURE 1 played after 120 ms: InGameGesture_Type 4, Temporary_Float0 0".
std::string line(const Outcome&);

// The receiving side, for the log only (the body plays it through the mirror whatever this says): another player's
// sample shows a gesture starting (Is_InGameGesture held now and not before, or risen between samples): its type.
class Seen {
public:
    std::optional<float> feed(uint64_t player,const ds::Animation&);
    void forget(uint64_t player){on_.erase(player);}
private:
    std::map<uint64_t,bool> on_;
};

// The game's message call (Windows, pinned build, signature-checked); throws elsewhere or when the image differs.
// send(message, arg): false when the game has no player to take it (the export itself checks).
struct Api { std::function<bool(uint32_t message,int32_t arg)> send; };
Api nativeApi(discovery::Sampler&);
}
