#pragma once
// The game's construction table, read-only (a ladder, a climbing rope, a post, a bridge...): the construction manager
// (global image+7bf4960) keeps one 0x710-byte record per structure in a table that grows downwards from
// manager+0x5699c8 (live 2026-11-07): +0 a pointer into the image (the record class) with the same pointer +0x10 stored
// at +0x10, +18 id (u32), +1c type (EDSConstructionPointType), +1d category, +1e state (0 not built, 1 built out of
// range, 2 in range, 3 being taken down, 4 being made), +28 the world transform (3 f64 position, 9 f32 rotation rows).
// Ids: 10000..99999 are structures this porter built, 100000 and up "Net" structures (other players'), lower ids the
// game's own (game_offsets.md, "Structures").
#include "discovery.h"
#include "gamelayout.h"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>
namespace mod::structures {
struct Transform { std::array<double,3> position{}; std::array<float,9> rotation{}; };   // game axes, rows
// A structure's per-kind request data, the 16 bytes at request +0x578 (game_offsets.md, "A climbing rope's line"): a
// climbing rope's length and unit direction; the angle in radians at +0x57c for a bridge, chiral bridge or jump stand.
// The request a structure is made from must carry it: a rope with no direction is the shape of a tester crash, a bridge
// without its angle stands flat.
using KindData=std::array<float,4>;
struct Record { uint32_t id=0; uint8_t type=0, category=0, state=0; Transform at; uint64_t built=0; uint32_t level=0; uint64_t object=0; std::array<int32_t,6> own{}; std::optional<KindData> kind; };   // own: materials this player delivered to it (+0x1f8, six kinds)   // built: the game's clock; level: +0x6c (1 as built, 2 and up upgraded); object: the construction object (record - 0x18); kind: objectKind
constexpr uint32_t PlayerFirst=10000;
// The manager's inline pool: slot i's object at manager + 0x80 + i*0x710, i < 3140, filled from the top (slot 3139, its
// record at +0x5699c8) down; the list of every object at +0x56a258 (count) / +0x56a260 (pointers).
constexpr uint64_t TableEnd=0x5699c8+0x710,Stride=0x710,PoolBase=0x80;
constexpr unsigned PoolSlots=3140;
constexpr unsigned MaxRecords=640;   // the window travel.h copies (readTable reads the whole pool)
constexpr size_t RecordBytes=0x580;  // read of each record: the fields below and the per-kind data
// Every record in the pool, from the top slot down to the lowest slot the manager's object list uses (the whole pool
// when the list cannot be read) in one guarded copy (the image range is [base, base+imageSize)).
std::vector<Record> readTable(const discovery::Sampler&,uint64_t manager,mod::ImageBase base,uint64_t imageSize);
// Whether FIRST and SECOND (a pool slot's record +0 and +0x10) are the two class pointers of a construction record; a
// free slot holds no image pointers. The pinned build lays a class's two tables 0x10 apart, and so does the Epic copy but
// for one class, which its build map knows. The Xbox app's compile lays them out on their own, another distance for each
// class (-0x380 to +0x378, read live 2026-12-19 from 224 records of 14 classes), and its map holds only the classes the
// mod names: there both have to be aligned places in the image, and not the same one.
bool classPair(mod::ImageBase base,uint64_t imageSize,uint64_t first,uint64_t second);
// The per-kind data a record's object holds, as its class takes it from a request (the classes' vtable +0x50): a rope's
// length (+0x560) and direction (+0x540); a bridge's (+0x528), chiral bridge's (+0x590) or jump stand's (+0x580) angle.
// `record` is the record's first bytes (record = object + 0x18); nothing for other kinds or too few bytes.
std::optional<KindData> objectKind(uint8_t type,const uint8_t* record,size_t size);
constexpr bool isRope(uint8_t type){return type>=27&&type<=29;}                                   // Stage, Player, Net FieldRope
constexpr bool isAngled(uint8_t type){return (type>=30&&type<=35)||(type>=40&&type<=45);}         // bridges 30/45 m, chiral bridge, jump stand
// Rotation rows (right, forward, up) from yaw, pitch and roll in radians.
std::array<float,9> rotation(double yaw,double pitch,double roll);
}
