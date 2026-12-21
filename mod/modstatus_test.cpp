// The feature health table and the status screen's pages (modstatus.h) without a game: the states and their order of
// precedence, dependencies, the sliding failure window, the one-time notice, the JSON, and the page building with its row limits.
#include "modstatus.h"
#include <cstdio>
#include <cstring>
#include <thread>
#include <atomic>
#include <set>
#include <vector>
#include "../common/test_support.h"
using namespace mod::modstatus;
static const Entry* find(const std::vector<Entry>& es,const char* key){for(auto& e:es)if(e.key==key)return &e;return nullptr;}
static State stateOf(Health& h,const char* key,uint64_t now){auto es=h.entries(now);auto* e=find(es,key);return e?e->state:State::Off;}
static bool has(const std::string& s,const char* part){return s.find(part)!=std::string::npos;}
constexpr uint64_t Min=60000;

static void registryRules(){
    std::set<std::string> seen;
    for(auto& f:registry()){
        CHECK(seen.insert(f.key).second);                       // unique keys
        CHECK(f.parent[0]==0||seen.count(f.parent));            // a parent is declared before its children
        CHECK(f.title[0]&&f.group[0]);
    }
    CHECK(titleOf("case_markers")=="Story cases on the map");   // the launcher's title wins over the registry's
    CHECK(titleOf("case_ledger")=="Story cases");               // not in the launcher: the registry's
    CHECK(titleOf("nothing_like_this")=="nothing_like_this");
    CHECK(groupOf("case_ledger")=="Story"&&groupOf("nothing_like_this")=="Other");
}
static void states(){
    Health h;
    CHECK(stateOf(h,"case_ledger",0)==State::Off);                                   // not asked: off
    h.ask("case_ledger",true,10);CHECK(stateOf(h,"case_ledger",10)==State::On);
    h.ask("case_ledger",false,20);CHECK(stateOf(h,"case_ledger",20)==State::Off);
    h.ask("case_ledger",true,30);
    h.unavailable("case_ledger","cannot find the game's cargo functions",40);
    {auto es=h.entries(40);auto* e=find(es,"case_ledger");CHECK(e&&e->state==State::Unavailable&&e->reason=="cannot find the game's cargo functions"&&e->since==40);}
    h.unavailable("case_ledger","cannot find the game's cargo functions",90);       // the same again: nothing changes, not the time either
    {auto es=h.entries(90);CHECK(find(es,"case_ledger")->since==40);}
    h.unavailable("case_ledger","another reason",100);{auto es=h.entries(100);CHECK(find(es,"case_ledger")->since==100&&find(es,"case_ledger")->reason=="another reason");}
    h.available("case_ledger",110);CHECK(stateOf(h,"case_ledger",110)==State::On);
    h.ask("case_ledger",false,120);h.unavailable("case_ledger","x",125);CHECK(stateOf(h,"case_ledger",130)==State::Off);   // off beats unavailable: it was not asked for
    h.available("case_ledger",126);h.ask("case_ledger",true,127);
    // waiting, and unavailable beats waiting
    h.waiting("case_ledger","waiting for the server",200);
    {auto es=h.entries(200);CHECK(find(es,"case_ledger")->state==State::Waiting&&find(es,"case_ledger")->reason=="waiting for the server");}
    h.unavailable("case_ledger","refused",210);CHECK(stateOf(h,"case_ledger",210)==State::Unavailable);
    h.available("case_ledger",220);CHECK(stateOf(h,"case_ledger",220)==State::Waiting);
    h.waiting("case_ledger","",230);CHECK(stateOf(h,"case_ledger",230)==State::On);
}
static void refusals(){
    Health h;
    h.refuse("player_map","not drawn",5);                                              // start-up switched the config key off itself, then refused
    {auto es=h.entries(5);auto* e=find(es,"player_map");CHECK(e->state==State::Unavailable&&e->reason=="not drawn"&&e->since==5);}
    h.ask("player_map",false,6);CHECK(stateOf(h,"player_map",6)==State::Unavailable);   // the config says off now: the refusal still shows
    CHECK(h.takeNotices().size()==1);
    h.available("player_map",7);CHECK(stateOf(h,"player_map",7)==State::Off);           // taken back: it is off again
    h.refuse("player_hud","x",8);                                                      // a child of a feature that is not asked
    CHECK(stateOf(h,"player_hud",8)==State::Unavailable);
    // every declared feature has a parent declared before it and a title and group
    for(auto& f:registry()){CHECK(titleOf(f.key)[0]);CHECK(groupOf(f.key)!="Other");}
    CHECK(registry().size()>=50);
}
static void dependencies(){
    Health h;
    h.ask("case_markers",true,1);                                                      // asked, its parent is not
    {auto es=h.entries(1);auto* e=find(es,"case_markers");CHECK(e->state==State::Waiting&&e->reason=="needs Story cases");}
    h.ask("case_ledger",true,2);CHECK(stateOf(h,"case_markers",2)==State::On);
    h.unavailable("case_ledger","refused",3);
    {auto es=h.entries(3);auto* e=find(es,"case_markers");CHECK(e->state==State::Waiting&&e->reason=="needs Story cases, which is not working");}
    h.available("case_ledger",4);h.waiting("case_ledger","no server",5);
    {auto es=h.entries(5);auto* e=find(es,"case_markers");CHECK(e->state==State::Waiting&&e->reason=="needs Story cases, which is waiting");}
    // the child's own refusal beats the parent's waiting
    h.unavailable("case_markers","no pins",6);CHECK(stateOf(h,"case_markers",6)==State::Unavailable);
    h.available("case_markers",7);h.waiting("case_ledger","",8);
    // a parent that fails still runs: its children are on
    for(unsigned i=0;i<FailingAt;++i)h.fail("case_ledger","a case was refused",10+i);
    CHECK(stateOf(h,"case_ledger",20)==State::Failing&&stateOf(h,"case_markers",20)==State::On);
    // a child that is not asked is off, whatever its parent does
    h.ask("case_markers",false,30);CHECK(stateOf(h,"case_markers",30)==State::Off);
    // three levels: world cargo veto needs share_world_cargo needs case_ledger
    Health g;g.ask("world_cargo_veto",true,1);g.ask("share_world_cargo",true,1);
    {auto es=g.entries(1);CHECK(find(es,"world_cargo_veto")->reason=="needs "+titleOf("share_world_cargo")+", which is waiting");}
}
static void failuresWindow(){
    Health h;h.ask("case_ledger",true,0);
    const uint64_t t0=1000;
    h.fail("case_ledger","a friend's case could not be made",t0);h.fail("case_ledger","a friend's case could not be made",t0+1);
    CHECK(stateOf(h,"case_ledger",t0+2)==State::On);                                // two are not enough
    h.fail("case_ledger","a friend's case could not be made",t0+2);
    {auto es=h.entries(t0+2);auto* e=find(es,"case_ledger");CHECK(e->state==State::Failing&&e->failures==3&&e->since==t0+2);
     CHECK(e->reason=="a friend's case could not be made (3 times in the last 10 minutes)");}
    h.fail("case_ledger","a friend's case could not be made",t0+5);
    {auto es=h.entries(t0+5);auto* e=find(es,"case_ledger");CHECK(e->failures==4&&e->since==t0+2);}   // the count grows, the change time does not
    // the window slides: at exactly ten minutes the first has gone, a millisecond earlier it counts
    {auto es=h.entries(t0+WindowMs-1);CHECK(find(es,"case_ledger")->failures==4);}
    {auto es=h.entries(t0+WindowMs);CHECK(find(es,"case_ledger")->failures==3);}   // the t0 failure left (t0+1, +2, +5 remain)
    {auto es=h.entries(t0+WindowMs+2);CHECK(find(es,"case_ledger")->failures==1);CHECK(find(es,"case_ledger")->state==State::On);}
    // a failure is not a refusal: the feature is still running
    CHECK(h.json(t0+WindowMs+3).find("\"state\":\"failing\"")==std::string::npos);
    // one failure alone is not a failing feature
    Health g;g.ask("mule_cargo",true,0);g.ask("case_ledger",true,0);g.fail("mule_cargo","a replacement was refused",5);
    CHECK(stateOf(g,"mule_cargo",6)==State::On);
    // each feature has its own count
    g.fail("case_ledger","x",7);g.fail("case_ledger","x",8);{auto es=g.entries(9);CHECK(find(es,"mule_cargo")->failures==1&&find(es,"case_ledger")->failures==2);}
}
static void notices(){
    {   // pure rule
        std::set<std::string> told;
        CHECK(notice(told,"k","Story cases",State::On,State::Unavailable,"why","F5")=="OpenStrand: Story cases not working fully - F5 for details");
        CHECK(notice(told,"k","Story cases",State::On,State::Unavailable,"why","F5").empty());          // once per feature and reason
        CHECK(!notice(told,"k","Story cases",State::Waiting,State::Unavailable,"other","F5").empty());   // another reason
        CHECK(!notice(told,"j","Story cases",State::On,State::Unavailable,"why","F5").empty());          // another feature
        CHECK(!notice(told,"k","T",State::On,State::Failing,"failing:x","F8").empty());
        CHECK(notice(told,"m","T",State::On,State::Waiting,"w","F5").empty());                            // waiting is not a problem
        CHECK(notice(told,"m","T",State::Waiting,State::On,"","F5").empty());
        CHECK(notice(told,"m","T",State::Failing,State::Unavailable,"z","F5").empty());                   // already a problem
        CHECK(notice(told,"m","T",State::Unavailable,State::Unavailable,"z","F5").empty());
        CHECK(notice(told,"m","T",State::Unavailable,State::On,"","F5").empty());
        CHECK(notice(told,"m","T",State::Off,State::Off,"","F5").empty());
        CHECK(has(notice(told,"n","T",State::On,State::Failing,"f","F9"),"F9 for details"));
    }
    Health h;h.ask("case_ledger",true,1);CHECK(h.takeNotices().empty());
    h.unavailable("case_ledger","refused",2);
    auto n=h.takeNotices();CHECK(n.size()==1&&n[0]=="OpenStrand: Story cases not working fully - F5 for details");
    CHECK(h.takeNotices().empty());                                                    // each notice is taken once
    h.available("case_ledger",3);h.unavailable("case_ledger","refused",4);CHECK(h.takeNotices().empty());   // the same reason again: not twice per session
    h.available("case_ledger",5);h.unavailable("case_ledger","something else",6);CHECK(h.takeNotices().size()==1);
    // failing: once per kind of failure, not per count
    Health f;f.setKeyName("F7");f.ask("mule_cargo",true,0);f.ask("case_ledger",true,0);
    for(unsigned i=0;i<FailingAt;++i)f.fail("mule_cargo","a MULE's cargo was refused",100+i);
    {auto m=f.takeNotices();CHECK(m.size()==1&&m[0]=="OpenStrand: MULE loot not working fully - F7 for details");}
    f.tick(100+WindowMs+10);CHECK(stateOf(f,"mule_cargo",100+WindowMs+10)==State::On);
    for(unsigned i=0;i<FailingAt;++i)f.fail("mule_cargo","a MULE's cargo was refused",2*WindowMs+i);
    CHECK(f.takeNotices().empty());
    // a child waiting for a parent is not a notice; a parent refusing is one, for the parent only
    Health g;g.ask("case_markers",true,0);g.ask("case_ledger",true,0);g.unavailable("case_ledger","refused",5);
    {auto m=g.takeNotices();CHECK(m.size()==1&&has(m[0],"Story cases not"));}
    // asked and refused at once (start-up): the notice is due
    Health s;s.unavailable("story_panel","hook",1);s.ask("story_panel",true,1);CHECK(s.takeNotices().size()==1);
}
static void jsonShape(){
    Health h;h.ask("case_ledger",true,5);h.unavailable("case_ledger","cannot \"find\" it",7);h.nowText("story_panel","3 \\ rows");h.ask("story_panel",true,8);
    const std::string j=h.json(9);
    CHECK(j.rfind("{\"problems\":1,\"features\":{",0)==0&&j.back()=='}');
    CHECK(has(j,"\"case_ledger\":{\"state\":\"unavailable\",\"reason\":\"cannot \\\"find\\\" it\",\"since\":7,\"failures\":0,\"now\":\"\"}"));
    CHECK(has(j,"\"story_panel\":{\"state\":\"on\",\"reason\":\"\",\"since\":8,\"failures\":0,\"now\":\"3 \\\\ rows\"}"));
    CHECK(has(j,"\"case_markers\":{\"state\":\"off\""));
    for(auto& f:registry())CHECK(has(j,(std::string("\"")+f.key+"\":{").c_str()));       // every declared feature is listed
}
static size_t rowCount(const Page& p){return p.rows.size();}
static void pageBuilding(){
    Summary sm;sm.version="OpenStrand 0.4.0 (build ab12)";sm.server.configured=sm.server.online=true;sm.server.kind="Tailscale address";sm.server.pingMs=31;sm.server.players=3;sm.server.near=1;sm.mode="shared story";
    {   // nothing asked for
        Health h;auto ps=pages(h.entries(1),sm);
        CHECK(ps.size()==3&&ps[0].title=="OpenStrand"&&ps[1].title=="Problems"&&ps[2].title=="On in this game");
        CHECK(ps[0].rows[0].text==sm.version&&ps[0].rows[1].text=="Server: Tailscale address, ping 31 ms"&&ps[0].rows[2].text=="Players: 3 online, 1 near"&&ps[0].rows[3].text=="Mode: shared story");
        CHECK(ps[0].rows.back().text=="No problems."&&ps[0].rows.back().tone==Tone::White);
        CHECK(ps[1].rows.size()==1&&ps[1].rows[0].text=="No problems.");
        CHECK(ps[2].rows.size()==1&&ps[2].rows[0].text=="Nothing is on.");
        Summary none;auto q=pages(h.entries(1),none);CHECK(q[0].rows[1].text=="Server: none"&&q[0].rows[2].text=="Mode: not in group play");
        Summary away=sm;away.server.online=false;auto w=pages(h.entries(1),away);CHECK(w[0].rows[1].text=="Server: Tailscale address, not connected"&&w[0].rows[1].tone==Tone::Yellow&&w[0].rows[2].text=="Mode: shared story");
        Summary np=sm;np.server.pingMs=-1;np.server.players=-1;auto n=pages(h.entries(1),np);CHECK(n[0].rows[1].text=="Server: Tailscale address"&&n[0].rows[2].text=="Mode: shared story");
        Summary nn=sm;nn.server.near=-1;CHECK(pages(h.entries(1),nn)[0].rows[2].text=="Players: 3 online");
        CHECK(addressKind("http://100.70.1.2:49100/w1/auth/ds")=="Tailscale address"&&addressKind("http://192.168.1.5:80")=="local network"&&addressKind("http://127.0.0.1/x")=="local network"
              &&addressKind("http://172.20.0.1")=="local network"&&addressKind("http://172.32.0.1")=="internet address"&&addressKind("http://8.8.8.8:1/")=="internet address"
              &&addressKind("https://play.example.org/w")=="internet address"&&addressKind("")==""&&addressKind("http://100.128.0.1")=="internet address"&&addressKind("http://1.2.3/")=="internet address");
    }
    {   // problems, waiting and on
        Health h;h.ask("case_ledger",true,1);h.ask("order_cargo",true,1);h.ask("story_panel",true,1);h.ask("case_markers",true,1);h.ask("mule_cargo",true,1);
        h.unavailable("order_cargo","cannot make a friend's dropped case here",2);h.waiting("mule_cargo","waiting for the server",2);
        h.nowText("case_ledger","4 cases shared");
        auto ps=pages(h.entries(3),sm);
        CHECK(ps.size()==3);
        CHECK(ps[0].rows.back().text=="1 problem: see the next page"&&ps[0].rows.back().tone==Tone::Yellow);
        const auto& pr=ps[1];
        CHECK(pr.rows.size()==4);
        CHECK(pr.rows[0].text=="Not working"&&pr.rows[0].tone==Tone::Heading);
        CHECK(pr.rows[1].text=="A friend's dropped case: cannot make a friend's dropped case here"&&pr.rows[1].tone==Tone::Yellow);
        CHECK(pr.rows[2].text=="Waiting"&&pr.rows[2].tone==Tone::Heading);
        CHECK(pr.rows[3].text=="MULE loot: waiting for the server"&&pr.rows[3].tone==Tone::White);
        const auto& on=ps[2];
        CHECK(on.rows[0].text=="Story"&&on.rows[0].tone==Tone::Heading);
        CHECK(on.rows[1].text=="Story cases: 4 cases shared");
        bool markers=false,panel=false,order=false;for(auto& r:on.rows){markers|=r.text=="Story cases on the map";panel|=r.text=="Story orders on screen";order|=r.text.rfind("A friend's dropped case",0)==0;}
        CHECK(markers&&panel&&!order);                                                   // an unavailable feature is not "on"
        Health two;two.ask("case_ledger",true,1);two.unavailable("case_ledger","a",2);two.ask("story_panel",true,1);two.unavailable("story_panel","b",2);
        CHECK(pages(two.entries(3),sm)[0].rows.back().text=="2 problems: see the next page");
    }
    {   // row limits: many rows split into pages of at most MaxRowsPerPage; headings stay with a row and repeat
        std::vector<Entry> es;
        for(unsigned i=0;i<30;++i){Entry e;e.key="k"+std::to_string(i);e.title="Feature "+std::to_string(i);e.group=i<20?"Story":"Cargo";e.state=State::On;e.now="n";es.push_back(e);}
        auto ps=pages(es,sm);
        CHECK(ps.size()==2+3);                                                            // summary, problems, three On pages (30 rows + 3 headings)
        size_t total=0;
        for(size_t i=2;i<ps.size();++i){
            const auto& p=ps[i];CHECK(rowCount(p)<=MaxRowsPerPage);CHECK(p.title=="On in this game ("+std::to_string(i-1)+"/3)");
            CHECK(!p.rows.empty()&&p.rows[0].tone==Tone::Heading);                         // every page opens with its group
            CHECK(p.rows.back().tone!=Tone::Heading);                                      // never ends on a heading
            for(auto& r:p.rows)if(r.tone!=Tone::Heading)++total;}
        CHECK(total==30);
        CHECK(ps[2].rows.size()==MaxRowsPerPage&&ps[2].rows[0].text=="Story");
        CHECK(ps[3].rows[0].text=="Story (continued)");
        bool cargo=false;for(auto& p:ps)for(auto& r:p.rows)cargo|=r.text=="Cargo";CHECK(cargo);
        // a heading with room for only itself moves to the next page: 11 Story rows + heading = 12 full; then Cargo
        std::vector<Entry> fx;
        for(unsigned i=0;i<11;++i){Entry e;e.key="s"+std::to_string(i);e.title="S"+std::to_string(i);e.group="Story";e.state=State::On;fx.push_back(e);}
        for(unsigned i=0;i<3;++i){Entry e;e.key="c"+std::to_string(i);e.title="C"+std::to_string(i);e.group="Cargo";e.state=State::On;fx.push_back(e);}
        auto qs=pages(fx,sm);CHECK(qs.size()==4&&qs[2].rows.size()==12&&qs[3].rows[0].text=="Cargo"&&qs[3].rows.size()==4);
        std::vector<Entry> orphan(fx.begin(),fx.begin()+10);for(unsigned i=0;i<3;++i){Entry e;e.key="c"+std::to_string(i);e.title="C"+std::to_string(i);e.group="Cargo";e.state=State::On;orphan.push_back(e);}
        auto os=pages(orphan,sm);                                                         // 10 + heading = 11 rows, then Cargo heading would be the 12th: it moves
        CHECK(os.size()==4&&os[2].rows.size()==11&&os[3].rows[0].text=="Cargo");
        // problems paginate too
        std::vector<Entry> bad;for(unsigned i=0;i<14;++i){Entry e;e.key="b"+std::to_string(i);e.title="B"+std::to_string(i);e.group="Story";e.state=State::Unavailable;e.reason="r";bad.push_back(e);}
        auto bs=pages(bad,sm);CHECK(bs.size()==2+1+1&&bs[1].title=="Problems (1/2)"&&bs[2].title=="Problems (2/2)"&&bs[1].rows.size()<=MaxRowsPerPage&&bs[2].rows[0].text=="Not working (continued)");
        CHECK(bs[0].rows.back().text=="14 problems: see the next page");
    }
}
static void screen(){
    const Input idle{false,false,true},press{true,false,true},esc{false,true,true},blocked{true,false,false};
    CHECK(!step({},idle,3).open);
    {Screen s=step({},press,3);CHECK(s.open&&s.page==0);                                // the first press opens page 1
     s=step(s,idle,3);CHECK(s.open&&s.page==0);                                          // nothing pressed: stays
     s=step(s,press,3);CHECK(s.open&&s.page==1);s=step(s,press,3);CHECK(s.open&&s.page==2);
     s=step(s,press,3);CHECK(!s.open&&s.page==0);                                        // after the last page it closes
     s=step(s,press,3);CHECK(s.open&&s.page==0);}                                        // and opens again at the first
    {Screen s=step(step({},press,3),press,3);CHECK(!step(s,esc,3).open);}               // Escape closes from any page
    CHECK(!step({},esc,3).open);                                                         // Escape alone opens nothing
    {Screen s=step({},press,3);CHECK(!step(s,Input{false,false,false},3).open);CHECK(!step(s,blocked,3).open);}   // a cutscene, a load, the pause menu: closed
    CHECK(!step({},blocked,3).open);                                                     // a press while hidden does not open it
    {Screen s{true,2};s=step(s,idle,2);CHECK(s.open&&s.page==1);}                        // fewer pages than before: the last one
    {Screen s{true,0};s=step(s,press,1);CHECK(!s.open);}                                 // one page: a press closes it
    CHECK(step({},press,0).open);                                                        // no pages counted: still one
    CHECK(allowedNow(true,false,false,false,false));
    CHECK(!allowedNow(false,false,false,false,false)&&!allowedNow(true,true,false,false,false)&&!allowedNow(true,false,true,false,false)
          &&!allowedNow(true,false,false,true,false)&&!allowedNow(true,false,false,false,true));
    CHECK(keyLabel(0x74)=="F5"&&keyLabel(0x70)=="F1"&&keyLabel(0x87)=="F24"&&keyLabel(0x4b)=="K"&&keyLabel(0xdb)=="key 219"&&keyLabel(0).empty());
    std::set<std::string> told;
    CHECK(notice(told,"k","Story cases",State::On,State::Unavailable,"w","")=="OpenStrand: Story cases not working fully - see the log");
}
static void rendering(){
    Page p;p.title="Problems";p.rows={{"Not working",Tone::Heading},{"Story cases: cannot <find> it",Tone::Yellow},{"Waiting",Tone::Heading},{"MULE loot: waiting",Tone::White}};
    auto rows=render(p,1,3,"F5");
    CHECK(rows.size()==p.rows.size()+2);
    CHECK(rows[0]==u"OPENSTRAND STATUS 2/3: Problems");
    CHECK(rows[1]==u"NOT WORKING");
    CHECK(rows[2]==u"<color name=yellow>Story cases: cannot &lt;find> it</color>");   // yellow markup, player text escaped
    CHECK(rows[4]==u"MULE loot: waiting");
    CHECK(rows.back()==u"Press F5 for the next page, Esc to close");
    CHECK(render(p,2,3,"F5").back()==u"Press F5 or Esc to close");
    CHECK(render(p,0,1,"").back()==u"Esc closes");
    Page full;for(size_t i=0;i<MaxRowsPerPage;++i)full.rows.push_back({"row",Tone::White});
    CHECK(render(full,0,1,"F5").size()==MaxRowsPerPage+2);
    {   // a long row goes on to a second line, both yellow; a row that fits stays one line; a page full of long rows still fits the panel
        Page l;const std::string longText="Story cases: cannot make a friend's dropped case here (the game's cargo function differs); cases still reach you when you take them";
        l.rows={{longText,Tone::Yellow},{"Short",Tone::White}};
        auto r=render(l,0,1,"F5");
        CHECK(r.size()==5&&r[1].rfind(u"<color name=yellow>Story cases: cannot make",0)==0&&r[2].rfind(u"<color name=yellow>  ",0)==0&&r[3]==u"Short");
        std::u16string joined=r[1]+r[2];CHECK(joined.find(u"take them")!=std::u16string::npos);   // nothing lost
        Page many;for(size_t i=0;i<MaxRowsPerPage;++i)many.rows.push_back({longText,Tone::Yellow});
        CHECK(render(many,0,1,"F5").size()<=MaxPanelRows);
    }
}
// The table is used from several threads at once (the game thread, the network thread, the status document's reader), with keys
// that are declared and keys that are not (a feature that stopped reports under its own name, which grows the table). Each
// thread must see a whole table: the entries it reads are the declared ones, then the extras, each key once.
static void threads(){
    std::atomic<bool> broken{false};
    for(unsigned round=0;round<60&&!broken;++round){
        Health h;std::atomic<unsigned> done{0};
        auto work=[&](unsigned id){
            for(unsigned i=0;i<60;++i){
                const std::string own="extra_"+std::to_string(id)+"_"+std::to_string(i);
                const uint64_t now=1000+i;
                h.nowText("catch_feed","n "+std::to_string(i));
                h.fail(own,"x",now);h.nowText(own,"y");h.refuse("own_look","r",now);h.available("own_look",now);
                h.ask("case_ledger",(i&1)!=0,now);
                if(i%10==0){
                    const auto es=h.entries(now);std::set<std::string> seen;
                    for(auto& e:es)if(!seen.insert(e.key).second)broken=true;
                    if(es.size()<registry().size())broken=true;
                    if(h.json(now).find("\"features\"")==std::string::npos)broken=true;
                    (void)h.takeNotices();}
            }
            ++done;};
        std::vector<std::thread> pool;for(unsigned t=0;t<6;++t)pool.emplace_back(work,t);
        for(auto& t:pool)t.join();
        if(done!=6||h.entries(1).size()!=registry().size()+6*60)broken=true;
    }
    CHECK(!broken);
}
int main(){
    registryRules();states();refusals();dependencies();failuresWindow();notices();jsonShape();pageBuilding();screen();rendering();threads();
    if(failures){std::fprintf(stderr,"%u modstatus failures\n",failures);return 1;}
    std::puts("modstatus passed");return 0;}
