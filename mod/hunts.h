#pragma once
// Another player's BT hunt in this game: the hands round him and the tar they pull him through (docs/reference/features/enemies.md "A hunt
// the others see"). The game makes a hunter area for its own player only. Its builder (0x29b9180) makes one of any place and
// target: with nobody as target it has no music and no hold on this game's Sam, its tar and hands are the game's own, and whoever
// walks into them feels them. This is its making, its place and its end; research/bt-multi-sam.md "A hunt shown elsewhere".
#include "codepins.h"
#include "discovery.h"
#include "huntertar.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace mod::hunts {
using Vec3=std::array<double,3>;   // the game's axes: x, y flat, z up
codepins::Table pins();
std::string problems(const discovery::Sampler&);   // "" when the builder, the message and its sender are the pinned ones
// What the builder is given (0x30 bytes).
struct alignas(16) Start {double at[3]{};uint32_t target=game::GameActor::NoActor,pad=0;uint64_t from=0;uint8_t kind=game::HunterCrowd::KindNormal,forced=0,all=0,rest[5]{};};
static_assert(sizeof(Start)==0x30,"a hunter area's start is 0x30 bytes");
constexpr uint32_t EndNotify=0x7b6ce2af;constexpr size_t MessageKind=0x10;   // the game's own give-back, and where a message says what it is
// The game's calls; each on the game thread. make: the area's entity, 0 when the lock was taken or nothing was made.
struct Api {std::function<uint64_t(uint64_t manager,const Start&)> make;std::function<void(uint64_t entity)> end;std::function<void(uint64_t at,const void*,size_t)> poke;};
Api native(const discovery::Sampler&);   // throws when a pin differs (Windows)
// The crowd of an area this mod made: in the manager's list, of the class, nobody's, not going away. nullptr otherwise (then nothing is written).
const huntertar::CrowdInfo* mine(const huntertar::HunterSnapshot&,uint64_t entity);
// Keeps it at `at`, with the tar up or its hands looking for somebody; it does not end by itself and never speaks to this game's Sam.
void hold(const discovery::Sampler&,const huntertar::CrowdInfo&,const Vec3& at,bool tar,const Api&);
// What a game says of the hunt its own player is in, for as long as it is up (enemyact::SectionHunt): the place of its crowd, or his own
// while they drag him.
struct Said {bool dragged=false;uint8_t kind=game::HunterCrowd::KindNormal;Vec3 at{};};
constexpr size_t SaidBytes=15;   // u8 version 1 | u8 bit 0 dragged | u8 kind | i32 cm x3
std::vector<uint8_t> encode(const Said&);                    // empty when the place is no place
std::optional<Said> decode(const std::vector<uint8_t>&);
// The player's own, of the snapshot: nothing when there is none, or it is on its way out. him: where he is.
std::optional<Said> own(const huntertar::HunterSnapshot&,const Vec3& him);
// The others' hunts in this game. Shown while they are said and near enough to be seen; the nearest, when there are more than the game's
// list of tars has room for beside the player's own.
constexpr uint64_t SilentMs=1500;constexpr double ShowMetres=150,HideMetres=180;constexpr size_t ShowMax=6;
class Others {
public:
    void hear(uint64_t player,const Said& s,uint64_t now){heard_[player]={s,now};}
    // Which are to be shown now, whom each is of, seen from `me`; `up`: those that are (they stay up to HideMetres).
    std::map<uint64_t,Said> due(const Vec3& me,const std::function<bool(uint64_t)>& up,uint64_t now);
    size_t size() const {return heard_.size();}
private:
    struct Heard {Said said;uint64_t at=0;};std::map<uint64_t,Heard> heard_;
};
}
