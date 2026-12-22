#pragma once
// Building from the air: what the free camera's buttons do to the Strandbox draft. Point at the ground and press to
// place; point at a thing and press to pick it up, hold to drag it. Every button is one thing, the same on a controller
// and on keyboard and mouse, and everything can be taken back.
//
// The caller reads the buttons and the aim each tick; step() answers with edit lines (jobeditor.h) in the order to
// run them. Pure: no game, no files, no clock. Axes: the presence axes (x and z on the ground, y up, metres).
#include "route.h"
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>
namespace mod::flyedit {
using Point=route::Point;
struct Buttons {      // held now
    bool act=false;             // place, or pick up and drag           A       left mouse
    bool remove=false;          // delete what is pointed at or chosen  X       right mouse, Delete
    bool copy=false;            // a copy of what is chosen, here; on something it can be linked with: linked   Y   C
    bool left=false,right=false;// turn it                              LB RB   Z X
    bool next=false,prev=false; // the thing in your hand               D-pad right, left    R F
    bool category=false;        // the next shelf of things          Back    Tab
    bool more=false,fewer=false;// how many, or how big an area         D-pad up, down       T G
    bool write=false;           // its name or message, on the keyboard         -       N
    bool undo=false;            // take back                            L3      Backspace
    bool play=false;            // play the job from here               Start   Enter
    bool leave=false;           // back to Sam                          B       Esc
};
enum class Link : uint8_t { No, On, Off };   // what the copy button does on the thing pointed at: nothing of this, the enemy comes when someone gets to the place, no more
struct Aim { bool found=false;Point at,from;std::string thing;Link link=Link::No; };   // thing: the id of what is pointed at, "" none
struct Seen { size_t chosen=0;unsigned count=0;float size=0;bool area=false;std::string words="name"; };   // words: what N writes   // what is chosen now: how many things, the first one's count and size
struct Item { std::string id,name,category;bool setting=false; };                                  // what `put` takes, and its name for the player
enum class Leave : uint8_t { No, ToSam, Play };
struct Out { std::vector<std::string> lines;Leave leave=Leave::No;std::string say;bool write=false; };
constexpr double DragMetres=0.5,TurnDegrees=15;
constexpr uint64_t DragEveryMs=66,RepeatFirstMs=350,RepeatMs=120;
class Hand {
public:
    // items: what can be placed, in the order of the buttons. The empty hand (choose only) comes first by itself.
    explicit Hand(std::vector<Item> items);
    Out step(const Buttons&,const Aim&,const Seen&,uint64_t now);
    // The flight ended, however it did: a drag under way is finished, and what is held now counts for nothing next time.
    std::vector<std::string> stop();
    std::string item() const {return index_?items_[index_-1].id:std::string();}
    void hold(const std::string& id);          // take this item into the hand ("" none)
    // The same for the overlay: what the main button does now, the hand with its neighbours, the other buttons that do something.
    struct Hints { std::vector<std::string> categories;size_t category=0;std::string action,before,item,after;bool ready=false;std::vector<std::pair<std::string,std::string>> keys; };
    Hints hints(const Aim&,const Seen&,bool pad) const;
    // Two or three lines for the screen: what is in the hand, what pressing does now, the other buttons.
    std::string text(const Aim&,const Seen&,bool pad) const;
private:
    std::vector<Item> items_;size_t index_=0;std::map<std::string,size_t> last_in_;   // the thing last held of each shelf
    std::string shelf_;std::vector<std::string> shelves() const;std::vector<size_t> onShelf() const;   // onShelf: indices as index_, the empty hand first
    Buttons was_;
    Buttons held_=all();        // held since before the flight: nothing until let go (the key that starts it also ends it)
    static Buttons all();
    bool holding_=false,dragging_=false;Point grabbed_,last_;uint64_t dragAt_=0;
    struct Repeat { uint64_t since=0,at=0; } turn_,amount_;
    bool pressed(bool now,bool was,Repeat&,uint64_t t) const;
};
}
