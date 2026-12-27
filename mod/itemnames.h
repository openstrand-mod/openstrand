#pragma once
// What the game calls an item and what it weighs, from its own list of every item (game_offsets.md "Every item of the game"), in the player's language. Reads
// only; the list is there from the start and does not change, so a name read once is kept.
#include "discovery.h"
#include "gamelayout.h"
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
namespace mod::itemnames {
struct Item { std::string name;float amount=0,weight=0; };            // name: as the game writes it, "{0}" where the amount goes; amount: of a full one
constexpr uint32_t SlotsMost=1u<<16;constexpr uint64_t AgainMs=5000;   // AgainMs: the list could not be read: so long until the next try
std::string filled(const std::string& name,double amount);           // the amount in its place; without one the brackets go too
class Reader {
public:
    const Item* find(const discovery::Sampler&,mod::ImageBase base,uint32_t hash,uint64_t now);   // nullptr: no such item, or not readable now
    std::string name(const discovery::Sampler&,mod::ImageBase base,uint32_t hash,double amount,uint64_t now);   // "" not known
    size_t known() const {return at_.size();}
private:
    void list(const discovery::Sampler&,mod::ImageBase base);
    std::unordered_map<uint32_t,uint64_t> at_;std::map<uint32_t,Item> read_;uint64_t triedAt_=0;bool tried_=false;
};
}
