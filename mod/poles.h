#pragma once
// A camp's scan poles while the enemies of the world leave this game's porter alone (a job's `calm`, docs/reference/features/jobs.md "Enemies of the
// world"). A pole whose wave finds the porter or his cargo raises its camp: 0x2b63680 (camp sensor, place, what was found, ...) puts it on phase 3 and
// marks the place, and the MULEs come to look (research/lpredirect-global-subsystems.md). Its three callers are the wave's own (0x2b62aa0, 0x2b5a870), so
// with quiet() set the call does nothing: the wave is seen and heard as ever and nobody comes. One inline detour on the entry, put in with the first
// job that has the rule. The Xbox app's build has no counterpart of it mapped (buildmap_xbox.h): there the poles still tell.
#include "codepatch.h"
#include "codepins.h"
#include "discovery.h"
#include <cstdint>
#include <string>
#include <vector>
namespace mod::poles {
constexpr uint64_t Alarm=0x2b63680;
const codepins::Table& pins();
// The whole instructions at the entry that the detour takes: none of them relative to the instruction pointer.
extern const std::vector<uint8_t> Entry;
bool installOn(codepatch::Group&,codepatch::Memory&,codepatch::Arena&,mod::ImageBase base,uint64_t hook,uint64_t& entry,std::string& why);
// Windows, game thread. Throws with the reason.
void install(discovery::Sampler&);
void uninstall();
bool installed();
void quiet(bool);            // any thread: from now on no pole tells a camp
struct Counts {uint64_t calls=0,held=0;};
Counts counts();
}
