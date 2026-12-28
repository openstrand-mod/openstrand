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
// Who else plays here, what the server is and what the mod does: pages that need no group.
void here(){
    using mod::overlay::Vec3;using P=Menu::Page;Menu m("",false,false);m.names(names());CHECK(!m.has(P::Players)&&!m.open(P::Players)&&!m.shown());
    Person bea,cid,far;bea.id="@7";bea.name="Bea";bea.go="7";bea.nearby=bea.watch=true;bea.metres=320;bea.heading="north-east";bea.state="riding";bea.at=Vec3{1,2,3};
    cid.id="@8";cid.name="Cid";cid.metres=2400;cid.at=Vec3{4,5,6};far.id="@9";far.name="Dan";far.otherArea=true;
    // The server's list adds whoever nobody sees, once each, and never himself.
    const auto all=peopleOf({bea,cid,far},{"Me","Bea","Cid","Dan","Eve","Bea"},"Me");CHECK(all.size()==5&&all[3].name=="Eve"&&all[3].id.empty()&&all[4].name=="Bea");
    Server s;s.is=Server::Is::Read;s.name="Bea's group";s.preset="friends";s.online=6;s.known=9;s.limit=64;s.rules={"Everybody sees everything."};s.deliveries={{38,38,9,true,false,{"Cid","Bea"}},{0,-1,-1,false,true,{"Dan"}}};s.boards={"Players 1 of 1\nDelivered\n1. Cid: 12\nYou: 3 (rank 2)","Your statistics 1 of 1\nPrivate here.\nWalked: 3 km"};
    m.people(all,s,Now);CHECK(m.open(P::Players)&&m.shown());auto p=m.picture(Now);
    CHECK(p.title=="OpenStrand"&&p.under.empty()&&p.pages.size()==1&&p.pages[0].name=="Players"&&p.pages[0].count==5);
    CHECK(p.rows[0].head=="Near you"&&p.rows[0].text=="Bea"&&p.rows[0].sub=="riding|north-east"&&p.rows[0].side=="320 m"&&p.rows[1].head=="On this server"&&p.rows[1].side=="2.4 km"&&p.rows[2].sub=="In another region"&&p.rows[3].quiet);
    CHECK(p.detail.acts.size()==3&&p.detail.acts[2].key=="Space"&&p.detail.acts[2].text=="Watch them");
    // The way at once, going there only after the question, watching at once.
    auto a=m.key(K::Enter,Now);CHECK(a.is==Is::Way&&a.ids==std::vector<std::string>{"@7"}&&a.at&&(*a.at)[0]==1);m.way("@7");CHECK(m.key(K::Enter,Now).is==Is::NoWay);
    CHECK(!m.key(K::More,Now)&&m.picture(Now).detail.ask);a=m.key(K::Enter,Now);CHECK(a.is==Is::Go&&a.key=="7"&&a.name=="Bea");
    a=m.key(K::Third,Now);CHECK(a.is==Is::Watch&&a.ids==std::vector<std::string>{"@7"});
    // Who leaves while he is asked takes the question along.
    m.key(K::More,Now);m.people({cid},s,Now);p=m.picture(Now);CHECK(!p.detail.ask&&p.say=="That has changed in the meantime.");
    m.key(K::Third,Now);CHECK(m.shown());                                                       // nothing there for that key
    m.people({far},s,Now);CHECK(m.picture(Now).detail.acts.empty()&&m.picture(Now).detail.text.find("another region")!=std::string::npos);
    p=m.picture(Now);const auto at=[&](const char* t){const auto i=rowOf(p,t);CHECK(i!=Menu::npos);return i==Menu::npos?size_t(0):i;};
    CHECK(p.rows[at("Order No. 38")].head=="Deliveries under way"&&p.rows[at("Order No. 38")].sub=="Cid & Bea|You are on it too"&&m.orders().count(38)&&p.rows[at("Bea's group")].side=="6 online"&&p.rows[at("Delivered")].head=="Statistics"&&p.rows[at("Delivered")].sub=="1. Cid: 12"&&p.rows[at("Your statistics")].head.empty()&&p.rows[at("Everybody sees everything.")].head=="Its rules");
    to(m,"Delivered");CHECK(m.picture(Now).detail.points==(std::vector<std::string>{"1. Cid: 12","You: 3 (rank 2)"}));
    Server gone;gone.is=Server::Is::Silent;m.people({},gone,Now);CHECK(rowOf(m.picture(Now),"The server does not answer")==0);
    // The mod: what does not work comes first, then what waits, then what is on, by its group.
    using Q=Part::Is;Status t;t.version="OpenStrand (build ab)";t.mode="On your own";t.parts={{Q::On,"a","Chat","Talk","","2 lines","You write to each other."},{Q::Waiting,"b","Orders","Story","no server","",""},{Q::On,"c","Voice","Talk","","",""},{Q::Broken,"d","Map","Seeing","the game's map differs","","You see friends."},{Q::On,"e","Way","Seeing","","",""}};
    m.status(t);CHECK(m.open(P::Status));p=m.picture(Now);CHECK(p.pages.size()==2&&p.pages[1].news&&p.pages[1].count==1&&p.rows.size()==6);
    if(p.rows.size()!=6)return;
    CHECK(p.rows[0].sub=="1 thing does not work"&&p.detail.facts.size()==2&&p.detail.facts[1].second=="None"&&p.rows[1].head=="Not working"&&p.rows[1].text=="Map"&&p.rows[1].sub=="the game's map differs"&&p.rows[2].head=="Waiting for something"&&p.rows[3].head=="Talk"&&p.rows[3].sub=="2 lines"&&p.rows[4].text=="Voice"&&p.rows[4].head.empty()&&p.rows[5].head=="Seeing");
    m.key(K::Down,Now);CHECK(m.picture(Now).detail.text=="You see friends."&&m.picture(Now).detail.points==std::vector<std::string>{"the game's map differs"});
    t.parts.erase(t.parts.begin()+3);t.server=t.online=true;t.ping=34;t.players=2;t.nearby=0;m.status(t);m.click(Menu::npos,0,Menu::npos,Now);p=m.picture(Now);CHECK(p.rows[0].sub=="Everything works"&&!p.pages[1].news&&p.detail.facts.size()==5&&p.detail.facts[2].second=="34 ms");
    // In a group they stand among the others, and its own key still opens on what is new.
    auto g=made(body("a",Two));g.people({bea},s,Now);g.status(t);CHECK(g.open(P::Status));g.close();g.open();p=g.picture(Now);CHECK(p.title=="Your group"&&p.pages.size()==5&&p.page==0&&p.pages[2].name=="Players"&&p.pages[4].name=="Mod status");}
void rest(){
    auto m=made(body("a","[]"));m.open();CHECK(m.picture(Now).pages.size()==3);m.key(K::PageDown,Now);m.key(K::PageDown,Now);auto p=m.picture(Now);
    CHECK(p.page==2&&p.rows.size()==7&&p.rows[0].head=="In the last hour"&&p.rows[2].head=="In the last day"&&p.rows[4].head=="In the last week"&&p.rows[6].head=="Before that"&&p.rows[6].quiet&&p.rows[3].text=="You delivered Bea's cargo");
    {   // the launcher's settings: a switch, a choice of three, and one the host decides
        namespace ms=world::menusettings;const ms::Option off{"0","Off","Quiet."},on{"1","On","Loud."};
        const std::vector<ms::Choice> all={{"voice","Voice","Only for you","0",false,{off,on}},{"hide_tips","No tip cards","Only for you","0",false,{off,on}},{"early","Finishing early","For the whole group","ask",false,{{"allow","As the game allows","A."},{"ask","Only when everyone agrees","B."},{"all","Only with every case","C."}}},{"bosses","Bosses","For the whole group","1",true,{off,on}}};
        const auto same=ms::choices(json::parse(ms::document(all).dump()));CHECK(same.size()==4&&same[2].options[1].text=="B."&&same[3].host&&!same[0].host&&ms::isSwitch(same[0])&&!ms::isSwitch(same[2]));
        CHECK(ms::wishes(json::parse(ms::document(ms::Wishes{{"early","all"}}).dump()))==(ms::Wishes{{"early","all"}}));
        for(auto bad:{R"({"format":2,"settings":[]})",R"({"format":1,"settings":[{"key":"a","name":"","part":"","value":"2","options":[{"value":"1","label":"","text":""}]}]})",R"({"format":1,"settings":[{"key":"A b","name":"","part":"","value":"1","options":[{"value":"1","label":"","text":""}]}]})"}){bool no=false;try{ms::choices(json::parse(bad));}catch(const std::exception&){no=true;}CHECK(no);}
        for(auto bad:{R"({"format":1,"wishes":{"a":1}})",R"({"format":1,"wishes":{"a\nb":"1"}})",R"({"format":1,"wishes":[]})"}){bool no=false;try{ms::wishes(json::parse(bad));}catch(const std::exception&){no=true;}CHECK(no);}
        const ms::Wishes began={{"voice","0"},{"hide_tips","0"},{"early","ask"},{"bosses","1"}};const auto with=[&](const ms::Wishes& w){m.settings(settingsOf(all,w,began));return m.picture(Now);};
        with({});m.key(K::Right,Now);p=m.picture(Now);
        CHECK(p.page==3&&p.rows.size()==4&&p.rows[0].on==0&&p.rows[0].head=="Only for you"&&p.rows[1].head.empty()&&p.rows[2].head=="For the whole group"&&p.rows[2].on==-1&&p.rows[2].sub=="Only when everyone agrees"&&p.rows[0].sub.empty()&&p.detail.points==std::vector<std::string>{"On: Loud."});
        auto a=m.key(K::Enter,Now);CHECK(a.is==Is::Set&&a.key=="voice"&&a.value=="1");
        // It is shown as he wants it, and that it does not count yet; the ones the game takes at once count.
        p=with({{"voice","1"},{"hide_tips","1"},{"bosses","0"},{"early","none"},{"other","1"}});CHECK(p.rows[0].on==1&&p.rows[0].sub=="From the next start on"&&p.rows[1].on==1&&p.rows[1].sub.empty()&&p.rows[3].on==1&&p.rows[2].sub=="Only when everyone agrees");
        m.answered(a,200,"",0,Now);CHECK(m.picture(Now).say=="It counts from the next start on.");a=m.key(K::Enter,Now);CHECK(a.value=="0");
        p=with({{"voice","0"}});CHECK(p.rows[0].on==0&&p.rows[0].sub.empty());                     // changed back: nothing waits
        m.key(K::Down,Now);a=m.key(K::Enter,Now);CHECK(a.key=="hide_tips"&&a.value=="1");m.answered(a,200,"",0,Now);CHECK(m.picture(Now).say=="It is on now.");
        m.key(K::Down,Now);a=m.key(K::Enter,Now);CHECK(a.key=="early"&&a.value=="all");a=m.key(K::More,Now);CHECK(a.value=="allow"&&m.picture(Now).detail.points.size()==2);
        p=with({{"early","all"}});CHECK(p.rows[2].sub=="Only with every case|From the next start on");m.answered(a,500,"",0,Now);CHECK(m.picture(Now).say=="That could not be saved. Try again in a moment.");
        // Values that do the same are one point, in their order.
        {   const std::vector<ms::Choice> suit={{"suit","Suit","Only for you","game",false,{{"game","As in the save","S."},{"0","Blue","W."},{"1","Red","W."},{"2","None","N."},{"3","Gold","W."}}}};
            const ms::Wishes none;auto n=made(body("a","[]"));n.open();n.settings(settingsOf(suit,none,none));n.picture(Now);for(int i=0;i<3;++i)n.key(K::Right,Now);
            CHECK(n.picture(Now).detail.points==(std::vector<std::string>{"Blue, Red, Gold: W.","None: N."}));
            n.settings(settingsOf(suit,{{"suit","1"}},none));CHECK(n.picture(Now).detail.points==(std::vector<std::string>{"As in the save: S.","Blue, Gold: W.","None: N."}));}
        // What the host decides is only shown.
        m.key(K::Down,Now);CHECK(!m.key(K::Enter,Now)&&m.picture(Now).detail.points.back()=="The host of this group decides this."&&m.picture(Now).detail.acts.empty());}
    m.key(K::Right,Now);CHECK(m.picture(Now).page==0);m.hands(true);CHECK(m.picture(Now).keys[1].first=="B");CHECK(!m.key(K::Back,Now)&&!m.shown()&&!m.picture(Now).open);
    // The list goes along with the choice, and the row is always in view.
    std::vector<mod::overlay::Menu::Row> rows(40);for(size_t i=0;i<rows.size();i+=5)rows[i].head="x";size_t first=0;
    for(size_t i:{0,1,20,39,38,3,0}){first=MenuLayout::keep(rows,i,first,680);mod::overlay::Menu q;q.rows=rows;q.first=first;const auto l=MenuLayout::of(1920,1080);CHECK(l.row(q,i).w>0);}
    CHECK(first==0&&MenuLayout::keep(rows,39,0,680)>25&&MenuLayout::keep(rows,39,39,680)<35&&MenuLayout::keep({},3,2,680)==0);}
void why(){CHECK(codeOf(R"j({"status":"409","code":409,"message":"somebody (else) has it (found)"})j")=="found"&&codeOf(R"({"message":"no"})").empty()&&codeOf("x").empty()&&codeOf("[]").empty());}
void key(){
    OneKey k;auto at=[&](bool down,bool open,uint64_t t){const auto r=k.look(down,open,Now+t);return std::pair<bool,bool>(r.press,r.held);};using P=std::pair<bool,bool>;
    CHECK(at(false,false,0)==P(false,false)&&at(true,false,10)==P(false,false)&&at(true,false,200)==P(false,false)&&at(false,false,260)==P(true,false)&&at(false,true,300)==P(false,false));
    // Held it is the panel's, and lets no menu open as he lets go.
    CHECK(at(true,false,1000)==P(false,false)&&at(true,false,1400)==P(false,true)&&at(false,false,1500)==P(false,false));
    // It closes the menu as it goes down, and nothing more comes of that press.
    CHECK(at(true,true,2000)==P(true,false)&&at(true,false,2500)==P(false,false)&&at(false,false,2600)==P(false,false)&&at(true,false,3000)==P(false,false)&&at(false,false,3100)==P(true,false));}
void far(){
    auto d=body("a","[]");d.insert(d.size()-1,R"(,"elsewhere":[{"id":"e1","hash":3,"amount":40,"where":"porter","who":"Bea"},{"id":"e2","hash":4,"where":"ground","x":10,"y":5,"z":40,"area":7},
        {"id":"e3","hash":4,"where":"mule","x":0,"y":0,"z":4,"area":7},{"id":"e4","hash":5,"where":"ground","x":1,"y":2,"z":3,"area":8},{"id":"e5","hash":6,"where":"ground","x":1,"y":2,"z":3,"area":7,"order":38,"unit":0},
        {"id":"e6","hash":6,"where":"ground","x":1,"y":2,"z":3,"area":7,"order":39,"unit":2},{"id":"e7","hash":4,"where":"ground","x":0,"y":0,"z":9,"area":7},{"hash":4},{"id":"c1","hash":1,"where":"ground","x":0,"y":0,"z":0}])");
    const auto j=journalOf(d,S);CHECK(j&&j->elsewhere.size()==8);if(!j||j->elsewhere.size()!=8)return;
    const auto t=thingsOf({{T::Is::With,1,0,"c1"}},j->elsewhere,{38},7,{0,0,0});CHECK(t.size()==7);if(t.size()!=7)return;
    CHECK(t[0].id=="c1"&&t[1].id=="e1"&&t[1].is==T::Is::Other&&t[1].who=="Bea"&&t[1].amount==40&&!t[1].at&&t[1].metres<0);
    CHECK(t[2].id=="e5"&&t[2].order==38&&t[3].id=="e7"&&t[3].metres==9&&t[4].id=="e2"&&t[4].at&&*t[4].at==mod::overlay::Vec3({10,40,5}));   // the near ones first; up is the third of the world's
    CHECK(t[5].id=="e4"&&!t[5].at&&t[6].is==T::Is::Mule&&t[6].metres==4);                                                                    // another part of the map: no way to it
    // A case of his order that only his game knows: with its place, and once, though the server tells of it too.
    T own{T::Is::Ground,6,0,"e5"};own.order=38;mod::groupmenu::put(own,{3,2,4},{0,0,0});const auto both=thingsOf({{T::Is::With,1,0,"c1"},own},j->elsewhere,{38},7,{0,0,0});CHECK(both.size()==7&&both[2].id=="e5"&&both[2].metres==5&&both[2].at&&*both[2].at==mod::overlay::Vec3({3,4,2}));
    CHECK(!made(d).elsewhere().empty());}
// The Story page: from the document of the group story state, as it is built for every display.
const char* const Doc=R"j({"format":1,"me":1,"orders":[
 {"mission":38,"number":38,"name":"Nine crates","here":true,"units":{"total":9,"delivered_here":[0,1],"delivered_group":[1,2],"missing":[3,4,5,6,7,8],"pick_up":[2]},
  "participants":[{"party":1,"name":null,"you":true,"status":"ready"},{"party":2,"name":"Bea","you":false,"status":"under_way"},{"party":3,"name":null,"you":false,"status":"ready"}],
  "cases":[{"id":"u38.0","where":"delivered","mine":false},{"id":"u38.3","where":"porter","mine":true},{"id":"u38.4","where":"porter","mine":false,"holder_name":"Bea"},{"id":"u38.5","where":"truck","mine":false,"holder_name":"Bea"},{"id":"u38.6","where":"ground","mine":false},{"id":"u38.7","where":"mule","mine":false},{"id":"u38.8","where":"porter","mine":false,"holder_name":null}]},
 {"mission":40,"number":null,"name":null,"here":false,"units":{"total":null,"delivered_here":[],"delivered_group":[],"missing":[],"pick_up":[]},"participants":[{"party":2,"name":"Bea","you":false,"status":"under_way"}],"cases":[]}],
 "blockers":[{"code":"missing_units","mission":38,"detail":{}},{"code":"waiting_for_players","mission":38,"detail":{"ready":2,"of":3}}],
 "decisions":[{"type":"early_finish","mission":38,"asker":2,"asker_name":"Bea","nonce":77,"missing_units":[3,4],"agreed":0,"of":2,"mine":"can_answer","deadline_s":41}]})j";
void tale(){
    for(const char* bad:{"","[]","{}","{\"format\":2,\"orders\":[]}","{\"format\":1}"})CHECK(!storyOf(bad));
    auto s=storyOf(Doc);CHECK(s&&s->orders.size()==2&&s->asks.size()==1);if(!s||s->orders.size()!=2||s->asks.size()!=1)return;
    CHECK(s->orders[0].delivered==3&&s->orders[0].total==9&&s->orders[0].mine==1&&s->orders[0].lying==1&&s->orders[0].mules==1&&s->orders[0].with.size()==2&&s->orders[0].with[0]==(std::pair<std::string,int>("Bea",2))&&s->orders[0].why=="waiting_for_players");
    s->orders[0].at=mod::overlay::Vec3{5,6,7};s->orders[0].metres=1500;
    auto m=made(body("a",Two));m.names({[](uint32_t h,double){return "Item "+std::to_string(h);},[](int64_t o){return o==38?std::string("[Order No. 38] Nine crates"):std::string();},{}});
    m.open();CHECK(m.picture(Now).page==0&&m.picture(Now).pages.size()==3);m.close();
    // A question that waits for him comes first, before what is new.
    m.story(*s,Now);m.open();auto p=m.picture(Now);CHECK(p.pages.size()==4&&p.page==2&&p.pages[2].count==1&&p.pages[2].news&&p.rows.size()==3);if(p.rows.size()!=3)return;
    CHECK(p.rows[0].head=="Questions"&&p.rows[0].text=="Bea wants to finish an order early"&&p.rows[0].sub=="[Order No. 38] Nine crates|0 of 2 agreed"&&p.rows[0].side=="41 s"&&p.detail.acts.size()==2);
    CHECK(!m.key(K::Enter,Now));p=m.picture(Now);CHECK(p.detail.ask&&p.detail.acts[0].text=="Agree"&&p.detail.points.size()==3);
    auto a=m.key(K::Enter,Now);CHECK(a.is==Is::Answer&&a.key=="yes"&&a.mission==38&&a.party==2&&a.nonce==77&&bodies(a).empty());m.answered(a,200,"",0,Now);CHECK(m.picture(Now).say=="You agreed.");
    a=m.key(K::More,Now);CHECK(a.is==Is::Answer&&a.key=="no");m.answered(a,409,"over",0,Now);CHECK(m.picture(Now).say=="That has changed in the meantime."&&!m.picture(Now).good);
    // It is over while he reads: the question goes, and he agreed to nothing.
    m.key(K::Enter,Now);CHECK(m.picture(Now).detail.ask);auto over=*s;over.asks[0].nonce=78;m.story(over,Now);CHECK(!m.picture(Now).detail.ask&&m.picture(Now).say=="That has changed in the meantime.");
    over.asks[0].mine="asker";m.story(over,Now);a=m.key(K::Enter,Now);CHECK(a.key=="back"&&a.nonce==78);over.asks[0].mine="answered";m.story(over,Now);CHECK(m.picture(Now).detail.acts.empty()&&!m.picture(Now).pages[2].news);
    // The orders: how many cases are in, and who has the rest.
    m.key(K::Down,Now);p=m.picture(Now);CHECK(p.rows[1].head=="Under way"&&p.rows[1].text=="[Order No. 38] Nine crates"&&p.rows[1].sub=="3 of 9 delivered|With Bea, Another player"&&p.rows[1].side=="1.5 km");
    CHECK(p.detail.points==(std::vector<std::string>{"You have 1 of its cases.","Bea has 2 of its cases.","Another player has 1 of its cases.","1 of its cases lies out there.","MULEs have 1 of its cases.","The others have handed in your cases too. Yours still lie at the destination.","It ends once all of you are at the destination: 2 of 3 are there."}));
    a=m.key(K::Enter,Now);CHECK(a.is==Is::Way&&a.ids==std::vector<std::string>{"o38"}&&a.at&&(*a.at)[1]==6);m.way("o38");CHECK(m.key(K::Enter,Now).is==Is::NoWay);
    m.key(K::Down,Now);p=m.picture(Now);CHECK(p.rows[2].head=="What the others are on"&&p.rows[2].text=="An order"&&p.rows[2].sub=="With Bea"&&p.detail.text=="You have not taken this order."&&p.detail.acts.empty());
    m.key(K::Up,Now);m.key(K::More,Now);CHECK(m.picture(Now).page==1);
    auto none=made(body("a","[]","[]",31));none.story({},Now);none.open();none.key(K::Right,Now);CHECK(none.picture(Now).page==2&&none.picture(Now).nothing=="No order is under way.");}
// The next start: what the launcher would ask, answered here, and the way back to his own save.
void next(){
    using world::groupstory::Orders;const auto start=[]{Turn t;t.of="p-1";t.kind="ahead";t.name="Bea";t.title="Order No. 24";t.gear="own";t.epoch=3;t.generation=9;t.gained=Orders{170,180};t.sure=true;t.back=Turn::Back{"feed","anna B","Order No. 20",S-7200,Orders{170}};return t;};
    const Wish yes{"p-1","yes",{},3,9},undo{"p-1","undo","feed",0,0};
    // A wish stands only for the very save it was about.
    {auto t=start();CHECK(standing(t,yes)&&standing(t,undo)&&!standing(t,std::nullopt));t.generation=10;CHECK(!standing(t,yes)&&standing(t,undo));t.kind.clear();CHECK(standing(t,yes));t.back->of="f00d";CHECK(!standing(t,undo));t.back.reset();CHECK(!standing(t,undo));t=start();t.of="p-2";CHECK(!standing(t,yes)&&!standing(t,undo));}
    auto m=made(body("a","[]","[]",31));m.story({},Now);m.next(start(),{},S,Now);CHECK(m.orders().count(180));
    m.open();m.key(K::Right,Now);auto p=m.picture(Now);CHECK(p.page==2&&p.pages[2].news&&p.pages[2].count==1&&p.rows.size()==1&&p.rows[0].text=="Bea is further on in the story"&&p.rows[0].sub=="Not decided yet"&&p.detail.points.size()==2&&p.detail.acts.size()==2);if(p.rows.size()!=1)return;
    CHECK(!m.key(K::Enter,Now));p=m.picture(Now);CHECK(p.detail.ask&&p.detail.points==(std::vector<std::string>{"You go on from the save of Bea.","Finished then: Order No. 170","Finished then: Order No. 180","Likes, porter grade and finished side orders are theirs from then on.","Your own gear and your lockers stay yours.","Your own save is kept. You can go back to it from the page History."}));
    // The group gets further while he reads: it is another question then.
    {auto on=start();on.generation=10;m.next(on,{},S,Now);CHECK(!m.picture(Now).detail.ask&&m.picture(Now).say=="That has changed in the meantime.");m.next(start(),{},S,Now);}
    m.key(K::Enter,Now);auto a=m.key(K::Enter,Now);CHECK(a.is==Is::Wish&&a.wish&&a.wish->say=="yes"&&a.wish->of=="p-1"&&a.wish->epoch==3&&a.wish->generation==9);m.answered(a,200,"",0,Now);CHECK(m.picture(Now).say=="You go along at your next start.");m.answered(a,500,"",0,Now);CHECK(!m.picture(Now).good);
    m.next(start(),yes,S,Now);p=m.picture(Now);CHECK(p.rows[0].sub=="You go along at your next start"&&!p.pages[2].news&&p.detail.acts[0].text=="Stay on my own save"&&p.detail.acts[1].text=="Decide it later");a=m.key(K::More,Now);CHECK(a.is==Is::Wish&&!a.wish);a=m.key(K::Enter,Now);CHECK(a.wish&&a.wish->say=="no");
    // Another way than his: what is to do again; a split is the owner's.
    {auto t=start();t.kind="moved";t.gained={};t.lost=Orders{170,180,185,210,220};t.gear="save";t.sure=false;m.next(t,{},S,Now);m.key(K::Enter,Now);p=m.picture(Now);CHECK(p.detail.points.size()==8&&p.detail.points[1]=="To do again: Order No. 170"&&p.detail.points[4]=="To do again: 2 more");m.key(K::Back,Now);
     t.kind="own";m.next(t,{},S,Now);p=m.picture(Now);CHECK(!p.pages[2].news&&p.rows[0].sub=="You stay on your own save"&&p.detail.acts.size()==1);t.kind="split";m.next(t,{},S,Now);CHECK(m.picture(Now).detail.acts.empty());}
    // History: back to his own.
    m.next(start(),{},S,Now);m.key(K::Right,Now);p=m.picture(Now);CHECK(p.page==3&&p.rows[0].text=="You went on from the save of anna B"&&p.rows[0].side=="2 h ago"&&p.rows[0].head=="Your own save");m.key(K::Enter,Now);p=m.picture(Now);CHECK(p.detail.ask&&p.detail.points.size()==3&&p.detail.points[1]=="To do again: Order No. 170");
    a=m.key(K::Enter,Now);CHECK(a.wish&&a.wish->say=="undo"&&a.wish->back=="feed");m.next(start(),undo,S,Now);p=m.picture(Now);CHECK(p.rows[0].sub=="You go back at your next start"&&p.detail.acts.size()==1);a=m.key(K::Enter,Now);CHECK(a.is==Is::Wish&&!a.wish);
    // The main orders stand first, and one that everybody plays alone says so.
    const auto s=storyOf(R"j({"format":1,"me":1,"orders":[{"mission":5000,"number":null,"name":"Construction: Bridge","here":true,"units":{"total":1}},{"mission":170,"number":24,"name":"x","here":true,"units":{"total":1}}],"blockers":[{"code":"not_shared","mission":170,"detail":{"reason":"single_case"}}]})j");
    CHECK(s&&s->orders.size()==2&&s->orders[0].mission==170);auto o=made(body("a","[]","[]",31));o.story(*s,Now);o.open();o.key(K::Right,Now);CHECK(o.picture(Now).detail.text=="Everybody plays this order on their own.");}
void card(){
    auto m=made(body("a",Two));CHECK(!m.tidings(Now).on);m.calm(Now);const auto t=m.tidings(Now+1);CHECK(t.on&&t.rows.size()==4&&t.key=="F4"&&!m.tidings(Now+CardMs).on);m.calm(Now+2*CardMs);CHECK(!m.tidings(Now+2*CardMs+1).on);   // once
    auto o=made(body("a",Two));o.open();o.close();o.calm(Now);CHECK(!o.tidings(Now+1).on);                                 // he has looked already
    auto off=made(body("a",Two),false);off.calm(Now);CHECK(!off.tidings(Now+1).on);auto old=made(body("a","[]","[]",31));old.calm(Now);CHECK(!old.tidings(Now+1).on);
    // What happens while he plays is no news of his absence (live gs100: the card came for a friend's hand-in).      MUTANT_GROUPMENU_LATE_CARD
    auto here=made(body("a","[]","[]",31));here.calm(Now);auto later=body("b","[]","[]",31);later.replace(later.find("{\"id\":31"),8,"{\"id\":41");here.read(*journalOf(later,S),Now);here.calm(Now+10);CHECK(!here.tidings(Now+11).on);}
}
int main(){
    try{reading();away();fetching();mine();rest();here();why();key();far();tale();next();card();}catch(const std::exception& e){std::fprintf(stderr,TEST_LABEL " oracle: %s\n",e.what());return 1;}
    if(failures)return 1;
    std::puts("group menu tests: ok");return 0;}
