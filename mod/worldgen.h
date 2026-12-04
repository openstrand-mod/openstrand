#pragma once
// The lost-cargo generator of each cargo record (docs/design/world-cargo.md, "Generated lost cargo"). The game makes the lost cargo
// lying in the world from generators: one slot per generator in the generator manager (*(image+0x7c0e468): count +50, slots at
// the pointer +58, stride 0x20: +0 history list, +8 the random seed, +c the generator's UniqueId, +12 live node count), each
// history node (0x40 bytes) holding the handle (+20) of the cargo record it made. Neither the record nor its handle is the same
// in two games; the generator is, and so is its seed while the two games have drawn alike. The case ledger names such an item
// by both (caseledger.h, `g<uid>.<seed>`). Read only; game-free against a sampler.
#include "cargo.h"
#include "discovery.h"
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace mod::worldgen {
constexpr uint64_t GeneratorManagerRva=0x7c0e468;
constexpr unsigned MaxSlots=20000,MaxNodes=32;
struct Origin { uint32_t uid=0, seed=0; uint16_t flags=0; };
// Every record handle a generator's history holds, with the generator's UniqueId, its seed now and its slot flags. Empty when the
// manager cannot be read (the log line says why through `why`). At most MaxNodes nodes are followed per slot.
std::map<uint64_t,Origin> read(const discovery::Sampler&,std::string* why=nullptr);
// Writes generator and round on every record that a generator made (an order's cargo is never one: mission set).
// Returns how many records were marked.
size_t annotate(std::vector<cargo::Record>&,const std::map<uint64_t,Origin>&);

// What a live check reads (docs/design/world-cargo.md G2, G3): the history of the records generators made, as log lines (`WCARGO ...`).
// Fed every case tick with the records (already annotated) and the generators' origins; it says when a record is first seen linked to
// a generator, when it moves (picked up, put down), when the generator lets go of it while it still exists, when it is freed, and
// when the generator makes a new one (with its seed: the same round again, or the next). At most MaxLines lines per run.
class Watch {
public:
    static constexpr size_t MaxLines=400;
    std::vector<std::string> update(const std::vector<cargo::Record>&,const std::map<uint64_t,Origin>&,bool full);
    size_t tracked() const {return seen_.size();}
private:
    struct Seen { uint32_t uid=0, seed=0, index=0; uint8_t loc=0; bool linked=true; };
    struct Last { uint64_t handle=0; uint32_t seed=0; };
    std::map<uint64_t,Seen> seen_; std::map<uint32_t,Last> last_; size_t lines_=0;
};
}
