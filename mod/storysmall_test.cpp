// Title flow, difficulty match and subtitle relay rules (titleflow.h, settingsmatch.h, subrelay.h), without a game.
#include "titleflow.h"
#include "settingsmatch.h"
#include "subrelay.h"
#include "../common/test_support.h"
using mod::groupevents::Event;
static void title(){
    using namespace mod::titleflow;
    auto a=parse("3 12");CHECK(a&&a->type==3&&a->index==12);
    CHECK(parse(" 0,0 ")&&parse("15 999"));
    CHECK(!parse("")&&!parse("3")&&!parse("16 1")&&!parse("1 1000")&&!parse("a b")&&!parse("1 2 3")&&!parse("-1 2")&&!parse("99999999999 1"));
    CHECK(skipSplash(true,0,1,false)&&!skipSplash(false,0,1,false)&&!skipSplash(true,1,1,false)&&!skipSplash(true,0,2,false)&&!skipSplash(true,0,1,true));
}
static Event setting(int64_t id,int64_t v,int64_t party,const char* name){Event e=mod::settingsmatch::toEvent(id,v);e.party=party;e.name=name;return e;}
static void match(){
    using namespace mod::settingsmatch;
    Book b;b.mine(Difficulty,1);
    CHECK(b.differences(Difficulty).empty()&&b.warn(Difficulty).empty());
    b.hear(setting(1,1,2,"Ann"));CHECK(b.differences(1).empty());
    b.hear(setting(1,2,3,"Bob"));auto d=b.differences(1);CHECK(d.size()==1&&d[0]=="Bob=2");
    auto w=b.warn(1);CHECK(w.find("Bob=2")!=std::string::npos&&w.find("here 1")!=std::string::npos);
    CHECK(b.warn(1).empty());                                   // said once per change
    b.hear(setting(1,1,3,"Bob"));CHECK(b.differences(1).empty()&&b.warn(1).empty());   // they match again: nothing to warn
    Event own=setting(1,3,4,"Cy");own.own=true;b.hear(own);Event bad=setting(99,1,4,"Cy");b.hear(bad);bad=setting(1,5000,4,"Cy");b.hear(bad);bad=setting(1,1,0,"Cy");b.hear(bad);CHECK(b.differences(1).empty());
}
static void subs(){
    using namespace mod::subrelay;
    uint8_t k1[16]={1,2,3},k2[16]={1,2,4};CHECK(hashKey(k1)!=hashKey(k2)&&hashKey(k1)==hashKey(k1)&&hashKey(k1)<=(1ull<<52)-1);
    Line l;l.key=hashKey(k1);l.text="Hello";l.speaker="Sam";l.kind=1;l.word5=5;l.word6=6;l.mode=2;
    Event e=show(l);e.party=2;CHECK(e.kind=="subtitle"&&e.value==1&&e.data.size()==4);
    Book b;Line got;CHECK(b.hear(e,got)&&got.text=="Hello"&&got.speaker=="Sam"&&got.word5==5&&got.word6==6&&got.mode==2&&got.kind==1&&b.shown()==1);
    CHECK(!b.hear(e,got));                                       // a repeat is not shown twice
    Event r=remove(l.key);r.party=2;uint64_t rk=0;CHECK(b.removeOf(r,rk)&&rk==l.key&&b.shown()==0&&!b.removeOf(r,rk));
    CHECK(b.hear(e,got));                                        // after the remove it shows again
    Book c;c.localShown(l.key);CHECK(!c.hear(e,got));            // this game plays the scene itself
    c.localRemoved(l.key);CHECK(c.hear(e,got));
    Event own=e;own.own=true;Book d;CHECK(!d.hear(own,got));
    Event odd=e;odd.data.pop_back();CHECK(!d.hear(odd,got));
}
int main(){title();match();subs();std::puts(failures?"storysmall FAILED":"storysmall ok");return failures?1:0;}
