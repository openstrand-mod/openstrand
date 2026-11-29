#pragma once
// Controller navigation for the launcher: what a game pad does on every page, popup and message box. Portable and
// window-free: the Windows side (padnav_win.h and main.cpp) reads XInput, lists the controls on screen and carries
// out the `Action` this code chooses; padnav_test.cpp runs the rest without a window. Mutants: MUTANT_PADNAV_*.
// See ../docs/reference/features/launcher-controller.md.
//
//   Mapper   pad state (XInput buttons and left stick) -> `Intent`s, with the repeat timing of a held direction
//   moveFocus the control a direction leads to, from the controls' rectangles
//   decide   an `Intent` at a `Scene` (page, popup, message box, on-screen keyboard) on a kind of control -> `Action`
//   Osk      the on-screen keyboard: its keys and what each does to the text
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace launcher::padnav {

// XInput's button bits (XINPUT_GAMEPAD_*), repeated here so the core needs no Windows header.
namespace xi {
inline constexpr uint16_t DpadUp=0x0001,DpadDown=0x0002,DpadLeft=0x0004,DpadRight=0x0008,Start=0x0010,Select=0x0020,
    LB=0x0100,RB=0x0200,A=0x1000,B=0x2000,X=0x4000,Y=0x8000;
}

struct Pad {
    bool connected=false;
    uint16_t buttons=0;
    int16_t lx=0,ly=0;   // left stick, XInput's range; ly is positive upwards
};

enum class Intent {None,Up,Down,Left,Right,Activate,Back,PrevPage,NextPage,Start,Erase,Space};
inline bool isDirection(Intent i){return i==Intent::Up||i==Intent::Down||i==Intent::Left||i==Intent::Right;}

struct Timing {
    uint32_t firstMs=400;    // a held direction moves again after this
    uint32_t repeatMs=110;   // and then this often
    int16_t engage=16000;    // the stick counts as pushed from this far (about half of its range)...
    int16_t release=8000;    // ...until it is back inside this
};

// Turns pad states, polled whenever the caller likes, into intents. Directions (D-pad first, else the left stick's
// stronger axis) fire at once, again after `firstMs` and then every `repeatMs`; buttons fire once when pressed.
// After reset() (the launcher came to the front, a pad was plugged in) whatever is already held is ignored until it
// is let go, so a press that began in the game or on another window does nothing here.
class Mapper {
public:
    explicit Mapper(Timing t={}):t_(t){}
    void reset(){fresh_=true;dir_=Intent::None;prev_=0;ignoring_=false;}
    std::vector<Intent> poll(uint32_t nowMs,const Pad& pad);
    Intent held() const {return dir_;}
private:
    Timing t_;
    bool fresh_=true,ignoring_=false;
    Intent dir_=Intent::None;
    uint32_t next_=0;
    uint16_t prev_=0;
};

// The pages' order is the tab order; LB and RB step through it and wrap round.
int pageStep(int page,int delta,int count);

// Where the focus can go: the screen rectangles of the controls that can take it.
struct Rect {int left=0,top=0,right=0,bottom=0;};
// The control a direction leads to from `current`: those whose centre lies that way, the ones that overlap the
// current control across the movement first, then the nearest. `current` itself when nothing lies that way (the focus
// never leaves the page). `current` -1 or a non-direction: -1.
int moveFocus(const std::vector<Rect>& items,int current,Intent direction);
// The control to start from on a page: the top one, the left one of them first. -1 for an empty page.
int firstFocus(const std::vector<Rect>& items);
// Where the focus goes when the control that had it is gone for now (disabled while a job runs, hidden): the control whose
// centre is nearest to where that one was. -1 for an empty page.
int focusAfterLoss(const std::vector<Rect>& items,const Rect& lost);

// What kind of control has the focus, and (for a list or a read-only text) whether it is at its first or last line.
// JoinList is a list whose entries are joined with A: the Play page's hosts and its public servers.
enum class Widget {Button,Toggle,Edit,List,JoinList,Combo,ComboOpen,Text};
struct Edge {bool first=false,last=false;};
// Where the pad is used: a page of the launcher, a popup the launcher opened, a message box, the on-screen keyboard.
enum class Scene {Main,Popup,Dialog,Keyboard};

struct Action {
    enum class Kind {
        None,
        Focus,                       // move the focus: `direction`
        Click,                       // press the button, tick the box, choose the radio button, press a key
        TypeInto,                    // open the on-screen keyboard for this text field
        ListUp,ListDown,ListChoose,  // move the list's selection; choose (a JoinList: the Play page joins that entry)
        ScrollUp,ScrollDown,         // read-only text
        ComboPrev,ComboNext,ComboOpen,ComboKeyUp,ComboKeyDown,ComboAccept,ComboCancel,
        Close,                       // the popup, message box or keyboard closes without choosing (Esc)
        ShowPlay,                    // back to the Play page
        Page,                        // the page `delta` away
        PressPlay,                   // the Play page's main button (Host, Join, Play solo or Open lobby)
        KeyErase,KeySpace,KeyDone,KeyShift
    };
    Kind kind=Kind::None;
    Intent direction=Intent::None;
    int delta=0;
    bool operator==(const Action& o) const {return kind==o.kind&&direction==o.direction&&delta==o.delta;}
};
// `page` is the launcher's current page (0 is Play): only the Main scene reads it.
Action decide(Scene scene,Widget widget,Edge edge,Intent intent,int page);

// The on-screen keyboard. `layout()` gives its rows of keys; the window shows them as buttons the pad moves over like
// any others, and `press` does what a key does. Text is UTF-8; the limit counts characters. A numeric field gets
// digits only.
struct Key {
    enum class Kind {Char,Shift,Space,Backspace,Clear,Paste,Done,Cancel};
    Kind kind=Kind::Char;
    std::string label;
    char ch=0;
};
class Osk {
public:
    Osk(std::string text,size_t maxChars,bool numeric):text_(std::move(text)),max_(maxChars),numeric_(numeric){}
    std::vector<std::vector<Key>> layout() const;
    void press(const Key& key,const std::string& clipboard="");
    void backspace();
    void space();
    void toggleShift(){if(!numeric_)shift_=!shift_;}
    const std::string& text() const {return text_;}
    bool shift() const {return shift_;}
    bool done() const {return done_;}
    bool cancelled() const {return cancelled_;}
    void accept(){done_=true;}
    void cancel(){cancelled_=true;}
private:
    void add(const std::string& chars);
    std::string text_;
    size_t max_;
    bool numeric_,shift_=false,done_=false,cancelled_=false;
};
size_t characters(const std::string& utf8);

}
