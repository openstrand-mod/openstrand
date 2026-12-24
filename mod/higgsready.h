#pragma once
// Higgs loaded and nowhere to be seen, while the game sets up a world. After a load the game waits until every unit of actors says it is ready
// (setupwatch.h). All of them say so at once but Higgs's: it wants a body for its one actor. In the game's own fight he has one; the mod loads him
// ahead for jobs and the Strandbox, and until he is placed he has none, so a player who travelled to another area during a job stood in a picture
// without Sam for good (live jc2 to jc4). For the unit the mod listed itself, and only for that, the answer is yes, as for all the others.
#include "bt_layout.h"
#include "discovery.h"
#include <cstdint>
#include <string>
namespace mod::higgsready {
constexpr uint64_t HiggsUnitVtable=0x3e2b878,CatcherUnitVtable=game::DSCatcherGameActorUnit::Vtable,ReadySlot=8*14,UnitResource=0x80;
// The resource of the unit the mod listed (humanload.h State::resource), 0 for none.
void own(uint64_t resource);
bool ours(uint64_t resource);
// "" when the slot is what it is taken for: Higgs's holds a function of the game, the catchers' the one that always says yes.
std::string verify(const discovery::Sampler&);
void install(discovery::Sampler&);   // Windows, once; throws with the reason. It goes back with every other patch (codepatch restoreAll).
bool installed();
}
