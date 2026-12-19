#include "movefade.h"
#include "codepins.h"
#include <cstdio>
#include "gamelayout.h"
#include <stdexcept>
namespace mod::movefade {
namespace {
// The player manager's list the fade's lookup walks (game::PlayerManager: Players the entries, Count their number, an entry's
// Player::Number) and the member of player 0 the fade reads (PlayerGame::View), walked here with guarded reads before any call.
constexpr int PlayersMax=256;
[[maybe_unused]] bool pointerLike(uint64_t p){return p>=0x10000&&p<0x0000800000000000ull;}
template<class T> bool rd(const discovery::Sampler& s,uint64_t at,T& out){return at&&s.read(at,&out,sizeof out);}
namespace G=game::ScreenFade;
const std::vector<Rip> Rips={
    {BindingsFadeOut,3,7,G::FadeOut,"the bindings' registration names FadeOutScreen's function"},
    {BindingsFadeOutName,3,7,NameFadeOut,"... with the name FadeOutScreen"},
    {BindingsFadeIn,3,7,G::FadeIn,"the bindings' registration names FadeInScreen's function"},
    {BindingsFadeInName,3,7,NameFadeIn,"... with the name FadeInScreen"},
    {G::FadeOut+CallAt,1,5,G::ObjectGetter,"FadeOutScreen gets the fade object by its getter"},
    {G::FadeIn+CallAt,1,5,G::ObjectGetter,"FadeInScreen gets the fade object by its getter"},
    {ObjectGlobalLoad,3,7,game::UIHub::Slot,"the getter reads the UI hub"},
    {G::FadeOut+JumpAt,1,5,JumpOutThunk,"FadeOutScreen jumps to its thunk"},
    {JumpOutThunk,1,5,G::OutBody,"... which jumps to the fade out"},
    {G::FadeIn+JumpAt,1,5,JumpInThunk,"FadeInScreen jumps to its thunk"},
    {JumpInThunk,1,5,G::InBody,"... which jumps to the fade in"},
    {G::OutBody+ListLoadAt,3,7,game::PlayerManager::Slot,"the fade out reads the player manager"},
    {G::OutBody+LookupCallAt,1,5,game::PlayerManager::NumberLookup,"the fade out calls the player-number lookup"},
    {G::InBody+ListLoadAt,3,7,game::PlayerManager::Slot,"the fade in reads the player manager"},
    {G::InBody+LookupCallAt,1,5,game::PlayerManager::NumberLookup,"the fade in calls the player-number lookup"},
};
// The Xbox app's build: the same registration, the getter of the UI hub called by both bindings, the bindings' jumps straight to the
// bodies (each thunk still jumps to its body), the bodies' load of the player manager (the lookup is inlined there: its members are in
// the bodies' own pin bytes).
const std::vector<Rip> XboxRips={
    {BindingsFadeOut,3,7,G::FadeOut,"the bindings' registration names FadeOutScreen's function"},
    {BindingsFadeOutName,3,7,NameFadeOut,"... with the name FadeOutScreen"},
    {BindingsFadeIn,3,7,G::FadeIn,"the bindings' registration names FadeInScreen's function"},
    {BindingsFadeInName,3,7,NameFadeIn,"... with the name FadeInScreen"},
    {G::FadeOut+CallAt,1,5,game::UIHub::Getter,"FadeOutScreen gets the UI hub by its getter"},
    {G::FadeIn+CallAt,1,5,game::UIHub::Getter,"FadeInScreen gets the UI hub by its getter"},
    {HubGetterLoad,3,7,game::UIHub::Slot,"the getter reads the UI hub"},
    {G::FadeOut+JumpAt,1,5,G::OutBody,"FadeOutScreen jumps to the fade out"},
    {JumpOutThunk,1,5,G::OutBody,"the fade out's thunk jumps to it"},
    {G::FadeIn+JumpAt,1,5,G::InBody,"FadeInScreen jumps to the fade in"},
    {JumpInThunk,1,5,G::InBody,"the fade in's thunk jumps to it"},
    {G::OutBody+ListLoadAt,3,7,game::PlayerManager::Slot,"the fade out reads the player manager"},
    {G::InBody+ListLoadAt,3,7,game::PlayerManager::Slot,"the fade in reads the player manager"},
};
std::string ripCheck(const discovery::Sampler& s){
    // decoded where the instruction is in the running build (codepins.h reaches): a mapped build moves the displacement
#ifndef MUTANT_MOVEFADE_XBOX_STEAM_RIPS
    const auto& list=rips(codepins::buildName(s));
#else
    const auto& list=rips("");
#endif
    for(const auto& r:list)if(auto why=codepins::reaches(s,r.name,r.insn,r.relOff,r.len,r.want);!why.empty())return why;
    return {};
}
}
const std::vector<Rip>& rips(const std::string& build){return build=="xbox"?XboxRips:Rips;}

// ---- the rule
bool Cover::start(double now,const char* why,const Ops& o,std::string& log){
#ifndef MUTANT_MOVEFADE_STACK
    if(on_){inAt_=now+HoldMs;log="the cover of "+std::string(why_)+" goes on ("+why+")";return true;}   // extended, not stacked
#endif
    if(!o.objectUp||!o.viewUp||!o.state||!o.fadeOut){log="no fade here";return false;}
    if(!o.objectUp()){log="the UI's fade object is not up";return false;}
    if(!o.viewUp()){log="the player view the fade draws on is not up";return false;}
    const int st=o.state();
#ifndef MUTANT_MOVEFADE_OWN
    if(st!=None){log="the game's own fade runs (state "+std::to_string(st)+")";return false;}
#endif
    if(!o.fadeOut()){log="FadeOutScreen could not be called";return false;}
    const int after=o.state();
    on_=after==FadingOut||after==Black;settle_=false;
    outAt_=now;inAt_=now+HoldMs;nextTry_=0;tries_=0;waitSaid_=false;why_=why;++n_;
    log="cover #"+std::to_string(n_)+" ("+why+"): the screen cut to black"+(on_?"; faded in after 0.7 s":" (no fade came up)");
    return on_;
}
std::string Cover::tick(double now,const Ops& o){
    if(settle_&&!on_){
        const int st=o.state?o.state():-1;
        char b[32];std::snprintf(b,sizeof b,"%.2f",(now-settleAt_)/1000.0);
        if(st==None){settle_=false;return "cover #"+std::to_string(n_)+" ("+why_+"): the screen is back (state none) "+b+" s after the fade in";}
        if(st!=FadingIn){settle_=false;return "cover #"+std::to_string(n_)+" ("+why_+"): the fade ended in state "+std::to_string(st)+": the game took it over";}
#ifndef MUTANT_MOVEFADE_SETTLE
        if(now-settleAt_>=SettleMs*double(settleCalls_+1)){
            if(settleCalls_>=1){settle_=false;return "cover #"+std::to_string(n_)+" ("+why_+"): NOT settled: still fading in "+b+" s after the fade in";}
            ++settleCalls_;
            if(o.viewUp&&o.viewUp()&&o.objectUp&&o.objectUp()&&o.fadeIn)o.fadeIn();
            return "cover #"+std::to_string(n_)+" ("+why_+"): still fading in "+b+" s after the fade in: FadeInScreen again";
        }
#endif
        return {};
    }
    if(!on_||now<inAt_)return {};
    const int st=o.state?o.state():-1;
    // The game took the fade over (its own fade in, or none: a load), or it cannot be read: the cover is over.
    if(st!=FadingOut&&st!=Black){on_=false;return "cover #"+std::to_string(n_)+" ("+why_+"): not faded in by us (state "+std::to_string(st)+": the game took the fade over)";}
    // The fade in needs the player view; without it the game's code would read a null. Waited for, never given up on: the screen is
    // not left black. The wait is said once.
    bool view=o.viewUp&&o.viewUp()&&o.objectUp&&o.objectUp();
#ifdef MUTANT_MOVEFADE_LAYER
    view=true;
#endif
    if(!view){
        if(!waitSaid_&&now-outAt_>=WaitLogMs){waitSaid_=true;return "cover #"+std::to_string(n_)+" ("+why_+"): still black: the player view is down; the fade in waits for it";}
#ifdef MUTANT_MOVEFADE_GIVEUP
        if(now-outAt_>=WaitLogMs){on_=false;return "cover given up";}
#endif
        return {};
    }
    if(now<nextTry_)return {};
    if(tries_>=RetryMax){on_=false;return "cover #"+std::to_string(n_)+" ("+why_+"): NOT faded in: the fade in did not take "+std::to_string(RetryMax)+" times";}
    ++tries_;nextTry_=now+RetryMs;
#ifndef MUTANT_MOVEFADE_NOIN
    const bool ok=o.fadeIn&&o.fadeIn();
#else
    const bool ok=true;
#endif
    // Taken: the state moves on from black (fading in) or to none; checked at the next tick, which ends the cover.
    if(ok){
        const int next=o.state?o.state():-1;
        if(next==FadingIn||next==None){on_=false;settle_=next==FadingIn;settleAt_=now;settleCalls_=0;char b[32];std::snprintf(b,sizeof b,"%.2f",(now-outAt_)/1000.0);return "cover #"+std::to_string(n_)+" ("+why_+"): FadeInScreen "+b+" s after the move";}
    }
    return {};
}

// ---- the game
// The Xbox app's build (docs/design/xbox.md): the bindings call the UI hub's getter and read [hub+0x3e8] (UIHub::FadeObject) inline, the same
// arguments (cl color, dl time, xmm2) passed on (rcx the fade object, dl, r8b, xmm3); no fade object getter of its own (the two pins that
// name it carry no bytes there). The bodies walk the player manager's list inline (+0x40 entries, +0x38 count, an entry's Player::Number +0x88
// == 0), then PlayerGame::View +0xd0. The state: +0x12 the mode as in the pinned build. The number lookup loads the manager itself.
const codepins::Table& pins(){
    static const codepins::Table t={
        {"FadeOutScreen",G::FadeOut,{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x83,0xec,0x30,0xc5,0xf8,0x29,0x74,0x24,0x20,0x0f,0xb6,0xfa,0xc5,0xf8,0x28,0xf2,0x0f,0xb6,0xd9,0xe8,-1,
            -1,-1,-1,0xc5,0xf8,0x28,0xde,0x44,0x0f,0xb6,0xc7,0x0f,0xb6,0xd3,0x48,0x8b,0xc8,0x48,0x8b,0x5c,0x24,0x58,0xc5,0xf8,0x28,0x74,0x24,0x20,
            0x48,0x83,0xc4,0x30,0x5f,0xe9},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x30,0xc5,0xf8,0x29,0x74,0x24,0x20,0x0f,0xb6,0xda,0xc5,0xf8,0x28,0xf2,0x0f,0xb6,0xf9,0xe8,-1,
                -1,-1,-1,0xc5,0xf8,0x28,0xde,0x44,0x0f,0xb6,0xc3,0x40,0x0f,0xb6,0xd7,0x48,0x8b,0x88,0xe8,0x03,0x00,0x00,0x48,0x8b,0x5c,0x24,0x40,0xc5,
                0xf8,0x28,0x74,0x24,0x20,0x48,0x83,0xc4,0x30,0x5f,0xe9}}}},
        {"FadeInScreen",G::FadeIn,{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x83,0xec,0x30,0xc5,0xf8,0x29,0x74,0x24,0x20,0x0f,0xb6,0xfa,0xc5,0xf8,0x28,0xf2,0x0f,0xb6,0xd9,0xe8,-1,
            -1,-1,-1,0xc5,0xf8,0x28,0xde,0x44,0x0f,0xb6,0xc7,0x0f,0xb6,0xd3,0x48,0x8b,0xc8,0x48,0x8b,0x5c,0x24,0x58,0xc5,0xf8,0x28,0x74,0x24,0x20,
            0x48,0x83,0xc4,0x30,0x5f,0xe9},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x30,0xc5,0xf8,0x29,0x74,0x24,0x20,0x0f,0xb6,0xda,0xc5,0xf8,0x28,0xf2,0x0f,0xb6,0xf9,0xe8,-1,
                -1,-1,-1,0xc5,0xf8,0x28,0xde,0x44,0x0f,0xb6,0xc3,0x40,0x0f,0xb6,0xd7,0x48,0x8b,0x88,0xe8,0x03,0x00,0x00,0x48,0x8b,0x5c,0x24,0x40,0xc5,
                0xf8,0x28,0x74,0x24,0x20,0x48,0x83,0xc4,0x30,0x5f,0xe9}}}},
        {"the fade object's getter",G::ObjectGetter,{0x48,0x81,0xec,0xe8,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x84,0x24,0xd0,0x00,0x00,0x00,0x48,0x8b,0x05,
            -1,-1,-1,-1,0x48,0x85,0xc0,0x75,0x1f},
            {{"xbox",{}}}},
        {"the fade object at the UI hub's FadeObject",FadeObjectLoad,{0x48,0x8b,0x80,0xe8,0x03,0x00,0x00},
            {{"xbox",{}}}},
        {"the fade state",G::State,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x0f,0xb6,0x41,0x12,0x48,0x8b,0xf9,0x3c,0x01,0x0f,0x85},
            {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x20,0x0f,0xb6,0x41,0x12,0x48,0x8b,0xd9,0x3c,0x01,0x75,0x25,0xe8,-1,-1,-1,-1,0x84,0xc0,0x74,0x08}}}},
        {"the fade out",G::OutBody,{0x40,0x53,0x55,0x41,0x56,0x48,0x83,0xec,0x30,0x0f,0xb6,0xea,0xc5,0xf8,0x29,0x74,0x24,0x20,0x48,0x8b,0xd9,0x33,0xd2,0x48,0x8b,0x0d,-1,-1,
            -1,-1,0x45,0x0f,0xb6,0xf0,0xc5,0xf8,0x28,0xf3,0xe8,-1,-1,-1,-1,0x48,0x85,0xc0,0x0f,0x84,-1,-1,-1,-1,0x48,0x89,0x74,0x24,
            0x58,0x48,0x8b,0xb0,0xd0,0x00,0x00,0x00},
            {{"xbox",{0x40,0x53,0x55,0x41,0x56,0x48,0x83,0xec,0x30,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x8b,0xd9,0xc5,0xf8,0x29,0x74,0x24,0x20,0x45,0x0f,0xb6,
                0xf0,0xc5,0xf8,0x28,0xf3,0x0f,0xb6,0xea,0x4c,0x8b,0x48,0x40,0x48,0x63,0x40,0x38,0x49,0x8d,0x0c,0xc1,0x4c,0x3b,0xc9,0x0f,0x84,-1,-1,-1,
                -1,0x0f,0x1f,0x80,0x00,0x00,0x00,0x00,0x49,0x8b,0x01,0x83,0xb8,0x88,0x00,0x00,0x00,0x00,0x74,0x18,0x49,0x83,0xc1,0x08,0x4c,0x3b,0xc9,0x75,
                0xeb,0xc5,0xf8,0x28,0x74,0x24,0x20,0x48,0x83,0xc4,0x30,0x41,0x5e,0x5d,0x5b,0xc3,0x48,0x85,0xc0,0x0f,0x84,-1,-1,-1,-1,0x48,0x89,0x74,
                0x24,0x58,0x48,0x8b,0xb0,0xd0,0x00,0x00,0x00}}}},
        {"the fade in",G::InBody,{0x40,0x53,0x55,0x41,0x56,0x48,0x83,0xec,0x30,0x0f,0xb6,0xea,0xc5,0xf8,0x29,0x74,0x24,0x20,0x48,0x8b,0xd9,0x33,0xd2,0x48,0x8b,0x0d,-1,-1,
            -1,-1,0x45,0x0f,0xb6,0xf0,0xc5,0xf8,0x28,0xf3,0xe8,-1,-1,-1,-1,0x48,0x85,0xc0,0x0f,0x84,-1,-1,-1,-1,0x48,0x89,0x74,0x24,
            0x58,0x48,0x8b,0xb0,0xd0,0x00,0x00,0x00},
            {{"xbox",{0x40,0x53,0x55,0x41,0x56,0x48,0x83,0xec,0x30,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x8b,0xd9,0xc5,0xf8,0x29,0x74,0x24,0x20,0x45,0x0f,0xb6,
                0xf0,0xc5,0xf8,0x28,0xf3,0x0f,0xb6,0xea,0x4c,0x8b,0x48,0x40,0x48,0x63,0x40,0x38,0x49,0x8d,0x0c,0xc1,0x4c,0x3b,0xc9,0x0f,0x84,-1,-1,-1,
                -1,0x0f,0x1f,0x80,0x00,0x00,0x00,0x00,0x49,0x8b,0x01,0x83,0xb8,0x88,0x00,0x00,0x00,0x00,0x74,0x18,0x49,0x83,0xc1,0x08,0x4c,0x3b,0xc9,0x75,
                0xeb,0xc5,0xf8,0x28,0x74,0x24,0x20,0x48,0x83,0xc4,0x30,0x41,0x5e,0x5d,0x5b,0xc3,0x48,0x85,0xc0,0x0f,0x84,-1,-1,-1,-1,0x48,0x89,0x74,
                0x24,0x58,0x48,0x8b,0xb0,0xd0,0x00,0x00,0x00}}}},
        {"the player-number lookup",game::PlayerManager::NumberLookup,{0x48,0x8b,0x41,0x40,0x48,0x63,0x49,0x38,0x4c,0x8d,0x04,0xc8,0x49,0x3b,0xc0,0x74,0x14,0x48,0x8b,0x08,0x39,0x91,0x88,0x00,0x00,0x00},
            {{"xbox",{0x48,0x8b,0x0d,-1,-1,-1,-1,0x48,0x8b,0x41,0x40,0x48,0x63,0x49,0x38,0x4c,0x8d,0x04,0xc8,0x49,0x3b,0xc0,0x74,0x1c}}}},
    };
    return t;
}
// The running build's table: this build's pins without the ones it has no code for (no bytes of its own: refused there by design).
const codepins::Table& pins(const std::string& build){
    if(build!="xbox")return pins();
    static const codepins::Table t=[]{
        codepins::Table x;
        for(const auto& p:pins()){
            bool absent=false;
            for(const auto& b:p.builds)absent|=std::string(b.build)=="xbox"&&b.bytes.empty();
#ifndef MUTANT_MOVEFADE_XBOX_KEEP_ABSENT
            if(!absent)x.push_back(p);
#else
            (void)absent;x.push_back(p);
#endif
        }
        return x;}();
    return t;
}
std::string verify(const discovery::Sampler& s){
    static codepins::Once once,xbox;
    const std::string build=codepins::buildName(s);
#ifndef MUTANT_MOVEFADE_XBOX_PINNED_TABLE
    if(auto why=(build=="xbox"?xbox:once).verify(s,pins(build));!why.empty())return why;
#else
    if(auto why=once.verify(s,pins());!why.empty())return why;
#endif
    return ripCheck(s);
}
Ops nativeOps(const discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the screen fade needs the game (Windows)");
#else
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    const discovery::Sampler* sp=&s;
    Ops o;
    auto object=[sp]()->uint64_t{uint64_t hub=0,obj=0;
        if(!rd(*sp,sp->base+game::UIHub::Slot,hub)||!pointerLike(hub)||!rd(*sp,hub+game::UIHub::FadeObject,obj)||!pointerLike(obj))return 0;return obj;};
    o.objectUp=[object]{return object()!=0;};
    // The player list walked as the game's number lookup does, with guarded reads: player 0 must be there and hold its view.
    o.viewUp=[sp]{
        uint64_t manager=0,players=0;int32_t n=0;
        if(!rd(*sp,sp->base+game::PlayerManager::Slot,manager)||!pointerLike(manager)||!rd(*sp,manager+game::PlayerManager::Players,players)
           ||!rd(*sp,manager+game::PlayerManager::Count,n)||!pointerLike(players)||n<=0||n>PlayersMax)return false;
        for(int32_t i=0;i<n;++i){
            uint64_t player=0,view=0;int32_t number=-1;
            if(!rd(*sp,players+8ull*uint64_t(i),player)||!pointerLike(player)||!rd(*sp,player+game::Player::Number,number))return false;
            if(number!=0)continue;
            return rd(*sp,player+game::PlayerGame::View,view)&&view!=0;}
        return false;};
    o.state=[sp,object]()->int{const uint64_t obj=object();if(!obj)return -1;
        return int(reinterpret_cast<uint8_t(*)(uint64_t)>(sp->base+G::State)(obj));};
    o.fadeOut=[sp]{reinterpret_cast<void(*)(uint8_t,uint8_t,float)>(sp->base+G::FadeOut)(0,4,0.0f);return true;};   // Black, Immediately
    o.fadeIn=[sp]{reinterpret_cast<void(*)(uint8_t,uint8_t,float)>(sp->base+G::FadeIn)(0,1,0.0f);return true;};     // Black, Middle
    return o;
#endif
}
}
