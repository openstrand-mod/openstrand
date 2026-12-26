#pragma once
// What the MULEs of the world come to know of a player whom they leave alone (a job's `calm`, docs/reference/features/jobs.md "Enemies of the
// world"). Their eyes are one way only (perceive_hook.h): the game also hands a MULE the porter's place by a message, through his camp's order,
// as the place he was seen last, as a noise, and once more from the MULE's own alarm. All of it ends in one function, the insert of a
// notice into the AI's store: 0x2ea0370 (store + 0x568, notice), called by the sensor results (0x2e8daf0), by the visual path (0x2e96720) and by
// AddNotice's create (0x2e8f050); its callers take 0 as "nothing was added". So with a store in hold(), a notice of the kinds below is not put in.
// Everything else a MULE knows (the timefall, BTs, his friends, cargo that lies about, a blow) stays the game's.
#include "codepatch.h"
#include "codepins.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>
namespace mod::muletold {
constexpr uint64_t Insert=0x2ea0370,ListsAt=0x568,KindAt=0x18;   // the lists in the store; the kind (i32) in the notice
// EDSKnowledgeType: PlayerVisual; PlayerNoise, CautionNoise; RaderBaggage; CPOrder, PlayerIsNonresistance, AngerToPlayer, one the type has no
// name for (0x59: the porter's place too), Aimed, InCombat, PlayerUnfavorable; the noise repeats, PlayerGotDown, AimedVisual,
// AlertNoise, LastIndis, RaderBaggageRepete, Aiming, UpperBodyIsAimed.
constexpr std::array<uint8_t,20> HeldKinds={0x01,0x33,0x36,0x53,0x54,0x56,0x57,0x59,0x5c,0x5d,0x5e,0x8f,0x90,0x91,0x92,0x93,0x95,0x96,0x99,0x9a};
// A MULE's own note of where he lost the porter (PlayerLastKnown, and 0x5a which has no name): his planner makes it himself, looks there and goes
// home. Held back, he makes it again in every frame and stands in his fighting stance for good. Only emptied with the rest, once.
constexpr std::array<uint8_t,2> OwnKinds={0x55,0x5a};
bool heldKind(uint8_t kind);
const codepins::Table& pins();
// The whole instructions at the entry that the detour takes: none of them relative to the instruction pointer. The Xbox app's build has its own.
extern const std::vector<uint8_t> Entry,EntryXbox;
const std::vector<uint8_t>& entryOf(const mod::ImageBase&);
bool installOn(codepatch::Group&,codepatch::Memory&,codepatch::Arena&,mod::ImageBase base,uint64_t hook,uint64_t& entry,std::string& why);
// Windows, game thread. Throws with the reason.
void install(discovery::Sampler&);
void uninstall();
bool installed();
void hold(const std::unordered_set<uint64_t>& stores);   // the notice stores of the MULEs that leave this porter alone, from now on; none: as the game does it
bool held(uint64_t lists,uint8_t kind);                  // any thread: not to be put into the lists of a store
struct Counts {uint64_t calls=0,held=0;std::array<uint64_t,256> kinds{};};
Counts counts();
}
