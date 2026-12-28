#pragma once
// The colour of Sam's suit as the player chose it in the launcher or the group menu (config `suit_color`; docs/reference/features/suit-color.md).
//
// The game keeps the colour in one byte of the porter's inventory (+0x4BE1, looks.h InventoryOutfit; 0..14 the colours of the private room's
// colour menu, 15 silver, 16 gold) and its inventory update (0x27EEC30) puts it on the suit, so the byte is all that is written. The byte is
// saved with the game: what was there before is remembered in a small file and comes back when the choice is "as in the game" again.
//
// The player's own hand wins: a colour picked in the private room after this one was put on stays, until another one is chosen here.
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
namespace mod::suitcolor {
constexpr int AsInGame=-1,Colours=17;
// "game" or "0".."16"; anything else: nothing.
inline std::optional<int> choice(const std::string& s){
    if(s=="game")return AsInGame;
    if(s.empty()||s.size()>2||s.find_first_not_of("0123456789")!=std::string::npos||(s.size()==2&&s[0]=='0'))return {};
    const int n=std::stoi(s);if(n>=Colours)return {};
    return n;}
struct Memory {
    int was=AsInGame;          // the save's own colour, before this module's
    int put=AsInGame;          // the colour this module put there (AsInGame: none)
    int yielded=AsInGame;      // the choice the player's own pick in the private room replaced
    bool operator==(const Memory& o) const {return was==o.was&&put==o.put&&yielded==o.yielded;}
};
std::string encode(const Memory&);
Memory decode(const std::string&);    // a text that is none: nothing remembered
class Keeper {
public:
    static constexpr uint64_t SettleMs=5000,CheckMs=1000;static constexpr unsigned Rounds=3;
    explicit Keeper(Memory m):m_(m){}
    // One tick. `world`: the porter's entity (0: none); busy: a menu, an event or a load is on; room: the private room is open; want: the
    // choice; now_: the byte in the inventory. What to write, if anything.
    std::optional<uint8_t> step(uint64_t now,uint64_t world,bool busy,bool room,int want,int now_);
    const Memory& memory() const {return m_;}
private:
    Memory m_;uint64_t world_=0,since_=0,next_=0;int want_=-2;unsigned rounds_=0;bool settled_=false,roomSeen_=false;
};
}
