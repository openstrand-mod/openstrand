#pragma once
// Death animation and respawn lifecycle for other players' bodies in group play (config `others_death_pose`, opt-in).
// Without it, a downed player's body snaps flat on its back in one frame (`puppet::laidDown`) and snaps upright when
// `ds::Down` clears (`others.cpp`). With it:
//   1. Collapsing: when a visible alive player's `ds::Down` rises, lock the collapse spot, emit
//      `DeadPoseBit | DeadCollapseBit` (`Is_Dead = 1, Temporary_Bool0 = 0`, single `Action_Rewind` pulse) so the body
//      plays the game's dying/collapse clip (`game_offsets.md`, "The game's death and drag poses on the body"), and
//      after `CollapseDelayMs` smoothly pitch the transform from upright to `laidDown` over the rest of `CollapseMs`
//      (the body has no ragdoll physics component).
//   2. Lying: once `CollapseMs` elapses (or when a player is first seen already `Down`), clear `DeadCollapseBit` so
//      `double.cpp` sets `Temporary_Bool0 = 1` without a second `Action_Rewind`, holding the lying loop flat at the
//      collapse spot.
//   3. Disappear / Respawn: when `ds::Down` clears, hide the body (`goal = nullptr`, which calls `Double::hide` and
//      clears `Is_Dead` / `Temporary_Bool0`) for `RespawnHideMs`, then reveal it upright at the alive position. If the
//      player already went invisible while dead (the link dropped), that hidden time counts
//      toward `RespawnHideMs`.
// A real death is a game event on the dying player's side: his death camera, then the Seam (KnotSpace), all of it
// marked `ds::PrivateRoom`, which makes him invisible here (core.cpp) before his `ds::Down` arrives (vitals.h raises it
// after `Reporter::HoldMs`). So a player who is not visible but still connected (heard from) and whose presence says `Down`
// (`privateDown`) is dying in his own event: the collapse starts at the spot where he was last seen
// (`SeenRecentMs`), or at his presence's spot when that is within `NearMetres` of it (a fall ends below where he was
// last seen), and the body lies there until `Down` clears; when it clears while he is still in his event (the respawn
// cutscene), the body goes to Respawning, hidden until he is seen again. Without a recent sighting nothing is shown. The caller
// passes `show = false` while this game is itself in an event, loading or a cutscene.
// After a death the dying player's own porter keeps `Temporary_Bool0` (the dead state's "lying" control) held: live
// 2026-11-22 the body came back alive mirroring it. Once alive again, that control is masked out of the mirrored sample
// until his sample shows it released; from then on it is mirrored as sent (a gesture's hold uses it too).
// The mod's own writes are cleared on every hide and release (`Double::hide` / `release` animate with no pose).
#include "others.h"
#include "controls.h"
#include <cstdint>
#include <functional>
#include <map>
#include <vector>
namespace mod::deathpose {
constexpr uint64_t CollapseDelayMs=300;
constexpr uint64_t CollapseMs=1200;
constexpr uint64_t RespawnHideMs=500;
constexpr uint64_t SeenRecentMs=10000;  // a private-room death starts at a sighting at most this old (a long fall)
constexpr double NearMetres=10;         // horizontal: his presence's spot is used when this near the last sighting
enum class Stage:uint8_t {Alive,Collapsing,Lying,HiddenDead,Respawning};
inline const char* stageName(Stage s){
    switch(s){case Stage::Alive:return "alive";case Stage::Collapsing:return "collapsing";case Stage::Lying:return "lying";case Stage::HiddenDead:return "hidden_dead";default:return "respawning";}
}
// Smooth pitch from an upright transform (progress = 0) to `puppet::laidDown(upright, lift)` (progress = 1) around the
// body's local right axis, preserving orthonormality and det = +1.
puppet::Transform laidProgress(const puppet::Transform& upright,double progress,double lift=0.18);
// Down in his own event: invisible here, yet connected and down (not riding). Not `Render::stale`: a player who
// stands still is refreshed only every half second, which is stale by that measure.
bool privateDown(const others::Shown&);
unsigned lyingControl();   // Temporary_Bool0's index in controls::BoolNames
class Tracker {
public:
    using OnStage=std::function<void(uint64_t id,Stage stage)>;
    void apply(const std::vector<others::Shown>& shown,bool show,bool poses,uint64_t nowMs,others::Plan& plan,const OnStage& onStage={});
    Stage stage(uint64_t id) const;
    size_t size() const {return states_.size();}
    uint64_t collapses() const {return collapses_;}
    uint64_t respawns() const {return respawns_;}
    std::map<uint64_t,Stage> stages() const;
    void clear(){states_.clear();}
private:
    struct Entry {Stage stage=Stage::Alive;uint64_t since=0;puppet::Transform anchor{};bool hasAnchor=false;
        puppet::Transform seen{};uint64_t seenAt=0;bool hasSeen=false;bool residue=false;};   // residue: down since the last release of Temporary_Bool0   // seen: upright, the last tick visible and alive
    std::map<uint64_t,Entry> states_;
    uint64_t collapses_=0,respawns_=0;
};
}
