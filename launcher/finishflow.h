#pragma once
// Group completion handoff. Downloads are staged away from active slots; adoption uses the ordinary start planner.
#include "storysave.h"
#include "playthroughs.h"
#include "playflow.h"
#include "../world/storyfinish_format.h"
namespace launcher::finishflow {
using Session=world::storyfinish::Session;
struct Staged {int64_t generation=0;std::string hash,host;world::storyfinish::Coverage covered;bool otherStory=false;};
json::Value document(const Staged&,const Session&);
bool authorisedPublisher(strand::Target,const storysave::Fetch&);
// An exact named checkpoint, never saves::newest's fallback. The manifest must be of the current host's playthrough and server
// and its file must still have the named size and hash; it may come from an earlier launch (an unpublished capture is kept).
std::optional<saves::Checkpoint> exact(const std::filesystem::path& mod,const std::filesystem::path& account,const Session&,json::Value& coverage);

// ---- The host at a launch ----
struct Start {bool forget=false,dropReady=false;std::optional<world::storyfinish::Coverage> covered;std::string why;};
// What a launch does with the coverage that is already there (`server`: the group server's finished save, `ready`: an exact()
// manifest not yet published). Nothing is forgotten merely because the host launched again: only another playthrough's
// coverage goes, and every coverage goes when this player does not share the story. The mod later checks that the covered
// orders are still completed (Session::covered) and asks for the forget itself when they are not.
Start planStart(const Session&,const std::optional<world::storyfinish::Coverage>& server,const std::optional<world::storyfinish::Coverage>& ready);

// ---- The guest ----
// What this player already took (or declined) of the host's saves in this playthrough, kept in its playthrough record.
struct Taken {int64_t generation=0;std::string hash,timeline;int64_t sequence=0;};
using Fields=std::vector<std::pair<std::string,std::string>>;
Taken readTaken(const std::function<std::string(const std::string&)>& field);
// A publication newer than what was taken: a higher generation, or the next one of the same timeline; never the same bytes.
bool newerThan(const Taken&,const storysave::Meta&);
enum class Offer {None,Continue,OtherStory};
// Offered only for a newer covered publication of this group (the server's `next` generation bounds what can exist). A known
// host playthrough is pinned: another one is still offered, with its own words (OtherStory).
Offer eligible(const Session&,const storysave::Meta&,const Taken&,const std::string& hostPlaythrough,int64_t next);
// Preserve explicit start rules; the default first-time rule offers later completed saves with a question.
Offer offerAtStart(playthroughs::Kind,playthroughs::Start,const storysave::Meta&,const Taken&,const std::string& server,const std::string& hostPlaythrough,int64_t next);
std::string offerText(Offer);
// The finished save replaces the plan only where the plan would keep the guest's own save under host_first (Mine). Plans that
// take or ask about the host's save keep the server's newest save: the finished one is never older than a newer plain save.
bool offerInstead(playflow::Plan&,Offer);
enum class Record {None,Taken,Declined};
// Every take is recorded (covered or not), and so is the answer "use my own" to the offered finished save; Cancel never is.
Record recordAfter(const playflow::Plan&,playflow::Answer,bool finishedOffer);
Fields recordFields(Record,const storysave::Meta&);
// The staging folder's download file: one fixed name, every other .part file in the folder removed first.
std::filesystem::path partFile(const std::filesystem::path& folder);
// A staged offer from an earlier run, if its save is still there and unchanged (so it is neither fetched nor announced again).
std::optional<Staged> loadStaged(const std::filesystem::path& folder,const saves::Account& account);
Staged stage(const Session&,const storysave::Meta&,const std::string& bytes,const saves::Account& account,const std::filesystem::path& destination,const std::string& host,playthroughs::Fs* fs=nullptr);

// ---- One sharing round of the host ----
// The covered save first (when the mod named one), then always the ordinary newest-save round: a covered upload neither settles
// the phase nor stands in the way of ordinary sharing, and a failing one only leaves `coveredNote`.
playflow::PublishResult sharingRound(storysave::Publisher&,strand::Target,const storysave::Fetch&,const Session& context,const std::filesystem::path& mod,
    const std::filesystem::path& account,const std::optional<saves::Checkpoint>& mine,const std::filesystem::path& file,int64_t now,bool running,bool exit,
    int64_t offset,std::string& resetSeen,std::string& coveredNote);
}
