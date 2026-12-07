#include "debugmenu.h"
#include "commands.h"
#include "double.h"
#include "join.h"
#include "spawners.h"
#include "spawnreg.h"
#include <cmath>
#include <cstring>
#include <cstdio>
#include <map>
using namespace mod;using namespace mod::debugmenu;
unsigned failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"debug menu oracle: %s\n",#x);++failures;}}while(0)
struct Game {
    bool free=true,up=false,refuse=false;unsigned answer=dialog::NoAnswer,opens=0;dialog::Request last;
    dialog::Api api(){dialog::Api a;a.free=[this]{return free;};a.showing=[this]{return up;};
        a.open=[this](const dialog::Request& r){if(refuse)return false;++opens;last=r;up=true;return true;};
        a.take=[this]{auto v=answer;answer=dialog::NoAnswer;if(v!=dialog::NoAnswer)up=false;return v;};return a;}
};
bool has(const std::u16string& t,const char16_t* p){return t.find(p)!=std::u16string::npos;}

// ---- F7: the debug menu ----
// A stand-in for the mod: the shared command path (the inbox the command handlers read before their files), a HUD that
// records what is drawn, the keys pressed for the player.
struct Mod {
    commands::Inbox inbox;std::map<std::string,std::string> off;   // file -> why its handler does not run here
    std::vector<std::pair<unsigned,uint64_t>> pressed;std::vector<std::string> logged;
    std::u16string drawn,title;unsigned shows=0,hides=0;bool hud=true;Context here{true,{1200.4,-300.6,55.2}};std::string status="x 1200 y -300";
    Hooks hooks(){Hooks h;h.stamp="run42";
        h.ready=[this](const std::string& f){auto it=off.find(f);return it==off.end()?std::string():it->second;};
        h.post=[this](const std::string& f,const std::string& t){return inbox.post(f,t,0);};
        h.press=[this](unsigned vk,uint64_t ms){pressed.push_back({vk,ms});};
        h.status=[this]{return status;};h.context=[this]{return here;};return h;}
    Hud screen(){Hud d;d.show=[this](const std::u16string& t,const std::u16string& b){if(!hud)return false;title=t;drawn=b;++shows;return true;};d.hide=[this]{++hides;};return d;}
    std::function<void(const std::string&)> log(){return [this](const std::string& l){logged.push_back(l);};}
};
size_t indexOf(const std::vector<Category>& c,const std::string& name){for(size_t i=0;i<c.size();++i)if(c[i].name==name)return i;return c.size();}
void panelChecks(){
    {   // The gate: off by default, on with debug_menu or with test mode; debug_menu needs the game thread.
        const std::string pin="\"discovery_sha256\":\""+std::string(discovery::PinnedHash)+"\"";
        const std::string base=R"({"role":"host","peer":"127.0.0.1","slot":0,"peer_slot":1,"nickname":"test","provider":"game","session":123,"game_thread":true,"puppet_probe":true,"required":true,)"+pin;
        CHECK(!enabled(parseConfig(base+"}")));
        CHECK(enabled(parseConfig(base+",\"debug_menu\":true}")));
        CHECK(!enabled(parseConfig(base+",\"debug_menu\":false}")));
        CHECK(enabled(parseConfig(base+",\"test_mode\":{}}")));
        bool refused=false;try{auto nothread=base;nothread.replace(nothread.find("\"game_thread\":true"),18,"\"game_thread\":false");parseConfig(nothread+",\"debug_menu\":true}");}catch(...){refused=true;}
        CHECK(refused);
        CHECK(testKeyRefused(PanelKey));}
    {   // The shared command path: the line is the one a test driver writes into a command file, and the handlers' parser takes it.
        CHECK(commands::line(" rain 60 ","run42")=="rain 60 run42\n");
        CHECK(commands::line("","run42").empty()&&commands::line("a\nb","run42").empty()&&commands::line("rain 60","").empty());
        CHECK(commands::fileName("puppet.cargo")&&!commands::fileName("../x")&&!commands::fileName("puppet.Cargo")&&!commands::fileName("mod.cfg")&&!commands::fileName("puppet."));
        auto v=puppet::parseCargoCommand(commands::line("rain 60","run42"),"run42","rain");CHECK(v&&*v==60);
        commands::Inbox in;CHECK(in.post("puppet.cargo","rain 60 run42\n",0)&&in.post("puppet.ride","on run42\n",0)&&in.post("puppet.cargo","list 30 run42\n",0));
        CHECK(!in.post("puppet.cargo","no line break",0)&&!in.post("bad","x run42\n",0));
        CHECK(in.pending("puppet.ride")&&!in.pending("puppet.map")&&in.peek("puppet.cargo")==std::optional<std::string>("rain 60 run42\n"));
        CHECK(in.take("puppet.cargo")==std::optional<std::string>("rain 60 run42\n"));
        CHECK(in.take("puppet.cargo")==std::optional<std::string>("list 30 run42\n"));
        CHECK(!in.take("puppet.cargo")&&in.size()==1);
        auto gone=in.expire(commands::TakeWithinMs-1);CHECK(gone.empty());gone=in.expire(commands::TakeWithinMs);CHECK(gone.size()==1&&gone[0].file=="puppet.ride"&&!in.size());
        for(size_t i=0;i<commands::MaxQueued;++i)CHECK(in.post("puppet.cargo","list 1 run42\n",0));
        CHECK(!in.post("puppet.cargo","list 1 run42\n",0));}
    bool stamina=true,blood=false,battery=false;
    Facts facts;facts.stamina=&stamina;facts.blood=&blood;facts.battery=&battery;facts.materialsKey=0x55;facts.materials={0x1234abcd};
    auto cats=catalogue(facts);
    {Mod m;Panel p(cats,m.hooks(),m.screen(),m.log());
        for(auto row:{std::pair<const char*,const char*>{"diag.handin","state"},{"diag.handinon","trace on"},{"diag.handinoff","trace off"}}){
            p.run(row.first,{},0);CHECK(m.inbox.take("puppet.handin")==std::optional<std::string>(std::string(row.second)+" run42\n"));}
        p.run("diag.handinblock",{3},0);CHECK(m.inbox.take("puppet.handin")==std::optional<std::string>("block 3 run42\n"));}
    {   // The catalogue: every category has actions, ids are unique, every command names a command file, and every
        // action that is not there yet says why.
        std::map<std::string,int> ids;size_t later=0;
        CHECK(cats.size()>=10);
        for(auto& c:cats){CHECK(!c.actions.empty());
            for(auto& a:c.actions){CHECK(!a.id.empty()&&!a.name.empty()&&++ids[a.id]==1);
                if(!a.notYet.empty()){++later;continue;}
                if(a.kind==Kind::Command)CHECK(commands::fileName(a.file)&&!a.verb.empty());
                if(a.kind==Kind::Press)CHECK(a.vk&&a.vk!=PanelKey);
                for(auto& p:a.params)CHECK(p.min<=p.value&&p.value<=p.max&&p.step>0);}}
        CHECK(later>=10);
        for(auto name:{"Players and stand-ins","Movement and teleport","Cargo","Vehicles","Enemies (MULEs, BTs, terrorists)","Bosses","Structures","World, time and weather","Group features","Server","Diagnostics"})
            CHECK(indexOf(cats,name)<cats.size());
        Facts none;auto plain=catalogue(none);   // without test mode the switches are listed but refuse
        for(auto& c:plain)for(auto& a:c.actions)if(a.kind==Kind::Toggle)CHECK(!a.notYet.empty());}
    {   // Navigation: closed until opened; categories, then actions, wrapping; Esc goes back and finally closes.
        Mod m;Panel p(cats,m.hooks(),m.screen(),m.log());
        p.key(Nav::Down,0);p.tick(true,0);CHECK(!p.isOpen()&&!m.shows&&p.category()==0);
        p.open(10);p.tick(true,10);CHECK(p.isOpen()&&m.shows==1&&has(m.drawn,u"> Players and stand-ins")&&m.title==u"Debug menu");
        p.key(Nav::Up,20);p.tick(true,20);CHECK(p.category()==cats.size()-1&&has(m.drawn,u"> Diagnostics"));
        p.key(Nav::Down,30);p.key(Nav::Down,30);CHECK(p.category()==1);
        p.key(Nav::Enter,40);p.tick(true,40);CHECK(p.level()==1&&p.action()==0&&m.title==u"Debug menu: Movement and teleport"&&has(m.drawn,u"> Teleport to X Y Z"));
        p.key(Nav::Up,50);CHECK(p.action()==cats[1].actions.size()-1);
        p.key(Nav::Down,60);CHECK(p.action()==0);
        p.key(Nav::Back,70);CHECK(p.level()==0&&p.isOpen());
        p.key(Nav::Back,80);CHECK(!p.isOpen()&&m.hides>=1);
        const unsigned shows=m.shows;p.tick(true,90);CHECK(m.shows==shows);   // closed: nothing drawn
        // Reopened where it was left; a game event closes it.
        p.open(100);p.tick(true,100);CHECK(p.isOpen()&&p.category()==1);
        p.tick(false,110);CHECK(!p.isOpen());}
    {   // Numbers: Enter on an action with numbers edits them; a position starts where the porter stands; Left and
        // Right step, PgUp and PgDn ten steps, within bounds; Enter runs the shared command path with them.
        Mod m;Panel p(cats,m.hooks(),m.screen(),m.log());p.open(0);
        p.run("world.rain",{},0);   // selects it (and runs it once with the default)
        CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("rain 60 run42\n"));
        p.key(Nav::Enter,10);CHECK(p.level()==2&&p.param()==0);
        p.key(Nav::Right,20);p.key(Nav::PageDown,30);p.tick(true,30);CHECK(has(m.drawn,u"> seconds: < 170 >"));
        for(int i=0;i<100;++i)p.key(Nav::PageDown,40);
        p.key(Nav::Enter,50);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("rain 600 run42\n")&&p.level()==1);
        p.run("move.goto",{},60);CHECK(m.inbox.take("puppet.ride")==std::optional<std::string>("goto 1200 -301 55 run42\n"));
        p.key(Nav::Enter,70);CHECK(p.level()==2);p.key(Nav::Down,70);p.key(Nav::Down,70);p.key(Nav::Left,70);p.key(Nav::Enter,70);
        CHECK(m.inbox.take("puppet.ride")==std::optional<std::string>("goto 1200 -301 54 run42\n"));
        p.run("move.by",{10,-20,3},80);CHECK(m.inbox.take("puppet.ride")==std::optional<std::string>("goto 1210.4 -320.6 58.2 run42\n"));
        m.here.hereKnown=false;CHECK(p.run("move.by",{10,0,0},90).rfind("refused",0)==0&&!m.inbox.size());
        p.run("bosses.catcherhit",{25},100);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("catcher 125 run42\n"));
        p.run("bosses.replaycode",{33,1},110);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("replaycode 289 run42\n"));
        p.run("cargo.ordercomplete",{68},120);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("order 1000000068 run42\n"));
        p.run("cargo.material",{0},130);CHECK(m.inbox.take("puppet.debug")==std::optional<std::string>("cargo.bytype 305441741 run42\n"));
        p.run("players.tagon",{},140);CHECK(m.inbox.take("puppet.ride")==std::optional<std::string>("tag on run42\n"));
        p.run("players.crowd",{4},150);CHECK(m.inbox.take("puppet.double")==std::optional<std::string>("crowd 4 run42\n"));
        p.run("enemies.muledead",{},160);auto mule=m.inbox.take("puppet.cargo");CHECK(mule&&puppet::parseCargoCommand(*mule,"run42","mule")==std::optional<uint32_t>(3));
        p.run("bosses.catcherhit",{500},170);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("catcher 200 run42\n"));   // clamped to 100 %
        CHECK(p.runs()==13);
        m.here.hereKnown=true;
        for(auto id:{"porter.heal","porter.health","porter.stamina","porter.battery","porter.material","cargo.bytype","vehicles.truck","vehicles.bike","bosses.replay","bosses.replay_here"}){
            p.run(id,{},180);auto text=m.inbox.take("puppet.debug");CHECK(text&&commands::parseDebug(*text,"run42"));}
        m.here.hereKnown=false;p.run("vehicles.truck",{0,10,1},190);CHECK(!m.inbox.size());   // where I am is not known: nothing posted
        m.here.hereKnown=true;p.run("vehicles.truck",{10,0,1},200);CHECK(m.inbox.take("puppet.debug")==std::optional<std::string>("vehicles.truck 1200.4 -290.6 56.2 run42\n"));   // no facing: ahead is north
        m.here.facingKnown=true;m.here.forward={1,0};   // facing east: 8 ahead is east, 2 to his right is south
        p.run("vehicles.bike",{8,2,1},205);CHECK(m.inbox.take("puppet.debug")==std::optional<std::string>("vehicles.bike 1208.4 -302.6 56.2 run42\n"));
        m.here.facingKnown=false;
        p.run("bosses.replay_here",{36},210);CHECK(m.inbox.take("puppet.debug")==std::optional<std::string>("bosses.replay_here 36 run42\n"));
        p.run("bosses.replay_here",{43},220);CHECK(m.inbox.take("puppet.debug")==std::optional<std::string>("bosses.replay_here 42 run42\n"));   // clamped
        auto replay=parseScripted("run bosses.replay_here 31 run42\n","run42");CHECK(replay.kind==Scripted::Kind::Run&&replay.id=="bosses.replay_here");}
    {   // The open-world spawners (spawners.h): each action posts a command line the spawner parser takes, with the porter's
        // place for the relative ones; refused without a known place.
        Mod m;Panel p(cats,m.hooks(),m.screen(),m.log());p.open(0);
        auto take=[&]{auto line=m.inbox.take("puppet.cargo");return line?spawners::parse(*line,"run42"):std::nullopt;};
        p.run("bosses.catcherahead",{60,8},10);auto c=take();CHECK(c&&c->verb==spawners::Verb::CatcherAt&&c->hasAt&&std::fabs(c->at[0]-1260.4)<1e-6&&std::fabs(c->at[1]+300.6)<1e-6&&c->type==8);
        p.run("bosses.catchermove",{100,1},20);c=take();CHECK(c&&c->verb==spawners::Verb::CatcherAtMove&&std::fabs(c->at[0]-1300.4)<1e-6&&c->type==1);
        p.run("bosses.catcherat",{},30);c=take();CHECK(c&&c->verb==spawners::Verb::CatcherAt&&c->type==8);
        p.run("bosses.catcheratback",{},40);c=take();CHECK(c&&c->verb==spawners::Verb::CatcherAtEnd&&c->mode==1);
        p.run("bosses.catcheratoff",{},50);c=take();CHECK(c&&c->mode==4);
        p.run("bosses.catcheratbackclean",{},52);c=take();CHECK(c&&c->verb==spawners::Verb::CatcherAtEnd&&c->mode==101);
        p.run("bosses.catcheratoffclean",{},53);c=take();CHECK(c&&c->mode==104);
        p.run("bosses.catcheratread",{},55);c=take();CHECK(c&&c->verb==spawners::Verb::CatcherAtEnd&&c->mode==0);
        p.run("bosses.multiboss",{},5501);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("multiboss run42\n"));
        p.run("bosses.arenaloadtitanpool",{},5502);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("arenaload titan template pool 2 run42\n"));
        p.run("bosses.arenaunloadwhale",{},5503);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("arenaunload whale run42\n"));
        p.run("bosses.arenaplantitan",{},56);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("arenaplan titan run42\n"));
        p.run("bosses.arenaplanwhale",{},57);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("arenaplan whale run42\n"));
        p.run("bosses.arenascenetitan",{},58);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("arenascene titan run42\n"));
        p.run("bosses.arenascenewhale",{},59);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("arenascene whale run42\n"));
        p.run("bosses.arenaloadtitan",{},60);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("arenaload titan run42\n"));
        p.run("bosses.arenaloadwhale",{},61);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("arenaload whale run42\n"));
        p.run("bosses.arenaloadtitantemplate",{},66);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("arenaload titan template run42\n"));
        p.run("bosses.arenaloadwhaletemplate",{},67);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("arenaload whale template run42\n"));
        p.run("bosses.arenaloadtitanscene",{0},64);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("arenaload titan scene 0 run42\n"));
        p.run("bosses.arenaloadwhalescene",{2},65);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("arenaload whale scene 2 run42\n"));
        p.run("bosses.arenaloaded",{},62);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("arenaloaded run42\n"));
        p.run("bosses.arenaunload",{},63);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("arenaunload run42\n"));

        p.run("enemies.humaninv",{},56);c=take();CHECK(c&&c->verb==spawners::Verb::HumanInv);
        p.run("enemies.higgsinv",{},70);c=take();CHECK(c&&c->verb==spawners::Verb::HiggsInv);
        p.run("enemies.higgskeep",{},71);c=take();CHECK(c&&c->verb==spawners::Verb::HiggsKeep);
        p.run("enemies.higgskept",{},72);c=take();CHECK(c&&c->verb==spawners::Verb::HiggsKept);
        p.run("enemies.higgsrestore",{},73);c=take();CHECK(c&&c->verb==spawners::Verb::HiggsRestore);
        p.run("enemies.higgsat",{10,20,30,1},74);c=take();CHECK(c&&c->verb==spawners::Verb::HiggsAt&&c->mode==1&&c->at[2]==30);
        p.run("enemies.higgsrelease",{},75);c=take();CHECK(c&&c->verb==spawners::Verb::HiggsRelease);
        p.run("enemies.higgsdrop",{},76);c=take();CHECK(c&&c->verb==spawners::Verb::HiggsDrop);
        p.run("enemies.warriorat",{1,100,200,300},57);c=take();CHECK(c&&c->verb==spawners::Verb::WarriorAt&&c->count==1&&c->at[0]==100);
        p.run("enemies.warriorrelease",{},58);c=take();CHECK(c&&c->verb==spawners::Verb::WarriorRelease);
        p.run("enemies.warriorkeep",{},59);c=take();CHECK(c&&c->verb==spawners::Verb::WarriorKeep&&!c->address);
        p.run("enemies.warriorkept",{},60);c=take();CHECK(c&&c->verb==spawners::Verb::WarriorKept);
        p.run("enemies.warriorrestore",{},61);c=take();CHECK(c&&c->verb==spawners::Verb::WarriorRestore);
        p.run("enemies.warriordrop",{},62);c=take();CHECK(c&&c->verb==spawners::Verb::WarriorDrop);
        p.run("enemies.warriorbody",{},63);c=take();CHECK(c&&c->verb==spawners::Verb::WarriorBody);
        p.run("enemies.mulereinforce",{3},60);c=take();CHECK(c&&c->verb==spawners::Verb::MuleReinforce&&c->count==3&&!c->hasAt);
        p.run("enemies.mulereinforcehere",{2,40},70);c=take();CHECK(c&&c->count==2&&c->hasAt&&std::fabs(c->at[0]-1240.4)<1e-6);
        p.run("enemies.mulerelease",{},80);c=take();CHECK(c&&c->verb==spawners::Verb::MuleRelease&&c->mode==0);
        p.run("enemies.muleexpire",{},90);c=take();CHECK(c&&c->mode==1);
        {   // The spawn registry's front door: kind by number, N of it 20 m ahead, the behaviour; its census and despawn.
            p.run("enemies.spawn",{int64_t(spawnkinds::indexOf("titan")),6,0},91);auto line=m.inbox.take("puppet.cargo");
            auto r=line?spawnreg::parse(line->substr(0,line->size()-1),"run42"):std::nullopt;
            CHECK(r&&r->verb==spawnreg::Verb::Spawn&&r->placement.kind=="titan"&&r->placement.count==6&&r->placement.behaviour==spawnkinds::Behaviour::Hold);
            p.run("enemies.spawned",{},92);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("spawned run42\n"));
            p.run("enemies.despawnall",{},93);CHECK(m.inbox.take("puppet.cargo")==std::optional<std::string>("despawn all run42\n"));}
        m.here.hereKnown=false;CHECK(p.run("bosses.catchermove",{60,8},100).rfind("refused",0)==0&&!m.inbox.size());}
    {   // Refusals: an action that is not there yet, and a command whose handler does not run here, post nothing.
        Mod m;m.off["puppet.cargo"]="puppet_probe is off";Panel p(cats,m.hooks(),m.screen(),m.log());p.open(0);
        auto line=p.run("enemies.alarm",{},10);CHECK(line.find("not yet")!=std::string::npos&&!m.inbox.size());
        line=p.run("bosses.start",{},20);CHECK(line.find("not yet")!=std::string::npos&&!m.inbox.size());
        line=p.run("world.rain",{30},30);CHECK(line.find("off here (puppet_probe is off)")!=std::string::npos&&!m.inbox.size());
        line=p.run("players.crowd",{4},40);CHECK(line=="-> puppet.double crowd 4"&&m.inbox.size()==1);
        line=p.run("no.such",{},50);CHECK(line.find("no such action")!=std::string::npos);
        CHECK(p.refused()==4&&p.runs()==1);
        p.run("world.rain",{},60);p.tick(true,60);CHECK(has(m.drawn,u"(off here)")&&has(m.drawn,u"Off here: puppet_probe is off"));
        p.run("enemies.alarm",{},70);p.tick(true,70);CHECK(has(m.drawn,u"(not yet)")&&has(m.drawn,u"Not yet: only every calm camp at once"));
        // Enter on a not-yet action with numbers does not open them.
        p.run("vehicles.charge",{},80);p.key(Nav::Enter,90);CHECK(p.level()==1&&m.inbox.size()==1);}
    {   // Toggles switch the mod's own switch; Press closes the menu and hands the key to the mod.
        Mod m;Panel p(cats,m.hooks(),m.screen(),m.log());p.open(0);
        p.run("group.blood",{},10);CHECK(blood&&!m.inbox.size());p.tick(true,10);CHECK(has(m.drawn,u"Test mode: unlimited blood: ON"));
        p.run("group.blood",{},20);CHECK(!blood);
        p.run("group.roster",{},30);CHECK(!p.isOpen()&&m.pressed.size()==1&&m.pressed[0].first==0x4f&&m.pressed[0].second==3000);}
    {   // The log: what ran, and the mod's lines for a while after it; the status line is refreshed at most once a second.
        Mod m;Panel p(cats,m.hooks(),m.screen(),m.log());p.open(0);p.tick(true,0);
        p.heard("RIDE goto done\n",0);CHECK(p.history().empty());           // nothing ran yet
        p.run("move.goto",{1,2,3},1000);p.heard("RIDE goto done\n",1500);p.heard("DEBUGMENU x\n",1500);p.heard("late\n",1000+EchoMs);
        CHECK(p.history().size()==2&&p.history()[0]=="-> puppet.ride goto 1 2 3"&&p.history()[1]=="  RIDE goto done");
        p.tick(true,1500);CHECK(has(m.drawn,u"RIDE goto done")&&has(m.drawn,u"x 1200 y -300"));
        m.status="x 1 y 2";const unsigned shows=m.shows;p.tick(true,1500+StatusMs-1);CHECK(m.shows==shows);p.tick(true,1500+StatusMs);CHECK(m.shows==shows+1&&has(m.drawn,u"x 1 y 2"));
        p.tick(true,1500+3*StatusMs);CHECK(m.shows==shows+1);   // nothing changed: not drawn again
        m.hud=false;p.key(Nav::Down,9000);p.tick(true,9000);CHECK(m.shows==shows+1);m.hud=true;p.tick(true,9100);CHECK(m.shows==shows+2);   // the HUD was not ready: drawn on the next tick
        for(int i=0;i<60;++i){p.note("n"+std::to_string(i));}CHECK(p.history().size()==LogKept);}
    {   // The pad: edges only; the chord opens once; and the lab's scripted keys.
        auto k=padKeys(0,PadDown|PadA);CHECK(k.size()==2&&k[0]==Nav::Down&&k[1]==Nav::Enter);
        CHECK(padKeys(PadDown,PadDown).empty()&&padKeys(PadB,PadB|PadLB).size()==1);
        CHECK(padChord(PadLeftStick,PadOpen)&&!padChord(PadOpen,PadOpen)&&!padChord(0,PadLeftStick));
        auto s=parseScripted("run world.rain 120 run42\n","run42");CHECK(s.kind==Scripted::Kind::Run&&s.id=="world.rain"&&s.values==std::vector<int64_t>{120});
        s=parseScripted("run move.by -5 0 2 run42\n","run42");CHECK(s.kind==Scripted::Kind::Run&&s.values==std::vector<int64_t>({-5,0,2}));
        CHECK(parseScripted("key down run42\n","run42").kind==Scripted::Kind::Key&&parseScripted("key down run42\n","run42").key==Nav::Down);
        CHECK(parseScripted("open run42\n","run42").kind==Scripted::Kind::Open&&parseScripted("close run42\n","run42").kind==Scripted::Kind::Close);
        CHECK(parseScripted("open run41\n","run42").kind==Scripted::Kind::None&&parseScripted("key sideways run42\n","run42").kind==Scripted::Kind::None);
        CHECK(parseScripted("run ../x run42\n","run42").kind==Scripted::Kind::None&&parseScripted("run a.b 1x run42\n","run42").kind==Scripted::Kind::None);
        CHECK(wide("a\x01" "b\nc\xc3\xa9")==u"ab\ncé");}
    {   // Teleport by metres keeps the asked height: lifted more than 2.5 m above it, near it, he is put back at it (the
        // ground placement itself only moves him 2 m); lower, a little higher, or far off (he walked on) is left alone.
        const std::array<double,3> asked{100,200,50};
        CHECK(join::liftedOff(asked,{100,200,69.3})&&join::liftedOff(asked,{101,201,53}));
        CHECK(!join::liftedOff(asked,{100,200,52})&&!join::liftedOff(asked,{100,200,40})&&!join::liftedOff(asked,{104,200,60}));}
}
// The mod's dialogue is put up without pausing the game (dialog::show): the page opens with PauseGame 0, after the record
// is in the dialogue, and the opened fact is set; nothing is called when the menu resource has no page.
static void showChecks(){
    std::map<uint64_t,uint64_t> mem;std::vector<std::string> calls;uint64_t page=0,paused=9;
    dialog::Game g;
    g.read=[&](uint64_t at,void* out,size_t n){auto i=mem.find(at);if(i==mem.end()||n!=8)return false;std::memcpy(out,&i->second,8);return true;};
    g.write=[&](uint64_t at,const void* p,size_t n){uint64_t v=0;std::memcpy(&v,p,n);mem[at]=v;calls.push_back("write "+std::to_string(at)+"="+std::to_string(v));};
    g.copyRecord=[&](uint64_t at,const void* r){calls.push_back("copy "+std::to_string(at)+(r?"":" null"));};
    g.resource=[&](uint64_t hub){calls.push_back("resource "+std::to_string(hub));return uint64_t(5000);};
    g.openPage=[&](uint64_t hub,uint64_t d,uint64_t p,uint8_t pause){page=p;paused=pause;calls.push_back("open "+std::to_string(hub)+" "+std::to_string(d));};
    g.factContext=[&]{return uint64_t(77);};
    g.setFact=[&](uint64_t f,uint8_t on,uint64_t ctx){calls.push_back("fact "+std::to_string(f)+" "+std::to_string(on)+" "+std::to_string(ctx));};
    mem[5000+dialog::PageDialog]=0x600;mem[5000+dialog::FactOpened]=0x700;
    const uint8_t record[0x48]{};dialog::show(g,100,2000,record);
    CHECK(paused==0&&page==0x600);
    const std::vector<std::string> want={"write 2032=1","write 2136=0","copy 2048","resource 100","open 100 2000","fact 1792 1 77"};
    CHECK(calls==want);
    calls.clear();mem.erase(5000+dialog::PageDialog);paused=9;dialog::show(g,100,2000,record);CHECK(paused==9&&calls.size()==4);
}
// The player's controls while the dialogue is up (dialog::Hold): locked when it opens, and given back only after it has
// closed and the key that answered it is up for SettleMs (the game opens its pause menu on an Esc released after the
// page has gone; live 2026-12-07 the F3 menu's Esc did so).
static void holdChecks(){
    unsigned takes=0,gives=0;bool controller=true;
    dialog::Lock l;l.take=[&]{if(!controller)return false;++takes;return true;};l.give=[&]{++gives;};
    {   // Esc tapped: the dialogue closes on the press, the key comes up 120 ms later.
        dialog::Hold h(l);h.opened();CHECK(h.locked()&&takes==1);
        h.tick(true,false,1000);h.tick(true,true,1100);CHECK(h.locked());
        h.tick(false,true,1110);h.tick(false,true,1200);CHECK(h.locked()&&gives==0);   // closed, Esc still down
        h.tick(false,false,1230);h.tick(false,false,1230+dialog::Hold::SettleMs-1);CHECK(h.locked()&&gives==0);
        h.tick(false,false,1230+dialog::Hold::SettleMs);CHECK(!h.locked()&&gives==1);
        h.tick(false,false,9000);CHECK(gives==1);}
    takes=gives=0;
    {   // Esc held long after the close: still locked until it is up and settled.
        dialog::Hold h(l);h.opened();h.tick(false,true,2000);
        for(uint64_t t=2000;t<3500;t+=50)h.tick(false,true,t);
        CHECK(h.locked()&&gives==0);
        h.tick(false,false,3500);h.tick(false,false,3500+dialog::Hold::SettleMs);CHECK(!h.locked()&&gives==1);}
    takes=gives=0;
    {   // A dialogue answered and put up again at once (the F3 menu's Switch): one lock throughout, one give at the end.
        dialog::Hold h(l);h.opened();h.tick(true,false,0);h.tick(false,true,100);h.opened();h.tick(true,false,120);
        h.tick(true,false,900);CHECK(h.locked()&&takes==1&&gives==0);
        h.tick(false,false,1000);h.tick(false,false,1000+dialog::Hold::SettleMs);CHECK(!h.locked()&&takes==1&&gives==1);
        h.opened();CHECK(h.locked()&&takes==2);h.release();CHECK(!h.locked()&&gives==2);h.release();CHECK(gives==2);}
    takes=gives=0;
    {   // A key that never reads up: given back MaxHeldMs after the close.
        dialog::Hold h(l);h.opened();h.tick(false,true,5000);h.tick(false,true,5000+dialog::Hold::MaxHeldMs-1);CHECK(h.locked());
        h.tick(false,true,5000+dialog::Hold::MaxHeldMs);CHECK(!h.locked()&&gives==1);}
    takes=gives=0;controller=false;
    {   // No controller to lock: the dialogue still opens, nothing is given back.
        dialog::Hold h(l);h.opened();CHECK(!h.locked());h.tick(false,false,0);h.tick(false,false,9000);h.release();CHECK(takes==0&&gives==0);}
}
int main(){
    showChecks();holdChecks();
    CHECK(dialog::setting(1)==0&&dialog::setting(2)==3&&dialog::setting(3)==4&&dialog::setting(0)==0xff&&dialog::setting(4)==0xff);
    CHECK(dialog::rowOf(1,1)==0&&dialog::rowOf(1,4)==dialog::Dismissed&&dialog::rowOf(2,2)==0&&dialog::rowOf(2,3)==1&&dialog::rowOf(2,4)==dialog::Dismissed);
    CHECK(dialog::rowOf(3,2)==0&&dialog::rowOf(3,3)==1&&dialog::rowOf(3,4)==2&&dialog::rowOf(3,1)==dialog::Dismissed&&dialog::rowOf(3,9)==dialog::Dismissed);
    bool a=true,b=false;std::vector<Item> items={{u"Stamina",&a},{u"Blood",&b}};
    {   auto t=body(items,1);CHECK(has(t,u"   Stamina: ON")&&has(t,u"\n> Blood: OFF"));}
    {   // Opens on the key, once, with the three rows; nothing changes until an answer.
        Game g;Menu m(g.api(),items,[](const std::string&){});m.tick(false,true,0);CHECK(!g.opens);
        m.tick(true,true,10);CHECK(g.opens==1&&m.open()&&g.last.rows.size()==3&&g.last.start==RowSwitch&&has(g.last.body,u"> Stamina: ON"));
        m.tick(true,true,20);m.tick(false,true,30);CHECK(g.opens==1&&a&&!b);
        // Switch: applied, and the dialogue comes back with the new state, on the same row.
        g.answer=RowSwitch;m.tick(false,true,40);CHECK(!a&&!m.open()&&m.switches()==1);
        m.tick(false,true,50);CHECK(g.opens==2&&m.open()&&has(g.last.body,u"> Stamina: OFF")&&g.last.start==RowSwitch);
        // Next: the other switch is selected, the cursor stays on Next; it wraps round.
        g.answer=RowNext;m.tick(false,true,60);m.tick(false,true,70);CHECK(m.selected()==1&&g.opens==3&&g.last.start==RowNext&&has(g.last.body,u"> Blood: OFF"));
        g.answer=RowSwitch;m.tick(false,true,80);m.tick(false,true,90);CHECK(b&&!a&&has(g.last.body,u"> Blood: ON"));
        g.answer=RowNext;m.tick(false,true,100);m.tick(false,true,110);CHECK(m.selected()==0);
        // Close, and backing out: gone, nothing changed, and it stays gone until the key.
        g.answer=RowClose;m.tick(false,true,120);m.tick(false,true,130);CHECK(!m.open()&&g.opens==5&&b&&!a);
        m.tick(true,true,140);CHECK(g.opens==6);g.answer=dialog::Dismissed;m.tick(false,true,150);m.tick(false,true,160);CHECK(!m.open()&&g.opens==6&&b&&!a);a=true;b=false;}
    {   // Not in a game event, not over another menu, and a refusal leaves it closed.
        Game g;Menu m(g.api(),items,[](const std::string&){});m.tick(true,false,0);CHECK(!g.opens);
        g.free=false;m.tick(true,true,10);CHECK(!g.opens);g.free=true;g.refuse=true;m.tick(true,true,20);CHECK(!m.open());g.refuse=false;m.tick(true,true,30);CHECK(g.opens==1);}
    {   // Reopening waits for the game, and gives up rather than popping up later.
        Game g;Menu m(g.api(),items,[](const std::string&){});m.tick(true,true,0);g.answer=RowNext;g.free=false;m.tick(false,true,10);
        m.tick(false,true,10+ReopenMs-1);CHECK(g.opens==1);m.tick(false,true,10+ReopenMs);g.free=true;m.tick(false,true,10+ReopenMs+1);CHECK(g.opens==1&&!m.open());}
    {   // The game takes the dialogue away without an answer: the menu is closed, and only after it was seen up.
        Game g;Menu m(g.api(),items,[](const std::string&){});m.tick(true,true,0);g.up=false;m.tick(false,true,10);CHECK(m.open());
        g.up=true;m.tick(false,true,20);g.up=false;m.tick(false,true,30);CHECK(!m.open());m.tick(true,true,40);CHECK(g.opens==2);}
    panelChecks();
    if(!failures)std::puts("debug menu checks passed");
    return failures?1:0;
}
