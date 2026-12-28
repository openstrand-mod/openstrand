#pragma once
// The keys, the mouse and the controller while a card of the overlay has them (the group's menu, a question): taken from the game as long as the card
// is up, and given back once nothing is pressed any more, so that what closes the card does nothing in the game.
#include "chat.h"
#include "dialog.h"
#include "keytaps.h"
#include "spectate.h"
#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>
namespace mod::cardhands {
enum class Press : uint8_t { Up,Down,Left,Right,PageUp,PageDown,Enter,Back,More,Third,Digit };
struct One { Press is=Press::Enter;bool pad=false;unsigned digit=0; };                       // digit: 1 to 9
struct Did { std::vector<One> keys;bool click=false,pointed=false,pad=false;float x=0,y=0; };   // click: with the pointer at x, y; pointed: the pointer came up or moved; pad: something of a controller was pressed
class Hands {
public:
    Hands();                                                                                  // the game's window and its mouse
    using Picture=std::function<std::pair<unsigned,unsigned>()>;                              // how large the picture is (overlay::size)
    Hands(chat::Keyboard keys,spectate::InputGate mouse,Picture picture={}):keyboard_(std::move(keys)),mouse_(std::move(mouse)),picture_(std::move(picture)){}
    void lock(dialog::Lock l){if(!controls_)controls_.emplace(std::move(l));}                 // the game's own lock on the player's controls
    bool locks() const {return controls_.has_value();}
    void hold(bool on,bool typing=false);                                                     // typing: somebody else has the keyboard now and keeps it
    bool held() const {return held_;}
    void frame();                                                                             // every frame: the pointer goes with the mouse, however seldom the mod looks
    Did look(uint16_t pad,const std::function<bool(unsigned)>& down);                         // every tick, held or not
    void settle(uint16_t pad,const std::function<bool(unsigned)>& down,uint64_t now);         // every tick, after it
    void release();                                                                           // the module goes
    bool cursor() const {return cursor_;}
    float x() const {return x_.load();}
    float y() const {return y_.load();}
private:
    chat::Keyboard keyboard_;spectate::InputGate mouse_;Picture picture_;std::optional<dialog::Hold> controls_;keytaps::Reader taps_;
    bool held_=false,fresh_=false,click_=false,cursor_=false;uint16_t pad_=0;float seenX_=-1,seenY_=-1;
    std::atomic<bool> holds_{false},moved_{false};std::atomic<int> wheel_{0};std::atomic<float> x_{0},y_{0};
};
}
