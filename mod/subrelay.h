#pragma once
// Subtitles for everyone (config `subtitle_relay`, `subtitle_relay_apply`; docs/reference/features/subtitle-relay.md). A followed cutscene
// or talk shows its subtitles in the game that plays it; this relays them so the group's other games show them too. The game's own
// request 0x14361A6C0 (show, a LocalizedTextResource for the text and one for the speaker, a 16-byte line key, two words) and remove
// 0x143618BA0 (the line key) are watched; a line is said as event kind `subtitle` (world/orderflags.h) and shown by a game that does
// not play the scene itself through the same request. The hooks, the request layout and the fake resource come from Stranded
// Together (TrollTaylor/stranded-together@937adbe, native/mod/sub_relay.cpp, sub_rules.hpp, partner_voice.cpp), checked against this
// build and re-made for many players. Pure here: the line codec and which lines this game shows.
#include "gamelayout.h"
#include "discovery.h"
#include "groupevents.h"
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace mod::subrelay {
constexpr uint64_t RequestRva=0x361a6c0,RemoveRva=0x3618ba0,VtableSlotShow=0x3f15240,VtableSlotRemove=0x3f15248;
struct Line {uint64_t key=0;uint32_t word5=0,word6=0;uint8_t kind=0,mode=0;std::string text,speaker;};
// The 16-byte line key as one 52-bit number (a hash; two lines of one scene never share it in practice).
uint64_t hashKey(const uint8_t key[16]);
groupevents::Event show(const Line&);
groupevents::Event remove(uint64_t key);
// A relayed line stays up until its sender's remove arrives; the game's own subtitle HUD keeps a line with a zero
// paging time until a remove names its key (DSUISubtitlesHUDLogic::OnMsgRemoveSubtitle 0x30d48e0), so a remove that never
// comes (lost, or the sender left) would leave it on the screen. Such a line is taken down after ShownMostMs. A line heard
// StaleAgeS or more after its sender said it is over there already and is not shown. A line this game played itself is
// not shown again from a friend's copy for RecentMs after its own remove, nor one a friend's copy of which was up here: every
// player of a group gets the same radio call when he takes the same order, minutes apart (live st55: each line three times).
// A friend's line is for those around him: from a player known to be further than NearM away it is not shown.
// The 15 s take-down follows Stranded Together's subtitle relay (native/mod/sub_relay.cpp).
constexpr uint64_t ShownMostMs=15000,RecentMs=600000;constexpr int64_t StaleAgeS=8;constexpr double NearM=60;
// While this game has lines of its own up, and until OwnTalkMs after the last (the pause between two lines of a talk), no friend's line comes on
// top of them (live st56: two players at one hologram, each with both texts over each other).
constexpr uint64_t OwnTalkMs=8000;
class Book {
public:
    // Heard from another player at NOW (ms): the line to show now, or nothing (a repeat, an echo, a stale line, a line
    // this game plays, or that was up here lately). elsewhere: not for this porter now: the player
    // who said it is known to be further than NearM away, or this game is in a scene, a menu or a load of its own.
    bool hear(const groupevents::Event&,Line& out,uint64_t now,bool elsewhere=false);
    // This game's own request: remembered, so the relayed copy of the same line is not shown twice. The relayed
    // lines that were up are forgotten and returned for the caller to take down (this game has its own talk now).
    std::vector<uint64_t> localShown(uint64_t key,uint64_t now);
    void localRemoved(uint64_t key,uint64_t now);
    bool removeOf(const groupevents::Event&,uint64_t& key,uint64_t now);
    // The relayed lines up for ShownMostMs or more: forgotten, returned for the caller to take down.
    std::vector<uint64_t> expired(uint64_t now);
    // Leaving the world, which a menu does too: a line this game was playing itself counts as over (its remove may never come). The relayed
    // lines stay known: the HUD can still have them, and only their remove or ShownMostMs takes them down (forgotten here, a line stood on
    // the screen for good, live st55).
    void leave(uint64_t now);
    size_t shown() const {return shown_.size();}
private:
    std::map<uint64_t,uint64_t> recent_,shown_;uint64_t ownAt_=0;   // key -> 0 while this game plays it, else when it went (its own or a friend's copy); key -> when a friend's copy came up
};
// ---- The game (Windows; elsewhere install fails and the rest is empty)
constexpr uint64_t LocVtableRva=0x3c1e730,UiVtableRva=0x3f15208,PlayerMgrRva=game::PlayerManager::Slot,PlayerFindRva=game::PlayerManager::NumberLookup;
// A localized text object: its length (u16) and text pointer, the mode byte; the player's UI object; a fabricated object's refcount.
constexpr uint64_t LocLength=0x28,LocText=0x20,LocMode=0x2a,PlayerUi=0xd0,LocRefcount=0x18;
// The 16-byte line key a relayed line is shown and removed with: the 52-bit hash, little endian, then zeros.
void keyBytes(uint64_t hash,uint8_t out[16]);
// A request or remove the game made (any thread): the line key, text, speaker, words.
struct Seen {bool show=true;uint8_t key[16]{};std::string text,speaker;uint32_t p5=0,p6=0;uint8_t mode=0;};
std::string verify(const discovery::Sampler&);        // "" when the request, remove, text resource and owner path are as pinned
std::string install(discovery::Sampler&);             // the two vtable slots of the owner; "" installed (idempotent)
bool installed();
std::vector<Seen> takeSeen();                         // the ring, drained on the game thread
uint64_t seenCount();
// The owner of the subtitle request ([player 0 + 0xD0]); 0 when not there yet.
uint64_t findUi(const discovery::Sampler&);
// Game thread: show the line through the game's own request with a fake text resource (a pool of 32, the game never frees them), or remove it.
// The calls are not captured again. False: no owner, no pool slot, or not installed.
bool apply(const discovery::Sampler&,const Line&);
bool applyRemove(const discovery::Sampler&,uint64_t key);
}
