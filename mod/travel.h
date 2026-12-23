#pragma once
#include "image.h"
// Opt-in travel on a single server. Pure decisions and menu, no native calls or network work here.
#include "dialog.h"
#include "fast_timers.h"
#include "here.h"
#include "join.h"
#include <cmath>
#include <optional>
#include <string>
#include <vector>
namespace mod::travel {
constexpr uint64_t FreshMs=3000;
constexpr uint64_t OffPollMs=10000;
struct State {bool play=false;std::optional<bool> vehicle;std::optional<unsigned> cases;bool open=false;};   // open: he can be gone to (also while he rests, rides or writes): out in the world, no scene, no room of his own
inline bool ready(const State& s,unsigned limit){
#ifndef MUTANT_TRAVEL_LOCAL
    return s.play&&s.vehicle&&!*s.vehicle&&s.cases&&*s.cases<=limit;
#else
    (void)s;(void)limit;return true;
#endif
}
struct Player {std::string id,name;};
struct Answer {bool read=false,on=false;std::vector<Player> players;std::vector<Here> here;std::vector<std::u16string> news;};
// Once a second while travel is on (the server needs this porter's state fresh); every ten seconds while it is off.
inline uint64_t pollMs(const Answer& a,bool asking){
    const auto& t=mod::activeTimers();
#ifndef MUTANT_TRAVEL_POLL
    return asking||!a.read||a.on?t.travelPollOnMs:t.travelOffPollMs;
#else
    (void)a;(void)asking;return t.travelOffPollMs;
#endif
}
struct Grant {std::string target;std::array<double,3> game{};unsigned cases=0;uint32_t area=0;};
Answer parse(const std::string&);
std::optional<Grant> grant(const std::string&);
std::string body(const State&,const std::string& target={});
// Decode the exact double-checked construction-table snapshot. Never re-read with a display reader's fallback.
std::optional<std::vector<std::array<double,3>>> structures(const std::vector<uint8_t>&,mod::ImageBase imageBase,uint64_t imageSize);
// The landing stays clear of known structures. Unknown table or bad coordinates refuses it. The native teleport
// performs the riders' ground placement (+/-2 m). Its follow-up read checks for a fall; it never retries.
std::optional<join::Plan> landing(const Grant&,const std::vector<std::array<double,3>>& structures,bool tableKnown,std::string* why=nullptr);
class Decision {
public:
    void request(std::string target,uint64_t now){target_=std::move(target);at_=now;}
    const std::string& why() const {return why_;}   // why the last take() gave no plan, in words for the player; "" when it gave one
    std::optional<join::Plan> take(const Grant&,const State&,uint32_t area,uint64_t now,const std::vector<std::array<double,3>>& structures,bool tableKnown);
    // The same grant for the job finder: where that player stands, a step beside him (game axes). He is held there until the ground is under him
    // (Runtime::tickFinderMove), and where a person stands there is room, so the structures near by do not matter.
    std::optional<std::array<double,3>> visit(const Grant&,const State&,uint32_t area,uint64_t now);
private:
    bool granted(const Grant&,const State&,uint32_t area,uint64_t now);
    std::string target_,why_;uint64_t at_=0;
};
// One player per page. Next, Go, Close fit the game's three-button dialogue; Go is an explicit confirmation.
class Menu {
public:
    explicit Menu(dialog::Api api):api_(std::move(api)){}
    bool start(std::vector<Player> players,uint64_t now);
    std::optional<std::string> tick(bool allowed,uint64_t now);
    bool active() const {return active_;}
private:
    bool show();dialog::Api api_;std::vector<Player> players_;size_t page_=0;bool active_=false,turn_=false,seen_=false;uint64_t until_=0;
};
}
