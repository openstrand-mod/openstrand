// The group's menu (groupmenu.h) without a game or a server: what it lists, that nothing is done before its preview, that a question whose ground has
// changed is taken back, and what is sent.
#include "groupmenu.h"
#include "../world/json.h"
#define TEST_LABEL "groupmenu"
#include "../common/test_support.h"
using namespace mod::groupmenu;using K=Key;using Is=Act::Is;using T=Thing;using mod::overlay::MenuLayout;
namespace {
constexpr uint64_t Now=500000000;const int64_t S=int64_t(Now/1000);
const char* const Lines=R"("lines":[
 {"id":31,"ago":420,"kind":"story","by":"Bea","everybody":true,"count":1,"orders":[20,21,22,24]},
 {"id":30,"ago":900,"kind":"stolen","by":"","hash":1,"count":2},
 {"id":29,"ago":4000,"kind":"delivered","by":"Cid","hash":7,"count":3,"order":38},
 {"id":28,"ago":4100,"kind":"delivered","by":"Me","mine":true,"whom":"Bea","hash":1,"count":1},
 {"id":25,"ago":90000,"kind":"gear","by":"Me","mine":true,"count":1,"kept":5,"made":11,"waiting":2},
 {"id":9,"ago":200000,"kind":"gone","by":"Me","mine":true,"hash":6,"count":2,"undo":2},
 {"id":8,"ago":900000,"kind":"lost","by":"Me","mine":true,"hash":2,"count":1,"undone":true}])";
std::string body(const char* version,const std::string& waiting,const char* fetched="[]",int seen=10){return "{\"format\":1,\"version\":\""+std::string(version)+"\",\"seen\":"+std::to_string(seen)+","+Lines+",\"waiting\":"+waiting+",\"fetched\":"+fetched+"}";}
const std::string Two=R"([{"batch":"s1","how":"own-waits","ago":90000,"ready":true,"items":[{"n":1,"hash":5,"where":"porter","slot":15},{"n":2,"hash":1,"where":"porter"},{"n":4,"hash":1,"where":"porter"}]},{"batch":"s2","how":"back","ago":600,"ready":true,"items":[{"n":1,"hash":6,"where":"shelf","carrier":"term-201-19"}]}])";
Names names(){return {[](uint32_t h,double){return "Item "+std::to_string(h);},[](int64_t m){return "Order No. "+std::to_string(m);},[](uint32_t h,double){return h==5?2.:10.;}};}
Menu made(const std::string& b,bool card=true){Menu m("F4",card);m.names(names());m.read(*journalOf(b,S),Now);return m;}
size_t rowOf(const mod::overlay::Menu& p,const std::string& text){for(size_t i=0;i<p.rows.size();++i)if(p.rows[i].text==text)return i;return Menu::npos;}
Act to(Menu& m,const std::string& text){const auto i=rowOf(m.picture(Now),text);CHECK(i!=Menu::npos);return m.click(Menu::npos,i,Menu::npos,Now);}
void reading(){
    for(const char* bad:{"","[]","{}","{\"format\":2,\"version\":\"a\",\"lines\":[]}","{\"format\":1,\"version\":\"a\"}"})CHECK(!journalOf(bad,S));
    const auto u=journalOf(R"({"format":1,"version":"b","unchanged":true})",S);CHECK(u&&u->unchanged);
    auto m=made(body("a",Two));CHECK(m.version()=="a"&&m.waits()==4);m.read(*u,Now);CHECK(m.version()=="b"&&m.waits()==4&&m.news()==4);}
void away(){
    auto m=made(body("a",Two));CHECK(m.news()==4&&!m.step());                                        // closed: nothing is read
    m.open();auto p=m.picture(Now);CHECK(p.open&&p.page==0&&p.rows.size()==4&&p.pages[0].news&&p.pages[1].count==4);
    if(p.rows.size()!=4)return;
    CHECK(p.rows[0].head=="The story"&&p.rows[0].text=="Bea took the story further"&&p.rows[0].sub=="Order No. 20|Order No. 21|2 more"&&p.rows[0].side=="7 min ago"&&p.rows[0].fresh);
    CHECK(p.rows[1].head=="Your cargo"&&p.rows[1].text=="A MULE took your cargo"&&p.rows[1].sub=="Item 1 \xC3\x97"+std::string("2")&&p.rows[2].text=="Cid delivered your cargo"&&p.rows[2].head.empty());
    CHECK(p.rows[3].head=="Your own things"&&p.rows[3].sub=="16 things|2 wait for you"&&p.rows[3].side=="1 day ago");
    const auto a=m.step();CHECK(a.is==Is::Seen&&a.line==31&&!m.step()&&m.news()==0&&bodies(a)==std::vector<std::string>{R"({"op":"seen","id":31})"});
    CHECK(m.picture(Now).rows[0].fresh&&!m.picture(Now).pages[0].news);                              // still marked while he looks at it
    m.close();m.open();p=m.picture(Now);CHECK(p.rows.size()!=4||!p.rows[0].fresh);
    // Up from the first is the last; its button leads to what waits.
    m.click(0,Menu::npos,Menu::npos,Now);m.key(K::Up,Now);CHECK(m.picture(Now).row==3);CHECK(!m.key(K::Enter,Now)&&m.picture(Now).page==1);
    // Nothing new: it opens on the cargo.
    auto q=made(body("a","[]","[]",31));CHECK(!q.news());q.open();CHECK(q.picture(Now).page==1);q.key(K::Left,Now);CHECK(q.picture(Now).rows.empty()&&q.picture(Now).nothing=="Nothing happened while you were away.");}
void fetching(){
    auto m=made(body("a",Two));m.open();m.key(K::Right,Now);auto p=m.picture(Now);
    CHECK(p.rows[0].head=="Waiting for you"&&p.rows[0].text=="Item 5"&&p.rows[1].text=="Item 1 \xC3\x97"+std::string("2")&&p.rows[2].sub=="You put it back|From a private locker"&&p.under=="4 things wait for you");
    CHECK(p.detail.acts.size()==2&&p.detail.acts[1].text=="Fetch everything"&&p.detail.acts[1].key=="Del");
    // First what it would do; no leaves everything as it is.
    CHECK(!m.key(K::More,Now));p=m.picture(Now);CHECK(p.detail.ask&&p.detail.title=="Fetch 4 things?"&&p.detail.points.size()==5&&p.detail.facts[0].second=="22 kg");
    CHECK(!m.key(K::Down,Now)&&m.picture(Now).detail.ask);CHECK(!m.key(K::Back,Now)&&!m.picture(Now).detail.ask&&m.shown());
    m.key(K::More,Now);auto a=m.key(K::Enter,Now);CHECK(a.is==Is::Fetch&&bodies(a)==(std::vector<std::string>{R"({"op":"restore","batch":"s1","items":[1,2,4]})",R"({"op":"restore","batch":"s2","items":[1]})"}));
    m.key(K::Down,Now);CHECK(!m.key(K::Enter,Now));p=m.picture(Now);CHECK(p.detail.points[0]=="2 things come onto your back.");a=m.key(K::Enter,Now);CHECK(bodies(a)==std::vector<std::string>{R"({"op":"restore","batch":"s1","items":[2,4]})"});
    // The things are gone meanwhile (another PC of his): the question goes too.
    m.key(K::Enter,Now);CHECK(m.picture(Now).detail.ask);m.read(*journalOf(body("c",R"([{"batch":"s1","how":"own-waits","ago":1,"ready":true,"items":[{"n":2,"hash":1,"where":"porter"}]}])"),S),Now);
    p=m.picture(Now);CHECK(!p.detail.ask&&p.say=="That has changed in the meantime.");
    // The game has not let go of them yet: said, not sent.
    auto n=made(body("a",R"([{"batch":"s1","how":"joined","ago":5,"ready":false,"items":[{"n":1,"hash":5,"where":"porter"}]}])"));n.open();n.key(K::Right,Now);CHECK(!n.picture(Now).detail.acts[0].able&&!n.key(K::Enter,Now)&&!n.picture(Now).detail.ask&&!n.picture(Now).say.empty());
    m.answered(a,200,"",2,Now);CHECK(m.picture(Now).good&&m.picture(Now).say=="2 things are with you now."&&m.picture(Now+SayMs).say.empty());
    m.answered(a,0,"",0,Now);CHECK(!m.picture(Now).good&&m.picture(Now).say.find("does not answer")!=std::string::npos);}
void mine(){
    auto m=made(body("a","[]",R"(["c4","c5"])"));
    m.things({{T::Is::With,1,0,"c1"},{T::Is::With,1,0,"c4"},{T::Is::With,7,0,"c2","","",38},{T::Is::Locker,4,0,"c5","","Lake Knot City"},{T::Is::Other,3,0,"c6","Bea","",0,1840,mod::overlay::Vec3{1,2,3}},{T::Is::Ground,2,0,"c7","","",0,310,mod::overlay::Vec3{4,5,6}},{T::Is::Ground,2,0,"c8","","",0,20,mod::overlay::Vec3{7,8,9}}});
    m.open();m.key(K::Right,Now);auto p=m.picture(Now);CHECK(p.rows[0].text=="Item 1 \xC3\x97"+std::string("2")&&p.rows[0].head=="With you"&&p.rows.size()==7&&p.rows[3].side=="1.8 km"&&p.rows[6].head=="Used up or lost");
    // Only what he fetched goes back, asked first.
    CHECK(!m.key(K::Enter,Now)&&m.picture(Now).detail.ask);auto a=m.key(K::Enter,Now);CHECK(a.is==Is::Aside&&bodies(a)==std::vector<std::string>{R"({"op":"aside","ids":["c4"]})"});
    to(m,"Item 7");CHECK(m.picture(Now).detail.acts.empty()&&!m.key(K::Enter,Now)&&!m.picture(Now).detail.ask);
    // The way to what lies out there, at once, and off again.
    m.click(Menu::npos,4,Menu::npos,Now);a=m.key(K::Enter,Now);CHECK(a.is==Is::Way&&a.ids==std::vector<std::string>{"c7"}&&a.at&&(*a.at)[0]==4);m.way("c7");CHECK(m.key(K::Enter,Now).is==Is::NoWay);
    // Taking back what was used up.
    to(m,"Your cargo is used up");CHECK(!m.key(K::Enter,Now)&&m.picture(Now).detail.ask&&m.picture(Now).detail.points.size()==2);a=m.key(K::Enter,Now);CHECK(a.is==Is::Undo&&bodies(a)==std::vector<std::string>{R"({"op":"undo","id":9})"});
    m.answered(a,409,"found",0,Now);CHECK(m.picture(Now).say=="Somebody has found it already.");
    // His choice stays on the same thing when another comes before it.
    to(m,"Item 3");m.things({{T::Is::With,9,0,"c9"},{T::Is::With,8,0,"c10"},{T::Is::Other,3,0,"c6","Bea","",0,90}});p=m.picture(Now);CHECK(p.rows[p.row].text=="Item 3");m.things({});CHECK(m.picture(Now).row==0);}
void rest(){
    auto m=made(body("a","[]"));m.open();CHECK(m.picture(Now).pages.size()==3);m.key(K::PageDown,Now);m.key(K::PageDown,Now);auto p=m.picture(Now);
    CHECK(p.page==2&&p.rows.size()==7&&p.rows[0].head=="In the last hour"&&p.rows[2].head=="In the last day"&&p.rows[4].head=="In the last week"&&p.rows[6].head=="Before that"&&p.rows[6].quiet&&p.rows[3].text=="You delivered Bea's cargo");
    m.settings({{"voice","Voice","Talk.",false,true}});m.key(K::Right,Now);p=m.picture(Now);CHECK(p.page==3&&p.rows[0].on==0&&p.rows[0].sub=="From the next start on");const auto a=m.key(K::Enter,Now);CHECK(a.is==Is::Set&&a.key=="voice"&&a.on);m.answered(a,200,"",0,Now);CHECK(m.picture(Now).say=="It counts from the next start on.");
    m.key(K::Right,Now);CHECK(m.picture(Now).page==0);m.hands(true);CHECK(m.picture(Now).keys[1].first=="B");CHECK(!m.key(K::Back,Now)&&!m.shown()&&!m.picture(Now).open);
    // The list goes along with the choice, and the row is always in view.
    std::vector<mod::overlay::Menu::Row> rows(40);for(size_t i=0;i<rows.size();i+=5)rows[i].head="x";size_t first=0;
    for(size_t i:{0,1,20,39,38,3,0}){first=MenuLayout::keep(rows,i,first,680);mod::overlay::Menu q;q.rows=rows;q.first=first;const auto l=MenuLayout::of(1920,1080);CHECK(l.row(q,i).w>0);}
    CHECK(first==0&&MenuLayout::keep(rows,39,0,680)>25&&MenuLayout::keep(rows,39,39,680)<35&&MenuLayout::keep({},3,2,680)==0);}
void card(){
    auto m=made(body("a",Two));CHECK(!m.tidings(Now).on);m.calm(Now);const auto t=m.tidings(Now+1);CHECK(t.on&&t.rows.size()==4&&t.key=="F4"&&!m.tidings(Now+CardMs).on);m.calm(Now+2*CardMs);CHECK(!m.tidings(Now+2*CardMs+1).on);   // once
    auto o=made(body("a",Two));o.open();o.close();o.calm(Now);CHECK(!o.tidings(Now+1).on);                                 // he has looked already
    auto off=made(body("a",Two),false);off.calm(Now);CHECK(!off.tidings(Now+1).on);auto old=made(body("a","[]","[]",31));old.calm(Now);CHECK(!old.tidings(Now+1).on);}
}
int main(){
    try{reading();away();fetching();mine();rest();card();}catch(const std::exception& e){std::fprintf(stderr,TEST_LABEL " oracle: %s\n",e.what());return 1;}
    if(failures)return 1;
    std::puts("group menu tests: ok");return 0;}
