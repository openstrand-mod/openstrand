#pragma once
// Fewer labels over cargo that is loaded already (config `cargo_labels` all | few | none; docs/reference/features/veteran.md). The game
// marks every package its porter has carried once: a box, its name and destination, and a strand of light from it, from 200 m, each
// frame. On a full truck that is a cloud of the same words. All three come from one record of the HUD's marker list
// (hudmarkers.h, game_offsets.md "Labels of cargo"), and the game itself leaves a record out by writing kind 0.
//
// Which ones: packages lying on a vehicle or a floating carrier, that the porter has carried. `none` leaves all of them out, `few` keeps
// one of each kind (the same thing of the same order on the same vehicle). Never the one he is reaching for, never cargo on the
// ground, of others, of MULEs, a body, or the mark that says "fetch this".
//
// Pure: the game thread works out what to hide (hidden) and publishes it (Board); the HUD's job applies it to the list (apply).
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace mod::cargolabels {
enum class Show:uint8_t { All,Few,None };
std::optional<Show> showOf(const std::string&);
constexpr uint8_t Cart=2,Truck=3,Bike=4;                                        // what a package lies on (cargo.h carrier)
struct Case { uint64_t handle=0;uint8_t on=0;uint32_t carrier=0,item=0;uint64_t order=0; };
constexpr size_t Most=512;
// The handles to leave out, sorted.
std::vector<uint64_t> hidden(const std::vector<Case>&,Show);
class Board {
public:
    struct Picture { uint32_t count=0;std::array<uint64_t,Most> handles{};bool has(uint64_t) const; };
    void publish(const std::vector<uint64_t>&);
    const Picture& now() const {return slots_[current_.load(std::memory_order_acquire)];}   // stays as it is for several more publishes
private:
    std::array<Picture,8> slots_{};std::atomic<unsigned> current_{0};
};
// A record of the HUD's list, and the marker it stands for (build 13300582).
constexpr size_t RecordSize=0x40,RecordKind=0x10,RecordMarker=0x20,RecordId=0x28;
constexpr size_t MarkerType=0x2d,MarkerState=0x39;constexpr uint8_t BaggageMarker=2,Reached=4;
// Carried once: delivery, personal, trash; and what lies over them: empty, broken.
inline bool ours(uint8_t kind){return kind==0x33||kind==0x35||kind==0x37||kind==0x49||kind==0x4b;}
inline bool cargo(uint8_t kind){return kind>=0x33&&kind<=0x4c;}
struct Counts { uint32_t records=0,cargo=0,hidden=0; };
// On the HUD's job, before the game sorts the list. No allocation, no lock.
Counts apply(uint8_t* records,int32_t count,const Board::Picture&);
}
