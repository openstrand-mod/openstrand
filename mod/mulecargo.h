#pragma once
// MULE cargo identity, read only, build 13300582. Reuses enemies::Mule's locator UUID, never the local carrier id.
#include "cargo.h"
#include "enemies.h"
#include <functional>
#include <string>
namespace mod::mulecargo {
struct Mule {
    enemies::Mule actor;
    uint32_t carrier=0x1fffff,name=0;
    uint64_t carrierPtr=0;   // *(actor+0xe58): the MULE's carrier component; a carried record's *(*(rec+0x90)+0x28) is the same pointer
};
std::string uuid(const std::array<uint8_t,16>&);
std::vector<Mule> read(const discovery::Sampler&,const std::vector<enemies::Mule>&);
// True when a record on a MULE carrier (location 2, carrier 8) is this MULE's: by carrier pointer, else id, else name, else the one standing MULE within 3 m.
bool carriedBy(const cargo::Record&,const Mule&,const std::vector<Mule>& all);
// Category 16 has no originating actor fields. Associate only a single downed MULE within 3 m; ambiguous drops stay local.
// All other origins require the carrier id, or a unique saved originating name (+fc) for a dropped category 4/5 record.
class Tracker {
public:
    void annotate(std::vector<cargo::Record>&,const std::vector<Mule>&,
                  const std::function<bool(const enemies::Mule&)>& authority);
private:
    std::map<uint64_t,std::string> seen_;
};
}
