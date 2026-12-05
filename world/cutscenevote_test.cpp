// Cutscene vote on the real event server (cutscenevote.h): validation, order, limits, expiry, rules, the host flag, and
// two and three planners over a lossy, reordering link.
#include "front.h"
#include "api.h"
#include "world.h"
#include "cutscenevote.h"
#include "../mod/cutscenevote.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <memory>
#include <random>
using namespace world;
namespace id=world::identity;
using mod::groupevents::Event;
using mod::cutscene::Vote;
static unsigned failures=0,counter=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"cutscene server oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
constexpr int64_t Now=1800000000;
constexpr uint64_t ID=0x1234567890abcdefull,OTHER=0x0fedcba098765432ull;
struct Server {
    World w;Front f;std::vector<id::Keys> keys;std::vector<std::string> tokens,names;
    // Every player is a key account that signs in with a ticket from its launcher; player 0 is the server's owner (the host) when `host`.
    explicit Server(unsigned n=3,bool host=false):w([]{return "tok"+std::to_string(++counter);}),f(w,"s3cret"){
        auto p=presetPolicy("friends");p.identity="keys";p.cutsceneSkip="majority";w.setPolicy(p);
        for(unsigned i=0;i<n;++i){
            keys.push_back(id::makeKeys());auto& k=keys.back();const auto account=id::account(k.pub);const std::string me="{\"player\":\""+account+"\"}";
            if(host&&i==0)w.setOwner(account);
            auto t=signed_(&k,"POST","ticket",me);CHECK(t.status==200);
            auto sess=f.handle(request("GET","/s3cret/t/"+json::parse(t.body).get("ticket").string()+"/auth/ds?provider=steam&display_name=P"+std::to_string(i)+"&code=00"),Now);CHECK(sess.status==200);
            auto nt=signed_(&k,"POST","notice-token",me);CHECK(nt.status==200);
            tokens.push_back(json::parse(nt.body).get("token").string());names.push_back(account);CHECK(!tokens.back().empty());}
    }
    static Request request(const char* method,const std::string& target,const std::string& body="",std::map<std::string,std::string> headers={}){
        Request r;r.method=method;r.target=target;r.body=body;r.headers=std::move(headers);r.headers["host"]="10.0.0.2:8089";return r;}
    Reply signed_(const id::Keys* k,const char* method,const std::string& call,const std::string& body){
        std::string target="/s3cret/coop/"+call;std::map<std::string,std::string> h;
        for(auto& x:id::signRequest(*k,method,target,w.serverId(),body,Now,id::newNonce())){std::string name=x.first;for(auto& c:name)c=char(std::tolower(static_cast<unsigned char>(c)));h[name]=x.second;}
        return f.handle(request(method,target,body,h),Now);}
    std::string playerOf(unsigned i)const{return playerId(names.at(i));}
    Reply raw(unsigned i,const std::string& body,int64_t now=Now){return w.eventSay(tokens.at(i),body,now);}
    Reply say(unsigned i,const Event& e,int64_t now=Now){return w.eventSay(tokens.at(i),mod::groupevents::body(e),now);}
    mod::groupevents::Answer read(unsigned i,int64_t now=Now,const std::string& since=""){const auto r=w.eventRead(tokens.at(i),since,now);CHECK(r.status==200);return mod::groupevents::parse(r.body);}
    size_t cutscenes(unsigned i,int64_t now=Now){size_t n=0;for(auto& e:read(i,now).events)n+=e.kind=="cutscene";return n;}
};
static Event cs(uint64_t id,int state,uint64_t gen=1,uint64_t seq=1,int flags=4|8,int in=0){
    return Event{"cutscene",mod::cutscene::keyOf(id),state,0,{},{double(gen),double(flags),double(seq),double(in)}};}
static void protocol(){
    Server s(3,true);
    CHECK(s.say(1,cs(ID,1)).status==200);
    auto a=s.read(0);CHECK(a.events.size()==1&&a.events[0].kind=="cutscene"&&a.events[0].key==mod::cutscene::keyOf(ID)&&a.events[0].value==1&&a.events[0].data.size()==4);
    CHECK(a.events[0].party>0&&a.events[0].age==0&&a.events[0].data[1]==12);   // not the host
    CHECK(!a.events[0].name.empty()&&a.events[0].name=="Porter"&&a.you==supplyParty(s.playerOf(0)));   // MUTANT_CUTSCENE_NAME: the voter's name rides on his event, and each reader is told his own party
    CHECK(s.cutscenes(1)==0);   // never his own
    CHECK(s.say(0,cs(ID,1)).status==200);auto b=s.read(1);CHECK(b.events.size()==1&&int(b.events[0].data[1])==(12|world::cutscene::FlagHost));   // the owner is the host: the server says so
    // The party is the server's, not the sender's.
    CHECK(s.raw(2,"{\"kind\":\"cutscene\",\"key\":5,\"value\":1,\"party\":99,\"data\":[1,12,1,0]}").status==200);
    {auto r=s.read(0);int64_t p1=0;for(auto& e:r.events)if(e.key==5)p1=e.party;CHECK(p1>0&&p1!=99);
     CHECK(p1==supplyParty(s.playerOf(2)));}
    // Validation.
    for(auto bad:{"{\"kind\":\"cutscene\",\"key\":0,\"value\":1,\"data\":[1,12,1,0]}","{\"kind\":\"cutscene\",\"key\":4611686018427387904,\"value\":1,\"data\":[1,12,1,0]}",
                  "{\"kind\":\"cutscene\",\"key\":6,\"value\":6,\"data\":[1,12,1,0]}","{\"kind\":\"cutscene\",\"key\":6,\"value\":1}","{\"kind\":\"cutscene\",\"key\":6,\"value\":1,\"data\":[1,12,1]}",
                  "{\"kind\":\"cutscene\",\"key\":6,\"value\":1,\"data\":[1,12,1,0,0]}","{\"kind\":\"cutscene\",\"key\":6,\"value\":1,\"data\":[0,12,1,0]}","{\"kind\":\"cutscene\",\"key\":6,\"value\":1,\"data\":[1,76,1,0]}",
                  "{\"kind\":\"cutscene\",\"key\":6,\"value\":1,\"data\":[1,15,1,0]}","{\"kind\":\"cutscene\",\"key\":6,\"value\":1,\"data\":[1,12,0,0]}","{\"kind\":\"cutscene\",\"key\":6,\"value\":1,\"data\":[1,12,1,-1]}",
                  "{\"kind\":\"cutscene\",\"key\":6,\"value\":1,\"data\":[1,12,1,86401]}","{\"kind\":\"cutscene\",\"key\":6,\"value\":1,\"data\":[1.5,12,1,0]}","{\"kind\":\"cutscene\",\"key\":6,\"value\":1,\"data\":[1,12,1,\"x\"]}",
                  "{\"kind\":\"cutscene\",\"key\":6,\"value\":-1,\"data\":[1,12,1,0]}","{\"kind\":\"cutscene\",\"key\":1.5,\"value\":1,\"data\":[1,12,1,0]}","{\"kind\":\"cutscene\",\"key\":6,\"value\":1,\"data\":{\"a\":1}}",
                  "{\"kind\":\"cutscene\",\"key\":6,\"value\":1,\"data\":[1099511627777,12,1,0]}"})
        CHECK(s.raw(1,bad).status==400);
    CHECK(s.cutscenes(0)==2);   // nothing of that was kept
    {auto r=s.read(0,Now+7);for(auto& e:r.events)CHECK(e.age==7);}
    CHECK(s.w.eventSay("nobody",mod::groupevents::body(cs(ID,1)),Now).status!=200);
    // Order: a later state replaces, an older or conflicting one is refused, a repeat only keeps it.
    CHECK(s.say(1,cs(ID,2,1,2)).status==200);CHECK(s.say(1,cs(ID,1,1,1)).status==409);CHECK(s.say(1,cs(ID,2,1,2)).status==200);CHECK(s.say(1,cs(ID,1,1,2)).status==409);
    CHECK(s.say(1,cs(ID,1,1,3)).status==200);CHECK(s.say(1,cs(ID,2,1,2)).status==409);
    CHECK(s.say(1,cs(ID,2,2,1)).status==200);CHECK(s.say(1,cs(ID,2,1,50)).status==409);   // a new generation beats any sequence of the old one
    {auto r=s.read(0);int v=-1;uint64_t gen=0;for(auto& e:r.events)if(e.key==mod::cutscene::keyOf(ID)&&e.party==supplyParty(s.playerOf(1))){v=int(e.value);gen=uint64_t(e.data[0]);}CHECK(v==2&&gen==2);}
    // Not gated by the rules of the world's other events.
    {auto p=s.w.policy();p.enemies="off";p.cargo="off";s.w.setPolicy(p);CHECK(s.say(1,cs(ID,2,2,2)).status==200);CHECK(s.cutscenes(0)>=1);p.enemies="on";p.cargo="on";s.w.setPolicy(p);}
    // Expiry: nothing is handed after the keep time unless said again.
    CHECK(s.cutscenes(0,Now+world::cutscene::KeepSeconds)>=1&&s.cutscenes(0,Now+world::cutscene::KeepSeconds+1)==0);
    CHECK(s.say(1,cs(ID,2,2,2),Now+100).status==200);CHECK(s.cutscenes(0,Now+100+world::cutscene::KeepSeconds)>=1);   // said again: kept
    // The rule: each has no vote, so nothing is said or handed.
    {auto p=s.w.policy();p.cutsceneSkip="each";s.w.setPolicy(p);CHECK(s.say(1,cs(ID,2,2,3)).status==403);CHECK(s.cutscenes(0)==0);
     for(auto rule:{"players","majority","all","host"}){p.cutsceneSkip=rule;s.w.setPolicy(p);CHECK(s.say(1,cs(ID,2,2,4)).status==200);}}
    // Not kept with the world: a restart forgets them.
    {Server t(2);CHECK(t.say(1,cs(ID,2)).status==200);World restored([]{return std::string("fresh");});restored.restore(t.w.snapshot());
     CHECK(t.w.snapshot().dump().find("\"cutscene\"")==std::string::npos);(void)restored;}
}
static void limits(){
    // 16 cutscenes at once; the 17th has no room until one is finished.
    Server t(2);int64_t at=Now;
    for(unsigned i=1;i<=world::cutscene::PerPlayer;++i){CHECK(t.say(1,cs(ID+i,1),at).status==200);at+=1;if(i%8==0)at+=10;}
    CHECK(t.say(1,cs(ID+99,1),at).status==429);
    CHECK(t.say(1,cs(ID+3,0,1,2),at+20).status==200);   // he leaves one: room again
    CHECK(t.say(1,cs(ID+99,1),at+20).status==200);
    CHECK(t.say(1,cs(ID+98,1),at+40).status==429);
    CHECK(t.say(1,cs(ID+4,2,1,2),at+40).status==200);   // the same entry again is no new one
    CHECK(t.say(2-1,cs(ID+5,5,1,2),at+40).status==200);CHECK(t.say(1,cs(ID+97,1),at+41).status==200);   // a finished one (5) makes room too
    // A flood: at most 24 says in 10 s; later again.
    Server f(2);unsigned refused=0;for(unsigned i=1;i<=40;++i){auto r=f.say(1,cs(ID,i%2?2:1,1,i),Now);if(r.status==429)++refused;else CHECK(r.status==200);}
    CHECK(refused==40-world::cutscene::SayBurst);CHECK(f.say(1,cs(ID,2,1,100),Now+10).status==200);
    // Another player's says are counted for himself.
    CHECK(f.say(0,cs(ID,1),Now).status==200);
}
static void kicked(){
    Server s(3);CHECK(s.say(1,cs(ID,2)).status==200);CHECK(s.say(2,cs(ID,2)).status==200);CHECK(s.cutscenes(0)==2);
    s.w.kick(s.playerOf(1));CHECK(s.cutscenes(0)==1);
}
static void policyAnswer(){
    Server s;auto p=s.w.policy();mod::cutscene::Policy rules;
    for(auto name:{"friends","solo","public"})CHECK(presetPolicy(name).cutsceneSkip=="players");
    for(auto rule:{"players","each","majority","all","host"}){
        setPolicy(p,std::string("cutscene_skip=")+rule);s.w.setPolicy(p);
        auto body=s.w.apiPolicy(Now);unsigned n=0;
        for(auto& setting:body.get("settings").items())if(setting.get("key").string()=="cutscene_skip"){++n;CHECK(setting.get("value").string()==rule);
            const auto text=setting.get("text").string();CHECK(text.rfind("Cutscenes:",0)==0&&text.size()>30);}
        CHECK(n==1);rules.read(body.dump(),1000);
        for(auto own:{"each","majority","all","host"}){mod::cutscene::Own o;o.rule=own;auto r=rules.settings(o,1000);bool known;
            CHECK(r.rule==(std::string(rule)=="players"?mod::cutscene::ruleFrom(own,known):mod::cutscene::ruleFrom(rule,known)));}
    }
    for(auto bad:{"cutscene_skip=","cutscene_skip=yes","cutscene_skip=Each","cutscene_skip=half"}){auto before=policyItems(p);bool threw=false;try{setPolicy(p,bad);}catch(const std::exception&){threw=true;}CHECK(threw&&policyItems(p)==before);}
    // Saved with the world; an older world without it means players.
    setPolicy(p,"cutscene_skip=all");Server t;t.w.setPolicy(p);World restored;restored.restore(t.w.snapshot());CHECK(restored.policy().cutsceneSkip=="all");
    auto old=t.w.snapshot();auto oldPolicy=old.get("policy");oldPolicy.erase("cutscene_skip");old.set("policy",oldPolicy);restored.restore(old);CHECK(restored.policy().cutsceneSkip=="players");
}

// ---- real planners on the real server, over a link that loses, delays and reorders
struct Game {Vote vote;mod::cutscene::Rule rule=mod::cutscene::Rule::Majority;bool in=false,skipped=false;unsigned skips=0;int64_t leaveAt=0;std::string since;bool allow=false,hostIsMe=false;};
struct Msg {int64_t at;unsigned who;bool toServer;Event e;mod::groupevents::Answer a;};
struct Run {
    std::unique_ptr<Server> server;std::vector<Game> g;std::mt19937 rng;double loss;int64_t delay,ms=0;std::vector<Msg> msgs;
    Run(unsigned n,mod::cutscene::Rule r,unsigned seed,double l,int64_t d):server(std::make_unique<Server>(n,true)),g(n),rng(seed),loss(l),delay(d){
        for(auto& x:g)x.rule=r;
        g[0].hostIsMe=true;}
    int64_t clock()const{return Now+ms/1000;}
    bool drop(){return std::uniform_real_distribution<>(0,1)(rng)<loss;}
    int64_t late(){return delay?std::uniform_int_distribution<int64_t>(0,delay)(rng):0;}
    void enter(unsigned i,uint64_t id=ID){g[i].in=true;g[i].vote.enter(id,mod::cutscene::Kind::Movie,true,uint64_t(ms+100000));}
    void leave(unsigned i,uint64_t id=ID){g[i].in=false;g[i].vote.leave(id,mod::cutscene::Why::Ended,uint64_t(ms+100000));}
    void vote(unsigned i,uint64_t id=ID){g[i].vote.vote(id,true,uint64_t(ms+100000));}
    void tick(){
        for(auto it=msgs.begin();it!=msgs.end();){
            if(it->at<=ms){
                if(it->toServer){server->say(it->who,it->e,clock());}
                else{g[it->who].vote.hear(it->a,uint64_t(ms+100000));g[it->who].since=it->a.version;}
                it=msgs.erase(it);}else ++it;}
        for(unsigned i=0;i<g.size();++i){
            Game& x=g[i];
            if(ms%2000==0&&!drop()){auto r=server->w.eventRead(server->tokens[i],x.since,clock());if(r.status==200&&!drop()){auto a=mod::groupevents::parse(r.body);msgs.push_back({ms+late(),i,false,{},a});}}
            mod::cutscene::View v;v.settings.rule=x.rule;v.hostIsMe=x.hostIsMe;
            auto st=x.vote.step(v,uint64_t(ms+100000));x.allow=st.allowLocalSkip;
            mod::cutscene::Ops ops;ops.send=[&](std::vector<Event> es){for(auto& e:es)if(!drop())msgs.push_back({ms+late(),i,true,e,{}});};
            ops.skip=[&](uint64_t){++x.skips;x.skipped=true;x.leaveAt=ms+300;return true;};
            x.vote.apply(st,ops,uint64_t(ms+100000));
            if(x.in&&x.skipped&&ms>=x.leaveAt){x.in=false;x.vote.leave(ID,mod::cutscene::Why::Skipped,uint64_t(ms+100000));}
        }
        ms+=100;
    }
    void run(int64_t t){for(int64_t end=ms+t;ms<end;)tick();}
};
static void simulation(){
    using mod::cutscene::Rule;
    for(unsigned seed=1;seed<=12;++seed){
        // Two games: one vote of two is nothing; both skip both, once.
        Run r(2,Rule::Majority,seed,0.2,1500);r.enter(0);r.enter(1);r.run(30000);r.vote(0);r.run(10000);CHECK(r.g[0].skips==0&&r.g[1].skips==0&&!r.g[0].allow);
        r.vote(1);r.run(60000);CHECK(r.g[0].skips==1&&r.g[1].skips==1&&!r.g[0].in&&!r.g[1].in);
        // Three games, all: two are not enough.
        Run a(3,Rule::All,seed,0.2,1500);for(unsigned i=0;i<3;++i)a.enter(i);a.run(30000);a.vote(0);a.vote(1);a.run(30000);CHECK(a.g[0].skips+a.g[1].skips+a.g[2].skips==0);
        a.vote(2);a.run(60000);for(auto& x:a.g)CHECK(x.skips==1);
        // Host: the owner (game 0) decides; the others' votes alone do nothing.
        Run h(3,Rule::Host,seed,0.2,1500);for(unsigned i=0;i<3;++i)h.enter(i);h.run(30000);h.vote(1);h.vote(2);h.run(30000);CHECK(h.g[0].skips+h.g[1].skips+h.g[2].skips==0);
        h.vote(0);h.run(60000);for(auto& x:h.g)CHECK(x.skips==1);
        // A server restart in the middle of a vote loses every entry; the games say it again.
        Run b(2,Rule::All,seed,0.2,1500);b.enter(0);b.enter(1);b.run(30000);b.vote(0);b.run(4000);
        b.server=std::make_unique<Server>(2,true);b.run(2000);CHECK(b.g[0].skips+b.g[1].skips==0);b.vote(1);b.run(80000);CHECK(b.g[0].skips==1&&b.g[1].skips==1);
    }
}
int main(){policyAnswer();protocol();limits();kicked();simulation();
    if(failures)return 1;
    std::puts("cutscene vote server and lossy-link oracles passed");}
