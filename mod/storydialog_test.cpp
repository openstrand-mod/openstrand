// The decision dialogs (storydialog.h) without a game: a fake port stands for the game's common dialogue.
#include "storydialog.h"
#include <cstdio>
using namespace mod::storydialog;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"storydialog oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
struct Fake:Port {
    bool up=false,current=false,slotsIn=false,cancelled=false,overOpened=false;int chosen=-1;unsigned opens=0,restores=0,closes=0,titles=0;
    std::string refuse;std::vector<std::u16string> rows;std::u16string title;bool titleWorks=true;bool neverCurrent=false;
    std::string open(const std::vector<std::u16string>& r,const std::u16string& t,bool over) override {
        if(!refuse.empty())return refuse;
        overOpened=over;++opens;up=true;current=!neverCurrent;slotsIn=true;chosen=-1;cancelled=false;rows=r;title=t;return "";}
    bool retitle(const std::u16string& t) override {++titles;title=t;return titleWorks;}
    void close() override {++closes;up=false;current=false;}
    void restore() override {++restores;slotsIn=false;}
    Seen seen() override {return {up,current,chosen,cancelled};}
    void pick(int row){chosen=row;up=false;current=false;}
    void backOut(){up=false;current=false;}
};
static Env ok(){Env e;e.known=true;return e;}
static Want want(const std::string& id,uint64_t deadline=0){Want w;w.id=id;w.title="Title "+id;w.rows={"Agree","Decline","Later"};w.deadline=deadline;return w;}
static void opening(){
    Dialogs d;Fake f;
    auto r=d.step(1000,{want("a")},ok(),f);CHECK(r.empty()&&f.opens==1&&d.up()&&f.slotsIn);
    CHECK(f.rows.size()==3&&f.title==wide("Title a"));
    // one dialogue at a time: a second want waits
    d.step(1100,{want("a"),want("b")},ok(),f);CHECK(f.opens==1&&d.activeId()=="a");
    // the focused row is routed back, the slots go back
    f.pick(1);r=d.step(1200,{want("a"),want("b")},ok(),f);
    CHECK(r.size()==1&&r[0].id=="a"&&r[0].outcome==Outcome::Row&&r[0].row==1&&!d.up()&&!f.slotsIn&&f.restores>=1);
    // the next one opens once the first is gone
    d.step(1300,{want("b")},ok(),f);CHECK(f.opens==2&&d.activeId()=="b");
    // rows: 1 and 5 are refused, 2 and 4 are fine
    {Dialogs e;Fake g;Want w=want("x");w.rows={"One"};CHECK(e.step(0,{w},ok(),g).empty()&&g.opens==0);w.rows={"1","2","3","4","5"};e.step(0,{w},ok(),g);CHECK(g.opens==0);
     w.rows={"1","2","3","4"};e.step(0,{w},ok(),g);CHECK(g.opens==1);}
}
static void screens(){
    // never during a cutscene, loading, Game Over, a pause, another page or a busy UI; a terminal menu only when allowed
    for(int k=0;k<8;++k){Dialogs d;Fake f;Env e=ok();
        switch(k){case 0:e.cutscene=true;break;case 1:e.loading=true;break;case 2:e.gameOver=true;break;case 3:e.paused=true;break;case 4:e.pageUp=true;break;case 5:e.busy=true;break;case 6:e.menu=true;break;default:e.known=false;}
        d.step(1000,{want("a")},e,f);CHECK(f.opens==0&&!d.up());
        d.step(2000,{want("a")},ok(),f);CHECK(f.opens==1);}   // and it comes when the screen is free
    {Dialogs d;Fake f;Env e=ok();e.menu=true;Want w=want("a");w.overMenu=true;d.step(1000,{w},e,f);CHECK(f.opens==1&&f.overOpened);}
    {Dialogs d;Fake f;d.step(1000,{want("a")},ok(),f);CHECK(f.opens==1&&!f.overOpened);}
    // over a menu that never showed it: not tried there again, waits for a free screen
    {Dialogs d;Fake f;f.neverCurrent=true;Env e=ok();e.menu=true;Want w=want("a");w.overMenu=true;d.step(1000,{w},e,f);
     f.up=false;d.step(1000+NeverOpenedMs,{w},e,f);CHECK(!d.up()&&f.restores>=1);
     f.neverCurrent=false;d.step(1000+NeverOpenedMs+RetryMs,{w},e,f);CHECK(f.opens==1);   // still the menu: not over it any more
     d.step(1000+NeverOpenedMs+RetryMs,{w},ok(),f);CHECK(f.opens==2);}
    // a refusal waits and tries again
    {Dialogs d;Fake f;f.refuse="busy";d.step(1000,{want("a")},ok(),f);d.step(1500,{want("a")},ok(),f);CHECK(f.opens==0);
     f.refuse.clear();d.step(1000+RetryMs-1,{want("a")},ok(),f);CHECK(f.opens==0);d.step(1000+RetryMs,{want("a")},ok(),f);CHECK(f.opens==1);}
    // priority
    {Dialogs d;Fake f;auto a=want("a"),b=want("b");b.priority=5;d.step(1000,{a,b},ok(),f);CHECK(d.activeId()=="b");}
}
static void ending(){
    // backed out: later, no answer to the question
    {Dialogs d;Fake f;d.step(1000,{want("a")},ok(),f);f.backOut();auto r=d.step(1100,{want("a")},ok(),f);
     CHECK(r.size()==1&&r[0].outcome==Outcome::Later&&!f.slotsIn&&!d.up());}
    // the game closed it for a cutscene: nothing was answered and it comes back
    {Dialogs d;Fake f;d.step(1000,{want("a")},ok(),f);f.backOut();Env e=ok();e.cutscene=true;auto r=d.step(1100,{want("a")},e,f);
     CHECK(r.empty()&&!f.slotsIn&&!d.up());d.step(5000,{want("a")},ok(),f);CHECK(f.opens==2);}
    // the cutscene starts while it is up: it is closed by us and comes back
    {Dialogs d;Fake f;d.step(1000,{want("a")},ok(),f);Env e=ok();e.cutscene=true;d.step(1100,{want("a")},e,f);CHECK(f.closes==1);
     auto r=d.step(1200,{want("a")},e,f);CHECK(r.empty()&&!d.up()&&!f.slotsIn);}
    // the want is gone (the question was answered elsewhere): closed, no answer
    {Dialogs d;Fake f;d.step(1000,{want("a")},ok(),f);d.step(1100,{},ok(),f);CHECK(f.closes==1);auto r=d.step(1200,{},ok(),f);CHECK(r.empty()&&!d.up()&&!f.slotsIn);}
    // the time runs out
    {Dialogs d;Fake f;d.step(1000,{want("a",5000)},ok(),f);auto r=d.step(4999,{want("a",5000)},ok(),f);CHECK(r.empty()&&d.up());
     r=d.step(5000,{want("a",5000)},ok(),f);CHECK(r.size()==1&&r[0].outcome==Outcome::Timeout&&f.closes==1);d.step(5100,{want("a",5000)},ok(),f);CHECK(!d.up()&&!f.slotsIn);}
    // a want already past its time never opens
    {Dialogs d;Fake f;d.step(6000,{want("a",5000)},ok(),f);CHECK(f.opens==0);}
    // the game never takes it down: the slots go back anyway
    {Dialogs d;Fake f;d.step(1000,{want("a")},ok(),f);d.step(1100,{},ok(),f);f.up=f.current=true;d.step(1000+NeverOpenedMs+10000,{},ok(),f);CHECK(!f.slotsIn&&!d.up());}
    // unload with a dialogue up, and without
    {Dialogs d;Fake f;d.step(1000,{want("a")},ok(),f);d.shutdown(f);CHECK(!f.slotsIn&&f.closes==1&&!d.up());}
    {Dialogs d;Fake f;f.slotsIn=true;d.shutdown(f);CHECK(!f.slotsIn);}
}
static void titles(){
    Dialogs d;Fake f;auto w=want("a");d.step(1000,{w},ok(),f);
    w.title="Title a 40 s";d.step(1500,{w},ok(),f);CHECK(f.titles==0);   // at most one a second
    d.step(2000,{w},ok(),f);CHECK(f.titles==1&&f.title==wide("Title a 40 s"));
    d.step(2500,{w},ok(),f);CHECK(f.titles==1);   // same text: nothing to write
    f.titleWorks=false;w.title="Title a 39 s";d.step(3000,{w},ok(),f);CHECK(f.titles==2&&d.up());   // a title that cannot be written changes nothing else
    // utf-8 comes out as the game's wide text
    CHECK(wide("a\xc3\xa9\xe2\x82\xac")==std::u16string(u"aé€")&&wide("\xf0\x9f\x98\x80")==std::u16string(u"\xd83d\xde00"));
}
int main(){
    opening();screens();ending();titles();
    if(failures){std::fprintf(stderr,"%u storydialog oracle failures\n",failures);return 1;}
    std::puts("storydialog: open, screens, answers, timeout, unload and titles passed");return 0;
}
