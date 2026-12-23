#pragma once
// A job's structures standing in this game: what is wanted against what this mod has built, a few at a time. Each is the
// game's own construction of the Net kind with no online id (nobody else's server hears of it), kept out of every save
// (the writer skips a record with bit 8 of +0xad, serverworld.h) and taken down as exactly that object (livebuild.h
// takeDown) once it is not wanted, moved or turned. Pure: the calls are the caller's.
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace mod::stageset {
struct Want { std::string id;uint8_t type=0;std::array<double,3> at{};float yaw=0;   // game axes, degrees
    bool same(const Want& o) const {return type==o.type&&at==o.at&&yaw==o.yaw;} };
struct Seen { uint32_t record=0;uint8_t state=0; };          // a construction record of the game (3: being taken down)
constexpr double NearMetres=450;                             // built only this near the focus: the ground is loaded there
constexpr unsigned BuildsPerStep=4,Tries=3;constexpr uint64_t AppearMs=9000;
struct Step { std::vector<Want> build;std::vector<uint32_t> remove; };
class Set {
public:
    Step step(const std::vector<Want>&,const std::vector<Seen>&,const std::array<double,3>& focus,uint64_t now);
    void made(const Want&,uint32_t record,uint64_t now);     // the game took the request, under this record number
    void removed(uint32_t record);
    std::vector<uint32_t> records() const;                   // everything of ours: kept out of the save
    bool idle() const {return mine_.empty()&&old_.empty();}
    void forget(){mine_.clear();old_.clear();tries_.clear();}   // another world: its records went with the old one
private:
    struct Mine { Want want;uint32_t record=0;uint64_t at=0;bool stood=false; };
    std::map<std::string,Mine> mine_;std::vector<uint32_t> old_;std::map<std::string,unsigned> tries_;
};
}
