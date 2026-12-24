#pragma once
// The light of a job: night, the red of an alarm, the gold of an evening (docs/design/looks.md). The game keeps one light in its open world, whatever its clock says
// (skykinds.h). But it lays effects over the picture of the world, for its fades, its pain and its scenes: a list of them, each with a weight and with settings of the
// picture (ScreenEffectSystem, game_offsets.md "The picture of the world"). One more in that list is ours: how much darker or brighter the world is, and what colour lies
// over it. The game's own signs, its texts and this mod's cards are drawn afterwards and keep their colours.
// The game keeps the effect's address in its list for as long as it runs, so the effect and its settings stand in memory that stays when this module goes; with the
// weight 0 the game passes over it, and when the module goes its place in the list is told to wait: from then on nothing of the module is asked any more.
#include "codepins.h"
#include "discovery.h"
#include "lightkinds.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
namespace mod::worldlight {
using Light=lightkinds::Light;                                    // the game's own is the one that does nothing
bool same(const Light&,const Light&);                             // the same to the eye
Light between(const Light& a,const Light& b,double t);           // t 0: a, 1: b
// From the light there is to the next one, over some seconds. The game's own light is the one that does nothing.
class Fade {
public:
    void to(const Light&,uint64_t us,double seconds);
    Light at(uint64_t us) const;
    bool own(uint64_t us) const {return same(at(us),Light{});}      // nothing of any light is left: the world as the game shows it
private:
    Light from_,to_;uint64_t since_=0;double seconds_=0;
};
// What the game reads of an effect: a ScreenEffectResource, its PostProcessSettingsResource, and of that the exposure and the vignette (reflected members, build 13300582).
constexpr int32_t Waits=0;                                       // an entry the game neither shows nor asks
constexpr size_t EffectSettings=0x20,EffectWeight=0x28,EffectPriority=0x2c,Counted=0x18,SetVignette=0x48,SetExposure=0x50;
constexpr size_t ExpStops=0x58,ExpOnlyAdds=0x68,VigInner=0x20,VigOuter=0x24,VigOver=0x28,VigColour=0x30;
// The colour of the picture's edge covers it wholly beyond the outer radius and not at all within the inner one, evenly from the one to the other (a smoothstep; live 2026-12-25; its
// Intensity changes nothing). With radii as far apart as this it is the same all over the picture: `evenly` says where between them the picture lies for a part of 0 to 1.
constexpr float Far=1000;
float evenly(float part);
struct alignas(16) Memory { alignas(16) uint8_t effect[0x30];alignas(16) uint8_t settings[0x80];alignas(16) uint8_t exposure[0x80];alignas(16) uint8_t vignette[0x40]; };
constexpr size_t Asked=32;                                       // more places than the game's own table of functions has
void lay(Memory&,const void* const* table);                      // once: which refers to which, and the numbers a new one of each has in the game
void set(Memory&,const Light&);                                  // the light it has from the next frame on
// The list: its slot's effect, what it does (-1 free, 0 waits, 1 shows).
constexpr uint64_t SystemSlot=0x7bc7e08,Add=0x23d0a70,Play=0x23d97d0,ListCount=0x10,ListAt=0x18,Entry=0x28,EntryState=0x10;
const codepins::Table& pins();
struct Api {
    std::function<uint64_t()> system;                            // 0: there is none yet
    std::function<int(uint64_t system,const void* effect)> add;  // its place in the list, for every view
    std::function<void(uint64_t system,int place)> play;         // from now on, without an end
};
Api nativeApi(const discovery::Sampler&);                        // throws with why not
// Our effect in the game's list. The game asks it for its weight in every frame, and that is when the light is worked out: a fade is as smooth as the picture.
class Screen {
public:
    Screen(const discovery::Sampler& s,Api a):s_(&s),api_(std::move(a)){}
    bool show(const Light&,double seconds,uint64_t us);          // false: there is no list yet. The game's own light (Light{}) fades it out
    bool listed() const {return place().has_value();}
    // In every tick while there is a light: the game may have made its list anew (the title, another world). false: there is no list yet.
    bool keep(uint64_t us);
    using Write=std::function<bool(uint64_t,const void*,size_t)>;
    void leave(const Write&);                                     // this module goes
    unsigned added=0;
private:
    std::optional<int> place(uint64_t* entry=nullptr) const;     // where our effect is in the list there is now, and its address there
    bool put();
    const discovery::Sampler* s_;Api api_;
};
Light now();                                                     // the one that is shown in this moment
}
