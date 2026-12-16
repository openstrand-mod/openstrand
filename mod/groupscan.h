#pragma once
// Odradek scans shared with the players near in group play (config `group_scan`, opt-in; README "Odradek scans in group
// play"; game_offsets.md "Odradek scan"). When this porter scans (the game's scan counter goes up), the mod waits for the
// scan's wave to spread, reads what it marked and sends it through the relay's broadcast mode as a SIGNAL of kind Scan
// (core/broadcast.h): where he scanned, the scanner's range, and at most ScanMarksMax marks: the BTs his scan revealed
// (by their locator UUID, the same in every game) and the cargo lying within the range. The server passes it to the
// players near who are shown him, as a ping. Their games tell it in the info log by name ("Ann scanned: 2 BTs, 5 cargo
// near you.") and show the marks on the HUD for ShowMs, a BT at the place of the same BT in their own game when it is
// there. This file holds what the mod decides, without a game, and the read-only readers:
//
//   Sender     when to read and send: a new pulse (never the first one seen, never after an unreadable count or a lower
//              one), read SettleMs after it fired, at most one every SendGapMs;
//   compose    the marks of one scan: the BTs first, then the cargo, each kind nearest first, none beyond the range (and
//              the wire's slack), none twice, at most ScanMarksMax;
//   Shown      the scans shown here: each (sender, serial) once, never this porter's own, for ShowMs, at most MaxScans;
//              their marks as HUD marks with ids of the pings' family (hudmarkers.h ownId);
//   scanLine   the info-log line naming the scanner.
#include "../core/broadcast.h"
#include "discovery.h"
#include "hudmarkers.h"
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
namespace mod::census { class Census; }
namespace mod::groupscan {
namespace bc=ds::broadcast;
constexpr uint64_t SettleMs=3000;       // the wave spreads for about two seconds; what it reached is read after it
constexpr uint64_t SendGapMs=4000;      // at most one scan sent in this long (a pulse needs a recharge anyway)
constexpr uint64_t ShowMs=20000;        // a scan's marks stay on the HUD this long (the game's own mark time is unread)
constexpr size_t MaxScans=4;            // scans shown at once (the oldest goes)
constexpr size_t Remembered=128;        // (sender, serial) pairs remembered against repeats
constexpr double NearMetres=60;         // "near you": within the scan's range plus this from where he scanned
constexpr uint16_t DefaultRange=100;    // the range sent when the game's own could not be read (metres)

// --- What the game holds (read-only; game_offsets.md "Odradek scan") --------------------------------------------------
// The porter's state S = *(entity + 0x54c8), checked by its back pointer (signals.h). Its list of Odradek reaction
// points: count i32 S+0x48d0, entries S+0x48d8 of 0x40 bytes: +0 u32 game actor id, +0x14 byte set for a script point
// (not an actor), +0x28 u32 the pulse count when the entry was last refreshed, +0x2d byte set when a scan's wave reached
// it (the scan state machine clears it on every entry when a pulse fires). The player system *(image+0x7be7980) +0x205f0:
// the scanner's range (float, metres) written when the pulse fires.
constexpr uint64_t RevealCount=0x48d0,RevealList=0x48d8,RevealStride=0x40,RevealPoint=0x14,RevealPulse=0x28,RevealScanned=0x2d;
constexpr uint64_t ScanRange=0x205f0;   // the player system's (game::DSPlayerSystem) scanner range
constexpr int32_t RevealMax=512;
// The game actor ids the given pulse's wave reached (actors, not script points); empty when unreadable.
std::vector<uint32_t> readRevealed(const discovery::Sampler&,uint64_t porterEntity,uint32_t pulse);
// The scanner's range at the last pulse, when it is a believable one (1..1000 m).
std::optional<float> readRange(const discovery::Sampler&,mod::ImageBase base);
// A gazer (BT) of the game's actor manager (bts.h): its game actor id ((gazer class index 8 << 13) | index), its locator UUID and where
// it is (game axes, z up).
struct Gazer { uint32_t id=0; std::array<uint8_t,16> uuid{}; std::array<double,3> at{}; };
std::vector<Gazer> readGazers(const census::Census&);
std::vector<Gazer> readGazers(const discovery::Sampler&,mod::ImageBase base);

// --- Sending -----------------------------------------------------------------------------------------------------------
struct Pending { uint32_t pulse=0; std::array<double,3> origin{}; uint64_t firedAt=0; };   // origin: the core's State axes
class Sender {
public:
    // One call per tick: the scan counter (none: unreadable) and where the porter is now (the core's State axes; none:
    // unknown). Returns the scan to read and send now, once, SettleMs after its pulse fired; a newer pulse while one waits
    // replaces it. The first count seen, one after an unreadable look and a lower one only learn.
    std::optional<Pending> observe(uint64_t now,const std::optional<uint32_t>& pulse,const std::optional<std::array<double,3>>& here);
private:
    bool known_=false;uint32_t count_=0;std::optional<Pending> pending_;uint64_t sentAt_=0;bool sent_=false;
};
// What one scan found, in the core's State axes.
struct Found { bc::ScanMarkKind kind=bc::ScanMarkKind::Bt; std::array<double,3> at{}; std::array<uint8_t,16> id{}; };
// The marks to send: BTs first, then cargo, each nearest first; none beyond range + bc::ScanSlackMetres of the origin, none
// with a place that is not finite, no id twice (a BT) and no two cargo at one place; at most bc::ScanMarksMax.
std::vector<bc::ScanMark> compose(const std::array<double,3>& origin,uint16_t range,const std::vector<Found>&);
// The range sent: the game's own, rounded, within 1..bc::ScanRangeMax; DefaultRange when it is not known.
uint16_t rangeOf(const std::optional<float>&);

// --- Receiving ---------------------------------------------------------------------------------------------------------
// A mark's HUD id: the pings' tag (0x5047) and 48 bits of the sender, his serial and the mark's index.
uint64_t markId(uint64_t sender,uint32_t serial,size_t index);
struct Scan { uint64_t sender=0; uint32_t serial=0; std::array<double,3> origin{}; uint16_t range=0; std::vector<bc::ScanMark> marks; uint64_t since=0; };
class Shown {
public:
    explicit Shown(uint64_t self=0):self_(self){}
    // A scan that arrived: true when it is new (its line is told); its marks are shown when it has any. A repeat, this
    // porter's own and one with a place that is not finite are false.
    bool take(const Scan&,uint64_t now);
    // The marks shown now, newest scan first, as HUD marks (game axes). place: where a mark is shown here (none: where the
    // sender's game had it); a BT is looked up by its UUID among this game's gazers, cargo stays where it was sent.
    std::vector<hudmarkers::Mark> marks(uint64_t now,const std::function<std::optional<std::array<double,3>>(const bc::ScanMark&)>& place={});
    size_t shown(uint64_t now);
private:
    void expire(uint64_t now);
    uint64_t self_;std::deque<Scan> live_;std::deque<std::pair<uint64_t,uint32_t>> seen_;
};
// What a scan found near this porter: BTs and cargo, and whether he is within its reach (close).
struct Tally { size_t bts=0,cargo=0; bool close=false; double metres=-1; };
Tally tally(const std::vector<bc::ScanMark>&,const std::array<double,3>& origin,uint16_t range,const std::optional<std::array<double,3>>& here);
// "Ann scanned: 2 BTs, 5 cargo near you." / "Ann scanned 240 m away: 1 BT." / "Ann scanned: nothing found." The name is
// cleaned like the name tag's; "A player" without one.
std::u16string scanLine(const std::string& name,const Tally&);
// A BT's UUID as one number (bts.h key).
uint64_t uuidKey(const std::array<uint8_t,16>&);
}
