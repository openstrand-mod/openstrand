#pragma once
// Signs other players put up, at once (opt-in `group_signs` with the server the game signs in to; ../world/README.md,
// "Signs, at once"; game_offsets.md, "Signs at once"). A game asks the server for other players' signs only when it
// loads an area, so a sign another player puts up while this one plays would stand at his next load of that area. The
// mod reads `…/coop/signs` instead, every few seconds, with the notice token, and puts up each sign it lacks near the
// porter the way the game puts up a served sign (its own consumer, 0x3468f00): a sign record with the server's id, the
// builder, the place and the kind, made by the sign manager (0x34651e0), then each comment with its phrases and likes
// (0x3468c50). A sign taken down on the server is taken down here (Net signs only, 0x34675b0); new likes are shown.
//
// Game-free here: the answer, the plan (what to put up, take down, show again, when to give up) and the reader of the
// game's sign list. The calls into the game are Windows-only (openGame) and checked by their bytes before use.
#include "codepins.h"
#include "structures.h"
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>
namespace mod::discovery { class Sampler; }
namespace mod::groupsigns {
constexpr uint64_t WaitMinMs=1000,WaitMaxMs=60000,FailWaitMs=10000;   // the server's pace, bounded; after a failed read
constexpr double NearMetres=2000;          // only signs within this of the porter are put up (the rest wait)
constexpr unsigned PerStep=4;              // at most this many put up in one step
constexpr unsigned TriesPerSign=3;         // a sign the game does not keep after this many tries is given up
constexpr uint64_t RetryMs=10000;          // how long a sign put up has to appear before it is tried again
// The game keeps at most 150 other players' signs and drops its oldest one for a new one past that (0x34651e0): the
// mod stops short of it, so the signs the game was handed itself are never pushed out by these.
constexpr size_t MaxNet=120;
constexpr size_t MaxComments=4,MaxPhrases=16,MaxText=64;
// One comment of a sign (OTGCComment): `phrases` the base phrase then its options (ids of the game's phrase tables),
// `writer` "" for the builder, `reference` the game's `r`, `parent` its `pi`, `deleted` its `d`, `likes` its `lp`
// (the sign's likes on the server).
struct Comment { std::vector<uint16_t> phrases; std::string writer,reference; int8_t parent=-1; bool deleted=false; int32_t likes=0; };
// `kind`: the EDSSignboardType name the game uploaded (`st`, "Type1001"..); `area` the `m` the game uploaded.
struct Sign { std::string id,creator,kind; uint32_t area=0; structures::Transform at; std::vector<Comment> comments; };
struct Answer { bool read=false,full=false,more=false; std::string version; uint64_t waitMs=3000;
                std::vector<Sign> signs; std::vector<std::string> removed; unsigned skipped=0; };
Answer parse(const std::string& body);
uint64_t delayAfter(const Answer&,unsigned& failures);
// A sign the game holds (the sign manager's list): `owner` 0 the player's own, 1 another player's (Net), 2 the game's.
constexpr uint8_t Own=0,Net=1;
struct Held { std::string id; uint8_t owner=0,kind=0; std::array<double,3> position{}; uint64_t address=0; uint32_t index=0; };
// Reading the sign manager (image+0x7c12f10): +0x28 count, +0x30 the signs; a sign +8 its place (3 f64), +0x50 its id
// (an engine string), +0x74 owner, +0x80 kind. `read` is a guarded copy (false: not readable); what cannot be read is
// left out. The caller holds the manager's lock (+0x68, an SRW lock) shared.
using Read=std::function<bool(uint64_t,void*,size_t)>;
constexpr uint64_t ManagerGlobal=0x7c12f10,RecordUser=0x48;constexpr uint32_t MaxHeld=1024;
// The game's routines a sign is made through (groupsigns.cpp), each build's first bytes (the Xbox app's build too:
// another compile, docs/design/xbox.md); selfPins: the "is it this player" test, a function of its own only in the
// pinned build (the Xbox build has it inlined, so there the mod tests it: userIsSelf, the same `[user] == 1`).
const codepins::Table& routinePins();
const codepins::Table& selfPins();
bool userIsSelf(const uint8_t* user);
bool xboxBuild(const discovery::Sampler&);
std::vector<Held> readHeld(const Read&,uint64_t manager);
// What to do now: the comments' likes to show again on a sign the game holds (its address and index then).
struct Update { Sign sign; Held held; };
struct Step { std::vector<Sign> make; std::vector<Held> remove; std::vector<Update> update; std::vector<std::string> givenUp; };
class Plan {
public:
    void take(const Answer&);   // a read: a full one replaces what is wanted, else it adds and removes
    Step step(const std::vector<Held>& held,const std::array<double,3>& porter,bool porterKnown,uint64_t now);
    void refused(const std::string& id);   // the game refused it (kind, phrase, place): never tried again
    size_t wanted() const {return wanted_.size();}
    bool idle() const {return wanted_.empty()&&drop_.empty();}
private:
    std::map<std::string,Sign> wanted_;std::set<std::string> drop_,givenUp_;std::map<std::string,unsigned> tries_;
    std::map<std::string,uint64_t> askedAt_;std::map<std::string,std::vector<int32_t>> shown_;   // likes as last shown
};
std::vector<int32_t> likesOf(const Sign&);
// The reads, on a thread of their own at the server's pace (as livebuild.h): each answer is kept for the game thread.
constexpr size_t AnswersKept=16;
struct Result { int status=0; std::string body; };
class Reader {
public:
    using Get=std::function<Result(const std::string& since)>;
    Reader(Get,std::function<void(const std::string&)> log);
    ~Reader();
    std::vector<Answer> take();
private:
    void run();
    Get get_;std::function<void(const std::string&)> log_;std::vector<Answer> answers_;
    std::mutex lock_;std::condition_variable wake_;bool stop_=false;std::thread thread_;
};
// The game's side (Windows): every routine checked by its bytes when opened (throws when one differs). On the game thread.
struct Made { bool ok=false,transient=false; std::string why; uint64_t address=0; };   // transient: try again later
class Game {
public:
    virtual ~Game()=default;
    virtual std::vector<Held> held()=0;                 // under the manager's lock, shared
    virtual Made make(const Sign&)=0;                   // the game's own steps for a served sign
    virtual bool remove(const Held&)=0;                 // a Net sign only, by its place in the list (checked again)
    virtual bool update(const Update&)=0;               // its comments' likes and deleted flags, as a new answer does
};
std::unique_ptr<Game> openGame(discovery::Sampler&);
}
