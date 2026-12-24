#pragma once
// Hostile mode (docs/reference/features/jobs.md, "Hostile mode"): a job run as a hostile race lets its runners
// shove each other. The shover's game names the nearest rival within ShoveReachMetres (HostileHit, core/broadcast.h);
// the server passes it only under its policy `hostile`, between runners of one hostile convoy, near and shown, and not
// between friends unless `friendly_fire` and the job permits it; the victim decides (Gate) and applies a stamina
// or battery drain, never below a floor. Stamina is a gauge the game refills by itself: no blood, no cargo, no
// death, nothing the save keeps. Places in a race (place) come from the runners' own events.
// Pure: no game, no sockets.
#include "hostiledmg.h"
#include <array>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>
namespace mod::hostile {
// A life baseline per readable part. Call before handling relay reports (local=true), then after all mirrored
// writes (local=false). Missing parts and phase changes establish a baseline; they never invent damage.
struct DamageLedger {
    double own=0,total=0;bool known=false;
    std::map<uint64_t,float> last;
    void observe(const std::vector<std::pair<uint64_t,float>>& lives,bool local){
#ifdef MUTANT_HOSTILE_BOSS_ECHO
        local=true;
#endif
        std::map<uint64_t,float> next;
        for(auto [key,life]:lives){
            if(!key||!std::isfinite(life)||life<0||life>100)continue;
            known=true;auto it=last.find(key);
            if(it!=last.end()&&life<it->second){const double delta=it->second-life;total+=delta;if(local)own+=delta;}
            next[key]=life;}
        last=std::move(next);
    }
};
constexpr double ShoveReachMetres=3;     // the shover's reach (the server allows more for the presence's lag)
constexpr uint64_t ShoveEveryMs=1500;    // one shove from one game at most this often
constexpr uint64_t ImmuneMs=10000;       // a shoved runner cannot be shoved again for this long (no stun-lock)
constexpr float DrainShare=0.4f;         // a shove takes this share of the stamina's maximum
constexpr float FloorShare=0.2f;         // and never leaves less than this share
constexpr size_t SeenMax=256;            // shoves remembered (by sender and serial) so a repeat lands nothing
// The stamina after a shove: value - DrainShare * maximum, never below FloorShare * maximum and never above value.
// nullopt: not a sane gauge (not finite, maximum not positive or above 1e6, value outside 0..maximum) or nothing to take
// (the value is at the floor or below).
std::optional<float> drained(float value,float maximum);
using Read=std::function<bool(uint64_t,void*,size_t)>;
using Writable=std::function<bool(uint64_t,size_t)>;
using Poke=std::function<void(uint64_t,const void*,size_t)>;
struct Effect { float before=0,after=0;std::string refused; };
// Called only after the game-thread and consent gates. Uses the same verified gauge offsets as testmode.h;
// validates both values before writing and reads back the selected gauge before acknowledging a hit.
Effect applyDrain(uint64_t entity,uint64_t status,bool battery,const Read&,const Writable&,const Poke&);
// A rival the shover's game shows: his relay id and where he is (the core's State axes, y up).
struct Rival { uint64_t id=0;std::array<double,3> at{};bool visible=true; };
// The nearest visible rival within `reach` (flat and height together) whose id is among `runners` (the hostile convoy's
// other runners); nullopt: none.
std::optional<uint64_t> target(const std::array<double,3>& here,const std::vector<Rival>&,const std::set<uint64_t>& runners,double reach=ShoveReachMetres);
// What the shoved runner's game knows when a shove arrives.
struct Facts {
    bool optedIn=false;     // the config's `hostile` (off by default) and the server's policy, once it said it
    bool hostileRun=false;  // the loaded job runs as a hostile race
    bool running=false;     // its run is under way (not at the start, not in the countdown, not over, not suspended)
    uint32_t team=0;        // its convoy (a hostile race starts together)
    bool safeZone=false;    // the porter is inside the job's start or finish zone
    bool inWorld=false;     // a pose, no loading screen, cutscene or other event
    bool down=false;        // down, caught by BTs or dead
    hostiledmg::Level damage=hostiledmg::Level::Stamina;   // the server's hostile_damage that applies to this player (his consent covers it)
    float hitCap=hostiledmg::AmountCap,budget=hostiledmg::BudgetPerWindow,roundBlood=0;   // the server's hostile_hit_cap, hostile_budget
};
// The shoved runner's game's decision. accept: "" when the shove lands now (then it is remembered and the immunity
// starts), else why not. A shove lands at most once (by sender and serial), never during the immunity, never in a safe
// zone, never when this player did not opt in, never outside his own hostile run.
class Gate {
public:
    std::string accept(uint64_t source,uint32_t serial,const Facts&,uint64_t now);
    uint64_t immuneUntil() const {return immune_;}
private:
    std::deque<std::pair<uint64_t,uint32_t>> seen_;uint64_t immune_=0;
};
// A runner's standing in a race: checkpoints reached and stages done (score), finished (and when), out (failed or
// abandoned).
struct Standing { unsigned score=0;bool finished=false,out=false;uint64_t finishedAt=0,scoreAt=0,outAt=0; };   // scoreAt: when he had that score, 0 not kept; outAt: when he was out
// 1 + the rivals ahead: finished before him (or finished while he has not), or not finished with a higher score while he
// has not finished either. Rivals out are not counted. field: him and every rival not out.
unsigned place(const Standing& me,const std::map<uint64_t,Standing>& rivals);
unsigned field(const std::map<uint64_t,Standing>& rivals);
}
