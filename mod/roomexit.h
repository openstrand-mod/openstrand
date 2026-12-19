#pragma once
// Pinned build 13300582, lab only. The native private-room listener schedules its own exit;
// never substitute the direct 0x3411950 transition. See game_offsets.md, "Private-room exit event".
//
//   roomexit [X Y Z] STAMP   the exit event, then the landing: the event leaves the porter at the room's physical
//                            place (the game's own callers of the event move him afterwards). Once the room mode is
//                            gone the porter is put at X Y Z, or without them at the facility the room was entered
//                            from, with the game's player teleport and ground placement. Refused without a destination.
//   roomload N STAMP         from the settled room, the game's own load of a save while a game runs (the pause menu's
//                            request, story.h nativeLoad): N = type x 100 + slot (type 1 manual, 2 quick, 4 automatic;
//                            slot 0..22). The room's guards of the exit, no landing: the save's own place.
//   roomexit_state STAMP     read only: the flow, the room listener, the room's facility, the porter's room/field
//                            state and the world's load state, in the room or in the world.
#include "gamelayout.h"
#include "discovery.h"
#include "ui.h"
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <cstddef>
namespace mod::roomexit {
constexpr uint64_t FlowSlot=0x7c0d6c0, MissionSlot=game::DSMissionSystem::Slot, PlayerSlot=game::DSPlayerSystem::Slot;
constexpr uint64_t RoomVtable=0x3ed5140, RoomHandler=0x340d6b0;
constexpr uint64_t Prepare=0x341baf0, Dispatch=0x33bac50, ClearStay=0x33bbe50;
// The Xbox build inlines those three: the helpers dispatch calls (ready and queued event) and the flag clearer clear-Stay calls
// (pinned-build RVAs), the receiver's lock, and the prepare's inline (an offset of that build's own image).
constexpr uint64_t ReadyHelper=0x33c4ac0, QueuedHelper=0x33c4bc0, FlagClearer=0x2dd0040, ReplayClassifier=0x33cb020, DispatchLock=0x10a0;
constexpr uint64_t XboxPrepareInline=0x39d3434;
// The native dispatcher copies 0x1c bytes, including the final reserved u16.
struct Event {
    uint32_t kind=0x52015c68, action=0x303767f9;
    uint32_t payload[4]{};
    uint8_t delivery=0, source=1;
    uint16_t reserved=0;
};
static_assert(sizeof(Event)==0x1c && offsetof(Event,delivery)==0x18 && offsetof(Event,source)==0x19);
// Xbox build: the inlined prepare (hold true only) and the event class its dispatch helper is chosen by.
bool nativeSignaturesOk(const discovery::Sampler& s,mod::ImageBase base);
void xboxPrepare(uint8_t* flow,bool hold);
bool xboxEventQueued(const Event* e);
using Vec3=std::array<double,3>;
// The sanity box of a destination (game axes, z up): the playable map is within it.
constexpr double MaxHorizontal=16000,MinHeight=-500,MaxHeight=3000;
bool inBounds(const Vec3&);
struct Context {
    bool enabled=false, thread=false, riding=false, replayPending=false, arenaListed=false, world=false;
    bool hasDestination=false;Vec3 destination{};   // where the landing puts the porter (request refuses without one)
    bool saving=false;                              // roomload: the save system is unread, busy, or no game runs
    int replay=-1; // fact 12: -1 unknown; 0 idle; 1 replay
    ui::State ui;
};
struct Api {
    std::function<void(uint64_t,bool)> prepare;
    std::function<void(uint64_t,const Event&,bool)> dispatch;
    std::function<void(uint64_t,bool)> clearStay;
    std::function<void(uint64_t,const void*,size_t)> poke;
    std::function<bool(uint64_t)> replayId;
};
using Log=std::function<void(const std::string&)>;
struct Request { bool state=false,hasAt=false;Vec3 at{};int load=-1; };   // load: type x 100 + slot of `roomload`
// "roomexit STAMP", "roomexit X Y Z STAMP" (finite, in bounds), "roomload N STAMP" (a named save type and a numbered
// slot) or "roomexit_state STAMP"; nothing else, no force argument.
std::optional<Request> parse(const std::string&,const std::string& stamp);
// Empty when permitted. Restore is restricted to settled open-world gameplay, after the room exit.
std::string restoreGate(const Context&);
// Empty when a load may be asked from the room: the exit's own guards (lab, game thread, no replay running or armed,
// settled UI with PrivateRoom and StayPrivateRoom now and next frame, no menu page), nothing of a held arena listed or
// borrowed (it would be the old world's), and the save system idle. The caller then asks the game (story::nativeLoad).
std::string loadGate(const Context&);
// True means the listener acknowledged the request, NOT that the world has loaded. Each invocation re-reads it.
bool request(const discovery::Sampler&,mod::ImageBase base,const Context&,const Api&,const Log&);
Api native(mod::ImageBase base); // callbacks only; request verifies their pinned signatures before calling any

// ---- Where the room belongs: the facility the game recorded at the room's entry ----
// 0x26b99c0(P+0x5890, facility) writes the facility's id (object +0x30) to P+0xfeb0 and its actor handle (+0xc0) to
// P+0xfeb4, P = *(image+0x7be7980) (callers: the terminal's entry 0x289d165 and the script exit 0x33e60d2). The game
// finds the facility by that id in the construction manager M = *(image+0x7bf4960) (0x2c57350: count M+0x56a258,
// pointers M+0x56a260, id +0x30); its world transform is at +0x40 (3 f64), its area at +0x38 (u16), its type at +0x34.
constexpr uint64_t FacilityManagerSlot=game::DSConstructionPointManager::Slot,
    FacilityCount=game::DSConstructionPointManager::ObjectCount,FacilityArray=game::DSConstructionPointManager::Objects;
constexpr uint64_t FacilityId=0x30,FacilityType=0x34,FacilityArea=0x38,FacilityPosition=0x40,RoomFacilityId=0xfeb0,RoomFacilityHandle=0xfeb4;
constexpr int32_t MaxFacilities=65536;
struct Facility { bool recorded=false,found=false;uint32_t id=0xffffffff,handle=0x1fffff;uint64_t object=0;uint8_t type=0;uint16_t area=0;Vec3 at{}; };
Facility roomFacility(const discovery::Sampler&,mod::ImageBase base);

// ---- The room's construction record and the native wake (WakeupPrivateRoomStateById 0x33ca730) ----
// 0x33ca730(id): obj = 0x2c57350(M = *(image+0x7bf4960), id); returns when obj is 0; else obj+0xa8 |= 2
// (the construction request's +0x620 flag, the room's wake bit) and 0x3411c30(GF, obj). 0x2c57350 tries
// the manager's id hash (M+0x572e28, capacity-1 at M+0x572e34, 0x18-byte entries, value +0x10) first and
// scans the construction list (M+0x56a260 / M+0x56a258) only on a miss; a hash entry with a zero value does
// NOT fall back to the list. 0x3411c30 starts private-room flow mode 1 only while its record
// (*(GF+0x10)+8) has +0x14 bit 0 clear; in a settled room that bit is already set, so it returns at once.
// The observer is read-only and reports the exact lookup path, the returned object's own id, the +0xa8 flags
// and the mode state, so a no-op from an already-awake, already-active room is distinguishable from a real
// wake-bit or mode transition (and a hash value that names a different object is not mistaken for the room).
constexpr uint64_t RoomFlagsOffset=0xa8,WakeBit=2,ModeTableOffset=0x10,Mode1EntryOffset=8,
    ModeActiveOffset=0x14,ModeStateOffset=0x70,HashTableOffset=0x572e28,
    HashMaskOffset=0x572e34,HashStride=0x18,HashKeyOffset=8,HashValueOffset=0x10;
constexpr int32_t MaxHashBuckets=1<<20;
struct RoomRecord {
    bool recorded=false,found=false,hash_readable=false,flags_readable=false,mode_readable=false,state_readable=false;
    bool object_id_readable=false,id_matches=false;
    uint32_t id=0xffffffff;const char* lookup="none";   // "hash", "array" or "none" (same paths as 0x2c57350)
    uint64_t object=0;uint32_t object_id=0;uint32_t flags=0;bool wake_bit=false;
    uint64_t mode=0;uint8_t mode_active=0;bool mode1_active=false;uint32_t mode_state=0;
};
RoomRecord roomRecord(const discovery::Sampler&,mod::ImageBase base);

// ---- The landing: what the game's own callers of the exit event do after it ----
// The script nodes that send the event (0x33e5e80, 0x33e6430) wait until the flow's room mode is off (GF+0x58 bit 25),
// the player's busy bit is clear (P+0x206d3 bit 2) and the loaded-scene tree is ready (0x2414450 on
// **(*(*(image+0x7c0b000)+0x28)+0x38): byte +0x2e8 == 3 for the node and every child, +0x1e8 count / +0x1f0 array), and
// then teleport the player's entity with ground placement (0x235a010(entity, &transform, 1, 0)).
constexpr uint64_t SceneSlot=0x7c0b000,PlayerBusy=0x206d3,TreeState=0x2e8,TreeChildren=0x1e8,TreeChildArray=0x1f0;
constexpr unsigned MaxTreeNodes=4096,MaxTreeDepth=12;
struct LandLook { bool readable=false,room=true,busy=true,loaded=false; };
LandLook landLook(const discovery::Sampler&,mod::ImageBase base);
constexpr uint64_t LandWaitMs=90000,LandReportMs=4000;
// arm() after an accepted request. step(): Wait until the look allows it (and the UI shows no room, load, death or Game
// Over), Fire exactly once (the caller teleports), then Report once LandReportMs later (not during a load); Expired
// when the wait runs out. Off otherwise.
class Landing {
public:
    enum class Step:uint8_t{Off,Wait,Fire,Report,Expired};
    void arm(const Vec3& at,uint64_t now){at_=at;until_=now+LandWaitMs;reportAt_=0;fired_=false;}
    void stop(){until_=0;reportAt_=0;fired_=false;}
    bool on() const {return until_||reportAt_;}
    const Vec3& at() const {return at_;}
    Step step(const LandLook&,const ui::State&,uint64_t now);
private:
    Vec3 at_{};uint64_t until_=0,reportAt_=0;bool fired_=false;
};
// The report after a landing: how far the porter is from where he was put. `lifted`: more than LandLiftMetres above it.
constexpr double LandNearMetres=5,LandLiftMetres=2.5;
struct Arrival { double flat=0,up=0;bool near=false,lifted=false; };
Arrival arrival(const Vec3& asked,const Vec3& porter);
std::string describe(const Arrival&,const Vec3& porter);

// roomexit_state: every line read with guarded reads only; an unreadable value prints as "?".
void state(const discovery::Sampler&,mod::ImageBase base,const ui::State&,const Log&);
}
