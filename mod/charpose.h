#pragma once
// Other players' poses on their CHARACTER bodies (docs/design/character-choice.md 3.5, 3.6; stage 4b). The skeleton pose a
// player's sample carries is written over the body of their character through the animate hook (animpose.h), the same
// backend the resident Sam double uses. Which body, and how, is decided here, apart from the game:
//   - the pose goes to the CHARACTER body's entity and model, never to the double that is hidden meanwhile;
//   - a body that runs on Sam's own Skeleton object has Sam's bind translations: the identity rig, ratio 1, no latch, at once;
//   - any other body gets a rig by joint names (charfit::makeRig); its bind pose is latched over its first
//     `character_latch_frames` frames (read before any write of ours), the fit is computed from it (charfit::computeFit) and
//     only then is it put in the hook with the latch, so a body is never written with Sam's proportions;
//   - when the latch fails (no plausible frame) the body stays shown but unposed and that is said once;
//   - a body that is hidden is out of the hook (no write to it), and back in with the same latch when it is shown;
//   - a body is taken out of the hook when it goes (before its entity is freed: `detach`), when another entity takes the
//     player's place, or when nothing is shown for them, so the double gets the pose back the moment the body goes;
//   - a body that has had no pose for `character_pose_wait_ms` after it was first seen is said once.
// Ported with permission from Stranded Together (TrollTaylor/stranded-together@781ee2a): native/mod/real_body.cpp (pose) for
// the latch-then-fit order and the identity case. Pure: the game is the Api (a fake in the test), the clock the caller's.
#include "animpose.h"
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace mod::charpose {
struct Target {uint64_t entity=0,model=0,skeleton=0;uint16_t joints=0;};
enum class Mode:uint8_t {Latching,Identity,Fitted,Unposed};
const char* modeText(Mode);
struct Settings {uint64_t poseWaitMs=3000;uint64_t retryMs=1000;charfit::Params params;};
struct Api {
    std::function<bool(const animpose::Registration&)> add;                       // false: the table is full or the data unusable
    std::function<bool(uint64_t model)> remove;                                   // true: drained, the entity may go
    std::function<bool(const Target&,charfit::Frame&)> readLocal;                 // the body's current local joints (before our writes)
    std::function<bool(const Target&,std::vector<std::string>&)> names;           // the body's joint names, in order
    std::function<void(uint64_t model,uint64_t& written,uint64_t& refused)> counts;   // the hook's counters of this model
    std::function<void(const std::string&)> log;
};
// What the caller knows of one player's body this tick.
struct Player {
    uint64_t player=0;
    Target body;                  // the shown character body (entity 0: none is shown for this player)
    Target other;                 // the player's other body (the Sam double): never given the pose while `body` is shown
    bool shown=true;              // the body is visible (a hidden body is out of the hook, its latch kept)
    bool sameSkeleton=false;      // the body runs on Sam's own Skeleton object
    bool posed=false;             // a pose reached the board for the body this tick
    float armSpreadDeg=0.f;       // the body's arm spread (characters::Fit arm_spread_deg), put in its fit
};
class Poser {
public:
    Poser(Api api,Settings s):api_(std::move(api)),s_(std::move(s)) {}
    // Game thread. poseNames: Sam's joint names in order (the layout of the pose). Players not listed lose their registration.
    void tick(uint64_t now,const std::vector<Player>&,const std::vector<std::string>& poseNames);
    // A body's entity is about to go: out of the hook first, drained. True when nobody is inside.
    bool detach(uint64_t entity);
    // A new world: every identity is forgotten (the entities are gone, the registrations are only dropped from the table).
    void forget();
    bool registered(uint64_t player) const;
    Mode mode(uint64_t player) const;
    // The registration the player's body is in the hook with (nothing while it is not in): another model on Sam's joints (the
    // exo carrier, charlooks.h) takes the same rig, fit and latched frame to stand in the same pose. The latch pointer lives
    // as long as the slot (the hook copies it).
    std::optional<animpose::Registration> registration(uint64_t player) const;
    size_t size() const {return slots_.size();}
    // One line per body for the periodic CHARACTER line: mode, poses written and refused, latch frames, ratio.
    std::string status() const;
private:
    struct Slot {
        Target t;Mode mode=Mode::Latching;bool sameSkeleton=false,told=false,waitTold=false,everPosed=false,registered=false,ready=false,hasLatched=false,full=false;
        uint64_t since=0,retryAt=0;charfit::Frame latched;
        charfit::Rig rig;charfit::Fit fit;std::unique_ptr<charfit::Latch> latch;unsigned fed=0;
    };
    bool release(uint64_t player,Slot&);   // out of the hook (true: drained)
    void say(const std::string& s){if(api_.log)api_.log(s);}
    bool put(uint64_t player,Slot&,const charfit::Frame* latched);   // into the hook
    Api api_;Settings s_;std::map<uint64_t,Slot> slots_;
};
}
