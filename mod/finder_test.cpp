#include "finder.h"
#include "jobs.h"
#include "../common/test_support.h"
using namespace mod::finder;using mod::jobclient::Listed;using mod::jobclient::Asking;
static Listed job(const char* id,const char* name,const char* digest,std::vector<std::string> modes,bool match,const char* tier,int64_t runs){Listed l;l.id=id;l.name=name;l.digest=digest;l.modes=std::move(modes);l.match=match;l.tier=tier;l.runs=runs;l.author="Ann";l.region=2;return l;}
int main(){
    Finder f(7,"F11");Run r;uint64_t t=1000;
    f.hello(t);f.jobs({job("aaaaaaaaaaa1","Hill","0000000a00000000",{"race","coop"},true,"message",2),job("aaaaaaaaaaa2","Parcel","0000000b00000000",{"coop"},false,"message",9),job("aaaaaaaaaaa3","Titan","0000000c00000000",{"hostile"},false,"boss",0)});
    CHECK(f.hint(r,t).on&&f.hint(r,t).text=="Find something to play"&&!f.hint(r,t+HelloMs+1).on);
    f.builder("F6");CHECK(f.hint(r,t).key!="F6"&&f.hint(r,t+HelloMs+1).key=="F6"&&f.hint(r,t+HelloMs+1).text=="Build your own job"&&!f.hint(r,t+2*HelloMs+1).on);f.builder("");t+=20000;
    // Nobody asks: the key opens everything, the most played first.
    auto a=f.press(r,t);CHECK(f.shown()&&a.refresh&&a.line.empty());auto c=f.catalogue(r,2,t);
    CHECK(c.open&&c.cards.size()==3&&c.cards[0].name=="Parcel"&&c.shelves[2].count==1&&c.shelves[4].count==1&&!f.hint(r,t).on);
    CHECK(f.catalogue(r,1,t).cards[0].facts.find("another part of the map")!=std::string::npos&&c.cards[0].facts.find("another")==std::string::npos);
    f.key(Key::Right,r,t);a=f.key(Key::Enter,r,t);CHECK(a.line=="fetch aaaaaaaaaaa1 race"&&!f.shown()&&!f.takeGoWhenLoaded());
    // The key then: to the start when it is far, a walk when it is near, begin, nothing while it runs.
    r.is=Run::Is::Loaded;r.name="Hill";r.metres=900;CHECK(f.press(r,t).go&&f.hint(r,t).sub=="900 m away");
    r.reachable=false;CHECK(!f.press(r,t).go&&f.hint(r,t).text.find("another part")!=std::string::npos);r.reachable=true;t+=SayMs+1;
    r.why="Get off your vehicle first.";CHECK(!f.press(r,t).go&&f.hint(r,t).text==r.why);r.why.clear();t+=SayMs+1;
    r.metres=30;CHECK(!f.press(r,t).go);t+=SayMs+1;CHECK(f.hint(r,t).text=="Walk to the start: 30 m");
    r.is=Run::Is::Ready;r.here=1;CHECK(f.press(r,t).line=="go"&&f.hint(r,t).sub=="2 players here");r.min=3;CHECK(f.hint(r,t).text=="Waiting for players");r.min=1;
    r.is=Run::Is::Running;CHECK(!f.hint(r,t).on);f.press(r,t);CHECK(f.shown());c=f.catalogue(r,2,t);CHECK(c.cards.size()==1&&c.cards[0].verb=="Leave"&&f.key(Key::Enter,r,t).line=="unload");
    // Someone asks: his own wish never; an unknown one has the list read once; the key joins and goes along.
    r=Run();CHECK(!f.heard(7,0xa,t)&&f.heard(9,0xa,t)&&!f.heard(9,0xa,t+100));f.asking({{9,"Bea","race",0xa,2},{7,"Me","race",0xa,1},{8,"Old","coop",0xb,900}},t);
    auto h=f.hint(r,t);CHECK(h.on&&h.ask&&h.text=="Bea wants to play Hill");a=f.press(r,t);CHECK(a.line=="fetch aaaaaaaaaaa1 race"&&f.takeGoWhenLoaded()&&!f.takeGoWhenLoaded());
    CHECK(!f.hint(r,t+AskMs).on);{Finder e(7,"F11");e.jobs({job("aaaaaaaaaaa1","Hill","0000000a00000000",{"race","coop"},true,"message",2)});e.asking({{UINT64_MAX,"OpenStrand","race",0xa,2,true}},t);auto n=e.hint(r,t);CHECK(n.ask&&n.text=="Hill starts now");}f.movedFrom(true);f.open(t);c=f.catalogue(r,2,t);CHECK(c.cards.size()==2&&c.cards[0].tag=="Bea"&&c.cards[0].verb=="Join"&&c.cards[1].name=="Go back");
    f.key(Key::Right,r,t);CHECK(f.key(Key::Enter,r,t).back);
    // The job of the day: first of everything, also under Right now, in the first hint, with the best of today.
    {Finder e(7,"F11");auto l=std::vector<Listed>{job("aaaaaaaaaaa1","Hill","0000000a00000000",{"race"},false,"message",2),job("aaaaaaaaaaa2","Parcel","0000000b00000000",{"coop"},false,"message",9)};l[0].today=true;l[0].todayLeft=5*3600;Run o;
     e.hello(t);e.jobs(l);CHECK(e.hint(o,t).sub=="Today: Hill");e.press(o,t);auto k=e.catalogue(o,2,t);CHECK(k.shelf==5&&k.cards.size()==2&&k.cards[0].name=="Hill"&&k.cards[0].tag=="Today"&&k.cards[0].about.find("Nobody has done it yet")!=std::string::npos&&k.cards[0].facts.find("5 h left today")!=std::string::npos&&k.shelves[0].count==1);
     l[0].todayBest="Ann, 1:20.0";l[0].todayPlayers=3;e.jobs(l);k=e.catalogue(o,2,t);CHECK(k.cards[0].about.find("Best so far: Ann, 1:20.0")!=std::string::npos&&k.cards[0].facts.find("3 players today")!=std::string::npos);
     e.close();e.asking({{9,"Bea","race",0xa,1}},t);e.press(o,t);}
    // Who is here: the nearest first, what each does, and the way to them; who cannot be visited says why, and nothing is asked for.
    {Finder e(7,"F11");Run o;e.jobs({job("aaaaaaaaaaa1","Hill","0000000a00000000",{"race"},false,"message",2)});e.here({{11,"Far",2400,"",40217,119600,237},{9,"Bea",40,""},{12,"Cy",-1,"region"},{13,"Di",300,"busy"}});e.asking({{9,"Bea","race",0xa,2}},t);
     e.hello(t);{Finder one(7,"F11");one.here({{9,"Bea",40,""}});one.hello(t);CHECK(one.hint(o,t).sub=="Bea is here too");one.here({{9,"Bea",40,""},{11,"Far",2400,""}});CHECK(one.hint(o,t).sub=="2 others are here");}
     e.open(t);e.key(Key::PageDown,o,t);auto k=e.catalogue(o,2,t);CHECK(k.shelf==1&&k.shelves[1].count==4&&k.cards.size()==4&&k.cards[0].name=="Bea"&&k.cards[0].tag=="Near you"&&k.cards[0].text.find("Wants to play Hill")!=std::string::npos&&k.cards[1].text.find("Di is busy")!=std::string::npos&&k.cards[1].name=="Di"&&k.cards[2].tag=="2.4 km"&&k.cards[2].facts=="40,217 likes|119 km travelled|237 pieces of cargo"&&k.cards[0].facts.empty()&&k.cards[3].name=="Cy"&&k.cards[3].tag.empty());
     e.key(Key::Right,o,t);auto no=e.key(Key::Enter,o,t);k=e.catalogue(o,2,t);CHECK(!no.visit&&e.shown()&&k.say.find("Di is busy")!=std::string::npos);
     // Silenced: the card says so and offers the way back; nothing else about them changes; a job's card has no such key.
     {using P=std::pair<std::string,std::string>;Finder q=e;auto c=q.catalogue(o,2,t);CHECK(c.cards[1].also==P("Del","silence or report"));
      auto a=q.key(Key::More,o,t);c=q.catalogue(o,2,t);CHECK(!a.quiet&&q.shown()&&c.title=="Di"&&c.cards.size()==4&&c.cards[0].name=="Silence them"&&c.shelves[1].count==4&&c.shelf==1);
      a=q.key(Key::Back,o,t);c=q.catalogue(o,2,t);CHECK(q.shown()&&c.cards.size()==4&&c.card==1&&c.cards[1].name=="Di");                                   // back where he was
      q.key(Key::More,o,t);q.key(Key::Left,o,t);q.key(Key::PageDown,o,t);q.type(U'x');a=q.key(Key::Enter,o,t);c=q.catalogue(o,2,t);CHECK(a.quiet==13&&a.name=="Di"&&a.report.empty()&&!a.visit&&q.shown()&&c.say=="Di is silent for you now."&&c.cards[1].name=="Di");
      q.quiet({13});q.hands(true);c=q.catalogue(o,2,t);CHECK(c.cards[1].tag=="Silenced"&&c.cards[0].tag=="Near you"&&c.cards[1].also==P("X","hear or report"));
      q.key(Key::More,o,t);c=q.catalogue(o,2,t);CHECK(c.cards[0].name=="Hear them again");a=q.key(Key::Enter,o,t);c=q.catalogue(o,2,t);CHECK(a.quiet==13&&c.say=="You hear Di again.");
      q.key(Key::More,o,t);q.key(Key::Right,o,t);a=q.key(Key::Enter,o,t);CHECK(a.report=="{\"player\":\"13\",\"why\":\"words\"}"&&!a.quiet&&!a.visit);
      q.reported(429,false,t);CHECK(!q.catalogue(o,2,t).good);q.reported(200,false,t);CHECK(q.catalogue(o,2,t).good&&q.catalogue(o,2,t).say.find("has it now")!=std::string::npos);
      q.key(Key::More,o,t);for(int i=0;i<9;++i)q.key(Key::Right,o,t);c=q.catalogue(o,2,t);CHECK(c.card==3&&c.cards[3].name=="Never mind");a=q.key(Key::Enter,o,t);CHECK(!a.quiet&&a.report.empty()&&q.catalogue(o,2,t).cards[1].name=="Di");
      q.key(Key::PageUp,o,t);c=q.catalogue(o,2,t);CHECK(!c.cards.empty()&&c.cards[0].also==P("X","report"));q.key(Key::More,o,t);c=q.catalogue(o,2,t);CHECK(c.title=="Hill"&&c.cards.size()==3);
      q.key(Key::Right,o,t);a=q.key(Key::Enter,o,t);CHECK(a.report=="{\"job\":\"aaaaaaaaaaa1\",\"why\":\"broken\"}"&&a.line.empty());}
     auto go=e.key(Key::Right,o,t);go=e.key(Key::Enter,o,t);CHECK(go.visit==11&&!e.shown()&&e.hint(o,t).text.find("On the way to Far")!=std::string::npos);
     Run in;in.is=Run::Is::Running;in.name="Hill";e.open(t);e.key(Key::PageDown,in,t);CHECK(!e.key(Key::Enter,in,t).visit);
     e.here({});e.open(t+SayMs);e.key(Key::PageDown,o,t+SayMs);k=e.catalogue(o,2,t+SayMs);CHECK(k.cards.empty()&&k.nothing.find("Nobody else is here")!=std::string::npos);}
    // The porters of the week: the ten best and he himself, wherever he stands; Enter goes on to the jobs.
    {std::string body=R"({"week":{"left":180000,"players":14,"rows":[)";for(int i=1;i<=10;++i)body+=std::string(i>1?",":"")+R"({"place":)"+std::to_string(i)+R"(,"name":"P)"+std::to_string(i)+R"(","points":)"+std::to_string(200-i*10)+R"(,"jobs":)"+std::to_string(11-i)+R"(,"wins":1,"best":0,"made":0})";
     const auto w=mod::jobclient::weekOf(body+R"(],"me":{"place":12,"name":"Me","points":10,"jobs":1}}})");CHECK(w&&w->rows.size()==11&&w->rows.back().mine&&w->rows.back().place==12&&!mod::jobclient::weekOf("{}")&&!mod::jobclient::weekOf("x"));
     {const auto m=mod::jobclient::weekOf(R"({"week":{"left":9,"players":2,"rows":[{"place":1,"name":"A","points":30,"id":"18446744073709551615"},{"place":2,"name":"B","points":10,"id":"11"},{"place":4,"name":"D","points":1,"id":"4"}]}})");using mod::jobclient::medalOf;
      CHECK(medalOf(m,18446744073709551615ull)=="1st this week"&&medalOf(m,11)=="2nd this week"&&medalOf(m,4).empty()&&medalOf(m,0).empty()&&medalOf(m,5).empty()&&medalOf(std::nullopt,11).empty());}
     {const auto in=mod::jobclient::weekOf(body+R"(],"me":{"place":3,"name":"P3","points":170}}})");CHECK(in&&in->rows.size()==10&&in->rows[2].mine);}
     Finder e(7,"F11");Run o;e.jobs({job("aaaaaaaaaaa1","Hill","0000000a00000000",{"race"},false,"message",2)});e.press(o,t);e.key(Key::PageDown,o,t);auto k=e.catalogue(o,2,t);CHECK(k.shelf==6&&k.cards.empty()&&k.nothing.find("no ranking")!=std::string::npos);
     e.week(w);k=e.catalogue(o,2,t);CHECK(k.cards.size()==11&&k.cards[0].name=="1.  P1"&&k.cards[0].text=="190 points"&&k.cards[0].facts=="10 jobs done|1 match won"&&k.cards[10].tag=="You"&&k.cards[0].about.find("2 days left")!=std::string::npos&&k.shelves[6].count==11);
     e.key(Key::Enter,o,t);k=e.catalogue(o,2,t);CHECK(e.shown()&&k.shelf==5&&k.cards.size()==1);}
    // When it is over: again (the others are asked by it), a like that is given once, or back.
    {Finder e(7,"F11");e.jobs({job("aaaaaaaaaaa1","Hill","0000000a00000000",{"race","coop"},true,"message",2)});Run o;e.press(o,t);while(e.shown()&&e.catalogue(o,2,t).shelf!=5)e.key(Key::PageDown,o,t);
     CHECK(e.key(Key::Enter,o,t).line=="fetch aaaaaaaaaaa1 race"&&!e.takeGoWhenLoaded());o.is=Run::Is::Running;o.name="Hill";e.saw(o,t);CHECK(!e.hint(o,t).on||e.hint(o,t).text!="What next?");
     o.is=Run::Is::Over;e.saw(o,t);e.saw(o,t+9000);CHECK(e.hint(o,t+9000).text=="What next?"&&e.hint(o,t+9000).sub.find("like")!=std::string::npos&&e.hint(o,t+AfterMs).text!="What next?");
     e.press(o,t);auto w=e.catalogue(o,2,t);CHECK(w.cards.size()==2&&w.cards[0].name=="Play again"&&w.cards[1].name=="I liked it");
     e.key(Key::Right,o,t);CHECK(e.key(Key::Enter,o,t).line=="like aaaaaaaaaaa1");w=e.catalogue(o,2,t);CHECK(w.cards.size()==1);CHECK(e.key(Key::Enter,o,t).line=="fetch aaaaaaaaaaa1 race"&&e.takeGoWhenLoaded()&&!e.shown());}
    // Again comes before the job of the day, and that job is not there a second time when it is the one he has just done.
    for(const bool same:{false,true}){Finder e(7,"F11");auto hill=job("aaaaaaaaaaa1","Hill","0000000a00000000",{"race"},true,"message",2),dale=job("aaaaaaaaaaa2","Dale","0000000b00000000",{"race"},true,"message",2);(same?hill:dale).today=true;
     e.jobs({hill,dale});e.builder("F6");e.building({{"b7","Ridge run","Ann",2}});Run o;e.open(t);e.type(U'H');e.type(U'i');CHECK(e.key(Key::Enter,o,t).line=="fetch aaaaaaaaaaa1 race");o.is=Run::Is::Over;o.name="Hill";e.saw(o,t);e.press(o,t);
     std::string names;const auto w=e.catalogue(o,2,t);for(auto& k:w.cards)names+=k.name+";";CHECK(w.shelf==0&&w.card==0&&names==(same?"Play again;I liked it;Build with Ann;Change it;":"Play again;I liked it;Build with Ann;Dale;Change it;"));}
    // A match starts as what it was made for, however its document lists the modes; a hostile one where the server has that.
    {const std::string row=R"("id":"aaaaaaaaaaa1","version":1,"digest":"0000000a00000000","name":"Hill","text":"","author":"Bea","modes":["coop","race","hostile"],"team":{"min":1,"max":8},"tier":"message","ladder":[])";
     for(const bool on:{true,false}){auto l=mod::jobclient::listOf(std::string(R"({"policy":{"hostile":")")+(on?"on":"off")+"\"},\"jobs\":[{"+row+"}]}");CHECK(l.size()==1);Finder e(7,"F11");e.jobs(l);Run o;e.press(o,t);while(e.shown()&&e.catalogue(o,2,t).shelf!=5)e.key(Key::PageDown,o,t);
      CHECK(e.key(Key::Enter,o,t).line==std::string("fetch aaaaaaaaaaa1 ")+(on?"hostile":"race"));}}
    // Searching, shelves, and nothing found.
    f.open(t);for(char32_t x:std::u32string(U"titan"))f.type(x);c=f.catalogue(r,2,t);CHECK(c.cards.size()==1&&c.cards[0].facts.find("Boss")!=std::string::npos&&c.cards[0].facts.find("shove")!=std::string::npos);
    f.type(U'x');CHECK(f.catalogue(r,2,t).cards.empty()&&!f.catalogue(r,2,t).nothing.empty());f.key(Key::Back,r,t);CHECK(f.shown());f.key(Key::Back,r,t);CHECK(!f.shown());
    // In his own language too, in any letters.
    {Finder e(7,"F11");e.speaks([](const std::string& s){return s=="Parcel"?std::string("\u5305\u88f9"):s;});e.jobs({job("aaaaaaaaaaa1","Hill","0a",{"race"},true,"message",5),job("aaaaaaaaaaa2","Parcel","0b",{"coop"},false,"message",0)});e.open(t);
     e.type(U'\u5305');auto x=e.catalogue(r,2,t);CHECK(x.cards.size()==1&&x.cards[0].name=="Parcel"&&x.search=="\u5305");}
    // A link opens on its job once the list is there.
    Finder g(1,"F11");g.show("aaaaaaaaaaa2");CHECK(!g.shown());g.jobs({job("aaaaaaaaaaa1","Hill","0a",{"race"},true,"message",5),job("aaaaaaaaaaa2","Parcel","0b",{"coop"},false,"message",0)});CHECK(g.shown()&&g.catalogue(r,2,t).cards[g.catalogue(r,2,t).card].name=="Parcel");
    Finder n(1,"F11");n.show("zzzzzzzzzzz2");n.jobs({});CHECK(!n.shown()&&n.hint(r,t).text.find("not on this server")!=std::string::npos);
    if(!failures)std::puts("finder: looks, joins who asks, goes to the start, begins, leaves, goes back; search, shelves and links");
    // The card looked at: its places are asked for once, after a moment, and drawn from above, north up, all inside the box.
    {Finder g(7,"F11");Run o;g.jobs({job("aaaaaaaaaaa1","Hill","0000000500000000",{"race"},false,"message",0),job("aaaaaaaaaaa2","Dale","0000000600000000",{"race"},false,"message",0)});uint64_t n=100000;CHECK(g.peek(o,n).empty());g.press(o,n);CHECK(g.catalogue(o,2,n).cards.size()==2);
     const auto first=g.catalogue(o,2,n).cards[0].name=="Hill"?std::string("aaaaaaaaaaa1"):std::string("aaaaaaaaaaa2");CHECK(g.peek(o,n).empty()&&g.peek(o,n+100).empty()&&g.peek(o,n+400)==first&&g.peek(o,n+900).empty()&&!g.catalogue(o,2,n).cards[0].plan);
     g.plan(first,R"({"format":4,"name":"Hill","start":{"at":[0,0,0]},"checkpoints":[{"id":"c1","at":[100,0,0]},{"id":"c2","at":[100,0,200]}],"areas":[{"id":"a1","circle":{"at":[50,0,100],"radius":60},"capture":true}],"objects":[{"id":"o1","asset":"mule","count":2,"at":[40,0,40]}],"stages":[{"id":"s1","objectives":[{"reach":["c1","c2"]}]}]})");
     const auto m=g.catalogue(o,2,n).cards[0].plan;CHECK(m&&m->dots.size()==5&&m->way.size()==3&&m->across=="395 m across");if(m){for(auto& q:m->dots)CHECK(q.x-(q.zone?q.r:0)>0&&q.x+(q.zone?q.r:0)<1&&q.y>0&&q.y<1);CHECK(m->way[2][1]<m->way[1][1]&&m->way[1][0]>m->way[0][0]);}
     g.plan(first,"nonsense");CHECK(!g.catalogue(o,2,n).cards[0].plan);}
    // A run under way is under Right now, not asked for; who joins it gets its convoy and when it began. Who only wants to begin comes first. Over: gone.
    {Finder g(7,"F11");Run o;g.jobs({job("aaaaaaaaaaa1","Hill","0000000500000000",{"race"},true,"message",0)});uint64_t n=1000000;mod::jobclient::Asking u;u.player=uint64_t(1)<<63|77;u.name="Bea";u.mode="race";u.digest=5;u.team=77;u.since=130;u.players=3;g.asking({u},n);
     CHECK(!g.hint(o,n).ask);g.press(o,n);auto w=g.catalogue(o,2,n);CHECK(w.shelf==0&&w.cards.size()==1&&w.cards[0].tag=="Under way"&&w.cards[0].verb=="Join"&&w.cards[0].about=="3 players are in it, for 2 minutes");
     CHECK(g.key(Key::Enter,o,n).line=="fetch aaaaaaaaaaa1 race"&&g.takeGoWhenLoaded());auto j=g.takeJoin();CHECK(j&&j->first==77&&j->second==n-130000&&!g.takeJoin());
     mod::jobclient::Asking b;b.player=9;b.name="Cid";b.mode="race";b.digest=5;b.ago=1;g.asking({u,b},n);g.press(o,n+1);CHECK(g.takeGoWhenLoaded()&&!g.takeJoin());g.asking({u,b},n);g.over(9,4);CHECK(g.hint(o,n).ask);g.over(9,5);CHECK(!g.hint(o,n).ask);{Run at;at.is=Run::Is::Ready;at.name="Hill";at.digest=5;g.asking({u},n+60000);auto h=g.hint(at,n+60000);CHECK(h.on&&h.text=="Hill is under way"&&h.sub=="Join: 3 players are in it");CHECK(g.press(at,n+60000).line.empty());auto q=g.takeJoin();CHECK(q&&q->first==77);at.here=1;CHECK(g.press(at,n+60000).line=="go"&&!g.takeJoin());}
     g.asking({},n+100000);g.press(o,n+100000);CHECK(g.catalogue(o,2,n+100000).shelf!=0);}
    // The run he has just played himself is not offered as under way, though the server lists it for a while; he begins anew. Another's still is, and so is one he dropped.
    for(const bool dropped:{false,true}){Finder g(7,"F11");Run o;g.jobs({job("aaaaaaaaaaa1","Hill","0000000500000000",{"race"},false,"message",0)});uint64_t n=1000000;mod::jobclient::Asking u;u.player=uint64_t(1)<<63|77;u.name="Bea";u.mode="race";u.digest=5;u.team=77;u.since=50;u.players=2;
     o.is=Run::Is::Running;o.name="Hill";o.digest=5;g.asking({u},n);g.saw(o,n);o.is=Run::Is::Over;o.team=dropped?0:77;g.saw(o,n+100);
     auto tags=[&](uint64_t at){int k=0;for(auto& c:g.catalogue(o,2,at).cards)k+=c.tag=="Under way";return k;};
     g.open(n+200);CHECK(tags(n+200)==int(dropped));g.asking({u},n+5000);g.saw(o,n+5000);CHECK(tags(n+5000)==int(dropped));
     Run at;at.is=Run::Is::Ready;at.name="Hill";at.digest=5;g.close();g.saw(at,n+6000);const auto h=g.hint(at,n+6000);CHECK((h.text=="Hill is under way")==dropped);if(!dropped)CHECK(g.press(at,n+6000).line=="go"&&!g.takeJoin());
     auto w=u;w.player=uint64_t(1)<<63|78;w.team=78;g.asking({u,w},n+7000);g.open(n+7000);o.is=Run::Is::None;CHECK(tags(n+7000)==1);
     // Begun again by the same player: the same number, and offered, to him who has played the one before as well.
     if(!dropped){Finder h(7,"F11");h.jobs({job("aaaaaaaaaaa1","Hill","0000000500000000",{"race"},false,"message",0)});Run r;r.is=Run::Is::Running;r.digest=5;h.saw(r,n);r.is=Run::Is::Over;r.team=77;h.saw(r,n+100);
      auto k=[&](uint64_t at){int c=0;for(auto& x:h.catalogue(o,2,at).cards)c+=x.tag=="Under way";return c;};h.open(n+20000);u.since=70;h.asking({u},n+20000);CHECK(k(n+20000)==0);u.since=9;h.asking({u},n+20000);CHECK(k(n+20000)==1);}}
    // The job he took from the list can be opened to change it, not while he is in it, and only where he can build.
    // What others build together now: a card under Right now, only where he can build.
    for(const bool can:{true,false}){Finder g(7,"F11");Run o;if(can)g.builder("F6");g.building({{"b7","Ridge run","Ann",2}});g.open(1000);const auto c=g.catalogue(o,2,1000);CHECK(c.cards.size()==size_t(can));if(can)CHECK(c.cards[0].name=="Build with Ann"&&c.cards[0].about.find("2 players build it")!=std::string::npos&&g.key(Key::Enter,o,1000).along=="b7"&&!g.shown());
     auto day=job("aaaaaaaaaaa1","Hill","0000000500000000",{"race"},false,"message",0);day.today=true;g.jobs({day});g.press(o,2000);for(int i=0;i<6&&g.catalogue(o,2,2000).shelf;++i)g.key(Key::PageUp,o,2000);   // and before the job of the day, which is there all day
     std::string names;for(auto& k:g.catalogue(o,2,2000).cards)names+=k.name+";";CHECK(names==(can?"Build with Ann;Hill;":"Hill;"));}
    for(const bool can:{true,false}){Finder g(7,"F11");Run o;uint64_t n=1000000;if(can)g.builder("F6");g.jobs({job("aaaaaaaaaaa1","Hill","0000000500000000",{"race"},true,"message",0)});g.press(o,n);CHECK(g.key(Key::Enter,o,n).line=="fetch aaaaaaaaaaa1 race");
     o.is=Run::Is::Running;o.name="Hill";auto cards=[&]{g.press(o,n);for(int i=0;i<6&&g.catalogue(o,2,n).shelf;++i)g.key(Key::PageUp,o,n);std::string v;for(auto& c:g.catalogue(o,2,n).cards)v+=c.name+";";g.close();return v;};CHECK(cards()=="Leave Hill;");
     o.is=Run::Is::Over;const auto v=cards();CHECK((v.find("Change it;")!=std::string::npos)==can);
     if(can){g.press(o,n);for(int i=0;i<6&&g.catalogue(o,2,n).shelf;++i)g.key(Key::PageUp,o,n);while(g.catalogue(o,2,n).cards[g.catalogue(o,2,n).card].name!="Change it")g.key(Key::Right,o,n);const auto a=g.key(Key::Enter,o,n);CHECK(a.build=="aaaaaaaaaaa1"&&a.line.empty()&&!g.shown());}}
    // A draft tried with others: offered only while its maker asks, in no shelf of the jobs, and never liked.
    {Finder g(7,"F11");Run o;auto d=job("tryaaaaaaaa1","Ridge","0000000900000000",{"race","coop"},false,"enemies",0);d.trial=true;g.jobs({job("aaaaaaaaaaa1","Hill","0000000500000000",{"race"},false,"message",0),d});uint64_t n=100000;
     g.press(o,n);g.key(Key::PageUp,o,n);auto w=g.catalogue(o,2,n);CHECK(w.shelves[5].count==1);for(int k=0;k<6;++k){for(auto& x:g.catalogue(o,2,n).cards)CHECK(x.name!="Ridge");g.key(Key::PageDown,o,n);}g.close();
     g.asking({{9,"Bea","race",9,1,false}},n);auto h=g.hint(o,n);CHECK(h.ask&&h.text=="Bea is building Ridge and wants to try it");CHECK(g.press(o,n).line=="fetch tryaaaaaaaa1 race"&&g.takeGoWhenLoaded());}
    return failures?1:0;
}
