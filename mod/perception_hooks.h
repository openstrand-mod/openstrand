#pragma once
// The resident's side of perception.h: what a perc write installs in the game must outlive any feature module, so the
// filter function, the thunks' memory and the native call live in mod.dll. Windows lab builds only: off Windows and in
// a release build available() is false, every write refuses and nothing here is compiled in.
#include "perception.h"
#include <string>
namespace mod::perception::hooks {
bool available(std::string& why);
Filters& filters();
Mutes& mutes();
uint64_t filterFunction();   // the mod's notice filter (0 when not available)
// Guarded copies of game memory (ReadProcessMemory/WriteProcessMemory on this process: usable from any game thread,
// the filter's worker threads included).
bool peek(uint64_t at,void* out,size_t n);
bool poke(uint64_t at,const void* in,size_t n);
uint8_t* allocate(size_t n,bool executable);   // never freed
// AIManager_sExportedCreateVisualStimulus(resource, entity) at image+0x25633f0 after its pinned first bytes are checked;
// on the game thread. false: refused (why) or the game made no node.
bool createStimulus(uint64_t base,uint64_t resource,uint64_t entity,std::string& why);
// Mod shutdown: every filter and vtable put back (where still ours); true when anything was live.
bool shutdown();
}
