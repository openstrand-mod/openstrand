#pragma once
// The catcher notify feed: the game says when a catcher (a boss BT: Quad, Whale, Titan, Octopus, Ghost, a story catcher)
// spawns, is defeated, is annihilated or goes away, and this module hands those edges to the mod (jobs, the boss
// authority). Capture only: it reads the game's catcher notify and its fight records and writes nothing to the game.
//
// The source is DSCatcherManager::Notify, FUN_142A1C0E0(manager, id, hash, 0): the catcher code reports every fight event
// through it, `id` the fight record's actor id (record +0x20) and `hash` the event (game_offsets.md, "The catcher notify
// feed"). The function looks the record up by id and returns at once when there is none, then posts the event to the
// mission system (MsgMissionCatcherNotify; DEFEAT also MsgMissionNpcDefeat and a "Catcher Dead" notification). Seen live
// by the partner's mod: SPAWN 0x63DB9ED5 and GONE 0x2FC57393. DEFEAT 0x4C8F5A9D and ANNIHILATE 0x033DB880 are read from the
// code but were never seen live. Other hashes in the function (0x1FAC9C2C, 0x57AE6703, 0x60ABEA4D) are not edges here.
//
// Three parts:
//   - Ring and the hook: the entry is detoured (its first 12 bytes are stolen into a trampoline: they are position
//     independent, so the detour is a 12-byte jump and the function's own code runs on unchanged). The detour runs on
//     whichever game thread calls the notify, so all it does is push {id, hash} into a lock-free ring and call on.
//   - Feed (pure): the game thread drains the ring and reads the fight records each tick; Feed turns both into edges
//     (Spawn, Defeat, Annihilate, Gone) with the rules below and calls its listeners.
//   - The records are also a source of their own: a catcher already fighting when the hook went in is seen as a Spawn from
//     the records, and a record that ends without a notify gives a Gone. With the hook off (a pin differs) the records
//     alone give Spawn and Gone.
//
// Rules (Feed::step): a Spawn notify makes a pending track; it becomes a Spawn edge once the record is seen active (the
// game ignores a notify for an id without a record, so the feed does too), or at once when the records cannot be read.
// A pending track that no record confirms in PendingPasses reads is dropped without an edge. A second Spawn for a live
// track is a duplicate. Defeat and Annihilate are edges on a live track and mark it; Gone ends it (and says what marked
// it); a Gone with no live track is a `late` edge (the spawn was missed: the feed started during the fight) unless the
// key ended a moment ago, which is a duplicate. A record that ends gives the same Gone.
//
// From Stranded Together (TrollTaylor/stranded-together@937adbe): native/mod/bt_catcher.cpp, bt_catcher_rules.hpp (the
// notify hook, the hashes, the byte checks and the ring); the rules above are this repository's own.
#include "bt_layout.h"
#include "codepins.h"
#include "discovery.h"
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>
namespace mod::catchfeed {
constexpr uint32_t SpawnHash=0x63db9ed5,GoneHash=0x2fc57393,DefeatHash=0x4c8f5a9d,AnnihilateHash=0x033db880;
constexpr uint64_t NotifyRva=game::CatcherNative::Notify;
constexpr size_t Stolen=12;   // the entry's bytes the detour replaces (whole instructions: push, push, push, push, lea)
enum class Kind : uint8_t { Spawn=1, Defeat=2, Annihilate=3, Gone=4 };
std::optional<Kind> kindOf(uint32_t hash);   // nullopt: a hash that is not an edge
const char* name(Kind);
enum class Source : uint8_t { Notify, Records };

// One call of the notify, as the detour saw it.
struct Event { uint32_t id=0,hash=0; };

// A bounded multi-producer queue for the detour (any game thread pushes) and one consumer (the game thread pops): Vyukov's
// bounded MPMC queue, no locks and no allocation. A full ring drops the push and counts it.
template<size_t N> class Ring {
    static_assert(N>=2&&(N&(N-1))==0,"the sequence arithmetic wraps at 2^32: N must be a power of two");
    struct Cell { std::atomic<unsigned> seq;Event e; };
    Cell cells_[N];std::atomic<unsigned> enq_{0};unsigned deq_=0;std::atomic<unsigned> lost_{0};
public:
    Ring(){for(size_t i=0;i<N;++i)cells_[i].seq.store(unsigned(i),std::memory_order_relaxed);}
    bool push(const Event& e) noexcept {
        unsigned pos=enq_.load(std::memory_order_relaxed);
        for(;;){
            Cell& c=cells_[pos%N];
            const int dif=int(c.seq.load(std::memory_order_acquire)-pos);
            if(dif==0){
                if(enq_.compare_exchange_weak(pos,pos+1,std::memory_order_relaxed)){c.e=e;c.seq.store(pos+1,std::memory_order_release);return true;}
            }else if(dif<0){
#ifndef MUTANT_CATCHFEED_RING_LOSS_UNCOUNTED
                lost_.fetch_add(1,std::memory_order_relaxed);
#endif
                return false;
            }else pos=enq_.load(std::memory_order_relaxed);
        }
    }
    bool pop(Event& out) noexcept {   // one consumer
        Cell& c=cells_[deq_%N];
        if(int(c.seq.load(std::memory_order_acquire)-(deq_+1))!=0)return false;
        out=c.e;c.seq.store(deq_+unsigned(N),std::memory_order_release);++deq_;return true;
    }
    unsigned lost() const {return lost_.load(std::memory_order_relaxed);}
};

// One fight record (DSCatcherManager records, stride 0x110): the id the notify names, the catcher's type byte, whether the
// fight is running (+0xF0 is 0), and its territory's UUID (the same in every game; bts.h catcherKey folds it with the type).
struct Rec { uint32_t id=0;uint8_t type=0;bool active=false;std::array<uint8_t,16> territory{}; };
Rec parseRecord(const uint8_t* record);   // the first game::CatcherRecord::Stride bytes at record; territory left zero
// The fight records now; nullopt when the manager or its list cannot be read. Reads the territory UUIDs too.
std::optional<std::vector<Rec>> readRecords(const discovery::Sampler&,mod::ImageBase base);

// An edge. late: an end seen for a catcher the feed never saw spawn. defeated, annihilated: what the track saw before this
// edge (a Gone after a Defeat says defeated).
struct Edge {
    Kind kind=Kind::Spawn;Source source=Source::Notify;uint32_t id=0;uint8_t type=0;bool late=false,defeated=false,annihilated=false;
    uint32_t hash=0;uint64_t atMs=0;std::array<uint8_t,16> territory{};
};
struct Counters {
    uint64_t notifies=0,spawns=0,defeats=0,annihilates=0,gones=0,others=0,duplicates=0,ignored=0,late=0,overflow=0,recordSpawns=0,recordGones=0;
    uint32_t lastOther=0;
};
class Feed {
public:
    static constexpr size_t MaxTracks=32,Recent=16;
    static constexpr unsigned PendingPasses=20;   // record reads a Spawn notify waits for its record (5 s at the 250 ms read)
    using Listener=std::function<void(const Edge&)>;
    // The notifies drained since the last step, then the records read now (nullptr: not readable). Edges are appended to
    // take() and given to the listeners in order.
    void step(const std::vector<Event>&,const std::vector<Rec>*,uint64_t nowMs);
    void listen(Listener l){listeners_.push_back(std::move(l));}
    std::vector<Edge> take(){return std::exchange(edges_,{});}
    size_t live() const;                  // tracks whose Spawn was given and that have not ended
    bool tracking(uint32_t id) const;     // live or pending
    const Counters& counters() const {return c_;}
    void reset(){tracks_.clear();ended_.clear();edges_.clear();}   // a load: every id is another world's
private:
    struct Track { uint32_t id=0;uint8_t type=0;bool emitted=false,defeated=false,annihilated=false;unsigned passes=0;std::array<uint8_t,16> territory{}; };
    Track* find(uint32_t id);
    void emit(Kind,Source,const Track&,uint32_t hash,uint64_t now,bool late=false);
    void rememberEnded(uint32_t id);
    bool recentlyEnded(uint32_t id) const;
    std::vector<Track> tracks_;std::vector<uint32_t> ended_;std::vector<Edge> edges_;std::vector<Listener> listeners_;Counters c_;
};

// Per-actor-id catcher outcome for consumers that track exact local fight ids (jobs' arena/catcher traps).
// Plain Gone without Defeat or Annihilate stays Unknown so callers preserve record/life fallbacks; Annihilated
// always takes precedence over Defeated; a Spawn for a reused id clears any prior outcome; gone entries expire
// after GoneKeepMs; reset() clears all entries on a world change.
enum class Outcome : uint8_t { Unknown=0, Defeated=1, Annihilated=2 };
class OutcomeTracker {
public:
    static constexpr size_t MaxEntries=64;
    static constexpr uint64_t GoneKeepMs=15000;
    void onEdge(const Edge&);
    Outcome outcome(uint32_t id,uint64_t nowMs) const;
    void prune(uint64_t nowMs);
    void reset(){entries_.clear();}
    size_t size() const {return entries_.size();}
private:
    struct Entry { uint32_t id21=0;Outcome outcome=Outcome::Unknown;bool gone=false;uint64_t atMs=0; };
    Entry* find(uint32_t id21);
    const Entry* find(uint32_t id21) const;
    Entry& upsert(uint32_t id21,uint64_t nowMs);
    std::vector<Entry> entries_;
};

// ---- The hook (Windows; elsewhere install throws). Every byte is checked before anything is written.
codepins::Table pins();                       // the entry, the record search and the four hash sites
std::string verify(const discovery::Sampler&);// "" when they read as the pinned build
void install(discovery::Sampler&);            // throws (the reason) when it cannot; game thread
void uninstall();                             // the entry's bytes back; the trampoline stays mapped (a thread may be in it)
bool installed();
void arm(bool on);                            // while off, the detour passes straight through (nothing is queued)
std::vector<Event> drain();                   // the queued notifies, oldest first (game thread)
uint64_t calls();                             // notifies seen while armed
unsigned lost();                              // notifies dropped because the ring was full
}
