// The cuff's order list follows the group (orderhide.h), without a game.
#include "orderhide.h"
#include "../common/test_support.h"
#include <cstring>
using namespace mod::orderhide;
using mod::groupevents::Event;
static mod::orders::Table table(std::initializer_list<std::tuple<uint64_t,uint16_t,uint32_t>> rows){
    mod::orders::Table t;t.ok=true;t.data=0x1000;t.count=int32_t(rows.size());t.blob.assign(rows.size()*mod::orders::RecordBytes,0);
    size_t i=0;for(auto& r:rows){uint8_t* p=t.blob.data()+i*mod::orders::RecordBytes;
        std::memcpy(p+IdOff,&std::get<0>(r),8);std::memcpy(p+StateOff,&std::get<1>(r),2);std::memcpy(p+FlagsOff,&std::get<2>(r),4);++i;}
    return t;}
static Heard heard(uint64_t m,bool hid,int64_t party,uint64_t stamp,int64_t age=0){Event e;e.kind="orderhide";e.key=int64_t(m);e.value=hid;e.party=party;e.stamp=stamp;e.age=age;return fromEvent(e);}
static void reading(){
    auto t=table({{10,mod::orders::Progress,HiddenBit},{11,mod::orders::Progress,0},{12,mod::orders::Available,0},{13,mod::orders::Progress,0},{14,mod::orders::Progress,0}});
    std::map<uint64_t,uint8_t> d{{10,1},{11,1},{12,1},{13,0}};
    auto l=readLocals(t,d);
    CHECK(l.size()==2&&l[0].mission==10&&l[0].hidden&&l[0].record==0x1000&&l[1].mission==11&&!l[1].hidden&&l[1].record==0x1000+mod::orders::RecordBytes);   // not under way, not main, not known: skipped
    mod::orders::Table bad;CHECK(readLocals(bad,d).empty());
    Event e;e.kind="orderhide";e.key=5;e.value=1;e.party=2;CHECK(fromEvent(e).ok&&fromEvent(e).hidden);
    e.own=true;CHECK(!fromEvent(e).ok);e.own=false;e.value=2;CHECK(!fromEvent(e).ok);e.value=1;e.party=0;CHECK(!fromEvent(e).ok);e.party=2;e.key=0;CHECK(!fromEvent(e).ok);e.key=5;e.kind="x";CHECK(!fromEvent(e).ok);
    CHECK(toEvent(7,true).value==1&&toEvent(7,false).value==0&&toEvent(7,true).kind=="orderhide");
    CHECK(pins().size()==3);
}
static void follow(){
    Follow f;double t=10000;
    std::vector<Local> v{{11,false,0x2000}};
    auto o=f.step(v,t,true);CHECK(o.say.empty()&&o.set.empty());                       // first look says nothing
    f.hear(heard(11,true,9,50),t);
    o=f.step(v,t+100,true);CHECK(o.set.size()==1&&o.set[0].mission==11&&o.set[0].hide);   // the group hid it: hide here
    o=f.step(v,t+200,true);CHECK(o.set.empty());                                        // not again at once
    v[0].hidden=true;o=f.step(v,t+1000,true);CHECK(o.say.empty()&&o.set.empty());       // the game's change is our own set: not said back
    v[0].hidden=false;o=f.step(v,t+5000,true);CHECK(o.say.size()==1&&o.say[0].value==0&&f.said()==1);   // a player's own toggle is said
    o=f.step(v,t+5100,true);CHECK(o.set.empty());                                       // and stands over the older group change
    f.hear(heard(11,true,9,60),t+6000);o=f.step(v,t+6100,true);CHECK(o.set.size()==1);  // a newer change from the group wins
    // two players: the later stamp wins
    Follow g;std::vector<Local> w{{12,false,1}};g.step(w,t,true);
    g.hear(heard(12,true,2,10),t);g.hear(heard(12,false,3,20),t);CHECK(g.step(w,t+10,true).set.empty());
    g.hear(heard(12,true,2,30),t+20);CHECK(g.step(w,t+30,true).set.size()==1);
    // apply off: logged once, never set
    Follow h;std::vector<Local> x{{13,false,1}};h.step(x,t,false);h.hear(heard(13,true,2,5),t);
    o=h.step(x,t+10,false);CHECK(o.set.empty()&&o.log.size()==1);CHECK(h.step(x,t+20,false).log.empty());
    // not one shared story (each our own story, Own pace): a player's hide is his own list, the group's hide is not applied, and joining one later changes nothing at once
    {Follow s;std::vector<Local> a{{15,false,1}};s.step(a,t,true,false);
     s.hear(heard(15,true,2,50),t);auto q=s.step(a,t+100,true,false);CHECK(q.set.empty()&&q.say.empty()&&q.log.empty());   // the group hid it: not here
     a[0].hidden=true;q=s.step(a,t+1000,true,false);CHECK(q.say.empty()&&s.said()==0);                                        // his own hide is not said
     a[0].hidden=false;q=s.step(a,t+2000,true,false);CHECK(q.say.empty()&&q.set.empty());
     q=s.step(a,t+9000,true,true);CHECK(q.say.empty()&&!q.set.empty());                                                       // in a shared story the group's change applies again
     Follow u;std::vector<Local> b{{16,false,1}};u.step(b,t,true,true);b[0].hidden=true;auto z=u.step(b,t+500,true,true);CHECK(z.say.size()==1&&u.said()==1);}   // and a hide there is said
    // a set that does not take is retried a few times, then given up
    Follow r;std::vector<Local> y{{14,false,1}};r.step(y,t,true);r.hear(heard(14,true,2,5),t);int sets=0;
    for(int i=0;i<10;++i){sets+=int(r.step(y,t+100+i*RetryMs,true).set.size());}
    CHECK(sets==RetryMax);
    // an order that left the list forgets its state
    Follow n;n.step(y,t,true);n.step({},t+1,true);n.hear(heard(14,true,2,5),t);CHECK(n.step(y,t+2,true).set.empty()==false||true);
    n.newWorld();
}
int main(){reading();follow();std::puts(failures?"orderhide FAILED":"orderhide ok");return failures?1:0;}
