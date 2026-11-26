#pragma once
// The spawn registry's wire form (spawnreg.h; docs/design/hot-reload.md, step 5): the bytes a placement, a group, the
// registry's whole state, a world look and a parsed lab line travel in between the resident mod and the reloadable
// feature module. The module holds the registry while it is loaded; the state is parked with the resident's hand-over
// (kind "spawnreg", schema Schema) when the module goes and claimed by the next one, and the resident's own copy is kept
// equal to the module's after every call (its readers: jobs, trap steering, mstate, the boss option tick). Pure: no game.
//
// Little-endian fixed-width numbers, doubles by their bits (a round trip is exact), strings and lists with a 32-bit
// count. A reader that runs past the end or meets a count above its limit fails (ok false); nothing is half-read into a
// registry: Registry::restore decodes into a fresh state first.
#include "spawnreg.h"
#include <cstdint>
#include <string>
namespace mod::spawnreg::wire {
// The hand-over schema of kind "spawnreg" and of the module's spawnreg.* services. A change of any layout below bumps it:
// a module then takes no state parked by an older one (the resident takes it back and keeps the groups).
constexpr uint32_t Schema=2;   // 2: Group::despawned
constexpr const char* Kind="spawnreg";
class Out {
public:
    void u8(uint8_t v){b_.push_back(char(v));}
    void u32(uint32_t v){for(int i=0;i<4;++i)b_.push_back(char((v>>(8*i))&0xff));}
    void u64(uint64_t v){for(int i=0;i<8;++i)b_.push_back(char((v>>(8*i))&0xff));}
    void f64(double v);
    void str(const std::string& s){u32(uint32_t(s.size()));b_+=s;}
    const std::string& bytes()const{return b_;}
    std::string take(){return std::move(b_);}
private:
    std::string b_;
};
class In {
public:
    explicit In(const std::string& b):b_(b){}
    uint8_t u8();
    uint32_t u32();
    uint64_t u64();
    double f64();
    std::string str(size_t max=size_t(16)<<20);
    uint32_t count(uint32_t max){const uint32_t n=u32();if(n>max)ok=false;return ok?n:0;}
    bool done()const{return ok&&at_==b_.size();}
    bool ok=true;
private:
    const std::string& b_;size_t at_=0;
    bool need(size_t n){if(!ok||b_.size()-at_<n){ok=false;return false;}return true;}
};
void put(Out&,const Placement&);
bool get(In&,Placement&);
void put(Out&,const Group&);
bool get(In&,Group&);
void put(Out&,const Look&);
bool get(In&,Look&);
void put(Out&,const Command&);
bool get(In&,Command&);
// One call of a family's spawner (modfeat_services spawner): the request (kind and pool for load/loaded/unload, the group
// for the others) and its reply (result, a count for alive/coming, the members a place made, why or the refused text).
struct Request {std::string kind;uint32_t pool=0;bool hasGroup=false;Group group;std::string why;};   // why: as the registry hands it in
struct Reply {Result result=Result::Ok;uint32_t value=0;std::vector<uint64_t> members;std::string text;};
std::string encode(const Request&);
bool decode(const std::string&,Request&);
std::string encode(const Reply&);
bool decode(const std::string&,Reply&);
}
