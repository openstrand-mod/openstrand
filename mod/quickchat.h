#pragma once
// Quick chat in group play (config `quick_chat`, opt-in, needs `chat`; README "Quick chat in group play").
// Holding X (Y is already taken by text chat; X is free in the game's recorded default bindings and in the mod) opens a
// small wheel/list of eight fixed lines on the game's common telop. Moving the mouse or right stick, or pressing 1..8,
// highlights a line; releasing X sends it through the existing chat path (chat.h, server channel) and, over the
// broadcast relay, as a ping-like signal (SignalKind::QuickChat) so it also shows over the sender's head on their name
// tag for BubbleMs (5 s) in the games of the players near who see them. Releasing with nothing picked, pressing Esc, or
// entering a game event/menu cancels without sending.
//
// Everything here except nativeInput() is game-free and tested by quickchat_test.cpp.
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
namespace mod::quickchat {
constexpr unsigned Key=0x58;              // X: free in the supported build's recorded default bindings (Y is text chat)
constexpr size_t Count=8;                 // fixed lines 1..8
constexpr uint64_t BubbleMs=5000;         // shown over the sender's head on the name tag for 5 s
constexpr uint64_t CooldownMs=1000;       // at most one quick-chat send per second locally
constexpr size_t Remembered=256;          // (sender, serial) pairs remembered against repeats
constexpr double MouseDeadzone=24.0;      // accumulated mouse counts from open before locking onto an octant
constexpr double MouseCap=60.0;           // cap on accumulated mouse vector so reversing direction responds at once
constexpr double StickDeadzone=0.35;      // normalized right-stick magnitude in [-1, 1] before picking an octant
inline const char16_t* const Title=u"Quick chat (release X to send, Esc cancels)";
extern const char* const Lines[Count];
const char* line(unsigned oneBased);      // nullptr when out of 1..Count
std::u16string wideLine(unsigned oneBased);
// Maps a 2D vector (+x right, +y up) to clockwise octants 1..8 starting at top (12 o'clock), or 0 inside deadzone / non-finite.
unsigned octant(double dx,double dy,double deadzone);
// The telop body: 8 numbered lines, with `> ` marking `selected` (1..8) and `  ` for the rest.
std::u16string body(unsigned selected);
// Name tag text with an active quick-chat line: "Ann: Ready" (base unchanged when out of range).
std::u16string tagText(const std::u16string& base,unsigned oneBased);

struct Hud {
    std::function<bool(const std::u16string& title,const std::u16string& text)> show;   // false: no HUD now
    std::function<void()> hide;
};
struct Input {
    bool held=false;                      // quick-chat key (X) is held
    bool allowed=false;                   // in the world, no game event, not typing chat, no dialogue up
    bool cancel=false;                    // Escape pressed while open
    unsigned digit=0;                     // 1..8 when a digit key is pressed, 0 otherwise
    double mouseDx=0,mouseDy=0;           // mouse delta since last tick (screen axes: +x right, +y down)
    double stickX=0,stickY=0;             // right stick in [-1, 1] (+x right, +y up)
};
class Wheel {
public:
    Wheel(Hud hud,std::function<void(const std::string&)> log):hud_(std::move(hud)),log_(std::move(log)){}
    // One game-thread tick. Returns 1..Count on release with a picked line, 0 otherwise.
    unsigned tick(uint64_t now,const Input& in);
    void close();                         // hide without sending
    bool open() const {return open_;}
    unsigned selected() const {return selected_;}
    uint64_t sent() const {return sent_;}
private:
    void draw();
    Hud hud_;std::function<void(const std::string&)> log_;
    bool open_=false,waitRelease_=false,sentOnce_=false;
    unsigned selected_=0,drawn_=99;
    double mouseX_=0,mouseY_=0;
    uint64_t lastSent_=0,sent_=0;
};

// Recent quick-chat bubbles of the players near, shown over their heads on their name tags for BubbleMs.
class Bubbles {
public:
    bool take(uint64_t sender,uint32_t serial,unsigned phrase,uint64_t now);
    std::optional<unsigned> active(uint64_t sender,uint64_t now);
    void keep(const std::set<uint64_t>& ids);
    size_t shown(uint64_t now);
private:
    struct Entry { unsigned phrase=0; uint64_t since=0; };
    void expire(uint64_t now);
    std::map<uint64_t,Entry> live_;
    std::deque<std::pair<uint64_t,uint32_t>> seen_;
};

// Native Windows input helpers (mouse raw-input deltas, 1..8/Esc swallowing while open, and XInput right stick).
struct NativeInput {
    std::function<void(bool active)> setActive;
    std::function<void(double& dx,double& dy,unsigned& digit,bool& cancel)> pollMouseAndKeys;
    std::function<void(double& sx,double& sy)> pollStick;
};
NativeInput nativeInput();
}
