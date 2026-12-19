// The screen fade over an automatic move (movefade.h): the cover's rule against a fake UI, and the pins' shape.
#include "movefade.h"
#include "fakexbox.h"
#include <memory>
#include "gamelayout.h"
#include "../common/test_support.h"
#include <cstring>
using namespace mod::movefade;
namespace {
// A fake fade: the state the game reports, whether its object and player view are up, and what was called.
struct FakeFade {
    bool object=true,view=true,failOut=false;int state=None;int outs=0,ins=0,takeAfter=1;   // takeAfter: the fade in that takes (1 the first)
    Ops ops(){
        Ops o;
        o.objectUp=[this]{return object;};o.viewUp=[this]{return view;};o.state=[this]{return state;};
        o.fadeOut=[this]{++outs;if(failOut)return false;state=Black;return true;};
        o.fadeIn=[this]{++ins;if(!view)state=-1000;   // the game would read a null here: the test fails below
                        if(ins>=takeAfter){state=FadingIn;}
                        return true;};
        return o;
    }
};
void normal(){
    FakeFade f;auto o=f.ops();Cover c;std::string log;
    CHECK(c.start(1000,"a test",o,log)&&c.active()&&f.outs==1&&f.state==Black&&log.find("cover #1")!=std::string::npos);
    CHECK(c.tick(1100,o).empty()&&f.ins==0);                         // held black while the new place streams in
    CHECK(c.tick(1000+HoldMs-1,o).empty()&&f.ins==0);
    auto l=c.tick(1000+HoldMs,o);CHECK(f.ins==1&&!c.active()&&l.find("FadeInScreen")!=std::string::npos);
    CHECK(c.tick(5000,o).empty()&&f.ins==1);                         // once
    CHECK(c.covers()==1);
}
void refused(){
    {FakeFade f;f.state=Black;auto o=f.ops();Cover c;std::string log;CHECK(!c.start(0,"x",o,log)&&f.outs==0&&log.find("own fade")!=std::string::npos);}   // the game's own fade runs
    {FakeFade f;f.object=false;auto o=f.ops();Cover c;std::string log;CHECK(!c.start(0,"x",o,log)&&f.outs==0);}
    {FakeFade f;f.view=false;auto o=f.ops();Cover c;std::string log;CHECK(!c.start(0,"x",o,log)&&f.outs==0);}
    {FakeFade f;f.failOut=true;auto o=f.ops();Cover c;std::string log;CHECK(!c.start(0,"x",o,log)&&!c.active());}
    {Ops none;Cover c;std::string log;CHECK(!c.start(0,"x",none,log));}
}
void extended(){
    FakeFade f;auto o=f.ops();Cover c;std::string log;c.start(0,"first",o,log);
    CHECK(c.start(500,"second",o,log)&&f.outs==1&&log.find("goes on")!=std::string::npos);   // not stacked
    c.tick(HoldMs+100,o);CHECK(f.ins==0&&c.active());                                       // the hold was extended
    c.tick(500+HoldMs,o);CHECK(f.ins==1&&!c.active());
}
void giveUp(){
    // Player 0's view goes down: the fade in is never called without it, the wait is said once, and the screen is faded in as soon as
    // the view is back, however late: never left black.
    FakeFade f;auto o=f.ops();Cover c;std::string log;c.start(0,"move",o,log);f.view=false;
    CHECK(c.tick(HoldMs,o).empty()&&f.ins==0&&c.active());
    auto said=c.tick(WaitLogMs,o);CHECK(said.find("still black")!=std::string::npos&&f.ins==0&&c.active());
    CHECK(c.tick(WaitLogMs+1000,o).empty()&&c.tick(60000,o).empty()&&f.ins==0&&c.active());   // said once, still waiting
    f.view=true;auto done=c.tick(61000,o);CHECK(f.ins==1&&!c.active()&&done.find("FadeInScreen")!=std::string::npos&&f.state==FadingIn);
}
void retry(){
    // A fade in that does not take is asked again, a limited number of times, and then reported.
    {FakeFade f;f.takeAfter=3;auto o=f.ops();Cover c;std::string log;c.start(0,"move",o,log);
     double t=HoldMs;c.tick(t,o);CHECK(f.ins==1&&c.active());c.tick(t+RetryMs-1,o);CHECK(f.ins==1);
     c.tick(t+RetryMs,o);CHECK(f.ins==2&&c.active());c.tick(t+2*RetryMs,o);CHECK(f.ins==3&&!c.active()&&f.state==FadingIn);}
    {FakeFade f;f.takeAfter=1000;auto o=f.ops();Cover c;std::string log;c.start(0,"move",o,log);
     std::string last;for(unsigned i=0;i<RetryMax+3;++i){auto l=c.tick(HoldMs+i*RetryMs,o);if(!l.empty())last=l;}
     CHECK(f.ins==int(RetryMax)&&!c.active()&&last.find("NOT faded in")!=std::string::npos);}
}
void settle(){
    // The fade in was taken and the state stays "fading in" (a scene stalls the game, the cutscene's own screen comes up): watched, asked again
    // once after 10 s, and then reported, never silent.
    {FakeFade f;auto o=f.ops();Cover c;std::string log;c.start(0,"move",o,log);c.tick(HoldMs,o);
     CHECK(!c.active()&&c.settling()&&f.ins==1&&f.state==FadingIn);
     CHECK(c.tick(HoldMs+5000,o).empty()&&f.ins==1);
     auto again=c.tick(HoldMs+SettleMs,o);CHECK(f.ins==2&&again.find("FadeInScreen again")!=std::string::npos&&c.settling());
     CHECK(c.tick(HoldMs+SettleMs+5000,o).empty()&&f.ins==2);
     auto last=c.tick(HoldMs+2*SettleMs,o);CHECK(f.ins==2&&!c.settling()&&last.find("NOT settled")!=std::string::npos);}
    {FakeFade f;auto o=f.ops();Cover c;std::string log;c.start(0,"move",o,log);c.tick(HoldMs,o);
     f.state=None;auto done=c.tick(HoldMs+3000,o);CHECK(!c.settling()&&f.ins==1&&done.find("the screen is back")!=std::string::npos);}   // finished late: said, no second call
    {FakeFade f;auto o=f.ops();Cover c;std::string log;c.start(0,"move",o,log);c.tick(HoldMs,o);
     f.state=Black;auto l=c.tick(HoldMs+500,o);CHECK(!c.settling()&&f.ins==1&&l.find("took it over")!=std::string::npos);}              // a new fade of the game's own: not ours to end
    {FakeFade f;auto o=f.ops();Cover c;std::string log;c.start(0,"move",o,log);c.tick(HoldMs,o);f.view=false;   // the view is down at the second call: not made
     c.tick(HoldMs+SettleMs,o);CHECK(f.ins==1);}
}
void takenOver(){
    // The game fades in itself (a load, a mission's own fade): the cover ends without a call of ours.
    FakeFade f;auto o=f.ops();Cover c;std::string log;c.start(0,"move",o,log);f.state=FadingIn;
    auto l=c.tick(HoldMs,o);CHECK(f.ins==0&&!c.active()&&l.find("took the fade over")!=std::string::npos);
    FakeFade g;auto p=g.ops();Cover d;d.start(0,"move",p,log);g.state=None;d.tick(HoldMs,p);CHECK(g.ins==0&&!d.active());
    FakeFade h;auto q=h.ops();Cover e;e.start(0,"move",q,log);h.state=-1;e.tick(HoldMs,q);CHECK(h.ins==0&&!e.active());   // unreadable
}
void pinShape(){
    const auto& t=pins();CHECK(t.size()==8);
    for(const auto& p:t){CHECK(p.rva>0x1000&&p.bytes.size()>=7);bool concrete=false;for(auto b:p.bytes)concrete|=b>=0;CHECK(concrete);}
    // one pin per function the cover calls or reads
    bool out=false,in=false,state=false;for(const auto& p:t){out|=p.rva==mod::game::ScreenFade::FadeOut;in|=p.rva==mod::game::ScreenFade::FadeIn;state|=p.rva==mod::game::ScreenFade::State;}
    CHECK(out&&in&&state);
}
}
void xboxBuild(){
    // The Xbox app's build: its own table (no fade object getter, the bindings and bodies with their own bytes) and its own rip
    // checks pass on an image laid out as that build is; the pinned table or the pinned rips there are refused.
    const auto& x=pins("xbox");
    CHECK(x.size()==6);
    for(const auto& p:x){CHECK(p.rva!=mod::game::ScreenFade::ObjectGetter&&p.rva!=FadeObjectLoad);}
    size_t own=0;for(const auto& p:x)own+=!p.builds.empty();CHECK(own==6);   // every pin of that table has its own bytes, the number lookup too
    for(const auto& p:pins())if(p.rva==mod::game::ScreenFade::ObjectGetter||p.rva==FadeObjectLoad){CHECK(p.builds.size()==1&&p.builds[0].bytes.empty());}   // absent there by design
    // the bindings' jumps are 5 bytes later in that build, the bodies' loads of the player manager at +9 (the hints place them)
    using mod::fakexbox::Shift;namespace G=mod::game::ScreenFade;
    auto laid=[&](bool corrupt){
        auto img=std::make_unique<mod::fakexbox::Image>(std::vector<mod::fakexbox::Site>{{G::FadeOut+JumpAt,G::FadeOut+Shift+0x42,5},
            {G::FadeIn+JumpAt,G::FadeIn+Shift+0x42,5},{G::OutBody+ListLoadAt,G::OutBody+Shift+9,7},{G::InBody+ListLoadAt,G::InBody+Shift+9,7}});
        img->put(x);
        for(const auto& r:rips("xbox"))img->rip(r.insn,r.relOff,r.len,r.want);
        if(corrupt)img->mem[img->build(G::FadeOut)+0x2e]=0xe0;   // the inline [hub+0x3e8] load
        return verify(img->sampler);};
    {auto w=laid(false);if(!w.empty())std::fprintf(stderr,"xbox verify: %s\n",w.c_str());CHECK(w.empty());}
    CHECK(laid(true).find("FadeOutScreen")!=std::string::npos);
    // laid out as the pinned build: the xbox table refuses it
    mod::fakexbox::Image steam;for(const auto& p:pins()){auto q=p;q.builds.clear();steam.put(q);}
    for(const auto& r:rips(""))steam.rip(r.insn,r.relOff,r.len,r.want);
    CHECK(!verify(steam.sampler).empty());
    CHECK(rips("xbox").size()==13&&rips("").size()==15);
}
int main(){
    normal();settle();refused();extended();giveUp();retry();takenOver();pinShape();xboxBuild();
    if(failures)return 1;
    std::puts("movefade ok");return 0;
}
