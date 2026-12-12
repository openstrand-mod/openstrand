#pragma once
// Code and slot patches in the game, one way (docs/design/hot-reload.md for the table underneath). Every byte the mod
// writes over the game's code or a read-only table (a jump, a call's target, a vtable slot) goes through here:
//  - one Memory backend (codepatch.cpp: the only file that changes page protection, allocates executable pages or
//    flushes the instruction cache; tools/codepatch_audit.py keeps it so);
//  - one table (hotload::PatchTable): the bytes each patch replaced, no two patches on the same bytes, a read-back after
//    every write, a restore that leaves alone bytes someone else wrote since;
//  - Group: the patches of one install, applied all or none (a refusal part-way puts back the ones already in place,
//    newest first) and put back together;
//  - one jump encoder for the forms the sites use, and one arena of executable pieces near the game's image for the
//    thunks they jump to (never freed: a thread may still be inside a thunk after its patch went back);
//  - restoreAll() at shutdown: whatever is still in the table goes back, newest first.
// Pure apart from codepatch.cpp's backend; tests give their own Memory and PatchTable.
#include "hotload.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
namespace mod::codepatch {
// How a write of n bytes at `at` is stored. Atomic8: inside one aligned 8-byte word, one 8-byte compare-exchange that
// keeps the word's other bytes (no thread can see half a patch). Single: a 2-, 4- or 8-byte store inside one cache line
// (one store, as the HUD and replay hooks did). Copy: anything else.
enum class Store : uint8_t { Atomic8, Single, Copy };
Store storeFor(uint64_t at,size_t n);
// Stores n bytes at `at` the way storeFor says (the caller made the bytes writable).
void store(uint64_t at,const void* in,size_t n,bool executable=false);
namespace detail {
// The copy callback lets tests observe the entry while the tail is being written.
template<class Copy> void copyExecutable(uint64_t at,const void* in,size_t n,Copy copy){
    auto* out=reinterpret_cast<uint8_t*>(at);
    // A two-byte store crossing a cache line cannot be atomic: retain the plain copy in that case.
    if(n<2||(at&63)==63){copy(out,in,n);return;}
    uint16_t first;std::memcpy(&first,in,2);
#ifndef MUTANT_CODEPATCH_COPY_UNGUARDED
    __atomic_store_n(reinterpret_cast<uint16_t*>(out),uint16_t(0xfeeb),__ATOMIC_SEQ_CST); // EB FE: wait here
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
#endif
    copy(out+2,static_cast<const uint8_t*>(in)+2,n-2);
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    __atomic_store_n(reinterpret_cast<uint16_t*>(out),first,__ATOMIC_SEQ_CST);
}
}
// Executable copies park new entrants at EB FE until the tail is ready, including during restore. A thread already
// past the first instruction can still execute bytes being changed; this does not suspend or quiesce such threads.

// The game's memory as patches see it. write() of code makes the range writable (an executable page stays
// executable, a read-only table page becomes read-write), stores (store() above), puts the old protection back and
// flushes the instruction cache; a protection that would not go back is counted (protectionsLeft()), the bytes are
// written all the same.
struct Memory : hotload::Memory {
    // Fresh zeroed pages of at least `bytes`: executable or not, and when around != 0 within reach of a rel32 from `around`
    // (above it, under 2 GiB away). null: none could be had.
    virtual uint8_t* pages(uint64_t around,size_t bytes,bool executable)=0;
    virtual void release(void* pages)=0;               // data pages only (executable pieces are never given back)
    virtual void flush(const void* code,size_t n)=0;   // code written into an executable piece is visible to the CPU
    virtual size_t protectionsLeft() const {return 0;}
};
Memory& process();                 // the process's own memory (Windows); elsewhere plain memory, no executable pages
hotload::PatchTable& table();      // the mod's one table
std::mutex& tableLock();           // held by every table operation here
// Puts the original bytes into a copy of [at, at+n) where the copy holds the patches of the mod's table as they were written
// (bytes someone else wrote over a patch stay as they are). For the build checks (codepins::read).
void unpatch(uint64_t at,uint8_t* bytes,size_t n);

// Data pages of the mod's own (read-write, zeroed), and their release: what features that need page-sized buffers use.
uint8_t* dataPages(size_t bytes);
void releasePages(void* pages);

// ---- Jump encoder: every form a site writes, in one place. `from` is the address the bytes go to.
enum class Jump : uint8_t {
    Rax12,   // 48 b8 imm64 ff e0     mov rax,to; jmp rax   (rax clobbered)
    R11_13,  // 49 bb imm64 41 ff e3  mov r11,to; jmp r11   (r11 clobbered)
    Ind14,   // ff 25 00000000 imm64  jmp [rip+0]           (no register)
    Rel5,    // e9 rel32              jmp to                (within 2 GiB)
    Call5,   // e8 rel32              call to               (within 2 GiB)
};
size_t size(Jump);
// The bytes of `form` at `from` going to `to`, padded with `fill` up to `length` when length > size(form). Empty when a
// rel32 form cannot reach `to` or length is shorter than the form.
std::vector<uint8_t> jump(Jump form,uint64_t from,uint64_t to,size_t length=0,uint8_t fill=0x90);
// The 4 displacement bytes of a rel32 whose next instruction starts at `next`. nullopt: out of reach.
std::optional<int32_t> rel32(uint64_t next,uint64_t to);
std::vector<uint8_t> bytesOf(uint64_t value);   // 8 little-endian bytes (a slot's value)
std::vector<uint8_t> bytesOf(int32_t value);    // 4 little-endian bytes (a displacement)

// ---- Thunk arena: executable pieces near `around` (the game's image end for process()'s arena). Pieces are 16-aligned
// and kept for the process; a feature takes its piece once and rewrites it on each install.
class Arena {
public:
    static constexpr size_t Chunk=65536,Align=16;
    Arena(Memory& m,uint64_t around):memory_(m),near_(around){}
    uint8_t* take(size_t bytes);                               // zeroed, writable, executable; null: none
    uint8_t* put(const void* code,size_t bytes);               // take() + copy + flush
    uint8_t* put(const std::vector<uint8_t>& code){return put(code.data(),code.size());}
    size_t chunks() const {std::lock_guard<std::mutex> l(lock_);return chunks_;}
    size_t used() const {std::lock_guard<std::mutex> l(lock_);return used_;}
private:
    Memory& memory_;uint64_t near_;mutable std::mutex lock_;
    uint8_t* chunk_=nullptr;size_t left_=0,chunks_=0,used_=0;
};
Arena& arena();   // process()'s pieces near the game's image

// ---- Patches applied together.
struct Item {
    std::string what;uint64_t at=0;std::vector<uint8_t> bytes,expect;   // expect empty: any bytes there
    bool atomic=false;   // must be one atomic store (Store::Atomic8): refused when the bytes are not inside one aligned word
};
// A code patch: `bytes` at `at`, refused unless the game's bytes there are `expect` (when given).
Item code(std::string what,uint64_t at,std::vector<uint8_t> bytes,std::vector<uint8_t> expect={});
// A pointer slot (vtable entry, function pointer): 8 aligned bytes, one atomic store; refused unless it holds `expect`.
Item slot(std::string what,uint64_t at,uint64_t value,std::optional<uint64_t> expect={});

class Group {
public:
    explicit Group(std::string name):name_(std::move(name)),memory_(nullptr),table_(nullptr){}
    Group(std::string name,Memory& m,hotload::PatchTable& t):name_(std::move(name)),memory_(&m),table_(&t){}
    // All `items` in order, or none: a refusal part-way puts back the ones this call put in, newest first, and says
    // "<group> <item>: <reason>". Patches the group already has stay (a later call adds to them). A protection left
    // unrestored is noted in `why` without failing.
    bool apply(const std::vector<Item>& items,std::string& why);
    // Every patch of the group back, newest first. A patch already back (its original bytes in place) counts as back; one
    // someone else wrote over since is left in place, stays in the table and is reported (false).
    bool restore(std::string& why);
    bool restore(){std::string why;return restore(why);}
    // At least one patch of the group is in the table (restoreAll() empties it).
    bool live() const;
    size_t size() const {return ids_.size();}
    const std::string& name() const {return name_;}
private:
    Memory& memory() const {return memory_?*memory_:process();}
    hotload::PatchTable& patches() const {return table_?*table_:table();}
    std::string name_;Memory* memory_;hotload::PatchTable* table_;std::vector<uint32_t> ids_;
};
// Every patch still in the table back, newest first (shutdown). One line per patch that could not go back.
hotload::PatchTable::Restore restoreAll();
hotload::PatchTable::Restore restoreAll(Memory&,hotload::PatchTable&);
}
