// Strandbox (jobeditor.h): the telop's pages and pickers post the same edit lines a test driver writes; every edit
// leaves a document the job parser accepts or says what is wrong; recording a line, placing checkpoints, areas, traps
// and messages, rules, undo; the document runs to the finish in the runner; the paste string reads back to the same
// rules digest; boss kinds with no open-world spawner (Higgs, Cliff) are refused, the whale and the titan offered; the
// spawn rows take every kind of the spawn registry, refused ones named with their reason.
#include "jobeditor.h"
#include "jobaction.h"
#include "commands.h"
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
    // Spawn: any registry kind; six titans holding here, after 60 s: the draft becomes format 2 and stays a valid job.
    {const auto titan=std::to_string(mod::spawnkinds::indexOf("titan"));assert(e.draft().format==1);
     assert(e.apply("spawn "+titan+" 6 0 25 3 0 60 0",at(160,4)).ok&&e.valid()&&e.draft().format==2);
     auto& a=e.draft().triggers.back().actions[0];assert(a.kind==jobs::ActionKind::Spawn&&a.spawn=="titan"&&a.count==6&&a.behaviour==mod::spawnkinds::Behaviour::Hold&&a.spread==25);
     assert(e.document().find("\"spawn\":{\"kind\":\"titan\",\"count\":6")!=std::string::npos&&e.apply("trigdel 0",at(0,0)).ok);}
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
    for(const std::string name:{"Tom", "Tom D", "Tom  D", "A\"B", "A=B", "A\\B", "Zoë 山", "😀 D", "-", "-1"}){
        jobeditor::Editor x;assert(x.apply("new",at(0,0)).ok&&x.apply("cp 10",at(100,0)).ok);
        assert(x.apply("spawn "+std::to_string(spawnkinds::indexOf("quad"))+" 1 0 0 3 0 30 0",at(0,0)).ok);
        // Load the paired games/player options together: neither alone is a valid placement.
        auto doc=json::parse(x.document());auto job=jobs::parse(doc.dump());assert(job);
        auto& o=job->triggers.back().actions[0].options;
        assert(trapopts::put(o,"games","player").empty()&&trapopts::put(o,"player","Old").empty());job->format=3;
        assert(x.load(jobs::canonical(*job),nullptr));
        const auto line=commands::line("edit spawnopt 0 player "+json::Value(name).dump(),"stamp");
        commands::Inbox inbox;assert(inbox.post("puppet.job",line,1));const auto posted=inbox.take("puppet.job");assert(posted);
        const auto args=commands::arguments(*posted,"edit","stamp");assert(args&&x.apply(*args,at(0,0)).ok);
        assert(x.draft().triggers.back().actions[0].options.get("player")==name);
        const auto saved=jobs::parse(x.apply("save",at(0,0)).text);assert(saved&&saved->triggers.back().actions[0].options.get("player")==name);
        for(const auto* bad:{R"(spawnopt 0 player "")",R"(spawnopt 0 player " Tom")",R"(spawnopt 0 player "Tom ")",R"(spawnopt 0 player "Tom)",R"(spawnopt 0 player "Tom"x)"})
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
     assert(x.apply("spawn "+quad+" 2 0 0 3 0 60 0",at(10,4)).ok&&x.draft().format==2);
     auto r=x.apply("spawnopt 0 move.radius 25",at(0,0));
     assert(r.ok&&r.line.find("not built")==std::string::npos&&x.draft().format==3&&x.valid());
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
     {std::string why;auto j=jobs::parse(x.document(),&why);assert(j&&j->format==3&&j->paths.size()==1);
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
     {std::string why;auto j=jobs::parse(x.document(),&why);assert(j&&j->format==3&&x.document().find("{\"defeat\":\"t1\"}")!=std::string::npos&&x.document().find("{\"cleared\":\"t1\"}")!=std::string::npos);}
     assert(x.apply("defeat 1",at(0,0)).ok);{bool d=false;for(auto& o:x.draft().stages[0].objectives)d|=o.kind==jobs::ObjectiveKind::Defeat;assert(!d);}
     assert(!x.apply("defeat 2",at(0,0)).ok);
     // The kind's own ceiling.
     r=x.apply("spawn "+std::to_string(mod::spawnkinds::indexOf("ghost"))+" 2 1 0 3 0 60 0",at(0,0));assert(!r.ok&&r.line.find("1 to 1")!=std::string::npos);}
    std::puts("Strandbox: pages and pickers post the edit lines; edits keep a document the parser accepts or say why not; line, points, areas, traps, messages, rules, undo; the dry run finishes; the paste string has the same digest; unavailable bosses refused");
    return 0;
}
