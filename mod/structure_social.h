#pragma once
#include "image.h"
// Native builder labels and structure likes for livebuild copies. All calls/writes run on the game thread.
#include "codepins.h"
#include "own_strand.h"
#include <functional>
#include <string>
#include <unordered_map>
namespace mod::structure_social {
struct Metadata {std::string creator,name;int64_t likes=-1;};
using Read=std::function<bool(uint64_t,uint8_t*,size_t)>;
using Write=std::function<bool(uint64_t,const uint8_t*,size_t)>;
constexpr uint32_t HistoryPace=0x2e1b839;
// Replace only the native history poll interval (normally settings seconds * 1000) with 3000 ms.
// The game's own in-flight state, saved history cursor, awards and notices remain in charge.
// The game's functions nativeCalls goes through, each build's first bytes; the user record's state byte for this build.
const codepins::Table& pins();
uint64_t userStateAt(const discovery::Sampler&);
bool patchHistory(mod::ImageBase base,const Read&,const Write&);
struct Calls {
    std::function<uint32_t(const std::string&,const std::string&)> user; // returned user reference is owned
    std::function<void(uint32_t)> release;
    std::function<bool(uint64_t,uint32_t)> bind; // assign creator and rebuild the native like record
    std::function<bool(uint64_t,uint32_t)> likes; // native online-total setter, preserving local pending likes
};
// What was last given to one record (by online id): applied again only when the server's metadata or the game's
// record (object, creator user, like key) changed, so a steady world makes no native calls.
struct Done {uint64_t object=0;uint32_t creator=0,key=0;Metadata social;};
using Memo=std::unordered_map<std::string,Done>;
constexpr size_t MemoMax=4096;   // forgotten all at once beyond this (each is applied once more, nothing else)
// Re-read identity before every mutation: only a built Net record with exactly this online id is touched.
bool apply(const discovery::Sampler&,const own_strand::Structure&,const Metadata&,const Calls&,Memo* memo=nullptr);
Calls nativeCalls(discovery::Sampler&); // checks every called function before returning
}
