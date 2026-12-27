// The player list and the watch in group play (roster.h), without a game: the rows (order, self, a near player's map
// entry, areas, states, the limit), the words (direction, distance, the rows, the watch line), the picking and the list's
// ticks (shown while held and allowed, drawn again at most every RefreshMs, Esc and release stop the watch).
#include "roster.h"
#include "../core/core.h"
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>
#include "../common/test_support.h"
using namespace mod::roster;
// A near player at (east, north) of the origin, the core's axes (x, y up, z).
static Near near(uint64_t id,const char* name,double east,double north,uint16_t flags=0,bool connected=true){
    Near n;n.id=id;n.icon=1000+id;n.name=name;n.connected=connected;n.stale=!connected;n.flags=flags;n.at={east,0,north};return n;}
static Far far(uint64_t icon,const char* name,double east,double north,uint32_t area=0){Far f;f.id=icon;f.name=name;f.at={east,north,0};f.area=area;return f;}
static Here origin(uint32_t area=7){Here h;h.known=true;h.at={0,0,0};h.area=area;return h;}
static std::vector<uint64_t> keys(const std::vector<Row>& rs){std::vector<uint64_t> k;for(auto& r:rs)k.push_back(r.key);return k;}
static std::string narrow(const std::u16string& s){std::string o;for(auto c:s)o+=c<0x80?char(c):'#';return o;}
struct Screen {
    unsigned shows=0,hides=0;bool up=false,ready=true;std::u16string title,body;
    Api api(){Api a;a.show=[this](const std::u16string& t,const std::u16string& b){if(!ready)return false;++shows;up=true;title=t;body=b;return true;};
        a.hide=[this]{++hides;up=false;};return a;}
};
int main(){
    {   // Order: near with a place by distance, near without, far here by distance, far in another area, far without a place.
        std::vector<Near> n={near(3,"Cee",0,40),near(2,"Bob",10,0),near(4,"Dee",0,5,0,false),near(9,"Me",1,1)};
        std::vector<Far> f={far(50,"Far2",3000,0),far(51,"Far1",0,-900),far(52,"Away",10,10,8),far(1003,"Cee",0,40)};
        Far lost=far(53,"Lost",0,0);lost.at[0]=std::nan("");f.push_back(lost);
        size_t left=99;auto rs=rows(n,f,origin(),9,&left);
        CHECK(left==0);
        CHECK(keys(rs)==std::vector<uint64_t>({2,3,4,51,50,52,53}));   // never Me (9), never Cee's map entry (1003)
        CHECK(rs[0].nearby&&rs[0].placeKnown&&rs[0].metres==10&&rs[1].metres==40);
        CHECK(!rs[2].placeKnown&&rs[2].state==State::Loading);
        CHECK(!rs[3].nearby&&rs[3].metres==900&&rs[4].metres==3000);
        CHECK(rs[5].otherArea&&rs[5].placeKnown&&rs[5].metres==0);
        CHECK(!rs[6].placeKnown);
        // A far player whose area is not known (0), or ours unknown, is in ours.
        auto us=rows({},{far(60,"A",100,0,0)},origin(7),9);CHECK(!us[0].otherArea&&us[0].metres==100);
        us=rows({},{far(60,"A",100,0,8)},origin(0),9);CHECK(!us[0].otherArea);
        // A near player's game axes for the marker: x, z (north), y (up).
        Near up=near(5,"Up",3,4);up.at[1]=2;auto u=rows({up},{},origin(),9);CHECK(u[0].at[0]==3&&u[0].at[1]==4&&u[0].at[2]==2);
        // Where this porter is not known: nobody has a place.
        auto blind=rows({near(2,"Bob",10,0)},{far(50,"F",10,0)},Here{},9);CHECK(!blind[0].placeKnown&&!blind[1].placeKnown);
        auto invalid=near(6,"Invalid",0,0);invalid.at[0]=std::nan("");
        CHECK(!rows({invalid},{},origin(),9)[0].placeKnown);
        // Far away: known to be, nothing else.
        auto who=rows({near(2,"Bob",10,0)},{far(60,"Ann",100,0,0),far(61,"Bob",500,0)},origin(),9);
        CHECK(mod::roster::farAway(who,"Ann",60)&&!mod::roster::farAway(who,"Ann",100)&&!mod::roster::farAway(who,"Bob",60)&&!mod::roster::farAway(who,"Cy",60));
        CHECK(!mod::roster::farAway(blind,"F",60));
        CHECK(mod::roster::farAway(rows({},{far(60,"A",10,0,8)},origin(7),9),"A",60));
    }
    {   // Eight rows per caption, every row reachable, wrapping pages and following a selected player.
        std::vector<Far> farRows;for(uint64_t i=1;i<=32;++i)farRows.push_back(far(i,"P",double(i)*10,0));
        auto rs=rows({},farRows,origin(),99);
        for(size_t page=0;page<4;++page){auto text=body(rs,0,0,page);
            CHECK(std::count(text.begin(),text.end(),u'\n')==9);
            CHECK(text.find(u"page "+wide(std::to_string(page+1))+u"/4")!=std::u16string::npos);
            CHECK(text.find(rowText(rs[page*PageRows],false))!=std::u16string::npos);}
        Screen s;List l(s.api(),[](const std::string&){});Keys k;k.held=true;
        l.tick(k,true,rs,0,12,0);CHECK(l.page()==0);
        k.pageUp=true;l.tick(k,true,rs,0,12,500);k.pageUp=false;CHECK(l.page()==3&&s.body.find(u"320 m E")!=std::u16string::npos);
        k.pageDown=true;l.tick(k,true,rs,0,12,1000);k.pageDown=false;CHECK(l.page()==0);
        k.prev=true;l.tick(k,true,rs,0,12,1500);k.prev=false;CHECK(l.page()==3&&l.watching()==32&&s.body.find(u"> P  320 m E")!=std::u16string::npos);
        auto shortRows=rows({}, {far(1,"P",10,0)},origin(),99);l.tick(k,true,shortRows,0,12,3500);CHECK(l.page()==0&&l.watching()==0);
        k.held=false;l.tick(k,true,rs,0,12,3600);CHECK(l.page()==0);
    }
    {   // States, the first that applies: loading, private room, down, caught, riding.
        auto st=[](uint16_t flags,bool connected=true){return rows({near(2,"B",1,1,flags,connected)},{},origin(),9)[0].state;};
        CHECK(st(0)==State::Fine&&st(ds::Vehicle)==State::Riding&&st(ds::Caught|ds::Vehicle)==State::Caught);
        CHECK(st(ds::Down|ds::Caught)==State::Down&&st(ds::PrivateRoom|ds::Down)==State::PrivateRoom&&st(ds::Down,false)==State::Loading);
        auto pr=rows({near(2,"B",50,0,ds::PrivateRoom)},{},origin(),9);CHECK(!pr[0].placeKnown);   // his place says nothing there
    }
    {   // The limit: 32 rows, the rest counted; the nearest kept.
        std::vector<Far> f;for(uint64_t i=0;i<40;++i)f.push_back(far(100+i,"P",double(40-i)*10,0));
        size_t left=0;auto rs=rows({},f,origin(),9,&left);
        CHECK(rs.size()==MaxRows&&left==8&&rs.front().metres==10&&rs.back().metres==320);
        CHECK(narrow(body(rs,left,0)).find("and 8 more")!=std::string::npos);
        CHECK(title(rs.size()+left,34)==u"Players: 40 · ping 34 ms");
        CHECK(title(3,-1)==u"Players: 3");
    }
    {   // Words: the compass (+x east, +z north), distances, the rows and the watch line.
        CHECK(std::u16string(direction(0,100))==u"north"&&std::u16string(direction(100,100))==u"north-east"&&std::u16string(direction(100,0))==u"east");
        CHECK(std::u16string(direction(0,-100))==u"south"&&std::u16string(direction(-100,-100))==u"south-west"&&std::u16string(direction(-100,10))==u"west");
        CHECK(std::u16string(direction(30,-80,true))==u"S"&&std::u16string(direction(-70,70,true))==u"NW"&&std::u16string(direction(3,3))==u"");
        CHECK(distance(320.4)==u"320 m"&&distance(2440)==u"2.4 km"&&distance(999.4)==u"999 m");
        auto rs=rows({near(2,"Bea",226,226,ds::Vehicle),near(3,"Cy",1,1),near(4,"Dee",0,0,0,false)},{far(50,"Eve",0,0,8),far(51,"",0,-2000)},origin(),9);
        CHECK(rowText(rs[0],false)==u"   Cy  here");
        {Near above=near(6,"Hi",1,1);above.at[1]=300;CHECK(rowText(rows({above},{},origin(),9)[0],false)==u"   Hi  300 m");}
        CHECK(rowText(rs[1],true)==u"> Bea  320 m NE  riding");
        CHECK(rowText(rs[2],false)==u"   Dee  loading");
        CHECK(rowText(rs[3],false)==u"   Player 51  2.0 km S");
        CHECK(rowText(rs[4],false)==u"   Eve  another region");
        CHECK(watchText(rs[1])==u"Watching Bea: 320 m north-east"&&watchText(rs[4])==u"Watching Eve: in another region");
        auto b=narrow(body(rs,0,2));
        CHECK(b.find("> Bea")!=std::string::npos&&b.find("Watching Bea: 320 m north-east")!=std::string::npos&&b.find("Esc")!=std::string::npos);
        CHECK(narrow(body({},0,0))=="Nobody else on this server now.\n[ ]  watch a player");
        // Names: control characters and bad bytes dropped, cut to 16.
        CHECK(wide("A\x01" "b\xff" "c")==u"Abc"&&wide("Z\xc3\xa9")==u"Zé"&&wide("\xc0\xaf")==u"");
        Row r;r.key=1;r.name="Abcdefghijklmnopqrstu";CHECK(rowText(r,false)==u"   Abcdefghijklmnop..  place not known");
    }
    {   // Picking: rows with a place in this region, forward and back, wrapping; nobody: 0.
        auto rs=rows({near(2,"B",10,0),near(3,"C",20,0),near(4,"D",0,0,0,false)},{far(50,"E",500,0),far(51,"F",0,0,8)},origin(),9);
        CHECK(pick(rs,0,true)==2&&pick(rs,0,false)==50&&pick(rs,2,true)==3&&pick(rs,3,true)==50&&pick(rs,50,true)==2&&pick(rs,2,false)==50);
        CHECK(pick(rs,4,true)==2);   // a key that cannot be watched starts again
        CHECK(pick(rows({near(4,"D",0,0,0,false)},{far(51,"F",0,0,8)},origin(),9),0,true)==0);
        CHECK(markId(2)>>48==0x5047&&markId(2)!=markId(3));
    }
    {   // The list: shown while held and allowed, hidden on release; the watch with ] and [, stopped by Esc and release.
        Screen s;std::vector<std::string> log;List l(s.api(),[&](const std::string& t){log.push_back(t);});
        auto rs=rows({near(2,"B",10,0),near(3,"C",0,-300)},{},origin(),9);
        Keys k;l.tick(k,true,rs,0,20,0);CHECK(!s.up&&s.shows==0);
        k.held=true;l.tick(k,false,rs,0,20,10);CHECK(!s.up&&s.shows==0);   // a game event: nothing
        l.tick(k,true,rs,0,20,20);CHECK(s.up&&s.shows==1&&l.shown()&&s.title==u"Players: 2 · ping 20 ms"&&l.counters().opens==1);
        l.tick(k,true,rs,0,20,30);CHECK(s.shows==1);   // unchanged: not drawn again
        l.tick(k,true,rs,0,25,600);CHECK(s.shows==1);l.tick(k,true,rs,0,25,2019);CHECK(s.shows==1);   // the ping alone: SettleMs
        l.tick(k,true,rs,0,25,2020);CHECK(s.shows==2&&s.title==u"Players: 2 · ping 25 ms");
        l.tick(k,true,rs,0,20,2030);CHECK(s.shows==2);   // back: waits again
        l.tick(k,true,rs,0,20,4020);CHECK(s.shows==3&&s.hides==2);
        {Screen t;List q(t.api(),[](const std::string&){});Keys h;h.held=true;q.tick(h,true,rs,0,20,0);   // a key's change: within RefreshMs
         h.next=true;q.tick(h,true,rs,0,20,40);h.next=false;CHECK(q.watching()==2&&t.shows==1);
         q.tick(h,true,rs,0,20,499);CHECK(t.shows==1);q.tick(h,true,rs,0,20,500);CHECK(t.shows==2&&t.hides==1);}
        l.close();s.shows=0;s.hides=0;k=Keys{};k.held=true;l.tick(k,true,rs,0,20,4030);CHECK(s.shows==1);
        // From here on the times are 4010 ms later than the list first shown at 20.
        k.next=true;l.tick(k,true,rs,0,20,4050);k.next=false;CHECK(l.watching()==2&&s.shows==1);   // a pick waits for the refresh
        l.tick(k,true,rs,0,20,4529);CHECK(s.shows==1);
        l.tick(k,true,rs,0,20,4530);CHECK(s.shows==2&&s.hides==1&&narrow(s.body).find("Watching B: 10 m east")!=std::string::npos&&l.watched()&&l.watched()->key==2);
        k.next=true;l.tick(k,true,rs,0,20,4610);k.next=false;CHECK(l.watching()==3);
        k.prev=true;l.tick(k,true,rs,0,20,4620);k.prev=false;CHECK(l.watching()==2&&l.counters().picks==3);
        k.stop=true;l.tick(k,true,rs,0,20,4630);k.stop=false;CHECK(l.watching()==0&&!l.watched()&&l.shown());   // Esc: the list stays
        k.next=true;l.tick(k,true,rs,0,20,4640);k.next=false;CHECK(l.watching()==2);
        // The watched player gone: the watch ends.
        auto without=rows({near(3,"C",0,-300)},{},origin(),9);l.tick(k,true,without,0,20,4650);CHECK(l.watching()==0);
        k.next=true;l.tick(k,true,rs,0,20,4660);k.next=false;CHECK(l.watching()==2);
        // A game event while held: hidden and the watch off.
        l.tick(k,false,rs,0,20,4710);CHECK(!s.up&&!l.shown()&&l.watching()==0);
        l.tick(k,true,rs,0,20,4720);CHECK(s.up);
        k.next=true;l.tick(k,true,rs,0,20,4730);k.next=false;CHECK(l.watching()==2);
        // Released: hidden, nobody watched.
        k.held=false;l.tick(k,true,rs,0,20,4810);CHECK(!s.up&&!l.shown()&&l.watching()==0&&l.counters().stops>=3);
        // The HUD not ready: asked again RetryMs later.
        s.ready=false;k.held=true;l.tick(k,true,rs,0,20,4910);CHECK(!l.shown());
        s.ready=true;l.tick(k,true,rs,0,20,5010);CHECK(!l.shown());
        l.tick(k,true,rs,0,20,5410);CHECK(l.shown());
        // Nobody to watch: no pick.
        auto blind=rows({near(4,"D",0,0,0,false)},{},origin(),9);k.next=true;l.tick(k,true,blind,0,20,5510);CHECK(l.watching()==0);
        bool logged=false;for(auto& t:log)logged|=t.find("ROSTER watching 2 (B)")!=std::string::npos;CHECK(logged);
    }
    {   // The watch's view: the free camera only with spectate on and while the game has not kept its own camera for him.
        using V=mod::roster::WatchView;
        CHECK(mod::roster::watchView(false,false)==V::Marker&&mod::roster::watchView(true,false)==V::Camera);
        CHECK(mod::roster::watchView(true,true)==V::Marker&&mod::roster::watchView(false,true)==V::Marker);
    }
    if(failures){std::fprintf(stderr,"%u roster check(s) failed\n",failures);return 1;}
    std::puts("roster: rows, words, picking and the list's ticks");
    return 0;
}
