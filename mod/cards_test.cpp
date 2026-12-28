#include "cards.h"
#include "../common/test_support.h"
using namespace mod::cards;
int main(){
    TitleFacts t;CHECK(title(t).title.find("your own")!=std::string::npos&&title(t).tip.empty());
    t.buildKey="F6";t.statusKey="F5";CHECK(title(t).tip=="In the game: F6 to build your own jobs, F5 for what works.");t.playKey="F11";t.groupKey="F4";CHECK(title(t).tip=="In the game: F11 to find something to play, F6 to build your own jobs, hold F4 for your group, F5 for what works.");t=TitleFacts{};
    t.group=true;CHECK(title(t).rows[0].text.find("save you chose")!=std::string::npos);
    t.shared=t.host=true;t.focus="itm_new_game";t.groupKey="F4";t.statusKey="F5";auto g=title(t);
    CHECK(g.rows.size()==2&&!g.rows[0].now&&g.rows[1].now&&!g.waits&&g.tip=="In the game: hold F4 for your group, F5 for what works.");
    t.here={"Ann"};CHECK(title(t).rows[0].text.find("load in with you")!=std::string::npos&&title(t).here.size()==1);
    // A guest: waits while the host is on the title, else goes in; the host's new game comes first.
    t.host=false;t.hostSeen=t.hostWaits=true;t.hostName="Ann";g=title(t);CHECK(g.waits&&g.title=="You joined Ann"&&g.rows[0].text.find("When Ann")==0);
    t.newGame=true;g=title(t);CHECK(!g.waits&&g.rows.size()==1&&g.rows[0].name=="New Game");
    t.newGame=t.hostWaits=false;CHECK(title(t).rows[0].text.find("Ann has gone in already")==0);t.hostSeen=false;t.hostName.clear();CHECK(title(t).title=="You joined a friend");
    // Nothing saved in this story yet: the game's menu has no Continue, so the card names none, whoever he is; the host's own new game still comes first.
    for(int i=0;i<16;++i){TitleFacts n;n.noSave=true;n.group=i&1;n.shared=i&2;n.host=i&4;n.hostSeen=n.hostWaits=i&8;n.focus="itm_new_game";const auto c=title(n);
        CHECK(c.rows.size()==1&&c.rows[0].name=="New Game"&&c.rows[0].now&&!c.waits&&c.rows[0].text.find("ordinary saves stay")!=std::string::npos&&c.rows[0].text.find("again")==std::string::npos);}
    {TitleFacts n;n.noSave=n.group=n.shared=n.newGame=true;n.hostName="Ann";CHECK(title(n).title=="Ann starts a new game");n.newGame=false;n.hostWaits=true;CHECK(title(n).title=="You joined Ann");}
    {TitleFacts n;n.groupKey="F4";n.groupMenu=true;CHECK(title(n).tip=="In the game: F4 for your group.");}
    MatchFacts m;m.sides=true;m.rows={{"Orange",1,30,false},{"Blue",0,12,true}};m.to=100;m.timed=true;m.leftMs=65001;m.next="Zone";m.metres=37.4;
    auto s=match(m);CHECK(s.sides.size()==2&&s.sides[0].mine&&s.sides[0].points==12&&s.clock=="1:06"&&!s.hurry&&s.zone=="Zone  37 m"&&s.big.empty());
    {auto c=m;c.next="Your base";c.metres=120;c.has=true;c.rows[0].crate=2;c.rows[1].crate=1;auto q=match(c);CHECK(q.zone=="Bring the crate home  120 m"&&q.beat&&q.sides[0].crate+q.sides[1].crate==3);c.has=false;c.robbed=true;c.next="Your crate";q=match(c);CHECK(q.zone=="Your crate  120 m"&&q.beat);}   // crates to steal (raid.h)
    m.leftMs=9000;m.zone=MatchFacts::Zone::Contested;s=match(m);CHECK(s.clock=="0:09"&&s.hurry&&s.beat&&s.zone=="Contested");
    m.out=6;m.outOf=8;s=match(m);CHECK(s.count==6&&s.part==.75f&&s.zone.empty()&&s.small=="You play on from the start");m.by="Ann";m.base=true;CHECK(match(m).small=="Ann knocked you out. You play on in your base");
    m.out=0;m.over=m.won=true;m.outcome="Your side wins, 100 points to 30.";s=match(m);CHECK(s.big==m.outcome&&s.bigColor==s.sides[0].color&&!s.count);
    m={};m.rows={{"a",0,9,false},{"b",0,8,false},{"c",0,7,false},{"d",0,6,false},{"me",0,1,true}};s=match(m);CHECK(s.sides.size()==4&&s.sides[0].name=="me"&&s.sides[3].name=="c"&&s.clock.empty());
    m.together=true;s=match(m);CHECK(s.sides.size()==1&&s.sides[0].points==31);
    // A run: before it, the time to beat; under way, what to do and how far, the clock, his place; a minute before the limit the clock counts down; then how it went.
    RunFacts f;f.objective="Go to the start: 120 m";f.best=80000;f.bestName="Ann";f.all=7;auto r=run(f);CHECK(r.on&&r.clock=="1:20.0"&&r.under=="to beat: Ann"&&r.step=="Go to the start"&&r.sub=="120 m"&&r.place.empty());
    f.now=RunFacts::Now::Running;f.ms=61234;f.limitMs=600000;f.objective="Pick up the cargo (1 of 3 with you): 1.2 km";f.cargo=true;f.place=2;f.field=3;f.done=3;r=run(f);
    CHECK(r.clock=="1:01.2"&&r.under=="best 1:20.0"&&r.step=="Pick up the cargo (1 of 3 with you)"&&r.sub=="1.2 km"&&r.place=="2nd"&&r.of=="of 3"&&r.done==3&&r.all==7&&!r.hurry);
    f.best=0;CHECK(run(f).under=="of 10:00");f.ms=555000;r=run(f);CHECK(r.hurry&&r.clock=="0:45"&&r.under=="left");f.objective="Stay alive: 2 min left";CHECK(run(f).step=="Stay alive: 2 min left");
    f.place=0;f.field=0;f.together=2;CHECK(run(f).place=="2"&&run(f).of=="together");f.gap="1.2 s ahead of Ann";f.ahead=true;CHECK(run(f).gap==f.gap);
    f.now=RunFacts::Now::Done;f.ms=79400;f.best=80000;f.field=3;f.place=1;r=run(f);CHECK(!r.on&&r.big=="1:19.4"&&r.small=="The best run so far, 0.6 s faster than Ann. 1st of 3"&&r.bigColor==bestColor());
    f.ms=82100;f.place=11;f.field=12;CHECK(run(f).small=="2.1 s behind Ann. 11th of 12");f.best=0;f.place=f.field=0;CHECK(run(f).small=="Done");
    f.rows={{"Ann",7,80000,true,false,false},{"Me",7,82100,true,false,true},{"Bob",3,0,false,false,false},{"Cid",1,0,false,true,false}};r=run(f);CHECK(r.field.size()==4&&r.field[0].text=="1:20.0"&&r.field[1].text=="+2.1 s"&&r.field[1].mine&&r.field[2].text=="3 of 7"&&r.field[2].place=="3"&&r.field[3].text=="did not finish"&&r.field[3].place.empty());
    // The last one standing wins: what counts is how long somebody was in it.
    {RunFacts g;g.now=RunFacts::Now::Running;g.outlast=true;g.place=1;g.field=3;g.ms=5000;g.objective="Be the last one standing: 3 of 3 left";CHECK(run(g).place.empty());
     g.now=RunFacts::Now::Done;g.ms=81400;g.rows={{"Me",0,81400,true,false,true},{"Bob",0,81300,false,true,false},{"Cid",0,20000,false,true,false},{"Dan",0,0,false,true,false}};auto e=run(g);
     CHECK(e.big=="1:21.4"&&e.small=="The last one standing"&&e.field.size()==4&&e.field[1].text=="out at 1:21.3"&&e.field[1].place=="2"&&e.field[1].quiet&&e.field[3].text=="did not finish");
     g.now=RunFacts::Now::Failed;g.reason="trampled by the giant";g.ms=81300;g.rows={{"Ann",0,0,false,false,false},{"Me",0,81300,false,true,true}};e=run(g);CHECK(e.big=="1:21.3"&&e.small=="Trampled by the giant. 2nd of 2"&&e.field[0].text=="still in it");
     g.rows.clear();CHECK(run(g).small=="Trampled by the giant"&&run(g).field.empty());g.now=RunFacts::Now::Done;CHECK(run(g).small=="Done");}
    // He is the monster: when they beat it, he has lost.
    {RunFacts g;g.monster=true;g.now=RunFacts::Now::Done;g.ms=192000;CHECK(run(g).big=="Brought down"&&run(g).small=="You lasted 3:12.0");g.now=RunFacts::Now::Failed;g.reason="out of time";CHECK(run(g).big=="You win"&&run(g).small=="They did not bring you down");
     g.monster=false;g.hunt=true;g.now=RunFacts::Now::Done;CHECK(run(g).big=="3:12.0"&&run(g).small=="You brought it down");g.best=180000;g.bestName="Ann";CHECK(run(g).small=="You brought it down. 12.0 s behind Ann");}
    // How much is left of the boss: said while it stands, and by its name only when it is alone.
    {RunFacts g;g.now=RunFacts::Now::Running;g.objective="Collect the red crystals: 1 of 8, the nearest 12 m away";CHECK(run(g).step=="Collect the red crystals"&&run(g).sub=="1 of 8, the nearest 12 m away");}
    {RunFacts g;g.now=RunFacts::Now::Running;g.objective="Beat the enemies: 38 m";g.enemies=true;CHECK(run(g).life<0&&run(g).step=="Beat the enemies");g.life=64;auto e=run(g);CHECK(e.life>.63f&&e.life<.65f&&e.step=="Beat the enemies"&&e.sub=="38 m");
     g.lone=true;CHECK(run(g).step=="Bring it down"&&run(g).sub=="38 m");g.monster=true;g.objective="Do not let them bring you down";CHECK(run(g).step=="Do not let them bring you down"&&run(g).life>.6f);g.now=RunFacts::Now::Done;CHECK(run(g).life<0);}
    // By another clock the one who stood last may have been in it for less than who went out before.
    {RunFacts g;g.now=RunFacts::Now::Failed;g.outlast=true;g.ms=17600;g.reason="taken by the tar";g.rows={{"Ann",0,17500,true,false,false},{"Me",0,17600,false,true,true}};auto e=run(g);CHECK(e.field[0].text=="0:17.6"&&e.field[1].text=="out at 0:17.6");}
    {auto g=f;g.rows.clear();for(int i=0;i<20;++i)g.rows.push_back({"P"+std::to_string(i),7,uint64_t(80000+i*1000),true,false,i==15});r=run(g);CHECK(r.field.size()==8&&r.field.back().mine&&r.field.back().place=="16");}f.rows.clear();
    f.now=RunFacts::Now::Failed;f.reason="the time is over";r=run(f);CHECK(r.big=="Failed"&&r.small=="The time is over");
    if(!failures)std::puts("cards: the title says whose game it is and what to choose; the scoreboard puts his own first");
    return failures?1:0;
}
