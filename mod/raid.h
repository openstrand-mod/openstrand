#pragma once
// Crates that sides steal from each other (docs/design/raid.md). Every side of a match has one in its base. Whoever of another side reaches it carries it, and has points for it
// once it is in a base of their own; who is knocked out loses it where they were; one of its own side sends it home from there, and after a while it goes by itself. Every game
// decides for its own player and hears what the others did: nobody is asked, and nobody waits. Pure; places are in metres, their second number is the height.
#include <array>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>
namespace mod::raid {
using Vec3=std::array<double,3>;
constexpr double TakeMetres=2.5,TakeHigh=3;                  // this near to it he has it
constexpr uint64_t LiesMs=30000,SayAgainMs=5000,QuietMs=16000,SameMs=1500;   // so long it lies; a carrier says it again and again, for who came late or did not hear; who has said nothing for so long is not there any more; two who take it at once: this close together
constexpr double JumpMetres=12;constexpr uint64_t JumpMs=1500;   // who is so far away from one look to the next was set down there (his base, after a knock-out): what he had stays, unless he still has it after so long
constexpr unsigned SidesMost=4,PointsLeast=10,PointsMost=500,PointsDefault=50;
enum class Is : uint8_t { Home,Carried,Lies };
struct Crate { bool there=false;Vec3 home{};Is is=Is::Home;uint64_t by=0;Vec3 at{};uint64_t since=0,told=0,far=0; };   // far: since when its carrier is seen somewhere else altogether
enum class Did : uint8_t { Took,Dropped,SentHome,Brought };
struct Said { unsigned side=0;Did did=Did::Took;bool again=false; };   // side: whose crate, from 0; again: only said once more, nothing has happened
inline uint16_t word(const Said& s){return uint16_t((s.side&3)|unsigned(s.did)<<2);}
inline std::optional<Said> read(uint16_t w){if(w>15)return std::nullopt;return Said{unsigned(w&3),Did(w>>2)};}
struct Self { uint64_t id=0;unsigned side=0;Vec3 at{};bool able=false,home=false,busy=false; };   // able: on his feet and in the match, else he has none; home: in a base of his side; busy: a page is open, so that he takes none up
class Raid {
public:
    void begin(const std::vector<std::pair<unsigned,Vec3>>& homes);   // each side's crate and where it stands
    bool on() const {return on_;}
    std::vector<Said> step(const Self&,uint64_t ms);                  // what this player does in this moment: for the others to hear
    bool heard(uint64_t player,unsigned hisSide,const Said&,const Vec3& where,uint64_t ms);   // where: he stands there, as this game sees him. false: nothing new
    void follow(uint64_t player,const Vec3& where,uint64_t ms);       // another one is seen there, and what he carries with him
    void gone(uint64_t player,const Vec3& where,uint64_t ms);         // he left the match with it
    const std::array<Crate,SidesMost>& crates() const {return crates_;}
    std::optional<unsigned> carries(uint64_t player) const;           // whose crate he has
private:
    bool on_=false;std::array<Crate,SidesMost> crates_;uint64_t saidAt_=0;
};
}
