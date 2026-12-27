// Game-free oracle for playflow.{h,cpp}: what "Host a game" starts (and the migration of the earlier check box), which save a
// join uses, the words of the Play page and the playthrough list, and what the host shares, against the real playthrough store
// in a temporary tree and the real server code in this process. MUTANT_PLAYFLOW_* builds of playflow.cpp must fail here.
#include "playflow.h"
#include "saves_vectors.h"
#include "../world/front.h"
#include <cctype>
#include <cstdio>
#include <fstream>
#include <random>
#include <unistd.h>
#include "../common/test_support.h"
namespace fs=std::filesystem;
namespace pf=launcher::playflow;
namespace pt=launcher::playthroughs;
namespace sv=launcher::saves;
namespace ss=launcher::storysave;
namespace strand=launcher::strand;
namespace wire=world::storysave;
namespace id=world::identity;
#define VEC(v) std::string(v,sizeof(v)-1)
static std::string pct(const std::string& s){std::string o;char b[4];for(unsigned char c:s){if(isalnum(c)||c=='-'||c=='.'||c==':')o+=char(c);else{std::snprintf(b,sizeof b,"%%%02X",c);o+=b;}}return o;}
// A checkpoint with the header the game writes; `tag` makes the bytes distinct.
static std::string mk(const std::string& title,const std::string& detail,unsigned long long ticks,int tag=0){
    std::string a=VEC(VectorA);size_t meta=std::stoul(a.substr(0,8)),picture=std::stoul(a.substr(8,8));
    std::string block=a.substr(24+meta+picture),pic=a.substr(24+meta,picture);
    std::mt19937 r(unsigned(tag)*7919u+1);for(int i=0;i<tag%50+1;++i)block+=char(r());
    std::string m="[Slot]\r\nTitle                           = "+pct(title)+"\r\nSubTitle                        = DEATH STRANDING DIRECTOR'S CUT - Manual save\r\n"
                  "Detail                          = "+pct(detail)+"\r\nUserParam                       = #004356D3\r\nModificationTime                = "+std::to_string(ticks)+"\r\n";
    std::string out;for(size_t v:{m.size(),pic.size(),block.size()}){auto t=std::to_string(v);t.resize(8,'\0');out+=t;}
    return out+m+pic+block;
}
static const unsigned long long Ticks=63929688374000000ull;
static std::string save(int hours,int tag,const char* place="Lake Knot City"){
    char t[64];std::snprintf(t,sizeof t,"Order In Progress: No. %d \"Delivery\" - %d:05:09",tag,hours);
    return mk(t,std::string("First line\n")+place,Ticks,tag);
}
static bool banned(const std::string& s){   // the words STYLE.md keeps out of player text
    std::string l;for(char c:s)l+=char(std::tolower(static_cast<unsigned char>(c)));
    for(auto w:{"checkpoint","fingerprint","opaque"}){if(l.find(w)!=std::string::npos)return true;}
    return false;}

// ---- the host settings and their migration ----
static void settings() {
    using pf::Story;
    auto h=pf::hostSettings("");CHECK(h.story==Story::Shared);                                          // a fresh install: the shared story
    // the shared story is the default of a launcher that was never started; one that was used keeps each our own
    CHECK(pf::hostSettings("[launcher]\nplayer_id=12\ngroup=1\n").story==Story::Own&&pf::hostSettings("[launcher]\nplayer_id=12\nhost_story=shared\n").story==Story::Shared&&pf::hostSettings("[launcher]\nhost_story=own\n").story==Story::Own);
    // the play time shown is the newest save's own, not the most of all the saves
    {launcher::playthroughs::Summary s;s.known=true;s.title="Order In Progress - 02:55:57";s.place="A place";s.playSeconds=11177;auto t=pf::saveLines(s,0);CHECK(t.find("3:06")==std::string::npos&&t.find("2:55")!=std::string::npos);}
    // The two-player lobby is retired: an earlier launcher.ini that chose it (or wrote group=0) is read as any other, and
    // the settings written never name it.
    for(auto old:{"legacy_lobby=1\n","legacy_lobby=0\ngroup=0\n","group=0\n","legacy_lobby=maybe\n"}){
        auto a=pf::hostSettings(std::string("[launcher]\nplayer_id=12\n")+old),b=pf::hostSettings("[launcher]\nplayer_id=12\n");
        CHECK(a.story==b.story&&a.story==Story::Own);}
    CHECK(pf::hostSettings("[launcher]\nlegacy_lobby=1\nhost_story=shared\n").story==Story::Shared);   // and lands on the group server with its story
    CHECK(pf::hostSettings("[launcher]\nhost_story=shared\n").story==Story::Shared&&pf::hostSettings("[launcher]\nhost_story=odd\n").story==Story::Own);
    CHECK(pf::hostSettings("[other]\nhost_story=shared\n[launcher]\nplayer_id=1\n").story==Story::Own);            // another section's key is not the player's
    // More to play (the server's rule open_play): turned on for a server that has it off, taken back only where this launcher turned it on.
    {pf::HostSettings on;on.world=true;pf::HostSettings off,taken;taken.worldWasSet=true;using L=std::vector<std::string>;
     CHECK(pf::worldRules(on,"off","everyone")==L{"open_play=on"}&&pf::worldRules(on,"on","everyone").empty()&&pf::worldRules(on,"","everyone").empty()&&(pf::worldRules(on,"off","nobody")==L{"open_play=on","jobs=everyone"}));
     CHECK(pf::worldRules(off,"on","everyone").empty()&&pf::worldRules(taken,"on","everyone")==L{"open_play=off"}&&pf::worldRules(taken,"off","everyone").empty());
     std::string ini="[launcher]\n";for(auto& kv:pf::hostPairs(on))ini+=kv.first+"="+kv.second+"\n";CHECK(pf::hostSettings(ini).world&&!pf::hostSettings(ini).worldWasSet&&!pf::hostSettings("").world);}
    for(auto s:{Story::Own,Story::Shared}){   // what is written is what is read
        std::string ini="[launcher]\n";for(auto& kv:pf::hostPairs({s}))ini+=kv.first+"="+kv.second+"\n";
        CHECK(pf::hostPairs({s}).size()==3&&ini.find("legacy")==std::string::npos);
        auto back=pf::hostSettings(ini);CHECK(back.story==s);}
    CHECK(std::string(pf::hostLabel(Story::Shared))=="Shared story"&&std::string(pf::hostLabel(Story::Own))=="Each our own story");
    for(auto s:{Story::Own,Story::Shared}){
        auto d=pf::hostDescription(s);CHECK(!d.empty()&&!banned(d)&&!banned(pf::hostLabel(s))&&!banned(pf::primaryLabel(s)));
        CHECK(std::string(pf::hostLabel(s)).find("legacy")==std::string::npos&&d.find("lobby")==std::string::npos&&pf::primaryLabel(s).find("lobby")==std::string::npos);}
    CHECK(pf::hostDescription(Story::Shared).find("your save")!=std::string::npos&&pf::hostDescription(Story::Own).find("own saves")!=std::string::npos);
    CHECK(pf::primaryLabel(Story::Shared)!=pf::primaryLabel(Story::Own));
}

// ---- words ----
static void words() {
    CHECK(pf::playTime(0)=="0:00:00"&&pf::playTime(27*60+51)=="0:27:51"&&pf::playTime(28*3600+51*60+39)=="28:51:39"&&pf::playTime(-1).empty());
    CHECK(pf::dateText(1800000000)=="2027-01-15 08:00"&&pf::dateText(1800000000,3600)=="2027-01-15 09:00"&&pf::dateText(1800000000,-9*3600)=="2027-01-14 23:00"&&pf::dateText(0).empty());
    CHECK(pf::dateText(951782400)=="2000-02-29 00:00");   // a leap day
    pt::Playthrough p;p.name="My co-op story";pt::Summary s;
    CHECK(pf::playingLine(p,s)=="Playing: My co-op story - no save yet");
    s.known=true;s.place="Lake Knot City";s.playSeconds=27*60+51;
    CHECK(pf::playingLine(p,s)=="Playing: My co-op story - Lake Knot City, 0:27:51");
    s.place.clear();CHECK(pf::playingLine(p,s)=="Playing: My co-op story - 0:27:51");
    s.place="Mountain Knot City";s.playSeconds=-1;CHECK(pf::playingLine(p,s)=="Playing: My co-op story - Mountain Knot City");
    s.known=true;s.place.clear();s.title="Order 7";CHECK(pf::playingLine(p,s)=="Playing: My co-op story - Order 7");
    s={};s.known=true;s.place="Lake Knot City";s.playSeconds=100;s.savedAt=1800000000;
    p.kind=pt::Kind::Shared;p.serverId="abcdef12";p.lastPlayed=1800000000;
    auto row=pf::listRow(p,s,true);
    CHECK(row.find("My co-op story (playing now)")==0&&row.find("shared story")!=std::string::npos&&row.find("Lake Knot City, 0:01:40")!=std::string::npos&&row.find("last played 2027-01-15 08:00")!=std::string::npos);
    auto other=pf::listRow(p,{},false);CHECK(other.find("playing now")==std::string::npos&&other.find("no save yet")!=std::string::npos);
    p.lastPlayed=0;CHECK(pf::listRow(p,s,false).find("not played yet")!=std::string::npos);
    p.kind=pt::Kind::Own;CHECK(pf::listRow(p,s,false).find("own story")!=std::string::npos);
    auto detail=pf::detailText(p,s,true,3);CHECK(detail.find("You are playing it now")!=std::string::npos&&detail.find("host decides")==std::string::npos&&detail.find("History: 3 earlier save sets are kept")!=std::string::npos&&detail.find("Lake Knot City")!=std::string::npos);
    p.kind=pt::Kind::Shared;p.start=pt::Start::HostAlways;p.hostFingerprint="x";
    detail=pf::detailText(p,s,false,1);CHECK(detail.find("took the host's save")!=std::string::npos&&detail.find("then the host decides")!=std::string::npos&&detail.find("History: 1 earlier save set is kept")!=std::string::npos);
    for(auto st:pf::startChoices())CHECK(!pf::startText(st).empty()&&!banned(pf::startText(st)));
    CHECK(pf::startChoices().size()==4&&pf::startText(pt::Start::Mine)=="My own save always");
    CHECK(pf::saveLines({})=="No save yet."&&pf::saveLines(s).find("Play time 0:01:40, saved 2027-01-15 08:00")!=std::string::npos);
    CHECK(!banned(detail)&&!banned(row)&&!banned(pf::saveLines(s)));
    CHECK(pf::serverStoryName("","3fa9c2d4e5",{})=="Server 3fa9c2"&&pf::serverStoryName("Anna's server","3fa9c2d4e5",{})=="Anna's server");
    CHECK(pf::serverStoryName("Anna's server","3fa9c2d4e5",{"My co-op story","anna's SERVER"})=="Anna's server (3fa9c2)");   // the id only when the name is used
    CHECK(pf::serverStoryName("<b>Hi</b>\x01 & \"you\"","aaaaaabbbb",{})=="bHi/b  you"||pf::serverStoryName("<b>Hi</b>\x01 & \"you\"","aaaaaabbbb",{})=="bHi/b you");
    {auto n=pf::serverStoryName(std::string(30,'a')+"\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9","aaaaaabbbb",{});
     CHECK(n.size()==40);}
    {auto n=pf::serverStoryName(std::string(39,'a')+"\xc3\xa9","aaaaaabbbb",{});CHECK(n==std::string(39,'a'));}   // never half a character   // cut on a character
    CHECK(pf::serverStoryName("\x01\x02 <>","aaaaaabbbb",{})=="Server aaaaaa");
    CHECK(pf::groupHash(7,"").size()==32&&pf::groupHash(7,"")!=pf::groupHash(8,"")&&pf::groupHash(7,"")==pf::groupHash(7,"")&&pf::groupHash(7,"x")!=pf::groupHash(7,""));
}

template<class F> static bool throws_(F f){try{f();}catch(const std::exception&){return true;}return false;}
static pf::JoinTarget T(const std::string& id,const std::string& hash="hash-one",const std::string& name=""){return {id,name,hash,1001,{}};}
// ---- the store and the start blocker ----
struct Tree {
    fs::path data;int64_t time=1800000000;int counter=0;bool running=false;
    explicit Tree(const std::string& name){data=fs::temp_directory_path()/("openstrand-pf-"+std::to_string(getpid())+"-"+name);fs::remove_all(data);fs::create_directories(data);}
    ~Tree(){std::error_code ec;fs::remove_all(data,ec);}
    fs::path account() const{return data/"redirect-data"/"local"/"kojimaproductions"/"deathstrandingdc"/"1001";}
    pt::Config cfg(){pt::Config c;c.data=data;c.gameRunning=[this]{return running;};c.clock=[this]{return time+=7;};
        c.newId=[this]{char b[32];std::snprintf(b,sizeof b,"p-%012x",unsigned(++counter));return std::string(b);};return c;}
};
static void blocker() {
    Tree t("blocker");testsup::write_file(t.account()/"manualsave0"/"checkpoint.dat",save(10,1));
    {pt::Store s(t.cfg());s.open();CHECK(s.ok()&&pf::startBlocker(s).empty());}
    {pt::Store s(t.cfg());CHECK(!pf::startBlocker(s).empty());}                       // never opened
    testsup::write_file(t.data/"playthroughs"/"index.json","{not json");
    pt::Store bad(t.cfg());bad.open();auto why=pf::startBlocker(bad);
    CHECK(!bad.ok()&&why.find(bad.error())!=std::string::npos&&why.find("not started")!=std::string::npos&&!banned(why));
    pf::Plan plan;plan.serverStory=true;plan.act=pf::Plan::Take;bool fetched=false;
    auto j=pf::enactJoin(bad,plan,pf::Answer::Take,T("abcdef12"),pf::Spoof::None,[&](std::string&,std::string&){fetched=true;return true;});
    CHECK(!j.start&&!fetched&&j.status==why);                                          // nothing downloaded, nothing started
}

// ---- joining ----
static pf::Looked looked(int64_t generation,const std::string& title,int64_t created=1799990000){
    pf::Looked l;l.ok=true;l.meta.generation=generation;l.meta.size=generation?1000:0;l.meta.title=title;l.meta.created=created;l.next=generation+1;return l;}
static void rules_and_plans() {
    strand::Policy p;p.settings.push_back({"story_save","on","on","x"});p.settings.push_back({"story_start","host_always","players","x"});
    auto r=pf::rulesOf(p);CHECK(r.storySave=="on"&&r.storyStart=="host_always");
    strand::Policy none;auto d=pf::rulesOf(none);CHECK(d.storySave.empty()&&d.storyStart=="players");   // an older server: no story rules
    pf::Rules open{"on","players"};bool decides=true;
    CHECK(pf::effectiveStart(open,pt::Start::Ask,&decides)==pt::Start::Ask&&!decides);
    CHECK(pf::effectiveStart({"on","host_first"},pt::Start::Mine,&decides)==pt::Start::HostFirst&&decides);
    CHECK(pf::effectiveStart({"on","mine"},pt::Start::HostAlways,&decides)==pt::Start::Mine&&decides);
    CHECK(pf::effectiveStart({"on","nonsense"},pt::Start::Ask,&decides)==pt::Start::Ask&&!decides);   // a rule this version does not know
    CHECK(!pf::offerOf(looked(0,"")).present&&!pf::offerOf(pf::Looked{}).present);
    auto o=pf::offerOf(looked(2,"Order No. 7 - 10:05:09"));CHECK(o.present&&o.host.known&&o.host.playSeconds==10*3600+5*60+9&&o.host.savedAt==1799990000);
    pt::Summary none_,mine;mine.known=true;mine.playSeconds=20*3600;
    auto host=looked(2,"Order - 10:00:00");
    // the host's save the first time, with no save of mine in the server's playthrough
    auto plan=pf::planJoin(open,pt::Start::HostFirst,false,none_,"",host);
    CHECK(plan.act==pf::Plan::Take&&plan.serverStory&&!plan.hostDecides&&plan.note.empty());
    // the rule off: nothing is taken and nothing is said
    plan=pf::planJoin({"off","players"},pt::Start::HostFirst,false,none_,"",host);CHECK(plan.act==pf::Plan::Mine&&!plan.serverStory&&plan.note.empty());
    plan=pf::planJoin({"","players"},pt::Start::HostFirst,false,none_,"",host);CHECK(plan.act==pf::Plan::Mine&&!plan.serverStory);
    // no save on the server yet: nothing to take, nothing to say
    plan=pf::planJoin(open,pt::Start::HostFirst,false,none_,"",looked(0,""));CHECK(plan.act==pf::Plan::Mine&&!plan.serverStory&&plan.note.empty());
    // a failed look: your own save, said plainly
    pf::Looked failed;failed.why="timed out";plan=pf::planJoin(open,pt::Start::HostAlways,false,none_,"",failed);
    CHECK(plan.act==pf::Plan::Mine&&!plan.serverStory&&plan.note.find("timed out")!=std::string::npos&&plan.note.find("own save")!=std::string::npos);
    // already taken once: mine, in the server's playthrough
    plan=pf::planJoin(open,pt::Start::HostFirst,true,mine,"aa-1",host);CHECK(plan.act==pf::Plan::Mine&&plan.serverStory&&plan.note.empty());
    // the same, and the host is further ahead by now: mine, and the player is told
    {pt::Summary behind;behind.known=true;behind.playSeconds=9*3600;plan=pf::planJoin(open,pt::Start::HostFirst,true,behind,"aa-1",host);
     CHECK(plan.act==pf::Plan::Mine&&plan.note.find("further ahead than you")!=std::string::npos&&plan.note.find("10:00:00")!=std::string::npos&&plan.note.find("Playthroughs")!=std::string::npos&&!banned(plan.note));
     CHECK(pf::planJoin(open,pt::Start::Mine,true,behind,"aa-1",host).note.empty());}
    // mine is further ahead: the player is shown both
    plan=pf::planJoin(open,pt::Start::HostFirst,true,mine,"",host);CHECK(plan.act==pf::Plan::Warn&&plan.serverStory);
    auto text=pf::askText(plan,"Server 3fa9c2");CHECK(text.find("Server 3fa9c2")!=std::string::npos&&text.find("20:00:00")!=std::string::npos&&text.find("10:00:00")!=std::string::npos&&text.find("Undo last host save")!=std::string::npos&&!banned(text));
    // ask, and the player's own choice of mine
    plan=pf::planJoin(open,pt::Start::Ask,false,none_,"",host);CHECK(plan.act==pf::Plan::Ask&&plan.serverStory);
    plan=pf::planJoin(open,pt::Start::Mine,true,mine,"",host);CHECK(plan.act==pf::Plan::Mine&&!plan.serverStory);
    // the host decides over the player's choice
    plan=pf::planJoin({"on","mine"},pt::Start::HostAlways,true,mine,"",host);CHECK(plan.act==pf::Plan::Mine&&!plan.serverStory&&plan.hostDecides);
    plan=pf::planJoin({"on","host_always"},pt::Start::Mine,true,mine,"aa-1",host);CHECK(plan.act==pf::Plan::Take&&plan.hostDecides&&plan.decision.report&&!plan.note.empty());
}
static std::vector<std::string> names(pt::Store& s){std::vector<std::string> v;for(auto& p:s.list())v.push_back(p.name);return v;}
// A New Game together: the host plays the shared story but has no save on the server yet. A first-time joiner joins the group's playthrough
// (empty, the same story the host's first save will be); "each our own story" and "my own always" keep the joiner's own.
static void new_game_together() {
    Tree t("together");const std::string server="abcdef12345";
    testsup::write_file(t.account()/"manualsave0"/"checkpoint.dat",save(28,5,"Capital Knot City"));
    pt::Store s(t.cfg());s.open();CHECK(s.ok());auto first=s.active();
    pf::Rules rules{"on","players"};auto none=looked(0,"");none.hostShared=true;
    auto noFetch=[&](std::string&,std::string&){CHECK(false);return false;};
    auto plan=pf::planJoin(rules,pt::Start::HostFirst,false,{},"",none);
    CHECK(plan.act==pf::Plan::Mine&&plan.newTogether&&plan.serverStory&&!plan.note.empty());
    auto own=none;own.hostShared=false;auto ownPlan=pf::planJoin(rules,pt::Start::HostFirst,false,{},"",own);
    CHECK(!ownPlan.newTogether&&!ownPlan.serverStory);                                                          // "each our own story": the joiner keeps theirs
    CHECK(!pf::planJoin({"on","mine"},pt::Start::HostFirst,false,{},"",none).newTogether);                      // "my own always"
    CHECK(!pf::planJoin({"on","players"},pt::Start::Mine,false,{},"",none).newTogether);
    CHECK(!pf::planJoin({"off","players"},pt::Start::HostFirst,false,{},"",none).newTogether);                  // the server keeps no story save
    CHECK(pf::planJoin({"on","host_always"},pt::Start::Mine,false,{},"",none).newTogether);                     // the host's rule wins over the player's choice
    auto saved=looked(1,"Order In Progress: No. 1 \"A\" - 00:10:00");saved.hostShared=true;
    CHECK(!pf::planJoin(rules,pt::Start::HostFirst,false,{},"",saved).newTogether);                             // the host has a save: the first-time take, as before
    auto j=pf::enactJoin(s,ownPlan,pf::Answer::Take,T(server),pf::Spoof::None,noFetch);CHECK(j.start&&s.active()==first&&s.list().size()==1);
    j=pf::enactJoin(s,plan,pf::Answer::Take,T(server),pf::Spoof::None,noFetch);
    CHECK(j.start&&s.list().size()==2&&s.active()!=first&&j.playthrough==s.active());
    auto shared=*s.get(s.active());CHECK(shared.kind==pt::Kind::Shared&&shared.serverId==server&&!s.progress(shared.id).known);   // empty: a new story
    CHECK(s.progress(first).playSeconds==28*3600+5*60+9);                                                       // theirs is untouched
    {auto story=pf::joinerStory(rules,s.get(s.active()),server);CHECK(story.group&&story.shared);}           // the game plays the group's story at once
    // a second join before anything was played (host still has no save): the same playthrough, nothing new
    s.activate(first);
    j=pf::enactJoin(s,pf::planJoin(rules,shared.start,s.hasProgress(shared.id),s.progress(shared.id),pf::lastTakenOf(s,shared),none),pf::Answer::Take,T(server),pf::Spoof::None,noFetch);
    CHECK(j.start&&s.active()==shared.id&&s.list().size()==2);
    // the group played it; the host's first save is the same story: the joiner continues their own, the host's save does not replace it
    testsup::write_file(t.account()/"manualsave0"/"checkpoint.dat",save(0,40,"Somewhere"));s.refresh(shared.id);CHECK(s.hasProgress(shared.id));
    auto later=looked(1,"Order In Progress: No. 1 \"A\" - 02:00:00");later.hostShared=true;
    auto again=pf::planJoin(rules,shared.start,true,s.progress(shared.id),pf::lastTakenOf(s,*s.get(shared.id)),later);
    CHECK(again.act==pf::Plan::Mine&&!again.newTogether);
    // a joiner who never played it takes the host's first save into that same playthrough
    {Tree u("together-idle");pt::Store v(u.cfg());v.open();
     auto k=pf::enactJoin(v,pf::planJoin(rules,pt::Start::HostFirst,false,{},"",none),pf::Answer::Take,T(server),pf::Spoof::None,noFetch);CHECK(k.start);
     auto id=v.active();auto laterPlan=pf::planJoin(rules,pt::Start::HostFirst,v.hasProgress(id),v.progress(id),pf::lastTakenOf(v,*v.get(id)),later);
     CHECK(laterPlan.act==pf::Plan::Take&&laterPlan.serverStory);
     auto hostSave=save(0,41);auto took=pf::enactJoin(v,laterPlan,pf::Answer::Take,T(server),pf::Spoof::None,[&](std::string& b,std::string&){b=hostSave;return true;});
     CHECK(took.start&&v.active()==id&&v.progress(id).known);}
}
static void enacting() {
    Tree t("join");const std::string server="abcdef12345";
    auto mineSave=save(28,5,"Capital Knot City");testsup::write_file(t.account()/"manualsave0"/"checkpoint.dat",mineSave);
    pt::Store s(t.cfg());s.open();CHECK(s.ok()&&s.list().size()==1);auto first=s.active();
    auto hostSave=save(10,9);auto host=looked(1,"Order In Progress: No. 9 \"Delivery\" - 10:05:09");
    auto fetchHost=[&](std::string& b,std::string&){b=hostSave;return true;};
    pf::Rules rules{"on","players"};
    // 1. the first join: a playthrough of the server's own is made, becomes active and takes the host's save
    auto plan=pf::planJoin(rules,pt::Start::HostFirst,false,{},"",host);
    auto j=pf::enactJoin(s,plan,pf::Answer::Take,T(server),pf::Spoof::None,fetchHost);
    CHECK(j.start&&s.list().size()==2&&s.active()!=first&&j.playthrough==s.active()&&j.status.find("Server abcdef")!=std::string::npos);
    auto shared=*s.get(s.active());CHECK(shared.kind==pt::Kind::Shared&&shared.serverId==server&&shared.start==pt::Start::HostFirst&&!shared.hostFingerprint.empty());
    CHECK(s.progress(shared.id).playSeconds==10*3600+5*60+9&&s.progress(first).playSeconds==28*3600+5*60+9);   // theirs is untouched in its own playthrough
    CHECK(shared.last.known&&shared.last.place=="Lake Knot City");
    // ...and that game plays the group's shared story at once (the first time already, not only once the player has played it)
    {auto story=pf::joinerStory(rules,s.get(s.active()),server);CHECK(story.group&&story.shared);
     CHECK(!pf::joinerStory(rules,s.get(first),server).group);                                  // their own story is not the group's
     CHECK(!pf::joinerStory(rules,s.get(s.active()),"otherserver99").group);                    // nor is another server's
     auto mine=shared;mine.start=pt::Start::Mine;auto kept=pf::joinerStory(rules,mine,server);CHECK(kept.group&&!kept.shared);   // "your own always": not one shared story
     CHECK(!pf::joinerStory({"on","mine"},shared,server).shared&&pf::joinerStory({"on","host_always"},mine,server).shared);   // the host's rule wins
     CHECK(!pf::joinerStory(rules,std::nullopt,server).group&&!pf::joinerStory(rules,shared,"").group);}
    // 2. the second join: continue the own save, no download
    j=pf::enactJoin(s,pf::planJoin(rules,shared.start,true,s.progress(shared.id),shared.hostFingerprint,host),pf::Answer::Take,T(server),pf::Spoof::None,[&](std::string&,std::string&){CHECK(false);return false;});
    CHECK(j.start&&s.active()==shared.id);
    // ...even after the player went back to their own story: the server's playthrough is used again
    s.activate(first);CHECK(s.active()==first);
    j=pf::enactJoin(s,pf::planJoin(rules,shared.start,true,s.progress(shared.id),shared.hostFingerprint,host),pf::Answer::Take,T(server),pf::Spoof::None,[&](std::string&,std::string&){CHECK(false);return false;});
    CHECK(j.start&&s.active()==shared.id);
    // 3. a download that fails (or is cancelled) changes nothing and starts nothing
    s.activate(first);auto before=s.list().size();
    pf::Plan take;take.act=pf::Plan::Take;take.serverStory=true;
    j=pf::enactJoin(s,take,pf::Answer::Take,T(server),pf::Spoof::None,[&](std::string&,std::string& why){why="Cancelled.";return false;});
    CHECK(!j.start&&s.active()==first&&s.list().size()==before&&j.status.find("Cancelled.")!=std::string::npos&&j.status.find("Nothing was changed")!=std::string::npos);
    // 4. a warning answered with "mine": the own save of the server's playthrough, or stay
    auto warn=pf::planJoin(rules,pt::Start::HostFirst,true,pt::Summary{true,"","",20*3600,0},"",host);CHECK(warn.act==pf::Plan::Warn);
    j=pf::enactJoin(s,warn,pf::Answer::Mine,T(server),pf::Spoof::None,fetchHost);CHECK(j.start&&s.active()==shared.id);
    s.activate(first);
    j=pf::enactJoin(s,warn,pf::Answer::Cancel,T(server),pf::Spoof::None,fetchHost);CHECK(!j.start&&s.active()==first&&j.status.find("cancelled")!=std::string::npos);
    // 5. a different server gets its own playthrough
    auto j2=pf::enactJoin(s,take,pf::Answer::Take,T("zzzzzz9999"),pf::Spoof::None,fetchHost);
    CHECK(j2.start&&s.list().size()==3&&s.active()!=first&&s.active()!=shared.id);
    // 6. the plan says the active playthrough carries on: nothing changes
    s.activate(first);pf::Plan stay;j=pf::enactJoin(s,stay,pf::Answer::Take,T(server),pf::Spoof::None,fetchHost);CHECK(j.start&&s.active()==first&&j.status.empty());
    // 7. an invalid server id never makes a playthrough
    auto n=s.list().size();j=pf::enactJoin(s,take,pf::Answer::Take,T("../x"),pf::Spoof::None,fetchHost);CHECK(j.start&&s.list().size()==n&&s.active()==first);
    // 7b. a returning joiner whose playthrough already has a stored copy where the switch must put the active one (an earlier
    // copy of the same slot): the join is not refused, the stored copy is kept aside, the shared playthrough is used
    {auto stored=t.data/"playthroughs"/first/"saves"/t.account().filename()/"manualsave0"/"checkpoint.dat";testsup::write_file(stored,"an earlier copy");
     auto r=pf::enactJoin(s,pf::planJoin(rules,shared.start,true,s.progress(shared.id),shared.hostFingerprint,host),pf::Answer::Take,T(server),pf::Spoof::None,[&](std::string&,std::string&){CHECK(false);return false;});
     CHECK(r.start&&s.active()==shared.id&&r.status.find("already stored")==std::string::npos);
     bool kept=false;std::error_code ec;for(fs::recursive_directory_iterator it(t.data/"playthroughs"/"kept",ec),end;!ec&&it!=end;it.increment(ec))if(it->is_regular_file()&&testsup::read_file(it->path())=="an earlier copy")kept=true;
     CHECK(kept);
     s.activate(first);CHECK(s.active()==first&&s.progress(first).playSeconds==28*3600+5*60+9);}   // and the player's own save came back whole
    // 8. the game runs: refused plainly, nothing changed
    t.running=true;j=pf::enactJoin(s,take,pf::Answer::Take,T("qqqqqq1111"),pf::Spoof::None,fetchHost);CHECK(!j.start&&s.list().size()==n&&s.active()==first&&!j.status.empty());t.running=false;
    // 9. ask, answered with the host's save (a host_always rule replaces the progress and says so)
    auto always=pf::planJoin({"on","host_always"},pt::Start::Mine,true,s.progress(shared.id),shared.hostFingerprint,looked(2,"Order - 12:00:00"));
    CHECK(always.act==pf::Plan::Take&&always.hostDecides);
    auto newer=save(12,11);
    j=pf::enactJoin(s,always,pf::Answer::Take,T(server),pf::Spoof::None,[&](std::string& b,std::string&){b=newer;return true;});
    CHECK(j.start&&s.active()==shared.id&&s.progress(shared.id).playSeconds==12*3600+5*60+9);
    CHECK(s.undo(shared.id,1001)&&s.progress(shared.id).playSeconds==10*3600+5*60+9);   // Undo last host save puts the earlier set back
    // 10. a server that says it is one the player knows, with another invite: never reused silently, never a take into it
    {
        auto before=s.list().size();const auto oldSave=s.progress(shared.id).playSeconds;
        auto j3=pf::enactJoin(s,take,pf::Answer::Take,T(server,"hash-two"),pf::Spoof::None,fetchHost);
        CHECK(!j3.start&&s.list().size()==before&&s.active()==shared.id&&s.progress(shared.id).playSeconds==oldSave&&j3.status.find("invite")!=std::string::npos);
        bool mismatch=false,adopt=false;auto f=pf::findShared(s,server,"hash-two",mismatch,adopt);CHECK(f&&f->id==shared.id&&mismatch&&!adopt);
        f=pf::findShared(s,server,"hash-one",mismatch,adopt);CHECK(f&&f->id==shared.id&&!mismatch&&!adopt);
        // a new one: its own playthrough, named after the server, with the new invite's hash; the old one untouched
        auto j4=pf::enactJoin(s,take,pf::Answer::Take,T(server,"hash-two","Anna's server"),pf::Spoof::StartNew,fetchHost);
        CHECK(j4.start&&s.list().size()==before+1&&s.active()!=shared.id&&s.get(s.active())->name=="Anna's server"&&s.field(s.active(),"group_hash")=="hash-two"&&s.field(shared.id,"group_hash")=="hash-one");
        CHECK(s.progress(shared.id).playSeconds==oldSave);
        auto fresh=s.active();
        f=pf::findShared(s,server,"hash-two",mismatch,adopt);CHECK(f&&f->id==fresh&&!mismatch);   // the next join with that invite finds it
        f=pf::findShared(s,server,"hash-one",mismatch,adopt);CHECK(f&&f->id==shared.id&&!mismatch);
        // the player may choose the old one
        s.activate(first);
        auto j5=pf::enactJoin(s,pf::planJoin(rules,shared.start,true,s.progress(shared.id),shared.hostFingerprint,host),pf::Answer::Take,T(server,"hash-three"),pf::Spoof::UseOld,fetchHost);
        CHECK(j5.start&&s.active()==shared.id);
        // a playthrough with no hash kept (made before) takes the hash of the invite it is joined with
        s.setField(shared.id,"group_hash","");
        auto j6=pf::enactJoin(s,pf::planJoin(rules,shared.start,true,s.progress(shared.id),shared.hostFingerprint,host),pf::Answer::Take,T(server,"hash-nine"),pf::Spoof::None,fetchHost);
        CHECK(j6.start&&s.field(shared.id,"group_hash")=="hash-nine");
    }
    CHECK(throws_([&]{s.setField(first,"Bad Key","x");})&&throws_([&]{s.setField(first,"ok","a\nb");})&&throws_([&]{s.setField("p-nope","ok","x");}));
    (void)names;
}

// ---- sharing, against the server's own code ----
struct Server {
    world::World w;world::Front f;id::Keys keys=id::makeKeys();strand::Target t;int posts=0;
    Server():f(w,"secret"){w.setOwner(id::account(keys.pub));w.apiChoices(id::account(keys.pub),"yes","no");t.prefix="secret";t.keys=&keys;t.account=id::account(keys.pub);t.server=w.serverId();t.sign=true;}
    ss::Fetch fetch(){return [this](const std::string& method,const std::string& path,const strand::Headers& headers,const std::string& body,strand::Http& h){
        world::Request r;r.method=method;r.target=path;r.body=body;for(auto& pair:headers){auto k=pair.first;for(auto& c:k)c=char(std::tolower(static_cast<unsigned char>(c)));r.headers[k]=pair.second;}
        if(method=="POST"&&path.find("owner/story-save")!=std::string::npos)++posts;
        auto reply=f.handle(r,std::time(nullptr));h={reply.status,reply.body};return true;};}
    void rule(const std::string& kv){auto p=w.policy();world::setPolicy(p,kv);w.setPolicy(p);}
};
static void sharing() {
    Tree t("share");auto dir=t.data/"host";
    auto a=save(10,1),b=save(11,2);
    auto file=dir/"checkpoint.dat";testsup::write_file(file,a);sv::Checkpoint c{"manualsave0",a,""};
    for(bool old:{false,true}){Server s;ss::Publisher pub;auto coverage=world::storyfinish::document(world::storyfinish::Coverage{"host1","shared1",s.w.serverId(),"host1-0",1,{10}});
        auto transport=s.fetch();ss::Fetch fetch=[&](const auto& method,const auto& path,const auto& headers,const auto& body,strand::Http& h){
            bool ok=transport(method,path,headers,body,h);if(old&&path.find("/coop/policy")!=std::string::npos&&h.status==200){auto v=json::parse(h.body);v.erase("story_finish_host");h.body=v.dump();}return ok;};
        auto r=pf::publishRound(pub,s.t,fetch,c,file,1000,true,false,0,coverage);
        if(old){CHECK(r.what==pf::Shared::Waiting);r=pf::publishRound(pub,s.t,fetch,c,file,1002,true,false,0,coverage);CHECK(r.what==pf::Shared::Uploaded&&r.meta.coverage.isNull());}
        else{CHECK(r.what==pf::Shared::Uploaded&&r.meta.coverage.dump()==coverage.dump());auto posts=s.posts;r=pf::publishRound(pub,s.t,fetch,c,file,1002,true,false,0,coverage);CHECK(r.what==pf::Shared::Unchanged&&s.posts==posts);}
        s.rule("story_save=off");auto posts=s.posts;r=pf::publishRound(pub,s.t,fetch,c,file,2000,true,false,0,coverage);CHECK(r.what==pf::Shared::RuleOff&&posts==s.posts);
    }
    {   // the host's launcher offers the newest save once it is stable, then has nothing more to do
        Server s;ss::Publisher pub;int64_t now=1000;
        auto r=pf::publishRound(pub,s.t,s.fetch(),c,file,now,false,false);CHECK(r.what==pf::Shared::Waiting&&s.posts==0&&!pf::settled(r.what));   // the first look
        r=pf::publishRound(pub,s.t,s.fetch(),c,file,now+2,false,false);
        CHECK(r.what==pf::Shared::Uploaded&&r.meta.hash==wire::hash(a)&&pf::settled(r.what)&&r.message.find("on the server")!=std::string::npos&&!banned(r.message));
        auto before=s.posts;r=pf::publishRound(pub,s.t,s.fetch(),c,file,now+4,false,false);
        CHECK(r.what==pf::Shared::Unchanged&&pf::settled(r.what)&&s.posts==before&&r.message.find("newest save")!=std::string::npos);   // nothing sent twice
        // the game runs and the save changes: at most once in two minutes
        testsup::write_file(file,b);sv::Checkpoint c2{"manualsave0",b,""};
        r=pf::publishRound(pub,s.t,s.fetch(),c2,file,now+10,true,false);CHECK(r.what==pf::Shared::Waiting);
        r=pf::publishRound(pub,s.t,s.fetch(),c2,file,now+12,true,false);CHECK(r.what==pf::Shared::Waiting&&s.posts==before);   // inside the two minutes
        r=pf::publishRound(pub,s.t,s.fetch(),c2,file,now+130,true,false);CHECK(r.what==pf::Shared::Uploaded&&r.meta.hash==wire::hash(b));
        // after the game exits: at once
        auto d=save(12,3);testsup::write_file(file,d);sv::Checkpoint c3{"manualsave0",d,""};
        r=pf::publishRound(pub,s.t,s.fetch(),c3,file,now+140,false,true);r=pf::publishRound(pub,s.t,s.fetch(),c3,file,now+142,false,true);
        CHECK(r.what==pf::Shared::Uploaded&&r.meta.hash==wire::hash(d));
    }
    {   // the rule off: said once, nothing sent, nothing the player must do
        Server s;s.rule("story_save=off");ss::Publisher pub;testsup::write_file(file,a);
        auto r=pf::publishRound(pub,s.t,s.fetch(),c,file,1000,false,false);r=pf::publishRound(pub,s.t,s.fetch(),c,file,1002,false,false);
        CHECK(r.what==pf::Shared::RuleOff&&pf::settled(r.what)&&s.posts==0&&r.message.find("rules")!=std::string::npos&&!banned(r.message));
    }
    {   // a host with no save is told so
        Server s;ss::Publisher pub;auto r=pf::publishRound(pub,s.t,s.fetch(),std::nullopt,file,1000,false,false);
        CHECK(r.what==pf::Shared::NoSave&&pf::settled(r.what)&&r.message.find("no co-op save")!=std::string::npos&&s.posts==0);
    }
    {   // the server does not answer: a plain failure, tried again
        Server s;ss::Publisher pub;ss::Fetch dead=[](const std::string&,const std::string&,const strand::Headers&,const std::string&,strand::Http&){return false;};
        auto r=pf::publishRound(pub,s.t,dead,c,file,1000,false,false);CHECK(r.what==pf::Shared::Failed&&!pf::settled(r.what)&&r.message.find("tries again")!=std::string::npos);
    }
    {   // a file that is not a save is never sent
        Server s;ss::Publisher pub;testsup::write_file(file,VEC(VectorProfile));sv::Checkpoint bad{"manualsave0",VEC(VectorProfile),""};
        auto r=pf::publishRound(pub,s.t,s.fetch(),bad,file,1000,false,false);r=pf::publishRound(pub,s.t,s.fetch(),bad,file,1002,false,false);CHECK(r.what!=pf::Shared::Uploaded&&s.posts==0);
    }
}

// ---- the download's progress and its cancel ----
static void downloading() {
    Tree t("down");Server s;auto a=save(10,1);
    auto host=[&](const std::string& bytes){auto call=[&](json::Value in){return s.f.storySaves.api(s.w,"POST","owner/story-save","",in.dump(),id::account(s.keys.pub),std::time(nullptr));};
        auto b=json::Value::object();b.set("op","begin");b.set("generation",1);b.set("size",int64_t(bytes.size()));b.set("sha256",wire::hash(bytes));b.set("title","t");CHECK(call(b).status==200);
        for(size_t at=0;at<bytes.size();at+=wire::ChunkBytes){auto c=json::Value::object();c.set("op","chunk");c.set("generation",1);c.set("offset",int64_t(at));c.set("sha256",wire::hash(bytes));c.set("bytes",wire::hex(bytes.substr(at,wire::ChunkBytes)));CHECK(call(c).status==200);}};
    std::string big=a+std::string(wire::ChunkBytes*3,'x');   // the block grows: the header's sizes no longer match, so build a valid large one
    {auto v=VEC(VectorA);size_t meta=std::stoul(v.substr(0,8)),picture=std::stoul(v.substr(8,8));auto block=v.substr(24+meta+picture)+std::string(wire::ChunkBytes*3,'x');std::string out;
        for(size_t n:{meta,picture,block.size()}){auto x=std::to_string(n);x.resize(8,'\0');out+=x;}big=out+v.substr(24,meta+picture)+block;}
    host(big);ss::Meta m;std::string why;CHECK(ss::describe(s.t,s.fetch(),m,why));
    auto temp=t.data/"download.tmp";std::vector<int64_t> seen;
    auto d=ss::download(s.t,s.fetch(),m,temp,0,[&](int64_t got,int64_t total){seen.push_back(got);CHECK(total==m.size);return got<int64_t(wire::ChunkBytes);});
    CHECK(!d.ok&&d.message=="Cancelled."&&d.bytes.empty()&&fs::exists(temp)&&!seen.empty());   // cancelled after the first range, the part is kept
    seen.clear();d=ss::download(s.t,s.fetch(),m,temp,0,[&](int64_t got,int64_t){seen.push_back(got);return true;});
    CHECK(d.ok&&d.bytes==big&&!seen.empty()&&seen.front()>=int64_t(wire::ChunkBytes));          // and the next call resumes from it
    for(size_t i=1;i<seen.size();++i)CHECK(seen[i]>seen[i-1]);
}

// ---- the save for the game's own online service: a playthrough of its own, never the group's and never without that service ----
static void service(){
    Tree t("service");pt::Store s(t.cfg());s.open();CHECK(s.ok());const auto story=s.active();
    CHECK(pf::serviceSave(s).what==pf::ServiceSave::Make&&!pf::serviceLeave(s).leaves);
    const auto own=s.create("With friends, online",pt::Kind::Own);s.setField(own,pf::ServiceField,"1");s.setField(own,pf::ServiceBefore,story);
    {auto p=pf::serviceSave(s);CHECK(p.what==pf::ServiceSave::Switch&&p.id==own);}
    s.activate(own);CHECK(pf::serviceSave(s).what==pf::ServiceSave::Ready);
    {auto l=pf::serviceLeave(s);CHECK(l.leaves&&l.id==story);}
    // The one before is gone: another co-op story; none at all: this one is said to stop being the service's.
    const auto other=s.create("Anna's server",pt::Kind::Shared,"abc");s.setField(own,pf::ServiceBefore,"p-000000000000");CHECK(pf::serviceLeave(s).id==other||pf::serviceLeave(s).id==story);
    s.remove(other);s.remove(story);{auto l=pf::serviceLeave(s);CHECK(l.leaves&&l.id.empty());}
    s.setField(own,pf::ServiceField,"0");CHECK(!pf::serviceLeave(s).leaves&&pf::serviceSave(s).what==pf::ServiceSave::Make);
}
int main(){
    service();settings();words();blocker();rules_and_plans();enacting();new_game_together();sharing();downloading();
    if(failures){std::fprintf(stderr,"playflow oracle: %u check(s) failed\n",failures);return 1;}
    std::puts("playflow oracle: ok");return 0;
}
