#pragma once
// Order numbers, categories and names, read from the game's static order table without a game (orders.cpp has the same
// mission-system walk; docs/design/group-story-state.md and game_offsets.md "Orders" record the fields). The number is
// the order resource's DisplayNo (+0x40), the category its +0x46 byte and the state/result the record's +0x2c/+0x2a.
// The name is a LocalizedTextResource on the same resource, but its member offset (NAME_OFF) is not established: the
// reader scans the resource's first ScanBytes for pointer members whose target's vtable is LocalizedTextVtable and calls
// the first candidate that yields a text the name (all candidates are returned by candidates() for the lab's one run).
// Every read is bounded and fails closed: a failed read, a null/non-canonical pointer, a length over TextMax or a text
// that is neither UTF-8 nor UTF-16 leaves no name (and says why in Order::why).
#include "discovery.h"
#include "gamelayout.h"
#include "orders.h"
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace mod::ordernames {
constexpr uint64_t LocalizedTextVtable=0x3c1e730; // LocalizedTextResource's vtable (image+0x3c1e730)
constexpr uint64_t LocalizedTextAt=0x20,LocalizedTextLength=0x28;   // its characters, and how many bytes
constexpr uint64_t ScanBytes=0x200;               // the resource's first bytes searched for the name member
constexpr size_t TextMax=1024;                    // a longer text is not a name (the report's bound)
// The member offset of the localized name once a live run establishes it (0: scan and take the first candidate).
constexpr uint64_t NameOffset=0;
constexpr size_t OrderRecord=0xa0,OrderMax=8192;  // the static order table's record stride and a sane count cap
// The resource's category byte (+0x46); the report's values.
struct Category {enum : uint8_t {Main=0,Sub=1,StandardDelivery=2,StandardCollection=3,Race=8,FiringRange=9,Unknown=0xFF};};
const char* categoryName(int category);           // "main", "sub", "standard_delivery", ... "unknown"
// One pointer member of the resource that points at a LocalizedTextResource. offset is on the resource (NAME_OFF when
// chosen); target is the LocalizedTextResource, textPointer/text the string it gives (+0x20/+0x28).
struct Candidate {
    uint64_t offset=0,target=0,textPointer=0;uint16_t length=0;
    bool valid=false,utf16=false;std::string text,why;   // valid: a bounded text was decoded; why: why not
};
struct Order {
    uint64_t mission=0;uint32_t number=0;uint8_t category=Category::Unknown;uint16_t state=0;uint8_t result=0;
    bool found=false;        // the order had a record in the static table
    uint64_t address=0;      // where its resource is
    bool resource=false;     // its resource (record+0x00) was readable
    bool named=false;        // a LocalizedTextResource candidate gave the name
    std::string name;uint64_t nameOffset=0;bool nameUtf16=false;
    std::string why;         // why there is no name, for the log; empty when named
};
// What one LocalizedTextResource says, in the player's language; nothing when it is none or cannot be read.
std::optional<std::string> textOf(const discovery::Sampler&,mod::ImageBase base,uint64_t resource);
// The cache is per (mission id, generation). The generation is the mission system pointer read at base+0x7c0aff8: a load
// or a restart changes it, and cached numbers, categories and names are dropped. Only those stable fields are cached
// (the report says they are stable per resource); state and result are read every call.
class Reader {
public:
    // The orders in `wanted` (every record when it is empty). Empty when the mission system or its table is unreadable.
    std::vector<Order> read(const discovery::Sampler&,mod::ImageBase base,const std::vector<uint64_t>& wanted={});
    std::vector<Order> read(const discovery::Sampler&,mod::ImageBase base,const orders::Table&,const std::vector<uint64_t>& wanted={});   // a table already read (orders::Snapshot)
    // Every LocalizedTextResource candidate on one mission's resource, for the lab verb; why is set when the record or
    // the resource could not be read. Not cached: it is the discovery run.
    std::vector<Candidate> candidates(const discovery::Sampler&,mod::ImageBase base,uint64_t mission,std::string* why=nullptr);
    void reset(){cache_.clear();generation_=0;primed_=false;}
private:
    struct Cached {uint32_t number=0;uint8_t category=Category::Unknown;std::string name;uint64_t nameOffset=0;bool named=false,utf16=false;};
    uint64_t generation_=0;bool primed_=false;std::map<uint64_t,Cached> cache_;
};
// The cache generation: the mission system pointer, or 0 when it is unreadable.
uint64_t generation(const discovery::Sampler&,mod::ImageBase base);
}
