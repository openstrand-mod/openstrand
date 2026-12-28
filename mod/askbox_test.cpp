// The mod's questions on a card of the overlay (askbox.h) and who has the keys meanwhile (cardhands.h), without a game.
#include "askbox.h"
#include "cardhands.h"
#define TEST_LABEL "askbox"
#include "../common/test_support.h"
using namespace mod::askbox;using mod::dialog::NoAnswer;using mod::dialog::Dismissed;
namespace {
constexpr uint64_t T=1000000;
void reading(){
    auto p=parts("Waiting for your friends: 1 of 3 agreed (45 s)");CHECK(p.head.empty()&&p.text=="Waiting for your friends: 1 of 3 agreed"&&p.left=="45 s");
    p=parts("Bea wants to finish Order No. 27 early: 2 cases not delivered (Mountain Knot City). Agree? (9 s)");CHECK(p.left=="9 s"&&p.text.find("(Mountain Knot City). Agree?")!=std::string::npos);
    p=parts("Is it there (at the Farm)");CHECK(p.left.empty()&&p.text=="Is it there (at the Farm)");
    p=parts("\xE5\x90\x8C\xE6\x84\x8F\xEF\xBC\x9F\xEF\xBC\x88" "45 \xE7\xA7\x92\xEF\xBC\x89");CHECK(p.left=="45 \xE7\xA7\x92"&&p.text=="\xE5\x90\x8C\xE6\x84\x8F\xEF\xBC\x9F");
    p=parts("Bea\n\nThe road is out.\nGo round.");CHECK(p.head=="Bea"&&p.text=="The road is out.\nGo round."&&p.left.empty());
    CHECK(parts("").text.empty()&&parts(")").text==")");}
void answering(){
    Box b;CHECK(!b.up()&&b.take()==NoAnswer&&!b.key(Key::Enter,T)&&!b.picture().on);
    b.ask(Whose::Page,"One?",{"a","b","c"},1,T);CHECK(b.up()&&b.picture().on&&b.picture().row==1&&b.take()==NoAnswer);
    CHECK(!b.key(Key::Enter,T+QuietMs-1)&&!b.key(Key::Back,T+10)&&!b.pick(0,T+10)&&b.up());           // the key was meant for the game
    CHECK(b.key(Key::Down,T+10)&&b.picture().row==2&&b.key(Key::Down,T+10)&&b.picture().row==0&&b.key(Key::Up,T+10)&&b.picture().row==2);
    CHECK(b.over(0)&&!b.over(0)&&!b.over(3)&&b.picture().row==0);
    CHECK(b.key(Key::Enter,T+QuietMs)&&!b.up()&&b.chosen()==0&&b.take()==0&&b.take()==NoAnswer);
    b.ask(Whose::Page,"Two?",{"a","b"},7,T);CHECK(b.picture().row==1&&b.chosen()==-1&&!b.pick(2,T+QuietMs)&&b.pick(0,T+QuietMs)&&b.take()==0);
    b.ask(Whose::Page,"Three?",{"a","b"},0,T);CHECK(b.key(Key::Back,T+QuietMs)&&b.cancelled()&&b.take()==Dismissed&&b.take()==NoAnswer);
    b.ask(Whose::Page,"Four?",{"Close"},0,T);CHECK(b.picture().keys.size()==1&&b.picture().keys[0].first=="Enter");b.hands(true);CHECK(b.picture().keys[0].first=="A");}
void undrawn(){
    Box b;b.ask(Whose::Page,"?",{"a"},0,T);
    b.drawn(false,false,T+9000);b.drawn(true,false,T+9000+UnseenMs-1);CHECK(b.up()&&!b.native(T+9000));   // it waited for its turn: not the overlay's fault
    b.drawn(true,false,T+9000+UnseenMs);CHECK(!b.up()&&b.native(T+9000+UnseenMs)&&!b.native(T+9000+UnseenMs+NativeMs)&&b.take()==Dismissed);
    b.ask(Whose::Page,"?",{"a"},0,T);b.drawn(true,true,T+100);b.drawn(true,false,T+99999);CHECK(b.up()&&b.seen());}
struct Game { bool free=true,up=false;unsigned opened=0,answer=NoAnswer;
    mod::dialog::Api api(){mod::dialog::Api a;a.free=[this]{return free;};a.open=[this](const mod::dialog::Request&){++opened;return true;};a.showing=[this]{return up;};a.take=[this]{return std::exchange(answer,NoAnswer);};return a;} };
void pages(){
    Game g;auto box=std::make_shared<Box>();bool able=true,here=true;uint64_t now=T;const Way way{[&]{return able;},[&]{return here;},[&]{return now;}};
    auto a=over(g.api(),box,way);mod::dialog::Request r;r.body=u"Caf\u00e9\n\nText";r.rows={u"Next",u"Close"};r.start=1;
    CHECK(a.free()&&a.open(r)&&!g.opened&&box->up()&&!a.free()&&a.showing()&&!a.open(r));
    CHECK(box->picture().head=="Caf\xC3\xA9"&&box->picture().text=="Text"&&box->picture().row==1);
    now+=QuietMs;box->key(Key::Enter,now);CHECK(a.take()==1&&a.take()==NoAnswer&&!a.showing()&&a.free());
    here=false;CHECK(!a.free()&&!a.open(r)&&!g.opened);here=true;g.free=false;CHECK(!a.free());g.free=true;    // the game's own menu is up
    able=false;here=false;CHECK(a.free()&&a.open(r)&&g.opened==1);g.answer=0;CHECK(a.take()==0);              // no overlay: as before
    able=here=true;a.open(r);box->drawn(true,false,now+UnseenMs);now+=UnseenMs;CHECK(a.take()==Dismissed&&a.free()&&a.open(r)&&g.opened==2);
    // A game without such a dialogue has the card alone.
    auto bare=std::make_shared<Box>();auto b=over(mod::dialog::Api{},bare,way);CHECK(b.free()&&b.open(r)&&bare->up()&&b.take()==NoAnswer);able=false;auto c=over(mod::dialog::Api{},std::make_shared<Box>(),way);CHECK(!c.free()&&!c.open(r));}
struct Fake : mod::storydialog::Port { unsigned opened=0,closed=0,locks=0,unlocks=0;bool up=false;
    std::string open(const std::vector<std::u16string>&,const std::u16string&,bool) override {++opened;up=true;return {};}
    bool retitle(const std::u16string&) override {return true;}
    void close() override {++closed;up=false;}
    void restore() override {}
    mod::storydialog::Seen seen() override {return {up,up,-1,false};}
    bool lockControls() override {++locks;return true;}
    void unlockControls() override {++unlocks;} };
void story(){
    using namespace mod::storydialog;auto box=std::make_shared<Box>();bool able=true,here=true;uint64_t now=T;const Way way{[&]{return able;},[&]{return here;},[&]{return now;}};
    auto fake=std::make_unique<Fake>();auto& game=*fake;auto port=mod::askbox::over(std::move(fake),box,way);Dialogs d;Env env;env.known=true;
    Want w;w.id="q1";w.title="Keep it? (60 s)";w.rows={"Put it aside","Keep it"};w.deadline=now+60000;
    here=false;CHECK(d.step(now,{w},env,*port).empty()&&!d.up()&&!game.opened);                          // he has something else before him: it waits
    here=true;now+=RetryMs;d.step(now,{w},env,*port);CHECK(d.up()&&box->up()&&!game.opened&&!game.locks&&box->picture().row==1&&box->picture().left=="60 s");
    box->drawn(true,true,now);w.title="Keep it? (58 s)";now+=RetitleMs;d.step(now,{w},env,*port);CHECK(box->picture().left=="58 s");
    box->key(Key::Up,now);box->key(Key::Enter,now);auto r=d.step(now,{w},env,*port);CHECK(r.size()==1&&r[0].outcome==Outcome::Row&&r[0].row==0&&!d.up());
    // Backed out of, out of time, and taken back.
    w.id="q2";d.step(now,{w},env,*port);box->drawn(true,true,now);d.step(now,{w},env,*port);now+=QuietMs;box->key(Key::Back,now);r=d.step(now,{w},env,*port);CHECK(r.size()==1&&r[0].outcome==Outcome::Later&&!d.up());
    w.id="q3";d.step(now,{w},env,*port);box->drawn(true,true,now);CHECK(d.up());now=w.deadline;r=d.step(now,{w},env,*port);CHECK(r.size()==1&&r[0].outcome==Outcome::Timeout&&!box->up());d.step(now,{},env,*port);CHECK(!d.up());
    w.id="q4";w.deadline=0;d.step(now,{w},env,*port);box->drawn(true,true,now);CHECK(box->up());d.step(now,{},env,*port);CHECK(!box->up());d.step(now,{},env,*port);CHECK(!d.up());
    // A page of the mod's is no answer to it, and it does not write over one.
    box->ask(Whose::Page,"P",{"Close"},0,now);d.step(now,{w},env,*port);CHECK(!d.up()&&box->picture().text=="P");box->close();
    // Never drawn: no answer; the game's dialogue asks the next time.
    now+=RetryMs;d.step(now,{w},env,*port);CHECK(d.up()&&box->up());now+=UnseenMs;box->drawn(true,false,now);CHECK(!box->up());
    now+=NeverOpenedMs-UnseenMs;r=d.step(now,{w},env,*port);CHECK(r.empty()&&!d.up());now+=RetryMs;d.step(now,{w},env,*port);CHECK(d.up()&&game.opened==1&&game.locks==1&&!box->up());
    d.shutdown(*port);CHECK(game.closed==1&&game.unlocks==1);}
void hands(){
    using namespace mod::cardhands;std::vector<mod::chat::Press> typed;bool keys=false;int dx=0,dy=0,wheel=0,locks=0;
    Hands h({[&]{return keys=true;},[&]{keys=false;},[&]{return std::exchange(typed,{});}},{[]{return true;},[]{},[&]{mod::spectate::InputSample s;s.mouseDx=std::exchange(dx,0);s.mouseDy=std::exchange(dy,0);s.wheel=std::exchange(wheel,0);return s;}});
    h.lock({[&]{++locks;return true;},[&]{--locks;}});bool button=true;const auto down=[&](unsigned vk){return vk==1&&button;};
    typed={{mod::chat::Press::Enter}};CHECK(h.look(0x1000,down).keys.empty());typed.clear();
    h.hold(true);CHECK(keys&&locks==1&&h.held());auto d=h.look(0x1000|0x2000,down);CHECK(d.keys.empty()&&!d.click&&!d.pad);   // what opened it, still held
    d=h.look(0x1000,down);CHECK(d.keys.empty()&&!d.click);d=h.look(0x1000|0x0002|0x4000,down);CHECK(d.pad&&d.keys.size()==2&&d.keys[0].is==Press::More&&d.keys[1].is==Press::Down&&d.keys[1].pad);
    typed={{mod::chat::Press::Escape},{mod::chat::Press::Char,u'3'},{mod::chat::Press::Char,u'x'}};d=h.look(0,down);CHECK(d.keys.size()==2&&d.keys[0].is==Press::Back&&!d.keys[0].pad&&d.keys[1].is==Press::Digit&&d.keys[1].digit==3);
    // Let go only once nothing is pressed any more.
    h.hold(false);CHECK(!keys);h.settle(0,down,T);h.settle(0,down,T+1000);CHECK(locks==1);button=false;h.settle(0,down,T+1100);h.settle(0,down,T+1100+mod::dialog::Hold::SettleMs);CHECK(locks==0);
    h.hold(true);h.release();CHECK(locks==0&&!keys);
    h.hold(true);keys=true;h.hold(false,true);CHECK(keys);
    // The pointer. On a slow computer the mouse has moved and clicked before the next frame: the click counts where it is by then.
    Hands m({[]{return true;},[]{},[]{return std::vector<mod::chat::Press>{};}},{[]{return true;},[]{},[&]{mod::spectate::InputSample s;s.mouseDx=std::exchange(dx,0);s.mouseDy=std::exchange(dy,0);return s;}},[]{return std::pair(1920u,1080u);});
    button=false;m.hold(true);m.look(0,down);dx=100;dy=-60;m.frame();d=m.look(0,down);CHECK(d.pointed&&d.x==1110&&d.y==450&&!d.click);
    dx=-200;button=true;d=m.look(0,down);CHECK(d.click&&d.x==810&&d.y==450);d=m.look(0,down);CHECK(!d.click);}                                                // somebody is typing: they keep the keyboard
}
int main(){reading();answering();undrawn();pages();story();hands();if(failures)return 1;std::puts("askbox test ok");}
