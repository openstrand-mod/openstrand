#pragma once
// How other players' Sams look (config key `others_looks`, with `others_gear`; game_offsets.md, "Looks of other players:
// suit colour, exos variation, cap and glasses"). Each game reads its own porter's look (six outfit bytes in the
// inventory, the exos variation index of the porter suit) and sends it with its gear set; a receiver dresses the body it
// made for that player the way the game dresses the porter:
//   - the suit colour 0..14: the shader variable 0x2967E719 on every part, set with the uniform menu's own preview call
//     0x284cda0(entity, colour); 15 (silver) and 16 (gold) leave the variable alone, as the game does for the porter,
//   - the exos variation 0..43 (silver and gold suits, glove and exoskeleton tints): one of the porter suit's own
//     ArtPartsVariations, taken from THIS porter's body variant (the data are the same in every game) and added to the
//     body with ApplyArtPartsVariation 0x22bc100,
//   - the cap colour and the glasses (lens, frame): the game's own setters 0x284aa30 and 0x284abf0 on the copies of the
//     head items (gear.h), found by the accessory tag the game reads.
// The design and the addresses are from Stranded Together (TrollTaylor/stranded-together@937adbe, native/mod/
// partner_outfit.cpp, docs/real-partner-body.md section 9); the addresses were checked in the RE atlas and the executable.
//
// Wire: one event of the gear state's type (7) in front of the gear set, "looks": item = suit | cap<<8 | exos<<16 |
// flags<<24, ref = 2^32 | lensA | lensB<<8 | frameA<<16 | frameB<<24 (8 bytes of payload). The gear receiver ignores it.
// Flags: bit 0 the porter suit, bits 1-3 the skeleton type (0..4), bit 4 the hood up, bits 5-6 its type (0..2); bit 7 and
// values out of range are refused.
// Everything here is game-free except nativeApi (Windows).
#include "gamelayout.h"
#include "discovery.h"
#include "../core/core.h"
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace mod::looks {
// Game layout (build 13300582). The porter: inventory +54c8 (vtable 3d81a88, owner +48), streaming control +54f8 (vtable
// 3d815d8, owner +48, body variant index +74), the exos index at +44b0 (the mesh controller +a60 holds it at +3a50).
constexpr uint64_t PorterVtable=game::DSPlayerEntity::Vtable,PorterInventory=0x54c8,PorterStreaming=0x54f8,PorterExos=0xa60+0x3a50;
// Text of a head item's resource: the length word before the characters, the resource +0x20 and the component's +0x30; the
// colour constants' limit byte and hash (checked before any write); the art-parts pointer on the entity.
constexpr uint64_t TextLength=0xc,ResourceText=0x20,ComponentResource=0x30,SuitLimitRva=0x3d60906,SuitHashRva=0x4be7ba4,EntityArt=0x180;
constexpr uint64_t InventoryVtable=game::DSPlayerInventoryComponent::Vtable,StreamingVtable=0x3d815d8,ComponentOwner=0x48,StreamingVariant=0x74;
// Inventory +4bdc..+4be1: glasses A lens, glasses B lens, glasses A frame, glasses B frame, cap colour, suit colour
// (restored from the game state at 0x27e70c0; read by 0x284ceb0 and 0x27e7850).
constexpr uint64_t InventoryOutfit=0x4bdc;
constexpr unsigned PorterSuitVariant=0,ExosCount=44;
constexpr uint8_t SuitColours=15,SuitSilver=15,SuitGold=16,None=0xff,SkeletonTypes=5,HoodTypes=3;
constexpr uint8_t WireType=7;                 // gear::GearWireType (the gear state's event type; static_assert in looks.cpp)
constexpr uint64_t WireMark=1ull<<32;
// Game calls (RVAs). RemoveComponentCall is the entity's remove (entity, component); the Steam build's one-line wrapper
// 0x235b910 (component, passing its owner +48) is inlined in the Xbox build.
constexpr uint64_t SuitColourCall=0x284cda0,CapColourCall=0x284aa30,GlassesCall=0x284abf0,ApplyVariationCall=0x22bc100,
    RemoveComponentCall=0x235b930,VariationOfCall=0x27a2eb0;
struct Looks {
    uint8_t suit=None,cap=None,lens[2]{None,None},frame[2]{None,None},exos=None;
    bool porterSuit=false;   // the sender wears the porter suit: its exos index means something (the list is the porter suit's)
    // The worn skeleton type (charlooks::Exo, 0 none .. 4) and the rain hood (up, its type 0..2): for the exo carrier on a
    // character body (charlooks.h, stage 8). A Sam body ignores them (its own parts are the game's).
    uint8_t skeleton=0;bool hood=false;uint8_t hoodType=0;
    bool operator==(const Looks& o) const {return suit==o.suit&&cap==o.cap&&lens[0]==o.lens[0]&&lens[1]==o.lens[1]&&frame[0]==o.frame[0]&&frame[1]==o.frame[1]&&exos==o.exos&&porterSuit==o.porterSuit
        &&skeleton==o.skeleton&&hood==o.hood&&hoodType==o.hoodType;}
    bool operator!=(const Looks& o) const {return !(*this==o);}
};
// The exos index a receiver may use: only the porter suit's own list, 0..43; None otherwise.
uint8_t usableExos(const Looks&);
// The porter's inventory component when the porter and it check out (vtables, owner links); 0 otherwise.
uint64_t inventoryOf(const discovery::Sampler&,uint64_t porter);
// This porter's looks from the game's memory (nothing: the porter, its inventory or its streaming control do not check out).
std::optional<Looks> read(const discovery::Sampler&,uint64_t porter);
// ---- The wire ----
ds::CargoEvent encode(const Looks&);
bool isLooks(const ds::CargoEvent&);                       // the marked event (it never is a piece of gear: gear refs stay below 2^32)
std::optional<Looks> decode(const ds::CargoEvent&);        // nothing: not a looks event, or a value outside its range
// A change of looks is sent only after it has held for Stable ms (a sender reads exos 0xff for about 150 ms at the start,
// and the porter's colour flickers while the uniform menu previews one).
class Sender {
public:
    static constexpr uint64_t Stable=2000;
    // True when the looks should go out now (they changed and held, or this is the first time, or `resend`).
    bool due(const std::optional<Looks>& read,uint64_t now,bool resend);
    const std::optional<Looks>& sent() const {return sent_;}
private:
    std::optional<Looks> candidate_,sent_;uint64_t since_=0;
};
// ---- Dressing one body ----
// The game's side, one function each (all on the game thread).
struct Api {
    std::function<bool(uint64_t body)> valid;                                  // still the body we mean (checked before every call)
    std::function<bool(uint64_t body,uint8_t colour)> colour;                  // 0x284cda0, colour < 15
    std::function<uint64_t(uint64_t body,uint8_t index)> addExos;              // the variation's resource when added; 0: refused
    std::function<bool(uint64_t body,uint64_t resource)> removeExos;           // false: the component is already gone
    std::function<bool(uint64_t entity,uint8_t colour)> cap;                   // 0x284aa30 on a cap copy
    std::function<bool(uint64_t entity,unsigned side,uint8_t lens,uint8_t frame)> glasses;   // 0x284abf0 on a glasses copy
};
// The copies of the head items on a body, by role (0: not found).
struct Heads {uint64_t cap=0,glasses[2]{0,0};};
struct DressCounters {unsigned colours=0,adds=0,removes=0,refused=0,caps=0,glasses=0;};
class Dress {
public:
    static constexpr uint64_t StepMs=250,SettleMs=500,RetryMs=2000;
    // One look at one body (a step every StepMs; the first call for a body forgets what was done to the one before). At
    // most one change of the body's variation, then the colour, then the head items, one thing a step. `log` hears each action.
    // `heads` finds the copies of the head items; it is called only when the step gets as far as them.
    void step(uint64_t body,const Looks& want,const std::function<Heads()>& heads,Api&,uint64_t now,const std::function<void(const std::string&)>& log);
    uint64_t body() const {return body_;}
    uint8_t colour() const {return colour_;}
    uint8_t exos() const {return exos_;}
    const DressCounters& counters() const {return n_;}
private:
    uint64_t body_=0,resource_=0,next_=0,pendingAt_=0,retryAt_=0;
    uint8_t colour_=None,exos_=None,pending_=0xfe,failed_=0xfe,cap_=0xfe;uint32_t glasses_[2]{0xfffffffe,0xfffffffe};uint64_t capFor_=0,glassesFor_[2]{0,0};
    DressCounters n_;
};
// Several bodies, by player key. A key not listed any more is forgotten (its body's copies go with the body).
class Dressers {
public:
    struct Wearer {uint64_t key=0,body=0;std::optional<Looks> looks;std::function<Heads()> heads;};
    void tick(const std::vector<Wearer>&,Api&,uint64_t now,const std::function<void(const std::string&)>& log);
    const Dress* of(uint64_t key) const {auto it=dresses_.find(key);return it==dresses_.end()?nullptr:&it->second;}
    size_t size() const {return dresses_.size();}
private:
    std::map<uint64_t,Dress> dresses_;
};
// The head items among the children of a body (depth one): a child whose component's resource names an accessory the game
// colours by tag (the cap, glasses A, glasses B). game_offsets.md: tags 0x6322d3ac, 0x619bd36c, 0x72cb2098.
constexpr uint32_t CapTag=0x6322d3ac,GlassesTag[2]={0x619bd36c,0x72cb2098};
struct Tags {uint32_t cap=CapTag,glasses[2]={GlassesTag[0],GlassesTag[1]};};
// The game's hash of a resource name (0x190d040): the CRC32C of the string's bytes (the crc32 instruction, start 0), 31 bits,
// cached in the string's header at text-0xc (0xffffffff until the first time it is asked for). A copy's accessory has not
// asked yet, so the hash is worked out from the string (length at text-8) when the cache is empty. 0: unreadable.
uint32_t nameHash(const discovery::Sampler&,uint64_t text);
uint32_t crc32c(const uint8_t* bytes,size_t size,uint32_t start);   // the raw instruction chain, no inversion
Heads headsOf(const discovery::Sampler&,uint64_t body,const Tags& tags=Tags{});
// Windows only: the pinned calls (refused when the bytes differ). `porter` returns this game's porter entity now (0: none),
// whose body variant the exos list is taken from. A body is one of the Sam doubles (their class), or one `ours` vouches for
// (the character bodies and exo carriers of charlooks.h, our own spawned entities still alive); either way with its own art parts.
Api nativeApi(discovery::Sampler&,std::function<uint64_t()> porter,std::function<bool(uint64_t)> ours={});
}
