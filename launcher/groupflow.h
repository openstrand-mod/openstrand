#pragma once
// Catching up with the group (docs/design/group-story-save.md) without a window: what the server keeps, which orders this player's save has, who is
// further on, and what follows from it. The mod notes the orders of each save (mod/groupbook.h); the server compares again (world/groupstory.h).
#include "storysave.h"
#include "playthroughs.h"
#include "../world/groupstory_format.h"
namespace launcher::groupflow {
using world::groupstory::Meta;using world::groupstory::Orders;using world::groupstory::Relation;using world::groupstory::Book;
using Fetch=strand::Transport;
inline constexpr const char* BookFile="story-group-saves.json";
inline constexpr const char* SessionFile="story-group-session.json";
inline constexpr const char* NewsFile="story-group-news.json";
inline constexpr const char* EpochField="group_epoch";        // on the playthrough: the epoch this story was last the group's in
inline constexpr const char* PublishField="group_publish";    // on the playthrough: "1" when its server took this player's story at the last contact
inline constexpr const char* DeclinedField="group_declined";  // on the playthrough: the group's save (its generation) the player answered "stay on my own" to
inline constexpr const char* BeforeField="group_epoch_before";   // on the playthrough: EpochField from before the last save taken, back with Undo
// ---- the server ----
struct State { int64_t epoch=0;std::string rule;bool mayPublish=false,fromOwner=false;std::optional<Meta> save,split;std::vector<Meta> older; };   // fromOwner: the server's owner brought `save`
// None: this server knows no group save (an older one), or it is switched off there: everything is as it was before there was one.
enum class Look {Ok,None,Failed};
// Signs this target's calls, also on a server without keys: there the account still says who plays, and the key whose save it is.
bool introduce(strand::Target&,const strand::Policy&,int64_t localNow,std::string& why);
Look describe(const strand::Target&,const Fetch&,State&,std::string& why);
storysave::Download download(const strand::Target&,const Fetch&,const Meta&,const std::filesystem::path& temp,const std::function<bool(int64_t,int64_t)>& progress={});
// Current: the group goes on from this save. Split: kept beside the group's until the owner chooses. Behind, Same, Moved, SplitOpen: refused, nothing
// changed. Failed: not sent this time.
enum class Sent {Current,Split,Same,Behind,Moved,SplitOpen,Refused,Failed};
Sent put(const strand::Target&,const Fetch&,const std::string& bytes,const std::string& title,const Orders&,int64_t epoch,saves::Store,State& after,std::string& why,const json::Value& cases=json::Value::array());
// The owner's three answers: choose (the split's save or the group's), rollback (an older one kept there), remove. Signed with the owner's key.
bool settle(const strand::Target&,const Fetch&,const std::string& op,int64_t generation,State& after,std::string& why);
// ---- this player ----
Book readBook(const std::filesystem::path& mod);      // empty when there is none or it is damaged
// A save taken from the group is signed for this account, so its bytes are new: noted here, the mod has not seen it. Only while the game is closed.
void noteTaken(const std::filesystem::path& mod,const std::filesystem::path& account,const std::string& playthrough,const Meta&);   // what the save put in place holds: its orders, and the shared cases
struct Mine {
    bool any=false;          // there is a save at all
    bool known=false;        // the orders of `save` are known
    bool newest=false;       // and it is the newest one; else the player went on since and nobody noted those saves
    saves::Checkpoint save;Orders done;
};
Mine mine(const std::filesystem::path& account,const Book&);
// ---- what follows ----
enum class Next {
    Nothing,      // the same point of the story, or nothing to do
    Unknown,      // cannot be compared: keep mine, say why, never replace
    Publish,      // mine is further on (or a split the group does not know yet): offer it
    CatchUp,      // the group is further on: ask
    Moved,        // the owner went back or chose the other side of a split: ask whether to go along
    Waiting,      // split, and the owner has to choose
    Own           // the player stayed on a save of their own when the group went on from another one; asked again when the group's save is a newer one
};
struct Decision { Next next=Next::Nothing;Orders gained,lost;std::string name;bool adopt=false;bool sure=true; };   // adopt: this story is the group's, remember its epoch
Decision decide(const State&,const Mine&,int64_t epoch,int64_t declined,const std::string& me);
// Whether a first-time joiner starts from the group's save and not from the host's newest one: only when somebody else brought it. What the host
// has themselves is in their own newest save, which is never older.
bool firstFrom(const State&);
storysave::Meta plain(const Meta&);
// ---- words ----
std::string numbers(const Orders&);                     // "19, 20 and 22"; the numbers the game shows
struct Question { std::string title,text,yes,no; };
Question question(const Decision&,const State&,const playthroughs::Summary& mine,const std::string& gear={});   // gear: what becomes of the player's own (ownthings.h words)
// ---- the server's owner: a split, and going back to an older save ----
// The saves the server keeps, for the "Server owner" window. op "": the group goes on from it already.
struct OwnerRow { std::string op;int64_t generation=0;std::string text,ask; };
std::vector<OwnerRow> ownerRows(const State&,const std::function<std::string(int64_t)>& when);   // when: a time of the server in words
std::string ownerText(const State&);                    // what the group's story is at, and for a split who finished what
Question splitQuestion(const State&);                   // asked of the owner before the game: yes = the group's save, no = the other side
// ---- one round while the game runs, after it and at a start ----
struct Session { bool offer=true;int64_t epoch=0,declined=0;std::string playthrough;saves::Store store=saves::Store::Steam; };
json::Value sessionDocument(bool offer);
struct Round { Look look=Look::Failed;State state;Decision decision;std::optional<Sent> sent;std::string message;bool adopt=false; };   // adopt: keep state.epoch on the playthrough
// `refused`: the fingerprint of a save the server did not take, so it is not offered again every round.
Round round(const strand::Target&,const Fetch&,const Session&,const std::filesystem::path& mod,const std::filesystem::path& account,std::string& refused);
std::string line(const Round&);       // for the launcher's log: no names, no orders, no fingerprints
std::string playLine(const Round&,bool away=false,bool owner=false);   // for the Play page; away: he plays alone, and this was the first word from the server; owner: this launcher runs the server
// What the running game tells the player, once for each save: somebody else is further on, or the story is split.
json::Value news(const Round&,const std::string& playthrough,bool away=false);
// ---- the next start, decided in the game's menu (world/groupstory_format.h Turn, Wish) ----
using world::groupstory::Turn;using world::groupstory::Wish;
inline constexpr const char* TakenByField="group_taken_by";   // on the playthrough: the fingerprint of the group's save it took last, a space, and whose that was
Turn turn(const Round&,const std::string& playthrough,const std::string& gear);   // gear: Turn::gear
// The save that comes back with Undo, when there is one. `account`: its folder in the history; `now`: the orders the present save has.
std::optional<Turn::Back> back(const playthroughs::Store&,const std::string& playthrough,const saves::Account&,const std::function<std::filesystem::path(const std::string& entry)>& folder,const Book&,const Mine& now);
std::optional<Wish> readWish(const std::filesystem::path& mod);
// What he answered in the game to the question the launcher has now; nothing: ask.
std::optional<bool> answered(const std::optional<Wish>&,const std::string& playthrough,const Round&);
// ---- the group's server is not there: play on alone, the group gets it later ----
// The story of the group with this invite, when there is a save in it: the one played last. A save set that starts from the player's own save at
// every join is no group story.
std::optional<playthroughs::Playthrough> awayStory(const playthroughs::Store&,const std::string& groupHash);
// `kept`: the server takes this player's story (PublishField); `offer`: and the player offers it.
Question awayQuestion(const std::string& story,const playthroughs::Summary& mine,bool kept,bool offer);
}
