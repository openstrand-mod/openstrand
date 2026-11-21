#pragma once
// Server-authoritative colours. Unknown ids remain uncoloured; never derive a second palette from a nickname.
#include "../world/colours.h"
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>
namespace mod::colours {
using world::colours::Palette;
inline uint32_t rgb(int index){return world::colours::valid(index)?Palette[size_t(index)].rgb:0;}
struct Span {size_t start=0,length=0;uint32_t rgb=0;};
struct Text {std::u16string text;uint32_t rgb=0;size_t nameUnits=0;Text(std::u16string t={},uint32_t c=0,size_t n=0):text(std::move(t)),rgb(c),nameUnits(n){} };
using Roster=std::map<uint64_t,unsigned>;
std::optional<Roster> parse(const std::string&);   // atomic replacement; malformed/duplicate/oversized answers refused
inline uint32_t lookup(const Roster& roster,uint64_t id){
#ifndef MUTANT_COLOURS_LOOKUP
    auto it=roster.find(id);return it==roster.end()?0:rgb(int(it->second));
#else
    (void)id;return roster.empty()?0:rgb(int(roster.begin()->second));
#endif
}
struct Result {int status=0;std::string body;};
class Link {
public:
    using Get=std::function<Result()>;
    explicit Link(Get);~Link();
    uint32_t get(uint64_t id) const;
private:
    void run();Get fetch_;mutable std::mutex lock_;std::condition_variable wake_;bool stop_=false;Roster roster_;std::thread thread_;
};
}
