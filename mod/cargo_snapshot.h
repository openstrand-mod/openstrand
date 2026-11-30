#pragma once
// Read-only research snapshot, on the same stamped command path as `list`. No game calls or writes.
#include "cargo.h"
#include <functional>
#include <string>
namespace mod::cargosnapshot {
struct Ask {std::optional<double> area;};   // absent: every record; otherwise metres in game axes
std::optional<Ask> parse(const std::string& line,const std::string& stamp);
struct Context {
    std::optional<std::array<double,3>> porter;
    std::map<unsigned,unsigned> porters;   // record index -> porter index, from the existing carried-record reader
    std::function<bool(const cargo::Record&)> made;
};
// Each callback is one complete log line. Summary counts apply to the selected readable records; unknown ids
// and skipped unreadable records are explicit. Duplicate counts include the no-id sentinel, without assigning meaning.
void scan(const discovery::Sampler&,uint64_t manager,uint64_t vtable,const Ask&,const Context&,
          const std::function<void(const std::string&)>& log);
}
