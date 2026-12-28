#pragma once
// One hand-in for the whole group (docs/design/one-hand-in.md): a story order one player hands in is finished for everyone who
// has it. Pure: no game, no I/O, time injected. The glue gives the newest picture of this game (View) and what the server says
// (hear); step() answers what to say, which order to finish through the terminal's own chain (delivery.h), which facility to
// raise (facilitynet.h) and what to tell the player. What an earlier session did is never needed: an order finished here
// whose facility is lower than in the game that handed it in is caught up whenever that is seen.
#include "facilitynet.h"
#include "groupevents.h"
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::onehandin {
constexpr const char* EventKind="orderdone";
constexpr uint64_t CalmMs=3000;        // so long nothing may be in the way before an order is finished here
constexpr uint64_t SayAfterMs=2000;    // so long after the terminal's scenes a hand-in is said: the facility has its new state then
constexpr uint64_t EarlyMs=5000;       // so long after the order is completed it is said in any case, the shelter's state follows (a player can stay in the terminal)
constexpr uint64_t RetryMs=20000;      // between two tries of the chain
constexpr unsigned Tries=3;
// Whether an order may be finished without its scenes: only the ones on the list (game data, docs/design/one-hand-in.md
// "Three kinds of orders"). Anything unknown is handed in by the player.
bool quiet(uint64_t mission);
const std::vector<uint64_t>& quietOrders();
// ---- how an order is finished here ---------------------------------------------------------------------------------------
// One unit row of the order, one piece of it in this world, and one of its shared cases as the case ledger has it (caseledger.h).
// Conditions in the cargo record's order: the container, then what is in it.
struct UnitRow { uint8_t unit=0;bool delivered=false; };
struct UnitCargo { uint8_t unit=0;float life[2]{};bool delivered=false; };
struct Fill { uint8_t unit=0;float life[2]{}; };
struct FinishPlan {
    enum Way:uint8_t{No,Chain,Rows} way=No;
    std::vector<Fill> fill;            // Rows: what to write into the rows still open
    std::string why;                   // No
};
// Chain: every case of the order is in this world, the terminal's own steps take them (delivery.h). Rows: the group shared the
// cases and this game has them only in part or not at all; each open row is marked delivered in the condition the case had, and
// the order is finished with nothing to take (orders.h, finishOrder). A case the group never brought (an early hand-in) counts as
// arrived empty, as good as the terminal rates it.
FinishPlan planFinish(const std::vector<UnitRow>&,const std::vector<UnitCargo>& here,const std::vector<UnitCargo>& shared);
constexpr int NoLimit=99;                // as the game answers for a place without one
struct Order {
    bool running=false,completed=false;
    int32_t facility=-1;               // the unit of its one delivery point; -1: none, several, or not read
    int stars=-1;                      // this player's own stars at that place; -1: none, or not read
    int limit=-1;                      // how many the story lets it give here; NoLimit: no such limit, or not read; -1: not asked yet (Core::asks)
    std::string name;
};
struct Facility { uint8_t state=0,level=0; };
struct View {
    uint64_t now=0;
    bool on=false;                     // the group's rule: one hand-in for everyone
    bool myself=false;                 // this player wants to hand in every order themselves
    bool connected=false;
    bool known=false;                  // the order table was read
    bool calm=false;                   // in the world: no scene, menu, load, Game Over or terminal, and no delivery of the mod's going
    std::map<uint64_t,Order> orders;   // the main orders under way or completed here
    std::map<int32_t,Facility> facilities;   // every facility here (facilitynet.h); empty: not read
};
enum class Line:uint8_t{FinishedBy,HandInYourself,CouldNot};
struct Told { Line line=Line::FinishedBy;uint64_t mission=0;std::string order,by; };
// One of three, the others are 0: a facility's connection up to the finisher's (state), its bandwidth up to this player's own
// stars (level), or how many stars it may give, up to the finisher's (limit, at the place of order `mission`).
struct Raise { int32_t unit=-1;uint8_t state=0,level=0,limit=0;uint64_t mission=0; };
struct Step {
    std::vector<groupevents::Event> say;
    std::optional<uint64_t> finish;    // run the chain for this order; answered with finished()
    std::vector<Raise> raise;          // answered by the next picture
    std::vector<Told> tell;
    std::vector<std::string> log;
};
class Core {
public:
    void hear(const std::vector<groupevents::Event>&);
    Step step(const View&);
    void finished(uint64_t mission,bool ok,uint64_t now);
    // Another save was loaded: what is finished in it was not handed in now.
    void reset();
    // The orders a friend handed in that wait for this player at the terminal.
    const std::set<uint64_t>& waiting() const {return waiting_;}
    // Whether the stars and the limit of this order's place are needed: a friend handed it in, or this player did just now.
    bool asks(uint64_t mission) const {return heard_.count(mission)||toSay_.count(mission)||bare_.count(mission);}
private:
    struct Said { int32_t facility=-1;uint8_t state=0,limit=0;std::string by; };
    struct Try { unsigned n=0;uint64_t next=0; };
    std::map<uint64_t,Said> heard_;std::map<uint64_t,Try> tries_;
    struct Say { uint64_t since=0;bool early=false; };   // early: said already, without the shelter
    std::map<uint64_t,Say> toSay_;                  // handed in here, not said to the end yet
    std::set<uint64_t> bare_;                       // own hand-ins the server has without the shelter's state (this game ended in between)
    std::map<int32_t,uint64_t> raisedAt_,levelledAt_,limitedAt_;
    std::set<uint64_t> running_,mine_,told_,waiting_;
    std::set<uint64_t> own_;                        // handed in by this player, as the server has it
    std::optional<uint64_t> busy_;
    uint64_t calmSince_=0;bool base_=false,wasCalm_=false;
};
}
