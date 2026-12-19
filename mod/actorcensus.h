#pragma once
// Actor census (lab command `actorcensus`, the reloadable feature module): a read-only list of the delivery bots
// (DSDeliveryBotGameActor), the floating carriers (DSCartGameActor), the world's cargo pieces (the baggage manager's records) and
// the enemies (MULE, MULE camp, gazer, jellyfish and catcher actors), each with a key that does not depend on actor ids, so the
// logs of N games compare (tools/dskit/kit/actorcompare.py prints the match rates between every pair of games).
// Actor ids are NOT a key: a world numbers its actors in the order it spawns them, which differs between two loads of the same
// save. A bot, a cart or an enemy is keyed by its locator's GUID (the level object that placed it: equal in every game) when it
// has one, else by its class and its place on a 1 m grid; a cargo piece by its NameCode and either its holder's slot while a
// porter holds it, or its place on a 1 m grid. Each game logs a count and one CRC over its sorted keys per kind.
// Design and addresses from Stranded Together (TrollTaylor/stranded-together@937adbe: native/mod/actor_census.cpp,
// actor_census_rules.hpp), re-made for the reloadable module on this repository's layouts; build 13300582.
//
//   actorcensus [kinds=N] [radius=M] [tag=T] [nolines]
//       kinds   bits 1 bots, 2 carts, 4 cargo, 8 enemies (default 15, all)
//       radius  item lines only within M metres of the porter (summaries always cover every item; default all)
//       tag     a label of up to 16 letters, digits, `_` and `-` on every line (default `x`)
//       nolines the summaries only
// Lines (every one starts `ACTORCENSUS `): per item `item tag=T kind=bot n=000 key=K cls=C id=0x.. state=S at=x,y,z d=D`
// (cargo: `... kind=cargo n=0000 key=K code=C idx=I held=H holder=K0/K1 at=x,y,z d=D [order=1]`); per kind `summary tag=T
// kind=bot n=2 guid=2 held=0 nopos=0 dup=0 crc=0x1234ABCD`; `skipped tag=T kind=K why=..` for a kind that could not be read;
// then `done tag=T kinds=N items=M listed=L walked=W`. Nothing is written to the game and no game function is called.
#include "bt_layout.h"
#include "codepins.h"
#include "discovery.h"
#include "gamelayout.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace mod::actorcensus {
enum class Kind:uint8_t{Bot,Cart,Cargo,Enemy};
constexpr int KindCount=4;
constexpr unsigned AllKinds=15;
constexpr unsigned kindBit(Kind k){return 1u<<unsigned(k);}
const char* kindName(Kind);
// The game's classes: the actors' vtables (exact; no class derives from them), the cargo manager's records.
constexpr uint64_t BotVtable=0x3dc2790,CartVtable=0x3d5f5f8,ActorTransformGetter=0x1a87230;
// The two classes' vtable[0] getters and the RTTI records they return (the class check in actorcensus.cpp).
// The two class getters as pins (the same shape in both builds).
const codepins::Table& getterPins();
constexpr uint64_t BotGetter=0x2b6abe0,BotRtti=0x4c1acc0,CartGetter=0x264f320,CartRtti=0x4bab890;
// The baggage array's code (the pinned function whose rip-relative load names the baggage manager global).
constexpr uint64_t BaggageArrayCode=0x2cd1380;
constexpr uint64_t RegistryUnitCount=game::GameActorManager::UnitCount,RegistryUnits=game::GameActorManager::Units;
constexpr uint64_t ActorInUse=0x20,ActorState=0x24,ActorPlace=0x28,ActorRotation=0x40,ActorLocator=0x18,ActorId=0x8,LocatorGuid=0x8;
constexpr uint64_t BagMax=7832,ListNameCode=0x34;
constexpr uint32_t MaxUnits=512,MaxActorsPerUnit=8192;
constexpr unsigned MaxLines=20000;

struct Item {
    Kind kind=Kind::Bot;
    std::string cls;                 // bots, carts, enemies: the class or family name (part of a place key)
    bool hasGuid=false;std::array<uint8_t,16> guid{};
    uint32_t code=0;                 // cargo: the list item's NameCode
    bool held=false;uint8_t holderSlot=0,holderKind=0,heldRaw=0;
    bool hasPos=false;double pos[3]={};
    uint32_t id=0;int32_t state=-1;uint32_t index=0;bool order=false;
    double dist=-1;
};
bool posOk(const double (&p)[3]);
// The comparison key; never contains a space.
std::string key(const Item&);
struct Summary {
    Kind kind=Kind::Bot;size_t n=0,withGuid=0,held=0,noPos=0,duplicates=0;uint32_t crc=0;std::vector<std::string> keys;   // sorted
};
// CRC-32 (zlib's: python's zlib.crc32 gives the same number) of the sorted keys, each followed by a 0 byte; 0 when empty.
uint32_t crc32Update(uint32_t crc,const void* data,size_t n);
uint32_t keysCrc(const std::vector<std::string>& sorted);
Summary summarize(const std::vector<Item>&,Kind);
std::string summaryLine(const std::string& tag,const Summary&);

struct Command { unsigned kinds=AllKinds;double radius=0;std::string tag="x";bool lines=true; };
// `actorcensus [kinds=N] [radius=M] [tag=T] [nolines]`.
std::optional<Command> parse(const std::string& line);

// The module's world: the gate and the porter's place (for distances).
struct World { bool lab=false,thread=false,settled=false,porterKnown=false;double at[3]={}; };
std::string refusal(const World&);

enum class Group{Actors,Cargo};
const codepins::Table& pinTable(Group);
// "" when the group's code and globals have this build's bytes, else why not (nothing is read before this is "").
std::string pins(const discovery::Sampler&,Group);

struct Census {
    std::vector<Item> items;
    bool actorsRead=false,cargoRead=false;std::string whyActors,whyCargo;
    unsigned walked=0,inUse=0,noLocator=0;
};
// Reads what `kinds` asks for. Items carry their distance from `at` when it is known.
Census read(const discovery::Sampler&,unsigned kinds,const World&);
// The lines of a census for `cmd` (item lines within the radius, a summary per kind read, the skips, the end line).
std::vector<std::string> text(const Census&,const Command&);
}
