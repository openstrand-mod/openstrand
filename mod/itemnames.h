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
struct Item { std::string name;float amount=0,weight=0; };            // name: as the game writes it, "{0}" where the amount goes, "" for one it does not name; amount: of a full one; weight: kg
constexpr uint64_t BaggageVtable=0x3eb7b48;                         // DSMissionBaggageResource: its item +0x20, the id its cases have +0x48
constexpr uint32_t SlotsMost=1u<<16;constexpr uint64_t AgainMs=5000;   // AgainMs: the list could not be read: so long until the next try
double heavy(const Item&,double amount);                               // in kg: a crate that is not full weighs what is in it; amount 0: not known, as a full one
std::string filled(const std::string& name,double amount);           // the amount in its place; without one the brackets go too
class Reader {
public:
    const Item* find(const discovery::Sampler&,mod::ImageBase base,uint32_t hash,uint64_t now);   // nullptr: no such item, or not readable now
    std::string name(const discovery::Sampler&,mod::ImageBase base,uint32_t hash,double amount,uint64_t now);   // "" not known
    // The cargo of an order has ids of its own, which are in no other list: from the order's resource (ordernames.h Order::address). True once it was read.
    bool order(const discovery::Sampler&,mod::ImageBase base,uint64_t resource);
    size_t known() const {return at_.size();}
private:
    void list(const discovery::Sampler&,mod::ImageBase base);
    std::unordered_map<uint32_t,uint64_t> at_,ordered_;std::map<uint32_t,Item> read_;uint64_t triedAt_=0;bool tried_=false;
};
}
