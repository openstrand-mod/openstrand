// The self view's rules without the game (selfview.h, docs/design/character-choice.md 3.8 and stage 9): who gets a self body,
// Sam in a load, the private room, a cutscene and a game over (the body taken away there), Sam while the game changes his
// clothes or hides him itself, the hold after each (camera cuts never flash the body), the frozen pause menus, failing closed
// on an unreadable game state, the refusal after a throw (world, then session); the body stands in only once posed in the
// hook since its registration and while poses keep coming; the mask bit only after the body stands in and cleared first
// (and repaired) whenever it does not; the throw guard's shake, drag and lift against walking, running, riding, a ladder,
// a fall, a teleport and uneven frame times. The guard's thresholds are Stranded Together's (self_throw_rules.hpp; test
// ideas from their self_throw_rules_tests.cpp, not copied).
#define TEST_LABEL "selfview"
#include "selfview.h"
#include "../common/test_support.h"
#include <cmath>
using namespace mod::selfview;
namespace {
constexpr uint8_t Fragile=3;   // offered (the tour)
Facts play(uint8_t pick=Fragile){Facts f;f.setting=true;f.pick=pick;f.porter=true;f.gsKnown=true;f.gs=0;f.clothesKnown=true;return f;}
// Steps the gate until it shows (or `limit` ms), 100 ms a tick. The time it took.
uint64_t untilShown(Gate& g,const Facts& f,uint64_t& now,uint64_t limit=5000){
    const uint64_t start=now;
    while(now-start<=limit){if(g.step(f,now).show)return now-start;now+=100;}
    return ~uint64_t(0);}
void gate(){
    // Off, Sam, not offered, no porter: no body.
    {Gate g;Facts f=play();f.setting=false;auto d=g.step(f,0);CHECK(!d.keep&&!d.show&&d.why==Why::Off);}
    {Gate g;auto d=g.step(play(characters::SamId),0);CHECK(!d.keep&&!d.show&&d.why==Why::Sam);}
    {Gate g;auto d=g.step(play(20),0);CHECK(!d.keep&&d.why==Why::Sam);}   // 20: draws nothing outside its cutscene, not offered
    {Gate g;Facts f=play();f.porter=false;auto d=g.step(f,0);CHECK(!d.keep&&d.why==Why::NoPorter);}
    // In play: kept at once, shown after the hold (the first sight of a porter is a block that clears).
    {Gate g;uint64_t now=0;Facts f=play();CHECK(g.step(f,now).keep);
     const uint64_t t=untilShown(g,f,now);CHECK(t>=Gate::HoldMs&&t<=Gate::HoldMs+100);}
    // Each place that takes the body away, and Sam for a hold afterwards.
    struct Case {uint64_t gs;Why why;};
    for(const Case c:{Case{bit(22),Why::Load},Case{bit(26),Why::Load},Case{bit(30),Why::Load},Case{bit(3),Why::Room},Case{bit(39),Why::Room},
                      Case{bit(3)|bit(39)|bit(6),Why::Room},Case{bit(52),Why::Cutscene},Case{bit(53),Why::Cutscene},Case{bit(6)|bit(53),Why::Cutscene},
                      Case{bit(9),Why::Cutscene},Case{bit(13),Why::Event}}){
        Gate g;uint64_t now=0;Facts f=play();untilShown(g,f,now);
        f.gs=c.gs;auto d=g.step(f,now+=100);
        CHECK(!d.show&&!d.keep&&d.why==c.why);CHECK(Gate::away(d.why));
        // frozen or paused does not keep the body through it
        f.frozen=true;d=g.step(f,now+=100);CHECK(!d.show&&!d.keep);f.frozen=false;
        f.gs=0;d=g.step(f,now+=100);CHECK(d.keep&&!d.show&&d.why==Why::Hold);
        const uint64_t t=untilShown(g,f,now);CHECK(t+100>=Gate::HoldMs&&t<=Gate::HoldMs);}
    // A scene of the world: the body is hidden and kept, so that the character is back with the hold.
    for(const uint64_t gs:{bit(6),bit(18),bit(19),bit(20),bit(0)|bit(19),bit(0)|bit(6)|bit(18)}){
        Gate g;uint64_t now=0;Facts f=play();untilShown(g,f,now);
        f.gs=gs;auto d=g.step(f,now+=100);CHECK(!d.show&&d.keep&&d.why==Why::Scene);CHECK(!Gate::away(d.why));
        f.frozen=true;d=g.step(f,now+=100);CHECK(!d.show);f.frozen=false;                 // Photo Mode or a pause in it does not bring him back
        f.gs=0;const uint64_t t=untilShown(g,f,now);CHECK(t+100>=Gate::HoldMs&&t<=Gate::HoldMs+100);}
    // At a terminal the porter himself stands there: he stays the character, unless the game hides him.
    for(const uint64_t gs:{bit(0),bit(1),bit(0)|bit(6),bit(1)|bit(6)}){
        Gate g;uint64_t now=0;Facts f=play();untilShown(g,f,now);f.gs=gs;auto d=g.step(f,now+=100);CHECK(d.show&&d.why==Why::Shown);
        f.gameHides=true;CHECK(!g.step(f,now+=100).show);}
    // A camera cut: the cutscene flag drops for one tick between shots and comes back: the body never shows.
    {Gate g;uint64_t now=0;Facts f=play();untilShown(g,f,now);
     for(int i=0;i<20;++i){f.gs=(i%5==4)?0:bit(19);CHECK(!g.step(f,now+=33).show);}}
    // The clothes change: kept (hidden), the shorter hold.
    {Gate g;uint64_t now=0;Facts f=play();untilShown(g,f,now);
     f.clothesBusy=true;auto d=g.step(f,now+=100);CHECK(d.keep&&!d.show&&d.why==Why::Clothes);
     f.clothesBusy=false;const uint64_t t=untilShown(g,f,now);CHECK(t+100>=Gate::ClothesHoldMs&&t<=Gate::ClothesHoldMs);}
    // An unreadable clothes state is no reason by itself.
    {Gate g;uint64_t now=0;Facts f=play();f.clothesKnown=false;f.clothesBusy=true;CHECK(untilShown(g,f,now)<=Gate::HoldMs);}
    // The game hides Sam itself: the body hides with him.
    {Gate g;uint64_t now=0;Facts f=play();untilShown(g,f,now);f.gameHides=true;auto d=g.step(f,now+=100);CHECK(d.keep&&!d.show&&d.why==Why::GameHides);}
    // The game state does not read: Sam (fails closed), the body kept.
    {Gate g;uint64_t now=0;Facts f=play();untilShown(g,f,now);f.gsKnown=false;f.gs=bit(22);auto d=g.step(f,now+=100);CHECK(d.keep&&!d.show&&d.why==Why::Unknown);}
    // Frozen (Photo Mode, a porter unreadable for a tick) and the pause menus keep the last decision, shown or not.
    {Gate g;uint64_t now=0;Facts f=play();untilShown(g,f,now);
     f.frozen=true;f.clothesBusy=true;CHECK(g.step(f,now+=100).show);f.frozen=false;f.clothesBusy=false;
     f.gs=bit(2);f.gameHides=true;CHECK(g.step(f,now+=100).show);f.gs=bit(28);CHECK(g.step(f,now+=100).show);}
    {Gate g;uint64_t now=0;Facts f=play();g.step(f,now);f.frozen=true;for(int i=0;i<30;++i)CHECK(!g.step(f,now+=100).show);}
    // Pause over a cutscene: still away.
    {Gate g;uint64_t now=0;Facts f=play();untilShown(g,f,now);f.gs=bit(2)|bit(6);CHECK(!g.step(f,now+=100).show);f.gs=bit(2)|bit(53);CHECK(!g.step(f,now+=100).keep);}
    // Refusal after a throw: this world, then a new world tries again, the second throw refuses it for the session.
    {Gate g;uint64_t now=0;Facts f=play();untilShown(g,f,now);
     g.refuse(Fragile);auto d=g.step(f,now+=100);CHECK(!d.keep&&d.why==Why::Refused&&g.trips(Fragile)==1);
     g.newWorld();CHECK(g.step(f,now+=100).keep);
     g.refuse(Fragile);g.newWorld();d=g.step(f,now+=100);CHECK(!d.keep&&d.why==Why::Refused);
     CHECK(g.step(play(5),now+=100).keep);}   // another pick is not refused
}
void ready(){
    Ready r;uint64_t now=1000;
    r.feed(false,0,now);CHECK(!r.ready(now));
    r.feed(true,40,now);CHECK(!r.ready(now));                // registered: the writes before do not count
    r.feed(true,40,now+=16);CHECK(!r.ready(now));            // no write yet: its bind pose would show
    r.feed(true,41,now+=16);CHECK(r.ready(now));
    r.feed(true,41,now+=Ready::FreshMs);CHECK(r.ready(now)); // at the limit
    r.feed(true,41,now+=1);CHECK(!r.ready(now));             // the poses stopped
    r.feed(true,42,now+=16);CHECK(r.ready(now));
    r.feed(false,42,now+=16);CHECK(!r.ready(now));           // out of the hook
    r.feed(true,42,now+=16);r.feed(true,42,now+=16);CHECK(!r.ready(now));r.feed(true,43,now+=16);CHECK(r.ready(now));
}
void mask(){
    CHECK(maskAct(true,true,false)==MaskAct::Set);
    CHECK(maskAct(true,false,false)==MaskAct::None);    // never before the body stands in
    CHECK(maskAct(true,true,true)==MaskAct::None);
    CHECK(maskAct(false,true,true)==MaskAct::Clear);    // cleared before the body is hidden
    CHECK(maskAct(true,false,true)==MaskAct::Clear);    // the body stopped standing in
    CHECK(maskAct(false,false,true)==MaskAct::Clear);   // a bit left with no body at all: repaired
    CHECK(maskAct(false,false,false)==MaskAct::None);
}
void cameraInside(){
    const std::array<double,3> feet{10,20,100};
    CHECK(std::fabs(cameraGap({10,20,101.6},feet))<1e-9);                      // in the head
    CHECK(std::fabs(cameraGap({12,20,101},feet)-2)<1e-9);                      // the usual third-person camera, 2 m behind
    CHECK(std::fabs(cameraGap({10,20,103.8},feet)-2)<1e-9);                    // 2 m over the head
    CHECK(std::fabs(cameraGap({10,20,99.3},feet)-1)<1e-9);                     // under the feet
    CHECK(cameraNear(false,cameraGap({10.2,20,101.6},feet)));                  // against a wall: the body goes
    CHECK(!cameraNear(false,cameraGap({11.5,20,101.6},feet)));                 // over the shoulder: shown
    CHECK(!cameraNear(false,.6)&&cameraNear(true,.6)&&!cameraNear(true,.75));  // the edge: kept near until past CameraFarM
    CHECK(!cameraNear(true,std::nan(""))&&std::isnan(cameraGap({std::nan(""),0,0},feet)));
}
// The frames between two ticks: the body follows only what the last tick left standing, in the same world.
void betweenTicks(){
    FrameFacts f;f.armed=true;f.porter=f.porterNow=0x1000;f.posed=true;f.tickAt=10000;f.now=10016;
    CHECK(frameFollows(f));
    {auto g=f;g.armed=false;CHECK(!frameFollows(g));}             // the tick did not leave it standing in (or the camera is inside)
    {auto g=f;g.paused=true;CHECK(!frameFollows(g));}             // Photo Mode holds it where it stands
    {auto g=f;g.porterNow=0x2000;CHECK(!frameFollows(g));}        // a new world: its body is gone
    {auto g=f;g.porter=g.porterNow=0;CHECK(!frameFollows(g));}
    {auto g=f;g.posed=false;CHECK(!frameFollows(g));}
    {auto g=f;g.now=g.tickAt+FrameFreshMs;CHECK(frameFollows(g));g.now++;CHECK(!frameFollows(g));g.now=g.tickAt-1;CHECK(!frameFollows(g));}
}
// A walker: position per frame at `fps`, speed m/s along x; `up` m/s up; `wobble` m of a back-and-forth step every frame.
struct Feed {ThrowGuard g;double ms=0;std::array<double,3> at{0,0,100};unsigned bad=0,judged=0,trips=0;
    ThrowGuard::Verdict worst=ThrowGuard::Verdict::Calm;
    void run(double secs,double fps,double speed,double up=0,double wobble=0,bool excluded=false,double hitchEvery=0){
        const double dt=1000.0/fps;int k=0;
        for(double t=0;t<secs*1000;t+=dt,++k){
            double step=dt;
            if(hitchEvery>0&&k%int(hitchEvery)==int(hitchEvery)-1)step=40;   // a 40 ms frame now and then
            ms+=step;at[0]+=speed*step/1000;at[2]+=up*step/1000;at[1]+=(k%2?-wobble:wobble);
            if(g.sample(ms,at,excluded)){++judged;
                const auto v=g.verdict();if(v!=ThrowGuard::Verdict::Calm&&v!=ThrowGuard::Verdict::NotJudged){++bad;worst=v;}
                if(g.tripped())++trips;}}}};
void throwGuard(){
    {Feed f;f.run(6,60,1.5);CHECK(f.bad==0&&f.trips==0&&f.judged>=4);}          // walking
    {Feed f;f.run(6,30,6.0);CHECK(f.bad==0&&f.trips==0);}                       // running
    {Feed f;f.run(6,190,8.0,0,0,false,5);CHECK(f.bad==0&&f.trips==0);}          // a sprint at 190 fps with 40 ms hitches
    {Feed f;f.run(6,60,9.0,-3.0);CHECK(f.bad==0);}                              // falling down a slope
    {Feed f;f.run(6,60,25,0,0,true);CHECK(f.bad==0&&f.trips==0);}               // riding: excluded
    {Feed f;f.run(6,60,0,4.0,0,true);CHECK(f.trips==0);}                         // a ladder: excluded
    {Feed f;f.run(3,30,0.0,0,0.35);CHECK(f.bad>=2&&f.trips>=1&&f.worst==ThrowGuard::Verdict::Shake);}   // shaken in place
    {Feed f;f.run(3,60,15.0);CHECK(f.trips>=1&&f.worst==ThrowGuard::Verdict::Drag);}                   // dragged
    {Feed f;f.run(3,60,0.5,5.0);CHECK(f.trips>=1&&f.worst==ThrowGuard::Verdict::Lift);}                // lifted
    {Feed f;f.run(1.2,60,15.0);f.run(1.2,60,1.0);f.run(1.2,60,15.0);CHECK(f.trips==0);}                 // one bad window, then calm: no trip
    // A teleport step makes the window not judged.
    {Feed f;f.run(1.5,60,1.0);f.at[0]+=50;f.run(1.5,60,1.0);CHECK(f.bad==0);}
    // NaN positions are never judged.
    {ThrowGuard g;double ms=0;for(int i=0;i<200;++i){ms+=16;g.sample(ms,{std::nan(""),0,0},false);}CHECK(!g.tripped());}
}
}
namespace {
void cargoMenu(){
    using namespace mod::selfview;
    CHECK(onlyCargoMenu(bit(4)|bit(8)|bit(50)));CHECK(onlyCargoMenu(bit(8)|bit(60)));   // open, and closing
    CHECK(!onlyCargoMenu(0)&&!onlyCargoMenu(bit(2)));
    for(unsigned b:{0u,1u,3u,6u,9u,12u,13u,18u,19u,20u,22u,23u,25u,26u,29u,30u,39u,41u,52u,53u})CHECK(!onlyCargoMenu(bit(4)|bit(8)|bit(50)|bit(b)));
}
void calmEvent(){
    using namespace mod::selfview;const uint64_t terminal=bit(0)|bit(6),menu=bit(4)|bit(8)|bit(50);
    {CalmEvent e;CHECK(!e.calm());e.step(false,true,0);CHECK(!e.calm());}                                       // nothing yet: the long wait
    for(uint64_t gs:{terminal,menu,bit(1)|bit(6)}){CalmEvent e;e.step(true,true,gs);e.step(true,true,gs);e.step(true,true,0);e.step(false,true,0);CHECK(e.calm());}
    // Whatever may change clothes, at any moment of it, makes it an ordinary event to its end; the next one begins anew.
    for(unsigned b:{3u,9u,12u,13u,18u,19u,20u,22u,23u,25u,26u,29u,30u,39u,41u,52u,53u}){CalmEvent e;
        e.step(true,true,terminal);e.step(true,true,terminal|bit(b));e.step(true,true,terminal);e.step(false,true,0);CHECK(!e.calm());
        e.step(true,true,terminal);e.step(false,true,0);CHECK(e.calm());}
    {CalmEvent e;e.step(true,true,terminal);e.step(true,true,bit(6));e.step(false,true,0);CHECK(!e.calm());}      // the scene goes on without the terminal
    {CalmEvent e;e.step(true,false,0);e.step(true,true,terminal);e.step(false,true,0);CHECK(!e.calm());}          // the flags could not be read
}
}
int main(){
    cargoMenu();calmEvent();
    gate();ready();mask();cameraInside();betweenTicks();throwGuard();
    if(failures)std::fprintf(stderr,"selfview: %u failures\n",failures);
    return failures?1:0;
}
