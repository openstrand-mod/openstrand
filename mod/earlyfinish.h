#pragma once
// Finishing a shared story order with cases missing (`story_early_finish`; docs/reference/features/group-orders.md). Pure:
// no game, no I/O, time injected. The glue gives the newest picture (look), the server's answers (hear), the key (hold)
// and the hand-in gate's question (decide, answered at once inside the game's update), and applies what step() says.
// Only a complete choice known to leave cases out is ever held back; everything unknown passes.
#include "groupevents.h"
#include "handin_gate.h"
#include "storydialog.h"
#include "../world/storycases.h"
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::earlyfinish {
enum class Rule:uint8_t {Allow,Ask,All};
Rule ruleFrom(const std::string&);   // anything unknown: Allow
constexpr uint64_t AskMs=world::storycases::AskSeconds*1000,TokenMs=120000,AskGapMs=10000,HoldMs=1000,RepeatMs=5000,QuickMs=2000;
constexpr uint64_t ViewMs=5000;      // an older picture is no picture: everything passes
constexpr uint64_t SettleMs=15000;   // after a server restart the others' announcements come back (a 10 s heartbeat)
constexpr uint64_t ToldMs=8000;      // how long a message stays as the caption
constexpr uint64_t PassMs=15000;     // one hand-in may put a second confirm after the first (handin_gate.h, state 2)
constexpr unsigned Farewells=3;      // how often a withdrawal is said
struct View {
    Rule rule=Rule::Allow;
    bool listen=true;                // false: the server's own rule is `allow`, so nobody can be asked
    bool sharing=false,connected=false,loading=false;
    bool announced=true;             // false: this server refuses the order announcements: who takes part is unknown
    bool dialogs=false;              // `story_dialogs`: the questions are also asked as dialogs of the game's own (storydialog.h)
    std::map<uint64_t,std::string> names,places;   // an order's name and where its missing cases are, when the mod knows (else "the order")
    uint64_t at=0;
    // The shared orders under way here with one known destination, and the other players whose announcement is fresh.
    std::map<uint64_t,std::set<int64_t>> orders;
    std::vector<orders::Unit> units;
    std::set<uint64_t> arrived;      // unit keys a friend already handed in
};
struct Step {
    std::vector<groupevents::Event> say;
    std::vector<std::string> info,log;   // info: shown to the player
    std::string hud;                 // while it is not empty
    bool told=false;                 // hud is only what `info` has just said: for a terminal, which shows no notices
    std::vector<storydialog::Want> dialogs;   // the dialogs wanted now (View::dialogs): a friend's question, this player's own wait
};
// The unit numbers a complete choice leaves out; nothing when that is not known for certain.
std::optional<std::set<uint8_t>> missing(const handin::Group&,const std::vector<orders::Unit>&,const std::set<uint64_t>& arrived);
class Finish {
public:
    // seed: wall-clock milliseconds, so a later session's questions and announcements are newer than an earlier one's
    // (the mod's own clock starts again with the PC).
    explicit Finish(uint64_t seed=0):nonce_(int64_t(seed)),serial_(seed*1024){}
    void look(View v){view_=std::move(v);}
    void hear(const groupevents::Answer&,uint64_t now);
    handin::Verdict decide(const handin::Batch&,uint64_t now);
    // blocked: something else has the key or the screen (a cutscene vote, a page that takes the keyboard).
    void hold(bool down,bool blocked,uint64_t now);
    Step step(uint64_t now);
    // What a dialog of step()'s came to: a button (row), backing out (Later), or its time running out.
    void answered(const std::string& id,storydialog::Outcome,int row,uint64_t now);
    bool needed(uint64_t now) const;   // the hand-in gate is to be installed
    bool idle() const {return asks_.empty()&&tokens_.empty()&&farewells_.empty()&&votes_.empty()&&others_.empty()&&info_.empty()&&log_.empty()&&told_.empty();}
    bool refused() const {return refused_;}
    // For the group story state (../world/storystate.h): this game's open questions, its permissions, the others' open
    // questions and every answer heard (to: the asker's party; voter 0: this player, `self` when the server said it).
    struct Picture {
        struct Asked {uint64_t mission=0;int64_t party=0,nonce=0;std::vector<int> units;uint64_t started=0;std::string name;bool own=false;};
        struct Answer {uint64_t mission=0;int64_t voter=0,nonce=0,to=0;bool no=false;};
        int64_t self=0;std::vector<Asked> asks;std::vector<Answer> answers;std::vector<std::pair<uint64_t,uint64_t>> permits;   // mission, expires
    };
    Picture picture(uint64_t now) const;
    // The group menu's buttons (groupmenu.h): exactly the question he was shown, asked by `party`; his own is only taken back. False when it is over.
    enum class Reply : uint8_t { Yes,No,Back };
    bool reply(uint64_t mission,int64_t party,int64_t nonce,Reply,uint64_t now);
private:
    std::string told_;uint64_t toldUntil_=0;
    struct Ask {int64_t nonce=0;std::set<uint8_t> units;uint64_t started=0,said=0;unsigned quick=0;};
    struct Token {std::set<uint8_t> units;uint64_t expires=0,passed=0;};
    struct Farewell {unsigned left=Farewells;uint64_t next=0;};
    struct Vote {int64_t nonce=0;uint64_t said=0;unsigned quick=0;bool no=false;};
    struct Other {uint64_t stamp=0;int64_t nonce=0;size_t cases=0;std::string name;uint64_t expires=0;std::vector<int> units;};   // a friend's question
    struct Answer {uint64_t stamp=0;int64_t nonce=0,to=0;bool no=false;};                                                // a friend's vote
    using Who=std::pair<uint64_t,int64_t>;   // mission, player
    bool usable(uint64_t now) const;
    bool asking(uint64_t now) const;
    void drop(uint64_t now);
    void withdraw(uint64_t mission,uint64_t now);
    void request(uint64_t mission,const std::set<uint8_t>&,uint64_t now);
    groupevents::Event event(const char* kind,uint64_t mission,int64_t value,std::vector<double> data);
    bool open(const Who&,const Other&,uint64_t now) const;
    std::optional<Who> prompt(uint64_t now) const;
    unsigned agreed(uint64_t mission,const Ask&) const;
    unsigned declined(uint64_t mission,const Ask&) const;
    void cast(const Who&,int64_t nonce,bool no);
    void dialogs(Step&,uint64_t now);
    View view_;
    std::map<uint64_t,Ask> asks_;std::map<uint64_t,Token> tokens_;std::map<uint64_t,Farewell> farewells_;
    std::map<uint64_t,uint64_t> lastAsk_;
    std::map<Who,Vote> votes_;std::map<Who,Other> others_;std::map<Who,Answer> answers_;
    std::string epoch_;std::set<std::string> oldEpochs_;
    std::vector<std::string> info_,log_;
    int64_t self_=0,nonce_=0;uint64_t serial_=0,settle_=0,holdSince_=0;
    std::optional<std::pair<Who,int64_t>> holding_;
    std::set<std::pair<Who,int64_t>> later_;        // questions put off with Later: no dialog until a tap of the key
    std::set<std::pair<uint64_t,int64_t>> waited_;  // this player's asks whose waiting dialog was closed with Keep waiting
    std::map<std::string,std::pair<Who,int64_t>> askIds_;std::map<std::string,std::pair<uint64_t,int64_t>> waitIds_;
    uint64_t pressAt_=0,withdrawFrom_=0;bool withdrawing_=false;   // the asker's F10 hold that takes the question back
    bool refused_=false,refusalTold_=false,down_=false,blocked_=false;
};
}
