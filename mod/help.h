#pragma once
// Hold F1: the co-op keys, on the game's own common telop (the caption the HUD draws; game_offsets.md, "Common telop").
// Shown while the key is held and the player is in the world, gone on release or when a game event starts. No menu page
// opens and no input is taken from the game.
#include "discovery.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
namespace mod::help {
constexpr unsigned Key=0x70;            // F1: free in the supported build's recorded default bindings
constexpr uint64_t RetryMs=500;         // the HUD was not ready: asked again this much later, while the key is held
constexpr float ShowSeconds=600;        // long enough for any hold; the release ends it
inline const char16_t* const Title=u"Co-op keys";
// Where the game draws it: pivot 0 is the text's top left, x and y are in a 1920 x 1080 screen (seen live, 2560 x 1440).
struct Place {int pivot=0;float x=140,y=180;};
struct Api {
    std::function<bool(const std::u16string& title,const std::u16string& body,const Place&)> show;   // false: no HUD now
    std::function<void()> hide;
};
// The mod's keys that do something in this session; 0 or false: not listed.
struct Facts {unsigned ping=0,route=0,materials=0,story=0,debug=0,server=0,chat=0,rescue=0,quickChat=0,play=0,build=0;bool like=false,pingAim=false;
    unsigned handover=0,carry=0,load=0,group=0,status=0,ride=0;bool gestures=false,roster=false,routeTogether=false,pullFree=false;};   // likeNear: group play's L (the nearest player); pingAim: its B held pings
    // where he looks; handover, carry and load: the hand-over key's three uses (H by default); gestures: NumPad 1-5 (gestures.h);
    // roster: hold O for the player list, [ and ] watch a player (roster.h); routeTogether: K at a challenge's start starts
    // it with the players near (route.h); group, status, ride: F4, F5 and J, on the card only; pullFree: N also helps a caught player struggle free (pullfree.h)
std::u16string keyName(unsigned vk);
std::u16string body(const Facts&);
// The same keys on a card of the overlay, by what they are for. cap: how a key is written on its button.
struct Group {std::string title;std::vector<std::pair<std::string,std::string>> rows;};
std::vector<Group> groups(const Facts&,const std::function<std::string(unsigned)>& cap);
// What the telop may be given: it reads `<` as the beginning of a tag, and shows nothing at all when none of its tags follows
// ("kind: < 3 >", a job somebody named "A < B"). Those become `&lt;`; the tags the mod writes itself stay.
std::u16string safe(const std::u16string&);
// The telop does not break a line: one that is longer than the screen from its left edge at x goes on in the next, set in. Chinese, Japanese and Korean
// letters are two wide. A line with a tag stays as it is.
std::u16string folded(const std::u16string&,float x);
float risen(const std::u16string&,float y);   // where the text begins so that its last line is on the screen too: y, or higher
class Page {
public:
    Page(Api api,std::function<void(const std::string&)> log):api_(std::move(api)),log_(std::move(log)) {}
    // One game-thread tick. allowed: the player is in the world and no game event runs.
    void tick(bool held,bool allowed,const Facts&,uint64_t now);
    void close();                       // hidden now, if it is shown
    bool shown() const {return shown_;}
    Place place;
private:
    Api api_;std::function<void(const std::string&)> log_;bool shown_=false;uint64_t retryAt_=0;
};
Api nativeApi(discovery::Sampler&);
}
