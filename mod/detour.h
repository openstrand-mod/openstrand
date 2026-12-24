#pragma once
#include "image.h"
// An inline detour on the start of a game function: the first `len` bytes (whole instructions, none relative to the
// instruction pointer, checked against `expect`) are copied into an executable piece followed by a jump back, and the
// function's start is overwritten with a jump to the hook. Everything goes through codepatch (one Group: all or none,
// put back together), so the pins, the write and the restore are the mod's usual ones. The piece is never freed.
//
// Pure apart from the memory it is given: the tests run it on a byte map. Used by samdamage.cpp and shotsync.cpp.
#include "codepatch.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
namespace mod::detour {
// Another compile of the game (image.h, docs/design/xbox.md) may start the function with other instructions: a build
// that names its own first bytes is checked and stolen with those (the same rules: whole instructions, none relative). at: where
// that build has the function, for one its map does not reach (0: the map says it).
struct BuildExpect {const char* build;std::vector<uint8_t> expect;mod::image::BuildOnly at{nullptr,0};};
struct Spec {
    const char* name;uint64_t rva;codepatch::Jump form;
    std::vector<uint8_t> expect;   // the function's first bytes: whole instructions, at least the form's size
    std::vector<BuildExpect> builds={};   // a mapped build's own first bytes, by the map's name
    mod::image::BuildOnly own{nullptr,0};   // forBuild's: that build's own place
};
// The Spec as the running build has it: its own first bytes when it names them, else the pinned build's.
Spec forBuild(const Spec&,const mod::image::Map*);
// The piece: the stolen bytes, then `jmp [rip+0]` to site+len. Empty when expect is shorter than the form (or the form is relative).
std::vector<uint8_t> trampoline(const Spec&,uint64_t site);
// Checks the bytes at base+rva, puts the trampoline in the arena, then applies the jump to `hook` as one patch of `group`.
// `ready` is told the trampoline's address, what the hook calls for the game's own behaviour, BEFORE the jump is written: the game's other threads
// may be in the hook the moment it is there. False and why on any refusal (nothing is left changed, and `ready` is told 0).
using Ready=std::function<void(uint64_t entry)>;
bool install(codepatch::Group& group,codepatch::Memory& memory,codepatch::Arena& arena,mod::ImageBase base,const Spec&,uint64_t hook,const Ready& ready,std::string& why);
// The usual two: the hook reads it where it is given here. Never a copy made after install has returned: the hook would run without one until then.
bool install(codepatch::Group& group,codepatch::Memory& memory,codepatch::Arena& arena,mod::ImageBase base,const Spec&,uint64_t hook,uint64_t& entry,std::string& why);
template<class R,class... A> bool install(codepatch::Group& group,codepatch::Memory& memory,codepatch::Arena& arena,mod::ImageBase base,const Spec& spec,uint64_t hook,R(*&original)(A...),std::string& why){
    return install(group,memory,arena,base,spec,hook,Ready([&original](uint64_t e){__atomic_store_n(&original,reinterpret_cast<R(*)(A...)>(e),__ATOMIC_SEQ_CST);}),why);}
}
