#pragma once
// The other players on the game's world map (config `player_map`). Where they are comes from the server (GET .../coop/map
// with this player's notice token; ../world/README.md, "Players on the map"), read on a thread of its own, and each is added
// to the icon list the map menu builds at every update (game_offsets.md, "Icons on the device map"). No marker, entity or
// mission is made: nothing reaches the save, the world or the HUD, and walking up to a place triggers nothing.
#include "discovery.h"
#include "codepins.h"
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
namespace mod::mapicons {
constexpr uint64_t PollMs=2000,BackoffMs=15000;
constexpr size_t MaxIcons=128,ItemSize=0x60;
constexpr uint64_t MaxWaitMs=30000;
constexpr size_t NameChars=24;
constexpr uint8_t DefaultKind=0x9e;     // the map's "Porter" icon (seen live), in the class of icons shared with structures
struct Player {std::string id,name;double x=0,y=0,z=0;uint32_t area=0;};
struct Answer {bool read=false,on=false;uint64_t waitMs=0;std::vector<Player> players;};   // waitMs: the server asks for this long between reads
Answer parse(const std::string& body);  // never throws
struct Icon {float x=0,y=0,z=0;uint32_t area=0;uint64_t id=0;char16_t name[NameChars+1]={};uint64_t relayId=0;};
void setName(Icon&,const std::string& utf8);   // control characters dropped, cut to NameChars, a surrogate pair kept whole
// The icons of an answer: not this player's own (self: his relay id as text), only finite places inside the world's range,
// at most MaxIcons. Each id is stable for a player and cannot be a real marker's.
std::vector<Icon> icons(const Answer&,const std::string& self);
// The latest icons, for a reader that must not wait (the map's update): published whole, read without a lock.
class Board {
public:
    struct Picture {uint32_t count=0;std::array<Icon,MaxIcons> icons{};};
    void publish(const std::vector<Icon>&);
    void read(Picture&) const;
    bool nameOf(uint64_t id,char16_t (&out)[NameChars+1]) const;   // false: no such icon, or it has no name
private:
    static constexpr unsigned Slots=8;      // a reader would have to stall for Slots-1 publications to meet the writer
    std::array<Picture,Slots> slots_{};std::atomic<unsigned> current_{0};
};
// The game's list item for an icon.
void fillItem(uint8_t (&item)[ItemSize],const Icon&,uint8_t kind);
// One map update: every icon of the area on show goes to `add` (false: the game did not take it). shownArea 0 or an icon's
// area 0: not known, shown. Returns how many were taken. Nothing here allocates.
template<class Add> unsigned addIcons(const Board& board,uint32_t shownArea,uint8_t kind,Add&& add){
    Board::Picture p;board.read(p);unsigned taken=0;
    for(uint32_t i=0;i<p.count&&i<MaxIcons;++i){const Icon& n=p.icons[i];
#ifndef MUTANT_MAPICONS_AREA
        if(shownArea&&n.area&&n.area!=shownArea)continue;
#endif
        alignas(16) uint8_t item[ItemSize];fillItem(item,n,kind);if(add(item))++taken;}
    return taken;
}
struct Result {int status=0;std::string body;};
// The reads, on their own thread (never the game's). extra: icons a lab test adds to every answer.
class Link {
public:
    using Get=std::function<Result()>;using Schedule=std::function<uint64_t(bool good,unsigned& failures)>;
    Link(Get get,Board& board,std::string self,Schedule schedule={});
    ~Link();
    void setExtra(std::vector<Icon>);
    struct Counters {unsigned reads=0,shown=0;bool on=false;};
    Counters counters() const;
private:
    void run();
    Get get_;Board& board_;std::string self_;Schedule schedule_;mutable std::mutex lock_;std::condition_variable wake_;bool stop_=false;
    std::vector<Icon> extra_;Counters counters_;std::thread thread_;
};
uint64_t delayAfter(bool good,unsigned& failures);
uint64_t pollAfter(uint64_t own,uint64_t server);   // the longer of the two, the server's at most MaxWaitMs
struct Stats {uint64_t updates=0,taken=0,refused=0;uint32_t shownArea=0,mode=0;uint64_t attachedTaken=0,attachedRefused=0;};   // attached: the second set's (attach)
// Windows: puts the map's update and its icon label through the mod (two retargeted calls; every byte checked first, nothing changed on a mismatch).
// Throws when it cannot. board lives as long as the process. Game thread.
void install(discovery::Sampler&,const Board& board);
// The game's places install() uses (pinned-build RVAs; game_offsets.md, "Icons on the device map"): the map update's call
// of its gather, the item add, the label call and its function, the two paddings it puts its stubs in, the wide strings.
constexpr uint64_t CallSite=0x31bac63,Gather=0x31bda70,AddItem=0x31a8780,Stub=0x31ba24b,LabelSite=0x319c5e6,Label=0x31c5fd0,LabelStub=0x31b9cfb,
                   TextMake=0x191ca20,TextAssign=0x191caf0,TextDrop=0x191cad0;
// Their bytes in each build, and the check install() makes first ("" when this build's code is there, else why not).
const codepins::Table& pins();
std::string checkCode(const discovery::Sampler&);
void setKind(uint8_t);
// A second set of icons beside the players (groupmarkers.h: the other players' map pins), with its own kind and its own
// labels; its ids carry a tag of their own (top byte 0x4d too, for the label). May be given before or after install;
// nothing is drawn of it without install. extra lives as long as the process.
void attach(const Board& extra,uint8_t kind);
void setAttachedKind(uint8_t);
bool installed();
Stats stats();
// The area this porter is in, as the map names it (0: not known yet).
std::function<uint32_t()> nativeArea(discovery::Sampler&);
}
