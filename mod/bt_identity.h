#pragma once
// [inf] Pure BT identity and this game's inventory; see research/bt-multi-sam.md, ranked plan 1.
// Authored keys hash ALL locator bytes into bits 0..39, with bit 49 set. Epoch bits 40..47 stay free.
// A mod-spawned BT uses its existing trap member key (bit 51), never a fabricated locator.
#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <vector>
namespace mod::bt_identity {
using UUID=std::array<uint8_t,16>;
constexpr uint64_t KeyBit=uint64_t(1)<<49,TrapBit=uint64_t(1)<<51,HashMask=(uint64_t(1)<<40)-1;
enum class Kind : uint8_t { Gazer=1,Hunter,Lion,Squid,Whale };
bool valid(Kind);
bool validKey(uint64_t);   // bare BT or trap key; reserved and epoch bits must be clear
uint64_t memberKey(const UUID&);   // null UUID: 0 (not an identity)
struct Record {
    UUID locator{},area{};Kind kind=Kind::Gazer;uint32_t generation=0;
    uint64_t trapKey=0,actor=0;   // actor: local opaque identity, never a cross-game key
    bool dead=false;            // explicitly observed death; missing is NEVER death
    uint64_t key() const {return trapKey?trapKey:memberKey(locator);}
};
bool compatible(const Record&,const Record&);   // full identity/area/kind/generation; local actor and death differ freely
enum class Presence : uint8_t { Absent,Present,Dead,Collision };
class Manifest {
public:
    // Complete inventory, serial u32 revision. Duplicate/older revisions are ignored; malformed inventories leave
    // the last one intact. Reordered pools have identical results. Collisions exclude EVERY actor under that key.
    bool update(uint32_t revision,const std::vector<Record>&);
    // Reconcile a peer's inventory before binding or accepting states: exclude same-key incompatible identities
    // (including a collision the peer already excluded). Absence in the peer changes nothing. Exclusions last until
    // a newer complete local inventory; reconcile again with every peer before exposing its bindings.
    void excludeConflicts(const Manifest& peer);
    Presence presence(uint64_t key) const;
    const Record* find(uint64_t key) const;
    const std::map<uint64_t,Record>& entries() const {return records_;}
    const std::set<uint64_t>& collisions() const {return collisions_;}
    void clear(){records_.clear();collisions_.clear();primed_=false;}
private:
    bool primed_=false;uint32_t revision_=0;
    std::map<uint64_t,Record> records_;std::set<uint64_t> collisions_;
};
}
