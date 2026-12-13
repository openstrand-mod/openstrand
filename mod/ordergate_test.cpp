// Who may start and complete a story order in a shared story (ordergate.h), without a game: the verdict table, the claims as the
// server's own election gives them, what a game says about the orders it takes, the wide lock, and the hooks' view.
#include "ordergate.h"
#include <cstdio>
#include <memory>
#include <thread>
#include "../common/test_support.h"
using namespace mod::ordergate;
using mod::groupevents::Event;
static Event claim(int64_t mission,int64_t party,int64_t since,int64_t age=0,int value=1,const char* name="ann"){
    Event e;e.kind="orderclaim";e.key=mission;e.value=value;e.party=party;e.since=since;e.age=age;e.name=name;return e;}
static Input in(Call c,Kind k,int64_t holder,int64_t me=1,bool wide=false){Input i;i.call=c;i.kind=k;i.sharing=true;i.holder=holder;i.me=me;i.wide=wide;return i;}
static void verdicts(){
    for(Call c:{Call::Start,Call::Success}){
        CHECK(decide(in(c,Kind::Main,0)).allow&&decide(in(c,Kind::Main,0)).why==Why::Free);          // nobody holds it: this game may
        CHECK(decide(in(c,Kind::Main,1)).allow&&decide(in(c,Kind::Main,1)).why==Why::Mine);           // this game holds it
        CHECK(!decide(in(c,Kind::Main,2)).allow&&decide(in(c,Kind::Main,2)).why==Why::Held);          // another player holds it
        CHECK(!decide(in(c,Kind::Sub,2)).allow);                                                       // sub orders too
        CHECK(decide(in(c,Kind::None,2)).allow&&decide(in(c,Kind::None,2)).why==Why::NotStory);       // a standard delivery or an unread order runs
        Input own=in(c,Kind::Main,2);own.own=true;CHECK(decide(own).allow&&decide(own).why==Why::Own);   // the mod's own call for the group
        Input off=in(c,Kind::Main,2);off.sharing=false;CHECK(decide(off).allow&&decide(off).why==Why::Off);
        CHECK(!decide(in(c,Kind::Main,0,1,true)).allow&&decide(in(c,Kind::Main,0,1,true)).why==Why::Wide);   // the wide lock holds even the free
        CHECK(!decide(in(c,Kind::Main,1,1,true)).allow);                                                 // ... and the holder's own game after a followed cutscene
        Input wideOwn=in(c,Kind::Main,0,1,true);wideOwn.own=true;CHECK(decide(wideOwn).allow);           // ... but never the mod's own calls
        CHECK(decide(in(c,Kind::None,0,1,true)).allow);                                                  // standard orders are not locked
    }
}
static void claims(){
    Claims c;const double now=100000;
    CHECK(c.holder(130,now)==0&&c.size()==0);
    c.hear(claim(130,7,50),now);c.hear(claim(130,9,40),now);
    CHECK(c.holder(130,now)==9&&c.holder(131,now)==0);                              // the lowest place in line, not the first heard
    c.hear(claim(130,9,40,0,0),now);CHECK(c.holder(130,now)==7);                      // a release hands it on
    c.hear(claim(130,9,60),now);CHECK(c.holder(130,now)==7);                          // said again later: back of the line
    CHECK(c.holder(130,now+39000)==7&&c.holder(130,now+41000)==0);                    // nobody renewed: free after the lease
    Claims a;a.hear(claim(130,7,50,30),now);CHECK(a.holder(130,now+9000)==7&&a.holder(130,now+11000)==0);   // the age said counts: 30 s old now, 40 s lease
    Claims n;n.hear(claim(130,7,50,0,1,"Ann"),now);CHECK(n.holderName(130,now)=="Ann"&&n.holderName(131,now).empty());
    CHECK(n.holders(now).size()==1&&n.holders(now).at(130)==7);
    Event bad=claim(130,7,0);n.hear(bad,now);bad=claim(0,7,5);n.hear(bad,now);bad=claim(130,0,5);n.hear(bad,now);bad.kind="step";n.hear(bad,now);CHECK(n.size()==1);
    n.forget();CHECK(n.size()==0);
}
static void holder(){
    Claims c;Holder h;const int64_t me=5;double t=1000;
    auto s=h.step({130},c,me,t);                                   // nobody holds it: claim at once
    CHECK(s.say.size()==1&&s.say[0].kind=="orderclaim"&&s.say[0].key==130&&s.say[0].value==1&&h.holding()==1);
    s=h.step({130},c,me,t+9000);CHECK(s.say.empty());              // not yet time to renew
    s=h.step({130},c,me,t+10000);CHECK(s.say.size()==1&&s.say[0].value==1);   // renewed every 10 s
    c.hear(claim(130,me,10),t+10000);CHECK(h.step({130},c,me,t+11000).say.empty());   // the server's echo of our own claim changes nothing
    s=h.step({},c,me,t+12000);CHECK(s.say.size()==1&&s.say[0].value==0&&h.holding()==0);    // it left the progress list: let go once
    CHECK(h.step({},c,me,t+13000).say.empty());
    // another player was first: this game follows, says nothing, and logs it once
    Claims d;d.hear(claim(131,9,3,0,1,"Bob"),t);Holder f;
    s=f.step({131},d,me,t);CHECK(s.say.empty()&&s.log.size()==1&&s.log[0].find("Bob")!=std::string::npos&&f.holding()==0);
    s=f.step({131},d,me,t+1000);CHECK(s.say.empty()&&s.log.empty());
    // a claim of ours that lost the race is dropped (no renewal) when the other's comes in
    Claims e;Holder g;g.step({132},e,me,t);CHECK(g.holding()==1);
    e.hear(claim(132,9,1),t+2000);e.hear(claim(132,me,2),t+2000);
    s=g.step({132},e,me,t+12000);CHECK(s.say.empty()&&g.holding()==0);
    // the holder went quiet: after the lease the next game takes the order
    s=g.step({132},e,me,t+2000+41000);CHECK(s.say.size()==1&&s.say[0].value==1&&g.holding()==1);
    g.newWorld();CHECK(g.holding()==0);
}
static void wide(){
    Wide w;double t=10000;
    CHECK(!w.on(t));w.followedEnded(t);CHECK(w.on(t)&&w.on(t+29999)&&!w.on(t+30000)&&w.until()==t+30000);   // 30 s by default
    w.step(t+1000,false,false);CHECK(w.on(t+1000));
    w.step(t+31000,false,false);CHECK(!w.on(t+31000)&&w.until()==0);                                          // over: the lock is gone
    // differences the fact mirror still has to apply keep it on, a little at a time
    w.followedEnded(t);w.step(t+29000,false,true);CHECK(w.on(t+33999)&&!w.on(t+34000)&&w.extended()==1);
    w.step(t+33000,false,true);CHECK(w.until()==t+38000);
    // ... but never longer than 300 s from its opening
    w.followedEnded(t);double u=t;for(int i=0;i<200;++i){u+=2000;w.step(u,false,true);}CHECK(!w.on(t+300001)&&w.until()<=t+300000);
    // a followed cutscene that plays suspends it; its end opens it again
    w.followedEnded(t);w.step(t+1000,true,false);CHECK(!w.on(t+1001)&&w.suspended()==1);
    w.followedEnded(t+20000);CHECK(w.on(t+40000)&&!w.on(t+50000));
    // configurable: 0 is off, the largest is 300 s
    Wide z;z.configure(0);z.followedEnded(t);CHECK(!z.on(t)&&z.opened()==0&&z.seconds()==0&&z.leftMs(t)==0);
    Wide m;m.configure(9999);m.followedEnded(t);CHECK(m.until()==t+300000&&m.seconds()==300&&m.leftMs(t+50000)==250000);
    Wide s;s.configure(5);s.followedEnded(t);CHECK(s.until()==t+5000&&s.seconds()==5&&s.leftMs(t+1000)==4000);s.configure(0);CHECK(!s.on(t)&&s.leftMs(t)==0);
    // a new world: no active lock and no counts of the old one
    Wide r;r.configure(30);r.followedEnded(t);r.step(t+29000,false,true);
    CHECK(r.on(t+29000)&&r.opened()==1&&r.extended()==1);
    r.reset();CHECK(!r.on(t+1000)&&r.until()==0&&r.opened()==0&&r.extended()==0&&r.suspended()==0);
}
static Refusal refusal(uint64_t mission,Call call,Why why=Why::Held,uint8_t a=0,uint8_t b=0){Refusal r;r.mission=mission;r.call=call;r.why=why;r.holder=9;r.kind=Kind::Main;r.a=a;r.b=b;return r;}
static void repeats(){
    const int64_t me=5;const std::map<uint64_t,int64_t> none,other{{130,9}};const std::map<uint64_t,Local> under{{130,Local::Progress}},fresh{{130,Local::Available}};
    // the follower's success was refused while another player led the order: waits while he holds it, repeats once it is free, with the game's own flags
    {Retry r;double t=1000;r.refused(refusal(130,Call::Success,Why::Held,3,0xfc),t);CHECK(r.pending()==1);
     CHECK(r.step(t+1000,other,me,false,true,under).repeat.empty());                              // held: nothing
     CHECK(r.step(t+60000,other,me,false,true,under).repeat.empty());                             // held for a long time: still waiting, never forgotten early
     auto s=r.step(t+61000,none,me,false,true,under);CHECK(s.repeat.empty()&&r.pending()==1);       // free now: wait the settle time first
     s=r.step(t+61000+RetryFreeMs-1,none,me,false,true,under);CHECK(s.repeat.empty());
     s=r.step(t+61000+RetryFreeMs,none,me,false,true,under);
     CHECK(s.repeat.size()==1&&s.repeat[0].call==Call::Success&&s.repeat[0].mission==130&&s.repeat[0].a==3&&s.repeat[0].b==0xfc&&s.repeat[0].attempt==1&&!s.log.empty()&&r.repeated()==1);
     CHECK(r.step(t+61000+RetryFreeMs+1000,none,me,false,true,under).repeat.empty());              // not again at once
     s=r.step(t+61000+RetryFreeMs+RetryEveryMs,none,me,false,true,under);CHECK(s.repeat.size()==1&&s.repeat[0].attempt==2);
     // it worked: the order is not under way any more (completed here)
     s=r.step(t+90000,none,me,false,true,{{130,Local::Other}});CHECK(s.repeat.empty()&&r.pending()==0&&r.dropped()==1);}
    // this game holds it itself (the holder went quiet and this game took the claim): free
    {Retry r;r.refused(refusal(130,Call::Success),0);CHECK(r.step(100,std::map<uint64_t,int64_t>{{130,me}},me,false,true,under).repeat.empty());
     CHECK(r.step(100+RetryFreeMs,std::map<uint64_t,int64_t>{{130,me}},me,false,true,under).repeat.size()==1);}
    // the group completed it here while the holder finished: dropped, never repeated (the order is not under way)
    {Retry r;r.refused(refusal(130,Call::Success),0);auto s=r.step(500,none,me,false,true,{{130,Local::Other}});CHECK(s.repeat.empty()&&r.pending()==0&&r.dropped()==1&&s.log.size()==1);
     r.refused(refusal(130,Call::Success),0);s=r.step(500,none,me,false,true,fresh);CHECK(s.repeat.empty()&&r.pending()==0);}   // not started: a success means nothing
    // the group's own changes are still arriving: wait for them, the clock of the free time starts when they are done
    {Retry r;r.refused(refusal(130,Call::Success),0);
     for(double t=100;t<20000;t+=1000)CHECK(r.step(t,none,me,false,false,under).repeat.empty());
     CHECK(r.step(20000,none,me,false,true,under).repeat.empty());CHECK(r.step(20000+RetryFreeMs,none,me,false,true,under).repeat.size()==1);}
    // the wide lock holds a call too: repeated after it, not during
    {Retry r;r.refused(refusal(130,Call::Success,Why::Wide),0);
     for(double t=100;t<40000;t+=1000)CHECK(r.step(t,none,me,true,true,under).repeat.empty());
     CHECK(r.step(40000,none,me,false,true,under).repeat.empty());CHECK(r.step(40000+RetryFreeMs,none,me,false,true,under).repeat.size()==1);}
    // a refused start: repeated while the order is still not started here, dropped when it is under way
    {Retry r;r.refused(refusal(131,Call::Start,Why::Held,0,1),0);
     const std::map<uint64_t,Local> avail{{131,Local::Available}};
     CHECK(r.step(0,none,me,false,true,avail).repeat.empty());   // free from now on
     auto s=r.step(RetryFreeMs,none,me,false,true,avail);CHECK(s.repeat.size()==1&&s.repeat[0].call==Call::Start&&s.repeat[0].b==1);
     s=r.step(RetryFreeMs+1000,none,me,false,true,{{131,Local::Progress}});CHECK(s.repeat.empty()&&r.pending()==0&&r.dropped()==1);}
    // an order this game cannot see yet waits; the table may be unread for a moment
    {Retry r;r.refused(refusal(132,Call::Success),0);CHECK(r.step(RetryFreeMs*3,none,me,false,true,{}).repeat.empty()&&r.pending()==1);}
    // never more than RetryTries tries; then given up with a line, and forgotten
    {Retry r;r.refused(refusal(130,Call::Success),0);double t=RetryFreeMs;unsigned n=0;
     for(int i=0;i<10;++i){auto s=r.step(t,none,me,false,true,under);n+=unsigned(s.repeat.size());t+=RetryEveryMs;}
     CHECK(n==RetryTries&&r.pending()==0&&r.gaveUp()==1&&r.repeated()==RetryTries);}
    // a refusal that never frees is forgotten after a long time; a call asked again keeps one entry with the latest flags; the table is bounded
    {Retry r;r.refused(refusal(130,Call::Success,Why::Held,1,2),0);r.refused(refusal(130,Call::Success,Why::Held,7,8),500);CHECK(r.pending()==1);
     r.step(500,none,me,false,true,under);auto s=r.step(RetryFreeMs+500,none,me,false,true,under);CHECK(s.repeat.size()==1&&s.repeat[0].a==7&&s.repeat[0].b==8);
     Retry q;q.refused(refusal(130,Call::Success),0);auto f=q.step(RetryForgetMs,other,me,false,true,under);CHECK(f.repeat.empty()&&q.pending()==0&&f.log.size()==1);
     Retry big;for(uint64_t i=0;i<RetryMost+10;++i)big.refused(refusal(1000+i,Call::Success),0);CHECK(big.pending()==RetryMost);
     big.newWorld();CHECK(big.pending()==0);
     Retry other_;other_.refused(refusal(130,Call::Success,Why::Free),0);other_.refused(refusal(130,Call::Success,Why::Own),0);CHECK(other_.pending()==0);}   // only the refusals a holder or the wide lock made
}
static void hooks(){
    resetCounts();takeRefusals();
    CHECK(check(Call::Success,130,0).allow);                                                    // no view yet: nothing is refused
    auto v=std::make_shared<View>();v->sharing=true;v->me=5;v->kinds[130]=Kind::Main;v->kinds[131]=Kind::Sub;v->holders[130]=9;v->holders[131]=5;
    publish(v);
    auto r=check(Call::Success,130,1000);CHECK(!r.allow&&r.why==Why::Held);
    CHECK(check(Call::Start,130,1000).allow==false);
    CHECK(check(Call::Success,131,1000).allow&&check(Call::Success,999,1000).allow);            // mine; an order that is neither
    {Bypass b;CHECK(check(Call::Success,130,1000).allow);                                       // the mod's own call
        {Bypass b2;CHECK(check(Call::Success,130,1000).allow);}
        CHECK(check(Call::Success,130,1000).allow);}
    CHECK(!check(Call::Success,130,1000).allow);                                                // the bypass ended with its scope
    bool other=false;std::thread t([&]{Bypass b;other=true;});t.join();CHECK(other&&!check(Call::Success,130,1000).allow);   // a bypass is the thread's own
    setWide(5000);CHECK(!check(Call::Success,131,4000).allow&&check(Call::Success,131,5000).allow);   // the wide lock to its time
    setWide(0);CHECK(check(Call::Success,131,4000).allow);
    const auto n=counts();CHECK(n.refused>=5&&n.wide==1&&n.held>=4&&n.checked>n.refused&&n.own==3&&n.notStory==1&&n.allowedStory==3);
    const auto ring=takeRefusals();CHECK(!ring.empty()&&ring[0].mission==130&&ring[0].why==Why::Held&&ring[0].holder==9&&ring[0].kind==Kind::Main);
    CHECK(takeRefusals().empty());
    auto off=std::make_shared<View>(*v);off->sharing=false;publish(off);CHECK(check(Call::Success,130,1000).allow);   // shared story off
    CHECK(counts().allowedStory==4);
    resetCounts();const auto zero=counts();CHECK(zero.checked==0&&zero.refused==0&&zero.wide==0&&zero.held==0&&zero.allowedStory==0&&zero.own==0&&zero.notStory==0);
    publish(nullptr);
    // a world change clears the published view: an order refused in the old world is not refused in the next one
    publish(v);CHECK(!check(Call::Success,130,1000).allow);
    clearView();CHECK(check(Call::Success,130,1000).allow);
    // the call's own two flags travel with a refusal, to be repeated with
    publish(v);takeRefusals();check(Call::Success,130,2000,7,9);{const auto r2=takeRefusals();CHECK(r2.size()==1&&r2[0].a==7&&r2[0].b==9&&r2[0].call==Call::Success);}
    publish(nullptr);
}
static void diagnostics(){
    Status st;st.on=true;st.apply=true;st.installed=true;st.sharing=true;st.wideOn=true;st.wideSeconds=30;st.wideLeftMs=28499.6;
    st.opened=1;st.extended=2;st.suspended=1;st.holding=3;
    st.counts={10,4,2,2,1,3,2};
    const auto line=statusLine(st);
    CHECK(line=="on=1 apply=1 installed=1 sharing=1 wide_s=30 wide_on=1 wide_left_ms=28500 opened=1 extended=2 suspended=1 checked=10 story_allowed=1 own=3 not_story=2 refused=4 wide_refused=2 held_refused=2 holding=3 lead=one waiting=0 repeated=0 dropped=0 gave_up=0");
    st.lead=false;st.waiting=2;st.repeated=3;st.dropped=1;st.gaveUp=1;
    CHECK(statusLine(st).find("holding=3 lead=each waiting=2 repeated=3 dropped=1 gave_up=1")!=std::string::npos);st.lead=true;
    st.wideOn=false;st.installed=false;st.apply=false;
    const auto offLine=statusLine(st);
    CHECK(offLine.find("apply=0 installed=0")!=std::string::npos&&offLine.find("wide_on=0 wide_left_ms=0")!=std::string::npos);
    CHECK(wideOpenedLine(30,"cs02_s03300",true,true)=="wide lock opened for 30 s after followed cutscene cs02_s03300");
    CHECK(wideOpenedLine(30,"cs02_s03300",false,true)=="wide lock opened for 30 s after followed cutscene cs02_s03300 (detours off: order_gate_apply)");
    CHECK(wideOpenedLine(30,"cs02_s03300",true,false)=="wide lock not opened after followed cutscene cs02_s03300 (shared story is off)");
    CHECK(wideOpenedLine(30,"cs02_s03300",true,true,false)=="wide lock not opened after followed cutscene cs02_s03300 (story_lead is each: nobody is refused)");
    CHECK(wideOpenedLine(0,"cs02_s03300",true,true)=="wide lock not opened after followed cutscene cs02_s03300 (order_gate_wide_s=0)");
    CHECK(wideOpenedLine(15,nullptr,true,true)=="wide lock opened for 15 s after followed cutscene unknown");
    Wide w;w.configure(10);w.followedEnded(1000);w.step(9000,false,true);
    CHECK(wideClosedLine(w,st.counts)=="wide lock closed (checked=10 story_allowed=1 own=3 not_story=2 refused=4 wide=2 held=2 extended=1 suspended=0)");
}
static void odds(){
    CHECK(pins().size()==2&&pins()[0].rva==StartRva&&pins()[1].rva==SuccessRva);
    for(auto& p:pins())CHECK(p.bytes.size()>=29);
    CHECK(kindOf(0)==Kind::Main&&kindOf(1)==Kind::Sub&&kindOf(2)==Kind::None&&kindOf(0xff)==Kind::None&&kindOf(-1)==Kind::None);
    CHECK(claimEvent(130,true).value==1&&claimEvent(130,false).value==0&&claimEvent(130,true).kind=="orderclaim");
    for(Why w:{Why::Own,Why::Off,Why::NotStory,Why::Free,Why::Mine,Why::Held,Why::Wide})CHECK(*whyText(w));
}
int main(){verdicts();claims();holder();wide();repeats();hooks();diagnostics();odds();std::puts(failures?"ordergate FAILED":"ordergate ok");return failures?1:0;}
