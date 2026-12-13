#pragma once
// The game's own screen fade over an automatic move of this game's Sam (docs/reference/features/cutscene-follow.md "The fade").
// The fade is the one the game's mission scripts call: the UI node graph bindings FadeOutScreen and FadeInScreen (game::ScreenFade) on the
// UI hub's fade object, its state (0 none, 1 fading out, 2 black, 3 fading in) through game::ScreenFade::State. Nothing is drawn by the mod. Every address is pinned by its bytes; a failed pin turns off only the fade (the moves go
// on without it), with its reason.
//
// Cover is the rule (pure, with the game's side given as Ops): the screen is cut to black right before the move, faded in
// HoldMs later, and never left black: while the player view the fade in needs is down the fade in waits (it is never called without
// it), a fade in that did not take is asked again, and a game that takes the fade over ends the cover. The addresses, the byte
// checks and the hold come from Stranded Together (TrollTaylor/stranded-together@781ee2a, native/mod/move_fade.cpp), re-made on this
// mod's pins and tests (CREDITS.md).
#include "codepins.h"
#include "discovery.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
namespace mod::movefade {
constexpr double HoldMs=700;          // black this long after the move (the new place streams its first frames), then the fade in
constexpr double WaitLogMs=10000;     // the fade in has waited this long for the player view: said once in the log, the wait goes on
constexpr double RetryMs=500;         // a fade in that did not take is asked again this often
constexpr unsigned RetryMax=6;        // ... at most this many times
constexpr double SettleMs=10000;      // a fade in that is still "fading in" this long after it was taken is asked again, once; then reported
// The fade's state as the game reports it; -1 unreadable.
constexpr int None=0,FadingOut=1,Black=2,FadingIn=3;
struct Ops {
    std::function<bool()> objectUp;    // the UI's fade object is up
    std::function<bool()> viewUp;      // player 0's view, which the fade draws on, is up
    std::function<int()> state;        // None, FadingOut, Black, FadingIn, or -1
    std::function<bool()> fadeOut;     // FadeOutScreen(Black, Immediately)
    std::function<bool()> fadeIn;      // FadeInScreen(Black, Middle)
};
class Cover {
public:
    // Right before an automatic move: the screen cut to black. Says (in `log`) what happened; true when a cover runs now. Nothing
    // when the game's own fade runs or the UI is not up; a cover that runs is extended, not stacked.
    bool start(double nowMs,const char* why,const Ops&,std::string& log);
    // Every tick: the fade in once the hold is over. Returns a log line or "".
    std::string tick(double nowMs,const Ops&);
    bool active() const {return on_;}
    // After the fade in was taken the cover watches the state come back to none (a move streams a scene in and the game may stall for seconds, so
    // the fade can finish late): settling() is true until it does, the game takes the fade over, or the report said it did not settle.
    bool settling() const {return settle_;}
    unsigned covers() const {return n_;}
private:
    bool on_=false,settle_=false,waitSaid_=false;unsigned settleCalls_=0;double settleAt_=0;double outAt_=0,inAt_=0,nextTry_=0;unsigned tries_=0,n_=0;const char* why_="";
};
// The pins and the rip checks of the fade's code. verify: "" when every byte and every call or global the fade reads is this
// build's, else the first mismatch; the first call of a session proves them.
const codepins::Table& pins();
std::string verify(const discovery::Sampler&);
// The game's side for the Windows build (throws elsewhere or when verify fails). Reads go through the sampler first: the player list
// is walked here before the fade in is called, since the game's code dereferences it unchecked.
Ops nativeOps(const discovery::Sampler&);
// The code sites the rip checks read: a call, a jump or a global's load whose target is part of the pinned build (verify).
constexpr uint64_t BindingsFadeOut=0x3015418,BindingsFadeOutName=0x3015439,BindingsFadeIn=0x3015445,BindingsFadeInName=0x3015466,
    NameFadeOut=0x3e419c0,NameFadeIn=0x3e41978,ObjectGlobalLoad=0x3012469,JumpOutThunk=0x2fff250,JumpInThunk=0x2fff0c0,FadeObjectLoad=0x3012494;
constexpr unsigned CallAt=0x1a,JumpAt=0x3d,ListLoadAt=0x17,LookupCallAt=0x26;   // in the two bindings and the two bodies
}
