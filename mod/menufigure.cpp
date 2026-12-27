// The figure of the cargo menu (menufigure.h). The layout and the idea of hiding the top parts follow Stranded Together
// (TrollTaylor/stranded-together@f3d3242, native/mod/menu_figure.cpp); the code is ours.
#include "menufigure.h"
#include "codepins.h"
#include "gamelayout.h"
#include <algorithm>
#include <cstring>
#include <optional>
#include <stdexcept>
namespace mod::menufigure {
Scene read(const discovery::Sampler& s){
    Scene r;const auto q=[&](uint64_t at,uint64_t& v){v=0;return at&&at<0x800000000000ULL&&s.read(at,&v,8);};
    uint64_t work=0;uint8_t b[Block];
    if(!q(s.base+WorkGlobal,work)||!work||work>=0x800000000000ULL||!s.read(work,b,sizeof b))return r;
    const auto at=[&](uint64_t off,auto& v){std::memcpy(&v,b+off,sizeof v);};
    int32_t kind=0,asked=0,state=0;uint64_t ref=0;at(Kind,kind);at(KindAsked,asked);at(State,state);at(FigureRef,ref);at(Player,r.player);at(Figure,r.figure);
    r.kind=kind;r.asked=asked;r.state=state;
    uint64_t vt=0,flags=0;
    if(!q(r.figure,vt)||vt!=s.base+FigureVtable||ref!=r.figure+RefToEntity||!q(r.figure+game::Entity::Flags,flags))return r;
    r.awake=!(flags&FlagSleeping);r.ok=true;return r;}
bool stands(const Scene& s,uint64_t porter){
    if(!s.ok||!porter||s.player!=porter)return false;
#ifndef MUTANT_MENUFIGURE_PREVIEW
    for(const int k:{s.kind,s.asked})if(k==KindSuit||k==KindCap)return false;
#endif
#ifndef MUTANT_MENUFIGURE_ASLEEP
    return s.state==Wakes||((s.state==FadesIn||s.state==Open)&&s.awake);
#else
    return s.state>=Wakes;
#endif
}
bool Hider::hide(uint64_t figure,const charlooks::PartsApi& a){
    if(!figure||!a.tree||!a.set)return false;
    if(figure_&&figure_!=figure&&!show(a))forget();            // (the old one does not read any more)
    const auto t=a.tree(figure);if(!t||t->parent.empty())return false;
#ifndef MUTANT_MENUFIGURE_OTHER_MODEL
    if(figure_&&t->parent.size()!=count_)return false;         // another model than the one it was hidden on
#endif
    const bool first=!figure_;bool top=false;
    for(size_t i=0;i<t->parent.size();++i){
        if(t->parent[i]>=0)continue;
        top=true;if(!t->shown[i])continue;
        if(!a.set(figure,unsigned(i),false)){figure_=figure;count_=t->parent.size();show(a);return false;}
        if(!first)++again_;
        if(std::find(hidden_.begin(),hidden_.end(),unsigned(i))==hidden_.end())hidden_.push_back(unsigned(i));
        figure_=figure;count_=t->parent.size();}
    return top&&figure_==figure;}
bool Hider::show(const charlooks::PartsApi& a){
    if(!figure_)return true;
    const auto t=a.tree?a.tree(figure_):std::nullopt;
    if(!t||t->parent.size()!=count_)return false;
#ifndef MUTANT_MENUFIGURE_NOT_BACK
    while(!hidden_.empty()){if(!a.set(figure_,hidden_.back(),true))return false;hidden_.pop_back();}
#endif
    forget();return true;}
#ifdef _WIN32
void nativeChecks(discovery::Sampler& s){
    static const codepins::Table pins={
        {"menu scene reader",WorkReader,{0x48,0x8b,0x0d,-1,-1,-1,-1,0x48,0x85,0xc9,0x74,0x05,0xe8}},
        {"menu scene tick",Ticker,{0x40,0x53,0x48,0x83,0xec,0x40,0x48,0x89,0x7c,0x24,0x60,0x48,0x8d,0x99,0xc0,0x09,0x00,0x00,0x48,0x8b,0xf9}},
        {"menu scene state",TickerState,{0x8b,0x4f,0x1c,0x8b,0x90,0x4c,0x04,0x00,0x00,0x0f,0xb6,0x87,0xc8,0x09,0x00,0x00}},
        {"menu scene player",FigurePlayer,{0x48,0x89,0x43,0x50,0x48,0x8b,0x43,0x30}},
        {"menu scene figure",FigureStore,{0x48,0x89,0x4b,0x58,0xe8}},
        {"menu scene kind",OpenKind,{0x0f,0xb6,0x86,0xc8,0x09,0x00,0x00,0x24,0xdf,0x89,0x7e,0x0c,0x0c,0x10,0x89,0x7e,0x08}}};
    static codepins::Once checked;checked.require(s,pins,"cargo menu figure");
    int32_t to=0;if(!s.read(s.base+WorkReader+3,&to,4)||s.base+WorkReader+7+int64_t(to)!=s.base+WorkGlobal)throw std::runtime_error("cargo menu figure: the scene's global is another");}
#endif
}
