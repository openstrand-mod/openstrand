#pragma once
// The figure of the cargo menu (docs/design/character-choice.md 3.8, "Cargo menu figure"): the game shows a second Sam in its menus
// about cargo, a DSPlayerAKukanEntity that stands in a room of its own (the "subspace") and is awake only while such a menu is open. The
// backpack, the pod, the boots and the cases there are entities of their own on his skeleton. A player who sees themself as
// another character gets that character there too: a second body (charbody.h), without copies of the gear, takes the figure's
// place and pose, and only the figure's own meshes are hidden, through the top parts of its model (every other part is drawn only while
// the part above it is), so what the menu does with the gear and the cases stays the game's.
//
// This file is the pure part: the menu's work object as read, whether the figure stands (stands), and the hiding with its way back
// (Hider). The route and its evidence are Stranded Together's (TrollTaylor/stranded-together@f3d3242, docs/real-partner-body.md
// section 15, native/mod/menu_figure.cpp), used as a reference; the code is ours.
#include "charlooks.h"
#include "discovery.h"
#include <cstdint>
#include <vector>
namespace mod::menufigure {
// ---- Game layout (build 13300582) ---------------------------------------------------------------------------------------
// The work object of the scene (a global pointer), ticked by 0x26c19b0 under its lock: +8 the kind of menu in force, +c the kind asked
// for, +14 the state, +30 a reference to the figure (its address + 0x20), +50 the player it serves, +58 the figure.
constexpr uint64_t WorkGlobal=0x7be79b0,WorkReader=0x26b5989,Ticker=0x26c19b0,TickerState=0x26c19de,OpenKind=0x26b5253,
    FigurePlayer=0x26acc1c,FigureStore=0x26acc2f,FigureVtable=game::DSPlayerAKukanEntity::Vtable;
constexpr uint64_t Kind=0x08,KindAsked=0x0c,State=0x14,FigureRef=0x30,Player=0x50,Figure=0x58,Block=0x60,RefToEntity=0x20;
constexpr uint64_t FlagSleeping=uint64_t(1)<<8;
// The states: 0 no player, 1 the figure is made, 2 nothing is open (the figure sleeps), 3 it is placed and woken, 4 the menu fades
// in, 5 open, 6 it closes, 7 cleaning up.
constexpr int Wakes=3,FadesIn=4,Open=5;
// The private room's previews: what is chosen there is Sam's own suit and cap, so Sam wears it.
constexpr int KindSuit=6,KindCap=7;
struct Scene {
    bool ok=false;                       // the work object and the figure check out
    int state=0,kind=0,asked=0;
    uint64_t player=0,figure=0;          // the player entity it serves, the figure
    bool awake=false;
};
Scene read(const discovery::Sampler&);
// The figure is in the picture and is this player's: the menu opens or is open, and it is no preview of his own clothes.
bool stands(const Scene&,uint64_t porter);

// ---- Hiding the figure's own meshes ------------------------------------------------------------------------------------------
class Hider {
public:
    // Every top part that is drawn goes, and its number is kept; called again it takes away what the game has shown since. False:
    // the parts do not read or do not take it, and what was changed is put back.
    bool hide(uint64_t figure,const charlooks::PartsApi&);
    // What was hidden is drawn again. False: it could not be put back yet (it is kept and tried again).
    bool show(const charlooks::PartsApi&);
    void forget(){figure_=0;hidden_.clear();count_=0;}   // a new world: the figure is gone with the old one
    uint64_t figure() const {return figure_;}
    size_t hidden() const {return hidden_.size();}
    unsigned again() const {return again_;}               // parts the game showed while they were hidden
private:
    uint64_t figure_=0;size_t count_=0;std::vector<unsigned> hidden_;unsigned again_=0;
};
#ifdef _WIN32
void nativeChecks(discovery::Sampler&);                   // the code the layout was read from (throws when it differs)
#endif
}
