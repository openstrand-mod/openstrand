#include "finder.h"
#include "signkinds.h"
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
    r.is=Run::Is::Loaded;r.name="Hill";r.metres=900;CHECK(f.press(r,t).go&&f.hint(r,t).sub=="900 m away. Hold for the list");
    r.reachable=false;CHECK(!f.press(r,t).go&&f.hint(r,t).text.find("another part")!=std::string::npos);r.reachable=true;t+=SayMs+1;
    r.why="Get off your vehicle first.";CHECK(!f.press(r,t).go&&f.hint(r,t).text==r.why);r.why.clear();t+=SayMs+1;
    r.metres=30;CHECK(!f.press(r,t).go);t+=SayMs+1;CHECK(f.hint(r,t).text=="Walk to the start: 30 m");
    r.is=Run::Is::Ready;r.here=1;CHECK(f.press(r,t).line=="go"&&f.hint(r,t).sub=="2 players here. Hold for the list");r.min=3;CHECK(f.hint(r,t).text=="Waiting for players");r.min=1;
    r.is=Run::Is::Running;CHECK(!f.hint(r,t).on);f.press(r,t);CHECK(f.shown());c=f.catalogue(r,2,t);CHECK(c.cards.size()==1&&c.cards[0].verb=="Leave"&&f.key(Key::Enter,r,t).line=="unload");
    // Someone asks: his own wish never; an unknown one has the list read once; the key joins and goes along.
    r=Run();CHECK(!f.heard(7,0xa,t)&&f.heard(9,0xa,t)&&!f.heard(9,0xa,t+100));f.asking({{9,"Bea","race",0xa,2},{7,"Me","race",0xa,1},{8,"Old","coop",0xb,900}},t);
    auto h=f.hint(r,t);CHECK(h.on&&h.ask&&h.text=="Bea wants to play Hill");CHECK(f.acts(r,t)&&h.sub.size()>18&&h.sub.compare(h.sub.size()-17,17,"Hold for the list")==0);
    {Finder held=f;auto l=held.list(r,t);CHECK(held.shown()&&l.refresh&&l.line.empty()&&!held.takeGoWhenLoaded()&&held.catalogue(r,2,t).shelf==0&&!held.acts(r,t));held.list(r,t);CHECK(held.shown());}   // held it only looks, and does not close what is open
    a=f.press(r,t);CHECK(a.line=="fetch aaaaaaaaaaa1 race"&&f.takeGoWhenLoaded()&&!f.takeGoWhenLoaded());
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
    // The next world event: the first card, signing up by it or by the key when it is near; the way there shortly before, once; and whose turn it is to begin it.
    {using mod::jobclient::eventOf;const uint64_t at=1000000;auto ev=[&](int in,bool me,const std::string& who){return eventOf(R"({"event":{"id":"aaaaaaaaaaa9","name":"Storm","digest":"0000000900000000","start":1200,"in":)"+std::to_string(in)+R"(,"every":1200,"signed":2,"me":)"+(me?"true":"false")+R"(,"who":[)"+who+"]}}",at);};
     CHECK(!eventOf("{}",1)&&!eventOf(R"({"event":{"id":"a"}})",1));const std::string two=R"({"id":"8","name":"Bea"},{"id":"7","name":"Me"})";
     Finder q(7,"F11");Run o;q.jobs({job("aaaaaaaaaaa1","Hill","0000000a00000000",{"race"},false,"message",2)});q.event(ev(900,false,R"({"id":"8","name":"Bea"},{"id":"9","name":"Cid"})"));q.hello(1);CHECK(q.hint(o,at).text.find("Storm")==std::string::npos);
     q.press(o,at);q.key(Key::PageUp,o,at);auto c=q.catalogue(o,2,at);while(c.shelf!=0){q.key(Key::PageUp,o,at);c=q.catalogue(o,2,at);}
     CHECK(c.cards[0].name=="Storm"&&c.cards[0].tag=="in 15 min"&&c.cards[0].facts=="2 signed up|Bea, Cid|40 points"&&c.cards[0].verb=="Sign up");auto a=q.key(Key::Enter,o,at);CHECK(a.event==1200&&a.comes&&q.event()->me);
     c=q.catalogue(o,2,at);CHECK(c.cards[0].facts.find("You are signed up|3 signed up")==0&&c.cards[0].verb=="Do not come");a=q.key(Key::Enter,o,at);CHECK(a.event==1200&&!a.comes&&!q.event()->me);q.close();
     q.event(ev(80,false,""));const uint64_t later=at+SayMs+1;auto h=q.hint(o,later);CHECK(h.on&&h.ask&&h.text=="Storm: in 1:14"&&h.key=="F11");a=q.press(o,later);CHECK(a.event==1200&&a.comes&&!q.shown());   // the key itself
     q.event(ev(80,true,two));CHECK(q.eventStep(o,at).line.empty());h=q.hint(o,later+SayMs);CHECK(h.on&&!h.ask&&h.key.empty()&&h.sub.find("signed up")!=std::string::npos);
     a=q.eventStep(o,at+36000);CHECK(a.line=="fetch aaaaaaaaaaa9 coop"&&q.takeGoWhenLoaded());CHECK(q.eventStep(o,at+36500).line.empty());
     Run r;r.is=Run::Is::Ready;r.digest=9;r.name="Storm";CHECK(q.eventStep(r,at+79000).line.empty()&&q.eventStep(r,at+80100).line.empty()&&q.eventStep(r,at+86100).line=="go"&&q.eventStep(r,at+86300).line.empty());   // Bea is first; she did not
     Run in=r;in.is=Run::Is::Running;CHECK(q.eventStep(in,at+99000).line.empty());
     Finder b(8,"F11");b.event(ev(10,true,two));Run l=r;l.is=Run::Is::Loaded;CHECK(b.eventStep(l,at).go);CHECK(b.eventStep(r,at+10050).line=="go");
     {auto battle=ev(30,true,two);CHECK(battle->mode=="coop");battle=eventOf(R"({"event":{"id":"aaaaaaaaaaa9","name":"Battle","digest":"0000000900000000","mode":"race","start":1200,"in":30,"me":true}})",at);CHECK(battle&&battle->mode=="race");Finder m(7,"F11");m.event(battle);CHECK(m.eventStep(o,at).line=="fetch aaaaaaaaaaa9 race");}   // the sides against each other
     Finder d(7,"F11");d.event(ev(10,false,two));CHECK(d.eventStep(r,at+20000).line.empty());
     Finder p(7,"F11");p.came(Came::Deliver);p.event(ev(80,false,""));p.hello(1);CHECK(!p.hint(o,at).ask);}
    // The porters of the week: the ten best and he himself, wherever he stands; Enter goes on to the jobs.
    {std::string body=R"({"week":{"left":180000,"players":14,"rows":[)";for(int i=1;i<=10;++i)body+=std::string(i>1?",":"")+R"({"place":)"+std::to_string(i)+R"(,"name":"P)"+std::to_string(i)+R"(","points":)"+std::to_string(200-i*10)+R"(,"jobs":)"+std::to_string(11-i)+R"(,"wins":1,"best":0,"made":0})";
     const auto w=mod::jobclient::weekOf(body+R"(],"me":{"place":12,"name":"Me","points":10,"jobs":1}}})");CHECK(w&&w->rows.size()==11&&w->rows.back().mine&&w->rows.back().place==12&&!mod::jobclient::weekOf("{}")&&!mod::jobclient::weekOf("x"));
     {const auto m=mod::jobclient::weekOf(R"({"week":{"left":9,"players":2,"rows":[{"place":1,"name":"A","points":30,"id":"18446744073709551615"},{"place":2,"name":"B","points":10,"id":"11"},{"place":4,"name":"D","points":1,"id":"4"}]}})");using mod::jobclient::medalOf;
      CHECK(medalOf(m,18446744073709551615ull)=="1st this week"&&medalOf(m,11)=="2nd this week"&&medalOf(m,4).empty()&&medalOf(m,0).empty()&&medalOf(m,5).empty()&&medalOf(std::nullopt,11).empty());}
     {const auto in=mod::jobclient::weekOf(body+R"(],"me":{"place":3,"name":"P3","points":170}}})");CHECK(in&&in->rows.size()==10&&in->rows[2].mine);}
     // The porter level: his own first, the week, then who did most of all; told once when he reaches the next, a title or a medal.
     {using mod::jobclient::standingOf;const auto of=[](int64_t points,int64_t walked){return standingOf(R"({"porters":{"me":{"points":)"+std::to_string(points)+R"(,"deeds":{"walked":)"+std::to_string(walked)+R"(}},"here":[{"id":"11","points":2300},{"id":"0","points":1}],"best":[{"id":"11","name":"Far","points":2300}]}})");};
      const auto s=of(480,49);CHECK(s&&s->me&&s->here.size()==1&&s->here.at(11)==2300&&s->best.size()==1&&s->deeds[porterlevel::Walked]==49&&!standingOf("{}")&&!standingOf("x"));
      Finder q(7,"F11");Run o;q.week(w);q.standing(s);CHECK(q.takeReached().empty());q.press(o,t);q.key(Key::PageDown,o,t);auto c=q.catalogue(o,2,t);while(c.shelf!=7){q.key(Key::PageDown,o,t);c=q.catalogue(o,2,t);}
      CHECK(c.cards.size()==13&&c.shelves[7].count==13&&c.cards[0].name=="Level 4, Newcomer"&&c.cards[0].tag=="You"&&c.cards[0].text.find("20 more points to level 5. Your porter")==0&&c.cards[0].facts.empty()&&c.cards[1].name=="1.  P1"&&c.cards[12].name=="1.  Far"&&c.cards[12].tag=="All time"&&c.cards[12].text=="Level 10, Courier");
      q.standing(of(510,50));auto r=q.takeReached();CHECK(r.size()==2&&r[0]=="Porter level 5. New title: Runner"&&r[1]=="New medal. On foot, bronze"&&q.takeReached().empty());CHECK(q.catalogue(o,2,t).cards[0].facts=="On foot, bronze");
      q.standing(std::nullopt);CHECK(q.standing()&&q.takeReached().empty());q.standing(of(760,50));r=q.takeReached();CHECK(r.size()==1&&r[0]=="Porter level 6");
      q.here({mod::travel::Here{11,"Far",50}});q.key(Key::PageDown,o,t);c=q.catalogue(o,2,t);while(c.shelf!=1){q.key(Key::PageDown,o,t);c=q.catalogue(o,2,t);}CHECK(c.cards[0].facts.find("Level 10, Courier")==0);}
     Finder e(7,"F11");Run o;e.jobs({job("aaaaaaaaaaa1","Hill","0000000a00000000",{"race"},false,"message",2)});e.press(o,t);e.key(Key::PageDown,o,t);e.key(Key::PageDown,o,t);auto k=e.catalogue(o,2,t);CHECK(k.shelf==7&&k.cards.empty()&&k.nothing.find("no ranking")!=std::string::npos);
     e.week(w);k=e.catalogue(o,2,t);CHECK(k.cards.size()==11&&k.cards[0].name=="1.  P1"&&k.cards[0].text=="190 points"&&k.cards[0].facts=="10 jobs done|1 match won"&&k.cards[10].tag=="You"&&k.cards[0].about.find("2 days left")!=std::string::npos&&k.shelves[7].count==11);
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
     mod::jobclient::Asking b;b.player=9;b.name="Cid";b.mode="race";b.digest=5;b.ago=1;g.asking({u,b},n);g.press(o,n+1);CHECK(g.takeGoWhenLoaded()&&!g.takeJoin());g.asking({u,b},n);g.over(9,4);CHECK(g.hint(o,n).ask);g.over(9,5);CHECK(!g.hint(o,n).ask);{Run at;at.is=Run::Is::Ready;at.name="Hill";at.digest=5;g.asking({u},n+60000);auto h=g.hint(at,n+60000);CHECK(h.on&&h.text=="Hill is under way"&&h.sub=="Join: 3 players are in it. Hold for the list");CHECK(g.press(at,n+60000).line.empty());auto q=g.takeJoin();CHECK(q&&q->first==77);at.here=1;CHECK(g.press(at,n+60000).line=="go"&&!g.takeJoin());}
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
    // What he came for: the shelf it opens on when nobody asks, whether he is asked along, and what he is told first.
    {for(const auto& [w,c,shelf]:{std::tuple{"",Came::Matches,size_t(5)},{"matches",Came::Matches,size_t(5)},{"deliver",Came::Deliver,size_t(3)},{"people",Came::People,size_t(1)},{"build",Came::Build,size_t(5)}}){
      Finder g(7,"F11");Run o;const uint64_t n=1000000;CHECK(cameFor(w)==c);g.came(c);
      if(c==Came::People){Finder alone(7,"F11");alone.came(c);alone.jobs({job("aaaaaaaaaaa1","Hill","0000000500000000",{"race"},true,"message",0)});alone.press(o,n);CHECK(alone.catalogue(o,2,n).shelf==5);g.here({{9,"Bea",40,""}});}   // nobody to meet yet: what there is to play, not an empty page
      g.builder("F6");g.jobs({job("aaaaaaaaaaa1","Hill","0000000500000000",{"race"},true,"message",0)});
      g.hello(n);CHECK(g.hint(o,n).key==(c==Came::Build?"F6":"F11")&&g.hint(o,n+HelloMs).key==(c==Came::Build?"F11":"F6")&&!g.hint(o,n+2*HelloMs).on);
      g.press(o,n);CHECK(g.catalogue(o,2,n).shelf==shelf);g.close();
      mod::jobclient::Asking u;u.player=9;u.name="Bea";u.mode="race";u.digest=5;u.ago=1;g.asking({u},n);const bool peace=c==Came::Deliver;
      CHECK(g.hint(o,n).ask==!peace);const auto act=g.press(o,n);CHECK(act.line.empty()==peace&&g.shown()==peace);
      if(peace){CHECK(g.catalogue(o,2,n).shelf==3&&g.catalogue(o,2,n).shelves[0].count==1);}}}
    // The places that stay in this world: the hub first and offered to whoever has no plan, then his own, then the nearest; what each of them can do.
    {Finder g(7,"F11");Run o;const uint64_t n=1000000;const auto at=[](const char* id,bool hub,bool mine,double away){mod::places::Listed p;p.id=id;p.name=std::string("Place ")+id;p.by="Bea";p.hub=hub;p.mine=mine;p.away=away;return p;};
     g.homes({at("hub",true,false,40)},{});g.press(o,n);for(auto& c:g.catalogue(o,2,n).cards)CHECK(c.name!="Place hub");g.key(Key::Back,o,n);   // he is in it
     g.homes({at("far",false,false,900),at("near",false,false,50),at("else",false,false,-1),at("mine",false,true,3000),at("hub",true,false,7000)},{});g.press(o,n);
     CHECK(g.catalogue(o,2,n).cards.size()==1&&g.catalogue(o,2,n).cards[0].name=="Place hub");auto a=g.key(Key::Enter,o,n);CHECK(a.home=="hub"&&!g.shown());
     g.press(o,n);for(int k=0;k<6;++k)g.key(Key::PageDown,o,n);auto v=g.catalogue(o,2,n);CHECK(v.shelf==6&&v.shelves[6].count==5&&v.cards.size()==5);
     std::string order;for(auto& c:v.cards)order+=c.name.substr(6)+" ";CHECK(order=="hub mine near far else ");
     g.key(Key::More,o,n);CHECK(g.catalogue(o,2,n).cards.size()==5);                                // (the hub is the host's: nothing more to do with it)
     g.key(Key::Right,o,n);g.key(Key::More,o,n);v=g.catalogue(o,2,n);CHECK(v.cards.size()==3);a=g.key(Key::Enter,o,n);CHECK(a.change=="mine"&&a.home.empty()&&!g.shown());
     g.press(o,n);for(int k=0;k<6;++k)g.key(Key::PageDown,o,n);g.key(Key::Right,o,n);g.key(Key::More,o,n);g.key(Key::Right,o,n);CHECK(g.key(Key::Enter,o,n).down=="mine");
     g.close();g.press(o,n);for(int k=0;k<6;++k)g.key(Key::PageDown,o,n);g.key(Key::Right,o,n);g.key(Key::Right,o,n);g.key(Key::More,o,n);v=g.catalogue(o,2,n);CHECK(v.cards.size()==2&&v.cards[0].verb=="Hide");CHECK(g.key(Key::Enter,o,n).hide=="near");
     // A home of his crew: he may change it too. His own: opened to the crew, closed again, and as he left it once somebody else changed it.
     {Finder c(7,"F11");auto hers=at("hers",false,false,60),his=at("his",false,true,20);hers.may=hers.crew=true;const auto more=[&](int right){c.close();c.openAt(6,n);for(int k=0;k<right;++k)c.key(Key::Right,o,n);c.key(Key::More,o,n);std::string s;for(auto& x:c.catalogue(o,2,n).cards)s+=x.name+"|";return s;};
      c.homes({his,hers},{});      c.homes({his,hers},{});CHECK(more(0)=="Change it|Take it down|Never mind|"&&more(1)=="Change it|Hide it|Never mind|"&&c.key(Key::Enter,o,n).change=="hers");
      mod::jobclient::Crews mine;mine.mine=mod::jobclient::Crew{};mine.mine->id=3;mine.mine->name="Night Owls";c.crews(mine);CHECK(more(0)=="Change it|My crew may build on it|Take it down|Never mind|");c.key(Key::Right,o,n);auto a=c.key(Key::Enter,o,n);CHECK(a.share=="his"&&a.shareAs=="crew"&&a.down.empty());
      his.crew=true;his.last="Bea";c.homes({his,hers},{});CHECK(more(0)=="Change it|As I left it|Only I change it|Take it down|Never mind|");c.key(Key::Right,o,n);a=c.key(Key::Enter,o,n);CHECK(a.shareAs=="back");more(0);c.key(Key::Right,o,n);c.key(Key::Right,o,n);CHECK(c.key(Key::Enter,o,n).shareAs=="alone");
      c.close();c.openAt(6,n);CHECK(c.catalogue(o,2,n).cards[0].text.find("Bea changed it last.")!=std::string::npos&&c.catalogue(o,2,n).cards[1].text.find("You may build on it")!=std::string::npos);}
     Finder e(7,"F11");e.press(o,n);CHECK(e.catalogue(o,2,n).cards.empty());e.close();e.openAt(5,n);CHECK(e.shown()&&e.catalogue(o,2,n).shelf==5);
     // What the boards of a hub say.
     CHECK(e.board("next event",n)=="No event is planned"&&e.board("players here",n)=="1 player here"&&e.board("porters of the week",n)=="Porters of the week"&&e.board("x",n).empty());
     mod::jobclient::WorldEvent w;w.name="Storm";w.at=n+720000;e.event(w);e.here({mod::travel::Here{11,"Far",50}});CHECK(e.board("next event",n)=="Storm|in 12 min"&&e.board("players here",n)=="2 players here");
     CHECK(mod::signkinds::filled("Welcome|[players here], [x]",[&](const std::string& k){return e.board(k,n);})=="Welcome|2 players here, [x]"&&!mod::signkinds::live("[x]"));
     CHECK(mod::signkinds::spoken("Next? [next event].",[&](const std::string& k){return e.board(k,n);})=="Next? Storm, in 12 min."&&mod::signkinds::spoken("No news.",[](const std::string&){return std::string();})=="No news."&&mod::signkinds::spoken("[the sides]!",[](const std::string&){return std::string("A  1|B  2.");})=="A  1, B  2!");}
    // Sides: chosen under Porters or from the card under Right now; changed after a while, left; what the server says to it.
    {const auto body=[](const char* side,int points,int64_t in){return std::string(R"({"week":{"left":180000,"players":2,"rows":[],"sides":[{"id":"bridges","points":1250,"players":3},{"id":"mules","points":0,"players":0},{"id":"drowned","points":40,"players":1},{"id":"else","points":9}]},"porters":{"me":{"points":60)")+(*side?std::string(R"(,"side":{"faction":")")+side+R"(","standing":)"+std::to_string(points)+R"(,"change_in":)"+std::to_string(in)+"}":std::string())+R"(},"here":[{"id":"11","points":2300,"faction":"mules","standing":450},{"id":"12","points":5}],"best":[]}})";};
     Finder s(7,"F11");Run o;const auto give=[&](const std::string& b){s.week(mod::jobclient::weekOf(b));s.standing(mod::jobclient::standingOf(b));};uint64_t n=5000000;give(body("",0,0));
     CHECK(s.standing()->sides.size()==1&&mod::jobclient::rankText(s.standing()->sides.at(11))=="Raider"&&mod::jobclient::rankText({}).empty()&&s.board("the sides",n)=="Bridges  1250|MULEs  0|The Drowned  40");
     s.jobs({job("aaaaaaaaaaa1","Hill","0000000a00000000",{"race"},false,"message",2)});s.press(o,n);CHECK(s.catalogue(o,2,n).shelf==5);s.openAt(0,n);auto c=s.catalogue(o,2,n);CHECK(c.cards.size()==1&&c.cards[0].name=="Choose a side");
     s.key(Key::Enter,o,n);c=s.catalogue(o,2,n);CHECK(c.shelf==7&&c.card==1&&c.cards.size()==4&&c.shelves[7].count==4&&c.cards[1].name=="Bridges"&&c.cards[1].verb=="Join"&&c.cards[1].facts=="1,250 points this week|3 players"&&c.cards[2].facts=="0 points this week"&&c.cards[3].name=="The Drowned");
     // The quest of a side, for somebody on none: its card says whose it is and leads to joining them.
     {Finder w(7,"F11");w.week(mod::jobclient::weekOf(body("",0,0)));w.standing(mod::jobclient::standingOf(body("",0,0)));auto tar=job("aaaaaaaaaaa3","Tar","0000000c00000000",{"race"},false,"message",1);tar.side=2;tar.locked="faction";w.jobs({tar});w.openAt(5,n);c=w.catalogue(o,2,n);
      CHECK(c.cards.size()==1&&c.cards[0].tag=="The Drowned"&&c.cards[0].verb=="Join them"&&c.cards[0].about=="This one is only for The Drowned.");w.key(Key::Enter,o,n);c=w.catalogue(o,2,n);CHECK(c.shelf==7&&c.cards[c.card].name=="The Drowned"&&w.key(Key::Enter,o,n).side=="drowned");
      w.standing(mod::jobclient::standingOf(body("mules",0,0)));w.openAt(5,n);c=w.catalogue(o,2,n);CHECK(c.cards[0].tag=="Not yet");w.key(Key::Enter,o,n);CHECK(w.catalogue(o,2,n).shelf==5);}
     s.key(Key::Right,o,n);auto a=s.key(Key::Enter,o,n);CHECK(a.side=="mules"&&s.shown());s.sided(200,"",n);CHECK(s.catalogue(o,2,n).good);
     give(body("mules",410,7200));c=s.catalogue(o,2,n);CHECK(c.cards[1].name=="MULEs"&&c.cards[1].tag=="Your side"&&c.cards[1].facts.find("You: Raider|410 points|")==0&&c.cards[1].about=="590 more points to Ringleader"&&c.cards[2].name=="Bridges"&&c.cards[2].verb=="Not yet");
     n+=SayMs+1;a=s.key(Key::Enter,o,n);CHECK(a.side.empty()&&s.catalogue(o,2,n).say=="You can change sides in 2 hours.");n+=SayMs+1;give(body("mules",410,0));CHECK(s.catalogue(o,2,n).cards[2].verb=="Change sides"&&s.key(Key::Enter,o,n).side=="bridges");
     s.key(Key::Left,o,n);s.key(Key::More,o,n);c=s.catalogue(o,2,n);CHECK(c.title=="MULEs"&&c.cards.size()==2&&c.cards[0].verb=="Leave");a=s.key(Key::Enter,o,n);CHECK(a.side=="none"&&a.home.empty()&&a.report.empty());
     s.sided(403,"You can change sides in 5 hours",n);CHECK(s.catalogue(o,2,n).say=="You can change sides in 5 hours.");s.openAt(0,n);CHECK(s.catalogue(o,2,n).cards.empty());
     s.here({mod::travel::Here{11,"Far",50}});s.openAt(1,n);CHECK(s.catalogue(o,2,n).cards[0].facts=="Level 10, Courier|MULEs: Raider");
     // The land a side holds: on its card, on the card of a job that begins there, in a line for whoever has come into it, on a sign.
     auto held=mod::jobclient::weekOf(R"({"week":{"rows":[],"sides":[{"id":"mules","points":60,"players":1}],"lands":[{"id":"farm","side":"mules","points":40},{"id":"doctor","side":"nobody"},{"id":"nowhere","side":"mules"}]}})");CHECK(held&&held->held[size_t(lands::index("farm"))]==1&&held->held[size_t(lands::index("doctor"))]==-1);
     CHECK(s.board("the land",n)=="Nobody's land");s.week(held);s.openAt(7,n);{size_t with=0;for(auto& x:s.catalogue(o,2,n).cards)with+=x.facts.find("|Its land: Timefall Farm")!=std::string::npos;CHECK(with==1);}
     auto there=job("aaaaaaaaaaa1","Hill","0000000a00000000",{"race"},false,"message",2);there.place=true;there.region=200;there.at={100,10,-1500};s.jobs({there});s.openAt(3,n);{std::string all;for(size_t shelf=2;shelf<7;++shelf){s.openAt(shelf,n);for(auto& x:s.catalogue(o,200,n).cards)all+=x.facts+"\n";}CHECK(all.find("Timefall Farm, held by MULEs")!=std::string::npos);}
     s.close();s.jobs({});s.here({});s.hello(1);n+=10*AskMs;s.stands(200,{100,10,-1500},n);CHECK(!s.hint(o,n).on&&s.board("the land",n)=="Timefall Farm|Held by MULEs");n+=LandMs+1;s.stands(200,{101,10,-1500},n);auto told=s.hint(o,n);
     CHECK(told.on&&told.text=="Timefall Farm"&&told.sub=="Held by MULEs"&&told.key.empty()&&!s.hint(o,n+SayMs).on);
     // Not again for walking along its edge, but when he comes back from another one; land nobody holds is not told of.
     s.stands(200,{100,10,1319},n);n+=1000;s.stands(200,{100,10,-1500},n);n+=LandMs+1;s.stands(200,{100,10,-1500},n);CHECK(!s.hint(o,n).on);s.stands(200,{-1427,10,57},n);n+=LandMs+1;s.stands(200,{-1427,10,57},n);CHECK(!s.hint(o,n).on&&s.board("the land",n)=="Doctor|Held by nobody yet");
     s.stands(0,{100,10,-1500},n);CHECK(s.board("the land",n)=="Nobody's land");
     // The goal of the week: a card of its own, what a sign says, and told once when it is reached.
     {Finder g(7,"F11");const auto of=[&](const char* points,const char* met,const char* me){g.week(mod::jobclient::weekOf(std::string(R"({"week":{"left":200000,"players":2,"rows":[],"goal":{"target":1200,"helped":2,"points":)")+points+R"(,"met":)"+met+R"(,"me":)"+me+"}}}"));};
      CHECK(g.board("the goal",n)=="No goal here");of("1194","false","true");g.openAt(7,n);auto c=g.catalogue(o,2,n);CHECK(c.cards.size()==1&&c.shelves[7].count==1&&c.cards[0].name=="Everyone together"&&c.cards[0].tag=="99 %"&&c.cards[0].text.find("1,194 of 1,200 points this week")==0&&c.cards[0].facts=="2 players helped|You helped"&&c.cards[0].about.find("2 days left.")!=std::string::npos);
      CHECK(g.board("the goal",n)=="Everyone together|1,194 of 1,200 points"&&g.takeReached().empty());of("1204","true","true");CHECK(g.takeReached().size()==1&&g.takeReached().empty());of("1214","true","true");CHECK(g.takeReached().empty()&&g.catalogue(o,2,n).cards[0].tag=="Reached"&&g.board("the goal",n)=="Everyone together|Reached");
      Finder late(7,"F11");late.week(g.week());CHECK(late.takeReached().empty());}                    // reached before he came: his card says it
     s.week(mod::jobclient::weekOf(R"({"week":{"left":9,"players":0,"rows":[]}})"));s.openAt(7,n);CHECK(s.catalogue(o,2,n).cards.size()==1&&s.board("the sides",n)=="No sides here");}   // a server without them
    // Crews: begun with a name typed or taken, joined, asked along, answered; what is his to do in one, and what is not.
    {const auto body=[](const char* mine,const char* invites){return std::string(R"({"crews":{"rows":[{"id":4,"name":"Ghost Riders","mark":"GR","lead":"21","open":true,"players":3,"here":1,"points":90},{"id":5,"name":"Wolves","mark":"WLV","lead":"31","open":false,"players":1,"here":0,"points":0}],"invites":[)")+invites+"]"+mine+"}}";};
     Finder s(7,"F11");Run o;uint64_t n=5000000;s.openAt(8,n);CHECK(s.catalogue(o,2,n).shelf==7&&s.catalogue(o,2,n).shelves.size()==8&&s.board("the crews",n)=="No crews yet");   // a server without them has no such page
     s.key(Key::PageDown,o,n);CHECK(s.catalogue(o,2,n).shelf==0);
     s.crews(mod::jobclient::crewsOf(body("","")));CHECK(!mod::jobclient::crewsOf("{}")&&s.takeReached().empty()&&s.board("the crews",n)=="1.  Ghost Riders  90|2.  Wolves  0");s.openAt(8,n);
     auto c=s.catalogue(o,2,n);CHECK(c.shelf==8&&c.shelves.size()==9&&c.cards.size()==3&&c.cards[0].name=="Begin a crew"&&c.cards[1].name=="Ghost Riders"&&c.cards[1].verb=="Join"&&c.cards[1].facts=="Mark: GR|3 players|1 here now|90 points this week"&&c.cards[2].verb=="Ask to join");
     // Its name: typed, taken back letter by letter, too short, or one of those offered.
     auto a=s.key(Key::Enter,o,n);c=s.catalogue(o,2,n);CHECK(a.crew.empty()&&c.title=="A crew of your own"&&c.cards.size()==5&&c.cards[0].name=="Type its name"&&c.cards[1].name!=c.cards[2].name&&c.cards[4].verb=="Back");
     a=s.key(Key::Enter,o,n);CHECK(a.crew.empty()&&s.catalogue(o,2,n).say.find("3 letters")!=std::string::npos);n+=SayMs+1;
     for(char x:std::string(" The \"Lost\"xx "))s.type(char32_t(x));CHECK(s.catalogue(o,2,n).search=="The \"Lost\"xx ");for(int i=0;i<3;++i)s.key(Key::Erase,o,n);c=s.catalogue(o,2,n);CHECK(c.cards[0].name=="The \"Lost\""&&c.search=="The \"Lost\"");
     a=s.key(Key::Enter,o,n);CHECK(a.crew==R"({"do":"make","name":"The \"Lost\""})"&&s.catalogue(o,2,n).shelf==8&&s.catalogue(o,2,n).cards.size()==3);s.crewed(200,"",n);CHECK(s.catalogue(o,2,n).say=="Your crew: The \"Lost\". Its mark is on your name for everyone."&&s.catalogue(o,2,n).good);n+=SayMs+1;
     s.key(Key::Enter,o,n);for(int i=0;i<2;++i)s.key(Key::Right,o,n);c=s.catalogue(o,2,n);a=s.key(Key::Enter,o,n);CHECK(a.crew=="{\"do\":\"make\",\"name\":\""+c.cards[2].name+"\"}");s.crewed(403,"There is a crew of that name already.",n);CHECK(s.catalogue(o,2,n).say=="There is a crew of that name already."&&!s.catalogue(o,2,n).good);n+=SayMs+1;
     // Into one that is open, and one that has to be asked.
     s.key(Key::Right,o,n);a=s.key(Key::Enter,o,n);CHECK(a.crew==R"({"do":"join","id":4})");s.crewed(200,"",n);CHECK(s.catalogue(o,2,n).say=="You belong to Ghost Riders now.");n+=SayMs+1;
     s.key(Key::Right,o,n);s.key(Key::Right,o,n);a=s.key(Key::Enter,o,n);CHECK(a.crew==R"({"do":"join","id":5})");s.crewed(200,"",n);CHECK(s.catalogue(o,2,n).say.rfind("You asked.",0)==0);n+=SayMs+1;
     s.key(Key::Right,o,n);s.key(Key::More,o,n);c=s.catalogue(o,2,n);CHECK(c.cards.size()==2&&c.cards[0].name=="Report its name");a=s.key(Key::Enter,o,n);CHECK(a.report==R"({"player":"21","why":"words"})");
     // Asked along: told once, first of all things under Right now; no, or yes.
     const char* const call=R"({"id":5,"name":"Wolves","mark":"WLV","lead":"31","open":false,"players":1,"by":"Bob"})";s.crews(mod::jobclient::crewsOf(body("",call)));auto told=s.takeReached();CHECK(told.size()==1&&told[0].rfind("Bob asks you into the crew Wolves",0)==0);s.crews(mod::jobclient::crewsOf(body("",call)));CHECK(s.takeReached().empty());
     n+=SayMs+1;s.openAt(0,n);c=s.catalogue(o,2,n);CHECK(c.cards.size()==1&&c.cards[0].tag=="Asks you"&&c.cards[0].verb=="Join");s.key(Key::More,o,n);c=s.catalogue(o,2,n);CHECK(c.cards[0].name=="No thanks");CHECK(s.key(Key::Enter,o,n).crew==R"({"do":"no","id":5})");
     s.openAt(8,n);c=s.catalogue(o,2,n);CHECK(c.cards.size()==3&&c.cards[0].name=="Wolves"&&c.cards[1].name=="Begin a crew"&&c.cards[2].name=="Ghost Riders");CHECK(s.key(Key::Enter,o,n).crew==R"({"do":"join","id":5})");
     // His own, which he leads: who asks, who belongs to it, whom he asks along; whoever does not lead it is not offered what only a leader does.
     const auto mine=[](bool leads){return std::string(R"(,"mine":{"id":4,"name":"Ghost Riders","mark":"GR","lead":"7","open":true,"players":3,"here":2,"points":90,"place":1,"leads":)")+(leads?"true":"false")+R"(,"members":[{"id":"7","name":"Me","here":true,"lead":true,"points":50},{"id":"12","name":"Cid","here":false,"lead":false,"points":40},{"id":"11","name":"Far","here":true,"lead":false,"points":0}],"asks":[)"+(leads?R"({"id":"13","name":"Dee"})":"")+"]}";};
     s.crews(mod::jobclient::crewsOf(body(mine(true).c_str(),"")));told=s.takeReached();CHECK(told.size()==1&&told[0].rfind("Dee wants to join",0)==0);n+=SayMs+1;s.here({mod::travel::Here{11,"Far",50},mod::travel::Here{14,"Eve",90}});s.openAt(8,n);c=s.catalogue(o,2,n);
     CHECK(c.cards.size()==5&&c.cards[0].tag=="Your crew"&&c.cards[0].facts.find("Place 1 of all crews")!=std::string::npos&&c.cards[1].name=="Dee"&&c.cards[2].name=="Far"&&c.cards[2].verb=="Go to them"&&c.cards[3].name=="Cid"&&c.cards[3].verb=="Not here"&&c.cards[4].name=="Wolves"&&c.cards[4].verb=="Not now");
     s.key(Key::Right,o,n);CHECK(s.key(Key::Enter,o,n).crew==R"({"do":"take","who":"13"})"&&s.key(Key::More,o,n).crew==R"({"do":"refuse","who":"13"})");
     s.key(Key::Right,o,n);s.key(Key::More,o,n);CHECK(s.catalogue(o,2,n).cards.size()==2&&s.key(Key::Enter,o,n).crew==R"({"do":"out","who":"11"})");CHECK(s.key(Key::Enter,o,n).visit==11);
     s.openAt(8,n);s.key(Key::More,o,n);c=s.catalogue(o,2,n);CHECK(c.cards.size()==3&&c.cards[0].name=="Let them ask first"&&c.cards[1].name=="Leave this crew");CHECK(s.key(Key::Enter,o,n).crew==R"({"do":"closed"})");s.key(Key::More,o,n);s.key(Key::Right,o,n);CHECK(s.key(Key::Enter,o,n).crew==R"({"do":"leave"})");
     s.openAt(1,n);s.key(Key::More,o,n);CHECK(s.catalogue(o,2,n).cards.size()==4);s.key(Key::Back,o,n);s.key(Key::Right,o,n);s.key(Key::More,o,n);c=s.catalogue(o,2,n);CHECK(c.cards.size()==5&&c.cards[0].name=="Ask them into your crew");CHECK(s.key(Key::Enter,o,n).crew==R"({"do":"invite","who":"14"})");
     s.crews(mod::jobclient::crewsOf(body(mine(false).c_str(),"")));s.openAt(8,n);c=s.catalogue(o,2,n);CHECK(c.cards.size()==4&&c.cards[1].also.second.empty());s.key(Key::More,o,n);CHECK(s.catalogue(o,2,n).cards.size()==2&&s.catalogue(o,2,n).cards[0].name=="Leave this crew");s.key(Key::Back,o,n);s.key(Key::Right,o,n);s.key(Key::More,o,n);CHECK(s.catalogue(o,2,n).title=="Find something to play");
     const auto tag=mod::jobclient::standingOf(R"({"porters":{"here":[{"id":"11","points":10,"crew":"GR"}]}})");CHECK(tag&&tag->marks.at(11)=="GR");}
    // A quest line: what comes later says why it is closed, opens with a word, and is what is offered next; one for another side stays shut, unless somebody takes him along.
    {Finder q(7,"F11");Run o;uint64_t n=6000000;auto one=job("aaaaaaaaaaa1","Hill","0000000a00000000",{"race"},false,"message",9),two=job("aaaaaaaaaaa2","Valley","0000000b00000000",{"race"},false,"message",5),tar=job("aaaaaaaaaaa3","Tar","0000000c00000000",{"race"},false,"message",1);
     const auto got=mod::jobclient::listOf(R"({"jobs":[{"id":"aaaaaaaaaaa2","name":"Valley","version":1,"digest":"0000000b00000000","modes":["race"],"after":"aaaaaaaaaaa1","after_name":"Hill","faction":"drowned","locked":"after"}]})");CHECK(got.size()==1&&got[0].side==2&&got[0].after=="aaaaaaaaaaa1"&&got[0].afterName=="Hill"&&got[0].locked=="after");
     two.after=one.id;two.afterName="Hill";two.locked="after";tar.side=2;tar.locked="faction";q.jobs({one,two,tar});CHECK(q.takeReached().empty());q.press(o,n);auto c=q.catalogue(o,2,n);
     CHECK(c.cards[1].name=="Valley"&&c.cards[1].tag=="Not yet"&&c.cards[1].verb=="Not yet"&&c.cards[1].about=="This one opens after Hill."&&c.cards[2].facts.find("For The Drowned|")==0&&c.cards[2].about=="This one is only for The Drowned.");
     q.key(Key::Right,o,n);auto a=q.key(Key::Enter,o,n);CHECK(a.line.empty()&&q.shown()&&q.catalogue(o,2,n).say.find("This one opens after Hill.")==0);
     q.key(Key::Left,o,n);a=q.key(Key::Enter,o,n);CHECK(a.line=="fetch aaaaaaaaaaa1 race"&&!q.next());o.is=Run::Is::Running;o.name="Hill";q.saw(o,n);o.is=Run::Is::Over;q.saw(o,n);
     two.locked.clear();q.jobs({one,two,tar});const auto r=q.takeReached();CHECK(r.size()==1&&r[0]=="Open now: Valley"&&q.next()&&q.next()->name=="Valley"&&q.hint(o,n+SayMs+1).text=="Next: Valley");
     q.press(o,n);c=q.catalogue(o,2,n);CHECK(c.cards.size()==3&&c.cards[0].name=="Valley"&&c.cards[0].tag=="Comes next"&&c.cards[1].name=="Play again");a=q.key(Key::Enter,o,n);CHECK(a.line=="fetch aaaaaaaaaaa2 race");
     Finder w(7,"F11");w.jobs({tar});w.asking({{9,"Bea","race",0xc,1}},n);Run z;CHECK(w.press(z,n).line=="fetch aaaaaaaaaaa3 race");}
    return failures?1:0;
}
