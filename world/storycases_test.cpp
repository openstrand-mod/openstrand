// Real event server + two/three story order trackers over a deterministic lossy, reordering link. No game or sockets.
#include "world.h"
#include "storycases.h"
#include "../mod/storycases.h"
#include "../mod/earlyfinish.h"
#include "../mod/storydialog.h"
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <memory>
#include <random>
#include "../common/test_support.h"
using namespace world;
using mod::groupevents::Event;
using mod::storycases::Share;
using mod::storycases::View;
static unsigned counter=0;
constexpr int64_t Now=1800000000;
constexpr uint64_t M=10;
struct Server {
    World w;std::vector<std::string> tokens;
    explicit Server(unsigned n=3):w([]{return "tok"+std::to_string(++counter);}){
        auto p=presetPolicy("friends");p.identity="none";w.setPolicy(p);
        for(unsigned i=0;i<n;++i){auto id="porter"+std::to_string(i);CHECK(w.signIn(id,id,"g").status==200);
            tokens.push_back(w.apiNoticeToken(id,Now).get("token").string());CHECK(!tokens.back().empty());}
    }
    Reply say(unsigned i,const Event& e,int64_t now=Now){return w.eventSay(tokens.at(i),mod::groupevents::body(e),now);}
    mod::groupevents::Answer read(unsigned i,int64_t now=Now){const auto r=w.eventRead(tokens.at(i),"",now);CHECK(r.status==200);return mod::groupevents::parse(r.body);}
};
static Event readiness(int value=1,uint64_t serial=1){Event e{"caseready",int64_t(M),value};e.serial=serial;return e;}
static void protocol(){
    Server s;
    // The cargo of story orders goes through the case ledger: no case hold kind, no story-party unit and no party above 2^52.
    for(int what:{1,2,3})CHECK(s.say(0,Event{"order",M,what,storycases::PartyBase+int64_t(M),{1,2,3},{}}).status==400);
    CHECK(s.say(0,Event{"unit",int64_t(mod::orders::UnitSync::key(M,3)),1,storycases::PartyBase+int64_t(M),{},{1,90,80}}).status==400);
    CHECK(s.w.eventSay(s.tokens[0],"{\"kind\":\"casehold\",\"key\":10,\"value\":1,\"party\":4503599627370506,\"serial\":1,\"place\":[100,200,300],\"data\":[123,456,1,1,90,80]}",Now).status==400);
    CHECK(s.w.eventSay(s.tokens[0],"{\"kind\":\"casehold\",\"key\":10,\"value\":1,\"party\":5,\"serial\":1,\"place\":[100,200,300],\"data\":[123,456,1,1,90,80]}",Now).status==400);
    CHECK(s.say(0,Event{"order",77,1,123,{1,2,3},{}}).status==200);   // standard clients retain their existing protocol
    CHECK(s.say(1,Event{"unit",int64_t(mod::orders::UnitSync::key(77,0)),1,123,{}, {1,2,3}}).status==200);
    auto standard=s.read(0);CHECK(std::any_of(standard.events.begin(),standard.events.end(),[](auto& e){return e.kind=="unit"&&e.party==123;}));
    CHECK(std::none_of(standard.events.begin(),standard.events.end(),[](auto& e){return e.kind=="casehold"||e.party>storycases::PartyBase;}));
    auto p=s.w.policy();p.cargo="off";s.w.setPolicy(p);CHECK(s.say(0,readiness()).status==403);CHECK(!s.read(2).orders);
}
static View initial(){
    View v;v.porter=mod::storycases::Place{1,2,3};v.goals[M]=*v.porter;v.orders={{M,mod::orders::Progress,2,0}};
    for(uint8_t i=0;i<4;++i){mod::orders::Unit u;u.mission=M;u.unit=i;u.state=mod::orders::NotDelivered;v.units.push_back(u);}
    return v;
}
struct Game {Share core;View v=initial();bool online=true;};
struct Up {unsigned from;Event e;};
struct Down {unsigned to;mod::groupevents::Answer a;};
struct Scenario {
    Server server;std::vector<Game> games;std::vector<Up> up;std::vector<Down> down;std::mt19937 rng{47};uint64_t now=1000;bool reading=true;std::vector<std::vector<std::string>> logs,info;
    explicit Scenario(unsigned n):server(n),games(n),logs(n),info(n){}
    void tick(bool chaos=false){
        for(unsigned i=0;i<games.size();++i){auto& g=games[i];if(!g.online)continue;auto st=g.core.step(g.v,now);
            logs[i].insert(logs[i].end(),st.log.begin(),st.log.end());info[i].insert(info[i].end(),st.info.begin(),st.info.end());
            for(auto& e:st.say)up.push_back({i,e});
        }
        if(chaos)std::shuffle(up.begin(),up.end(),rng);
        std::vector<Up> delayed;
        for(auto& p:up){if(chaos&&rng()%5==0)continue;if(chaos&&rng()%3==0){delayed.push_back(p);continue;}
            auto r=server.say(p.from,p.e,Now+int64_t(now/1000));CHECK(r.status==200||r.status==409);
            if(chaos&&rng()%3==0){r=server.say(p.from,p.e,Now+int64_t(now/1000));CHECK(r.status==200||r.status==409);}}
        up.swap(delayed);
        for(unsigned i=0;i<games.size();++i)if(reading&&games[i].online)down.push_back({i,server.read(i,Now+int64_t(now/1000))});
        if(chaos)std::shuffle(down.begin(),down.end(),rng);
        std::vector<Down> later;
        for(auto& p:down){if(chaos&&rng()%5==0)continue;if(chaos&&rng()%3==0){later.push_back(p);continue;}
            games[p.to].core.hear(p.a,now);if(chaos&&rng()%3==0)games[p.to].core.hear(p.a,now);}
        down.swap(later);
        now+=1000;
    }
    unsigned told(unsigned i,const std::string& text){return unsigned(std::count(info[i].begin(),info[i].end(),text));}
};
static void policyAnswer(){
    Server s;auto p=s.w.policy();mod::storycases::Policy rules;
    for(auto cases:{"players","off","on"}){
        setPolicy(p,std::string("story_cases=")+cases);s.w.setPolicy(p);
        auto body=s.w.apiPolicy(Now);unsigned n=0;
        for(auto& setting:body.get("settings").items()){const auto key=setting.get("key").string();
            CHECK(key!="story_take_cases"&&key!="story_last_case"&&key!="story_delivered_cargo");   // retired in 0.3.5
            if(key=="story_cases"){++n;CHECK(setting.get("text").string().find("Story cargo")!=std::string::npos);CHECK(setting.get("preset").string()=="players");}}
        CHECK(n==1);rules.read(body.dump(),1000);
        for(bool own:{false,true})CHECK(rules.settings(own,true,1000).sharing==(std::string(cases)=="players"?own:std::string(cases)=="on"));
    }
    // The retired rules are no settings any more; an older world file that carries them still loads.
    for(auto retired:{"story_take_cases=share","story_last_case=always","story_delivered_cargo=keep"}){bool rejected=false;try{setPolicy(p,retired);}catch(const std::exception&){rejected=true;}CHECK(rejected);}
    auto doc=s.w.snapshot();auto policy=doc.get("policy");policy.set("story_take_cases","share");policy.set("story_last_case","always");policy.set("story_delivered_cargo","keep");doc.set("policy",policy);
    World back([]{return std::string("t");});back.restore(doc);CHECK(back.policy().storyCases=="on");
}
static void finishProtocol(){
    Server s;CHECK(s.say(0,readiness()).status==200);CHECK(s.say(1,readiness(2)).status==200);
    auto a=s.read(0);unsigned n=0,own=0;std::set<int64_t> players;
    for(auto& e:a.events)if(e.kind=="caseready"){++n;own+=e.own;players.insert(e.party);CHECK(e.stamp&&e.age==0);}
    CHECK(n==2&&own==1&&players.size()==2);
    auto e=readiness(0,3);CHECK(s.say(0,e).status==200);CHECK(s.say(0,readiness(2,2)).status==409);CHECK(s.say(0,e).status==409);
    for(int field=0;field<6;++field){auto bad=readiness(2,10);bad.party=1;
        if(field==0)bad.key=0;
        if(field==1)bad.key=int64_t(1)<<48;
        if(field==2)bad.value=3;
        if(field==3)bad.serial=0;
        if(field==4)bad.place={1,2,3};
        if(field==5)bad.data={1};
        CHECK(s.say(0,bad).status==400);}
    auto p=s.w.policy();p.cargo="off";s.w.setPolicy(p);CHECK(s.say(0,readiness()).status==403);
    CHECK(s.read(0).events.empty());
    for(auto value:{"players","each","together","host"}){p.cargo="on";setPolicy(p,std::string("story_finish=")+value);s.w.setPolicy(p);
        mod::storycases::Policy rules;rules.read(s.w.apiPolicy(Now).dump(),1000);
        CHECK(rules.settings(true,true,1000,"each").finish==(std::string(value)=="players"?"each":value));}
    for(auto value:{"players","each","one"}){setPolicy(p,std::string("story_lead=")+value);s.w.setPolicy(p);
        auto body=s.w.apiPolicy(Now);unsigned n=0;
        for(auto& setting:body.get("settings").items())if(setting.get("key").string()=="story_lead"){++n;CHECK(setting.get("value").string()==value);
            const auto text=setting.get("text").string();CHECK(text.rfind("Story orders:",0)==0&&text.size()>40);}
        CHECK(n==1);}
    bool rejected=false;try{setPolicy(p,"story_finish=unknown");}catch(const std::exception&){rejected=true;}CHECK(rejected);
}
static void finishTogether(unsigned players){
    const std::string waiting=std::to_string(players-1)+" of "+std::to_string(players)+" players are at the destination. Waiting for the others.",here="Everyone is here: hand in now.";
    // The last player is away from the destination: the others wait for him (told once); when he arrives all are told to hand in.
    for(unsigned mode=0;mode<5;++mode){Scenario s(players);
        for(auto& g:s.games)g.v.finish="together";
        auto& last=s.games.back();last.v.porter=mod::storycases::Place{1000,2000,3000};
        for(int t=0;t<25;++t)s.tick();
        CHECK(s.told(0,waiting)==1&&s.told(0,here)==0);
        if(mode==0||mode==1){last.v.porter=last.v.goals[M];for(int t=0;t<12;++t)s.tick();
            for(unsigned i=0;i<players;++i)CHECK(s.told(i,here)==1);
            if(mode==1){last.v.porter=mod::storycases::Place{1000,2000,3000};last.online=false;for(int t=0;t<150;++t)s.tick();CHECK(s.told(0,here)==1&&s.told(0,waiting)==1);}   // the meeting stands
        }
        if(mode==2){last.online=false;for(int t=0;t<150;++t)s.tick();CHECK(s.told(0,here)==(players==3?1u:0u));}   // his announcement lapses: two others at the destination are all there is, one alone has nobody to wait for
        if(mode==3){last.v.orders[0].state=mod::orders::Available;for(int t=0;t<150;++t)s.tick();CHECK(s.told(0,here)==(players==3?1u:0u));}   // never / no longer under way
        if(mode==4){last.v.sharing=false;for(int t=0;t<150;++t)s.tick();CHECK(s.told(0,here)==(players==3?1u:0u));}   // sharing rule changes, ready withdrawn
    }
    {Scenario s(players);auto policy=s.server.w.policy();policy.storyFinish="together";s.server.w.setPolicy(policy);
     mod::storycases::Policy rules;
     auto refresh=[&]{rules.read(s.server.w.apiPolicy(Now).dump(),s.now);for(auto& g:s.games){auto set=rules.settings(true,true,s.now);
         g.v.sharing=set.sharing;g.v.finish=set.finish;}};
     refresh();s.games.back().v.porter=mod::storycases::Place{1000,2000,3000};
     for(int t=0;t<25;++t)s.tick();
     CHECK(s.told(0,waiting)==1);
     policy.storyFinish="each";s.server.w.setPolicy(policy);refresh();for(int t=0;t<8;++t)s.tick();CHECK(s.games[0].v.finish=="each");
     policy.storyFinish="together";policy.storyCases="off";s.server.w.setPolicy(policy);refresh();s.tick();
     CHECK(!s.games[0].v.sharing);policy.storyCases="on";s.server.w.setPolicy(policy);refresh();for(int t=0;t<8;++t)s.tick();
     CHECK(s.games[0].v.sharing&&s.games[0].v.finish=="together");
     policy.cargo="off";s.server.w.setPolicy(policy);
     CHECK(s.server.say(0,readiness(2,100000000)).status==403);
     auto a=s.server.read(0,Now+int64_t(s.now/1000));CHECK(!a.orders);
     for(auto& g:s.games){g.core.hear(a,s.now);g.v.sharing=false;}
     policy.cargo="on";s.server.w.setPolicy(policy);refresh();for(int t=0;t<8;++t)s.tick();
     CHECK(s.games[0].v.sharing&&s.games[0].v.finish=="together");
    }
    // Loss, duplication and reordered sends/pages converge, including across the real server's restart epoch.
    {Scenario s(players);for(auto& g:s.games)g.v.finish="together";
     s.games.back().v.porter=mod::storycases::Place{1000,2000,3000};
     for(int t=0;t<30;++t)s.tick(true);
     auto old=s.server.read(0,Now+int64_t(s.now/1000));s.server.w.restore(s.server.w.snapshot());
     for(int t=0;t<20;++t)s.tick(true);
     for(auto& g:s.games)g.v.porter=g.v.goals[M];
     for(int t=0;t<60;++t)s.tick(true);
     for(int t=0;t<15;++t)s.tick();
     for(unsigned i=0;i<players;++i){CHECK(s.told(i,here)>=1);s.games[i].core.hear(old,s.now);}
    }
    // A late join starts counting only after it takes the order; a walk-away withdraws ready immediately.
    {Scenario s(players);for(auto& g:s.games)g.v.finish="together";auto& last=s.games.back();last.v.orders[0].state=mod::orders::Available;
     last.v.porter=mod::storycases::Place{1000,2000,3000};for(int t=0;t<5;++t)s.tick();
     CHECK(s.told(0,waiting)==0&&s.told(0,here)==(players==3?1u:0u));   // the others count only each other
     last.v.orders[0].state=mod::orders::Progress;for(int t=0;t<5;++t)s.tick();last.v.porter=last.v.goals[M];s.tick();
     last.v.porter=mod::storycases::Place{1000,2000,3000};s.tick();last.v.porter=last.v.goals[M];for(int t=0;t<10;++t)s.tick();
     for(unsigned i=0;i<players;++i)CHECK(s.told(i,here)==1);}
}
// Finishing early: the two kinds on the real server, then two and three players over the lossy, reordering link.
static Event asking(int64_t nonce,uint64_t serial,std::vector<double> units={3,4,5}){Event e{"finishask",int64_t(M),nonce,0,{},std::move(units)};e.serial=serial;return e;}
static Event answering(int64_t nonce,uint64_t serial,std::vector<double> to){Event e{"finishvote",int64_t(M),nonce,0,{},std::move(to)};e.serial=serial;return e;}
static void earlyProtocol(){
    Server s;CHECK(s.say(0,asking(1800000000123,1)).status==200);
    int64_t asker=0;for(auto& e:s.read(1).events)if(e.kind=="finishask"){asker=e.party;CHECK(!e.own&&e.stamp&&e.value==1800000000123LL&&e.data==(std::vector<double>{3,4,5})&&!e.name.empty());}
    CHECK(asker>0);CHECK(s.say(1,answering(1800000000123,1,{double(asker)})).status==200);CHECK(s.say(2,answering(1800000000123,1,{double(asker)})).status==200);
    std::set<int64_t> voters;unsigned own=0;for(auto& e:s.read(1).events)if(e.kind=="finishvote"){voters.insert(e.party);own+=e.own;CHECK(e.data.size()==1&&int64_t(e.data[0])==asker);}
    CHECK(voters.size()==2&&own==1&&!voters.count(asker));
    // The largest player number survives the trip.
    CHECK(s.say(1,answering(5,2,{4503599627370496.0})).status==200);for(auto& e:s.read(0).events)if(e.kind=="finishvote"&&e.value==5)CHECK(e.data[0]==4503599627370496.0);
    // A decline is a finishvote with a second number 1; the server keeps it as sent and the asker reads it.
    CHECK(s.say(1,answering(8,3,{double(asker),1})).status==200);
    {bool seen=false;for(auto& e:s.read(0).events)if(e.kind=="finishvote"&&e.value==8){seen=true;CHECK(e.data==(std::vector<double>{double(asker),1}));}CHECK(seen);}
    CHECK(s.say(1,answering(8,4,{double(asker),0})).status==400&&s.say(1,answering(8,4,{double(asker),2})).status==400&&s.say(1,answering(8,4,{double(asker),1,1})).status==400);   // MUTANT_STORYCASES_DECLINE
    auto off=asking(0,3,{});CHECK(s.say(0,off).status==200&&s.say(0,asking(7,2)).status==409&&s.say(0,off).status==409);
    for(auto& e:s.read(1).events)if(e.kind=="finishask")CHECK(e.value==0&&e.data.empty());
    // A player cannot speak for another: the server sets who it is.
    {auto r=s.w.eventSay(s.tokens[1],"{\"kind\":\"finishask\",\"key\":10,\"value\":4,\"party\":"+std::to_string(asker)+",\"serial\":9,\"data\":[1]}",Now);CHECK(r.status==200);
     for(auto& e:s.read(2).events)if(e.kind=="finishask"&&e.value==4)CHECK(e.party!=asker);}
    auto raw=[&](const std::string& rest){return s.w.eventSay(s.tokens[2],"{\"kind\":\"finish"+rest+"}",Now).status;};
    CHECK(raw("ask\",\"key\":10,\"value\":4,\"serial\":50,\"data\":[0,63]")==200);
    for(auto bad:{"ask\",\"key\":0,\"value\":4,\"serial\":60,\"data\":[1]","ask\",\"key\":4294967296,\"value\":4,\"serial\":60,\"data\":[1]","ask\",\"key\":10,\"value\":4,\"data\":[1]",
        "ask\",\"key\":10,\"value\":4,\"serial\":0,\"data\":[1]","ask\",\"key\":10,\"value\":4,\"serial\":60","ask\",\"key\":10,\"value\":4,\"serial\":60,\"data\":[64]","ask\",\"key\":10,\"value\":4,\"serial\":60,\"data\":[1,1]",
        "ask\",\"key\":10,\"value\":4,\"serial\":60,\"data\":[1.5]","ask\",\"key\":10,\"value\":4,\"serial\":60,\"data\":[-1]","ask\",\"key\":10,\"value\":0,\"serial\":60,\"data\":[1]","ask\",\"key\":10,\"value\":4,\"serial\":60,\"data\":[1],\"place\":[1,2,3]",
        "ask\",\"key\":10,\"value\":-4,\"serial\":60,\"data\":[1]","ask\",\"key\":10,\"value\":9007199254740992,\"serial\":60,\"data\":[1]","vote\",\"key\":10,\"value\":4,\"serial\":60,\"data\":[0]","vote\",\"key\":10,\"value\":4,\"serial\":60,\"data\":[1,2]","vote\",\"key\":10,\"value\":4,\"serial\":60"})CHECK(raw(bad)==400);
    {std::string many="ask\",\"key\":10,\"value\":4,\"serial\":60,\"data\":[0";for(int i=1;i<70;++i)many+=","+std::to_string(i%64);CHECK(raw(many+"]")==400);}
    CHECK(s.w.eventSay(s.tokens[2],"{\"kind\":\"caseready\",\"key\":10,\"value\":1001,\"serial\":1}",Now).status==400);   // the longer numbers are the finish kinds' only
    auto p=s.w.policy();p.cargo="off";s.w.setPolicy(p);CHECK(s.say(0,asking(9,9)).status==403&&s.read(1).events.empty());p.cargo="on";
    for(auto kv:{std::make_pair("players","Play style: each player's own group settings apply."),std::make_pair("story","Play style: the host's group settings apply to everyone who joins (Story with friends)."),
                 std::make_pair("together+group_bosses=1","Play style: the host's group settings apply to everyone who joins (Stay together, with the host's own changes).")}){
        setPolicy(p,std::string("play_style=")+kv.first);s.w.setPolicy(p);auto body=s.w.apiPolicy(Now);unsigned n=0;
        for(auto& x:body.get("settings").items())if(x.get("key").string()=="play_style"){++n;CHECK(x.get("value").string()==kv.first&&x.get("text").string()==kv.second&&x.get("preset").string()=="players");}
        CHECK(n==1);}
    for(auto value:{"players","allow","ask","all"}){setPolicy(p,std::string("story_early_finish=")+value);s.w.setPolicy(p);auto body=s.w.apiPolicy(Now);
        mod::storycases::Policy rules;rules.read(body.dump(),1000);CHECK(rules.settings(true,true,1000,"each","all").earlyFinish==(std::string(value)=="players"?"all":value));
        unsigned n=0;for(auto& x:body.get("settings").items())if(x.get("key").string()=="story_early_finish"){++n;CHECK(x.get("text").string().find("Story cargo: ")==0&&x.get("preset").string()=="players");}
        CHECK(n==1);}
    bool rejected=false;try{setPolicy(p,"story_early_finish=each");}catch(const std::exception&){rejected=true;}CHECK(rejected);
}
// The game's common dialogue, as far as the decision dialogs see it.
struct DlgPort:mod::storydialog::Port {
    bool up=false,current=false;int chosen=-1;unsigned opens=0;std::u16string title;
    std::string open(const std::vector<std::u16string>&,const std::u16string& t,bool) override {++opens;up=current=true;chosen=-1;title=t;return "";}
    bool retitle(const std::u16string& t) override {title=t;return true;}
    void close() override {up=current=false;}
    void restore() override {}
    mod::storydialog::Seen seen() override {return {up,current,chosen,false};}
    void pick(int row){chosen=row;up=current=false;}
};
struct EarlyGame {mod::storydialog::Dialogs dlg;DlgPort port;bool dialogs=false,inMenu=false;Share core;View v=initial();std::set<uint64_t> arrived;   // what the case ledger says other porters delivered (Core::deliveredByOthers)
    std::unique_ptr<mod::earlyfinish::Finish> f;bool online=true,key=false;std::vector<std::string> info;std::string hud;mod::earlyfinish::Rule rule=mod::earlyfinish::Rule::Ask;};
struct EarlyScenario {
    Server server;std::vector<EarlyGame> games;std::vector<Up> up;std::vector<Down> down;std::mt19937 rng;uint64_t now=1000;std::string era;
    EarlyScenario(unsigned n,unsigned seed):server(n),games(n),rng(seed){for(unsigned i=0;i<n;++i)games[i].f=std::make_unique<mod::earlyfinish::Finish>(1000+i);}
    void look(EarlyGame& g){
        mod::earlyfinish::View e;e.rule=g.rule;e.at=now;e.sharing=g.v.sharing;e.connected=g.v.connected;e.loading=g.v.loading;e.announced=!g.core.announcementsRefused();
        for(auto m:g.core.underWay())e.orders[m]=g.core.others(m,now);
        e.units=g.v.units;e.arrived=g.arrived;e.dialogs=g.dialogs;g.f->look(std::move(e));}
    void tick(bool chaos=false){
        for(unsigned i=0;i<games.size();++i){auto& g=games[i];if(!g.online)continue;
            auto st=g.core.step(g.v,now);for(auto& e:st.say)if(e.kind=="caseready")up.push_back({i,e});
            look(g);g.f->hold(g.key,false,now);auto early=g.f->step(now);g.info.insert(g.info.end(),early.info.begin(),early.info.end());g.hud=early.hud;
            for(auto& e:early.say)up.push_back({i,e});
            if(g.dialogs){mod::storydialog::Env env;env.known=true;env.menu=g.inMenu;
                for(auto& r:g.dlg.step(now,early.dialogs,env,g.port))g.f->answered(r.id,r.outcome,r.row,now);}}
        if(chaos)std::shuffle(up.begin(),up.end(),rng);
        std::vector<Up> delayed;
        for(auto& p:up){if(chaos&&rng()%4==0)continue;if(chaos&&rng()%3==0){delayed.push_back(p);continue;}
            for(unsigned again=0;again<(chaos&&rng()%3==0?2u:1u);++again){auto r=server.say(p.from,p.e,Now+int64_t(now/1000));CHECK(r.status==200||r.status==409);}}
        up.swap(delayed);
        for(unsigned i=0;i<games.size();++i)if(games[i].online){down.push_back({i,server.read(i,Now+int64_t(now/1000))});auto& v=down.back().a.version;v=era+v;}
        if(chaos)std::shuffle(down.begin(),down.end(),rng);
        std::vector<Down> later;
        for(auto& p:down){if(chaos&&rng()%4==0)continue;if(chaos&&rng()%3==0){later.push_back(p);continue;}
            for(unsigned again=0;again<(chaos&&rng()%3==0?2u:1u);++again){games[p.to].core.hear(p.a,now);games[p.to].f->hear(p.a,now);}}
        down.swap(later);now+=1000;
    }
    void run(unsigned n,bool chaos=false){while(n--)tick(chaos);}
    mod::handin::Verdict hand(unsigned i,std::vector<uint8_t> units){
        mod::handin::Batch b;b.known=true;mod::handin::Group g;g.order=M;g.record=1;g.choice=mod::handin::Choice::Complete;for(auto u:units)g.units.push_back({1,u,1});b.groups={g};
        look(games[i]);return games[i].f->decide(b,now);}
    void vote(unsigned i,bool chaos=false){for(unsigned t=0;t<30&&games[i].hud.find("Hold F10")==std::string::npos;++t)tick(chaos);games[i].key=true;tick(chaos);tick(chaos);games[i].key=false;tick(chaos);}
    bool said(unsigned i,const std::string& t){return std::find(games[i].info.begin(),games[i].info.end(),t)!=games[i].info.end();}
};
static void earlyFinish(unsigned players){
    using mod::handin::Verdict;const std::string yes="Your group agreed: confirm again to finish.",late="Your group did not agree in time.";
    for(unsigned seed:{0u,3u,29u,101u,997u}){const bool chaos=seed!=0;
        {EarlyScenario s(players,seed);s.run(chaos?25:4,chaos);CHECK(s.hand(0,{0,1})==Verdict::Back);s.run(3,chaos);
         for(unsigned i=1;i<players;++i){CHECK(!s.said(0,yes));s.vote(i,chaos);}
         s.run(chaos?20:3,chaos);CHECK(s.said(0,yes)&&!s.said(0,late));
         CHECK(s.hand(0,{0})==Verdict::Back);CHECK(s.hand(0,{0,1})==Verdict::Pass);
         for(unsigned i=1;i<players;++i)CHECK(!s.said(i,yes));
         // Used up; the answers the server still has are not answers to the next question.
         s.run(20,chaos);s.games[0].info.clear();CHECK(s.hand(0,{0,1})==Verdict::Back);s.run(20,chaos);CHECK(!s.said(0,yes));}
        // Everybody but one: never agreed, whatever arrives late or twice; a withdrawn question is no permission later.
        {EarlyScenario s(players,seed+1);s.run(chaos?25:4,chaos);CHECK(s.hand(0,{0,1})==Verdict::Back);
         for(unsigned i=1;i+1<players;++i)s.vote(i,chaos);
         s.run(70,chaos);CHECK(!s.said(0,yes)&&s.said(0,late));
         CHECK(s.hand(0,{0,1})==Verdict::Back);s.run(20,chaos);CHECK(!s.said(0,yes));}
        // The one who does not answer leaves: his announcement ends and the others' answers are enough. Alone: no question.
        {EarlyScenario s(players,seed+2);s.run(chaos?25:4,chaos);s.games.back().online=false;s.run(130,chaos);
         CHECK(s.hand(0,{0})==(players==2?Verdict::Pass:Verdict::Back));
         if(players==3){s.vote(1,chaos);s.run(chaos?20:3,chaos);CHECK(s.said(0,yes));}}
        // A friend's hand-ins (the ledger says so) count as present here.
        {EarlyScenario s(players,seed+3);s.run(chaos?25:4,chaos);
         for(unsigned u=1;u<4;++u)s.games[0].arrived.insert(mod::orders::UnitSync::key(M,uint8_t(u)));
         s.run(chaos?60:4,chaos);CHECK(s.hand(0,{0})==Verdict::Pass);}
        // The others finish: their withdrawn announcements stop counting.
        {EarlyScenario s(players,seed+3);s.run(chaos?25:4,chaos);
         for(unsigned i=1;i<players;++i){s.games[i].v.orders[0].state=16;s.games[i].v.orders[0].result=mod::orders::Completed;}
         s.run(chaos?140:4,chaos);CHECK(s.hand(0,{})==Verdict::Pass);}
        // A server restart in the middle: nothing is agreed by itself, and the question still can be.
        {EarlyScenario s(players,seed+4);s.run(chaos?25:4,chaos);CHECK(s.hand(0,{0,1})==Verdict::Back);s.run(3,chaos);
         auto before=s.server.read(0,Now+int64_t(s.now/1000));s.server.w.restore(s.server.w.snapshot());s.era="restarted";s.run(3,chaos);
         s.games[0].f->hear(before,s.now);CHECK(!s.said(0,yes));
         for(unsigned i=1;i<players;++i)s.vote(i,chaos);
         s.run(chaos?65:20,chaos);CHECK(s.said(0,yes)||(chaos&&s.said(0,late)));}
    }
    // `all`, and a rule changed during play.
    {EarlyScenario s(players,5);s.games[0].rule=mod::earlyfinish::Rule::All;s.run(4);CHECK(s.hand(0,{0,1,2})==Verdict::Back);s.run(1);
     CHECK(s.said(0,"Every case is needed: 1 still missing. You can make a partial delivery.")&&s.hand(0,{0,1,2,3})==Verdict::Pass);
     s.games[0].rule=mod::earlyfinish::Rule::Ask;CHECK(s.hand(0,{0,1,2})==Verdict::Back);s.run(2);s.games[0].rule=mod::earlyfinish::Rule::Allow;CHECK(s.hand(0,{0})==Verdict::Pass);
     s.run(6);for(unsigned i=1;i<players;++i)CHECK(s.games[i].hud.empty());}
}
// Three games over the real server and the lossy link: the question becomes two dialogs and the asker's wait; one friend
// agrees and one declines, and the question ends for all; a withdrawal closes the friends' dialogs.
static void earlyDialogs(){
    const std::string declined="A friend declined: your group did not agree to finish early.";
    for(unsigned seed:{0u,7u,41u}){const bool chaos=seed!=0;
        auto make=[&](unsigned n){auto s=std::make_unique<EarlyScenario>(3,n);for(auto& g:s->games)g.dialogs=true;s->run(chaos?25:4,chaos);return s;};
        auto up=[&](EarlyScenario& s,unsigned i){return s.games[i].dlg.up()?s.games[i].dlg.activeId().substr(0,9):std::string();};
        {auto sp=make(seed+1);auto& s=*sp;CHECK(s.hand(0,{0})==mod::handin::Verdict::Back);
         s.games[0].inMenu=true;   // the terminal's menu: the wait dialog stays away, the friends' dialogs open
         for(unsigned t=0;t<30&&!(up(s,1)=="early:ask"&&up(s,2)=="early:ask");++t)s.tick(chaos);
         s.run(3,chaos);CHECK(up(s,0).empty()&&up(s,1)=="early:ask"&&up(s,2)=="early:ask");
         s.games[0].inMenu=false;   // the menu closes: it opens
         for(unsigned t=0;t<30&&up(s,0)!="early:wai";++t)s.tick(chaos);
         CHECK(up(s,0)=="early:wai");
         s.games[1].port.pick(0);s.games[2].port.pick(1);   // Agree, Decline
         for(unsigned t=0;t<30&&!s.said(0,declined);++t)s.tick(chaos);
         s.run(chaos?12:4,chaos);
         CHECK(s.said(0,declined)&&!s.said(0,"Your group agreed: confirm again to finish."));
         for(unsigned i=0;i<3;++i)CHECK(!s.games[i].dlg.up()&&up(s,i).empty());
         CHECK(s.hand(0,{0})==mod::handin::Verdict::Back);}   // no permission came of it
        // Withdraw: the friends' dialogs close without an answer.
        {auto sp=make(seed+2);auto& s=*sp;CHECK(s.hand(0,{0})==mod::handin::Verdict::Back);
         for(unsigned t=0;t<30&&!(up(s,0)=="early:wai"&&up(s,1)=="early:ask"&&up(s,2)=="early:ask");++t)s.tick(chaos);
         CHECK(up(s,1)=="early:ask"&&up(s,2)=="early:ask");
         s.games[0].port.pick(0);   // Withdraw
         for(unsigned t=0;t<40&&(s.games[1].dlg.up()||s.games[2].dlg.up());++t)s.tick(chaos);
         CHECK(!s.games[0].dlg.up()&&!s.games[1].dlg.up()&&!s.games[2].dlg.up());
         CHECK(s.said(0,"You withdrew your question: your group is not asked any more.")&&!s.said(1,"You agreed to finish the order early.")&&!s.said(2,"You agreed to finish the order early."));}
        // Both friends agree on their dialogs: the permission.
        {auto sp=make(seed+3);auto& s=*sp;CHECK(s.hand(0,{0})==mod::handin::Verdict::Back);
         for(unsigned t=0;t<30&&!(up(s,1)=="early:ask"&&up(s,2)=="early:ask");++t)s.tick(chaos);
         s.games[1].port.pick(0);s.games[2].port.pick(0);
         for(unsigned t=0;t<40&&!s.said(0,"Your group agreed: confirm again to finish.");++t)s.tick(chaos);
         s.run(3,chaos);CHECK(s.said(0,"Your group agreed: confirm again to finish.")&&!s.games[1].dlg.up()&&!s.games[0].dlg.up());}
    }
}
int main(){earlyDialogs();earlyProtocol();earlyFinish(2);earlyFinish(3);finishProtocol();finishTogether(2);finishTogether(3);policyAnswer();protocol();
    if(failures)return 1;
    std::puts("storycases server and lossy-link oracles passed");}
