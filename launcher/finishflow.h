#pragma once
// Group completion handoff. Downloads are staged away from active slots; adoption uses the ordinary start planner.
#include "storysave.h"
#include "playthroughs.h"
#include "../world/storyfinish_format.h"
namespace launcher::finishflow {
using Session=world::storyfinish::Session;
struct Staged {int64_t generation=0;std::string hash,host;world::storyfinish::Coverage covered;};
json::Value document(const Staged&,const Session&);
bool authorisedPublisher(strand::Target,const storysave::Fetch&);
// An exact named checkpoint, never saves::newest's fallback. Instance and playthrough must be the current host's.
std::optional<saves::Checkpoint> exact(const std::filesystem::path& mod,const std::filesystem::path& account,const Session&,json::Value& coverage);
// True only for a newer covered publication of this group. A known host playthrough is pinned across runs.
bool eligible(const Session&,const storysave::Meta&,int64_t last,const std::string& hostPlaythrough);
// Preserve explicit start rules; the default first-time rule offers later completed saves with a question.
bool offerAtStart(playthroughs::Kind,playthroughs::Start,const storysave::Meta&,int64_t last,const std::string& server,const std::string& hostPlaythrough);
Staged stage(const Session&,const storysave::Meta&,const std::string& bytes,uint32_t account,const std::filesystem::path& destination,const std::string& host,playthroughs::Fs* fs=nullptr);
}
