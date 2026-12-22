#include "cards.h"
#include "../common/test_support.h"
using namespace mod::cards;
int main(){
    TitleFacts t;CHECK(title(t).title.find("your own")!=std::string::npos&&title(t).tip.empty());
    t.group=true;CHECK(title(t).rows[0].text.find("own story")!=std::string::npos);
    t.shared=t.host=true;t.focus="itm_new_game";t.groupKey="F4";t.statusKey="F5";auto g=title(t);
    CHECK(g.rows.size()==2&&!g.rows[0].now&&g.rows[1].now&&!g.waits&&g.tip=="In the game: hold F4 for your group, F5 for what works.");
    t.here={"Ann"};CHECK(title(t).rows[0].text.find("load in with you")!=std::string::npos&&title(t).here.size()==1);
    // A guest: waits while the host is on the title, else goes in; the host's new game comes first.
    t.host=false;t.hostSeen=t.hostWaits=true;t.hostName="Ann";g=title(t);CHECK(g.waits&&g.title=="You joined Ann"&&g.rows[0].text.find("When Ann")==0);
    t.newGame=true;g=title(t);CHECK(!g.waits&&g.rows.size()==1&&g.rows[0].name=="New Game");
    t.newGame=t.hostWaits=false;CHECK(title(t).rows[0].text.find("Go in now. Ann")==0);t.hostSeen=false;t.hostName.clear();CHECK(title(t).title=="You joined a friend");
    MatchFacts m;m.sides=true;m.rows={{"Orange",1,30,false},{"Blue",0,12,true}};m.to=100;m.timed=true;m.leftMs=65001;m.next="Zone";m.metres=37.4;
    auto s=match(m);CHECK(s.sides.size()==2&&s.sides[0].mine&&s.sides[0].points==12&&s.clock=="1:06"&&!s.hurry&&s.zone=="Zone  37 m"&&s.big.empty());
    m.leftMs=9000;m.zone=MatchFacts::Zone::Contested;s=match(m);CHECK(s.clock=="0:09"&&s.hurry&&s.beat&&s.zone=="Contested");
    m.out=6;m.outOf=8;s=match(m);CHECK(s.count==6&&s.part==.75f&&s.zone.empty());
    m.out=0;m.over=m.won=true;m.outcome="Your side wins, 100 points to 30.";s=match(m);CHECK(s.big==m.outcome&&s.bigColor==s.sides[0].color&&!s.count);
    m={};m.rows={{"a",0,9,false},{"b",0,8,false},{"c",0,7,false},{"d",0,6,false},{"me",0,1,true}};s=match(m);CHECK(s.sides.size()==4&&s.sides[0].name=="me"&&s.sides[3].name=="c"&&s.clock.empty());
    m.together=true;s=match(m);CHECK(s.sides.size()==1&&s.sides[0].points==31);
    if(!failures)std::puts("cards: the title says whose game it is and what to choose; the scoreboard puts his own first");
    return failures?1:0;
}
