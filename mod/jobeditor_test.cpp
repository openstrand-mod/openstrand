// Strandbox (jobeditor.h): the telop's pages and pickers post the same edit lines a test driver writes; every edit
// leaves a document the job parser accepts or says what is wrong; recording a line, placing checkpoints, areas, traps
// and messages, rules, undo; the document runs to the finish in the runner; the paste string reads back to the same
// rules digest; boss kinds with no open-world spawner (Higgs, Cliff) are refused, the whale and the titan offered; the
// spawn rows take every kind of the spawn registry, refused ones named with their reason.
#include "jobeditor.h"
#include "scenejob.h"
#include "jobaction.h"
#include "commands.h"
#include <set>
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
using namespace mod;
using jobeditor::Key;
namespace {
std::vector<std::string> posted;
jobeditor::Here at(double x,double z,double y=5){jobeditor::Here h;h.known=true;h.at={x,y,z};return h;}
// What mod.cpp does with a posted line: "edit VERB ARGS" applied.
jobeditor::Result run(jobeditor::Editor& e,const std::string& line,const jobeditor::Here& h,uint64_t now=1000){
    assert(line.rfind("edit ",0)==0);return e.apply(line.substr(5),h,now);}
jobeditor::Result flush(jobeditor::Editor& e,const jobeditor::Here& h){
    jobeditor::Result r;for(auto& l:posted)r=run(e,l,h);posted.clear();return r;}
bool has(const std::vector<std::string>& v,const std::string& part){for(auto& s:v)if(s.find(part)!=std::string::npos)return true;return false;}
// Samples along the presence x axis from x0 to x1 (z 0), one a second at 2 m/s.
std::vector<jobs::Sample> walk(double x0,double x1,uint64_t& ms){
    std::vector<jobs::Sample> v;const double step=x1>x0?2:-2;
    for(double x=x0;step>0?x<=x1:x>=x1;x+=step){jobs::Sample s;s.ms=ms;ms+=1000;s.at={x,5,0};s.vitals=jobs::Vitals::Ok;s.flagsKnown=true;v.push_back(s);}
    return v;
}
}
int main(){
    {jobeditor::Editor e([](const std::string&){return true;});e.apply("new",at(0,0),1000);
     assert(e.apply("hostile 1 1",at(0,0),1100).ok);assert(e.draft().pvp&&e.draft().pvp->battery);
     assert(!e.apply("hostile 1 2",at(0,0),1200).ok);}

    jobeditor::Editor e([](const std::string& l){posted.push_back(l);return true;});
    // ---- Opening -------------------------------------------------------------------------------------------------
    assert(!e.active()&&!e.apply("cp 10",at(0,0),1).ok);                     // nothing open: edits refused
    assert(!e.apply("new",jobeditor::Here{},1).ok);                         // the place is not known
    {auto r=e.apply("new",at(0,0),1);assert(r.ok&&r.effect==jobeditor::Effect::Show&&e.active()&&e.shown());}
    assert(!e.valid()&&e.errors().front().find("nothing to do yet")!=std::string::npos);
    assert(!e.apply("save",at(0,0)).ok&&!e.apply("publish",at(0,0)).ok&&!e.apply("copy",at(0,0)).ok);   // invalid: nothing leaves
    // ---- The telop: pages, rows, pickers ---------------------------------------------------------------------------
    assert(e.level()==0&&e.page()==jobeditor::Page::Job);
    e.key(Key::Down,at(0,0),1);e.key(Key::Down,at(0,0),1);assert(e.page()==jobeditor::Page::Points);
    e.key(Key::Enter,at(0,0),1);assert(e.level()==1&&e.row()==0);
    e.key(Key::Down,at(0,0),1);assert(e.rows()[e.row()].verb=="cp");
    e.key(Key::Enter,at(0,0),1);assert(e.level()==2);
    for(int i=0;i<5;++i)e.key(Key::Right,at(0,0),1);
    e.key(Key::Enter,at(0,0),1);assert(e.level()==1&&posted.size()==1&&posted[0]=="edit cp 15");
    assert(e.title()=="Strandbox: Points"&&e.body(at(0,0)).find("> Drop a checkpoint here")!=std::string::npos);
    {auto r=flush(e,at(100,0));assert(r.ok&&e.draft().checkpoints.size()==1&&e.draft().checkpoints[0].radius==15&&e.draft().checkpoints[0].id=="c1");}
    // A checkpoint alone is something to do: the draft is a valid job (reach c1).
    assert(e.valid());
    {auto& s=e.draft().stages;assert(s.size()==1&&s[0].objectives.size()==1&&s[0].objectives[0].kind==jobs::ObjectiveKind::Reach);}
    // Undo takes it back, and the check with it.
    assert(e.apply("undo",at(0,0)).ok&&e.draft().checkpoints.empty()&&!e.valid());
    assert(!e.apply("undo",at(0,0)).ok);
    // The Traps page: a Spawn row for every kind of the spawn registry, its kind picker naming a refused kind's reason.
    e.key(Key::Back,at(0,0),1);for(int i=0;i<2;++i)e.key(Key::Down,at(0,0),1);assert(e.page()==jobeditor::Page::Traps);
    e.key(Key::Enter,at(0,0),1);while(e.rows()[e.row()].verb!="spawn")e.key(Key::Down,at(0,0),1);
    assert(e.rowLine(size_t(jobeditor::Page::Traps),e.row())=="edit spawn 0 1 1 0 0 0 30 0");
    e.key(Key::Enter,at(0,0),1);assert(e.level()==2);
    for(size_t i=0;i<mod::spawnkinds::indexOf("ghost");++i)e.key(Key::Right,at(0,0),1);
    mod::spawnkinds::testRefusal()={"ghost","test: refused"};   // a refused kind (tests only: every row runs in this build)
    assert(e.body(at(0,0)).find("ghost (not available: test: refused")!=std::string::npos);
    e.key(Key::Back,at(0,0),1);e.key(Key::Back,at(0,0),1);
    // Not-available rows are refused with their reason.
    for(int i=0;i<2;++i)e.key(Key::Down,at(0,0),1);assert(e.page()==jobeditor::Page::Rules);
    e.key(Key::Enter,at(0,0),1);while(e.rows()[e.row()].notYet.empty())e.key(Key::Down,at(0,0),1);
    {const unsigned before=e.refused();e.key(Key::Enter,at(0,0),1);assert(e.refused()==before+1&&posted.empty()&&e.log().back().find("not checkable")!=std::string::npos);}
    // A text row: the name typed.
    e.key(Key::Back,at(0,0),1);while(e.page()!=jobeditor::Page::Job)e.key(Key::Up,at(0,0),1);
    e.key(Key::Enter,at(0,0),1);assert(e.rows()[e.row()].verb=="name");
    e.key(Key::Enter,at(0,0),1);assert(e.level()==3);
    for(char c:std::string("Pass runx"))e.type(c);
    e.key(Key::Erase,at(0,0),1);e.type(0x0a);
    e.key(Key::Enter,at(0,0),1);assert(posted.size()==1&&posted[0]=="edit name Pass run");flush(e,at(0,0));assert(e.draft().name=="Pass run");
    assert(!e.apply("name  ",at(0,0)).ok);
    assert(e.apply("name \u0413\u043e\u0440\u0430",at(0,0)).ok&&e.draft().name=="\u0413\u043e\u0440\u0430"&&!e.apply("name a\u200bb",at(0,0)).ok&&e.apply("name Pass run",at(0,0)).ok);   // letters of any language
    // ---- The line ------------------------------------------------------------------------------------------------
    assert(e.apply("rec start",at(0,0),2000).ok&&e.recording());
    for(int x=0;x<=300;x+=2)e.sample(at(x,0),2000+uint64_t(x)*500);
    assert(e.samples()>100&&e.recorded()>290);
    assert(!e.apply("save",at(300,0)).ok);                                    // still recording
    {auto r=e.apply("rec stop",at(300,0),200000);assert(r.ok&&e.draft().line&&!e.recording());}
    const auto& line=e.draft().line->decoded;
    assert(line.size()>=2&&std::abs(line.front().x)<0.5&&std::abs(line.back().x-300)<0.5);
    assert(e.draft().finish&&std::abs(e.draft().finish->at.x-300)<0.5&&std::abs(e.draft().start.at.x)<0.5);
    assert(e.valid());
    {auto& o=e.draft().stages[0].objectives;assert(o.size()==1&&o[0].kind==jobs::ObjectiveKind::Follow);}
    // Undo the last 50 m, then undo that.
    {auto r=e.apply("rec undo",at(0,0));assert(r.ok&&std::abs(e.draft().line->decoded.back().x-250)<=2&&e.draft().finish->at.x<=252);}
    assert(e.apply("undo",at(0,0)).ok&&std::abs(e.draft().line->decoded.back().x-300)<0.5);
    assert(e.apply("width 16",at(0,0)).ok&&e.draft().line->width==16&&!e.apply("width 101",at(0,0)).ok);
    assert(e.apply("finish 8",at(0,0)).ok&&e.draft().finish->radius==8);
    // ---- Points, areas, traps, messages ---------------------------------------------------------------------------
    assert(run(e,"edit cp 6",at(100,1)).ok&&run(e,"edit cp 6",at(200,-1)).ok&&e.draft().checkpoints.size()==2);
    {auto& o=e.draft().stages[0].objectives;assert(o.size()==2&&o[0].kind==jobs::ObjectiveKind::Reach&&o[0].checkpoints==std::vector<std::string>({"c1","c2"})&&o[1].kind==jobs::ObjectiveKind::Follow);}
    // Reorder and back.
    assert(e.apply("cplater 1",at(0,0)).ok&&e.draft().checkpoints[0].id=="c2"&&e.draft().stages[0].objectives[0].checkpoints[0]=="c2");
    assert(!e.apply("cplater 2",at(0,0)).ok&&e.apply("cpmove 2",at(0,0)).ok&&e.draft().checkpoints[0].id=="c1");
    assert(e.apply("area 20",at(150,0)).ok&&e.draft().areas.size()==1&&e.draft().areas[0].id=="a1");
    assert(e.apply("message 0 0 30 Rain ahead on the pass",at(150,0)).ok);
    {auto& t=e.draft().triggers.back();assert(t.when.kind==jobs::WhenKind::Enter&&t.when.ref=="a1"&&t.actions[0].kind==jobs::ActionKind::Message&&t.actions[0].text=="Rain ahead on the pass");}
    assert(!e.apply("message 2 9 30 Nowhere",at(0,0)).ok);                   // no checkpoint 9
    // A MULE trap at checkpoint 2, fired on reaching checkpoint 1; a catcher boss trap here, after 60 s.
    assert(e.apply("mule 2 2 1 30 2",at(0,0)).ok);
    {auto& a=e.draft().triggers.back().actions[0];assert(a.kind==jobs::ActionKind::MuleTrap&&a.count==2&&std::abs(a.at.x-200)<0.5);}
    assert(e.apply("boss 0 3 0 60 0",at(160,4)).ok&&e.draft().triggers.back().actions[0].boss=="catcher");
    // The whale and the titan through the arena load; Higgs and Cliff have no open-world spawner and are not offered.
    assert(std::string(jobeditor::bossName(3))=="whale"&&jobeditor::bossUnavailable(3).empty()&&jobeditor::bossUnavailable(4).empty());
    assert(e.apply("boss 4 3 0 60 0",at(160,4)).ok&&e.draft().triggers.back().actions[0].boss=="titan"&&e.apply("trigdel 0",at(0,0)).ok);
    assert(e.apply("boss 3 3 0 60 0",at(160,4)).ok&&e.draft().triggers.back().actions[0].boss=="whale"&&e.apply("trigdel 0",at(0,0)).ok);
    for(unsigned k=5;k<jobeditor::BossKinds;++k){auto r=e.apply("boss "+std::to_string(k)+" 3 0 60 0",at(0,0));assert(!r.ok&&r.line.find("open-world spawner")!=std::string::npos);}
    // Spawn: any registry kind; six titans holding here, after 60 s: the draft gets an object and stays a valid job.
    {const auto titan=std::to_string(mod::spawnkinds::indexOf("titan"));assert(e.draft().format==4&&e.draft().objects.empty());
     assert(e.apply("spawn "+titan+" 6 0 25 3 0 60 0",at(160,4)).ok&&e.valid()&&e.draft().objects.size()==1&&e.draft().objects[0].spawn.spawn=="titan");
     auto& a=e.draft().triggers.back().actions[0];assert(a.kind==jobs::ActionKind::Spawn&&a.spawn=="titan"&&a.count==6&&a.behaviour==mod::spawnkinds::Behaviour::Hold&&a.spread==25);
     assert(e.document().find("\"asset\":\"titan\",\"count\":6")!=std::string::npos&&e.apply("trigdel 0",at(0,0)).ok);}
    {const auto soldier=std::to_string(mod::spawnkinds::indexOf("soldier"));   // spread 0: the kind's own; at checkpoint 2
     assert(e.apply("spawn "+soldier+" 4 1 0 2 1 30 2",at(0,0)).ok&&e.draft().triggers.back().actions[0].spread==6&&std::abs(e.draft().triggers.back().actions[0].at.x-200)<0.5);
     assert(e.apply("trigdel 0",at(0,0)).ok);}
    {auto r=e.apply("spawn "+std::to_string(mod::spawnkinds::indexOf("ghost"))+" 1 1 0 3 0 60 0",at(0,0));assert(!r.ok&&r.line.find("not available")!=std::string::npos);}
    mod::spawnkinds::testRefusal()={};
    {auto r=e.apply("spawn "+std::to_string(mod::spawnkinds::indexOf("cliff"))+" 1 0 0 3 0 60 0",at(0,0));assert(!r.ok&&r.line.find("cannot hold")!=std::string::npos);}
    assert(!e.apply("spawn 0 8193 1 0 3 0 60 0",at(0,0)).ok&&!e.apply("spawn 999 1 1 0 3 0 60 0",at(0,0)).ok);
    // The height of a place "here" is the porter's (presence y), and the posted line carries it as the game's z (live jsp1:
    // spawns posted 165 m under the ground came from a porter who had fallen there; the line itself must carry his height).
    {const auto soldier=std::to_string(mod::spawnkinds::indexOf("soldier"));
     assert(e.apply("spawn "+soldier+" 3 1 0 3 0 60 0",at(1225,335,149)).ok);
     const auto doc=jobs::parse(e.document());assert(doc);const auto& a=doc->triggers.back().actions[0];
     assert(a.at.x==1225&&a.at.y==149&&a.at.z==335);
     const auto l=mod::jobaction::line(a,0,7);assert(l&&l->text=="spawn soldier 3 1225 335 149 roam spread 6 tag 7");
     assert(e.apply("trigdel 0",at(0,0)).ok);}
    // A porter whose height still changes (falling): no place "here" (the trap would keep a height he passed through).
    {jobeditor::Here falling=at(1225,335,-16);falling.settled=false;const auto n=e.draft().triggers.size();
     auto r=e.apply("spawn 0 1 1 0 3 0 60 0",falling);assert(!r.ok&&r.line.find("still changing")!=std::string::npos&&e.draft().triggers.size()==n);
     assert(!e.apply("cp 6",falling).ok&&!e.apply("mule 2 3 0 60 0",falling).ok);}
    {jobeditor::HeightWatch w;assert(!w.settled(0));
     for(uint64_t t=0;t<=1200;t+=100)w.feed({0,149.0+0.002*double(t%300),0},t);assert(w.settled(1200));   // standing (small steps)
     for(uint64_t t=1300;t<=2000;t+=100)w.feed({0,149.0-10.0*double(t-1200)/100.0,0},t);assert(!w.settled(2000));   // falling
     assert(!w.settled(5000));}   // no recent sample
    assert(e.apply("rain 60 2 2 0",at(0,0)).ok);
    assert(e.valid()&&jobs::tier(e.draft())==jobs::Tier::Boss&&e.draft().triggers.size()==4);
    assert(e.apply("trigdel 0",at(0,0)).ok&&e.draft().triggers.size()==3&&jobs::tier(e.draft())==jobs::Tier::Boss);
    // ---- Rules ----------------------------------------------------------------------------------------------------
    assert(e.apply("rule 1 2 900 30",at(0,0)).ok&&e.draft().restrictions.size()==1&&e.draft().restrictions[0].seconds==900);
    assert(e.apply("rule 0 3 0 45",at(0,0)).ok&&e.draft().restrictions.back().on==jobs::On::Penalty&&e.draft().restrictions.back().penalty==45);
    assert(e.apply("rule 0 0 0 0",at(0,0)).ok&&e.draft().restrictions.size()==1);
    assert(!e.apply("rule 9 2 0 0",at(0,0)).ok);
    // ---- A problem stays shown until fixed: deleting the area a trigger names -----------------------------------------
    assert(e.apply("areadel 1",at(0,0)).ok&&!e.valid()&&has(e.errors(),"area a1 does not exist"));
    assert(e.body(at(0,0)).find("! trigger t1: area a1 does not exist")!=std::string::npos);
    assert(!e.apply("save",at(0,0)).ok&&!e.apply("dry",at(0,0)).ok);
    assert(e.apply("undo",at(0,0)).ok&&e.valid());
    // ---- What leaves the editor is what the parser and the runner read ------------------------------------------------
    assert(e.apply("mode 2",at(0,0)).ok&&e.apply("team 1 4",at(0,0)).ok);
    const std::string doc=e.document();
    std::string why;auto j=jobs::parse(doc,&why);
    assert(j&&jobs::canonical(*j)==doc);
    {auto s=e.apply("save",at(0,0));assert(s.ok&&s.effect==jobeditor::Effect::Save&&s.file=="draft-pass-run"&&s.text==doc);}
    {auto c=e.apply("copy",at(0,0));assert(c.ok&&c.effect==jobeditor::Effect::Copy&&c.text.rfind("DSJ1-",0)==0);
     auto back=jobs::decodePaste(c.text,&why);assert(back&&jobs::digestHex(*back)==jobs::digestHex(*j));}
    {auto p=e.apply("publish",at(0,0));assert(p.ok&&p.effect==jobeditor::Effect::Publish&&p.text==doc);}
    // The dry run's document: alone, started on leaving the start zone; it runs to the finish.
    {auto d=e.apply("dry",at(0,0));assert(d.ok&&d.effect==jobeditor::Effect::DryRun&&e.dryRun()&&!e.shown());
     assert(!e.apply("cp 10",at(0,0)).ok);                                    // no edits during a dry run
     assert(e.apply("save",at(0,0)).ok&&e.apply("copy",at(0,0)).ok&&e.apply("publish",at(0,0)).ok);   // the draft as it is
     auto k=jobs::parse(d.text,&why);assert(k&&k->teamMin==1&&k->start.countdown);
     jobs::Runner r(*k,7,k->modes.front());jobs::Out o;uint64_t ms=1000;
     {jobs::Sample s;s.ms=ms;s.at={0,5,0};s.vitals=jobs::Vitals::Ok;s.flagsKnown=true;r.feed(s,o);assert(r.state()==jobs::State::Ready);
      assert(r.hold(ms+5000,jobs::Runner::teamId(7,jobs::digest32(*k))));s.ms=ms+5000;r.feed(s,o);assert(r.state()==jobs::State::Running);ms+=6000;}
     for(auto& s:walk(0,302,ms)){r.feed(s,o);}
     assert(r.state()==jobs::State::Finished);
     const auto fired=r.firedIds();assert(fired.size()>=2);
     bool mule=false;for(auto& a:o.actions)mule|=a.action.kind==jobs::ActionKind::MuleTrap;assert(mule);
     e.dryRunOver("finished in 2:31.0");assert(!e.dryRun()&&e.shown()&&e.log().back()=="dry run: finished in 2:31.0");}
    // ---- The HUD: the nearest 16 places ------------------------------------------------------------------------------
    {auto m=e.marks(at(100,0));assert(!m.empty()&&m.size()<=jobeditor::MarksMax&&m[0].what=="CP 1");
     bool start=false,finish=false,trap=false,area=false;for(auto& x:m){start|=x.what=="Start";finish|=x.what=="Finish";trap|=x.what.rfind("Trap ",0)==0;area|=x.what=="Area a1";}
     assert(start&&finish&&trap&&area);}
    // ---- Opening a document with stages of its own: kept as they are ------------------------------------------------
    {const std::string two=R"({"format":1,"name":"Two","start":{"at":[0,0,0]},"checkpoints":[{"id":"x","at":[10,0,0]}],"stages":[{"id":"s1","objectives":[{"reach":["x"]}]},{"id":"s2","objectives":[{"survive":{"seconds":30}}]}]})";
     jobeditor::Editor f;assert(f.load(jobs::encodePaste(*jobs::parse(two)),&why)&&!f.managed()&&f.draft().stages.size()==2&&f.valid());
     assert(f.apply("cp 10",at(50,0)).ok&&f.draft().stages.size()==2&&f.draft().stages[0].objectives[0].checkpoints.size()==1);
     assert(f.draft().id.empty());                                            // a local id is the rules', not kept
     jobeditor::Editor g;assert(g.apply("open "+e.apply("copy",at(0,0)).text,at(0,0)).ok&&g.managed()&&g.valid()&&g.document()==doc);
     assert(!g.load("{\"format\":1}",&why)&&!why.empty());}
    // ---- A published draft keeps the server's id: a new version next time; fork makes it one's own ----------------------
    e.published("abcdefghjk23",1,e.draftSerial());assert(e.draft().id=="abcdefghjk23"&&e.apply("fork",at(0,0)).ok&&e.draft().id.empty());
    // The server's answer names the draft it was asked for: another draft opened since keeps its own (empty) id.
    {jobeditor::Editor h;assert(h.load(doc,&why));auto pub=h.apply("publish",at(0,0));
     assert(pub.ok&&pub.effect==jobeditor::Effect::Publish&&pub.draft==h.draftSerial());
     assert(h.load(doc,&why));h.published("abcdefghjk23",1,pub.draft);assert(h.draft().id.empty());
     pub=h.apply("publish",at(0,0));h.published("abcdefghjk23",1,pub.draft);assert(h.draft().id=="abcdefghjk23");}
    assert(jobeditor::slug("  Mountain Express #2 ")=="mountain-express-2"&&jobeditor::slug("!!")=="job");
    // ---- Close: the draft stays for "open last" -----------------------------------------------------------------------
    assert(e.apply("close",at(0,0)).effect==jobeditor::Effect::Close&&!e.active()&&!e.apply("cp 10",at(0,0)).ok);
    // The stamped command path preserves quoted names, including repeated spaces and literal reset words.
    for(const std::string name:{"Ana", "Ana D", "Ana  D", "A\"B", "A=B", "A\\B", "Zoë 山", "😀 D", "-", "-1"}){
        jobeditor::Editor x;assert(x.apply("new",at(0,0)).ok&&x.apply("cp 10",at(100,0)).ok);
        assert(x.apply("spawn "+std::to_string(spawnkinds::indexOf("quad"))+" 1 0 0 3 0 30 0",at(0,0)).ok);
        // Load the paired games/player options together: neither alone is a valid placement.
        auto doc=json::parse(x.document());auto job=jobs::parse(doc.dump());assert(job);
        auto& o=job->triggers.back().actions[0].options;
        assert(trapopts::put(o,"games","player").empty()&&trapopts::put(o,"player","Old").empty());
        assert(x.load(jobs::canonical(*job),nullptr));
        const auto line=commands::line("edit spawnopt 0 player "+json::Value(name).dump(),"stamp");
        commands::Inbox inbox;assert(inbox.post("puppet.job",line,1));const auto posted=inbox.take("puppet.job");assert(posted);
        const auto args=commands::arguments(*posted,"edit","stamp");assert(args&&x.apply(*args,at(0,0)).ok);
        assert(x.draft().triggers.back().actions[0].options.get("player")==name);
        const auto saved=jobs::parse(x.apply("save",at(0,0)).text);assert(saved&&saved->triggers.back().actions[0].options.get("player")==name);
        for(const auto* bad:{R"(spawnopt 0 player "")",R"(spawnopt 0 player " Ana")",R"(spawnopt 0 player "Ana ")",R"(spawnopt 0 player "Ana)",R"(spawnopt 0 player "Ana"x)"})
            assert(!x.apply(bad,at(0,0)).ok&&x.draft().triggers.back().actions[0].options.get("player")==name);
        assert(!commands::arguments(*posted,"edit","wrong")&&!commands::arguments(*posted,"other","stamp"));
    }
    // ---- Trap options (format 3, trapopts.h) ---------------------------------------------------------------------------
    // spawnopt sets one on a spawn trap (by name or by the picker's numbers), refuses one of another kind, says when one is
    // not built yet; a patrol route recorded on the Line page, named by move.route; the draft moves to format 3 and the
    // parser accepts it; a spawn's count stops at its kind's ceiling.
    {posted.clear();jobeditor::Editor x([](const std::string& l){posted.push_back(l);return true;});
     assert(x.apply("new",at(0,0),1).ok&&x.apply("cp 10",at(100,0)).ok);
     const auto quad=std::to_string(mod::spawnkinds::indexOf("quad"));
     assert(x.apply("spawn "+quad+" 2 0 0 3 0 60 0",at(10,4)).ok&&x.draft().objects.size()==1);
     auto r=x.apply("spawnopt 0 move.radius 25",at(0,0));
     assert(r.ok&&r.line.find("not built")==std::string::npos&&x.draft().objects[0].spawn.options.set==x.draft().triggers.back().actions[0].options.set&&x.valid());
     assert(x.draft().triggers.back().actions[0].options.get("move.radius")=="25");
     r=x.apply("spawnopt 0 formation 1",at(0,0));assert(r.ok&&r.line.find("not built yet: formation=line")!=std::string::npos);
     assert(x.apply("spawnopt 0 formation -1",at(0,0)).ok&&!x.draft().triggers.back().actions[0].options.has("formation"));
     assert(!x.apply("spawnopt 0 kind.dive true",at(0,0)).ok&&!x.apply("spawnopt 0 colour red",at(0,0)).ok&&!x.apply("spawnopt 9 life 120",at(0,0)).ok);
     // The picker row: trigger 0, the option by its index, the value.
     while(x.level()>0)x.key(Key::Back,at(0,0),1);
     while(x.page()!=jobeditor::Page::Traps)x.key(Key::Down,at(0,0),1);
     x.key(Key::Enter,at(0,0),1);while(x.rows()[x.row()].verb!="spawnopt")x.key(Key::Down,at(0,0),1);
     assert(x.rowLine(size_t(jobeditor::Page::Traps),x.row())=="edit spawnopt 0 0 -1");
     x.key(Key::Enter,at(0,0),1);x.key(Key::Down,at(0,0),1);
     for(size_t i=0;i<mod::trapopts::indexOf("weather");++i)x.key(Key::Right,at(0,0),1);
     x.key(Key::Down,at(0,0),1);x.key(Key::Right,at(0,0),1);x.key(Key::Right,at(0,0),1);   // value 1: off
     assert(x.rowLine(size_t(jobeditor::Page::Traps),x.row())=="edit spawnopt 0 "+std::to_string(mod::trapopts::indexOf("weather"))+" 1");
     assert(x.body(at(0,0)).find("value: < 1 > off")!=std::string::npos&&x.body(at(0,0)).find("> weather: off:")!=std::string::npos);
     x.key(Key::Enter,at(0,0),1);flush(x,at(0,0));assert(x.draft().triggers.back().actions[0].options.get("weather")=="off");
     // A patrol route, recorded as the line is.
     uint64_t ms=10000;assert(x.apply("rec path",at(0,0),ms).ok&&x.recording());
     for(double px=0;px<=120;px+=5){ms+=1000;x.sample(at(px,0),ms);}
     r=x.apply("rec stop",at(120,0),ms+1000);assert(r.ok&&x.draft().paths.size()==1&&x.draft().paths[0].id=="r1"&&!x.draft().line);
     assert(x.apply("pathmode 1 2",at(0,0)).ok&&x.draft().paths[0].mode==jobs::PathMode::Once);
     r=x.apply("spawnopt 0 move.route 1",at(0,0));assert(r.ok&&r.line.find("not built yet: move.mode=route")!=std::string::npos);
     assert(!x.apply("spawnopt 0 move.mode route",at(0,0)).ok||x.draft().triggers.back().actions[0].options.get("move.route")=="r1");
     {std::string why;auto j=jobs::parse(x.document(),&why);assert(j&&j->paths.size()==1);
      assert(x.document().find("\"move\":{\"radius\":25,\"mode\":\"route\"")==std::string::npos);   // table order: mode, radius, route
      assert(x.document().find("\"move\":{\"mode\":\"route\",\"radius\":25,\"route\":\"r1\"}")!=std::string::npos);}
     assert(!x.apply("pathdel 1",at(0,0)).ok);   // the spawn walks it
     assert(x.apply("spawnopt 0 move.route -",at(0,0)).ok&&!x.draft().triggers.back().actions[0].options.has("move.mode")&&x.apply("pathdel 1",at(0,0)).ok);
     assert(x.valid());
     // Lifetime and respawn are built; a trap cleared sets off another trigger; the finish may need a trap beaten.
     r=x.apply("spawnopt 0 until.seconds 60",at(0,0));assert(r.ok&&r.line.find("not built")==std::string::npos);
     r=x.apply("spawnopt 0 respawn.times 3",at(0,0));assert(r.ok&&r.line.find("not built")==std::string::npos);
     r=x.apply("message 6 0 60 Wave two",at(0,0));assert(r.ok&&r.line.find("trap cleared t1")!=std::string::npos);
     assert(x.draft().triggers.back().when.kind==jobs::WhenKind::Cleared&&x.draft().triggers.back().when.ref=="t1");
     assert(!x.apply("message 6 2 60 Again",at(0,0)).ok);   // trigger 2 is the message, no spawn
     r=x.apply("defeat 1",at(0,0));assert(r.ok&&x.valid());
     {bool d=false;for(auto& o:x.draft().stages[0].objectives)d|=o.kind==jobs::ObjectiveKind::Defeat&&o.trigger=="t1";assert(d);}
     assert(x.apply("cp 10",at(150,0)).ok);   // the managed stage is rebuilt: the defeat stays
     {bool d=false;for(auto& o:x.draft().stages[0].objectives)d|=o.kind==jobs::ObjectiveKind::Defeat;assert(d);}
     {std::string why;auto j=jobs::parse(x.document(),&why);assert(j&&x.document().find("{\"defeat\":\"t1\"}")!=std::string::npos&&x.document().find("{\"cleared\":\"t1\"}")!=std::string::npos);}
     assert(x.apply("defeat 1",at(0,0)).ok);{bool d=false;for(auto& o:x.draft().stages[0].objectives)d|=o.kind==jobs::ObjectiveKind::Defeat;assert(!d);}
     assert(!x.apply("defeat 2",at(0,0)).ok);
     // The kind's own ceiling.
     r=x.apply("spawn "+std::to_string(mod::spawnkinds::indexOf("ghost"))+" 2 1 0 3 0 60 0",at(0,0));assert(!r.ok&&r.line.find("1 to 1")!=std::string::npos);}
    // ---- Polygons and height bands ----------------------------------------------------------------------------------------
    {jobeditor::Editor x;assert(x.apply("new",at(0,0),1).ok);assert(x.apply("cp 10",at(100,0)).ok);
     assert(!x.apply("poly corner",at(0,0)).ok&&!x.apply("poly close",at(0,0)).ok);   // none being placed
     assert(x.apply("poly start",at(0,0)).ok&&x.placing()&&!x.apply("poly start",at(0,0)).ok);
     assert(x.apply("poly corner",at(10,10)).ok&&!x.apply("poly corner",at(10,10)).ok);                     // the same place twice
     assert(x.apply("poly corner",at(40,10)).ok&&x.corners().size()==2);
     assert(!x.apply("poly close",at(0,0)).ok&&x.placing());                                                // two corners: not a polygon
     assert(x.apply("poly corner",at(70,10)).ok);
     {auto r=x.apply("poly close",at(0,0));assert(!r.ok&&r.line.find("in a line")!=std::string::npos&&x.placing());}   // all in a line
     assert(x.apply("poly undo",at(0,0)).ok&&x.corners().size()==2);
     assert(x.apply("poly corner",at(40,40.1),1).ok);                                                       // quantised to quarter metres
     assert(x.corners().back()[1]==40);
     {unsigned c=0;for(auto& m:x.marks(at(0,0)))c+=m.what.rfind("Corner",0)==0;assert(c==3);}                // the corners so far on the HUD
     {auto h=at(5,5);h.settled=false;assert(!x.apply("poly corner",h).ok);}                                   // a falling porter takes no corner
     {auto r=x.apply("poly close 30",at(5,5,100));assert(r.ok&&!x.placing()&&x.draft().areas.size()==1);}
     {const auto& a=x.draft().areas[0];assert(!a.circle&&a.corners.size()==3&&a.band&&a.low==70&&a.high==130&&a.id=="a1");}
     assert(x.valid()&&x.document().find("\"polygon\":[[10,10],[40,10],[40,40]]")!=std::string::npos&&x.document().find("\"y\":[70,130]")!=std::string::npos);
     {std::string why;auto j=jobs::parse(x.document(),&why);assert(j&&jobs::canonical(*j)==jobs::canonical(x.draft().stages.empty()?*j:*j)&&j->areas[0].corners.size()==3&&j->areas[0].band);}
     // A trigger fires on the polygon; the height band moves with the porter's height and comes off.
     assert(x.apply("message 0 1 30 Inside",at(0,0)).ok&&x.draft().triggers[0].when.ref=="a1");
     assert(!x.apply("band 1 0",at(0,0,0)).ok||!x.draft().areas[0].band);
     assert(x.apply("band 1 10",at(0,0,20)).ok&&x.draft().areas[0].low==10&&x.draft().areas[0].high==30);
     assert(x.apply("band 0 0",at(0,0)).ok&&!x.draft().areas[0].band);                                      // the nearest polygon, band off
     assert(!x.apply("band 1 0",at(0,0)).ok&&!x.apply("band 1 600",at(0,0)).ok&&!x.apply("band 2 5",at(0,0)).ok);
     {auto h=at(0,0);h.settled=false;assert(!x.apply("band 1 10",h).ok);}
     // Corner by corner: move, add after, delete.
     assert(x.apply("poly move 1 3",at(60,60)).ok&&x.draft().areas[0].corners[2]==(std::array<double,2>{60,60}));
     assert(x.apply("poly ins 1 1",at(25,-20)).ok&&x.draft().areas[0].corners.size()==4&&x.draft().areas[0].corners[1]==(std::array<double,2>{25,-20}));
     assert(x.apply("poly del 1 2",at(0,0)).ok&&x.draft().areas[0].corners.size()==3);
     assert(!x.apply("poly del 1 1",at(0,0)).ok&&x.draft().areas[0].corners.size()==3);                      // at least three corners
     assert(!x.apply("poly move 1 4",at(60,60)).ok&&!x.apply("poly move 2 1",at(60,60)).ok);                // no such corner or polygon
     assert(!x.apply("poly move 1 1",at(40,10)).ok);                                                         // onto its neighbour
     assert(x.apply("poly move 0 1",at(0,0)).ok);                                                            // the nearest polygon
     {jobeditor::Editor y;y.apply("new",at(0,0),1);y.apply("cp 10",at(50,0));y.apply("poly start",at(0,0));
      y.apply("poly corner",at(0,0));y.apply("poly corner",at(40,40));y.apply("poly corner",at(40,0));y.apply("poly corner",at(0,40));
      auto r=y.apply("poly close",at(0,0));assert(r.ok&&r.line.find("crosses itself")!=std::string::npos&&y.valid());   // a bow tie: allowed, with a note
      assert(!y.apply("poly corner",at(0,0)).ok);}                                                          // nothing is being placed any more
     // A circle has no height band; undo takes a closed polygon back; cancel drops the corners; 32 corners at most.
     assert(x.apply("area 20",at(5,5)).ok&&!x.apply("band 2 10",at(0,0)).ok);
     assert(x.apply("undo",at(0,0)).ok&&x.draft().areas.size()==1);
     assert(x.apply("poly start",at(0,0)).ok&&x.apply("poly cancel",at(0,0)).ok&&!x.placing()&&x.corners().empty()&&!x.apply("poly cancel",at(0,0)).ok);
     assert(x.apply("poly start",at(0,0)).ok);for(int i=0;i<32;++i)assert(x.apply("poly corner",at(i*3,(i%2)*5)).ok);
     assert(!x.apply("poly corner",at(200,200)).ok);assert(x.apply("poly cancel",at(0,0)).ok);
     // The nearest polygon by its centre; the telop's rows post the same lines.
     while(x.level()>0)x.key(Key::Back,at(0,0),1);while(x.page()!=jobeditor::Page::Areas)x.key(Key::Down,at(0,0),1);
     {bool close=false;for(size_t i=0;i<x.rows().size();++i)if(x.rows()[i].verb=="poly close"){close=true;assert(x.rowLine(size_t(jobeditor::Page::Areas),i)=="edit poly close 0");}assert(close);}
     x.key(Key::Enter,at(0,0),1);assert(x.body(at(0,0)).find("polygon 3 corners")!=std::string::npos);}
    // A polygon read from a document keeps its corners and band; the editor edits it.
    {jobeditor::Editor x;std::string why;
     const std::string doc=R"({"format":1,"name":"Poly","start":{"at":[0,0,0]},"checkpoints":[{"id":"c1","at":[50,0,0]}],"areas":[{"id":"a1","polygon":[[0,0],[20,0],[20,20],[0,20]],"y":[-5,25]}],"stages":[{"id":"s1","objectives":[{"reach":["c1"]}]}]})";
     assert(x.load(doc,&why));assert(x.draft().areas[0].band&&x.draft().areas[0].corners.size()==4);
     {auto r=x.apply("poly move 1 1",at(20,0));assert(!r.ok&&r.line.find("same place")!=std::string::npos);}   // onto its neighbour: an edge of no length
     assert(x.apply("poly del 1 4",at(0,0)).ok&&x.draft().areas[0].corners.size()==3&&x.draft().areas[0].band);
     assert(x.document().find("\"y\":[-5,25]")!=std::string::npos);
     assert(x.marks(at(0,0)).size()>=5);}
    // ---- Renaming checkpoints ----------------------------------------------------------------------------------------
    {jobeditor::Editor x;x.apply("new",at(0,0),1);x.apply("cp 10",at(40,0));x.apply("cp 10",at(80,0));
     assert(x.draft().checkpoints[1].name=="CP 2");
     assert(x.apply("cpname 2 The old bridge",at(0,0)).ok&&x.draft().checkpoints[1].name=="The old bridge"&&x.valid());
     assert(x.document().find("\"name\":\"The old bridge\"")!=std::string::npos);
     assert(x.apply("cpname 0 Gate",at(85,0)).ok&&x.draft().checkpoints[1].name=="Gate");                    // the nearest
     assert(x.apply("cpname 1",at(0,0)).ok&&x.draft().checkpoints[0].name=="CP 1");                           // no name: the default
     assert(!x.apply("cpname 3 Nope",at(0,0)).ok&&!x.apply("cpname 1 "+std::string(49,'x'),at(0,0)).ok&&!x.apply("cpname x y",at(0,0)).ok);
     assert(x.apply("cpname 1 Start gate",at(0,0)).ok&&x.apply("cpmove 1",at(0,0)).ok==false);
     assert(x.apply("cplater 1",at(0,0)).ok&&x.draft().checkpoints[1].name=="Start gate");                    // the name goes with its checkpoint
     assert(x.apply("undo",at(0,0)).ok&&x.apply("undo",at(0,0)).ok&&x.draft().checkpoints[0].name=="CP 1");
     while(x.level()>0)x.key(Key::Back,at(0,0),1);while(x.page()!=jobeditor::Page::Points)x.key(Key::Down,at(0,0),1);
     {bool r=false;for(size_t i=0;i<x.rows().size();++i)if(x.rows()[i].verb=="cpname"){r=true;assert(x.rows()[i].text&&x.rowLine(size_t(jobeditor::Page::Points),i)=="edit cpname 0");}assert(r);}}
    // ---- A trigger's who and every; changing its condition ---------------------------------------------------------------
    {jobeditor::Editor x;x.apply("new",at(0,0),1);x.apply("cp 10",at(40,0));x.apply("area 20",at(20,0));
     x.apply("message 0 0 30 Hello",at(0,0));x.apply("rain 60 3 0 20",at(0,0));
     assert(x.draft().triggers[0].who==jobs::Who::First&&x.draft().triggers[0].once&&x.draft().triggers[0].every==0);
     assert(x.apply("trigwho 1 3",at(0,0)).ok&&x.draft().triggers[0].who==jobs::Who::Team&&x.draft().triggers[1].who==jobs::Who::First);
     assert(x.apply("trigwho 0 1",at(0,0)).ok&&x.draft().triggers[1].who==jobs::Who::Each);                  // 0: the last
     assert(!x.apply("trigwho 1 4",at(0,0)).ok&&!x.apply("trigwho 3 1",at(0,0)).ok&&!x.apply("trigwho 1",at(0,0)).ok);
     assert(x.apply("trigevery 1 30",at(0,0)).ok&&!x.draft().triggers[0].once&&x.draft().triggers[0].every==30&&x.valid());
     assert(x.document().find("\"who\":\"team\",\"once\":false,\"every\":30")!=std::string::npos);
     assert(!x.apply("trigevery 1 5",at(0,0)).ok&&!x.apply("trigevery 1 4000",at(0,0)).ok&&!x.apply("trigevery 3 30",at(0,0)).ok);
     assert(x.apply("trigevery 1 0",at(0,0)).ok&&x.draft().triggers[0].once&&x.draft().triggers[0].every==0&&x.valid());
     assert(x.apply("trigevery 1 3600",at(0,0)).ok&&x.draft().triggers[0].every==3600);
     assert(x.apply("trigwhen 1 2 1 0",at(0,0)).ok&&x.draft().triggers[0].when.kind==jobs::WhenKind::Checkpoint&&x.draft().triggers[0].when.ref=="c1"&&x.valid());
     assert(x.apply("trigwhen 1 3 0 90",at(0,0)).ok&&x.draft().triggers[0].when.kind==jobs::WhenKind::After&&x.draft().triggers[0].when.seconds==90&&x.draft().triggers[0].when.ref.empty());
     assert(x.apply("trigwhen 1 9 0 5",at(0,0)).ok&&x.draft().triggers[0].when.kind==jobs::WhenKind::CasesBelow&&x.draft().triggers[0].when.cases==5&&x.valid());
     assert(!x.apply("trigwhen 1 9 0 50",at(0,0)).ok&&!x.apply("trigwhen 1 10 0 5",at(0,0)).ok&&!x.apply("trigwhen 5 3 0 5",at(0,0)).ok);
     assert(x.apply("trigwhen 1 4 0 0",at(0,0)).ok&&x.draft().triggers[0].when.kind==jobs::WhenKind::Down);
     while(x.level()>0)x.key(Key::Back,at(0,0),1);while(x.page()!=jobeditor::Page::Triggers)x.key(Key::Down,at(0,0),1);
     {bool r=false;for(size_t i=0;i<x.rows().size();++i)if(x.rows()[i].verb=="trigevery"){r=true;assert(x.rowLine(size_t(jobeditor::Page::Triggers),i)=="edit trigevery 0 0");}assert(r);}
     x.key(Key::Enter,at(0,0),1);assert(x.level()==1);}
    // ---- Several actions to a trigger ------------------------------------------------------------------------------------------
    {jobeditor::Editor x;x.apply("new",at(0,0),1);x.apply("cp 10",at(40,0));x.apply("cp 10",at(80,0));x.apply("area 20",at(20,0));
     x.apply("message 2 1 0 First",at(0,0));
     assert(!x.apply("actadd message 2 Second",at(0,0)).ok&&!x.apply("actadd nothing 1",at(0,0)).ok);          // trigger 2: none
     assert(x.apply("actadd message 1 Second line",at(0,0)).ok&&x.draft().triggers[0].actions.size()==2&&x.draft().triggers[0].actions[1].text=="Second line");
     assert(x.apply("actadd rain 1 60",at(0,0)).ok&&x.apply("actadd marker 1 30 2",at(0,0)).ok&&x.apply("actadd marker 1 30 0",at(55,0)).ok);
     assert(x.draft().triggers[0].actions[3].at.x==80&&x.draft().triggers[0].actions[4].at.x==55);
     assert(x.apply("actadd alarm 0",at(0,0)).ok&&x.apply("actadd catcher 1",at(0,0)).ok&&x.apply("actadd mules 1 3",at(0,0)).ok);   // trigger 0: the last
     assert(x.draft().triggers[0].actions.size()==8&&x.valid());
     assert(!x.apply("actadd rain 1 60",at(0,0)).ok);                                                       // eight at most
     assert(x.apply("actdel 1 8",at(0,0)).ok&&x.draft().triggers[0].actions.size()==7&&x.apply("actdel 1 0",at(0,0)).ok&&x.draft().triggers[0].actions.size()==6);
     assert(x.apply("actwhere 1 1 2",at(0,0)).ok&&x.draft().triggers[0].actions[0].where==jobs::Where::One&&x.apply("actwhere 1 7 1",at(0,0)).ok==false);
     assert(!x.apply("actwhere 1 0 1",at(0,0)).ok&&!x.apply("actwhere 1 1 3",at(0,0)).ok);
     assert(x.document().find("\"where\":\"one\"")!=std::string::npos);
    }
    {jobeditor::Editor x;x.apply("new",at(0,0),1);x.apply("cp 10",at(40,0));x.apply("message 3 0 30 Only",at(0,0));
     assert(!x.apply("actdel 1 1",at(0,0)).ok);                                                              // a trigger needs an action
     // Traps as further actions; a spawn lifts the format; the finish may need the trap beaten.
     assert(x.apply("actadd boss 1 5 0",at(0,0)).ok==false);                                                  // Higgs
     assert(x.apply("actadd boss 1 4 0",at(60,0)).ok&&x.draft().triggers[0].actions[1].boss=="titan"&&x.draft().triggers[0].actions[1].at.x==60);
     assert(x.apply("actadd mule 1 3 0",at(60,0)).ok&&!x.apply("actadd mule 1 9 0",at(0,0)).ok&&!x.apply("actadd mule 1 3 5",at(0,0)).ok);
     {const size_t k=spawnkinds::indexOf("ghost");assert(!x.apply("actadd spawn 1 "+std::to_string(k)+" 2 1 0 0",at(0,0)).ok);   // a ghost: one
      assert(x.draft().objects.empty());
      assert(x.apply("actadd spawn 1 "+std::to_string(k)+" 1 1 0 0",at(70,0)).ok&&x.draft().objects.size()==1&&x.valid());
      // What placed it deleted: the object goes with it; undone, it is back.
      const auto acts=x.draft().triggers[0].actions.size();assert(x.apply("actdel 1 "+std::to_string(acts),at(0,0)).ok&&x.draft().objects.empty());assert(x.apply("undo",at(0,0)).ok&&x.draft().objects.size()==1&&x.valid());}
     assert(x.apply("defeat 1",at(0,0)).ok&&x.valid());
     assert(x.apply("actdel 1 4",at(0,0)).ok);                                                                // the spawn goes: the defeat with it
     assert(x.valid());
     {bool d=false;for(auto& o:x.draft().stages[0].objectives)d|=o.kind==jobs::ObjectiveKind::Defeat;assert(d);}   // (the boss trap is still a trap)
     assert(x.apply("actdel 1 2",at(0,0)).ok&&x.apply("actdel 1 2",at(0,0)).ok&&x.valid());
     {bool d=false;for(auto& o:x.draft().stages[0].objectives)d|=o.kind==jobs::ObjectiveKind::Defeat;assert(!d);}  // no trap left: no defeat
     // Succeed, fail and a stage jump.
     assert(x.apply("actadd succeed 1 Well done",at(0,0)).ok&&x.apply("actadd fail 1 Too slow",at(0,0)).ok);
     assert(!x.apply("actadd succeed 1",at(0,0)).ok&&!x.apply("actadd fail 1 "+std::string(121,'x'),at(0,0)).ok);
     assert(!x.apply("actadd stage 1 2",at(0,0)).ok&&x.apply("actadd stage 1 1",at(0,0)).ok&&x.valid());}
    // A trap cannot be cleared by itself; another trigger's condition may name it.
    {jobeditor::Editor x;x.apply("new",at(0,0),1);x.apply("cp 10",at(40,0));
     assert(x.apply("spawn "+std::to_string(spawnkinds::indexOf("ghost"))+" 1 1 0 3 0 60 0",at(0,0)).ok);
     assert(!x.apply("trigwhen 1 6 0 0",at(0,0)).ok&&x.valid());
     assert(x.apply("message 3 0 30 Hi",at(0,0)).ok&&x.apply("trigwhen 2 6 1 0",at(0,0)).ok&&x.draft().triggers[1].when.ref=="t1"&&x.valid());}
    // ---- Arena: the fallback --------------------------------------------------------------------------------------------------
    {jobeditor::Editor x;x.apply("new",at(0,0),1);x.apply("cp 10",at(40,0));
     assert(!jobeditor::arenaName(287).empty()&&jobeditor::arenaName(287).find("catcher")!=std::string::npos&&jobeditor::arenaName(100)=="Replay 100");
     assert(jobeditor::arenaUnavailable(287).empty()&&!jobeditor::arenaUnavailable(293).empty()&&!jobeditor::arenaUnavailable(299).empty()&&!jobeditor::arenaUnavailable(286).empty());
     assert(!x.apply("arena 293 3 0 30",at(0,0)).ok&&!x.apply("arena 200 3 0 30",at(0,0)).ok);               // not verified; no such replay
     {auto r=x.apply("arena 287 3 0 30",at(0,0));assert(r.ok&&r.line.find("job_arena_fallback")!=std::string::npos);}
     assert(x.draft().triggers[0].actions[0].kind==jobs::ActionKind::Arena&&x.draft().triggers[0].actions[0].replay==287&&x.valid());
     assert(jobs::usesFallback(x.draft()));
     assert(x.apply("defeat 1",at(0,0)).ok&&x.valid());                                                       // the finish needs its boss beaten
     assert(x.document().find("{\"defeat\":\"t1\"}")!=std::string::npos);
     assert(x.apply("actadd arena 1 289",at(0,0)).ok&&x.draft().triggers[0].actions.size()==2&&!x.apply("actadd arena 1 293",at(0,0)).ok);
     {std::string why;auto j=jobs::parse(x.document(),&why);assert(j&&jobs::suspends(*j));}
     while(x.level()>0)x.key(Key::Back,at(0,0),1);while(x.page()!=jobeditor::Page::Traps)x.key(Key::Down,at(0,0),1);
     {bool r=false;for(size_t i=0;i<x.rows().size();++i)if(x.rows()[i].verb=="arena"){r=true;x.key(Key::Enter,at(0,0),1);}
      assert(r);}}
    // ---- Stages beyond the managed one ---------------------------------------------------------------------------------------
    {jobeditor::Editor x;x.apply("new",at(0,0),1);x.apply("cp 10",at(40,0));x.apply("cp 10",at(80,0));x.apply("area 20",at(60,0));
     assert(x.managed()&&!x.apply("obj follow 1",at(0,0)).ok&&!x.apply("stageany 1 1",at(0,0)).ok&&!x.apply("finishhere 10",at(0,0)).ok);   // Strandbox's own stage
     assert(!x.apply("stagedel 1",at(0,0)).ok);                                                               // a job needs one stage
     {auto r=x.apply("stageadd",at(0,0));assert(r.ok&&!x.managed()&&x.draft().stages.size()==2&&x.draft().stages[1].id=="s2"&&!x.valid());}
     assert(x.errors().front().find("nothing to do")!=std::string::npos);
     assert(x.apply("cp 10",at(120,0)).ok&&x.draft().stages[0].objectives[0].checkpoints.size()==2);        // the first stage is no longer rebuilt
     assert(x.apply("obj reach 2 1 0 3",at(0,0)).ok&&x.valid()&&x.draft().stages[1].objectives[0].checkpoints==std::vector<std::string>{"c3"});
     assert(x.apply("obj reach 2 0 1 1 2 3",at(0,0)).ok&&x.draft().stages[1].objectives[1].checkpoints.size()==3&&x.draft().stages[1].objectives[1].all&&!x.draft().stages[1].objectives[1].order);
     assert(!x.apply("obj reach 2 1 0 9",at(0,0)).ok&&!x.apply("obj reach 3 1 0 1",at(0,0)).ok&&!x.apply("obj reach 2 2 0 1",at(0,0)).ok&&!x.apply("obj reach 2 1 0",at(0,0)).ok);
     assert(x.apply("objdel 2 0",at(0,0)).ok&&x.draft().stages[1].objectives.size()==1&&!x.apply("objdel 2 5",at(0,0)).ok);
     assert(x.apply("obj survive 2 90 1",at(0,0)).ok&&x.draft().stages[1].objectives[1].area=="a1"&&x.apply("obj survive 2 30 0",at(0,0)).ok&&x.draft().stages[1].objectives[2].area.empty());
     assert(!x.apply("obj survive 2 0 0",at(0,0)).ok&&!x.apply("obj survive 2 30 5",at(0,0)).ok);
     assert(x.apply("obj hold 2 1 1 20",at(0,0)).ok&&!x.apply("obj hold 2 5 1 20",at(0,0)).ok&&!x.apply("obj hold 2 1 99 20",at(0,0)).ok&&x.valid());
     assert(x.apply("stageany 2 1",at(0,0)).ok&&x.draft().stages[1].any&&x.valid());
     assert(!x.apply("stageany 2 2",at(0,0)).ok&&!x.apply("stageany 5 1",at(0,0)).ok);
     // Deliver needs a finish: the draft has none (no line) until one is set.
     assert(!x.apply("obj deliver 2 3 0",at(0,0)).ok&&x.apply("obj deliver 2 3 2",at(0,0)).ok);
     assert(x.apply("finishhere 15",at(150,0)).ok&&x.draft().finish&&x.draft().finish->radius==15&&x.apply("obj deliver 2 3 0",at(0,0)).ok&&x.valid());
     // Triggers fire when a stage starts or ends; an action jumps to a stage; deleting a stage keeps the rest.
     assert(x.apply("message 7 2 0 Stage two begins",at(0,0)).ok&&x.draft().triggers.back().when.kind==jobs::WhenKind::StageStart&&x.draft().triggers.back().when.ref=="s2");
     assert(x.apply("message 8 1 0 Stage one over",at(0,0)).ok&&x.draft().triggers.back().when.kind==jobs::WhenKind::StageEnd&&x.draft().triggers.back().when.ref=="s1");
     assert(!x.apply("message 7 3 0 Nope",at(0,0)).ok&&x.valid());
     assert(x.apply("actadd stage 2 2",at(0,0)).ok&&x.valid());
     {std::string why;auto j=jobs::parse(x.document(),&why);assert(j&&j->stages.size()==2&&j->stages[1].any&&j->finish&&j->stages[1].objectives.size()>=4);}
     assert(x.apply("stagedel 2",at(0,0)).ok==true&&!x.valid());                                              // the triggers that named it say so
     assert(x.errors().front().find("s2")!=std::string::npos);
     assert(x.apply("undo",at(0,0)).ok&&x.valid());
     // Saving and reading it again keeps the stages; the editor is not managed for it.
     {jobeditor::Editor y;std::string why;assert(y.load(x.document(),&why)&&!y.managed()&&y.draft().stages.size()==2&&y.valid());
      assert(y.apply("stageadd",at(0,0)).ok&&y.draft().stages.size()==3);}
     // Rows: the list of checkpoints from..to posted whole.
     while(x.level()>0)x.key(Key::Back,at(0,0),1);while(x.page()!=jobeditor::Page::Stages)x.key(Key::Down,at(0,0),1);
     {bool r=false;for(size_t i=0;i<x.rows().size();++i)if(x.rows()[i].verb=="obj reach"){r=true;assert(x.rowLine(size_t(jobeditor::Page::Stages),i)=="edit obj reach 1 1 0 1");}assert(r);}
     x.key(Key::Enter,at(0,0),1);assert(x.body(at(0,0)).find("2 stages (yours)")!=std::string::npos);}
    // A stage in the middle: a document opened with two stages keeps them; one with a defeat of an arena.
    {jobeditor::Editor x;std::string why;
     const std::string doc=R"({"format":1,"name":"Two","start":{"at":[0,0,0]},"checkpoints":[{"id":"x","at":[10,0,0]}],"stages":[{"id":"s1","objectives":[{"reach":["x"]}]}]})";
     assert(x.load(doc,&why)&&x.managed());assert(x.apply("stageadd",at(0,0)).ok&&!x.managed()&&x.apply("obj follow 2",at(0,0)).ok==false);}   // no line: no follow
    // ---- The story catalogue -----------------------------------------------------------------------------------------------
    {jobeditor::Editor x;
     assert(!jobeditor::storyEntries().empty()&&jobeditor::storyEntries()[0].id=="boss-octopus");
     for(auto& e:jobeditor::storyEntries())assert(!e.family);
     assert(!x.apply("story",at(0,0)).ok&&!x.apply("story nothing",at(0,0)).ok);
     {auto r=x.apply("story boss-cliff2",at(0,0));assert(!r.ok&&r.line.find("not verified")!=std::string::npos&&!x.active());}   // listed, not verified: refused with its reason
     {auto r=x.apply("story boss-octopus",jobeditor::Here{});assert(r.ok&&r.effect==jobeditor::Effect::Show&&x.active()&&x.shown()&&!x.managed());}   // no place needed
     assert(x.draft().story&&x.draft().contentRef.entry=="boss-octopus"&&x.valid()&&x.draft().start.anywhere&&x.draft().id.empty());
     assert(x.status().find("story boss-octopus")!=std::string::npos);
     assert(x.document().find("\"kind\":\"story\"")!=std::string::npos&&x.document().find("\"start\":null")!=std::string::npos);
     // Rules and triggers go on top; the line and the places are the entry's own.
     assert(x.apply("rule 3 2 0 0",at(0,0)).ok&&x.apply("rule 1 2 900 0",at(0,0)).ok&&x.apply("message 3 0 30 Careful",at(0,0)).ok&&x.valid());
     assert(x.apply("name My boss fight",at(0,0)).ok&&x.apply("mode 2",at(0,0)).ok&&x.valid());
     for(const char* v:{"rec start","line clear","start 10","cp 10","finish 10","width 20","follow 1"})assert(!x.apply(v,at(0,0)).ok);
     {std::string why;auto j=jobs::parse(x.document(),&why);assert(j&&j->story&&j->restrictions.size()==2&&j->triggers.size()==1&&jobs::tier(*j)==jobs::Tier::Boss);}
     assert(x.apply("dry",at(0,0)).ok);assert(x.dryRunDocument().find("\"kind\":\"story\"")!=std::string::npos);assert(x.apply("back",at(0,0)).ok);
     assert(x.apply("copy",at(0,0)).ok);
     // A standard order by its id; a new job leaves the story job.
     assert(x.apply("story order-36330",at(0,0)).ok&&x.draft().contentRef.entry=="order-36330"&&x.valid());
     assert(x.apply("story order-1f2a",at(0,0)).ok&&x.valid()&&x.draft().contentRef.entry=="order-1f2a");
     assert(!x.apply("story order-",at(0,0)).ok&&!x.apply("story order-zz",at(0,0)).ok);
     assert(x.apply("new",at(0,0)).ok&&!x.draft().story&&x.managed()&&x.apply("cp 10",at(40,0)).ok);
     // The story job opened again from its document keeps its kind.
     assert(x.apply("story boss-titan",at(0,0)).ok);{jobeditor::Editor y;std::string why;assert(y.load(x.document(),&why)&&y.draft().story&&!y.managed()&&y.valid());}
     // The Story page: a picker over the entries, a text row for an order; the rows post the same lines.
     while(x.level()>0)x.key(Key::Back,at(0,0),1);while(x.page()!=jobeditor::Page::Story)x.key(Key::Down,at(0,0),1);
     assert(x.rows().size()==2&&x.rowLine(size_t(jobeditor::Page::Story),0)=="edit story boss-octopus"&&x.rows()[1].text);
     x.key(Key::Enter,at(0,0),1);x.key(Key::Enter,at(0,0),1);assert(x.body(at(0,0)).find("entry: < 1 >")!=std::string::npos&&x.body(at(0,0)).find("Boss Battle: the first catcher")!=std::string::npos);}
    // ---- The draft as things in the world (the free camera's edits) -------------------------------------------------------------
    {jobeditor::Editor x;x.apply("new",at(0,0),1);auto ok=[&](const std::string& l){return x.apply(l,at(0,0)).ok;};
     assert(!ok("moveto 1 2 3")&&!ok("put dragon 1 2 3")&&!ok("put mule 1 2")&&!ok("put mule 1 2 x"));
     assert(ok("put checkpoint 50 10 0")&&ok("put checkpoint 100 10 0")&&x.valid()&&x.draft().checkpoints.size()==2&&x.draft().stages[0].objectives[0].checkpoints.size()==2);
     // Enemies placed with no trigger come when a runner is near: a trigger each.
     assert(ok("put mule 60 10 5 3")&&ok("put soldier 70 10 5")&&x.valid()&&x.draft().objects.size()==2&&x.draft().objects[0].spawn.count==3);
     assert(x.draft().triggers.size()==2&&x.draft().triggers[0].when.kind==jobs::WhenKind::Near&&x.draft().triggers[0].actions.size()==1&&x.draft().triggers[1].actions[0].object==x.draft().objects[1].id);
     const auto mule=x.draft().objects[0].id,soldier=x.draft().objects[1].id;assert(x.selected()==std::vector<std::string>{soldier});
     // Pointed at from above, moved, and taken back in one step though the drag went through many places.
     assert(ok("pick 60 110 5 60 100 5")&&x.selected()==std::vector<std::string>{mule});
     assert(ok("drag begin"));for(int i=1;i<=20;++i)assert(ok("moveto "+std::to_string(60+i)+" 10 5"));assert(ok("drag end")&&x.draft().objects[0].spawn.at.x==80&&x.draft().triggers[0].actions[0].at.x==80);
     assert(ok("undo")&&x.draft().objects[0].spawn.at.x==60&&x.draft().triggers[0].actions[0].at.x==60);
     assert(ok("pickadd 70 110 5 70 100 5")&&x.selected().size()==2&&ok("group")&&ok("sel none")&&ok("sel "+mule)&&x.selected().size()==2);
     assert(ok("dup 160 10 5")&&x.draft().objects.size()==4&&x.draft().objects[3].spawn.at.x==170&&x.draft().objects[2].group!=x.draft().objects[0].group&&x.draft().triggers.size()==4&&x.valid());
     {const auto d=x.apply("del",at(0,0));assert(d.ok&&d.line.find("trigger")==std::string::npos);}assert(x.draft().objects.size()==2&&x.draft().triggers.size()==2&&x.valid()&&x.selected().empty());
     assert(ok("sel next")&&x.selected().front()=="start"&&!ok("del")&&ok("moveto 5 10 5")&&x.draft().start.at.x==5&&x.draft().start.radius==10);
     // Deleting an area takes the trigger it set off with it, and says so; undo brings both back.
     assert(ok("put area 90 10 0")&&ok("size 40")&&x.draft().areas[0].radius==40);const auto area=x.draft().areas[0].id;
     assert(ok("message 0 0 0 Careful")&&x.draft().triggers.size()==3&&x.valid());assert(ok("sel "+area));
     {const auto r=x.apply("del",at(0,0));assert(r.ok&&r.line.find("What hung on it is gone too")!=std::string::npos&&x.valid()&&x.draft().triggers.size()==2&&x.draft().areas.empty());}
     assert(ok("undo")&&x.draft().triggers.size()==3&&x.draft().areas.size()==1&&x.valid());
     // A structure stands by itself: no trigger, its facing kept, and it goes through the document unchanged.
     {const auto triggers=x.draft().triggers.size();assert(ok("put shelter 70 10 30")&&ok("turn 90")&&x.valid()&&x.draft().triggers.size()==triggers&&x.draft().objects.back().structure=="shelter"&&x.draft().objects.back().yaw==90);
      jobeditor::Editor y;std::string why;assert(y.load(x.document(),&why)&&y.things()==x.things());assert(ok("dup 90 10 30")&&ok("del")&&ok("undo")&&ok("undo")&&ok("undo")&&ok("undo"));}
     // The game's own scenery stands by itself too: another look in its place, raised, tilted, and the same after the document.
     {jobeditor::Editor d;auto go=[&](const std::string& l,uint64_t t=0){return d.apply(l,at(0,0),t).ok;};auto last=[&]()->const jobs::Object&{return d.draft().objects.back();};
      assert(go("new")&&go("put checkpoint 5 10 5")&&go("put scenery:mnmd_tent_p017 70 10 30 90")&&last().structure=="scenery:mnmd_tent_p017"&&last().yaw==90&&d.draft().triggers.empty()&&!go("put scenery:no_such_thing 1 1 1"));
      assert(go("set look scenery:mnmd_tent_p002")&&go("set lift 15")&&go("set tilt -20")&&last().structure=="scenery:mnmd_tent_p002"&&last().lift==15&&last().tilt==-20&&last().yaw==90&&!go("set look shelter")&&d.things().back().radius>25);
      assert(last().shine.empty()&&go("set shine red")&&last().shine=="red"&&jobs::formatOf(d.draft())==jobs::FormatStory&&!go("set shine pink")&&go("set shine off")&&last().shine=="off"&&go("set shine own")&&last().shine.empty()&&jobs::formatOf(d.draft())==jobs::FormatPlain);   // it shines, in a colour
      assert(go("set tilt 400")&&last().tilt==90&&go("undo")&&last().tilt==-20);
      {   // it moves: how, how far, how long; what cannot be of its kind changes nothing; back at rest it is the plain job again
       const auto rest=d.document();const auto id=last().id;const auto m=[&]()->const movekinds::Moves&{return last().moves;};
       assert(go("set moves slide")&&m().as=="slide"&&m().on>=30&&m().on%10==0&&m().wait==2&&!m().told&&jobs::formatOf(d.draft())==jobs::FormatStory&&d.valid()&&!go("set moves sideways")&&!go("set moveit 3")&&!go("set moveon far"));
       assert(go("set moveon -40")&&go("set moveside 25")&&go("set moveup 9999")&&go("set moveturn 90")&&go("set movefor 7")&&go("set moverest 0")&&go("set moveafter 3")&&m().on==-40&&m().side==25&&m().up==2000&&m().turn==90&&m().seconds==7&&m().wait==0&&m().after==3);
       assert(go("set movefar 1")&&!m().far&&go("set moves door")&&m().as=="door"&&m().on==0&&m().turn==90&&go("set movefar 1")&&m().far&&go("set moveon 50")&&m().on==0&&go("set moveturn 0")&&m().turn==90&&go("set moveturn -110")&&m().turn==-110);
       assert(go("set moves round")&&m().turn==360&&go("set moveon -50")&&m().on==0&&go("set moveon 50")&&m().on==50&&go("set moveturn -360")&&go("set moves mill")&&go("set moveon 50")&&m().on==0&&m().turn==360);
       {jobeditor::Editor y;std::string why;assert(y.load(d.document(),&why)&&y.things()==d.things()&&y.draft().objects.back().moves==m());}
       // Told: by an area each time somebody walks in, by enemies once they are beaten; with nothing that tells it, it moves all the time again.
       assert(go("put area 60 10 0"));const auto area=d.draft().areas.back().id;assert(go("put mule 40 10 0"));const auto foe=d.draft().objects.back().id;
       auto piece=[&]()->const jobs::Object&{for(auto& o:d.draft().objects)if(o.id==id)return o;return d.draft().objects[0];};
       auto told=[&](const char* by)->const jobs::Trigger*{for(auto& t:d.draft().triggers)for(auto& a:t.actions)if(a.kind==jobs::ActionKind::Move&&a.object==id&&t.when.ref==by)return &t;return nullptr;};
       assert(go("sel "+area)&&go("link "+id)&&piece().moves.told&&told(area.c_str())&&!told(area.c_str())->once&&told(area.c_str())->every==1&&d.valid()&&scenejob::tellers(d.draft(),id)==std::vector<std::string>{area});
       assert(go("sel "+id)&&go("link "+foe)&&scenejob::tellers(d.draft(),id).size()==2&&scenejob::links(d.draft()).size()==2&&d.valid());
       {jobeditor::Editor y;std::string why;assert(y.load(d.document(),&why)&&y.document()==d.document());}
       assert(go("link "+foe));assert(go("link "+area));assert(!piece().moves.told);assert(d.valid());assert(go("link "+area));assert(piece().moves.told);assert(go("sel "+area));assert(go("del"));assert(!piece().moves.told);assert(d.valid());   // its area gone: nothing says so any more
       assert(go("undo")&&piece().moves.told&&go("sel "+id)&&go("set moves no")&&!piece().moves.any()&&scenejob::tellers(d.draft(),id).empty()&&d.valid()&&!go("link "+area));
       assert(go("sel "+area)&&go("del")&&go("sel "+foe)&&go("del")&&go("sel "+id));assert(jobs::formatOf(d.draft())==jobs::FormatPlain);(void)rest;}
      {   // along a route: its first point lies ahead of the piece, more are placed; what goes along together has one route, one speed and is told together; a copy has a route of its own; the last one that stays takes it away
       jobeditor::Editor r;auto run=[&](const std::string& l){return r.apply(l,at(0,0),0).ok;};const auto one=[&](const std::string& id)->const jobs::Object&{for(auto& o:r.draft().objects)if(o.id==id)return o;return r.draft().objects.at(0);};
       assert(run("new")&&run("put checkpoint 5 10 5")&&run("put scenery:mnmd_tent_p017 70 10 30 90"));const auto a=r.draft().objects.back().id;const auto& ways=r.draft().paths;
       assert(run("set moves route")&&one(a).moves.as=="route"&&ways.size()==1&&one(a).moves.path==ways[0].id&&one(a).moves.wait==3&&one(a).moves.pace==movekinds::PaceDefault);
       assert(ways[0].mode==jobs::PathMode::Pingpong&&ways[0].decoded.size()==2&&ways[0].decoded[0].x==70&&ways[0].decoded[1].x>=82&&std::fabs(ways[0].decoded[1].z-30)<.1&&r.valid()&&jobs::formatOf(r.draft())==jobs::FormatParty);
       assert(run("set movepace 9000")&&one(a).moves.pace==movekinds::PaceMax&&run("set movelevel 1")&&one(a).moves.level&&run("set moverest 0")&&run("set moveafter 4")&&one(a).moves.after==4&&run("set route loop")&&ways[0].mode==jobs::PathMode::Loop);
       {const auto was=one(a).moves;run("set moveturn 40");run("set movefor 9");run("set moveon 50");assert(one(a).moves==was);}
       assert(run("sel "+a)&&run("put patrol 120 10 60")&&ways[0].decoded.size()==3&&r.valid());{jobeditor::Editor y;std::string why;assert(y.load(r.document(),&why)&&y.document()==r.document()&&y.things()==r.things());}
       assert(run("sel "+a)&&run("moveto 60 10 20")&&ways[0].decoded[0].x==60&&ways[0].decoded[1].x>=82);
       assert(run("put scenery:mnmd_tent_p002 64 10 24"));const auto b=r.draft().objects.back().id;assert(run("set moves slide")&&run("seladd "+a)&&run("set moves route")&&ways.size()==1&&one(b).moves==one(a).moves);
       assert(run("sel "+b)&&run("set movepace 20")&&one(a).moves.pace==20&&one(b).moves.pace==20&&run("set movetrain 1")&&one(a).moves.train&&one(b).moves.train&&r.valid());
       assert(run("put area 5 10 60"));const auto area=r.draft().areas.back().id;assert(run("link "+b)&&one(a).moves.told&&one(b).moves.told&&scenejob::brings(r.draft(),area,a)&&r.valid()&&run("link "+a)&&!one(a).moves.told&&!one(b).moves.told&&r.draft().triggers.empty());
       assert(run("link "+a)&&run("put scenery:mnmd_tent_p002 56 10 24"));const auto c=r.draft().objects.back().id;assert(run("seladd "+a)&&run("set moves route")&&one(c).moves.told&&one(c).moves==one(a).moves&&r.valid());
       assert(run("sel "+a)&&run("seladd "+b)&&run("dup 200 10 100")&&ways.size()==2);{const auto l=r.selected();assert(l.size()==2&&one(l[0]).moves.path==ways[1].id&&one(l[1]).moves.path==ways[1].id&&std::fabs(ways[1].decoded[1].x-ways[0].decoded[1].x-(ways[1].decoded[0].x-ways[0].decoded[0].x))<.2&&r.valid());}
       assert(run("del")&&ways.size()==1&&run("sel "+a)&&run("set moves no")&&ways.size()==1&&one(b).moves.any()&&run("sel "+b)&&run("seladd "+c)&&run("set moves door")&&ways.empty()&&one(b).moves.as=="door"&&r.valid());
       // With somebody near: it waits for them and has no other rest, and the job is done once it is there, until the rules say otherwise.
       assert(run("sel none")&&run("put scenery:assh_vhcl_p011 200 10 200 90"));const auto w=r.draft().objects.back().id;assert(run("set moves route")&&one(w).moves.wait==3&&scenejob::escorted(r.draft(),w).empty()&&run("set movewith 12")&&one(w).moves.with==12&&one(w).moves.wait==0&&scenejob::escorted(r.draft(),w)==w&&r.valid());
       assert(run("set movewith 1")&&one(w).moves.with==escort::NearMin&&run("set moverest 9")&&one(w).moves.wait==0&&run("set escort 0")&&scenejob::escorted(r.draft(),w).empty()&&run("set movewith 30")&&one(w).moves.with==30&&scenejob::escorted(r.draft(),w).empty()&&run("set escort 1")&&scenejob::escorted(r.draft(),w)==w&&r.valid());
       {jobeditor::Editor y;std::string why;assert(y.load(r.document(),&why)&&y.document()==r.document()&&scenejob::escorted(y.draft(),w)==w);}
       assert(run("set movewith 0")&&!one(w).moves.with&&scenejob::escorted(r.draft(),w).empty()&&!run("set escort 1")&&r.valid()&&run("set movewith 12")&&run("del")&&r.valid());for(auto& st:r.draft().stages)for(auto& o:st.objectives)assert(o.kind!=jobs::ObjectiveKind::Escort);}
      jobeditor::Editor y;std::string why;assert(y.load(d.document(),&why)&&y.things()==d.things());
      assert(go("put shelter 90 10 30")&&!go("set lift 5",9)==false&&last().lift==0);   // only scenery is raised
      // On a slope it is sunk until no corner hangs over the ground, there and where it goes, until its height is set by hand; over an edge it is not.
      d.ground([](double x,double,double)->std::optional<double>{return x>1000?-90:10-x*.1;});
      assert(go("new")&&go("put scenery:ruin_buld_p005 0 10 0")&&last().lift<=-9&&last().lift>=-13);{const int was=last().lift;assert(go("turn 90")&&last().lift<0&&go("moveto 40 6 0")&&last().lift<0&&last().lift>=-13&&go("moveto 2000 6 0")&&last().lift==0&&go("moveto 0 10 0")&&go("turn -90")&&last().lift==was);}
      assert(go("set lift 20")&&go("moveto 40 6 0")&&last().lift==20);
      // A row of it: end to end to its right, each on its own ground, longer and shorter again, moved as one; back is one step.
      d.ground([](double x,double,double)->std::optional<double>{return x*.05;});
      assert(go("new")&&go("put scenery:mnmd_fenc_p013 0 0 0 90",90000)&&d.inRow()==1&&go("set row 5",100000)&&d.inRow()==5&&d.draft().objects.size()==5);
      {const auto* k=scenerykinds::find("scenery:mnmd_fenc_p013");const auto& o=d.draft().objects;assert(std::fabs(o[4].spawn.at.x)<.3&&std::fabs(o[4].spawn.at.z+4*k->w*.099)<.3&&!o[0].group.empty()&&o[0].group==o[4].group);}
      assert(go("set row 3",100500)&&d.draft().objects.size()==3&&go("turn 90",110000)&&go("moveto 50 2.5 0",120000)&&std::fabs(d.draft().objects[0].spawn.at.y-2.5)<.3&&d.inRow()==3&&go("set row 1",130000)&&d.draft().objects.size()==1);
      assert(go("undo")&&d.draft().objects.size()==3&&go("undo")&&go("undo")&&go("undo")&&d.draft().objects.size()==1&&!go("set row 99"));
      // What was put on top of it goes along on top of it, though the ground where they go is another.
      d.ground([](double,double,double)->std::optional<double>{return 4;});
      assert(go("new")&&go("put look:camp_tent 9 10 0")&&go("del")&&go("put scenery:mnmd_tent_p002 0 10 0")&&go("put resins 3 14 2")&&go("put resins 60 10 0"));const auto o=d.draft().objects;assert(o.size()==3);
      assert(go("sel "+o[2].id)&&go("seladd "+o[0].id)&&go("seladd "+o[1].id)&&go("moveto 160 10 0"));const auto& m=d.draft().objects;assert(m[0].spawn.at.y==4&&m[1].spawn.at.y==8&&m[1].spawn.at.x==103);}
     // Cargo and a delivery point: the job is to bring all of it there, however much is added, moved or taken away.
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const char* l){return d.apply(l,at(0,0)).ok;};
      assert(go("put resins 20 10 0")&&!d.valid()&&go("put finish 80 10 0")&&d.valid()&&d.draft().stages[0].objectives.size()==1);
      const auto& o=[&]()->const jobs::Objective&{return d.draft().stages[0].objectives.back();};
      assert(o().kind==jobs::ObjectiveKind::Deliver&&o().cases==1&&o().to=="finish"&&d.draft().triggers.empty());
      assert(go("put metals 25 10 0")&&o().cases==2&&go("dup 30 10 0")&&o().cases==3&&go("del")&&o().cases==2);
      assert(go("put finish 90 10 0")&&d.draft().finish->at.x==90&&go("size 20")&&d.draft().finish->radius==20&&go("put checkpoint 50 10 0")&&d.draft().stages[0].objectives.size()==2&&d.valid());
      std::string why;jobeditor::Editor y;assert(y.load(d.document(),&why)&&y.things()==d.things());assert(y.apply("put resins 40 10 0",at(0,0)).ok&&y.draft().stages[0].objectives.back().cases==3);
      assert(go("put truck 10 10 10")&&go("turn 90")&&d.draft().objects.back().vehicle=="truck"&&d.draft().objects.back().yaw==90&&d.valid());{jobeditor::Editor z;assert(z.load(d.document(),&why)&&z.things()==d.things());}
      assert(go("sel finish")&&go("del")&&!d.draft().finish&&d.valid()&&d.draft().stages[0].objectives.size()==1);}
     // What everybody begins with, everybody brings; what lies there for all is a goal beside it. One more is one more of the first kind, one less takes the last away.
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const char* l){return d.apply(l,at(0,0)).ok;};auto given=[&]{std::string r;for(auto& g:d.draft().start.give)r+=(r.empty()?"":" ")+std::to_string(g.count)+g.item;return r;};
      const auto goals=[&]{std::string r;for(auto& o:d.draft().stages[0].objectives)r+=std::string(r.empty()?"":" ")+(o.kind==jobs::ObjectiveKind::Deliver?"":"?")+std::to_string(o.cases)+(o.all?"each":"");return r;};
      assert(!go("set giveof metals")&&go("set give 3")&&given()=="3resins_small"&&!d.valid()&&go("put finish 80 10 0")&&d.valid()&&goals()=="3each");
      assert(go("set giveof metals")&&given()=="3metals"&&!go("set giveof rifle")&&!go("set giveof nothing")&&!go("set give 21")&&!go("set give -1")&&go("set give 20")&&goals()=="20each"&&go("set give 3"));
      assert(go("put resins 20 10 0")&&goals()=="1 3each"&&go("dup 30 10 0")&&goals()=="2 3each"&&d.valid());
      std::string why;jobeditor::Editor y;assert(y.load(d.document(),&why)&&y.managed()&&y.document()==d.document()&&y.apply("set give 4",at(0,0)).ok&&y.draft().stages[0].objectives.back().cases==4);
      {std::string t=d.document();const std::string was="{\"item\":\"metals\",\"count\":3}";const auto i=t.find(was);assert(i!=std::string::npos);t.replace(i,was.size(),"{\"item\":\"metals\",\"count\":1},{\"item\":\"ceramics\",\"count\":2}");assert(d.load(t,&why)&&d.managed());}   // as somebody made it in the browser
      assert(go("set give 5")&&given()=="3metals 2ceramics"&&go("set give 4")&&given()=="3metals 1ceramics"&&go("set give 2")&&given()=="2metals"&&go("undo")&&go("set giveof chemicals")&&given()=="4chemicals"&&goals()=="2 4each");
      // Handle with care is for all there is to bring, and stays while crates come and go.
      assert(go("set care 75")&&jobs::careOf(d.draft())==75&&go("set give 5")&&goals()=="2 5each");for(auto& o:d.draft().stages[0].objectives)assert(o.care==75);
      assert(!go("set care 101")&&go("set give 4")&&go("set care 0")&&!jobs::careOf(d.draft()));
      assert(go("set give 0")&&given().empty()&&goals()=="2"&&go("undo")&&goals()=="2 4each"&&go("sel finish")&&go("del")&&goals().empty()&&!d.valid());}
     // An enemy comes when someone enters the area or gets to the checkpoint it is linked with; again, and it comes by itself.
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const std::string& l){return d.apply(l,at(0,0)).ok;};
      assert(go("put checkpoint 50 10 0")&&go("put area 100 10 0"));const auto area=d.draft().areas[0].id,cp=d.draft().checkpoints[0].id;
      assert(go("put mule 120 10 0"));const auto m=d.draft().objects[0].id;assert(go("put mule 130 10 0"));const auto n=d.draft().objects[1].id;assert(d.draft().triggers.size()==2);
      const auto was=d.document();assert(go("sel "+area)&&go("link "+m)&&go("link "+n)&&d.valid());
      assert(d.draft().triggers.size()==1&&d.draft().triggers[0].when.kind==jobs::WhenKind::Enter&&d.draft().triggers[0].when.ref==area&&d.draft().triggers[0].actions.size()==2&&d.selected().front()==area);
      std::string why;jobeditor::Editor y;assert(y.load(d.document(),&why)&&scenejob::links(y.draft()).size()==2);
      assert(go("link "+m)&&d.draft().triggers.size()==2&&d.draft().triggers.back().when.kind==jobs::WhenKind::Near&&go("undo")&&go("undo")&&go("undo")&&d.document()==was);
      assert(go("sel "+m)&&go("link "+cp)&&d.draft().triggers.size()==2&&d.valid()&&!go("link "+area+"x")&&go("sel "+area)&&!go("link "+cp));
      assert(go("sel "+cp)&&go("del")&&d.draft().triggers.size()==2);for(auto& t:d.draft().triggers)assert(t.when.kind==jobs::WhenKind::Near);}   // the place gone: it comes by itself again
     // One group after another: the second comes once the first is beaten, never round in a circle; the first gone, the second comes by itself.
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const std::string& l){return d.apply(l,at(0,0)).ok;};assert(go("put checkpoint 50 10 0")&&go("put area 100 10 0"));const auto area=d.draft().areas[0].id;
      std::string id[3];for(int i=0;i<3;++i){assert(go("put mule "+std::to_string(120+20*i)+" 10 0"));id[i]=d.draft().objects.back().id;}
      auto of=[&](const std::string& o){const jobs::Trigger* r=nullptr;unsigned n=0;for(auto& t:d.draft().triggers)for(auto& a:t.actions)if(a.object==o){r=&t;++n;}assert(n==1);return *r;};
      assert(go("sel "+area)&&go("link "+id[0])&&go("link "+id[1])&&of(id[0]).id==of(id[1]).id);              // both come with the area: the first gets a trigger of its own
      assert(go("sel "+id[0])&&go("link "+id[2])&&d.valid()&&of(id[2]).when.kind==jobs::WhenKind::Cleared&&of(id[2]).when.ref==of(id[0]).id&&of(id[0]).id!=of(id[1]).id&&of(id[0]).when.ref==area&&of(id[0]).actions.size()==1);
      assert(scenejob::links(d.draft()).size()==3&&go("sel "+id[2])&&!go("link "+id[0])&&!go("link "+id[2]));
      std::string why;jobeditor::Editor y;assert(y.load(d.document(),&why)&&y.document()==d.document());
      assert(go("sel "+id[0])&&go("link "+id[2])&&of(id[2]).when.kind==jobs::WhenKind::Near&&go("link "+id[2])&&go("del")&&d.valid()&&of(id[2]).when.kind==jobs::WhenKind::Near&&d.draft().objects.size()==2);}
     // What brings a group nothing is linked with: someone near, a time, BTs that catch someone, one who goes down. A link replaces it, and what waits for the group still does.
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const std::string& l){return d.apply(l,at(0,0)).ok;};using C=scenejob::Comes;using W=jobs::WhenKind;assert(go("put checkpoint 50 10 0")&&go("put area 100 10 0")&&go("put mule 120 10 0")&&go("put mule 150 10 0"));
      const auto area=d.draft().areas[0].id,a=d.draft().objects[0].id,b=d.draft().objects[1].id;auto of=[&](const std::string& o){const jobs::Trigger* r=nullptr;unsigned n=0;for(auto& t:d.draft().triggers)for(auto& x:t.actions)if(x.object==o){r=&t;++n;}assert(n==1);return *r;};
      auto how=[&](const std::string& o){const auto c=scenejob::coming(d.draft(),o);return c?int(c->how):-1;};
      assert(how(a)==int(C::Near)&&go("sel "+a)&&go("set comes caught")&&d.valid()&&how(a)==int(C::Caught)&&of(a).when.kind==W::Caught&&of(a).once&&how(b)==int(C::Near)&&d.selected().front()==a);
      assert(go("set after 300")&&how(a)==int(C::After)&&scenejob::coming(d.draft(),a)->seconds==300&&!of(a).when.sinceStage&&!go("set after 0")&&!go("set comes never")&&go("set comes down")&&of(a).when.kind==W::Down&&d.valid());
      assert(go("set goal 1")&&go("sel "+b)&&go("set comes after")&&scenejob::coming(d.draft(),b)->seconds==scenejob::AfterDefault&&scenejob::goals(d.draft()).count(a)&&d.valid());
      assert(go("sel "+a)&&go("link "+b)&&how(b)==-1&&go("set comes caught")&&of(b).when.ref==of(a).id&&scenejob::goals(d.draft()).count(a)&&d.valid());   // the second still comes once the first is beaten
      assert(go("sel "+area)&&go("link "+a)&&how(a)==-1&&of(a).when.kind==W::Enter&&go("link "+a)&&how(a)==int(C::Near));
      std::string why;jobeditor::Editor y;assert(y.load(d.document(),&why)&&y.document()==d.document());
      // Brought by two triggers of which others wait: one is left, and they wait for that one.
      auto j=d.draft();for(auto& t:j.triggers)if(t.actions.size()==1&&t.actions[0].object==a){auto t2=t;t2.id="x9";t2.when.kind=W::After;t2.when.seconds=9;j.triggers.push_back(t2);auto t3=t2;t3.id="x8";t3.actions[0]=j.objects[1].spawn;t3.actions[0].object=b;t3.when=jobs::When();t3.when.kind=W::Cleared;t3.when.ref="x9";j.triggers.push_back(t3);break;}
      assert(scenejob::setComing(j,a,{C::Down}));std::string by;for(auto& t:j.triggers)for(auto& x:t.actions)if(x.object==a){assert(by.empty()&&t.when.kind==W::Down);by=t.id;}
      bool waits=false;for(auto& t:j.triggers)waits|=t.when.kind==W::Cleared&&t.when.ref==by;assert(waits);
      // A table that is full stays as it was.
      auto full=d.draft();for(unsigned k=0;full.triggers.size()<jobs::TriggersMax;++k){jobs::Trigger t;t.id="f"+std::to_string(k);t.when.kind=W::After;t.when.seconds=5;jobs::Action m;m.text="x";t.actions={m};full.triggers.push_back(t);}
      for(auto& t:full.triggers)if(t.id=="f0"){auto x=full.objects[0].spawn;x.object=a;t.actions.push_back(x);}
      for(auto i=full.triggers.begin();i!=full.triggers.end();)if(i->id!="f0"&&i->actions.size()==1&&i->actions[0].object==a){i->actions[0].object.clear();i->actions[0].kind=jobs::ActionKind::Message;i->actions[0].text="y";++i;}else ++i;
      const auto before=full.triggers.size();assert(!scenejob::setComing(full,a,{C::Caught})&&full.triggers.size()==before);bool still=false;for(auto& t:full.triggers)for(auto& x:t.actions)still|=x.object==a;assert(still);}
     // Who walks can come for the player from wherever he is; anything else again, and all of that is gone. Not one on his side.
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const std::string& l){return d.apply(l,at(0,0)).ok;};assert(go("put checkpoint 50 10 0")&&go("put mule 120 10 0")&&go("set behaviour follow")&&d.valid());
      auto has=[&](const char* n){return d.draft().objects.back().spawn.options.get(n);};assert(has("move.mode")=="follow"&&has("move.engage")=="30"&&has("aware")=="normal"&&d.draft().triggers.back().actions[0].options.get("move.mode")=="follow");
      assert(go("set behaviour hold")&&!d.draft().objects.back().spawn.options.has("move.mode")&&!d.draft().objects.back().spawn.options.has("move.engage")&&has("aware")=="normal"&&d.draft().objects.back().spawn.behaviour==mod::spawnkinds::Behaviour::Hold);
      assert(go("set opt.aware calm")&&go("set behaviour follow")&&has("aware")=="calm"&&d.draft().objects.back().spawn.behaviour==mod::spawnkinds::Behaviour::Roam&&go("put mule_friendly 100 10 0")&&go("set behaviour follow")&&!d.draft().objects.back().spawn.options.has("move.mode")&&d.valid());
      assert(go("put quad 150 10 0")&&go("set behaviour follow")&&!d.draft().objects.back().spawn.options.has("move.mode"));}
     // A monster that a player leads: the one there is for all of them in a convoy, each their own in a race; soldiers have a mind of their own.
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const std::string& l){return d.apply(l,at(0,0)).ok;};auto has=[&](const char* n){return d.draft().objects.back().spawn.options.get(n);};
      assert(go("put checkpoint 50 10 0")&&go("put titan 120 10 0")&&go("set opt.lead ride")&&has("lead")=="ride"&&has("games")=="all"&&jobs::wild(d.draft())&&d.valid()&&go("set opt.lead no")&&!d.draft().objects.back().spawn.options.has("lead")&&!jobs::wild(d.draft()));
      assert(go("put soldier 150 10 0")&&go("set opt.lead ride")&&!d.draft().objects.back().spawn.options.has("lead"));}
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const std::string& l){return d.apply(l,at(0,0)).ok;};assert(go("put checkpoint 50 10 0")&&go("sel none")&&go("set mode race")&&go("put whale 120 10 0")&&go("set opt.lead ride")&&!d.draft().objects.back().spawn.options.has("games")&&d.valid());}
     // How many of those before it are enough: half, one, all; their own number changes, and it never asks for more than there are.
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const std::string& l){return d.apply(l,at(0,0)).ok;};assert(go("put checkpoint 50 10 0")&&go("put mule 120 10 0")&&go("set count 5")&&go("put mule 150 10 0"));const auto a=d.draft().objects[0].id,b=d.draft().objects[1].id;unsigned of=9;
      assert(scenejob::after(d.draft(),b,&of)==0&&of==0&&!go("set enough 3")&&go("sel "+a)&&go("link "+b)&&scenejob::after(d.draft(),b,&of)==0&&of==5&&go("sel "+b)&&go("set enough 3")&&d.valid()&&scenejob::after(d.draft(),b,&of)==3);
      assert(go("sel "+a)&&go("set count 2")&&scenejob::after(d.draft(),b,&of)==0&&of==2&&go("sel "+b)&&go("set enough 1")&&scenejob::after(d.draft(),b,&of)==1&&go("set enough 0")&&scenejob::after(d.draft(),b,&of)==0&&d.valid());}
     // One of several: whichever comes, comes with what brought the first of them; it stays one through links, goals and deleting; each by itself again.
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const std::string& l){return d.apply(l,at(0,0)).ok;};assert(go("put checkpoint 50 10 0")&&go("put area 100 10 0"));const auto area=d.draft().areas[0].id,cp=d.draft().checkpoints[0].id;
      std::string id[4];const char* kind[]={"mule","soldier","demens","mule"};for(int i=0;i<4;++i){assert(go(std::string("put ")+kind[i]+" "+std::to_string(120+20*i)+" 10 0"));id[i]=d.draft().objects.back().id;}
      auto of=[&](const std::string& o){const jobs::Trigger* r=nullptr;unsigned n=0;for(auto& t:d.draft().triggers)for(auto& a:t.actions)if(a.object==o){r=&t;++n;}assert(n==1);return *r;};auto n=[&](int i){return scenejob::picks(d.draft(),id[i]);};
      auto all=[&]{assert(go("sel "+id[0])&&go("seladd "+id[1])&&go("seladd "+id[2]));};
      assert(go("sel "+id[0])&&!go("set pick 1")&&go("sel "+area)&&go("link "+id[0]));all();assert(go("set pick 1")&&d.valid()&&n(0)==3&&n(2)==3&&n(3)==0&&of(id[1]).id==of(id[0]).id&&of(id[2]).when.ref==area&&d.selected().size()==3&&d.draft().triggers.size()==2);
      std::string why;jobeditor::Editor y;assert(y.load(d.document(),&why)&&y.document()==d.document()&&scenejob::picks(y.draft(),id[1])==3);
      assert(go("sel "+id[1])&&go("link "+id[3])&&d.valid()&&n(1)==3&&of(id[3]).when.kind==jobs::WhenKind::Cleared&&of(id[3]).when.ref==of(id[0]).id&&go("sel "+id[3])&&!go("link "+id[2]));   // the last comes once the one that came is beaten
      assert(go("sel "+cp)&&go("link "+id[3])&&go("sel "+id[2])&&go("set goal 1")&&scenejob::goals(d.draft())==std::set<std::string>({id[0],id[1],id[2]})&&n(0)==3&&go("set goal 0")&&scenejob::goals(d.draft()).empty());
      assert(go("sel "+area)&&go("del")&&n(0)==3&&of(id[1]).when.kind==jobs::WhenKind::Near&&go("sel "+cp)&&go("link "+id[1])&&n(0)==3&&of(id[0]).when.kind==jobs::WhenKind::Checkpoint&&go("link "+id[2])&&n(0)==3&&of(id[0]).when.kind==jobs::WhenKind::Near);
      assert(go("sel "+id[1])&&go("del")&&n(0)==2&&d.valid()&&go("undo")&&n(0)==3&&go("sel "+id[0])&&go("set pick 0")&&d.valid()&&n(0)==0&&of(id[0]).id!=of(id[1]).id&&of(id[1]).id!=of(id[2]).id&&!go("set pick 0"));}
     // Building together: what each does reaches the others, both on one thing, one deleting what the other uses; each undoes his own only.
     {struct Room {std::string text;uint64_t rev=0;} room;struct Builder {jobeditor::Editor e;uint64_t rev=0;std::string tail;};
      auto go=[&](Builder& b,const std::string& l){scene::tail()=b.tail;const bool ok=b.e.apply(l,at(0,0)).ok;scene::tail().clear();return ok;};
      auto sync=[&](Builder& b){scene::tail()=b.tail;std::string why;if(b.rev<room.rev){const bool took=b.e.take(room.text,&why);if(!took)std::fprintf(stderr,"take: %s\n",why.c_str());assert(took);b.rev=room.rev;}if(b.e.ahead()||!room.rev){room.text=b.e.text();b.rev=++room.rev;b.e.agreed();}scene::tail().clear();};
      Builder ann,bob;bob.tail="b";ann.e.apply("new",at(0,0),1);bob.e.apply("new",at(0,0),1);
      assert(go(ann,"put checkpoint 50 10 0")&&go(ann,"put mule 100 10 0"));sync(ann);bob.e.load(room.text,nullptr,true);bob.e.agreed();bob.rev=room.rev;assert(bob.e.things().size()==ann.e.things().size()&&!bob.e.ahead()&&!ann.e.ahead());
      const auto m=ann.e.draft().objects[0].id;
      // Each places something, both at once: both are there, under names of their own; Bob's undo takes back only his.
      assert(go(ann,"put truck 60 10 5")&&go(bob,"put shelter 70 10 5")&&go(bob,"put checkpoint 90 10 0"));const auto s=bob.e.draft().objects.back().id;assert(s.back()=='b');sync(ann);sync(bob);sync(ann);sync(bob);
      assert(ann.e.text()==bob.e.text()&&ann.e.draft().objects.size()==3&&ann.e.draft().checkpoints.size()==2&&ann.e.valid()&&!ann.e.ahead()&&!bob.e.ahead());const auto r=room.rev;sync(ann);sync(bob);assert(room.rev==r);
      assert(go(bob,"undo")&&bob.e.draft().checkpoints.size()==1&&bob.e.draft().objects.size()==3&&go(bob,"undo")&&bob.e.draft().objects.size()==2);sync(bob);sync(ann);assert(ann.e.draft().objects.size()==2&&jobs::vehiclesOf(ann.e.draft())==1);
      // The same MULE: one sets how many, the other what it does; then both the same thing, and whoever is later has it.
      assert(go(ann,"sel "+m)&&go(ann,"set count 5")&&go(bob,"sel "+m)&&go(bob,"set behaviour hold"));sync(ann);sync(bob);sync(ann);
      auto mule=[&](Builder& b)->const jobs::Object&{for(auto& o:b.e.draft().objects)if(o.id==m)return o;std::fprintf(stderr,"no %s in %s\n",m.c_str(),b.e.text().c_str());assert(false);return b.e.draft().objects[0];};
      assert(mule(ann).spawn.count==5&&mule(ann).spawn.behaviour==mod::spawnkinds::Behaviour::Hold&&ann.e.text()==bob.e.text()&&ann.e.selected()==std::vector<std::string>{m}&&bob.e.selected()==std::vector<std::string>{m});
      assert(go(ann,"set count 2")&&go(bob,"set count 9"));sync(ann);sync(bob);sync(ann);assert(mule(ann).spawn.count==9&&mule(bob).spawn.count==9);
      // Bob links it with an area Ann takes away meanwhile: it comes by itself again. Ann deletes what Bob changes: it stays.
      assert(go(ann,"put area 100 10 20"));const auto a=ann.e.draft().areas[0].id;sync(ann);sync(bob);assert(go(ann,"sel "+a)&&go(ann,"del")&&go(bob,"sel "+a)&&go(bob,"link "+m));sync(ann);sync(bob);sync(ann);
      assert(ann.e.text()==bob.e.text()&&ann.e.valid()&&ann.e.draft().areas.empty()&&ann.e.draft().triggers.size()==1&&ann.e.draft().triggers[0].when.kind==jobs::WhenKind::Near);
      assert(go(ann,"sel "+m)&&go(ann,"del")&&go(bob,"sel "+m)&&go(bob,"set count 3"));sync(ann);sync(bob);sync(ann);assert(mule(ann).spawn.count==3&&ann.e.text()==bob.e.text());
      assert(!ann.e.take("{}")&&ann.e.valid());
      // Three of them at random, now and then in step: in the end all have the same, it is whole, and everything that only one touched is there.
      for(unsigned seed=1;seed<=60;++seed){uint32_t x=seed*2654435761u;auto rnd=[&](unsigned n){x^=x<<13;x^=x>>17;x^=x<<5;return x%n;};
       Room was=room;room={};Builder b[3];b[1].tail="b";b[2].tail="c";b[0].e.apply("new",at(0,0),1);go(b[0],"put checkpoint 50 10 0");sync(b[0]);for(int i=1;i<3;++i){b[i].e.load(room.text,nullptr,true);b[i].e.agreed();b[i].rev=room.rev;}
       std::set<std::string> placed;
       for(int k=0;k<60;++k){auto& y=b[rnd(3)];const auto t=y.e.things();const auto& any=t[rnd(unsigned(t.size()))].id;const std::string p=" "+std::to_string(40+rnd(300))+" 10 "+std::to_string(rnd(200));
        static const char* what[]={"mule","soldier","checkpoint","area","shelter","truck","resins","timefall","message","song:21","demens","titan"};
        switch(rnd(12)){case 0:case 1:case 2:case 3:go(y,std::string("put ")+what[rnd(12)]+p);break;case 4:go(y,"sel "+any);go(y,"moveto"+p);break;case 5:go(y,"sel "+any);go(y,"set count "+std::to_string(1+rnd(9)));break;
         case 6:{go(y,"sel "+any);go(y,"link "+t[rnd(unsigned(t.size()))].id);break;}case 7:go(y,"sel "+any);go(y,"set goal 1");break;case 8:go(y,"undo");break;case 9:if(rnd(3)==0){go(y,"sel "+any);go(y,"del");}break;case 10:go(y,"sel none");go(y,"set minutes "+std::to_string(rnd(20)));break;case 11:go(y,"sel "+any);go(y,"set song "+std::to_string(rnd(3)*21));break;}
        if(rnd(3)==0)sync(b[rnd(3)]);}
       for(int round=0;round<6;++round)for(auto& y:b)sync(y);
       const auto r2=room.rev;for(auto& y:b)sync(y);assert(room.rev==r2);assert(b[0].e.text()==b[1].e.text()&&b[1].e.text()==b[2].e.text());std::string why;assert(jobs::parse(b[0].e.text(),&why,true));
       if(!b[0].e.valid())for(auto& z:b[0].e.errors())assert(z.find("nothing to do yet")!=std::string::npos||z.find("objectives")!=std::string::npos||(std::fprintf(stderr,"seed %u: %s\n",seed,z.c_str()),false));
       room=was;}}
     // A song begins at an area, a checkpoint or with the job; another takes its place, none ends it, and it goes with its place.
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const std::string& l){return d.apply(l,at(0,0)).ok;};assert(go("put checkpoint 50 10 0")&&go("put song:21 100 10 0")&&d.valid());const auto a=d.draft().areas[0].id,c=d.draft().checkpoints[0].id;auto song=[&](const std::string& s){return scenejob::songAt(d.draft(),s);};
      assert(song(a)==21&&song(c)==0&&song("")==0&&d.draft().areas[0].radius==25&&d.draft().triggers.back().who==jobs::Who::Each&&go("set song 22")&&song(a)==22&&d.draft().triggers.size()==1&&go("sel "+c)&&go("set song 5")&&song(c)==5&&go("sel none")&&go("set song 60")&&song("")==60&&d.valid()&&d.draft().triggers.size()==3);
      std::string why;jobeditor::Editor y;assert(y.load(d.document(),&why)&&y.document()==d.document()&&jobs::tier(y.draft())==jobs::Tier::Message);
      assert(go("put mule 120 10 0")&&go("sel "+a)&&go("link "+d.draft().objects[0].id)&&song(a)==22&&go("write Listen")&&song(a)==22&&go("del")&&song(a)==0&&song("")==60&&go("undo")&&song(a)==22&&go("sel none")&&go("set song 0")&&song("")==0&&!go("set song 1000")&&!go("set song x")&&go("sel "+d.draft().objects[0].id)&&!go("set song 5"));}
     // The light of the world: the whole job's, or from an area or a checkpoint on, beside its song; whatever else is chosen, it is the whole job's.
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const std::string& l){return d.apply(l,at(0,0)).ok;};auto light=[&](const std::string& s){return scenejob::lightAt(d.draft(),s);};
      assert(go("put checkpoint 50 10 0")&&go("put song:21 100 10 0"));const auto a=d.draft().areas[0].id,c=d.draft().checkpoints[0].id;
      assert(go("set light night")&&light(a)=="night"&&light("").empty()&&scenejob::songAt(d.draft(),a)==21&&d.draft().triggers.size()==2&&jobs::formatOf(d.draft())==jobs::FormatStory&&d.valid());
      assert(go("set light own")&&light(a)=="own"&&go("sel "+c)&&go("set light alarm")&&light(c)=="alarm"&&go("sel none")&&go("set light evening")&&light("")=="evening"&&light(a)=="own"&&d.valid());
      std::string why;jobeditor::Editor y;assert(y.load(d.document(),&why)&&y.document()==d.document());
      assert(go("sel "+a)&&go("set light evening")&&scenejob::lightOver(d.draft(),a)==jobs::LightOver&&go("set lightover 60")&&scenejob::lightOver(d.draft(),a)==60&&go("set light night")&&light(a)=="night"&&scenejob::lightOver(d.draft(),a)==60&&!go("set lightover 121")&&go("set light own")&&go("sel none")&&scenejob::lightOver(d.draft(),"")==jobs::LightOver);   // another light keeps its time
      assert(go("set light own")&&light("").empty()&&!go("set lightover 9")&&go("set light frost")&&go("set light none")&&light("").empty()&&!go("set light noon")&&!go("set light"));
      assert(go("put mule 120 10 0")&&go("set light night")&&light("")=="night"&&go("undo")&&light("").empty()&&go("sel "+a)&&go("set light none")&&light(a).empty()&&scenejob::songAt(d.draft(),a)==21&&go("sel "+c)&&go("set light none")&&jobs::formatOf(d.draft())==jobs::FormatPlain);}
     // Shown while he builds: his, not the job's; only enemies, no bosses; with nothing chosen all go.
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const std::string& l){return d.apply(l,at(0,0)).ok;};assert(go("put mule 120 10 0")&&go("set opt.wait 20")&&go("put titan 200 10 0")&&go("put checkpoint 50 10 0"));const auto m=d.draft().objects[0].id,t=d.draft().objects[1].id;const auto was=d.document();
      assert(d.showsAll()&&go("sel none")&&go("set shown 0")&&go("sel "+t)&&!go("set shown 1")&&go("sel "+m)&&go("set shown 1")&&d.shownNow()==std::set<std::string>{m}&&d.document()==was&&go("set shown 0")&&d.shownNow().empty()&&go("set shown 1")&&go("sel none")&&go("set shown 0")&&d.shownNow().empty()&&!d.showsAll());
      // All of it: what is placed later too; one of them off again leaves the others.
      assert(go("set shown 1")&&d.showsAll()&&d.shownNow()==std::set<std::string>{m}&&go("put soldier 140 10 0")&&d.shownNow().size()==2&&go("set shown 0")&&!d.showsAll()&&d.shownNow()==std::set<std::string>{m}&&go("undo")&&d.document()==was);d.showNone();assert(d.shownNow().empty());
      {using mod::jobaction::standing;jobs::Job j=d.draft();for(int i=0;i<5;++i){auto o=j.objects[0];o.id="x"+std::to_string(i);o.spawn.count=20;o.spawn.at.x=120+10*i;j.objects.push_back(o);}auto gun=j.objects[0];gun.id="gun";gun.spawn.spawn="gun_ww1";gun.spawn.behaviour=mod::spawnkinds::Behaviour::Hold;j.objects.push_back(gun);
       const auto v=standing(j,{120,10,0},{});assert(v==std::set<std::string>({m,"x0","x1"})&&standing(j,{1000,10,0},{}).empty()&&standing(j,{120-300,10,0},{m}).count(m)&&!standing(j,{120-300,10,0},{}).count(m)&&!standing(j,{120-400,10,0},{m}).count(m));}   // the nearest, so many, no guns and no bosses; what stands there stays a little longer
      mod::jobaction::Facts f;f.limit=jobs::Tier::Boss;f.spawner=f.cargoCommands=true;std::string why;auto l=mod::jobaction::shown(d.draft().objects[0].spawn,0xf00001,f,&why);assert(l&&l->text.find("spawn mule 1 120 0 10")==0&&l->text.find(" tag 15728641 aware=calm")!=std::string::npos&&l->text.find("wait")==std::string::npos);
      assert(!mod::jobaction::shown(d.draft().objects[1].spawn,1,f,&why)&&why.find("boss")!=std::string::npos);f.limit=jobs::Tier::Message;assert(!mod::jobaction::shown(d.draft().objects[0].spawn,1,f,&why)&&why.find("server")!=std::string::npos);}
     // Goals: enemies that have to be beaten, and a time to stay alive for. They stay goals whatever brings them; others that come with them are not.
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const std::string& l){return d.apply(l,at(0,0)).ok;};assert(go("put mule 120 10 0")&&go("put mule 150 10 0")&&!d.valid());const auto a=d.draft().objects[0].id,b=d.draft().objects[1].id;using O=jobs::ObjectiveKind;
      auto count=[&](O k){unsigned n=0;for(auto& o:d.draft().stages[0].objectives)n+=o.kind==k;return n;};auto is=[&](std::set<std::string> v){return scenejob::goals(d.draft())==v&&d.valid();};
      assert(go("sel "+a)&&go("set goal 1")&&is({a})&&count(O::Defeat)==1&&go("put area 100 10 0"));const auto area=d.draft().areas[0].id;
      assert(go("sel "+area)&&go("link "+a)&&go("link "+b)&&is({a})&&go("sel "+b)&&go("set goal 1")&&is({a,b})&&go("sel "+a)&&go("set goal 0")&&is({b})&&go("link "+b)&&is({b}));
      std::string why;jobeditor::Editor y;assert(y.load(d.document(),&why)&&y.managed()&&scenejob::goals(y.draft())==std::set<std::string>{b}&&y.document()==d.document());
      assert(go("sel "+area)&&go("del")&&is({b})&&go("sel none")&&go("set survive 2")&&count(O::Survive)==1&&d.draft().stages[0].objectives.back().seconds==120&&go("put checkpoint 40 10 0")&&count(O::Survive)==1&&count(O::Defeat)==1&&count(O::Reach)==1);
      assert(go("sel "+b)&&go("del")&&count(O::Defeat)==0&&go("sel none")&&go("set survive 0")&&count(O::Survive)==0&&go("undo")&&count(O::Survive)==1&&go("put capture 60 10 0")&&!go("set survive 3")&&go("sel "+a)&&!go("set goal 1"));}
     // Two places bring it: with each, or once both have happened; a third joins them; one gone, the other stays; back to each.
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const std::string& l){return d.apply(l,at(0,0)).ok;};assert(go("put checkpoint 50 10 0")&&go("put area 100 10 0")&&go("put mule 120 10 0")&&go("put mule 150 10 0"));
      const auto area=d.draft().areas[0].id,cp=d.draft().checkpoints[0].id,a=d.draft().objects[0].id,b=d.draft().objects[1].id;bool all=true;
      assert(scenejob::sources(d.draft(),b,&all)==0&&!all&&go("sel "+b)&&!go("set together 1")&&go("sel "+area)&&go("link "+b)&&go("sel "+a)&&go("link "+b)&&scenejob::sources(d.draft(),b,&all)==2&&!all);
      assert(go("sel "+b)&&go("set together 1")&&d.valid()&&scenejob::sources(d.draft(),b,&all)==2&&all&&scenejob::links(d.draft()).size()==2);
      auto of=[&]{const jobs::Trigger* r=nullptr;for(auto& t:d.draft().triggers)for(auto& x:t.actions)if(x.object==b){assert(!r);r=&t;}assert(r);return *r;};assert(of().also.size()==1);
      std::string why;jobeditor::Editor y;assert(y.load(d.document(),&why)&&y.document()==d.document());
      assert(go("sel "+cp)&&go("link "+b)&&of().also.size()==2&&go("sel "+area)&&go("del")&&d.valid()&&of().also.size()==1&&go("sel "+cp)&&go("link "+b)&&of().also.empty()&&of().when.kind==jobs::WhenKind::Cleared);
      assert(go("link "+b)&&scenejob::sources(d.draft(),b,&all)==2&&!all&&go("sel "+b)&&go("set together 1")&&go("set together 0")&&scenejob::sources(d.draft(),b,&all)==2&&!all&&d.valid());}
     // A route drawn point by point from an enemy: its points are things, he keeps its first; a copy has its own; it goes with him.
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const std::string& l){return d.apply(l,at(0,0)).ok;};
      assert(!go("put patrol 10 10 0")&&go("put checkpoint 300 10 0")&&!go("put patrol 10 10 0")&&go("put mule 50 10 0"));const auto m=d.draft().objects[0].id;const auto clean=d.document();
      assert(go("put patrol 80 10 0")&&go("put patrol 80 10 30")&&go("put patrol 50 10 30")&&d.valid()&&d.selected().front()=="r1.3");
      auto p=[&]()->const std::vector<jobs::Point>&{return d.draft().paths[0].decoded;};assert(p().size()==4&&p()[0].x==50&&scenejob::routeOf(d.draft(),m)=="r1"&&d.things().size()==3+3);
      std::string why;jobeditor::Editor y;assert(y.load(d.document(),&why)&&y.things()==d.things());
      assert(go("sel r1.1")&&go("moveto 90 10 0")&&p()[1].x==90&&go("put patrol 95 10 10")&&p().size()==5&&p()[2].x==95&&go("del")&&p().size()==4);
      assert(go("sel "+m)&&go("moveto 40 10 0")&&d.draft().paths[0].decoded[0].x==40&&d.valid());
      assert(go("dup 140 10 0")&&d.draft().paths.size()==2&&d.draft().paths[1].decoded[1].x==190&&scenejob::routeOf(d.draft(),d.selected().front())=="r2"&&d.valid());
      assert(go("del")&&d.draft().paths.size()==1&&go("sel r1.1")&&go("del")&&go("sel r1.1")&&go("del")&&go("sel r1.1")&&go("del")&&d.draft().paths.empty()&&scenejob::routeOf(d.draft(),m).empty()&&d.valid());
      // Its name, the area's message, the job's name.
      assert(go("sel "+m)&&d.writing().what=="Name"&&go("write The big one")&&d.draft().objects[0].name=="The big one");
      assert(go("put message 100 10 0"));const auto a=d.draft().areas[0].id;assert(d.writing().most==jobs::MessageMax&&go("write Turn back now")&&d.valid()&&scenejob::messageOf(d.draft(),a)=="Turn back now"&&d.writing().text=="Turn back now");
      assert(go("write Too late")&&scenejob::messageOf(d.draft(),a)=="Too late"&&go("write")&&scenejob::messageOf(d.draft(),a).empty()&&d.valid());
      assert(go("sel none")&&go("write Long way home")&&d.draft().name=="Long way home"&&!go("write"));}
     // Somebody to talk to: what they say, what one can answer, and what follows from that.
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const std::string& l){return d.apply(l,at(0,0)).ok;};using W=jobs::WhenKind;using A=jobs::ActionKind;
      assert(go("put checkpoint 300 10 0")&&go("put mule 80 10 0"));const auto m=d.draft().objects[0].id;assert(!go("put person:nobody 10 10 0")&&!go("put person:sam_naked 10 10 0")&&go("put folk:prepper 10 10 0"));
      const auto p=d.selected().front();auto who=[&]()->const jobs::Object&{return *jobs::personOf(d.draft(),p);};assert(who().person=="person:prepper"&&d.valid()&&jobs::formatOf(d.draft())==6&&d.person()&&d.things().back().kind==scene::Kind::Person);
      assert(go("face 90")&&go("set pose sit")&&go("set lift 5")&&go("set looks 0")&&go("set look person:prepper_f")&&who().yaw==90&&who().pose=="sit"&&who().lift==5&&!who().looks&&who().person=="person:prepper_f"&&!go("set pose fly")&&!go("set look person:nobody")&&go("set pose stand")&&who().pose.empty());
      // Nothing can follow from somebody who has nothing to say.
      assert(!go("link "+m)&&!go("set goal 1")&&!go("set ending 1")&&d.writing().what=="Name"&&go("write Marta")&&who().name=="Marta");
      auto say=[&](const std::string& f,const std::string& t){return go("set field "+f)&&go("write "+t);};
      assert(!say("answer1","Yes")&&say("say1","You made it.")&&say("say2","Will you go round?")&&say("call","Over here!")&&say("answer1","I will")&&say("answer2","Not today")&&who().talk.lines.size()==2&&who().talk.answers[1]=="Not today"&&who().talk.call=="Over here!"&&d.valid());
      assert(go("set field say1")&&d.writing().text=="You made it."&&d.writing().most==personkinds::LineMax&&go("write So you made it.")&&who().talk.lines[0]=="So you made it."&&d.writing().what=="Name");   // one line at a time
      assert(go("set goal 1")&&d.valid()&&scenejob::mustTalk(d.draft(),p)&&go("put checkpoint 400 10 0")&&scenejob::mustTalk(d.draft(),p)&&go("sel "+p));                       // it stays when the job changes
      // With the second answer the enemies come, with the first one the job is lost; heard out, there is a message.
      assert(go("set heed 2")&&d.heeded(p)==p+"#2"&&go("link "+m)&&d.valid());{bool ok=false;for(auto& t:d.draft().triggers)for(auto& a:t.actions)ok|=a.kind==A::Spawn&&a.object==m&&t.when.kind==W::Talk&&t.when.ref==p&&t.when.answer==2;assert(ok);}
      assert(go("set heed 1")&&go("set ending 1")&&d.valid()&&scenejob::ending(d.draft(),p+"#1")==1&&go("set ending -1")&&scenejob::ending(d.draft(),p+"#1")==-1&&scenejob::ending(d.draft(),p+"#2")==0&&scenejob::ending(d.draft(),p)==0&&go("set light night")&&scenejob::lightAt(d.draft(),p+"#1")=="night");
      assert(go("set heed 0")&&say("then","Marta nods.")&&scenejob::messageOf(d.draft(),p)=="Marta nods."&&scenejob::messageOf(d.draft(),p+"#1").empty()&&d.valid());
      {bool line=false;for(auto& l:scenejob::links(d.draft()))line|=l.first==p&&l.second==m;assert(line);}
      std::string why;jobeditor::Editor y;assert(y.load(d.document(),&why)&&y.things()==d.things()&&y.document()==d.document());
      assert(go("dup 20 10 0")&&jobs::peopleOf(d.draft())==2&&go("del")&&go("sel "+p));
      // The second answer goes, and what came with it is near him again. Deleted, nothing is left of the person.
      assert(say("answer2","")&&who().talk.answers.size()==1&&d.valid());for(auto& t:d.draft().triggers)assert(t.when.kind!=W::Talk||t.when.answer<2);
      assert(say("say2","")&&!say("say1","")&&who().talk.lines.size()==1&&scenejob::mustTalk(d.draft(),p)&&d.valid());   // the last words stay while something hangs on them
      assert(go("del")&&!jobs::peopleOf(d.draft())&&d.valid());for(auto& t:d.draft().triggers)assert(t.when.kind!=W::Talk);assert(go("undo")&&jobs::peopleOf(d.draft())==1);
      for(int i=0;i<60;++i)go("put person:guard "+std::to_string(i*3)+" 10 50");assert(jobs::peopleOf(d.draft())==personkinds::PeopleMax&&d.valid());}
     // Somebody who walks: about, along a route of their own, or with whoever talked to them; where they have to get, and what happens then.
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const std::string& l){return d.apply(l,at(0,0)).ok;};using W=jobs::WhenKind;
      assert(go("put checkpoint 300 10 0")&&go("put mule 80 10 0"));const auto c=d.draft().checkpoints[0].id,m=d.draft().objects[0].id;assert(go("put person:guard 10 10 0")&&go("face 90"));
      const auto p=d.selected().front();auto who=[&]()->const jobs::Object&{return *jobs::personOf(d.draft(),p);};auto g=[&]()->const walkkinds::Walks&{return who().walks;};auto say=[&](const std::string& f,const std::string& t){return go("set field "+f)&&go("write "+t);};
      auto error=[&](const char* t){return !d.valid()&&!d.errors().empty()&&d.errors()[0].find(t)!=std::string::npos;};
      assert(!g().any()&&!go("set pace run")&&!go("set within 9")&&!go("set bring "+c)&&!go("set heed 4")&&!go("set walks along")&&!go("set walks fly")&&!go("set setsout 0")&&go("set walks no")&&d.valid());
      assert(go("set lift 5")&&go("set walks about")&&g().as=="about"&&g().within==8&&!who().lift&&go("set within 20")&&g().within==20&&!go("set within 61")&&!go("set rest 5")&&go("set pace hurry")&&g().pace=="hurry"&&!go("set pace crawl")&&!go("set setsout 0")&&d.valid());
      // Without a word to say, what is linked with them happens once they are there: and whoever walks about never is.
      assert(d.heed()==personkinds::There&&d.heeded(p)==p+"#4"&&go("link "+m)&&error("has no end")&&scenejob::tellers(d.draft(),m).empty());
      // A route: its first point ahead of them, more of them placed; back again, or there and no further.
      assert(go("set walks route")&&g().as=="route"&&g().pace=="hurry"&&g().path=="r1"&&d.draft().paths.size()==1&&d.draft().paths[0].decoded.size()==2&&std::fabs(d.draft().paths[0].decoded[1].x-18)<.3&&scenejob::routeOf(d.draft(),p)=="r1"&&error("has no end"));
      assert(go("put patrol 300 10 4")&&d.draft().paths[0].decoded.size()==3&&go("sel "+p)&&go("set route once")&&d.valid()&&d.draft().paths[0].mode==jobs::PathMode::Once&&go("set rest 12")&&g().wait==12&&!go("set within 5"));
      {bool ok=false;for(auto& t:d.draft().triggers)for(auto& a:t.actions)ok|=a.object==m&&t.when.kind==W::Arrived&&t.when.ref==p;assert(ok);bool line=false;for(auto& l:scenejob::links(d.draft()))line|=l.first==p&&l.second==m;assert(line);}
      // They have to get to the checkpoint, and they do; not to the end, for there is none.
      assert(!go("set bring finish")&&go("set bring "+c)&&scenejob::mustGet(d.draft(),p)==c&&d.valid()&&go("set light night")&&scenejob::lightAt(d.draft(),p+"#4")=="night"&&go("set ending 1")&&scenejob::ending(d.draft(),p+"#4")==1&&d.valid()&&go("set ending 0"));
      assert(go("set field then")&&go("write They made it.")&&scenejob::messageOf(d.draft(),p+"#4")=="They made it."&&d.valid());
      std::string why;{jobeditor::Editor y;assert(y.load(d.document(),&why)&&y.things()==d.things()&&y.document()==d.document());}
      // A copy walks a way of its own beside theirs. Its point taken away, the copy walks no more; deleted, its way goes with it.
      assert(go("dup 20 10 30")&&jobs::peopleOf(d.draft())==2&&d.draft().paths.size()==2);{const auto q=d.selected().front();const auto r=scenejob::routeOf(d.draft(),q);assert(!r.empty()&&r!="r1"&&jobs::personOf(d.draft(),q)->walks.pace=="hurry");assert(go("del")&&d.draft().paths.size()==1&&d.valid());}
      // Once they were heard out, or with one answer.
      assert(go("sel "+p)&&say("say1","Follow me.")&&d.heed()==0&&go("set heed 4")&&d.heed()==4&&go("set setsout 0")&&g().told&&!g().answer&&!go("set setsout 1")&&say("answer1","Lead on")&&say("answer2","Later")&&go("set setsout 2")&&g().answer==2&&g().guides&&go("set guides 0")&&!g().guides&&go("set setsout 1")&&!g().guides&&go("set guides 1")&&go("set setsout 2")&&g().guides&&d.valid());
      {jobeditor::Editor y;assert(y.load(d.document(),&why)&&y.things()==d.things()&&jobs::personOf(y.draft(),p)->walks.guides);}
      assert(go("set shine warm")&&who().shine=="warm"&&d.valid()&&!go("set shine pink")&&go("set shine own")&&who().shine.empty());
      assert(say("answer2","")&&g().answer<=1&&d.valid()&&go("set setsout -1")&&!g().told&&!g().guides&&!go("set guides 1")&&d.valid());
      // With him: to the end, when the job has one; nothing of the route is left.
      assert(go("put finish 500 10 0")&&go("sel "+p)&&go("set setsout 1")&&go("set bring none")&&go("set walks along")&&g().as=="along"&&g().answer==1&&!g().told&&g().pace=="walk"&&d.draft().paths.empty()&&scenejob::mustGet(d.draft(),p)=="finish"&&d.valid()&&!go("set pace run")&&!go("set setsout -1"));
      assert(say("answer1","")&&!g().answer&&d.valid()&&!say("say1","")&&g().as=="along"&&go("set walks no")&&say("say1","")&&!g().any()&&scenejob::mustGet(d.draft(),p).empty()&&d.valid());   // what they are told to go with stays as long as they go
      for(auto& t:d.draft().triggers)assert(t.when.kind!=W::Arrived);
      {bool still=false;for(auto& t:d.draft().triggers)for(auto& a:t.actions)still|=a.object==m;assert(still);}                            // and who came then is near him again
      assert(go("undo")&&go("undo")&&g().as=="along"&&go("set walks no")&&!g().any()&&d.valid());
      // Taken off the shelf again, one of his own walks no route it does not have.
      assert(go("set walks route")&&go("set walks about")&&d.draft().paths.empty()&&go("set walks route")&&d.draft().paths.size()==1&&go("del")&&d.draft().paths.empty()&&d.valid());}
     // A match made from the air: zones to hold, weather, the hour, the rules. Points come back out of the document as they went in.
     {jobeditor::Editor d;d.apply("new",at(0,0),1);auto go=[&](const std::string& l){return d.apply(l,at(0,0)).ok;};
      assert(go("put capture 50 10 0")&&d.valid()&&d.draft().areas[0].capture&&jobs::pointsOf(d.draft())->cases==100&&d.draft().modes.front()==jobs::Mode::Race);
      // Gates: put with a way through them, raised and tilted within bounds, brought down and up again; kept as a thing of one's own they come back as they were.
      {jobeditor::Editor w;auto say=[&](const std::string& s){return w.apply(s,at(0,0)).ok;};
       assert(say("new")&&say("put gate 10 5 0")&&w.draft().checkpoints.size()==1&&w.draft().checkpoints[0].gate.on&&w.draft().checkpoints[0].gate.up==gate::UpDefault&&w.draft().checkpoints[0].radius==gate::RadiusDefault);
       assert(say("put gate 90 5 0 45")&&w.draft().checkpoints[1].gate.yaw==45&&say("put gate 190 5 0 90 30 500")&&w.draft().checkpoints[2].gate.tilt==30&&w.draft().checkpoints[2].gate.up==500&&!say("put checkpoint 1 2 3 4 5 6"));
       assert(say("set lift 999999")&&w.draft().checkpoints[2].gate.up==gate::UpMax&&say("set tilt -20")&&w.draft().checkpoints[2].gate.tilt==0&&say("set lift 5000")&&say("airto 200 5 10 520")&&w.draft().checkpoints[2].at.x==200&&w.draft().checkpoints[2].gate.up==520&&!say("airto 1 2 3"));
       std::string why;jobeditor::Editor y;assert(y.load(w.document(),&why)&&y.things()==w.things());
       assert(say("dup 300 5 10")&&w.draft().checkpoints.size()==4&&w.draft().checkpoints[3].gate.up==520&&say("set air 0")&&!w.draft().checkpoints[3].gate.on&&say("undo")&&w.draft().checkpoints[3].gate.on);
       std::vector<scene::Object> one;for(auto& o:w.things())if(o.id=="c3")one.push_back(o);const auto k=kits::of("Gates",one,&why);if(k){const auto b=kits::decode(kits::encode(*k),&why);assert(b&&b->things.size()==1&&b->things[0].asset==scene::Gate&&b->things[0].lift==5200);}else assert(false);}
      // The floor is tar, and the last one standing: a race with nothing to reach that can be played, and opened again as what it was made.
      {jobeditor::Editor w;auto say=[&](const std::string& s){return w.apply(s,at(0,0)).ok;};
       assert(say("new")&&!say("set tarrise 5")&&say("set tar 1")&&w.draft().tar.on&&say("set tarrise 25")&&say("set tarwait 0")&&say("set tarfrom -40")&&w.draft().tar.rise==25&&!w.draft().tar.wait&&w.draft().tar.from==-40&&!say("set tarrise 601"));
       assert(!say("set tarspread 200")&&say("set tar spreads")&&w.draft().tar.spread==300&&!w.draft().tar.rise&&!w.draft().tar.wait&&!say("set tarrise 5")&&say("set tarspread 1200")&&w.draft().tar.spread==1200&&!say("set tarspread 5"));
       assert(say("set tar ground")&&w.draft().tar.ground&&!w.draft().tar.spread&&!w.draft().tar.rise&&say("set tarrise 8")&&w.draft().tar.rise==8&&say("set tarrise 0")&&!say("set tar 7")&&say("set tar 1")&&!w.draft().tar.ground&&w.draft().tar.rise==10&&say("set tarrise 25")&&say("set tarwait 0")&&say("set tarfrom -40"));
       assert(say("set outlast 1")&&w.valid()&&w.draft().modes.front()==jobs::Mode::Race&&jobs::outlastOf(w.draft()));std::string why;jobeditor::Editor y;assert(y.load(w.document(),&why)&&y.managed()&&jobs::outlastOf(y.draft())&&y.draft().tar.rise==25);
       assert(!w.draft().calm&&say("set calm 1")&&w.draft().calm&&!say("set calm 2")&&w.draft().calm&&say("set calm 0")&&!w.draft().calm);
       // For one side only, and after another job of the server; not after itself, and all of it opens again.
       assert(say("set faction mules")&&w.draft().faction=="mules"&&!say("set faction pirates")&&!say("set opensafter")&&!say("set opensafter short")&&!say("set opensafter 0123456789il")&&say("set opensafter 0123456789ab")&&w.draft().after=="0123456789ab");
       {std::string no;jobeditor::Editor q;assert(q.load(w.document(),&no)&&q.draft().faction=="mules"&&q.draft().after=="0123456789ab");}assert(say("set faction none")&&say("set opensafter none")&&w.draft().faction.empty()&&w.draft().after.empty());
       assert(say("put checkpoint 80 10 0")&&w.draft().stages[0].objectives.size()==2&&jobs::outlastOf(w.draft())&&say("set outlast 0")&&!jobs::outlastOf(w.draft())&&say("set tar 0")&&!jobs::wild(w.draft()));}
      // Forces, a machine, and what everyone can do.
      {jobeditor::Editor w;auto say=[&](const std::string& s){return w.apply(s,at(0,0)).ok;};
       // Portals: the second one placed belongs to the first, a third is open and waits for a fourth; copied together they lead to each other; what is deleted is led to no more.
       {assert(say("new")&&say("put checkpoint 200 5 0")&&say("put portal 10 5 0 90")&&w.draft().objects[0].leads.empty()&&w.draft().objects[0].yaw==90&&say("put portal 60 5 0 180 90 12.5"));const auto o=[&](size_t i)->const mod::jobs::Object&{return w.draft().objects[i];};const std::string a=o(0).id,b=o(1).id;
        assert(o(0).leads==b&&o(1).leads==a&&o(1).tilt==90&&o(1).lift==125&&mod::jobs::formatOf(w.draft())==mod::jobs::FormatParty&&w.valid());assert(say("undo")&&w.draft().objects.size()==1&&o(0).leads.empty()&&say("redo")&&o(0).leads==b);
        assert(say("put portal 90 5 0")&&o(2).leads.empty()&&o(0).leads==b&&say("sel "+a)&&say("seladd "+b)&&say("dup 10 5 50")&&w.draft().objects.size()==5&&o(3).leads==o(4).id&&o(4).leads==o(3).id);
        assert(say("sel "+o(2).id)&&say("set leads "+a)&&o(2).leads==a&&o(0).leads==b&&!say("set leads nobody")&&say("set leads "+o(2).id)&&o(2).leads==a&&say("set leads none")&&o(2).leads.empty());
        assert(say("set tilt -200")&&o(2).tilt==-90&&say("set lift 30")&&o(2).lift==30&&say("size 90")&&o(2).spawn.spread==20&&say("set strength 300")&&o(2).strength==300&&w.valid());
        assert(say("sel "+b)&&say("del")&&w.draft().objects.size()==4&&o(0).id==a&&o(0).leads.empty()&&w.valid());
        // Catching each other: a race for the most seconds; hiding, a head start, and back to a job with a goal of its own.
        assert(say("new")&&!w.valid()&&!say("set hide 1")&&say("set catch spread")&&w.valid()&&jobs::pointsOf(w.draft())->chase=="spread"&&w.draft().modes==std::vector<jobs::Mode>{jobs::Mode::Race}&&jobs::pointsOf(w.draft())->lead==mod::chase::LeadDefault&&jobs::formatOf(w.draft())==jobs::FormatParty);
        assert(say("set hide 1")&&jobs::pointsOf(w.draft())->lead==mod::chase::HideDefault&&say("set lead 45")&&say("set hide 0")&&jobs::pointsOf(w.draft())->lead==45&&say("set minutes 3")&&jobs::pointsOf(w.draft())->seconds==180&&w.valid()&&!say("set catch all"));
        assert(say("set teams 2")&&jobs::pointsOf(w.draft())->chase.empty()&&say("set catch tag")&&!jobs::pointsOf(w.draft())->sides&&say("set catch off")&&!jobs::pointsOf(w.draft())&&!w.valid());
        // The sides of the server against each other.
        assert(say("set points 100")&&say("set teams server")&&jobs::pointsOf(w.draft())->factions&&jobs::pointsOf(w.draft())->sides==3&&jobs::formatOf(w.draft())==jobs::Format&&say("set teams 3")&&!jobs::pointsOf(w.draft())->factions&&say("set teams server")&&say("set teams 0")&&!jobs::pointsOf(w.draft())->factions&&say("set teams server")&&say("set catch tag")&&!jobs::pointsOf(w.draft())->factions&&say("set catch off"));
        // Strands and shoving are the job's.
        assert(say("set strand 120")&&w.draft().powers.strand==120&&!say("set strand 5")&&say("set shove 12")&&w.draft().powers.shove==12&&!say("set shove 101")&&say("set strand 0")&&say("set shove 0")&&w.draft().powers.none());
        assert(say("set pain 50")&&w.draft().powers.pain==50&&!say("set pain 5")&&say("set pain 0")&&w.draft().powers.none());
        assert(say("set tied 15")&&w.draft().powers.tied==15&&jobs::formatOf(w.draft())==jobs::Format&&!say("set tied 4")&&!say("set tied 61")&&say("set tied 0")&&w.draft().powers.none());}
       assert(say("new")&&say("put launch_pad 10 5 0")&&w.draft().objects.size()==1&&w.draft().objects[0].force=="launch_pad"&&w.draft().objects[0].strength==120&&w.draft().objects[0].tilt==45&&w.draft().objects[0].spawn.spread==4);
       assert(say("set strength 5000")&&w.draft().objects[0].strength==1000&&say("set tilt 99")&&w.draft().objects[0].tilt==85&&say("set yaw 90")&&w.draft().objects[0].yaw==90&&say("set size 9")&&w.draft().objects[0].spawn.spread==9);
       assert(say("undo")&&w.draft().objects[0].spawn.spread==4&&say("dup 40 5 0")&&w.draft().objects.size()==2&&w.draft().objects[1].strength==1000&&w.draft().objects[1].yaw==90);
       assert(say("put truck 0 5 30")&&say("set jets 40")&&say("set wings 1")&&say("set wheels 35")&&w.draft().objects[2].machine.jets==40&&w.draft().objects[2].machine.wings&&w.draft().objects[2].machine.wheels==35&&!w.draft().objects[2].machine.hover);
       assert(say("set wheels 10")&&say("set wings 0")&&say("set jets 0")&&w.draft().objects[2].machine.plain());
       assert(say("set leap 200")&&say("set again 2")&&say("set glide 1")&&w.draft().powers.leap==200&&w.draft().powers.again==2&&w.draft().powers.glide&&say("set leap 0")&&!w.draft().powers.again&&!say("set leap 5")&&!say("set again 1"));}
      assert(go("put points")&&jobs::pointsOf(d.draft())->cases==250&&go("put timefall 50 10 0")&&go("size 200")&&d.draft().objects[0].spawn.spread==200&&go("put hostile")&&d.draft().modes.front()==jobs::Mode::Hostile&&d.valid());
      std::string why;jobeditor::Editor y;assert(y.load(d.document(),&why)&&y.things()==d.things()&&jobs::pointsOf(y.draft())->cases==250);
      for(const char* m:{"race","hostile","convoy"}){jobeditor::Editor r,s;assert(r.load(d.document(),&why)&&r.apply(std::string("set mode ")+m,at(0,0)).ok&&s.load(r.document(),&why)&&s.draft().modes==r.draft().modes);}   // opened again as what it was made
      assert(go("put checkpoint 80 10 0")&&d.draft().stages[0].objectives.size()==1);
      assert(go("sel a1")&&go("del")&&d.valid()&&go("put points")&&go("put points")&&go("put points")&&!jobs::pointsOf(d.draft())&&d.valid());}
     // The only checkpoint gone: nothing to do yet, said, not a broken job.
     while(!x.draft().checkpoints.empty())assert(ok("sel "+x.draft().checkpoints[0].id)&&ok("del"));assert(!x.valid()&&ok("undo")&&x.valid());
     {std::string why;auto j=jobs::parse(x.document(),&why);assert(j);jobeditor::Editor y;assert(y.load(x.document(),&why)&&y.things()==x.things());}}
    // An area with corners keeps its shape and its height band through a move.
    {jobeditor::Editor x;std::string why;assert(x.load(R"({"format":1,"name":"Poly","start":{"at":[0,0,0]},"checkpoints":[{"id":"c1","at":[50,0,0]}],"areas":[{"id":"a1","polygon":[[0,0],[20,0],[20,20],[0,20]],"y":[-5,25]}],"stages":[{"id":"s1","objectives":[{"reach":["c1"]}]}]})",&why));
     const auto was=x.document();assert(x.apply("sel a1",at(0,0)).ok&&x.apply("moveto 110 10 10",at(0,0)).ok);const auto& a=x.draft().areas[0];
     assert(a.corners[0][0]==100&&a.corners[2][1]==20&&a.low==-5&&a.high==25);assert(x.apply("undo",at(0,0)).ok&&x.document()==was);}
    // ---- The draft kept on the disk --------------------------------------------------------------------------------------------
    {jobeditor::Editor x;assert(!x.autosave(1)&&!x.apply("open last",at(0,0)).ok);
     x.apply("new",at(0,0),1);assert(!x.autosave(5000));                                   // nothing made yet
     x.apply("cp 10",at(40,0));auto k=x.autosave(5000);assert(k&&k->first&&k->text==x.document()&&!x.autosave(9000));
     x.apply("cp 10",at(80,0));assert(!x.autosave(5000+jobeditor::AutosaveMs-1));k=x.autosave(5000+jobeditor::AutosaveMs);assert(k&&!k->first&&k->text==x.document());
     x.apply("undo",at(0,0));k=x.autosave(20000);assert(k&&k->text==x.document());          // an undo is a change
     // A draft with a problem is not written over the last good one; once mended it is.
     x.apply("area 10",at(40,0));x.apply("message 0 0 0 Hi",at(0,0));assert(x.valid()&&x.autosave(30000));
     x.apply("areadel 1",at(0,0));assert(!x.valid()&&!x.autosave(40000));x.apply("undo",at(0,0));assert(x.valid()&&x.autosave(50000));
     // Closed right after an edit: still kept. It opens in a new game as it was.
     x.apply("cp 10",at(120,0));x.apply("close",at(0,0));k=x.autosave(60000);assert(k);
     jobeditor::Editor y;y.drafts({jobeditor::Autosave,"draft-a"});auto r=y.apply("open last",at(0,0));assert(r.ok&&r.effect==jobeditor::Effect::OpenFile&&r.file==jobeditor::Autosave);
     std::string why;assert(y.load(k->text,&why)&&y.document()==k->text&&!y.autosave(70000));
     // Another draft's first one says so: the file of the one before is moved aside, not written over.
     x.apply("new",at(0,0),1);x.apply("cp 10",at(40,0));k=x.autosave(80000);assert(k&&k->first);}
    // Saving never goes over another draft's file; a draft keeps its own.
    {std::set<std::string> files{"draft-run","draft-run-2","draft-run-x"};auto there=[&](const std::string& f){return files.count(f)!=0;};using jobeditor::saveName;
     assert(saveName("draft-new","",there)=="draft-new"&&saveName("draft-run","",there)=="draft-run-3");
     assert(saveName("draft-run","draft-run",there)=="draft-run"&&saveName("draft-run","draft-run-2",there)=="draft-run-2");
     assert(saveName("draft-run","draft-other",there)=="draft-run-3"&&saveName("draft-run","draft-run-x",there)=="draft-run-3");}   // renamed since
    // ---- The telop's new pages ---------------------------------------------------------------------------------------------------
    {jobeditor::Editor x;x.apply("new",at(0,0),1);
     std::vector<std::string> names;for(unsigned i=0;i<jobeditor::PageCount;++i)names.push_back(jobeditor::pageName(jobeditor::Page(i)));
     assert(jobeditor::PageCount==12&&names[9]=="Stages"&&names[10]=="Actions"&&names[11]=="Story");
     while(x.level()>0)x.key(Key::Back,at(0,0),1);
     for(int i=0;i<12;++i){x.key(Key::Down,at(0,0),1);assert(!x.body(at(0,0)).empty());}
     // Every row of every page makes a line the editor knows (no row posts an unknown verb).
     for(size_t pg=0;pg<jobeditor::PageCount;++pg){
         jobeditor::Editor y;y.apply("new",at(0,0),1);
         while(y.level()>0)y.key(Key::Back,at(0,0),1);while(size_t(y.page())!=pg)y.key(Key::Down,at(0,0),1);y.key(Key::Enter,at(0,0),1);
         for(size_t r=0;r<y.rows().size();++r){const std::string l=y.rowLine(pg,r);if(l.empty())continue;
             jobeditor::Editor t;t.apply("new",at(0,0),1);auto res=t.apply(l.substr(5)+(y.rows()[r].text?" text":""),at(0,0));
             assert(res.line.find("unknown edit")==std::string::npos&&res.line.find("an empty edit")==std::string::npos);}}}
    // Put where the ground is not loaded yet: on it once it is, and that is no step of undo. A height set by hand stays, and so does what went elsewhere.
    {jobeditor::Editor g([](const std::string&){return true;});g.apply("new",at(0,0),1);bool there=false;
     g.ground([&](double x,double,double)->std::optional<double>{if(!there)return std::nullopt;return x>500?40.:39.4;});   // uneven under the lamp's piece
     assert(g.apply("put look:camp_tent 500 5 0",at(0,0),2).ok&&g.apply("put checkpoint 700 5 0",at(0,0),3).ok&&g.apply("put checkpoint 40 5 0",at(0,0),4).ok);
     const auto tent=g.draft().objects[0].id,far=g.draft().checkpoints[0].id;there=true;const auto was=g.draft().objects[0].spawn.at;
     assert(g.draft().objects[0].lift==0&&g.landed(tent,was,40)&&g.draft().objects[0].spawn.at.y==40&&g.draft().objects[0].lift==-6&&g.landed(far,{700,5,0},40)&&g.draft().checkpoints[0].at.y==40);
     {jobeditor::Editor f([](const std::string&){return true;});f.apply("new",at(0,0),1);f.ground([](double,double,double){return std::optional<double>();});
      assert(f.apply("put finish 650 5 0",at(0,0),2).ok&&f.landed("finish",{650,5,0},52)&&f.draft().finish->at.y==52&&f.landed("start",f.draft().start.at,9)&&f.draft().start.at.y==9);}
     assert(!g.landed(tent,was,41)&&!g.landed("o99",was,41)&&g.draft().checkpoints[1].at.y==5);
     assert(g.apply("undo",at(0,0),5).ok&&g.draft().checkpoints.size()==1&&g.draft().checkpoints[0].at.y==40&&g.draft().objects[0].spawn.at.y==40);
     assert(g.apply("undo",at(0,0),6).ok&&g.draft().checkpoints.empty()&&g.draft().objects[0].spawn.at.y==40&&g.draft().objects[0].lift==-6);
     assert(g.apply("redo",at(0,0),7).ok&&g.apply("redo",at(0,0),8).ok&&g.draft().checkpoints[0].at.y==40&&g.draft().checkpoints.size()==2&&g.draft().objects[0].lift==-6);}
    std::puts("Strandbox: pages and pickers post the edit lines; edits keep a document the parser accepts or say why not; line, points, areas, polygons and height bands, renamed checkpoints, traps, messages, who and every, several actions, stages and objectives, the arena, story jobs, rules, undo; the dry run finishes; the paste string has the same digest; unavailable bosses and replays refused");
    return 0;
}
