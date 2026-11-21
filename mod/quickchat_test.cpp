#include "quickchat.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>
using namespace mod::quickchat;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"quickchat oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
struct FakeHud {
    std::vector<std::u16string> drawn;std::string order;unsigned hides=0;bool ready=true;
    Hud hud(){
        Hud h;
        h.show=[this](const std::u16string& t,const std::u16string& b){
            if(!ready)return false;
            CHECK(t==Title);drawn.push_back(b);order+='S';return true;};
        h.hide=[this]{++hides;order+='H';};
        return h;
    }
};
int main(){
    // 1. Exact fixed lines and tag formatting.
    CHECK(Count==8&&Key==0x58);
    CHECK(line(0)==nullptr&&line(9)==nullptr&&wideLine(0).empty()&&wideLine(9).empty());
    CHECK(std::strcmp(line(1),"Ready")==0&&std::strcmp(line(2),"Wait for me")==0&&std::strcmp(line(3),"Over here")==0&&std::strcmp(line(4),"Come look at this")==0);
    CHECK(std::strcmp(line(5),"Thanks")==0&&std::strcmp(line(6),"Need cargo help")==0&&std::strcmp(line(7),"BTs here")==0&&std::strcmp(line(8),"Going to the next knot")==0);
    CHECK(tagText(u"Ann",1)==u"Ann: Ready"&&tagText(u"Ann",8)==u"Ann: Going to the next knot"&&tagText(u"Ann",0)==u"Ann"&&tagText(u"Ann",9)==u"Ann");

    // 2. Octants and deadzone: clockwise from top (1..8), deadzone and non-finite return 0.
    CHECK(octant(0,0,10)==0&&octant(5,5,10)==0&&octant(std::numeric_limits<double>::quiet_NaN(),100,10)==0&&octant(100,std::numeric_limits<double>::infinity(),10)==0);
    CHECK(octant(0,100,10)==1&&octant(100,100,10)==2&&octant(100,0,10)==3&&octant(100,-100,10)==4);
    CHECK(octant(0,-100,10)==5&&octant(-100,-100,10)==6&&octant(-100,0,10)==7&&octant(-100,100,10)==8);
    CHECK(octant(0.1,0.1,StickDeadzone)==0&&octant(0,0.9,StickDeadzone)==1&&octant(0.9,0,StickDeadzone)==3);

    // 3. Body formatting highlights the chosen line only.
    {   auto b0=body(0),b3=body(3);
        CHECK(b0.find(u"> ")==std::u16string::npos&&b0.find(u"1  Ready")!=std::u16string::npos&&b0.find(u"8  Going to the next knot")!=std::u16string::npos);
        CHECK(b3.find(u"> 3  Over here")!=std::u16string::npos&&b3.find(u"> 1")==std::u16string::npos);}

    // 4. Wheel: hold -> digit pick -> instant redraw (hide then show) -> release sends; neutral release sends nothing.
    {   FakeHud h;Wheel w(h.hud(),[](const std::string&){});
        Input in;in.allowed=true;
        CHECK(w.tick(1000,in)==0&&!w.open());
        in.held=true;CHECK(w.tick(1050,in)==0&&w.open()&&w.selected()==0&&h.order=="S");
        in.digit=3;CHECK(w.tick(1100,in)==0&&w.selected()==3&&h.order=="SHS"&&h.drawn.back().find(u"> 3  Over here")!=std::u16string::npos);
        // Same selection next tick does not redraw.
        CHECK(w.tick(1150,in)==0&&h.order=="SHS");
        in.held=false;in.digit=0;
        CHECK(w.tick(1200,in)==3&&!w.open()&&w.sent()==1&&h.order=="SHSH");
        // Cooldown: immediate re-open and release within CooldownMs does not send.
        in.held=true;in.digit=1;CHECK(w.tick(1300,in)==0&&w.open()&&w.selected()==1);
        in.held=false;in.digit=0;CHECK(w.tick(1400,in)==0&&w.sent()==1);
        // After CooldownMs: sends again.
        in.held=true;in.digit=5;CHECK(w.tick(2300,in)==0&&w.open()&&w.selected()==5);
        in.held=false;in.digit=0;CHECK(w.tick(2350,in)==5&&w.sent()==2);
        // Neutral release (nothing picked) sends nothing.
        in.held=true;CHECK(w.tick(4000,in)==0&&w.open()&&w.selected()==0);
        in.held=false;CHECK(w.tick(4050,in)==0&&!w.open()&&w.sent()==2);}

    // 5. Mouse selection (screen +y down -> up selects 1, down selects 5; tiny motion stays in deadzone; reversal responds).
    {   FakeHud h;Wheel w(h.hud(),[](const std::string&){});
        Input in;in.allowed=true;in.held=true;
        CHECK(w.tick(1000,in)==0&&w.open());
        in.mouseDx=5;in.mouseDy=-5;CHECK(w.tick(1050,in)==0&&w.selected()==0);   // inside deadzone
        in.mouseDx=0;in.mouseDy=-40;CHECK(w.tick(1100,in)==0&&w.selected()==1);  // up = Ready
        in.mouseDx=0;in.mouseDy=100;CHECK(w.tick(1150,in)==0&&w.selected()==5);  // reversed down = Thanks
        in.held=false;in.mouseDx=in.mouseDy=0;CHECK(w.tick(1200,in)==5);}

    // 6. Right stick selection (stick +y up -> 1, +x right -> 3; inside deadzone -> 0).
    {   FakeHud h;Wheel w(h.hud(),[](const std::string&){});
        Input in;in.allowed=true;in.held=true;
        CHECK(w.tick(1000,in)==0&&w.open());
        in.stickX=0.1;in.stickY=0.1;CHECK(w.tick(1050,in)==0&&w.selected()==0);
        in.stickX=-0.9;in.stickY=0;CHECK(w.tick(1100,in)==0&&w.selected()==7);   // left = BTs here
        in.held=false;in.stickX=in.stickY=0;CHECK(w.tick(1150,in)==7);}

    // 7. Cancel on Escape or disallowed (game event / cutscene / typing) never sends, and waits for X release before re-opening.
    {   FakeHud h;Wheel w(h.hud(),[](const std::string&){});
        Input in;in.allowed=true;in.held=true;in.digit=2;
        CHECK(w.tick(1000,in)==0&&w.open()&&w.selected()==2);
        in.cancel=true;CHECK(w.tick(1050,in)==0&&!w.open());
        in.cancel=false;CHECK(w.tick(1100,in)==0&&!w.open());                    // still holding X: stays closed
        in.held=false;in.digit=0;CHECK(w.tick(1150,in)==0&&!w.open()&&w.sent()==0);
        // Re-open, then game event interrupts.
        in.held=true;in.digit=4;CHECK(w.tick(1200,in)==0&&w.open()&&w.selected()==4);
        in.allowed=false;CHECK(w.tick(1250,in)==0&&!w.open());
        in.allowed=true;CHECK(w.tick(1300,in)==0&&!w.open());                    // still holding X: stays closed
        in.held=false;in.digit=0;CHECK(w.tick(1350,in)==0&&w.sent()==0);
        // HUD not ready: stays closed.
        h.ready=false;in.held=true;in.allowed=true;CHECK(w.tick(1400,in)==0&&!w.open());}

    // 8. Bubbles: range, dedupe, replace per sender, 5 s expiry, keep() forgets absent players.
    {   Bubbles b;
        CHECK(!b.take(0,1,1,1000)&&!b.take(10,0,1,1000)&&!b.take(10,1,0,1000)&&!b.take(10,1,9,1000));
        CHECK(b.take(10,1,3,1000)&&b.active(10,1000)==3u&&b.shown(1000)==1);
        CHECK(!b.take(10,1,4,1050)&&b.active(10,1050)==3u);                      // duplicate (sender, serial) rejected
        CHECK(b.take(10,2,6,2000)&&b.active(10,2000)==6u&&b.shown(2000)==1);     // newer serial replaces older
        CHECK(b.active(10,2000+BubbleMs-1)==6u);
        CHECK(!b.active(10,2000+BubbleMs).has_value()&&b.shown(2000+BubbleMs)==0);
        CHECK(b.take(10,3,1,8000)&&b.take(20,1,8,8000)&&b.shown(8000)==2);
        b.keep({20});
        CHECK(!b.active(10,8100).has_value()&&b.active(20,8100)==8u&&b.shown(8100)==1);}

    if(!failures)std::puts("quickchat checks passed");
    return failures?1:0;
}
