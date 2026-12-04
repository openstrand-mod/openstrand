#pragma once
// Photo mode with other players (`game_offsets.md`, "Photo mode with others"):
// While the game's Photo Mode page (`EDSUIMenuPageId::PhotoModeMenu`, slot 16) is open, gameplay simulation is paused:
//   - `DSGameState_sExportedIsStoppingGameEvent` may return true (PauseMenu / SystemPause), which would hide every
//     other player's body and mark this porter in a private room;
//   - `Double::drive()` would otherwise write moving targets to a frozen `FixedPositionMover` and false-yield on the
//     next tick (`!atTarget(p, placed_)`), permanently stripping the body's animation network;
//   - if `PoseReader` flickers unavailable while paused, `Crowd::local()` would call `clearPosition()` and cause the
//     relay to emit `LEAVE` to/from every nearby player.
// `Guard` keeps existing bodies frozen in their poses while Photo Mode is open, keeps the last valid relay position so
// no relay timeout or `LEAVE` occurs, prevents undressing/removing bodies while paused, and grants `ResumeGraceMs` on
// exit so bodies resume smoothly without false-yielding or being removed before presence refreshes.
#include "others.h"
#include "ui.h"
#include <cstdint>
#include <optional>
#include <set>
#include <vector>
namespace mod::photomode {
constexpr uint64_t ResumeGraceMs=3000;
// True when the open menu page is world Photo Mode (slot 16) and the game is not in loading, a cutscene or the private room.
bool active(const ui::State&);
// True when the game's pause menu or system pause is open and nothing else is going on: no loading, cutscene, knot
// space, private room, Game Over or death. The game's stopping-event test is true then too, but nobody leaves: the world
// stands still, so bodies are frozen as in Photo Mode, not removed (they are for a real event).
bool pausedOnly(const ui::State&);
class Guard {
public:
    void step(bool photoActive,uint64_t nowMs,const std::vector<uint64_t>& existingBodies);
    bool paused() const {return paused_;}
    bool inGrace(uint64_t nowMs) const {return !paused_&&graceUntil_!=0&&nowMs<graceUntil_;}
    bool holding(uint64_t key,uint64_t nowMs) const {return (paused_||inGrace(nowMs))&&frozen_.count(key)!=0;}
    size_t frozen() const {return frozen_.size();}
    uint64_t pauses() const {return pauses_;}
    uint64_t keptPause() const {return keptPause_;}
    uint64_t keptGrace() const {return keptGrace_;}
    // Local pose for the relay: while paused in Photo Mode, keep the last valid world position if the pose flickers
    // unavailable so the relay never clears position or emits LEAVE.
    others::Local filterLocal(const others::Local& in);
    // Keep gear attached to frozen bodies while paused or in resume grace.
    void protectUndress(std::vector<uint64_t>& gone,uint64_t nowMs) const;
    // Freeze shown bodies while paused; keep frozen bodies and set `grace = true` on resuming ones during resume grace.
    void apply(const std::vector<others::Shown>& shown,uint64_t nowMs,others::Plan& plan);
private:
    bool paused_=false;
    uint64_t enteredAt_=0,graceUntil_=0;
    std::set<uint64_t> frozen_;
    std::optional<others::Local> lastLocal_;
    uint64_t pauses_=0,keptPause_=0,keptGrace_=0;
};
}
