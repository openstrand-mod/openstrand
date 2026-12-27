#pragma once
// Decision dialogs from the game's own common dialogue (docs/reference/features/group-orders.md "Dialogs"). The dialogue opens
// unpaused with a title (the game's text markup is fine) and two to four buttons in one row (LEFT/RIGHT, ENTER). The game's
// OnDecide hands the focused button to the mod; backing out of it (or anything else closing it) is "later". The core here is
// game-free: the callers say every tick what they want shown (wants), the Port opens, reads and closes the game's dialogue.
// Nothing opens during a cutscene, a loading screen, Game Over, a pause or another menu (it waits instead, in order), only one
// dialogue is up at a time, and the game's two handler slots (storydialog_native.cpp) are put back whenever it has closed.
// Opened unpaused, the game's own controls still read the keys: the Esc that backs out of one is also the pause menu's key
// (dialog.h Hold), so the player's controls are locked from the open until it has closed and its keys are up (settle).
#include "dialog.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
namespace mod::storydialog {
constexpr size_t MinRows=2,MaxRows=4;
constexpr uint64_t RetitleMs=1000;      // the countdown in the title is rewritten at most once a second
constexpr uint64_t NeverOpenedMs=3000;  // the game did not make the dialogue its current menu: it is put away
constexpr uint64_t RetryMs=2000;        // after a refusal (the game's UI was busy) or a dialogue that never opened
struct Want {
    std::string id;                  // one dialogue per id; the caller's, stable while the question stands
    std::string title;               // may change while it is open (a countdown)
    std::vector<std::string> rows;   // 2..4 buttons, in order; the game focuses the LAST one on open (live dd1): put the safe answer last
    uint64_t deadline=0;             // absolute ms: at it the dialogue closes and the outcome is Timeout; 0 none
    bool overMenu=false;             // may open while a terminal menu is up (never proven live: falls back to waiting)
    int priority=0;                  // higher first; the same priority in the order given
};
// What the game shows now (the caller fills it from mod::ui::State).
struct Env {
    bool known=false,loading=false,cutscene=false,gameOver=false,paused=false,menu=false,pageUp=false,busy=false;
};
// What the game's dialogue says now.
struct Seen {bool up=false,current=false;int chosen=-1;bool cancelled=false;};
class Port {
public:
    virtual ~Port()=default;
    virtual std::string open(const std::vector<std::u16string>& rows,const std::u16string& title,bool overMenu)=0;   // "" or why not; overMenu: a terminal menu is up
    virtual bool retitle(const std::u16string& title)=0;                                              // best effort
    virtual void close()=0;                                                                           // the menu is quit
    virtual void restore()=0;                                                                         // the handler slots go back (idempotent)
    virtual Seen seen()=0;
    // The game's input lock on the player's controls (dialog.h Lock): false when there is none to take. A port without one
    // leaves the controls alone.
    virtual bool lockControls(){return false;}
    virtual void unlockControls(){}
};
enum class Outcome:uint8_t {Row,Later,Timeout};
struct Result {std::string id;Outcome outcome=Outcome::Later;int row=-1;};
std::u16string wide(const std::string& utf8);
// Whether a dialogue may open on this screen.
bool mayOpen(const Env&,bool overMenu);
class Dialogs {
public:
    Dialogs()=default;
    Dialogs(const Dialogs&)=delete;Dialogs& operator=(const Dialogs&)=delete;   // the hold calls back into this object
    // One tick: what is wanted now (a want that is gone closes its dialogue), the screen, the game's dialogue. The answers.
    std::vector<Result> step(uint64_t now,const std::vector<Want>& wants,const Env&,Port&);
    // Every tick while a port exists (also once nothing is wanted any more): the controls locked at an open are given back
    // once the dialogue has closed and no answer key (held: one of dialog::AnswerKeys is down) has been down for a while.
    void settle(Port&,bool held,uint64_t now);
    bool holding() const {return hold_.locked();}
    // Module unload: the dialogue is closed if it is up, the slots go back, the controls are given back.
    void shutdown(Port&);
    bool up() const {return active_;}
    // The title and the buttons in the player's language, as they go to the game. None: as they are.
    std::function<std::u16string(const std::u16string&)> words;
    const std::string& activeId() const {return id_;}
    std::vector<std::string> takeLog(){auto o=std::move(log_);log_.clear();return o;}
private:
    std::u16string said(const std::string& english) const;
    void finish(Port&,const char* why);
    bool active_=false,closing_=false,seenCurrent_=false,overMenuFailed_=false;
    std::string id_,shown_;uint64_t openedAt_=0,retitled_=0,retryAt_=0,deadline_=0;bool over_=false;
    std::vector<std::string> log_;
    Port* port_=nullptr;   // the port of the last call, for the hold's lock
    dialog::Hold hold_{dialog::Lock{[this]{return port_&&port_->lockControls();},[this]{if(port_)port_->unlockControls();}}};
};
}
