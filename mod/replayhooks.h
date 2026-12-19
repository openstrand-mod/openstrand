#pragma once
// The Boss Battle replay path, seen from four call sites (game_offsets.md, "Boss replays"). Installed for the lab
// (`puppet.cargo replaylog 1`, which also logs every record) and for `group_replays` (which needs the started mission
// and the menu code: groupreplay.h). Each call goes through a stub (12 bytes of padding near it) into the mod, which
// records what it sees and calls the game's function as before:
//
// - Accept: the Boss Battle menu's accept (0x30ee879 -> 0x307a4f0); rcx is the menu data D, whose +0x20 the game has
//   just set to the code (0x1f + row) and +0x30 is the row.
// - Blackboard: the private room's player logic hands the code on (0x27677ef -> 0x273fe10(rcx, 0x1a, 1, 0)); the code
//   is still D+0x20 (D = *(*(image+0x7c00128)+0x318)); rcx is recorded (which object the game passes).
// - Script: the room script's RequestMissionStart finds the mission (0x33c9c45 -> 0x333b890(S+0xa8, resource)); the
//   record found has the mission id at +0x38.
// - Start: every mission start request is checked (0x33b80bc -> 0x33b0bc0(S, id, 0)); the result is the check's.
//
// Every byte (the five-byte call, the callee's first bytes, the padding) is checked first; nothing is changed on a
// mismatch. The records are kept in a small ring the mod drains on the game thread.
#include "discovery.h"
#include <cstdint>
#include <string>
#include <vector>
namespace mod::replayhooks {
enum class Kind : uint8_t { Accept=1, Blackboard=2, Script=3, Start=4 };
// Accept: a=code, b=row. Blackboard: a=code, b=rcx, c=index. Script: a=resource, b=record, c=mission id (0: none).
// Start: a=mission id, b=the check's result (0 or 1).
struct Record { Kind kind=Kind::Accept; uint64_t a=0,b=0,c=0; };
constexpr size_t Ring=64;
// One of the four sites: the call (in its caller), the callee, the padding behind code the stub is put into, and the callee's
// first bytes. The pinned build's pinned-build RVAs; the Xbox build's are its own (image.h BuildOnly), for it inlines
// the accept's getter and moved the others.
// The sites' places (pinned-build RVAs; the Xbox build's own build offsets where marked), named here as the layout audit asks.
namespace at {
constexpr uint64_t AcceptCall=0x30ee879,AcceptTarget=0x307a4f0,AcceptPad=0x30ee89f,BlackboardCall=0x27677ef,BlackboardTarget=0x273fe10,BlackboardPad=0x27679fe,
    ScriptCall=0x33c9c45,ScriptTarget=0x333b890,ScriptPad=0x33c9c6e,StartCall=0x33b80bc,StartTarget=0x33b0bc0,StartPad=0x33b8710;
constexpr uint64_t XboxAcceptCall=0x366ca49,XboxAcceptTarget=0x355af80,XboxAcceptPad=0x366cab4,XboxBlackboardCall=0x28dbe21,XboxBlackboardTarget=0x27c4e60,XboxBlackboardPad=0x28dc401,
    XboxScriptCall=0x399f19e,XboxScriptTarget=0x3982280,XboxScriptPad=0x399f1c4,XboxStartCall=0x3953e26,XboxStartTarget=0x3953720,XboxStartPad=0x3953fc4;
constexpr uint64_t MissionFact=0x33acd40,FlagWriter=0x273fe10,RoomRequest=0x3411950,RoomLook=0x2c57cf0;
}
struct Place { const char* name; uint64_t call,target,pad; std::vector<int16_t> head; };
const std::vector<Place>& places(bool xbox);
std::string verify(const discovery::Sampler&);   // "" when every site of the running build is as expected
// The calls the group replay and the private room trigger make themselves, each bound only when its first bytes are the
// running build's own ("" when so, else why not): the mission start and fact check, the replay flag writer, the private
// room request (the exit one has no function on the Xbox build) with the facility look.
std::string missionCallsDiffer(const discovery::Sampler&);
std::string flagWriterDiffers(const discovery::Sampler&);
std::string roomRequestDiffers(const discovery::Sampler&,bool enter);
void install(discovery::Sampler&);   // throws when it cannot; game thread
bool installed();
std::vector<Record> drain();         // the records since the last drain (the newest Ring)
int64_t lastMission();               // the last mission whose start passed the check (-1: none yet)
int32_t lastCode();                  // the last code the Boss Battle menu accepted (-1: none yet)
}
