#pragma once
// Shared cutscenes with a vote to skip (docs/reference/features/cutscene-vote.md). Pure planner, no game and no I/O:
// the glue says when its game enters and leaves a cutscene, when the player votes and holds the skip input, passes the
// server's events and applies what step() says. Every player counts the group from the same events, so nobody is told
// to skip by a message alone: a decision is a count of votes of players who are in the cutscene.
#include "groupevents.h"
#include "../world/cutscenevote.h"
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>
namespace mod::cutscene {
enum class Kind:uint8_t {Movie=0,Realtime=1,Acting=2};
enum class Rule:uint8_t {Each=0,Majority=1,All=2,Host=3};   // the index into world::cutscene::Rules
enum class Why:uint8_t {Ended,Skipped};                     // how the game left the cutscene
enum class Start:uint8_t {Go,Wait};   // the answer of ready()
constexpr uint64_t HeartbeatMs=5000,TimeoutMs=45000,RetainMs=90000,LostMs=15000,HoldSkipMs=3000,
    SkipAckMs=4000,SkipRetryMs=1500,ReadyAskMs=3000,FarewellMs=30000,FloodWindowMs=10000;
constexpr unsigned SkipAttempts=3,SayBudget=16,PeerChangeBudget=12,PeersMax=64,PerPeerMax=16,MineMax=world::cutscene::PerPlayer;
constexpr unsigned VoteSecondsMin=10,VoteSecondsMax=120,VoteSecondsDefault=60,WindowSecondsDefault=120,WindowSecondsMin=10,WindowSecondsMax=600;
int64_t keyOf(uint64_t id);   // the 62-bit key the server and the others see
Rule ruleFrom(const std::string& name,bool& known);

// What one tick of the cutscene glue (mod_runtime_cutscene.cpp) does. The rule Each, the player's own default, means nobody votes and each player
// may skip his own copy of a cutscene; it does not mean the cutscene is not read. The reading (cutstate.h) is what the cutscene follow
// (cutfollow.h) plans and starts from, so with cutscene_state on it runs under every rule: ReadOnly reads it and leaves the vote idle, Full is the
// vote (a rule that votes, a scene already active, or the lab), Skip does nothing.
enum class Tick {Skip,ReadOnly,Full};
Tick tickMode(Rule rule,bool lab,bool sceneActive,bool stateOn);
struct Settings {Rule rule=Rule::Each;unsigned voteSeconds=VoteSecondsDefault,windowSeconds=WindowSecondsDefault;bool together=false;};
// The player's own choices (the config keys cutscene_skip, cutscene_vote_seconds, cutscene_window_seconds, cutscene_together).
struct Own {std::string rule="each";unsigned voteSeconds=VoteSecondsDefault,windowSeconds=WindowSecondsDefault;bool together=false;};
// The server's rule `cutscene_skip`, read like the story rules: a lost or malformed answer keeps the last good one until it is
// PolicyAgeMs old, then, with no answer and with a server that does not know the rule, `players` applies.
constexpr uint64_t PolicyReadMs=groupevents::FailWaitMs,PolicyAgeMs=groupevents::WaitMaxMs;
class Policy {
public:
    void read(const std::string& body,uint64_t now);
    Settings settings(const Own&,uint64_t now) const;
private:
    std::string rule_="players";uint64_t at_=0;bool read_=false;
};

struct View {
    Settings settings;
    bool online=true;       // the glue's own view of the server connection (false: lost)
    bool hostIsMe=false;    // this player runs the group server
    std::set<int64_t> gone; // players (the server's party numbers) the glue knows have left: taken out of every count
    unsigned nearby=0;      // other players the glue considers near: how many the optional ready phase waits for
};
struct Tally {
    unsigned total=0,votes=0,required=0;   // players in the cutscene, who voted to skip, how many are needed
    std::vector<int64_t> voters;           // their party numbers; 0 is this player
    bool hostIn=false;
    // For the story display's vote card (storycards.h): the group has decided (this player's game skips), the milliseconds this
    // player's own vote has left before it runs out (-1: he has not voted, so no clock runs), the host's party (0: none known or
    // this player), and the names the others gave.
    bool decided=false;int64_t leftMs=-1;int64_t host=0,self=0;std::map<int64_t,std::string> names;
};
struct Step {
    std::vector<groupevents::Event> say;   // for the Courier
    bool skip=false;uint64_t skipId=0;     // trigger the game's skip of this cutscene now (once per decision attempt)
    bool allowLocalSkip=false;             // the game's own skip may act now; otherwise the press is a vote()
    bool inCutscene=false;
    Tally tally;
    std::string hud;                       // text to show while it is not empty
    std::vector<std::string> log;          // info log lines
};
struct Ops {
    std::function<void(std::vector<groupevents::Event>)> send;
    std::function<bool(uint64_t id)> skip;   // false: the game refused
    std::function<void(const std::string&)> log;
    std::function<void(const std::string&)> hud;
};
class Vote {
public:
    explicit Vote(uint64_t generationSeed=0):serial_(generationSeed){}
    // The game's facts. id: 64-bit hash of the game's identity of the cutscene.
    void enter(uint64_t id,Kind,bool skippable,uint64_t now);
    void leave(uint64_t id,Why,uint64_t now);
    void vote(uint64_t id,bool skip,uint64_t now);   // the player pressed skip (true) or took the vote back (false)
    void holdSkip(bool down,uint64_t now);           // the separate hold-to-skip input: down for 3 s skips alone, whatever the rule
    // Optional phase before a cutscene may start (Settings::together, off by default): Wait or Go for this id.
    Start ready(uint64_t id,const View&,uint64_t now);
    void hear(const groupevents::Answer&,uint64_t now);
    Step step(const View&,uint64_t now);
    bool apply(const Step&,const Ops&,uint64_t now);   // false when the game refused the skip
    void reset();   // a new session or a load: everything is forgotten, nothing is said
    bool in(uint64_t id) const;
private:
    struct Mine {uint64_t id=0;int64_t key=0;uint64_t gen=0,seq=0;int state=world::cutscene::Left;Kind kind=Kind::Movie;bool skippable=true;
        int64_t entered=0,votedAt=0,finishedAt=0,lastSay=0,asked=0;unsigned quick=0;Rule rule=Rule::Each;bool dirty=true;};
    struct Peer {std::string name;int64_t party=0,key=0;uint64_t gen=0,seq=0;int state=0,flags=0;int64_t entered=0,said=0,decided=0,votedAt=0;};
    struct Local {bool decided=false,joined=false,expired=false,held=false,gaveUp=false,refused=false,lostTold=false;
        unsigned attempts=0;int64_t lastAttempt=0,voteSince=0;};
    Mine* current();
    const Mine* current() const;
    void say(Mine&,int state,int64_t now);
    groupevents::Event event(const Mine&,int64_t now) const;
    bool flood(int64_t party,int64_t now);
    void leaveNow(Mine&,int64_t now);
    bool lost(const View&,const Mine*,int64_t now) const;
    std::map<int64_t,Mine> mine_;int64_t currentKey_=0;Local local_;
    int64_t self_=0;   // this player's own party, as the server said it
    std::map<std::pair<int64_t,int64_t>,Peer> peers_;   // (party, key)
    std::map<int64_t,std::vector<int64_t>> changes_;     // per party: when a state change was accepted
    std::vector<int64_t> said_;int64_t lastRead_=0;bool readSeen_=false;
    std::string epoch_;std::set<std::string> oldEpochs_;
    bool holdDown_=false;int64_t holdSince_=0;uint64_t serial_=0;
    std::map<int64_t,int64_t> lastLeft_;                 // key: when this game left it, the earlier viewing's end
    std::vector<std::string> log_;
};
}
