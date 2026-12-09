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
class Book {
public:
    // Heard from another player: the line to show now, or nothing (a repeat, an echo, a line this game plays itself).
    bool hear(const groupevents::Event&,Line& out);
    // This game's own request: remembered, so the relayed copy of the same line is not shown twice.
    void localShown(uint64_t key){local_[key]=true;}
    void localRemoved(uint64_t key){local_.erase(key);shown_.erase(key);}
    bool removeOf(const groupevents::Event&,uint64_t& key);
    size_t shown() const {return shown_.size();}
private:
    std::map<uint64_t,bool> local_,shown_;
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
