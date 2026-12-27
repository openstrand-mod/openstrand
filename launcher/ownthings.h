#pragma once
// A player's own gear and lockers over a start from somebody else's save (docs/design/group-story-save.md, "Keeping your own things"), without a
// window. The mod notes which things each save has; when another save takes its place, those things are owed to the player. This keeps what is owed
// beside the playthrough, hands it to the game at each start and strikes it out when the game says that the server has given it.
#include "../world/groupstory_format.h"
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
namespace launcher::ownthings {
using world::groupstory::Gear;
inline constexpr const char* OwedFile="own-things.json";   // in the playthrough's folder
constexpr size_t EntriesMax=8;                             // takes remembered, so that each can be undone
constexpr int64_t NowSeconds=60;                           // a save this long after the record made when it began has those things
// The save that is about to be replaced: its fingerprint, and what of it is the player's own. gear empty: nobody noted it, so nothing can be given.
// settled: they are with the group already. shared: this server shares cargo; without that nothing can be given.
struct Before {std::string save;std::optional<Gear> gear;bool settled=false,shared=true;bool any() const {return !save.empty();}};
struct Places {std::filesystem::path mod,account,story;std::string playthrough,server;};   // the mod's folder, the account's saves in the playthrough, the playthrough's own folder; ids
Before before(const Places&);
// Another save has taken its place (`host`: its fingerprint as the store keeps it). Nothing is owed when the save is the same, or nobody knows what was his.
bool taken(const Places&,const Before&,const std::string& host,const std::string& choice,int64_t now);
// The save of before has been put back (Store::undo): what was given for that take goes again.
void undone(const Places&,const std::string& host,int64_t now);
// The game's answer about the last start.
void settle(const Places&);
// Before every start: which playthrough the game plays and what it has to settle on this server.
void handOver(const Places&);
// What the player is told before they answer: what becomes of their gear. "" when there is nothing of theirs.
std::string words(const Before&,const std::string& choice);
}
