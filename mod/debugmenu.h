#pragma once
// Two in-game menus for testing (docs/debug-menu.md).
//
// F3 (Menu): the test-mode switches, on the game's common dialogue (dialog.h). Only where test mode is on, which on a
// group server is the server's rule. The body lists the switches with the selected one marked; the three rows switch
// it, move to the next one and close. The dialogue is opened again after each answer, so the list always shows what is
// in force.
//
// F7 (Panel): the debug menu, config `debug_menu` (off by default) or test mode. A list of categories and their actions,
// drawn on the game's common telop (the caption F1's page uses, help.h) with a status line and a log of what the last
// actions did. Keyboard: arrows choose, Enter runs (or edits an action's numbers), Esc goes back; F7 closes. Pad: press
// both sticks to open and close, the D-pad chooses, A runs, B goes back, LB/RB page. An action is one of:
//  - Command: one line for one of the mod's command files, posted to the shared command path (commands.h), so it runs
//    exactly what a test driver's command file runs;
//  - Toggle: a switch the mod reads every tick (test mode's gauges, the same ones F3 switches);
//  - Press: one of the mod's own keys pressed for the player after the menu closes (the feature's own key path);
//  - not yet: listed with the reason, refused.
// Pure: no game. The mod gives the actions (catalogue), the hooks and the keys; the telop and the keyboard are its.
#include "config.h"
#include "dialog.h"
#include "pad.h"
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>
namespace mod::debugmenu {
constexpr unsigned Key=0x72;            // F3: free in the supported build's recorded default bindings
constexpr uint64_t ReopenMs=3000;       // how long the game may take to be free again after an answer
enum Row:unsigned {RowSwitch=0,RowNext=1,RowClose=2};
struct Item {const char16_t* name;bool* on;};
std::u16string body(const std::vector<Item>&,size_t selected);
class Menu {
public:
    Menu(dialog::Api api,std::vector<Item> items,std::function<void(const std::string&)> log):api_(std::move(api)),items_(std::move(items)),log_(std::move(log)) {}
    // One game-thread tick. pressed: the key went down; allowed: the player is in the world and no game event runs.
    void tick(bool pressed,bool allowed,uint64_t now);
    bool open() const {return open_;}
    size_t selected() const {return selected_;}
    unsigned opens() const {return opens_;}
    unsigned switches() const {return switches_;}
private:
    bool show(unsigned row);
    dialog::Api api_;std::vector<Item> items_;std::function<void(const std::string&)> log_;
    bool open_=false,seen_=false,again_=false;size_t selected_=0;unsigned row_=RowSwitch,opens_=0,switches_=0;uint64_t until_=0;
};

// ---- F7: the debug menu ----
constexpr unsigned PanelKey=0x76;       // F7: not in the recorded default bindings (F8 is), not one of the mod's keys
// XInput buttons. Open and close: both sticks pressed (nothing in the game's pad layout uses the two together).
constexpr uint16_t PadUp=0x1,PadDown=0x2,PadLeft=0x4,PadRight=0x8,PadLeftStick=0x40,PadRightStick=0x80,PadLB=0x100,PadRB=0x200,PadA=0x1000,PadB=0x2000;
constexpr uint16_t PadOpen=PadLeftStick|PadRightStick;
constexpr size_t PageRows=9;            // action rows drawn at once
constexpr size_t LogRows=4;             // log lines drawn (the newest last)
constexpr size_t LogKept=32;            // log lines kept
constexpr uint64_t EchoMs=5000;         // the mod's log lines this long after an action are shown in the menu's log
constexpr uint64_t StatusMs=1000;       // the status line is drawn again at most this often
constexpr uint64_t PressHoldMs=150;     // a Press action holds the key this long unless it says otherwise
// The gate: the config's debug_menu, or test mode (a group server's rule or the player's Settings). Off by default.
bool enabled(const Config&);
enum class Nav:uint8_t {Up,Down,Left,Right,Enter,Back,PageUp,PageDown};
// The pad's keys that went down between two reads, and whether the open chord was completed by this read.
std::vector<Nav> padKeys(uint16_t before,uint16_t now);
bool padChord(uint16_t before,uint16_t now);
// A number an action takes. here 0..2: it starts at this porter's x, y or z (game axes, metres) each time it is edited.
struct Param {std::string name;int64_t min=0,max=0,step=1,value=0;int here=-1;};
// here: game X Y Z (z up). forward: the porter's facing in the ground plane (east, north), unit length when known.
struct Context {bool hereKnown=false;std::array<double,3> here{};bool facingKnown=false;std::array<double,2> forward{};};
enum class Kind:uint8_t {Command,Toggle,Press};
struct Action {
    std::string id;            // "cargo.rain": `puppet.menu run cargo.rain 60` runs it as the menu would
    std::string name;
    Kind kind=Kind::Command;
    std::string file,verb;     // Command: the command file and the verb
    std::vector<Param> params;
    // Command: the words after the verb from the values ("" when they make no command: refused). Default: the values.
    std::function<std::string(const std::vector<int64_t>&,const Context&)> args;
    bool* on=nullptr;          // Toggle
    unsigned vk=0;uint64_t holdMs=PressHoldMs;   // Press
    std::string notYet;        // listed, refused, with this reason
};
struct Category {std::string name;std::vector<Action> actions;};
struct Hooks {
    std::function<std::string(const std::string& file)> ready;                   // "" when its handler runs here, else why not
    std::function<bool(const std::string& file,const std::string& text)> post;  // the shared command path
    std::function<void(unsigned vk,uint64_t holdMs)> press;
    std::function<std::string()> status;
    std::function<Context()> context;
    std::string stamp;                  // this run's stamp, the last word of every command line
};
struct Hud {
    std::function<bool(const std::u16string& title,const std::u16string& body)> show;   // false: no HUD now
    std::function<void()> hide;
};
// What the catalogue needs from the mod: the switches it toggles, the keys it presses, the material hashes known.
struct Facts {
    bool* stamina=nullptr;bool* blood=nullptr;bool* battery=nullptr;
    unsigned materialsKey=0,handoverKey=0x48,passengerKey=0x4a,routeKey=0x4b;
    std::vector<uint32_t> materials;    // testmode::knownHashes()
    bool strandbox=false;               // config strandbox: the job editor's category (jobeditor.h)
    bool jobBoard=false;                // config jobs: the job board's category (jobboard.h)
};
std::vector<Category> catalogue(const Facts&);
class Panel {
public:
    Panel(std::vector<Category> categories,Hooks hooks,Hud hud,std::function<void(const std::string&)> log);
    void open(uint64_t now);
    void close();
    bool isOpen() const {return open_;}
    void key(Nav,uint64_t now);
    // One game-thread tick: closes when not allowed (a game event, a menu of the game), draws when something changed.
    void tick(bool allowed,uint64_t now);
    // `puppet.menu run ID V...`: the action with these values, as if chosen and run; the log line it wrote.
    std::string run(const std::string& id,const std::vector<int64_t>& values,uint64_t now);
    void heard(const std::string& line,uint64_t now);   // a line of the mod's log; shown when an action just ran
    void note(const std::string& line);                 // a line for the menu's log only
    std::u16string title() const;
    std::u16string body() const;
    unsigned level() const {return level_;}            // 0 categories, 1 actions, 2 an action's numbers
    size_t category() const {return cat_;}
    size_t action() const {return act_;}
    size_t param() const {return par_;}
    const Action* selected() const;
    const std::deque<std::string>& history() const {return log_;}
    unsigned runs() const {return runs_;}
    unsigned refused() const {return refused_;}
    unsigned draws() const {return draws_;}
    const std::vector<Category>& categories() const {return cats_;}
private:
    std::string execute(Action&,uint64_t now);
    void add(const std::string&);
    void draw(uint64_t now);
    std::vector<Category> cats_;Hooks hooks_;Hud hud_;std::function<void(const std::string&)> out_;
    bool open_=false,dirty_=false;unsigned level_=0;size_t cat_=0,act_=0,par_=0;
    std::deque<std::string> log_;uint64_t lastRun_=0,drawnAt_=0;std::u16string shown_;std::string status_;
    unsigned runs_=0,refused_=0,draws_=0;
};
// `puppet.menu` (lab): "open", "close", "key up|down|left|right|enter|back|pgup|pgdn", "run ID [V...]", each with the
// run's stamp. The menu then does what those keys or that choice do.
struct Scripted {enum class Kind:uint8_t {None,Open,Close,Key,Run} kind=Kind::None;Nav key=Nav::Up;std::string id;std::vector<int64_t> values;};
Scripted parseScripted(const std::string& text,const std::string& stamp);
bool nativeGamepad(pad::Gamepad&);        // the same pad whole: buttons, triggers and sticks; false without one
uint16_t nativePad();                   // the real pad's buttons now (player 1, focused window only); 0 without one
std::u16string wide(const std::string&);   // ASCII and UTF-8 for the telop; control characters dropped
}
