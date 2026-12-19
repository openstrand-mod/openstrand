#pragma once
// Scripted virtual gamepad for unattended tests (see redirect/virtual_pad.h for the proxy side).
// Script text, one step per line, '#' starts a comment:
//   pad <run stamp>            first line: the script belongs to this process only
//   press A 150                hold buttons (A, A+B, ...) for ms, then 200 ms released
//   hold START 1000            hold buttons for ms, no release gap
//   stick 0 1 3000 [buttons]   left stick x,y in [-1,1] for ms, optionally holding buttons
//   look 1 0 500               right stick x,y in [-1,1] for ms
//   wait 2000                  nothing pressed for ms
//   waitui STATE 8000          nothing pressed until the game shows STATE (ui.h: gameplay, paused, menu, cutscene,
//                              loading, a flag name like PauseMenu, page:NAME, '!' negates, '+' all of, '|' any of);
//                              the next step starts as soon as it does. Not there after ms: the script stops and the
//                              mod logs "PAD script FAILED". Needs the mod's ui reader (a waitui without it fails).
//   STEP until COND            a key, hold, stick, look, mouse, point or wait step that ends as soon as COND is true; its MS
//                              is then the most it may take. Not true in that time: the script stops like a waitui and
//                              "PAD script FAILED" names the last value seen. COND (game axes, the porter of this game):
//                                near X Y M         he is less than M metres from X Y (flat)
//                                still MS           he has not moved (height too) for MS: landed, stopped
//                                carried HASH N     he carries N or more of the item (decimal hash)
//                                ui STATE           the game shows STATE (as waitui)
//                              key W 8000 until near 1431 704 2    wait 15000 until still 800
// Buttons: A B X Y START BACK UP DOWN LEFT RIGHT LB RB LS RS LT RT.
// Keyboard and mouse (the proxy feeds them to the game as raw input, with or without the window focus):
//   key W+SHIFT 1500 [mouse DX DY]   hold keys for ms, optionally moving the mouse (counts per second)
//   tap E [150]                hold keys for ms (120), then 200 ms released
//   mouse 400 0 500 [KEYS]     move the mouse at DX,DY counts per second for ms, optionally holding keys
//   click L [150]              hold a mouse button (L R M) for ms (120), then 200 ms released
//   wheel N MS [KEYS]          turn the mouse wheel N notches once (positive: away from the player), then hold
//                              KEYS (or nothing) for ms; the game's selection wheels change page with it
// Keys: A-Z 0-9 F1-F12 SPACE ENTER ESC TAB BACK SHIFT CTRL ALT UP DOWN LEFT RIGHT, or xNN (hex virtual key);
// LMB RMB MMB in a key list hold that mouse button with the keys (key 1+LMB 300 mouse -3000 0).
// While a script holds something the game is told the pointer is in the middle of its window, pushed the way the
// scripted mouse moves: that is what the game's selection wheels read.
//   point X Y MS [KEYS]        the pointer at X,Y (fractions of the window's client area, 0 0 top left, 1 1 bottom
//                              right) for ms, optionally holding keys or mouse buttons. Menus act on the widget under
//                              the pointer (a left click on a cargo page's Confirm button). The proxy presses a
//                              button only after the pointer has rested there 4 frames and keeps the pointer there
//                              4 frames after the step, so one step clicks: point 0.234 0.80 1500 LMB
#include <cstdint>
#include <string>
#include <vector>
namespace mod::pad {
struct Gamepad {uint16_t buttons=0;uint8_t leftTrigger=0,rightTrigger=0;int16_t lx=0,ly=0,rx=0,ry=0;};
constexpr size_t MaxKeys=8;constexpr int MaxMouseSpeed=20000;
constexpr uint16_t PointScale=10000;   // a point step's X and Y in 1/10000 of the client area's width and height
struct Keys {uint8_t vk[MaxKeys]{};uint8_t count=0,mouseButtons=0;int16_t mouseX=0,mouseY=0;int8_t wheel=0;uint8_t wheelStep=0;
    bool point=false;uint16_t pointX=0,pointY=0;};   // wheelStep: which step turned it (Player::sample)   // buttons: 1 L, 2 R, 4 M
struct Cond {enum Kind : uint8_t {None,Near,Still,Carried} kind=None;std::string text;double x=0,y=0,metres=0;uint32_t ms=0,hash=0,count=0;};   // text: as written
struct Step {Gamepad pad;uint32_t ms=0;std::string line;Keys keys;std::string waitUi;Cond until;   // waitUi: the STATE of a waitui step or an `until ui` (ms its timeout)
    bool waits() const {return !waitUi.empty()||until.kind!=Cond::None;}};
constexpr double StillM=.15;                 // moved less than this: standing still
// What the game shows this tick, for an `until` step: nothing where it could not be read.
struct Seen {bool placed=false;double x=0,y=0,z=0;bool cargo=false;uint32_t carried=0;};   // carried: how many of the step's item
// Decides one `until` step from tick to tick (the step number tells a new step from the same one).
class Judge {
    size_t step_=size_t(-1);uint8_t load_=0;bool held_=false;double x_=0,y_=0,z_=0;uint64_t since_=0;
public:
    // True when the condition holds; `value` says what was seen ("3.4 m away at 1434.4,704.0,12.1").
    bool check(const Cond&,size_t step,uint8_t load,const Seen&,uint64_t now,std::string& value);
};
constexpr uint32_t ReleaseGapMs=200,MaxStepMs=120000;constexpr size_t MaxSteps=2000,MaxBytes=32768;
// Throws std::runtime_error naming the line on any malformed or foreign script.
std::vector<Step> parse(const std::string& text,const std::string& stamp);
class Player {
    std::vector<Step> steps_;uint64_t start_=0;bool started_=false,done_=true;size_t index_=0;uint8_t loads_=0;
    std::vector<uint8_t> met_;uint64_t skipped_=0;bool failed_=false;std::string failure_,seen_;
public:
    void load(std::vector<Step> steps){steps_=std::move(steps);started_=false;done_=steps_.empty();index_=0;++loads_;
        met_.assign(steps_.size(),0);skipped_=0;failed_=false;failure_.clear();seen_.clear();}
    void stop(){steps_.clear();done_=true;}
    // Active while a step is running; out is neutral otherwise.
    bool sample(uint64_t now,Gamepad& out,Keys* keys=nullptr);
    // The STATE the script is waiting for at `now` (a waitui step that is running and not met yet), or null.
    const std::string* waiting(uint64_t now);
    // The `until` condition (near, still, carried) of the step running at `now` and not met yet, or null.
    const Cond* awaiting(uint64_t now);
    uint8_t loads() const {return loads_;}
    void saw(std::string value){seen_=std::move(value);}   // the newest value of that condition, for failure()
    // The game shows that STATE, or the condition holds: the step ends and the next one starts at `now`.
    void met(uint64_t now);
    // A waitui or until step ran out: the script stopped there. failure() names the step.
    bool failed() const {return failed_;}
    const std::string& failure() const {return failure_;}
    bool done() const {return done_;}
    size_t index() const {return index_;}
    size_t size() const {return steps_.size();}
};
}
