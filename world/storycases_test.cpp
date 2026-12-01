// Real event server + two/three story-case planners over a deterministic lossy, reordering link. No game or sockets.
#include "world.h"
#include "storycases.h"
#include "../mod/storycases.h"
#include "../mod/earlyfinish.h"
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <memory>
#include <random>
using namespace world;
using mod::groupevents::Event;
using mod::storycases::Share;
using mod::storycases::View;
static unsigned failures=0,counter=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"storycases server oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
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
static Event hold(unsigned u,int value=1,uint64_t serial=1){
    Event e{"casehold",int64_t(mod::orders::UnitSync::key(M,uint8_t(u))),value,storycases::party(M),{100,200,300},{123,456,1,1,90,80}};e.serial=serial;return e;
}
static void protocol(){
    Server s;
    for(int what:{1,2,3})CHECK(s.say(0,Event{"order",M,what,storycases::party(M),{1,2,3},{}}).status==400);
    CHECK(s.say(0,Event{"order",77,1,123,{1,2,3},{}}).status==200);   // standard clients retain their existing protocol
    CHECK(s.say(1,Event{"unit",int64_t(mod::orders::UnitSync::key(77,0)),1,123,{}, {1,2,3}}).status==200);
    CHECK(s.say(0,hold(0)).status==200);CHECK(s.say(1,hold(0)).status==409);CHECK(s.say(1,hold(0,0,2)).status==409);
    Event unit=hold(3);unit.kind="unit";unit.data={1,90,80};CHECK(s.say(0,unit).status==200);
    unit.data={1,90,80,123,456,1,1};CHECK(s.say(0,unit).status==200);
    auto tagged=s.read(1);CHECK(std::any_of(tagged.events.begin(),tagged.events.end(),[](auto& e){return e.kind=="unit"&&e.data.size()==7;}));
    for(unsigned field:{3u,4u,5u,6u}){auto badUnit=unit;badUnit.data[field]=0;CHECK(s.say(0,badUnit).status==400);}
    auto standard=unit;standard.party=123;standard.key=int64_t(mod::orders::UnitSync::key(77,0));CHECK(s.say(0,standard).status==400);
    auto acknowledged=s.read(0);CHECK(std::any_of(acknowledged.events.begin(),acknowledged.events.end(),[](auto& e){return e.kind=="unit"&&e.own;}));
    auto a=s.read(0);bool own=false;for(auto& e:a.events)if(e.kind=="casehold")own=e.own&&e.stamp>0;CHECK(own);
    auto release=hold(0,0,2);release.place={40,50,60};CHECK(s.say(0,release).status==200);
    CHECK(s.say(0,hold(0,1,1)).status==409);   // delayed pre-drop heartbeat cannot resurrect the hold
    CHECK(s.say(1,hold(0,1,3)).status==200);
    CHECK(s.say(2,hold(0,1,4),Now+119).status==409);CHECK(s.say(2,hold(0,1,5),Now+120).status==200);
    // A release received before this owner's first hold leaves a sequence tombstone.
    CHECK(s.say(0,hold(1,0,20)).status==200);CHECK(s.say(0,hold(1,1,19)).status==409);
    auto bad=hold(2);bad.party=storycases::party(11);CHECK(s.say(0,bad).status==400);
    bad=hold(2);bad.data[2]=2;CHECK(s.say(0,bad).status==400);bad=hold(2);bad.data.pop_back();CHECK(s.say(0,bad).status==400);
    bad=hold(2);bad.data[0]=0;CHECK(s.say(0,bad).status==400);
    CHECK(s.w.eventSay(s.tokens[0],"{\"kind\":\"casehold\",\"key\":10,\"value\":1}",Now).status==400);
    auto p=s.w.policy();p.cargo="off";s.w.setPolicy(p);CHECK(s.say(0,hold(2)).status==403);CHECK(!s.read(2).orders);
}
static View initial(){
    View v;v.porter=mod::storycases::Place{1,2,3};v.goals[M]=*v.porter;v.orders={{M,mod::orders::Progress,2,0}};
    for(uint8_t i=0;i<4;++i){mod::orders::Unit u;u.mission=M;u.unit=i;u.state=mod::orders::NotDelivered;v.units.push_back(u);
        mod::cargo::Record r;r.mission=M;r.unit=i;r.slot=mod::orders::UnitSync::key(M,i);r.index=i+1;r.state=1|(mod::cargo::InWorld<<8);
        r.hash=456;r.item=123;r.flags=1u<<20;r.type=1;r.position={100,200,300};r.life[0]=90;r.life[1]=80;v.records.push_back(r);}
    return v;
}
struct Game {Share core;View v=initial();std::string saved;bool online=true;};
struct Up {unsigned from;Event e;};
struct Down {unsigned to;mod::groupevents::Answer a;};
struct Scenario {
    Server server;std::vector<Game> games;std::vector<Up> up;std::vector<Down> down;std::mt19937 rng{47};uint64_t now=1000;bool reading=true;std::vector<std::vector<std::string>> logs,info;
    explicit Scenario(unsigned n):server(n),games(n),logs(n),info(n){}
    void tick(bool chaos=false){
        for(unsigned i=0;i<games.size();++i){auto& g=games[i];if(!g.online)continue;auto st=g.core.step(g.v,now);
            logs[i].insert(logs[i].end(),st.log.begin(),st.log.end());mod::storycases::Ops ops;
            ops.info=[&](const std::string& text){info[i].push_back(text);};
            ops.persist=[&](const std::string& text){g.saved=text;return true;};
            ops.remove=[&](uint32_t index){g.v.records.erase(std::remove_if(g.v.records.begin(),g.v.records.end(),[&](auto& r){return r.index==index;}),g.v.records.end());};
            ops.make=[&](const mod::orderload::Case& c){CHECK(g.v.units[c.tag.unit].state==mod::orders::NotDelivered);
                for(auto& r:g.v.records)if(r.unit==c.tag.unit)return false;
                auto r=initial().records[0];r.unit=c.tag.unit;r.index=c.tag.unit+1;r.slot=mod::orders::UnitSync::key(M,c.tag.unit);r.position=c.position;g.v.records.push_back(r);return true;};
            CHECK(g.core.apply(st,ops));for(auto& e:st.say)up.push_back({i,e});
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
    void handin(unsigned i,unsigned unit){auto& g=games[i];g.v.units[unit].state=mod::orders::Delivered;
        g.v.records.erase(std::remove_if(g.v.records.begin(),g.v.records.end(),[&](auto& r){return r.unit==unit;}),g.v.records.end());}
    bool has(unsigned i,unsigned unit){for(auto& r:games[i].v.records)if(r.unit==unit)return true;return false;}
};
static void lastHolder(unsigned players){
    for(int recovery=0;recovery<4;++recovery){Scenario s(players);
        for(auto& g:s.games){g.v.units.resize(2);g.v.units[1].state=mod::orders::Delivered;g.v.records.resize(1);   /* one open case left of two */ if(recovery==3)g.v.lastCase="always";}
        s.games[0].v.records[0].state=1|(mod::cargo::OnPorter<<8);
        for(int t=0;t<25;++t)s.tick();
        for(unsigned i=1;i<players;++i){CHECK(s.has(i,0)==(recovery==3));
            CHECK(s.games[i].v.units[0].state==mod::orders::NotDelivered);
            if(recovery!=3)CHECK(std::count(s.logs[i].begin(),s.logs[i].end(),"waiting for another player to bring unit 0")==1);
            CHECK(std::count(s.logs[i].begin(),s.logs[i].end(),"STORYCASES unit 0 of order 10 held")==1);}
        if(recovery==0)s.handin(0,0);
        if(recovery==1)s.games[0].v.records[0].state=1|(mod::cargo::InWorld<<8);
        if(recovery==2)s.games[0].online=false;
        for(int t=0;t<(recovery==2?145:recovery==1?30:8);++t)s.tick();
        for(unsigned i=1;i<players;++i){CHECK(s.has(i,0));CHECK(s.games[i].v.units[0].state==mod::orders::NotDelivered);
            s.handin(i,0);s.games[i].v.orders[0].state=16;s.games[i].v.orders[0].result=mod::orders::Completed;}
        s.tick();for(unsigned i=1;i<players;++i)CHECK(s.games[i].v.units[0].state==mod::orders::Delivered);
    }
}
static void duplicateCargo(unsigned players){
    for(bool keep:{false,true}){Scenario s(players);for(auto& g:s.games)g.v.deliveredCargo=keep?"keep":"remove";
        s.games[0].v.records[0].state=s.games[1].v.records[0].state=1|(mod::cargo::OnPorter<<8);
        for(int t=0;t<15;++t)s.tick();
        CHECK(s.has(1,0));s.games[1].v.event=true;s.handin(0,0);
        for(int t=0;t<4;++t)s.tick();
        CHECK(s.has(1,0));s.games[1].v.event=false;
        for(int t=0;t<15;++t)s.tick();
        CHECK(s.has(1,0));CHECK(s.games[1].v.units[0].state==mod::orders::NotDelivered);
        for(auto& r:s.games[1].v.records)if(r.unit==0)CHECK((mod::cargo::location(r)==mod::cargo::OnPorter)==keep);
        CHECK(std::count(s.info[1].begin(),s.info[1].end(),"Case already delivered by your group")==(!keep));
        for(unsigned i=2;i<players;++i){CHECK(s.has(i,0));CHECK(s.games[i].v.units[0].state==mod::orders::NotDelivered);}
    }
}
// Terminal oracle models the observed Min-all rule: only actual carried/nearby cases count, never shared rows.
static bool atGoal(const mod::cargo::Record& r,const View& v){
    if(r.point!=-1||(r.flags&0x80)||r.position==mod::storycases::Place{})return false;
    double d=0;for(unsigned i=0;i<3;++i)d+=std::pow(r.position[i]-v.goals.at(M)[i],2);return d<=25;
}
static unsigned terminalCases(const View& v){
    std::set<uint8_t> counted;for(auto& r:v.records)if(v.units[r.unit].state==mod::orders::NotDelivered&&
        (mod::cargo::location(r)==mod::cargo::OnPorter||atGoal(r,v)))counted.insert(r.unit);
    return unsigned(counted.size());
}
static void minAll(unsigned players){
    for(unsigned mode=0;mode<6;++mode){Scenario s(players);
        for(auto& g:s.games){g.v.porter=mod::storycases::Place{1000,2000,3000};g.v.goals[M]=*g.v.porter;
            for(uint8_t u=4;u<6;++u){auto row=g.v.units[0];row.unit=u;g.v.units.push_back(row);auto r=g.v.records[0];r.unit=u;r.index=u+1;g.v.records.push_back(r);}}
        // First game carries the first half, the other games carry the second half. Hidden world duplicates follow holds.
        for(unsigned i=0;i<players;++i)for(auto& r:s.games[i].v.records)if((i==0)==(r.unit<3))r.state=1|(mod::cargo::OnPorter<<8);
        for(unsigned t=0;t<5;++t)s.tick();
        for(unsigned u=0;u<3;++u)s.handin(0,u);
        if(mode==0)for(unsigned i=1;i<players;++i)s.games[i].v.porter=mod::storycases::Place{2000,2000,3000};
        if(mode==1)for(unsigned i=1;i<players;++i)s.games[i].v.gated=true;
        if(mode==2)for(unsigned i=1;i<players;++i)s.games[i].v.event=true;
        if(mode==3)for(unsigned i=1;i<players;++i){auto r=initial().records[0];r.point=101;r.position={0,0,0};s.games[i].v.records.push_back(r);}
        for(unsigned t=0;t<6;++t)s.tick();
        for(unsigned i=1;i<players;++i){auto& g=s.games[i];for(auto& u:g.v.units)CHECK(u.state==mod::orders::NotDelivered);
            CHECK(terminalCases(g.v)==(mode<3?3u:mode==3?5u:6u));
            if(mode==0)g.v.porter=g.v.goals[M];
            g.v.gated=g.v.event=false;
            if(mode==3){g.v.records.erase(std::remove_if(g.v.records.begin(),g.v.records.end(),[](auto& r){return r.point==101;}),g.v.records.end());}
            if(mode==4){Share restored;CHECK(restored.load(g.saved));restored.reset();g.core=std::move(restored);}
        }
        // Mode 5 loses contact with the server: the account journals alone must remember all three arrivals.
        if(mode==5){for(unsigned i=1;i<players;++i){auto& g=s.games[i];Share restored;CHECK(restored.load(g.saved));g.core=std::move(restored);
                g.v.records.erase(std::remove_if(g.v.records.begin(),g.v.records.end(),[](auto& r){return r.unit<3;}),g.v.records.end());}
            s.reading=false;s.games[0].online=false;}
        if(mode==5){s.tick();for(unsigned i=1;i<players;++i)CHECK(!s.has(i,0));}
        for(unsigned t=0;t<22;++t)s.tick();
        for(unsigned i=1;i<players;++i){auto& g=s.games[i];CHECK(terminalCases(g.v)==6);
            for(unsigned u=0;u<6;++u)s.handin(i,u);
            g.v.orders[0].state=16;g.v.orders[0].result=mod::orders::Completed;}
        s.tick();for(unsigned i=1;i<players;++i){CHECK(s.games[i].v.records.empty());CHECK(json::parse(s.games[i].saved).get("arrived").items().empty());}
        if(mode!=5){for(unsigned t=0;t<5;++t)s.tick();CHECK(terminalCases(s.games[0].v)==3); // its own three rows are already delivered
            for(unsigned u=3;u<6;++u)s.handin(0,u);}
    }
}
// Lost final sends survive completion and restart in the outgoing journal. Receiving games keep every open row.
static void finalRetry(){
    Scenario s(3);for(int t=0;t<3;++t)s.tick();auto& g=s.games[0];s.handin(0,0);g.v.orders[0].state=16;g.v.orders[0].result=mod::orders::Completed;g.v.event=true;
    auto st=g.core.step(g.v,s.now);CHECK(std::count_if(st.say.begin(),st.say.end(),[](auto& e){return e.kind=="unit";})==1);
    mod::storycases::Ops ops;ops.persist=[&](const std::string& text){g.saved=text;return true;};CHECK(g.core.apply(st,ops));
    Share restored;CHECK(restored.load(g.saved));restored.reset();g.core=std::move(restored);g.v.orders.clear();g.v.units.clear();g.v.records.clear();s.now+=10000;
    for(int t=0;t<5;++t)s.tick();
    for(unsigned i=1;i<3;++i){CHECK(json::parse(s.games[i].saved).get("arrived").items().size()==1);for(auto& u:s.games[i].v.units)CHECK(u.state==mod::orders::NotDelivered);}
}
// A late receiver sees only the unit report: its source item must come from that report, not an earlier hold.
static void unseenArrival(){
    Scenario s(2);for(int t=0;t<3;++t)s.tick();s.handin(0,0);auto& first=s.games[0];
    auto step=first.core.step(first.v,s.now);for(auto& e:step.say)CHECK(s.server.say(0,e,Now+int64_t(s.now/1000)).status==200);
    auto answer=s.server.read(1,Now+int64_t(s.now/1000));answer.events.erase(std::remove_if(answer.events.begin(),answer.events.end(),[](auto& e){return e.kind!="unit";}),answer.events.end());
    Share late;late.hear(answer,s.now);auto v=initial();v.records.clear();v.units[1].state=v.units[2].state=v.units[3].state=mod::orders::Delivered;
    auto arrival=late.step(v,s.now+1000);CHECK(arrival.make.size()==1&&arrival.make[0].tag.unit==0&&arrival.make[0].tag.item==123&&arrival.make[0].name==456);
}
// The holder of a duplicated case loses it while another player still carries his own (live, three games): the carrier
// takes the hold over and no game makes an extra case.
// The holder stands in a terminal or cutscene for four minutes (a lease is two): nobody recreates what he carries.
static void gatedHolder(){
    Scenario s(2);s.games[0].v.records[2].state=1|(mod::cargo::OnPorter<<8);
    for(int t=0;t<15;++t)s.tick();
    CHECK(!s.has(1,2));s.games[0].v.gated=true;
    for(int t=0;t<240;++t){s.tick();CHECK(!s.has(1,2));}
    s.games[0].v.gated=false;for(int t=0;t<20;++t)s.tick();
    CHECK(!s.has(1,2)&&s.has(0,2));
}
static void duplicateLost(){
    Scenario s(3);
    for(unsigned i=1;i<3;++i)s.games[i].v.records[2].state=1|(mod::cargo::OnPorter<<8);
    for(int t=0;t<15;++t)s.tick();
    CHECK(!s.has(0,2));
    for(unsigned i=1;i<3;++i)CHECK(s.has(i,2));
    // Whichever of the two holds it loses his copy; the other one goes on carrying.
    unsigned holder=0;for(unsigned i=1;i<3;++i){auto a=s.server.read(i,Now+int64_t(s.now/1000));
        for(auto& e:a.events)if(e.kind=="casehold"&&e.own&&e.value==1)holder=i;}
    CHECK(holder);auto& records=s.games[holder].v.records;
    records.erase(std::remove_if(records.begin(),records.end(),[](auto& r){return r.unit==2;}),records.end());
    for(int t=0;t<60;++t){s.tick();CHECK(!s.has(0,2));CHECK(!s.has(holder,2));}
}
static void simulate(unsigned players,unsigned seed){
    auto server=std::make_unique<Server>(players);std::vector<Game> games(players);std::mt19937 rng(seed);
    std::vector<Up> up;std::vector<Down> down;uint64_t now=1000;
    auto step=[&](bool loss){
        for(unsigned i=0;i<players;++i){auto& g=games[i];if(!g.online)continue;
            auto st=g.core.step(g.v,now);mod::storycases::Ops ops;
            ops.persist=[&](const std::string& text){g.saved=text;return true;};
            ops.remove=[&](uint32_t index){g.v.records.erase(std::remove_if(g.v.records.begin(),g.v.records.end(),[&](auto& r){return r.index==index;}),g.v.records.end());};
            ops.make=[&](const mod::orderload::Case& c){CHECK(g.v.units[c.tag.unit].state==mod::orders::NotDelivered);for(auto& r:g.v.records)if(r.unit==c.tag.unit)return false;
                auto r=initial().records.at(c.tag.unit);r.position=c.position;g.v.records.push_back(r);return true;};
            CHECK(g.core.apply(st,ops));for(auto& e:st.say){CHECK(e.kind!="order");up.push_back({i,e});}
            auto a=server->read(i,Now+int64_t(now/1000));CHECK(a.read);down.push_back({i,a});
        }
        std::shuffle(up.begin(),up.end(),rng);std::shuffle(down.begin(),down.end(),rng);
        std::vector<Up> pendingUp;
        for(auto& p:up)if(loss&&rng()%5==0)continue;else if(loss&&rng()%2)pendingUp.push_back(p);else{
            auto r=server->say(p.from,p.e,Now+int64_t(now/1000));CHECK(r.status==200||r.status==409);}
        up.swap(pendingUp);
        // Half the pages wait another tick, allowing old lease pages to arrive after new release pages.
        std::vector<Down> pending;
        for(auto& p:down)if(loss&&rng()%5==0)continue;else if(loss&&rng()%2)pending.push_back(p);else games[p.to].core.hear(p.a,now);
        down.swap(pending);now+=1000;
        // While nobody disappears, every missing open copy must have a living holder, or a journal that can recover
        // it after a broken connection. The latter is essential during the bounded lease grace after a crash.
        for(auto& g:games)if(g.online)for(auto& u:g.v.units)if(u.state==mod::orders::NotDelivered){bool exists=false,held=false;
            for(auto& r:g.v.records)if(r.unit==u.unit)exists=true;
            for(auto& other:games)if(other.online)for(auto& r:other.v.records)if(r.unit==u.unit&&mod::cargo::location(r)==mod::cargo::OnPorter)held=true;
            Share recover;CHECK(recover.load(g.saved));auto alone=g.v;alone.sharing=false;auto recovery=recover.step(alone,now);
            bool remakes=false;for(auto& c:recovery.make)if(c.tag.unit==u.unit)remakes=true;CHECK(exists||held||remakes);
        }
    };
    for(int n=0;n<4;++n)step(false);
    // Two porters already carrying the same unit: neither loses it, and the third strips only its world copy.
    games[0].v.records[0].state=games[1].v.records[0].state=1|(mod::cargo::OnPorter<<8);
    for(int n=0;n<25;++n)step(true);
    for(unsigned i=0;i<2;++i){bool held=false;for(auto& r:games[i].v.records)if(r.unit==0&&mod::cargo::location(r)==mod::cargo::OnPorter)held=true;CHECK(held);}
    // Drop at a new position, including lost and reordered heartbeats.
    for(unsigned i=0;i<2;++i)for(auto& r:games[i].v.records)if(r.unit==0){r.state=1|(mod::cargo::InWorld<<8);r.position={30,40,50};}
    for(int n=0;n<150;++n)step(true);
    for(auto& g:games){bool exists=false;for(auto& r:g.v.records)if(r.unit==0)exists=true;CHECK(exists);}
    // Loss of a holder without a server restart is recovered after its lease, even if the release never arrives.
    for(auto& r:games[0].v.records)if(r.unit==1)r.state=1|(mod::cargo::OnPorter<<8);
    for(int n=0;n<15;++n)step(false);
    for(unsigned i=1;i<players;++i){bool exists=false;for(auto& r:games[i].v.records)if(r.unit==1)exists=true;CHECK(!exists);}
    // Simulate quitting after a checkpoint saved the stripped copy: only the account journal remembers its tag.
    {auto& g=games.back();Share next;CHECK(next.load(g.saved));g.core=std::move(next);}
    games[0].online=false;
    for(int n=0;n<145;++n)step(false);
    for(unsigned i=1;i<players;++i){bool exists=false;for(auto& r:games[i].v.records)if(r.unit==1)exists=true;CHECK(exists);}
    games[0].online=true;
    // Same unit handed in twice, while another unit is held; local final units must survive the batch.
    for(unsigned i=0;i<2;++i){games[i].v.units[0].state=mod::orders::Delivered;games[i].v.units[0].packed=17;games[i].v.units[0].life[0]=89;games[i].v.units[0].life[1]=78;}
    games[0].v.units[1].state=mod::orders::Delivered;games[0].v.units[2].state=mod::orders::Delivered;
    for(int n=0;n<30;++n)step(true);
    for(auto& g:games){unsigned open=0;for(auto& u:g.v.units)if(u.state==mod::orders::NotDelivered)++open;CHECK(open>=1);}
    // Quit with a case away, late join/older save and a server restart. Persistence outlives all three.
    games[0].online=false;
    auto& last=games.back();Share loaded;CHECK(loaded.load(last.saved));last.core=std::move(loaded);last.v=initial();
    server=std::make_unique<Server>(players);down.clear();
    for(int n=0;n<125;++n)step(true);
    // Every remaining game can now finish alone, using the journal to recover any absent open case.
    for(auto& g:games)if(g.online){g.v.sharing=false;auto st=g.core.step(g.v,now);std::set<uint8_t> present;
        for(auto& r:g.v.records)present.insert(r.unit);
        for(auto& c:st.make)present.insert(c.tag.unit);
        for(auto& u:g.v.units)if(u.state==mod::orders::NotDelivered)CHECK(present.count(u.unit));}
}
static void policyAnswer(){
    for(auto rule:{"players","keep","share"})for(auto own:{"keep","share"}){Server s;auto p=s.w.policy();setPolicy(p,std::string("story_take_cases=")+rule);s.w.setPolicy(p);
        mod::storycases::Policy reader;reader.read(s.w.apiPolicy().dump(),1000);
        CHECK(reader.settings(true,true,"delivered","remove",1000,own).takeCases==(std::string(rule)=="players"?own:rule));}

    Server s;auto p=s.w.policy();mod::storycases::Policy rules;
    for(auto cases:{"players","off","on"})for(auto last:{"players","delivered","always"})for(auto cargo:{"players","remove","keep"}){
        setPolicy(p,std::string("story_cases=")+cases);setPolicy(p,std::string("story_last_case=")+last);setPolicy(p,std::string("story_delivered_cargo=")+cargo);s.w.setPolicy(p);
        auto body=s.w.apiPolicy(Now);unsigned n=0;
        for(auto& setting:body.get("settings").items())if(setting.get("key").string()=="story_cases"||setting.get("key").string()=="story_take_cases"||setting.get("key").string()=="story_last_case"||setting.get("key").string()=="story_delivered_cargo"){++n;CHECK(setting.get("text").string().find("Story cargo")!=std::string::npos);CHECK(setting.get("preset").string()=="players");}
        CHECK(n==4);rules.read(body.dump(),1000);
        for(bool own:{false,true}){auto r=rules.settings(own,true,"always","keep",1000);CHECK(r.sharing==(std::string(cases)=="players"?own:std::string(cases)=="on"));CHECK(r.lastCase==(std::string(last)=="players"?"always":last));CHECK(r.deliveredCargo==(std::string(cargo)=="players"?"keep":cargo));}
    }
}
// Freshly taking the same six-case order shares carried duplicates, independently of list order.
static void takeCases(unsigned players){
    for(unsigned scenario=0;scenario<7;++scenario){Scenario s(players);
        for(auto& g:s.games){g.v.takeCases="share";g.v.orders[0].state=mod::orders::Available;g.v.records.clear();
            for(uint8_t u=4;u<6;++u){auto row=g.v.units[0];row.unit=u;g.v.units.push_back(row);}}
        auto take=[&](unsigned player){auto& g=s.games[player];g.v.orders[0].state=mod::orders::Progress;
            for(uint8_t u=0;u<6;++u){auto r=initial().records[0];r.unit=u;r.index=u+1;r.slot=mod::orders::UnitSync::key(M,u);r.state=1|(mod::cargo::OnPorter<<8);g.v.records.push_back(r);}};
        if(scenario==4){s.tick();take(0);for(unsigned t=0;t<65;++t)s.tick();CHECK(s.games[0].v.records.size()==6);continue;}
        if(scenario==5){for(unsigned i=0;i<players;++i)take(i);for(unsigned t=0;t<6;++t)s.tick();for(auto& g:s.games)CHECK(g.v.records.size()==6);continue;}
        if(scenario==6){s.tick();for(unsigned i=0;i<players;++i)take(i);
            // Unit-level winners may differ when simultaneous posts interleave on the server.
            for(unsigned u=0;u<2;++u)CHECK(s.server.say(1,hold(u),Now+int64_t(s.now/1000)).status==200);
            for(unsigned t=0;t<6;++t)s.tick();
            CHECK(s.games[0].v.records.size()==4&&s.games[1].v.records.size()==2);
            if(players==3)CHECK(s.games[2].v.records.empty());
            continue;}
        s.tick();take(0);
        if(scenario==1)for(unsigned i=1;i<players;++i)take(i); // simultaneous take: only accepted holds decide
        s.tick();
        if(scenario!=1)for(unsigned i=1;i<players;++i){take(i);s.tick();}
        for(unsigned t=0;t<5;++t)s.tick();
        CHECK(s.games[0].v.records.size()==6);
        for(unsigned i=1;i<players;++i){CHECK(s.games[i].v.records.empty());CHECK(s.info[i]==std::vector<std::string>{"Your group already carries 6 of these cases."});}
        if(scenario==2){for(unsigned i=1;i<players;++i){auto saved=s.games[i].saved;s.games[i].core=Share{};CHECK(s.games[i].core.load(saved));}s.tick();}
        if(scenario==3){s.games[0].online=false;s.now+=140000;s.tick();s.now+=16000;s.tick();
            for(unsigned i=1;i<players;++i){CHECK(s.games[i].v.records.size()==6);for(auto& r:s.games[i].v.records)CHECK(r.position==*s.games[i].v.porter);}continue;}
        // Original holder drops a different pair per partner; after 3 s settling + 15 s recovery they can pick them up.
        for(auto& r:s.games[0].v.records){r.state=1|(mod::cargo::InWorld<<8);r.position={444,555,666};}
        for(unsigned t=0;t<5;++t)s.tick();
        for(unsigned i=1;i<players;++i)CHECK(s.games[i].v.records.empty());
        for(unsigned t=0;t<18;++t)s.tick();
        for(unsigned i=1;i<players;++i){CHECK(s.games[i].v.records.size()==6);for(auto& r:s.games[i].v.records)CHECK(r.position==mod::storycases::Place({444,555,666}));}   // where the first taker put them down
        for(unsigned i=1;i<players;++i){for(auto& r:s.games[i].v.records)if(r.unit/2==i-1)r.state=1|(mod::cargo::OnPorter<<8);}
        for(unsigned t=0;t<14;++t)s.tick();
        for(unsigned i=1;i<players;++i){unsigned carried=0;for(auto& r:s.games[i].v.records)carried+=mod::cargo::location(r)==mod::cargo::OnPorter;CHECK(carried==2);
            for(unsigned other=1;other<players;++other)if(other!=i)for(unsigned u=2*(other-1);u<2*other;++u)CHECK(!s.has(i,u));}
    }
}
static Event readiness(int value=1,uint64_t serial=1){Event e{"caseready",int64_t(M),value};e.serial=serial;return e;}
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
        CHECK(rules.settings(true,true,"delivered","remove",1000,"keep","each").finish==(std::string(value)=="players"?"each":value));}
    bool rejected=false;try{setPolicy(p,"story_finish=unknown");}catch(const std::exception&){rejected=true;}CHECK(rejected);
}
static void finishTogether(unsigned players){
    // Six-of-six and Min 1; the game owns the final row/confirm in both cases.
    for(unsigned mode=0;mode<7;++mode){Scenario s(players);
        for(auto& g:s.games){g.v.finish="together";for(uint8_t u=4;u<6;++u){auto row=g.v.units[0];row.unit=u;g.v.units.push_back(row);
            auto r=initial().records[0];r.unit=u;r.index=u+1;r.slot=mod::orders::UnitSync::key(M,u);g.v.records.push_back(r);}}
        auto& last=s.games.back();last.v.porter=mod::storycases::Place{1000,2000,3000};
        // The first player carries three cases; the last carries the other three.
        for(unsigned i=0;i<players;++i)for(auto& r:s.games[i].v.records)if((i==0&&r.unit<3)||(i==players-1&&r.unit>=3))r.state=1|(mod::cargo::OnPorter<<8);
        for(int t=0;t<25;++t)s.tick();
        CHECK(!s.has(0,3));CHECK(std::count(s.info[0].begin(),s.info[0].end(),std::to_string(players-1)+" of "+std::to_string(players)+" players are at the destination. Waiting for the others.")==1);
        if(mode==0||mode==1||mode==2){last.v.porter=last.v.goals[M];for(int t=0;t<12;++t)s.tick();
            for(unsigned i=0;i<players;++i){for(unsigned u=0;u<6;++u)CHECK(s.has(i,u));
                CHECK(std::count(s.info[i].begin(),s.info[i].end(),"Everyone is here: hand in now.")==1);}
            if(mode==1){last.v.porter=mod::storycases::Place{1000,2000,3000};last.online=false;}
            if(mode==2){s.handin(players-1,3);last.v.orders[0].state=16;last.v.orders[0].result=mod::orders::Completed;}
        }
        if(mode==3){last.online=false;
            auto older=json::parse(s.games[0].saved);older.set("format",2);older.erase("arrived");older.erase("together");
            Share loaded;CHECK(loaded.load(older.dump()));s.games[0].core=loaded;s.games[0].core.reset();s.games[0].v.loading=true;s.tick();s.games[0].v.loading=false;
            for(int t=0;t<150;++t)s.tick();}   // both leases expire: finish alone
        if(mode==4){last.v.orders[0].state=mod::orders::Available;for(int t=0;t<150;++t)s.tick();}   // never/ no longer under way
        if(mode==5){s.handin(players-1,3);last.v.orders[0].state=16;last.v.orders[0].result=mod::orders::Completed;for(int t=0;t<150;++t)s.tick();}   // early Min 1: the leftovers come back when the finisher's holds end
        if(mode==6){last.v.sharing=false;for(int t=0;t<150;++t)s.tick();}   // sharing rule changes, ready withdrawn
        for(int t=0;t<20;++t)s.tick();
        // All other games can hand in their own six cases. Missing world copies recover on the ordinary lease path.
        for(unsigned i=0;i<players-1;++i)for(unsigned u=0;u<6;++u)CHECK(s.has(i,u));
        if(mode==0){for(unsigned i=0;i<players;++i)for(unsigned u=0;u<6;++u)s.handin(i,u);
            for(auto& g:s.games){g.v.orders[0].state=16;g.v.orders[0].result=mod::orders::Completed;}s.tick();}
    }
    {Scenario s(players);auto policy=s.server.w.policy();policy.storyFinish="together";s.server.w.setPolicy(policy);
     mod::storycases::Policy rules;
     auto refresh=[&]{rules.read(s.server.w.apiPolicy(Now).dump(),s.now);for(auto& g:s.games){auto set=rules.settings(true,true,"always","remove",s.now);
         g.v.sharing=set.sharing;g.v.finish=set.finish;g.v.lastCase=set.lastCase;}};
     refresh();s.games.back().v.porter=mod::storycases::Place{1000,2000,3000};s.games.back().v.records[0].state=1|(mod::cargo::OnPorter<<8);
     for(int t=0;t<25;++t)s.tick();
     CHECK(!s.has(0,0));
     policy.storyFinish="each";s.server.w.setPolicy(policy);refresh();for(int t=0;t<8;++t)s.tick();CHECK(s.has(0,0));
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
     for(auto& g:s.games){CHECK(!json::parse(g.core.dump()).get("together").items().empty());g.core.hear(old,s.now);
         for(auto& u:g.v.units)CHECK(u.state==mod::orders::NotDelivered);}
    }
    // A late join starts counting only after it takes the order; a walk-away clears ready immediately.
    {Scenario s(players);for(auto& g:s.games)g.v.finish="together";auto& last=s.games.back();last.v.orders[0].state=mod::orders::Available;
     last.v.porter=mod::storycases::Place{1000,2000,3000};for(int t=0;t<5;++t)s.tick();
     last.v.orders[0].state=mod::orders::Progress;for(int t=0;t<5;++t)s.tick();last.v.porter=last.v.goals[M];s.tick();
     last.v.porter=mod::storycases::Place{1000,2000,3000};s.tick();last.v.porter=last.v.goals[M];for(int t=0;t<10;++t)s.tick();
     for(auto& g:s.games)CHECK(!json::parse(g.core.dump()).get("together").items().empty());}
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
    CHECK(s.w.eventSay(s.tokens[2],"{\"kind\":\"casehold\",\"key\":10,\"value\":1001}",Now).status==400);   // the longer numbers are these kinds' only
    auto p=s.w.policy();p.cargo="off";s.w.setPolicy(p);CHECK(s.say(0,asking(9,9)).status==403&&s.read(1).events.empty());p.cargo="on";
    for(auto kv:{std::make_pair("players","Play style: each player's own group settings apply."),std::make_pair("story","Play style: the host's group settings apply to everyone who joins (Story with friends)."),
                 std::make_pair("together+group_bosses=1","Play style: the host's group settings apply to everyone who joins (Stay together, with the host's own changes).")}){
        setPolicy(p,std::string("play_style=")+kv.first);s.w.setPolicy(p);auto body=s.w.apiPolicy(Now);unsigned n=0;
        for(auto& x:body.get("settings").items())if(x.get("key").string()=="play_style"){++n;CHECK(x.get("value").string()==kv.first&&x.get("text").string()==kv.second&&x.get("preset").string()=="players");}
        CHECK(n==1);}
    for(auto value:{"players","allow","ask","all"}){setPolicy(p,std::string("story_early_finish=")+value);s.w.setPolicy(p);auto body=s.w.apiPolicy(Now);
        mod::storycases::Policy rules;rules.read(body.dump(),1000);CHECK(rules.settings(true,true,"delivered","remove",1000,"keep","each","all").earlyFinish==(std::string(value)=="players"?"all":value));
        unsigned n=0;for(auto& x:body.get("settings").items())if(x.get("key").string()=="story_early_finish"){++n;CHECK(x.get("text").string().find("Story cargo: ")==0&&x.get("preset").string()=="players");}
        CHECK(n==1);}
    bool rejected=false;try{setPolicy(p,"story_early_finish=each");}catch(const std::exception&){rejected=true;}CHECK(rejected);
}
struct EarlyGame {Share core;View v=initial();std::unique_ptr<mod::earlyfinish::Finish> f;bool online=true,key=false;std::vector<std::string> info;std::string hud;mod::earlyfinish::Rule rule=mod::earlyfinish::Rule::Ask;};
struct EarlyScenario {
    Server server;std::vector<EarlyGame> games;std::vector<Up> up;std::vector<Down> down;std::mt19937 rng;uint64_t now=1000;std::string era;
    EarlyScenario(unsigned n,unsigned seed):server(n),games(n),rng(seed){for(unsigned i=0;i<n;++i)games[i].f=std::make_unique<mod::earlyfinish::Finish>(1000+i);}
    void look(EarlyGame& g){
        mod::earlyfinish::View e;e.rule=g.rule;e.at=now;e.sharing=g.v.sharing;e.connected=g.v.connected;e.loading=g.v.loading;e.announced=!g.core.announcementsRefused();
        for(auto m:g.core.underWay())e.orders[m]=g.core.others(m,now);
        e.units=g.v.units;e.arrived=g.core.arrived();g.f->look(std::move(e));}
    void tick(bool chaos=false){
        for(unsigned i=0;i<games.size();++i){auto& g=games[i];if(!g.online)continue;
            auto st=g.core.step(g.v,now);for(auto& e:st.say)if(e.kind=="caseready"||e.kind=="unit")up.push_back({i,e});
            look(g);g.f->hold(g.key,false,now);auto early=g.f->step(now);g.info.insert(g.info.end(),early.info.begin(),early.info.end());g.hud=early.hud;
            for(auto& e:early.say)up.push_back({i,e});}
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
        // The others finish: their withdrawn announcements stop counting; a friend's hand-ins count as present here.
        {EarlyScenario s(players,seed+3);s.run(chaos?25:4,chaos);
         for(unsigned i=1;i<players;++i){auto& g=s.games[i];for(unsigned u=1;u<4;++u)g.v.units[u].state=mod::orders::Delivered;}
         s.run(chaos?60:4,chaos);CHECK(s.hand(0,{0})==Verdict::Pass);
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
int main(){earlyProtocol();earlyFinish(2);earlyFinish(3);finishProtocol();finishTogether(2);finishTogether(3);unseenArrival();for(unsigned n:{2u,3u})takeCases(n);policyAnswer();protocol();gatedHolder();duplicateLost();finalRetry();for(unsigned n:{2u,3u})minAll(n);for(unsigned n:{2u,3u}){lastHolder(n);duplicateCargo(n);for(unsigned seed:{1u,19u,113u})simulate(n,seed);}
    if(failures)return 1;
    std::puts("storycases server and lossy-link oracles passed");}
