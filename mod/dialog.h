#pragma once
// The game's own common dialogue (menu page 6; game_offsets.md, "Common dialogue"): a body of text and up to three
// buttons, drawn and driven by the game. The mod's in-game menus are made of it, so they look and handle like the game's.
// Game thread only. A dialogue that is open is closed by the player's answer; the mod does not close it.
#include "discovery.h"
#include "colours.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
namespace mod::dialog {
constexpr unsigned MaxRows=3;
constexpr unsigned NoAnswer=~0u,Dismissed=~0u-1;   // take(): nothing yet; backed out without a row
struct Request {std::u16string body;std::vector<std::u16string> rows;unsigned start=0;std::vector<colours::Span> tints{};};   // rows: 1..MaxRows; start: the row first selected
struct Api {
    std::function<bool()> free;                     // nothing of the game's menus is up and no dialogue waits
    std::function<bool(const Request&)> open;       // false: not opened
    std::function<bool()> showing;                  // this game's dialogue is on the screen
    std::function<unsigned()> take;                 // the row answered since the last call, Dismissed, or NoAnswer
    std::function<void(bool held,uint64_t now)> settle;   // every tick, game thread: held = a key of AnswerKeys is down (Hold::tick); may be empty
    std::function<void()> release;                  // module unload: the player's controls given back at once; may be empty
};
// The player's controls while one of these dialogues is up. show() opens the page without pausing the game, so the
// game's own controls still read the keys: the Esc that backs out of the dialogue is also the pause menu's key, and the
// game opens its pause menu on that key's release (a tap) once the page has gone (live 2026-12-07: the F3 menu's Esc
// opened the pause menu, and P then moved in its list). The game's input lock on player 0's controller (all functions)
// stops that and leaves the dialogue its keys (live: under it Esc closed the dialogue and no pause menu opened). The lock
// is given back only once the dialogue has closed and no answer key has been down for SettleMs: given back while the key
// is still down, its release counts as a new tap (live: the pause menu opened). MaxHeldMs after the close it goes back
// whatever the keys read, so a key that never reads up cannot hold the porter.
constexpr unsigned AnswerKeys[]={0x1b,0x0d,0x20,0x08,0x01,0x02};   // Esc Enter Space Backspace, left and right mouse buttons
struct Lock {std::function<bool()> take;std::function<void()> give;};   // take: false when there is no controller to lock
class Hold {
public:
    static constexpr uint64_t SettleMs=250,MaxHeldMs=5000;
    explicit Hold(Lock lock):lock_(std::move(lock)){}
    void opened();                                   // a dialogue was put up: the controls are locked (once)
    void tick(bool showing,bool held,uint64_t now);  // showing: the dialogue is up; held: an answer key is down
    void release();                                  // given back now
    bool locked() const {return locked_;}
private:
    Lock lock_;bool locked_=false,closed_=false,quiet_=false;uint64_t closedAt_=0,quietSince_=0;
};
// The game's dialogue setting for a number of rows (0 OK, 3 Yes/No, 4 Yes/No/Cancel; 0xff: no such dialogue), and the row
// a button type stands for (the game's types: 1 OK, 2 Yes, 3 No, 4 Cancel). Our labels replace the game's on those rows.
uint8_t setting(size_t rows);
unsigned rowOf(size_t rows,uint8_t type);
Api nativeApi(discovery::Sampler&);
// The game's input lock on player 0's controller, every function (the dialogues' own; other users take an id of theirs).
Lock nativeLock(discovery::Sampler&,uint32_t id);
// The menu resource (DSUIMenuResource) members: CommonDialogueMenuPage and Fact_CommonDialogue_Opened. The Xbox app's build
// has 16 more bytes in its MenuResource base (two members of its own), so every member after it sits 0x10 later there
// (RTTI of both builds; its own simple dialogue call 0x366d640 reads [res+0x228] and [res+0x3d8]).
constexpr uint64_t DlgUp=0x20,DlgRecord=0x30,DlgAnswer=0x88,PageDialog=0x218,FactOpened=0x3c8,XboxPageDialog=0x228,XboxFactOpened=0x3d8;
// How open() puts a filled record on the screen: the direct branch of the game's own show call (0x30f3540) without its
// pause. That call opens the page with PauseGame 1 (0x300d700's fourth argument), so a menu of the mod's froze this
// player's world while the others' went on (live 2026-12-07: time scale 0 while the P page was up). The same steps as
// storydialog_native.cpp. The game's calls are function objects here so a test can stand in for them.
struct Game {
    std::function<bool(uint64_t,void*,size_t)> read;
    std::function<void(uint64_t,const void*,size_t)> write;
    std::function<void(uint64_t,const void*)> copyRecord;                 // 0x30dcaa0(dialogue +0x30, record)
    std::function<uint64_t(uint64_t)> resource;                           // 0x3006410(hub): the menu resource
    std::function<void(uint64_t,uint64_t,uint64_t,uint8_t)> openPage;     // 0x300d700(hub, dialogue, page, pauseGame)
    std::function<uint64_t()> factContext;                                // 0x1b0a700
    std::function<void(uint64_t,uint8_t,uint64_t)> setFact;               // 0x2992f30(the dialogue-opened fact, 1, context)
    uint64_t pageDialog=PageDialog,factOpened=FactOpened;                 // the menu resource's members (above): the running build's
};
void show(const Game&,uint64_t hub,uint64_t dialogue,const void* record);
}
