#pragma once
// The cutscene state of a player: the kind the game's state flags give, and the sequence behind the player's entity (root
// GUID, frame, stop frame, next frame, parent), with the rule that two players in the same root within 5 s are in the same
// cutscene. Reads only: no game call, no write. Layouts and addresses: game_offsets.md, "Cutscene state per player".
// The addresses and the rule come from Stranded Together (TrollTaylor/stranded-together@937adbe, native/mod/scene_sync.cpp
// and scene_rules.hpp), checked against this build (CREDITS.md).
//
// Three parts. The reader (read, verify) turns one entity into a Reading. The Tracker keeps one player's reading steady
// (a fall of the kind needs 300 ms, the last non-zero root stays while the kind holds). Together is the group's view: each
// player's current cutscene by the key the cutscene vote already says to the server, and which players are in the same one.
#include "codepins.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace mod::cutstate {
using Guid=std::array<uint8_t,16>;
// The cutscene kind from the game-state words (current | requested): a movie, an in-game cutscene, or a cutscene outside the
// playable private room (PrivateRoom with StayPrivateRoom is the room one walks in, not a cutscene).
enum class Kind:uint8_t {None=0,Cutscene=1,InGame=2,Movie=3};
constexpr uint64_t GsPrivateRoom=uint64_t(1)<<3,GsCutscene=uint64_t(1)<<6,GsMovie=uint64_t(1)<<18,GsInGame=uint64_t(1)<<19,GsStayRoom=uint64_t(1)<<39;
Kind kindOf(uint64_t gameState);
const char* kindName(Kind);
// Pinned addresses (relative to the image base). The sequence component is found as the game's Entity::IsBoundToSequence does:
// the entity's component table (+0x90: +8 components, +0x10 count, +0x18 sorted i16 keys) searched for the type whose
// {u16 key, u16 range} the game writes at SequenceType (it is 0xFFFF 0xFFFF in the image and filled at run time).
constexpr uint64_t SequenceType=0x4b67bc0,IsBound=0x2381700,Lookup=0x22b2a60,FrameGetter=0x24d07c0;
constexpr uint64_t Components=0x90,ComponentsList=0x8,ComponentsCount=0x10,ComponentsKeys=0x18,ComponentSequence=0x50;
constexpr uint64_t SeqStop=0x33c,SeqFrame=0x378,SeqNext=0x37c,SeqParent=0x450,SeqResource=0x58,ResGuid=8;
constexpr uint64_t GsNow=0x8,GsNext=0x10;                        // DSGameState: the bits this frame and the bits asked for
constexpr uint64_t WeakBias=0x20,RefFlags=0x8,EntryResource=0x20;   // a weak handle is its object + 0x20; a StreamingRef record's flags (bit 59 loaded) and its entry's resource
constexpr uint64_t IsBoundTypeOperand=0x31,IsBoundCall=0x38;      // in IsBound: the lea of the sequence type and the call of the lookup (offsets from its start)
constexpr int MaxSteps=8;       // the parent chain is followed this far (the game's roots are shallow)
constexpr int MaxComponents=4096;
// "" when every function this reader depends on has this build's bytes (and the type reference of IsBound is SequenceType),
// else why not. The first caller pays the reads. Nothing is read from the entity.
std::string verify(const discovery::Sampler&);
const codepins::Table& pins();   // the pinned functions (bytes proven against the build); the test lays them into a fake image
// One look at one entity. Every field says whether it was read; a failed read never becomes a zero that looks like a value.
struct Reading {
    bool gsKnown=false;uint64_t gs=0;Kind kind=Kind::None;       // DSGameState current | requested
    bool lookedUp=false,bound=false;                              // the component table was read; the entity has a sequence
    bool frameKnown=false;int32_t frame=0,stop=0,next=0;          // of the entity's own sequence
    int steps=0;uint64_t root=0;bool rootFrameKnown=false;int32_t rootFrame=0;   // the root: the chain's end (steps parents up)
    bool rootLoaded=false;Guid guid{};                            // the root's SequenceResource GUID (+8), when its resource is loaded
    const char* why="";                                           // "" or why the sequence was not read
    bool rootGuid() const {for(auto b:guid)if(b)return true;return false;}
};
// gs: DSGameState's two words (the image-relative slot is game::DSGameState::Slot). entity 0: only the kind.
Reading read(const discovery::Sampler&,uint64_t entity);
std::string describe(const Reading&);
std::string hex(const Guid&);
constexpr double FallMs=300,LinkWindowMs=5000;
// One player's cutscene held steady. The kind falls to None only after FallMs without one (a gap between back-to-back
// sequences is no end); the root is the last non-zero GUID of this cutscene and `rootSince` the time it was first seen; `cutNo`
// counts the cutscenes (it rises when a kind appears after a fall). Not thread safe: the game thread's.
class Tracker {
public:
    struct Out {Kind kind=Kind::None;Guid root{};bool rootKnown=false;double kindSince=0,rootSince=0;uint32_t cutNo=0;int32_t frame=0,stop=0,next=0;bool frameKnown=false;};
    const Out& feed(const Reading&,double nowMs);
    const Out& now() const {return out_;}
    void reset(){*this=Tracker{};}
private:
    Out out_;double lastKind_=0;
};
// True once for each root a cutscene newly shows (its first sight, or a different one): the log says it, because the line said
// when the cutscene began (the root not read yet: "root unknown") is the only one the kind change gives. `seenSince` is the
// caller's memory (the root's rootSince last told; 0 none) and is cleared when the cutscene has no root.
bool rootNews(const Tracker::Out&,double& seenSince);
// The rule: the same non-zero root, first seen within `window` of each other (on one clock).
bool linked(const Guid& a,double aFirstMs,const Guid& b,double bFirstMs,double window=LinkWindowMs);
// The group's view of who is in which cutscene. A member is one player (the server's party number) in the cutscene whose key
// the vote says (cutscene_game.h: the key of the root's GUID and kind), seen first at `firstMs` on the local clock. Players
// whose entries are not heard again within `staleMs` are not in it any more. Two members are in the same cutscene when they
// say the same key within the link window; N players make one cluster (a chain of links), not pairs.
class Together {
public:
    struct Member {int64_t party=0;uint64_t key=0;Kind kind=Kind::None;double firstMs=0,heardMs=0;};
    struct Cut {uint64_t key=0;Kind kind=Kind::None;double firstMs=0;std::vector<int64_t> parties;};
    void say(const Member&);                  // a player in a cutscene (or still in it): heardMs is when this was said
    void leave(int64_t party);
    void clear(){members_.clear();}
    std::vector<Cut> cuts(double nowMs,double staleMs) const;     // the clusters, largest first; a lone player is a cluster of one
    const Cut* cutOf(const std::vector<Cut>&,int64_t party) const;
    bool sameCut(int64_t a,int64_t b,double nowMs,double staleMs) const;
    size_t size() const {return members_.size();}
private:
    std::map<int64_t,Member> members_;
};
}
