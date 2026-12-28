#pragma once
// The player's own keys. Everywhere inside the mod and the launcher a key is its usual one (F4 for the group, B for a ping): the configuration, its
// rules about keys that would meet, the names in the texts. Only at the two ends something else comes in: which key on the board is read for it
// (physical), and what a finished text calls it (words, which tongue.h say() ends with).
//
// The choices are always an exchange: who puts pings on L has likes on B from then on, and who puts them on G finds the mod's G (should anything have it)
// on B. So no two of the mod's keys ever meet, whatever is chosen. The game's own keys are another matter: gameUse() says what the game does with one.
#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
namespace common::ownkeys {
struct Key {const char* id;unsigned usual;const char* what;};
inline constexpr Key Keys[]={
    {"group",0x73,"Your group"},{"play",0x7a,"Something to play"},{"help",0x70,"All the co-op keys (hold)"},{"status",0x74,"What works and what does not"},
    {"quick_chat",'X',"Quick chat (hold)"},{"text_chat",'Y',"Text chat"},{"ping",'B',"Show a place"},{"like",'L',"Like a player"},
    {"players",'O',"Players near you (hold)"},{"server",'P',"The server"},{"hand_over",'H',"Hand over cargo, load it, carry a player"},{"rescue",'N',"Help a caught player, give blood"},
    {"ride",'J',"Ride along, tow"},{"route",'K',"Record a route"},{"alone",0x79,"Skip a scene alone, agree to finish early (hold)"},{"put_aside",0x78,"Put-aside cargo back"},
    {"build",0x75,"Build jobs (Strandbox)"},{"tools",0x76,"Tools and tests"},{"bug",0x71,"Mark a bug"}};
inline constexpr size_t Count=sizeof Keys/sizeof*Keys;
using Board=std::array<uint8_t,256>;                               // for every key of the mod the one that is read for it; an exchange: each appears once
Board usual();
struct Choice {unsigned vk;const char* name;};
const std::vector<Choice>& choices();                              // what may be chosen, with the name on the key
std::string name(unsigned vk);                                     // "F4", "B", "Insert"; "" for one that has no name here
unsigned byName(const std::string&);                               // 0: none
Board parse(const std::string&);                                   // "ping=G,like=B"; what it does not know is left out
std::string format(const Board&);                                  // only what is not the usual one; "" when all are
unsigned of(const Board&,size_t key);                              // the key read for Keys[key]
void choose(Board&,size_t key,unsigned vk);                        // the one that had it takes this one's
unsigned codeOf(const Board&,unsigned vk);                         // the other way round: what the mod calls the key vk
enum class Game {Nothing,Key,List,Picture};                         // the game itself, by default: a key of its own; its list of its keys; Steam takes a picture
Game gameUse(unsigned vk);
// The board in use, set once at the start.
void use(const Board&);
unsigned physical(unsigned code);
std::string shown(unsigned code);                                 // its name
constexpr char Mark='\x01';
std::string cap(unsigned code,const std::string& usual);           // the name of a key that is drawn alone: "B" is the controller's button as well, so one of ours is marked for words() to know
bool changed();                                                    // anything is not the usual one
std::string words(const std::string& english,std::string said);    // `said` (english in any language) with the names of the keys as chosen
std::string words(const Board&,const std::string& english,std::string said);
}
