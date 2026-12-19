#pragma once
#include <cmath>
#include "../core/core.h"
#include "codepins.h"
#include "discovery.h"
#include "puppet.h"
#include <functional>
#include <optional>
#include <string>
namespace mod::join {
constexpr uint64_t PlaceThunkJump=0x2361c08,EntityTeleport=0x235a010;   // the vehicle place thunk's jump and where it lands
// A plan, not permission to move Sam. Only Mover acts on it, through the game's player teleport.
struct Plan { std::array<double,3> position{}; double yaw=0, distance=0; };
// The local porter as read from the game, game axes (x, y, z up), entity+c8/+e0 layout.
struct Porter {
    uint64_t player=0, entity=0; bool readable=false;
    std::array<double,3> position{}; std::array<float,9> rotation{};
};
// After a player teleport with ground placement (`goto`): the placement only probes 2 m above and below the asked spot,
// so a porter found more than GotoLiftMetres above it, near it, within GotoWatchMs, was lifted by something else (live:
// the game put him on a distribution centre's roof, 19 m up, from a teleport 10 m along its floor). He is then put at the
// asked height exactly, once (mode 0). Inside a hill that pushes him up again, so he ends on the hill as before.
constexpr double GotoLiftMetres=2.5,GotoNearMetres=3;
constexpr uint64_t GotoWatchMs=3000;
inline bool liftedOff(const std::array<double,3>& asked,const std::array<double,3>& now){
#ifndef MUTANT_JOIN_LIFT_ANY
    return now[2]-asked[2]>GotoLiftMetres&&std::hypot(now[0]-asked[0],now[1]-asked[1])<GotoNearMetres;
#else
    return std::hypot(now[0]-asked[0],now[1]-asked[1])<GotoNearMetres;
#endif
}
// Every hook is called on the game thread from the verified callback, immediately before and after the move.
struct MoveApi {
    std::function<Porter()> porter;                    // fresh read each call
    std::function<bool()> gameplay;                    // normal gameplay now: no event, cutscene, private room or loading
    std::function<std::optional<bool>()> riding;       // vehicle reader: true riding, false on foot, nullopt unknown
    std::function<void(uint64_t player,const puppet::Transform&)> teleport; // the game's player teleport (mode 2)
};
// A sanity box for the target, in adapter axes (x, Y up, z). The real playable bounds are not known statically.
struct Bounds { double horizontal=16000, low=-500, high=3000; };
// One native move per session: rechecks gameplay, vehicle, bounds and the porter right before the call, reads the
// porter back after it (within ArriveMetres of the target, same player and entity), then checks once more after
// SettleMs that he has not dropped more than ArriveMetres (a fall through ground that is not streamed in yet).
// Never retries, never moves back.
class Mover {
public:
    static constexpr double ArriveMetres=5;
    static constexpr uint64_t SettleMs=3000;
    enum class Stage { Ready, Settling, Done, Refused, Failed };
    explicit Mover(MoveApi api,Bounds bounds={}):api_(std::move(api)),bounds_(bounds) {}
    std::string start(const Plan&,uint64_t nowMs); // log lines, each ending in '\n'
    std::string tick(uint64_t nowMs);              // the settle readback, once
    Stage stage() const { return stage_; }
    bool used() const { return stage_!=Stage::Ready; }
private:
    MoveApi api_; Bounds bounds_; Stage stage_=Stage::Ready;
    uint64_t player_=0, entity_=0, settleAt_=0; std::array<double,3> target_{}, arrived_{};
};
// Code identity for the native move on the pinned build (ds.exe RVAs). Checked against the loaded image: the code
// prefixes at their pinned addresses (codepins.h; each is unique in the pinned build), the override's call into the
// entity teleport, and both class vtables' type getter and slot.
struct MoveSites {
    uint64_t playerTeleport=0x2634f00, entityTeleport=0x235a010, placeOnGround=0x3737930;
    uint64_t playerVtable=game::PlayerGame::Vtable, playerType=game::PlayerGame::GetRTTI, entityVtable=game::DSPlayerEntity::Vtable,
        entityType=game::DSPlayerEntity::GetRTTI;
    unsigned playerSlot=0xa8, entitySlot=0x20, callAt=0x7f;
};
// The code prefixes of the native move (the pinned build's RVAs, the Xbox app's own bytes): player teleport, entity teleport,
// ground placement; and of the progress reader: ClearEpisode, the fact database's integer lookup.
const codepins::Table& moveCode();
// The vehicle placement the mod calls (a thunk that jumps to the entity teleport with a zero fourth argument), and that teleport.
// The Xbox build's thunk is the same four instructions with its own jump displacement.
const codepins::Table& vehiclePlaceCode();
// "" when the build holds both and the thunk jumps to the entity teleport, else why not.
std::string vehiclePlaceWhy(const discovery::Sampler&);
const codepins::Table& progressCode();
// Empty when the image matches; otherwise the first reason it does not. Reads only.
std::string verifyMoveCode(const discovery::Sampler&,const MoveSites& sites={});
// The local porter (localplayer.h: manager -> player number 0 -> entity +0x70), with the position (+0xc8, 3 x f64)
// and rotation (+0xe0, 9 x f32) read twice; unreadable or torn reads give readable=false. The second form takes the
// porter resolved once this tick (Runtime::localNow) and checks its chain again after the copy.
Porter readPorter(const discovery::Sampler&);
Porter readPorter(const discovery::Sampler&,const localplayer::Local&);
// Runtime identity of the objects passed to the teleport: the player is a PlayerGame and its entity a DSPlayerEntity.
bool movableIdentity(const discovery::Sampler&,uint64_t player,uint64_t entity,const MoveSites& sites={});
#ifdef _WIN32
// Calls verifyMoveCode first and throws on a mismatch. The returned call checks identity again before every use.
std::function<void(uint64_t,const puppet::Transform&)> nativeTeleport(const discovery::Sampler&);
// The same without ground placement (tests: an exact spot and heading, indoors too).
std::function<void(uint64_t,const puppet::Transform&)> nativeTeleportExact(const discovery::Sampler&);
#endif

// Read-only progress discovery for the pinned build. These sites describe statically reviewed code/data;
// callers must use the hash-validated Sampler. Tests supply a small fake image with the identical layout.
struct ProgressSites {
    uint64_t missionSlot=0x7c0b000, factsSlot=game::FactDatabase::Slot, scope=0x4dd9600;
    uint64_t missionCode=0x335f0f0, integerCode=0x1afc710;
};
struct ProgressObservation {
    ds::Progress value{}; // episode = episode-resource array index; main-order/chapter id remains unknown
    uint32_t episodeHash=ds::UnknownProgress;
    std::string reason="unknown";
};
class ProgressReader {
    const discovery::Sampler& memory_;
    ProgressSites sites_;
public:
    explicit ProgressReader(const discovery::Sampler& s,ProgressSites sites={}):memory_(s),sites_(sites) {}
    ProgressObservation read() const;
};
}
