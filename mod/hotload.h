#pragma once
// Feature-module hot reload, the resident core (docs/design/hot-reload.md). Pure: no Windows, no game, no files.
//
// The resident mod (mod.dll, never unloaded) owns three things a reloadable feature module only borrows:
//  - PatchTable: every byte patch the module puts into the game goes through it, with the bytes it replaced. Before the
//    module is unloaded the table puts the game's bytes back, newest first, and refuses to unload while a patch still in
//    place reaches into the module's image (a jump, call or pointer into code that is about to disappear).
//  - HandOver: the game objects and timers a module owns are parked here as plain data (kind, schema, key, four words,
//    a short text) when it detaches; the next module claims the entries of the kinds and schemas it understands.
//    Nothing that points into a module's code or heap may be parked (no function pointers, no C++ objects).
//  - Machine: the order of a reload, run on the game thread at a safe point (between two module calls, never inside
//    one): stage the new copy while the old one still runs, quiesce, detach, restore patches, check references, unload
//    (verified), attach the new copy. A failure before the old module is detached leaves it running; a failure after
//    leaves no module (Empty) and the resident mod running, except when a patch could not be put back: then the old
//    image stays loaded and inert (Failed) and only a restart clears it.
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace mod::hotload {
// Game memory as the patch table sees it. write() of code must make the bytes executable again and flush the
// instruction cache (the Windows implementation does); read() is a guarded copy.
struct Memory {
    virtual ~Memory()=default;
    virtual bool read(uint64_t address,void* out,size_t n)=0;
    virtual bool write(uint64_t address,const void* in,size_t n)=0;
};
enum class Owner : uint8_t { Resident, Module };
struct Patch {
    uint32_t id=0;Owner owner=Owner::Module;std::string name;uint64_t address=0;
    std::vector<uint8_t> original,patched;
};
class PatchTable {
public:
    static constexpr size_t MaxBytes=64,MaxPatches=256;
    // Puts `bytes` at `address` and keeps what was there. Refused (0, why) when the size is 0 or above MaxBytes, the
    // range overlaps a patch already in the table, the game's bytes cannot be read, differ from `expect` (when given,
    // same size), or do not read back as written. Returns the patch's id (> 0).
    uint32_t install(Memory&,Owner,const std::string& name,uint64_t address,const std::vector<uint8_t>& bytes,
                     const std::vector<uint8_t>* expect,std::string& why);
    // Puts the original bytes back. Refused when the bytes in the game are no longer the patch's (someone else wrote
    // there since): those are left alone and the patch stays in the table.
    bool remove(Memory&,uint32_t id,std::string& why);
    // Drops a patch from the table without writing (its original bytes are back already). false: no such patch.
    bool forget(uint32_t id);
    struct Restore {size_t restored=0;std::vector<std::string> conflicts;};
    // Every patch of `owner`, newest first (a later patch may sit on an earlier one's neighbourhood).
    Restore restoreOwner(Memory&,Owner);
    // Patches still in the table whose bytes reach into [base, base+size): an 8-byte value inside it (an absolute
    // jump's target, a pointer), or an E8/E9 rel32 call/jump whose target is inside it. One line per patch.
    std::vector<std::string> referencesInto(uint64_t base,uint64_t size) const;
    size_t count(Owner) const;
    const std::vector<Patch>& all() const {return patches_;}
private:
    std::vector<Patch> patches_;uint32_t next_=1;
};
// One parked object or timer. kind: 1..31 of [a-z0-9_]; text: at most 255 printable ASCII characters; data: bytes of
// any value (ABI 2: a whole feature's state in its own wire form, e.g. the spawn registry), at most MaxData.
struct Entry {
    std::string kind;uint32_t schema=0;uint64_t key=0;std::array<uint64_t,4> words{};std::string text;std::string data;
};
class HandOver {
public:
    static constexpr size_t MaxEntries=1024,MaxKind=31,MaxText=255,MaxData=size_t(16)<<20,MaxTotal=size_t(64)<<20;
    // false (why) for a bad kind or text, data above MaxData or the table's data above MaxTotal, a second entry with the
    // same kind and key, or a full table.
    bool park(const Entry&,std::string& why);
    // Takes out and returns the entries of `kind` with exactly `schema`. Entries of another schema stay (a module that
    // changed what the words mean bumps its schema; the old entries are then left for a module that knows them).
    std::vector<Entry> claim(const std::string& kind,uint32_t schema);
    const std::vector<Entry>& left() const {return entries_;}
    size_t size() const {return entries_.size();}
    size_t bytes() const;   // data held
    bool has(const std::string& kind) const;
    void clear() {entries_.clear();}
private:
    std::vector<Entry> entries_;
};
bool kindOk(const std::string&);
bool textOk(const std::string&);

// What the machine asks of the host (hotload_host.h implements it over a real loader).
struct Backend {
    virtual ~Backend()=default;
    // Copies and loads the candidate and checks its exports and ABI, while the current module keeps running.
    virtual bool stage(const std::string& source,std::string& why)=0;
    virtual void discard()=0;                          // unloads a staged candidate that will not be attached
    virtual bool quiesce()=0;                          // the current module is at a safe point
    virtual bool detach()=0;                           // the current module released or parked everything
    virtual void image(uint64_t& base,uint64_t& size) const=0;   // the current module's image
    virtual bool unload()=0;                           // true only when the current image left the process
    // The candidate attaches and becomes current. On false it stays the candidate (discard() unloads it); a module
    // that refuses to attach must have released or parked whatever it took.
    virtual bool attach(std::string& why)=0;
};
enum class Phase { Empty, Running, Failed };
enum class Outcome {
    Loaded,          // first module (from Empty)
    Reloaded,        // old one out, new one in
    Unloaded,        // `featunload`: no module now
    Refused,         // inside a module call, or Failed (restart required), or nothing to unload
    StageFailed,     // the candidate did not load or check; the old module runs on
    Busy,            // the old module is not at a safe point; it runs on
    DetachRefused,   // the old module would not detach; it runs on
    RestoreConflict, // a patch could not be put back: the old image stays loaded, inert (Failed)
    StillReferenced, // a patch left in place reaches into the old image (Failed)
    UnloadPinned,    // the old image did not leave the process: no module now (Empty)
    AttachFailed,    // the new module did not attach: its patches put back, unloaded, no module now (Empty)
};
const char* name(Outcome);
const char* name(Phase);
class Machine {
public:
    Phase phase() const {return phase_;}
    uint64_t generation() const {return generation_;}   // modules attached so far in this process
    // Module calls in progress (the host wraps every call into a module): a reload asked from inside one is refused.
    void enter() {++depth_;}
    void leave() {if(depth_)--depth_;}
    unsigned depth() const {return depth_;}
    Outcome reload(Backend&,PatchTable&,Memory&,const std::string& source,std::string& why);
    Outcome unload(Backend&,PatchTable&,Memory&,std::string& why);
private:
    // Quiesce, detach, put the module's patches back, check references, unload. Returns true when the old module is
    // gone (phase Empty), else the outcome to report (phase set).
    bool takeOut(Backend&,PatchTable&,Memory&,Outcome& failed,std::string& why);
    Phase phase_=Phase::Empty;uint64_t generation_=0;unsigned depth_=0;
};
}
