#pragma once
// The baggage can-move gate (docs/reference/features/enemies.md "The baggage gate"). Every move of cargo into a slot, whether the cargo
// menu's, a MULE's grab or the baggage manager's own queued request, asks the game's core check 0x2cd2390 (list, destination slot, extra)
// first; it answers 1 (allowed) or 0 with a reason in the global at image+0x7bf4950 (3 is its own "cannot move"). A move into a MULE's pack
// (carrier type 8) or a MULE post (9) in a game that only holds that MULE for another game (a puppet: its authority runs it) would put a
// real piece into a body that is not the one deciding, and the piece is lost when that game reloads. So a move into a MULE this game follows
// for another game (a puppet here) is refused with the game's own reason, and a move into a MULE post is refused while this game follows
// MULEs and runs none itself. A MULE this game runs takes and delivers as usual, also while it follows others in the same camp (live
// 2026-12-16 ae8ma: with the first rule, "refuse while any puppet is held", a split camp refused the takes of the MULEs each game ran).
// Which MULE a move goes into: the destination (the check's second argument) holds the carrier component at +0x28 (the check reads its
// carrier id at +0x38, decompiled 0x2cd2390), the same pointer a MULE holds at actor+0xe58 (live wc6: a record's slot carrier equals
// its MULE's).
// Who may take cargo another player holds is the case ledger's veto (caseledger.cpp leaseOther: the pick-up record's veto bit), not this.
//
// The pure rule is refuse(); the game side is one inline detour on the check, installed only when the config key `group_baggage_gate_apply`
// asks for it (a native write), through the mod's codepatch group (all or none, put back with the rest).
//
// Design and the check's address from Stranded Together (native/mod/mule_theft.cpp, mule_theft_rules.hpp SuppressMove@937adbe), rewritten
// without a host: the decision follows "this game holds MULEs for others", not "I am the guest".
#include "codepatch.h"
#include "codepins.h"
#include "discovery.h"
#include <cstdint>
#include <string>
#include <vector>
namespace mod::baggagegate {
constexpr uint64_t Check=0x2cd2390,Reason=0x7bf4950,ReasonStore=0x2cd23e7;
// Set while the game itself puts pieces where they were (its cargo menu's restore 0x2ca61c0, a rebuild of slots): they are out of every slot then, so a
// refusal would leave one with no place, and the menu reads that place (Stranded Together v1.0.16's crash at ds.exe+0x3124365). Never refused.
constexpr uint64_t Forced=0x7bf4955;
namespace carrier { constexpr uint8_t Sam=1,Mule=8,MulePost=9; }
constexpr uint32_t Refused=3;
constexpr uint64_t DstCarrierPtr=0x28,ActorCarrierPtr=0xe58;
constexpr size_t PuppetsMax=64;
// A move's destination carrier is a MULE's pack or a MULE post.
bool intoMule(uint8_t dstCarrier);
// The rule. `on`: the feature's key. intoPuppet: the destination is the pack of a MULE this game follows for another game.
// postsHeld: this game follows MULEs and runs none itself. A move into a MULE is refused only into a puppet; into a MULE post only
// while postsHeld; anything else never.
bool refuse(bool on,uint8_t dstCarrier,bool intoPuppet,bool postsHeld,bool forced=false);
// The puppets' carrier components (at most PuppetsMax, zeros dropped): is `carrierPtr` one of them.
bool isPuppet(const uint64_t* puppets,size_t n,uint64_t carrierPtr);
// The pins of the check's entry (its first 30 bytes) and the reason store (the mov to the reason global).
const codepins::Table& pins();
// The reason store's rip operand per build (codepins::buildName): its displacement at +relOff of a len-byte instruction.
struct StoreShape {unsigned relOff,len;};
StoreShape reasonStore(const std::string& build);
// The entry's first 12 bytes: whole instructions, none relative to the instruction pointer; the detour steals them.
extern const std::vector<uint8_t> Entry;
// Puts the detour in through `group` (all or none): checks the bytes, makes the trampoline (the stolen bytes and a jump back) in `arena`,
// writes the jump to `hook` over the entry. `entry`: the trampoline, what the hook calls for the game's own check. False and why on any refusal.
bool installOn(codepatch::Group& group,codepatch::Memory& memory,codepatch::Arena& arena,mod::ImageBase base,uint64_t hook,uint64_t& entry,std::string& why);
// Windows, game thread: pins checked, detour in. The puppets are read by the hook on whatever thread asks: set them every look (a check
// that runs while they change may see the last look's set for one check). Throws with the reason.
void install(discovery::Sampler&);
void uninstall();
bool installed();
// The carrier components of the MULEs this game follows for another game (actor+0xe58 of each puppet; at most PuppetsMax kept) and
// whether this game runs none itself.
void setPuppets(const std::vector<uint64_t>& carriers,bool postsHeld);
bool postsHeld();   // the last look's: this game follows MULEs and runs none (the post rule applies)
struct Counts {uint64_t checks=0,refused=0,unread=0,ownMule=0;};   // ownMule: moves into a MULE this game runs while it follows others
Counts counts();
}
