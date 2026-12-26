#pragma once
// Building from the air: what the free camera's buttons do to the Strandbox draft. Point at the ground and press to
// place; point at a thing and press to pick it up, hold to drag it. Nine things are at hand (the bar), all others are in the
// catalogue, and what is chosen has its settings beside it. Every button is one thing, the same on a controller and on
// keyboard and mouse, one press back is one step back, and every change can be taken back.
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
struct Buttons {      // held now                                          controller   keyboard and mouse
    bool act=false;             // place, or pick up and drag              A            left mouse
    bool remove=false;          // delete what is pointed at or chosen     X            right mouse, Delete
    bool copy=false;            // a copy of what is chosen, here; on something it can be linked with: linked   Y   C
    bool slow=false;            // the copy button is a controller's: held, it makes a row from what is chosen to here (Ctrl and click on the keyboard)
    bool left=false,right=false;// turn it; nothing chosen: along the bar  LB RB        Z X
    bool next=false,prev=false; // more or less of the setting; nothing chosen: another look of what is in the hand, else along the bar   D-pad right, left   arrows, R F
    bool more=false,fewer=false;// the setting above, below                D-pad up, down   arrows, T G
    bool open=false;            // the catalogue                           Back         Tab
    bool write=false;           // its name or message, on the keyboard    -            N
    bool undo=false;            // take back                               L3           Backspace, Ctrl+Z
    bool redo=false;            // and forth                               -            Ctrl+Y
    bool play=false;            // play the job; with `add`: from the point aimed at   Start   Enter, Ctrl+Enter
    bool leave=false;           // one step back: the choice, then to Sam  B            Esc
    bool home=false;            // back to Sam at once                     -            the Strandbox key
    bool add=false;             // held with the first: choose one more, or leave it out; on the ground: a row of what is chosen to there   -   Ctrl
    bool around=false;          // choose everything around the aim, again: further out    -   V
    bool join=false;            // what is chosen stays together from now on, or no more   -   J
    bool map=false;             // all of the job from above, and back       R3, not moving   M
    bool after=false,before=false;   // the next thing, the one before: chosen and looked at   -   PgDn PgUp
    bool keep=false;            // what is chosen, kept as a thing of the player's own     -   K
    bool share=false;           // the shelf that saves, publishes and opens jobs   (Back, LB LB)   P
    bool help=false;            // every key on one card, and away again    -   H
    bool larger=false,smaller=false;   // the words and pictures over the game     -   + -
};
enum class Link : uint8_t { No, On, Off };   // what the copy button does on the thing pointed at: nothing of this, the enemy comes when someone gets to the place, no more
// Where a ring floats that is in the hand, or the one being carried: it needs no ground to be pointed at (gate.h ahead).
struct Air { bool on=false;Point at;unsigned yaw=0,tilt=0,up=0; };
struct Aim { bool found=false;Point at,from;std::string thing;Link link=Link::No;bool beaten=false,moves=false;Air air={};bool films=false,stays=false; };   // films: one of the two is a camera; stays: what is pointed at is not moved by dragging it (a camera)
        // moves: one of the two is a piece of scenery that moves, and would do so when the other says
      // thing: the id of what is pointed at, "" none
struct Setting { std::string less,more,write={}; };   // the edit lines one step down and up ("" at the end of the range)
struct Seen { size_t chosen=0;std::string first;std::vector<Setting> settings;std::string words="name";bool grouped=false;size_t enemies=0;bool row=false,blank=false; };   // what is chosen now, its first thing and its settings; words: what N writes; row: one thing, or a row, that can go on to a point
// blank: nothing is made yet but the start.
// What `put` takes, its name for the player, its shelf, a line about it. looks: a card with several of its kind has them here
// (what `put` takes then), and `shown` is the one in the hand first.
struct Item { std::string id,name,shelf,text;std::vector<std::string> looks={};size_t shown=0; };
enum class Leave : uint8_t { No, ToSam, Play, PlayHere, PlayChosen, PlayWhole };   // PlayHere: from the point aimed at; PlayChosen: only the chosen enemies; PlayWhole: the ready job in the hand, begun anew there
struct Out { std::vector<std::string> lines;Leave leave=Leave::No;std::string say;bool write=false,keep=false;int size=0;enum class Look : uint8_t { No, Map, Chosen } look=Look::No; };   // keep: ask for the name of a new thing of his own
// A key while the catalogue is open.
enum class Key : uint8_t { Up, Down, Left, Right, ShelfNext, ShelfBefore, Take, Close, Erase };
constexpr double DragMetres=0.5,TurnDegrees=15;
constexpr uint64_t RowHeldMs=450,DragEveryMs=66,RepeatFirstMs=350,RepeatMs=90;
constexpr size_t BarSlots=9,CatalogueColumns=4;
// He wants to build from the air, and what keeps him there passes: he gets off his vehicle, gets up again, the scene is over. The view opens by
// itself then. (The older menu came instead before, and it takes the very key he gets off with: tried out 2026-12-26.) Not for ever: for AskMs after
// the key, for BackMs after a job of his own he tried (from the sky he lands first).
struct Wish {
    enum class Step : uint8_t { Open, Wait, Over };
    static constexpr uint64_t AskMs=30000,BackMs=300000,SettleMs=1200;             // settle: off the vehicle he still climbs down for a moment
    uint64_t since=0,kept=0;                                                       // since 0: nothing has kept him
    bool waits() const {return since!=0;}
    void again(uint64_t now){if(since)since=now?now:1;}                            // the key once more: he still wants to
    Step step(bool keeps,uint64_t now,uint64_t most=AskMs);
};
class Hand {
public:
    explicit Hand(std::vector<Item> items,std::vector<std::string> bar={});
    Out step(const Buttons&,const Aim&,const Seen&,uint64_t now);
    // The flight ended, or something else had the buttons: a drag under way is finished, and what is held now counts for nothing next time.
    std::vector<std::string> stop();
    // ---- The bar -------------------------------------------------------------------------------------------------------
    std::string item() const {return slot_<bar_.size()?bar_[slot_]:std::string();}
    const Item* itemOf(const std::string& id) const;
    // Of a card with several looks: which of them is in the hand, and what `put` takes for it (else the card's own id).
    size_t look() const;
    std::string held() const;
    // Which way a piece of scenery stands when it is placed: its front to him, in steps of 15 degrees.
    static int facing(const Aim&);
    static bool once(const std::string& id);static std::string view(const Aim&);   // "X Y Z YAW TILT": where he looks from, and which way
    // The things of the player's own (kits.h, their ids "kit:..."), on the shelf after the first. Deleted there with the delete button, pressed twice: a line "forget ID"; the saved jobs on the last shelf too.
    static constexpr const char* Mine="My things";
    void mine(std::vector<Item> items);
    const std::vector<std::string>& bar() const {return bar_;}
    size_t slot() const {return slot_;}
    void slot(size_t n){if(n<bar_.size())slot_=n;}
    // What is done with the whole job (its ids begin with "do:"): publish, save, a new one, the saved ones. The last shelf. Taking one
    // puts nothing in the hand: the caller asks for it (taken) and does it.
    static constexpr const char* Share="Save and share";
    // Everything the job has (ids "do:see ID"): taking one goes to it and chooses it.
    static constexpr const char* Placed="In this job";
    void share(std::vector<Item> items);
    std::string taken(){return std::exchange(taken_,std::string());}
    // A whole job ("start:...") is placed once: what was in its place before comes back. With Ctrl and Enter (Start, while nothing is made yet) it is
    // begun where he looks and played at once, out of the hand or straight off its card.
    bool whole() const {return item().rfind("start:",0)==0;}
    void placed(){if(!before_.empty())bar_[slot_]=before_;}
    Out begin(const Aim&);
    void hold(const std::string& id);          // to it when it is on the bar, else in the place of what is in the hand
    void lend(const std::string& id);          // what goes with what he does just now (the points of a route); back: what was there is in the hand again, unless he took something else
    void back();
    // ---- The catalogue: shelves of cards, or what the search finds on all of them ----------------------------------------
    bool open() const {return open_;}
    void open(bool on);
    void key(Key);                             // on the controller and on the keyboard
    void type(char32_t);                       // a letter of the search
    void speaks(std::function<std::string(const std::string&)> f){words_=std::move(f);}   // what a line is in the player's language: he searches in that too
    void point(size_t shelf,size_t card);      // the pointer is over this one (npos: none)
    const std::string& search() const {return search_;}
    const std::vector<std::string>& shelves() const {return shelves_;}
    size_t shelf() const {return shelf_;}
    size_t card() const {return card_;}
    std::vector<const Item*> cards() const;
    static constexpr size_t npos=size_t(-1);
    // ---- The settings beside what is chosen, or (nothing chosen) the job's ------------------------------------------------
    size_t row() const {return row_;}
    bool jobOpen() const {return job_;}
    // What the main button does now, and the few buttons that matter now; all of them are on the card (sheets) the last one opens.
    struct Hints { std::string action;bool able=false;std::vector<std::pair<std::string,std::string>> keys; };
    Hints hints(const Aim&,const Seen&,bool pad) const;
    struct Sheet { std::string title;std::vector<std::pair<std::string,std::string>> rows; };
    static std::vector<Sheet> sheets();        // every key of the keyboard and mouse
    bool help() const {return help_;}
    // The same as two or three lines, for the game's own caption where the overlay cannot draw.
    std::string text(const Aim&,const Seen&,bool pad) const;
private:
    std::vector<Item> items_;std::vector<std::string> bar_,shelves_;size_t slot_=0;std::string before_,lent_,lentFor_;std::map<std::string,size_t> look_;
    bool open_=false;size_t shelf_=0,card_=0;std::string search_,taken_,doomed_;std::function<std::string(const std::string&)> words_;   // doomed_: the card whose delete button was pressed once
    size_t row_=0;bool job_=false,help_=false;std::string rowOf_;
    Buttons was_;uint64_t copyAt_=0;   // copyAt_: a controller's copy button went down, and nothing came of it yet
    Buttons held_=all();        // held since before: nothing until let go (the key that starts the flight also ends it)
    static Buttons all();
    bool holding_=false,dragging_=false,floats_=false;Point grabbed_,last_;uint64_t dragAt_=0;   // floats_: what is held hangs in the air and is carried through it
    uint64_t aroundAt_=0;double around_=0;
    struct Repeat { uint64_t since=0,at=0; } turn_,value_,rows_,moveX_,moveY_;
    bool pressed(bool now,bool was,Repeat&,uint64_t t) const;
};
}
