#pragma once
#include "image.h"
// The animation network's messages and forced states of an enemy's authority copy, for its puppets (enemyanim.h).
// Equal animation records are not enough: the owner's AI also sends its Morpheme network messages (requests) and forces
// states, and a puppet whose network never got them sits in another state (live 2026-11-30: a soldier's weapon handler,
// chosen from the network's active tags, was CombatShoot on the owner and another on the puppet, its gun hand ~30 degrees
// off). Every such call goes through three slots of MorphemeAnimationManager's vtable (image+0x3d09910): +0x78 force
// state (0x23999c0, state id), +0xd0 message (0x2399cb0, message id, queued), +0xd8 message to a node (0x2399cf0,
// message id, node, queued); their network functions have no other callers. The mod wraps the three slots: a call on a
// watched manager (an authority copy's) is recorded, then the original runs. The owner says the recorded events with its
// sample; a puppet replays them on its own manager through the originals.
//
// Pure: Event and its block encoding. Windows only: install, watch, take, replay.
#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <vector>
namespace mod::animmsg {
enum class Kind : uint8_t { State=1, Message=2, NodeMessage=3 };
struct Event { Kind kind=Kind::Message; uint32_t id=0; uint16_t node=0xffff; uint8_t queued=0;
    bool operator==(const Event& o) const {return kind==o.kind&&id==o.id&&node==o.node&&queued==o.queued;} };
constexpr size_t EventBytes=8,EventsMax=12;   // 12 events: 96 bytes, one enemyanim block
// Block bytes: per event u8 kind | u32 id | u16 node | u8 queued. At most EventsMax (the oldest dropped first).
std::vector<uint8_t> encode(const std::vector<Event>&);
// nullopt-free: an empty vector for anything malformed (a length not a multiple of 8, more than EventsMax, a kind
// outside 1..3, queued not 0/1).
std::vector<Event> decode(const std::vector<uint8_t>&);
// Windows: wrap the three vtable slots once (false and why when the build differs); idempotent.
bool install(mod::ImageBase imageBase,std::string& why);
bool installed();
// Puts the three slots back (game thread; the caller then waits for wrapguard::drained). False and why when a slot holds another function.
bool uninstall(mod::ImageBase imageBase,std::string& why);
// The managers whose calls are recorded (the authority copies'); others pass through untouched.
void watch(const std::set<uint64_t>& managers);
// The events recorded for a manager since the last take (at most EventsMax, the newest kept).
std::vector<Event> take(uint64_t manager);
// Replays events on a manager through the original functions (game thread). Returns how many were made.
unsigned replay(uint64_t manager,const std::vector<Event>&);
uint64_t recorded();   // events recorded so far (all managers)
}
