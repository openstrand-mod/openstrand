#include "lampkinds.h"
#include "lightkinds.h"
#include "jobeditor.h"
#include "../common/factions.h"
#include "../common/utf8.h"
#include "scenejob.h"
#include "buildmerge.h"
#include "formation.h"
#include <algorithm>
#include <set>
#include <cmath>
#include <cstdio>
#include <sstream>
namespace mod::jobeditor {
namespace {
const char* const PageNames[]={"Job","Line","Points","Areas","Traps","Triggers","Rules","Dry run","Share","Stages","Actions","Story"};
const char* const OnNames[]={"enter area","leave area","reach checkpoint","after seconds","porter down","caught by BTs","trap cleared","stage starts","stage ends","cases below"};
const char* const WhoNames[]={"first","each","all","team"};
const char* const WhereNames[]={"self","team","one"};
const char* const Bosses[]={"catcher","octopus","quad","whale","titan","higgs","cliff"};
const char* const RuleOn[]={"off","warn","fail","penalty"};
const jobs::Rule Rules[]={jobs::Rule::NoVehicles,jobs::Rule::TimeLimit,jobs::Rule::MinCases,jobs::Rule::NoDeath,jobs::Rule::NoDown,jobs::Rule::NoCaught,jobs::Rule::NoFastTravel};
const char* const RuleText[]={"No vehicles","Time limit (seconds)","At least N cases","No death","Never down","Not caught by BTs","No fast travel"};
std::vector<std::string> words(const std::string& s){std::istringstream in(s);std::vector<std::string> w;for(std::string x;in>>x;)w.push_back(x);return w;}
std::optional<int64_t> number(const std::string& s){
    size_t at=!s.empty()&&s[0]=='-'?1:0;
    if(s.size()<=at||s.size()>12||s.find_first_not_of("0123456789",at)!=std::string::npos)return std::nullopt;
    return std::stoll(s);
}
// The words from `from` on, joined by one space (the text of a name or a message).
std::string rest(const std::vector<std::string>& w,size_t from){std::string o;for(size_t i=from;i<w.size();++i){if(!o.empty())o+=' ';o+=w[i];}return o;}
bool printable(const std::string& s,size_t most,bool empty){
    return route::nameText(s,most,empty);
}
std::string metres(double d){return std::to_string(long(std::lround(d)))+" m";}
// Why a place "here" is not taken now ("" when it is).
std::string unplaced(const Here& h){
    if(!h.known)return "your place is not known";
#ifndef MUTANT_STRANDBOX_UNSETTLED
    if(!h.settled)return "your porter's height is still changing (falling?): place it once they stand";
#endif
    return {};
}
// ---- Polygons (the web editor's checks, dashboard_editor.h polygonProblems) ----------------------------------------------
using Corners=std::vector<std::array<double,2>>;
#ifndef MUTANT_STRANDBOX_CORNER_QUANT
double quantised(double d){const double q=std::round(d/jobs::Quantum)*jobs::Quantum;return q==0?0:q;}
#else
double quantised(double d){return d;}
#endif
int orient(const std::array<double,2>& a,const std::array<double,2>& b,const std::array<double,2>& c){
    const double d=(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);return d>0?1:d<0?-1:0;}
bool onSegment(const std::array<double,2>& a,const std::array<double,2>& b,const std::array<double,2>& c){
    return std::min(a[0],b[0])<=c[0]&&c[0]<=std::max(a[0],b[0])&&std::min(a[1],b[1])<=c[1]&&c[1]<=std::max(a[1],b[1]);}
bool segmentsCross(const std::array<double,2>& a,const std::array<double,2>& b,const std::array<double,2>& c,const std::array<double,2>& d){
    const int o1=orient(a,b,c),o2=orient(a,b,d),o3=orient(c,d,a),o4=orient(c,d,b);
    if(o1!=o2&&o3!=o4)return true;
    return (o1==0&&onSegment(a,b,c))||(o2==0&&onSegment(a,b,d))||(o3==0&&onSegment(c,d,a))||(o4==0&&onSegment(c,d,b));
}
struct PolygonCheck { std::string error,warning; };
// error: the corners cannot be an area (too few or many, two in a row at one place, all in a line); warning: they can, but
// the polygon crosses itself (the zone is the even-odd fill).
PolygonCheck polygonCheck(const Corners& c){
    PolygonCheck r;
    if(c.size()<jobs::CornersMin){r.error="a polygon needs at least 3 corners";return r;}
    if(c.size()>jobs::CornersMax){r.error="a polygon has at most 32 corners";return r;}
#ifndef MUTANT_STRANDBOX_POLYGON_SAME
    for(size_t i=0;i<c.size();++i){const auto& a=c[i];const auto& b=c[(i+1)%c.size()];if(a[0]==b[0]&&a[1]==b[1]){r.error="two corners in a row are at the same place";return r;}}
#endif
#ifndef MUTANT_STRANDBOX_POLYGON_LINE
    bool line=true;for(auto& k:c)if(std::fabs((c[1][0]-c[0][0])*(k[1]-c[0][1])-(c[1][1]-c[0][1])*(k[0]-c[0][0]))>=1)line=false;
    if(line){r.error="the polygon has no area (its corners are in a line)";return r;}
#endif
    const size_t n=c.size();
    for(size_t i=0;i<n;++i)for(size_t k=i+1;k<n;++k){
        if(k==i+1||(i==0&&k==n-1))continue;
        if(segmentsCross(c[i],c[(i+1)%n],c[k],c[(k+1)%n])){r.warning="the polygon crosses itself: the zone is the even-odd fill";return r;}}
    return r;
}
std::string number1(double d){char b[32];std::snprintf(b,sizeof b,"%.2f",d);std::string s=b;while(s.back()=='0')s.pop_back();if(s.back()=='.')s.pop_back();return s;}
Result refuse(std::string why){Result r;r.ok=false;r.line="refused: "+std::move(why);return r;}
Result done(std::string what,Effect e=Effect::None){Result r;r.ok=true;r.line=std::move(what);r.effect=e;return r;}
Param num(std::string name,int64_t min,int64_t max,int64_t value,int64_t step=1){Param p;p.name=std::move(name);p.min=min;p.max=max;p.value=value;p.step=step;return p;}
Row mkrow(std::string name,std::string verb,std::vector<Param> params={}){Row r;r.name=std::move(name);r.verb=std::move(verb);r.params=std::move(params);return r;}
Row textRow(std::string name,std::string verb,size_t most,std::vector<Param> params={}){Row r=mkrow(std::move(name),std::move(verb),std::move(params));r.text=true;r.textMax=most;return r;}
Row later(std::string name,std::string why){Row r;r.name=std::move(name);r.notYet=std::move(why);return r;}
}
void HeightWatch::feed(const jobs::Point& at,uint64_t now){
    seen_.push_back({now,at.y});
    while(!seen_.empty()&&seen_.front().first+SettleMs<now)seen_.pop_front();
    if(seen_.size()>256)seen_.pop_front();
}
bool HeightWatch::settled(uint64_t now) const {
    if(seen_.empty()||seen_.back().first+SettleMs<now)return false;
    double lo=seen_.front().second,hi=lo;
    for(auto& x:seen_)if(x.first+SettleMs>=now){lo=std::min(lo,x.second);hi=std::max(hi,x.second);}
    return hi-lo<=SettleMetres;
}
const char* pageName(Page p){return PageNames[size_t(p)];}
const char* onName(unsigned k){return k<=OnLast?OnNames[k]:"?";}
const char* bossName(unsigned k){return k<BossKinds?Bosses[k]:"?";}
std::string bossUnavailable(unsigned k){
    if(k>=BossKinds)return "no such boss";
#ifndef MUTANT_STRANDBOX_TRAP_ANY
    if(!jobs::trapRuns(Bosses[k]))return "needs the open-world spawner: only catchers, the titan and the whale start outside their story fights in this build";
#endif
    return {};
}
// The placeable assets (assets.h): bosses and enemies today; structures and props later join the same list and picker.
size_t spawnKinds(){return assets::count();}
const std::string ArmsFull="at most 60 of arms and gear",PicksFull="at most 300 things to pick up",SignsFull="at most 100 signs";
std::string metres(int decimetres){char b[24];std::snprintf(b,sizeof b,"%.1f m",decimetres*.1);return b;}
constexpr unsigned RowMax=60;
// Whether a thing was put on top of a piece of scenery: over its box, and off its ground.
bool restsOn(const scene::Object& o,const scene::Object& base){
    const auto* k=scenerykinds::find(base.asset);if(!k)return false;
    const double over=o.at.y-base.at.y,a=base.yaw*3.14159265358979/180,x=o.at.x-base.at.x,z=o.at.z-base.at.z,aside=x*std::cos(a)-z*std::sin(a),ahead=x*std::sin(a)+z*std::cos(a);
    return over>.5&&over<k->h*.1+base.lift*.1+1&&std::fabs(aside)<=k->w*.05+.3&&std::fabs(ahead)<=k->d*.05+.3;}
std::string spawnName(size_t i){const auto a=assets::at(i);return a.name.empty()?"?":a.name;}
std::string spawnUnavailable(size_t i){
    const auto a=assets::at(i);if(a.name.empty())return "no such kind";
#ifndef MUTANT_STRANDBOX_SPAWN_ANY
    return a.refused;
#else
    return {};
#endif
}
namespace {
const jobs::StoryEntry* replayEntry(unsigned replay){
    for(auto& e:jobs::storyCatalogue())if(e.kind==jobs::StoryKind::BossReplay&&e.replay==replay)return &e;
    return nullptr;
}
}
std::string arenaName(unsigned replay){
    if(const auto* e=replayEntry(replay))return e->name;
    return "Replay "+std::to_string(replay);
}
std::string arenaUnavailable(unsigned replay){
    if(replay<jobs::ReplayFirst||replay>jobs::ReplayLast)return "no such replay";
    const auto* e=replayEntry(replay);
    if(!e)return "this replay is not in the story catalogue";
#ifndef MUTANT_STRANDBOX_ARENA_ANY
    if(!e->verified)return "not verified as a job: "+e->why;
#endif
    return {};
}
const std::vector<jobs::StoryEntry>& storyEntries(){
    static const std::vector<jobs::StoryEntry> v=[]{std::vector<jobs::StoryEntry> o;for(auto& e:jobs::storyCatalogue())if(!e.family)o.push_back(e);return o;}();
    return v;
}
const char* whoName(unsigned k){return k<4?WhoNames[k]:"?";}
const char* whereName(unsigned k){return k<3?WhereNames[k]:"?";}
jobs::Rule ruleOf(unsigned r){return Rules[std::min(r,RuleRows-1)];}
const std::vector<Unchecked>& unchecked(){
    static const std::vector<Unchecked> u={{"vehicle kind","the riding vehicle's kind is not read"},{"cargo damage","a case's damage is not verified"},
        {"weight","the porter's load is not read"},{"no structures","using the network's structures is not read"},{"equipment","the equipped items are not read"},
        {"night or timefall only","the time of day is not read"}};
    return u;
}
std::string slug(const std::string& name){
    std::string o;bool dash=false;
    for(unsigned char c:name){
        if(c>='A'&&c<='Z')c=char(c-'A'+'a');
        if((c>='a'&&c<='z')||(c>='0'&&c<='9')){if(dash&&!o.empty())o+='-';dash=false;o+=char(c);}
        else dash=true;
        if(o.size()>=40)break;}
    return o.empty()?"job":o;
}
namespace {
// A draft never published has no id of its own: its document carries the local id of its rules.
jobs::Job identified(jobs::Job j){if(j.id.empty())j.id=jobs::localId(j);return j;}
}
std::vector<std::string> problems(const jobs::Job& draft){
    const jobs::Job j=identified(draft);
    std::vector<std::string> out;
#ifndef MUTANT_STRANDBOX_NO_CHECK
    for(auto& s:j.stages)if(s.objectives.empty()){out.push_back("nothing to do yet: record a line or drop a checkpoint");return out;}
    std::string text;
    try{text=jobs::canonical(j);}catch(const std::exception& e){out.push_back(e.what());return out;}
    std::string why;
    if(!jobs::parse(text,&why))out.push_back(why);
#else
    (void)j;
#endif
    return out;
}

// ---- The editor ---------------------------------------------------------------------------------------------------
Editor::Editor(std::function<bool(const std::string&)> post):post_(std::move(post)){buildRows();}
void Editor::buildRows(){
    rows_.assign(PageCount,{});
    auto when=[](){return std::vector<Param>{num("when",0,OnLast,0),num("which (0: the last placed)",0,200,0),num("after seconds",1,43200,30,10)};};
    auto& job=rows_[size_t(Page::Job)];
    job.push_back(textRow("Name","name",jobs::NameMax));
    job.push_back(textRow("Description","text",jobs::TextMax));
    job.push_back(mkrow("Modes","mode",{num("modes",0,4,0)}));
    job.push_back(mkrow("Team size","team",{num("at least",1,jobs::TeamMax,1),num("at most",1,jobs::TeamMax,8)}));
    job.push_back(mkrow("New job here","new"));
    job.push_back(mkrow("Open a saved draft","open",{num("draft",1,DraftsMax,1)}));
    job.push_back(textRow("Open a server job (type its id)","open server",12));
    job.push_back(mkrow("Open a DSJ1 string from the clipboard","open paste"));
    job.push_back(mkrow("Make it my own copy (fork)","fork"));
    job.push_back(mkrow("Undo the last change","undo"));
    job.push_back(mkrow("Close Strandbox","close"));
    auto& line=rows_[size_t(Page::Line)];
    line.push_back(mkrow("Start recording (walk or drive)","rec start"));
    line.push_back(mkrow("Stop recording","rec stop"));
    line.push_back(mkrow("Undo the last 50 m","rec undo"));
    line.push_back(mkrow("Clear the line","line clear"));
    line.push_back(mkrow("Corridor width (m)","width",{num("metres",route::WidthMin,route::WidthMax,10)}));
    line.push_back(mkrow("Must follow the line","follow",{num("1 yes, 0 a guide",0,1,1)}));
    line.push_back(mkrow("Grace outside the corridor (s)","grace",{num("seconds",0,route::GraceMax,5)}));
    line.push_back(mkrow("Finish radius (m)","finish",{num("metres",jobs::ZoneMin,jobs::ZoneMax,10)}));
    // Patrol routes (format 3 `paths`): recorded as the line is, named r1, r2, ...; a spawn's move.route names one.
    line.push_back(mkrow("Record a patrol route (walk it, then Stop recording)","rec path"));
    line.push_back(mkrow("Patrol route N: loop, pingpong or once","pathmode",{num("route",1,jobs::PathsMax,1),num("mode",0,2,0)}));
    line.push_back(mkrow("Delete patrol route N (0: the last)","pathdel",{num("route",0,jobs::PathsMax,0)}));
    auto& points=rows_[size_t(Page::Points)];
    points.push_back(mkrow("Set the start here","start",{num("radius",jobs::ZoneMin,jobs::ZoneMax,10)}));
    points.push_back(mkrow("Drop a checkpoint here","cp",{num("radius",jobs::ZoneMin,jobs::ZoneMax,10)}));
    points.push_back(mkrow("Move checkpoint N here","cphere",{num("checkpoint (0: nearest)",0,jobs::CheckpointsMax,0)}));
    points.push_back(mkrow("Move checkpoint N earlier","cpmove",{num("checkpoint",1,jobs::CheckpointsMax,1)}));
    points.push_back(mkrow("Move checkpoint N later","cplater",{num("checkpoint",1,jobs::CheckpointsMax,1)}));
    points.push_back(mkrow("Delete checkpoint N","cpdel",{num("checkpoint (0: nearest)",0,jobs::CheckpointsMax,0)}));
    points.push_back(textRow("Rename checkpoint N (type the name)","cpname",jobs::NameMax,{num("checkpoint (0: nearest)",0,jobs::CheckpointsMax,0)}));
    auto& areas=rows_[size_t(Page::Areas)];
    areas.push_back(mkrow("Circle here","area",{num("radius",2,jobs::CircleMax,20,5)}));
    areas.push_back(mkrow("Delete area N","areadel",{num("area (0: nearest)",0,jobs::AreasMax,0)}));
    // A polygon: its corners one by one where the porter stands, closed with an optional height band; then corner by corner.
    areas.push_back(mkrow("Polygon: start placing corners","poly start"));
    areas.push_back(mkrow("Polygon: add a corner here","poly corner"));
    areas.push_back(mkrow("Polygon: take the last corner back","poly undo"));
    areas.push_back(mkrow("Polygon: close it (height band +/- m of my height, 0: none)","poly close",{num("band",0,500,0,5)}));
    areas.push_back(mkrow("Polygon: cancel","poly cancel"));
    areas.push_back(mkrow("Polygon N: move corner K here","poly move",{num("polygon (0: nearest)",0,jobs::AreasMax,0),num("corner",1,jobs::CornersMax,1)}));
    areas.push_back(mkrow("Polygon N: add a corner after K, here","poly ins",{num("polygon (0: nearest)",0,jobs::AreasMax,0),num("corner",1,jobs::CornersMax,1)}));
    areas.push_back(mkrow("Polygon N: delete corner K","poly del",{num("polygon (0: nearest)",0,jobs::AreasMax,0),num("corner",1,jobs::CornersMax,1)}));
    areas.push_back(mkrow("Polygon N: height band, my height +/- m (0: none)","band",{num("polygon (0: nearest)",0,jobs::AreasMax,0),num("metres",0,500,20,5)}));
    auto& traps=rows_[size_t(Page::Traps)];
    {auto p=when();p.insert(p.begin(),num("boss",0,BossKinds-1,0));traps.push_back(mkrow("Boss trap here","boss",p));
     auto q=p;q.push_back(num("at checkpoint",1,jobs::CheckpointsMax,1));traps.push_back(mkrow("Boss trap at a checkpoint","boss",q));}
    {auto p=when();p.insert(p.begin(),num("MULEs",1,jobs::MuleTrapMax,2));traps.push_back(mkrow("MULE trap here","mule",p));
     auto q=p;q.push_back(num("at checkpoint",1,jobs::CheckpointsMax,1));traps.push_back(mkrow("MULE trap at a checkpoint","mule",q));}
    // Spawn KIND: every kind of the spawn registry (refused ones greyed with their reason); spread 0 is the kind's own.
    {auto p=when();p.insert(p.begin(),{num("kind",0,int64_t(spawnKinds())-1,0),num("count",1,spawnkinds::CountMax,1),num("behaviour",0,2,1),
        num("spread (0: the kind's)",0,int64_t(spawnkinds::SpreadMax),0,5)});
     traps.push_back(mkrow("Spawn here (any boss or enemy)","spawn",p));
     auto q=p;q.push_back(num("at checkpoint",1,jobs::CheckpointsMax,1));traps.push_back(mkrow("Spawn at a checkpoint","spawn",q));}
    // A spawn trap's options (trapopts.h): the trigger, the option, its value (-1: back to its default).
    traps.push_back(mkrow("Spawn option of trigger N (0: the last)","spawnopt",{num("trigger",0,jobs::TriggersMax,0),
        num("option",0,int64_t(trapopts::count())-1,0),num("value",-1,5000,-1)}));
    // The finish needs a trap beaten (a defeat objective in the managed stage); again: no longer.
    traps.push_back(mkrow("Finish needs trap N beaten (again: not)","defeat",{num("trigger",0,jobs::TriggersMax,0)}));
    // The temporary fallback: a Boss Battle replay in the private room (a replay not verified as a job is greyed).
    {auto p=when();p.insert(p.begin(),num("replay",jobs::ReplayFirst,jobs::ReplayLast,jobs::ReplayFirst));traps.push_back(mkrow("Arena: a Boss Battle replay (fallback)","arena",p));}
    traps.push_back(mkrow("Delete trigger N (0: the last)","trigdel",{num("trigger",0,jobs::TriggersMax,0)}));
    auto& trig=rows_[size_t(Page::Triggers)];
    trig.push_back(textRow("Message","message",jobs::MessageMax,when()));
    {auto p=when();p.insert(p.begin(),num("rain seconds",jobs::RainMin,jobs::RainMax,60,10));trig.push_back(mkrow("Timefall (rain)","rain",p));}
    trig.push_back(mkrow("Delete trigger N (0: the last)","trigdel",{num("trigger",0,jobs::TriggersMax,0)}));
    trig.push_back(mkrow("Trigger N fires for: first, each, all or team","trigwho",{num("trigger (0: the last)",0,jobs::TriggersMax,0),num("who",0,3,0)}));
    trig.push_back(mkrow("Trigger N: once, or every S seconds (0: once)","trigevery",{num("trigger (0: the last)",0,jobs::TriggersMax,0),num("seconds",0,3600,0,10)}));
    {auto p=when();p.insert(p.begin(),num("trigger (0: the last)",0,jobs::TriggersMax,0));trig.push_back(mkrow("Change trigger N's condition","trigwhen",p));}
    auto& rules=rows_[size_t(Page::Rules)];
    for(unsigned i=0;i<RuleRows;++i){
        std::vector<Param> p{num("on",0,3,2)};
        if(Rules[i]==jobs::Rule::TimeLimit)p.push_back(num("seconds",1,jobs::SecondsMax,600,30));
        else if(Rules[i]==jobs::Rule::MinCases)p.push_back(num("cases",1,jobs::CasesMax,1));
        else p.push_back(num("-",0,0,0));
        p.push_back(num("penalty seconds",1,jobs::PenaltyMax,30,5));
        rules.push_back(mkrow(RuleText[i],"rule "+std::to_string(i),p));}
    rules.push_back(mkrow("Hostile race: actions allowed","hostile",{num("shove",0,1,1),num("battery",0,1,0)}));
    for(auto& u:unchecked())rules.push_back(later(std::string("Rule: ")+u.name,std::string("not checkable in this build: ")+u.why));
    // Stages: the first is Strandbox's own until one is added; then every stage's objectives are written here.
    auto& stages=rows_[size_t(Page::Stages)];
    auto stage=[](){return num("stage",1,jobs::StagesMax,1);};
    stages.push_back(mkrow("Add a stage (from then on the stages are yours)","stageadd"));
    stages.push_back(mkrow("Delete stage N","stagedel",{stage()}));
    stages.push_back(mkrow("Stage N ends when any objective is done (1) or all (0)","stageany",{stage(),num("any",0,1,0)}));
    stages.push_back(mkrow("Objective: reach checkpoints","obj reach",{stage(),num("in order",0,1,1),num("by all players",0,1,0),num("from checkpoint",1,jobs::CheckpointsMax,1),num("to checkpoint",1,jobs::CheckpointsMax,1)}));
    stages.push_back(mkrow("Objective: follow the line","obj follow",{stage()}));
    stages.push_back(mkrow("Objective: deliver cases","obj deliver",{stage(),num("cases",1,jobs::CasesMax,1),num("to (0: the finish, N: checkpoint N)",0,jobs::CheckpointsMax,0)}));
    stages.push_back(mkrow("Objective: beat a trap","obj defeat",{stage(),num("trigger (0: the last trap)",0,jobs::TriggersMax,0)}));
    stages.push_back(mkrow("Objective: survive","obj survive",{stage(),num("seconds",1,jobs::SecondsMax,60,10),num("area (0: anywhere)",0,jobs::AreasMax,0)}));
    stages.push_back(mkrow("Objective: hold an area","obj hold",{stage(),num("area",1,jobs::AreasMax,1),num("players",1,jobs::TeamMax,1),num("seconds",1,jobs::SecondsMax,30,10)}));
    stages.push_back(mkrow("Delete objective K of stage N","objdel",{stage(),num("objective (0: the last)",0,jobs::ObjectivesMax,0)}));
    stages.push_back(mkrow("Set the finish here (own stages)","finishhere",{num("radius",jobs::ZoneMin,jobs::ZoneMax,10)}));
    // Actions: several to a trigger; each is added to trigger N (0: the last).
    auto& acts=rows_[size_t(Page::Actions)];
    auto trg=[](){return num("trigger (0: the last)",0,jobs::TriggersMax,0);};
    auto at=[](){return num("at (0: here, N: checkpoint N)",0,jobs::CheckpointsMax,0);};
    acts.push_back(textRow("Add a message to trigger N (type it)","actadd message",jobs::MessageMax,{trg()}));
    acts.push_back(mkrow("Add timefall (rain)","actadd rain",{trg(),num("rain seconds",jobs::RainMin,jobs::RainMax,60,10)}));
    acts.push_back(mkrow("Add a HUD marker","actadd marker",{trg(),num("seconds",jobs::MarkerMin,jobs::MarkerMax,30,5),at()}));
    acts.push_back(mkrow("Add: alarm the calm camps","actadd alarm",{trg()}));
    acts.push_back(mkrow("Add: a catcher here","actadd catcher",{trg()}));
    acts.push_back(mkrow("Add: the nearest MULEs go east (x 100 m)","actadd mules",{trg(),num("hundreds of metres",1,jobs::MulesEastMax,1)}));
    acts.push_back(mkrow("Add a boss trap","actadd boss",{trg(),num("boss",0,BossKinds-1,0),at()}));
    acts.push_back(mkrow("Add a MULE trap","actadd mule",{trg(),num("MULEs",1,jobs::MuleTrapMax,2),at()}));
    acts.push_back(mkrow("Add a spawn (any boss or enemy)","actadd spawn",{trg(),num("kind",0,int64_t(spawnKinds())-1,0),num("count",1,spawnkinds::CountMax,1),
        num("behaviour",0,2,1),num("spread (0: the kind's)",0,int64_t(spawnkinds::SpreadMax),0,5),at()}));
    acts.push_back(mkrow("Add an arena (Boss Battle replay, fallback)","actadd arena",{trg(),num("replay",jobs::ReplayFirst,jobs::ReplayLast,jobs::ReplayFirst)}));
    acts.push_back(textRow("Add: the job succeeds, with a message","actadd succeed",jobs::MessageMax,{trg()}));
    acts.push_back(textRow("Add: the job fails, with a message","actadd fail",jobs::MessageMax,{trg()}));
    acts.push_back(mkrow("Add: go to a stage","actadd stage",{trg(),num("stage",1,jobs::StagesMax,1)}));
    acts.push_back(mkrow("Delete action M of trigger N","actdel",{trg(),num("action (0: the last)",0,jobs::ActionsMax,0)}));
    acts.push_back(mkrow("Action M of trigger N is for","actwhere",{trg(),num("action",1,jobs::ActionsMax,1),num("where",0,2,0)}));
    // The story catalogue: the game's own content as a job, then rules and triggers on top.
    auto& story=rows_[size_t(Page::Story)];
    story.push_back(mkrow("Make a story job of an entry (replaces the draft)","story",{num("entry",1,int64_t(std::max<size_t>(storyEntries().size(),1)),1)}));
    story.push_back(textRow("A standard order by its id (type order-HEX)","story",24));
    auto& dry=rows_[size_t(Page::DryRun)];
    dry.push_back(mkrow("Dry run: run the draft alone now","dry"));
    dry.push_back(mkrow("Go to the start (test mode)","goto"));
    dry.push_back(mkrow("Stop the dry run","back"));
    auto& share=rows_[size_t(Page::Share)];
    share.push_back(mkrow("Save draft","save"));
    share.push_back(mkrow("Publish to this server","publish"));
    share.push_back(mkrow("Copy the DSJ1 string","copy"));
}
void Editor::note(const std::string& l){log_.push_back(l);while(log_.size()>LogKept)log_.pop_front();}
std::string Editor::document() const {
    try{return jobs::canonical(identified(draft_));}catch(const std::exception&){return {};}
}
std::string Editor::dryRunDocument() const {
    jobs::Job j=draft_;j.id.clear();j.teamMin=1;j.teamMax=std::max(1u,j.teamMax);j.start.countdown=true;
    if(!dryOnly_.empty()&&dryFrom_){
        auto some=scenejob::only(j,dryOnly_,*dryFrom_);if(!some)return {};
        try{return jobs::canonical(identified(*some));}catch(const std::exception&){return {};}}
    if(dryFrom_&&!j.story){
        j.start.at=*dryFrom_;j.start.anywhere=false;
        size_t near=0;double best=1e300;for(size_t i=0;i<j.checkpoints.size();++i)if(const double d=route::ground(j.checkpoints[i].at,*dryFrom_);d<best){best=d;near=i;}
        // Of an ordered list everything before the nearest one is done; the last always stays, so there is something to reach.
        if(!j.checkpoints.empty())for(auto& s:j.stages)for(auto& o:s.objectives)if(o.kind==jobs::ObjectiveKind::Reach&&o.order){
            const auto i=std::find(o.checkpoints.begin(),o.checkpoints.end(),j.checkpoints[near].id);if(i!=o.checkpoints.end())o.checkpoints.erase(o.checkpoints.begin(),i);}
        if(j.line)for(auto& s:j.stages)s.objectives.erase(std::remove_if(s.objectives.begin(),s.objectives.end(),[&](auto& o){return o.kind==jobs::ObjectiveKind::Follow&&s.objectives.size()>1;}),s.objectives.end());}
    try{return jobs::canonical(identified(j));}catch(const std::exception&){return {};}
}
size_t Editor::chosenEnemies() const {
    size_t n=0;for(auto& o:draft_.objects)n+=!o.fixed()&&std::find(selected_.begin(),selected_.end(),o.id)!=selected_.end();return n;}
bool Editor::dryChosen(const jobs::Point& eye){
    double x=0,z=0,y=0,reach=0;size_t n=0;bool boss=false;
    for(auto& o:draft_.objects)if(!o.fixed()&&std::find(selected_.begin(),selected_.end(),o.id)!=selected_.end()){x+=o.spawn.at.x;y+=o.spawn.at.y;z+=o.spawn.at.z;++n;boss=boss||jobs::spawnBoss(o.spawn);}
    if(!n)return false;
    x/=double(n);y/=double(n);z/=double(n);
    for(auto& o:draft_.objects)if(!o.fixed()&&std::find(selected_.begin(),selected_.end(),o.id)!=selected_.end())reach=std::max(reach,std::hypot(o.spawn.at.x-x,o.spawn.at.z-z)+o.spawn.spread);
    double dx=eye.x-x,dz=eye.z-z;const double d=std::hypot(dx,dz);if(d<1){dx=0;dz=-1;}else{dx/=d;dz/=d;}
    const double off=std::min(reach+(boss?55.:25.),180.);jobs::Point p{x+dx*off,y,z+dz*off};
    dryFrom_=p;dryOnly_=selected_;return true;}
void Editor::fresh(const Here& h){
    draft_=jobs::Job();draft_.name="New job";draft_.modes={jobs::Mode::Coop};draft_.teamMin=1;draft_.teamMax=8;
    draft_.start.at=h.at;draft_.start.radius=10;draft_.stages={jobs::Stage{"s1",false,{}}};
    managed_=true;finishRadius_=10;recording_=false;recordingPath_=false;raw_.clear();undo_.clear();redo_.clear();dry_=false;placing_=false;corners_.clear();selected_.clear();shownNow_.clear();dragging_=false;++draftSerial_;
}
unsigned Editor::inRow() const {
    if(selected_.empty()||(selected_.size()>1&&selected_!=fence_))return 0;
    for(auto& o:draft_.objects)if(o.id==selected_.front())return scenerykinds::is(o.structure)||selected_.size()>1?unsigned(selected_.size()):0;
    return selected_.size()>1?unsigned(selected_.size()):0;}
bool Editor::canRow() const {
    if(selected_.empty()||(selected_.size()>1&&selected_!=fence_))return false;
    for(auto& o:things())if(o.id==selected_.front())return o.kind!=scene::Kind::Start&&o.kind!=scene::Kind::Finish&&o.kind!=scene::Kind::Patrol;
    return false;}
int Editor::sunk(const std::string& asset,const jobs::Point& at,float yaw,unsigned size) const {
    const auto* kind=scenerykinds::find(asset);if(!kind||!ground_)return 0;const auto grown=scenerykinds::grown(*kind,size);const auto* k=&grown;
    // Under its corners, a little in from them. A corner far below is not uneven ground: the piece stands on something, or at an edge.
    const double a=yaw*3.14159265358979/180,c=std::cos(a),s=std::sin(a),most=std::min(6.,k->h*.025);double low=0;
    for(int i=0;i<4;++i){const double x=(i&1?.45:-.45)*k->w*.1,y=(i&2?.45:-.45)*k->d*.1;
        if(const auto z=ground_(at.x+x*c+y*s,at.z-x*s+y*c,at.y);z&&at.y-*z<=most)low=std::max(low,at.y-*z);}
    return low<.15?0:-int(std::lround(low*10));}
bool Editor::landed(const std::string& id,const jobs::Point& was,double y){
    const auto sat=sunk_.find(id);const bool sits=sat!=sunk_.end();const int by=sits?sat->second:0;int now=by;bool any=false;   // sits: its lift is the uneven ground's, not one set by hand
    const auto down=[&](jobs::Job& j){
        const auto on=[&](jobs::Point& p){const bool here=p.x==was.x&&p.y==was.y&&p.z==was.z;if(here){p.y=y;any=true;}return here;};
        for(auto& o:j.objects)if(o.id==id&&on(o.spawn.at)&&sits&&o.lift==by&&scenerykinds::is(o.structure))now=o.lift=sunk(o.structure,o.spawn.at,float(o.yaw),o.size);
        for(auto& c:j.checkpoints)if(c.id==id)on(c.at);
        for(auto& a:j.areas)if(a.id==id)on(a.at);
        if(id=="finish"&&j.finish)on(j.finish->at);else if(id=="start")on(j.start.at);};
    down(draft_);
#ifndef MUTANT_STRANDBOX_LANDED_STEPS
    for(auto* l:{&undo_,&redo_})for(auto& j:*l)down(j);
#endif
    if(!any)return false;
    if(sits)sat->second=now;
    changed();return true;}
void Editor::stillThere(){const auto l=things();selected_.erase(std::remove_if(selected_.begin(),selected_.end(),[&](auto& id){return std::none_of(l.begin(),l.end(),[&](auto& o){return o.id==id;});}),selected_.end());}   // of what was chosen, what an undo left
void Editor::remember(){redo_.clear();setKey_.clear();if(batch_&&batched_)return;batched_=true;undo_.push_back(draft_);while(undo_.size()>UndoMax)undo_.pop_front();}
std::string saveName(const std::string& base,const std::string& own,const std::function<bool(const std::string&)>& exists){
    auto numbered=[&](const std::string& f){if(f==base)return true;
        if(f.size()<=base.size()+1||f.compare(0,base.size()+1,base+"-")!=0)return false;
        return f.find_first_not_of("0123456789",base.size()+1)==std::string::npos;};
#ifndef MUTANT_STRANDBOX_SAVE_OVER
    if(!own.empty()&&numbered(own))return own;
    if(!exists(base))return base;
    for(unsigned n=2;;++n){const auto f=base+"-"+std::to_string(n);if(!exists(f))return f;}
#else
    (void)numbered;(void)own;(void)exists;return base;
#endif
}
std::optional<Editor::Kept> Editor::autosave(uint64_t now){
    if(draft_.name.empty()||!edits_||revision_==keptRevision_||!valid()||(keptAt_&&now<keptAt_+AutosaveMs))return std::nullopt;
    Kept k{document(),keptSerial_!=draftSerial_};
#ifdef MUTANT_STRANDBOX_AUTOSAVE_OVER
    k.first=false;
#endif
    keptRevision_=revision_;keptSerial_=draftSerial_;keptAt_=now;return k;
}
void Editor::changed(){
    ++revision_;
#ifndef MUTANT_STRANDBOX_STAGES_REBUILT
    if(managed_){
#else
    if(managed_||draft_.stages.size()>1){
#endif
        jobs::Stage s;s.id=draft_.stages.empty()?"s1":draft_.stages[0].id;
        if(!draft_.checkpoints.empty()){jobs::Objective o;o.kind=jobs::ObjectiveKind::Reach;o.order=true;o.all=false;
            for(auto& c:draft_.checkpoints)o.checkpoints.push_back(c.id);s.objectives.push_back(o);}
        if(draft_.line){jobs::Objective o;o.kind=jobs::ObjectiveKind::Follow;s.objectives.push_back(o);}
        // Defeat objectives (`defeat N`) stay while their trigger does.
        if(!draft_.stages.empty())for(auto& o:draft_.stages[0].objectives)if(o.kind==jobs::ObjectiveKind::Defeat&&s.objectives.size()<jobs::ObjectivesMax)
            for(auto& t:draft_.triggers)if(t.id==o.trigger){
                bool trap=false;for(auto& a:t.actions)trap|=a.kind==jobs::ActionKind::Spawn||a.kind==jobs::ActionKind::BossTrap||a.kind==jobs::ActionKind::Arena;
#ifndef MUTANT_STRANDBOX_DEFEAT_KEPT
                if(trap)
#endif
                s.objectives.push_back(o);break;}
        // Who has to be heard out.
        if(!draft_.stages.empty())for(auto& o:draft_.stages[0].objectives)if(o.kind==jobs::ObjectiveKind::Talk&&s.objectives.size()<jobs::ObjectivesMax)if(const auto* p=jobs::personOf(draft_,o.to);p&&p->talk.any())s.objectives.push_back(o);
        // Who has to get somewhere, as long as they walk and it is there. Whoever begins to come along has to get to the end, if there is one.
        if(!draft_.stages.empty())for(auto& o:draft_.stages[0].objectives)if(o.kind==jobs::ObjectiveKind::Bring&&s.objectives.size()<jobs::ObjectivesMax)if(const auto* p=jobs::personOf(draft_,o.to);p&&p->walks.any()){
            bool there=o.area=="finish"&&draft_.finish;for(auto& c:draft_.checkpoints)there|=c.id==o.area;if(there)s.objectives.push_back(o);}
        // What has to be at the end of its route, as long as it goes there with somebody.
        if(!draft_.stages.empty())for(auto& o:draft_.stages[0].objectives)if(o.kind==jobs::ObjectiveKind::Escort)for(auto& x:draft_.objects)if(x.id==o.to&&movekinds::routed(x.moves)&&x.moves.with&&s.objectives.size()<jobs::ObjectivesMax)s.objectives.push_back(o);
        // Crystals: all of them, from the first one on, until the rules say otherwise ("Crystals to collect").
        if(const unsigned n=jobs::crystalsOf(draft_)){std::string tint=pickkinds::Any;auto want=scenejob::toCollect(draft_,&tint);const bool fresh=!undo_.empty()&&(!jobs::crystalsOf(undo_.back())||jobs::pointsOf(undo_.back()));if(!want&&fresh)want=0;
            if(want&&s.objectives.size()<jobs::ObjectivesMax){jobs::Objective o;o.kind=jobs::ObjectiveKind::Collect;o.to=jobs::crystalsOf(draft_,tint)?tint:std::string(pickkinds::Any);o.cases=*want;(void)n;s.objectives.push_back(o);}}
        // So long alive (the rules' "Stay alive for").
        if(!draft_.stages.empty())for(auto& o:draft_.stages[0].objectives)if(o.kind==jobs::ObjectiveKind::Survive&&o.area.empty()&&s.objectives.size()<jobs::ObjectivesMax)s.objectives.push_back(o);
        if(!draft_.stages.empty())for(auto& o:draft_.stages[0].objectives)if(o.kind==jobs::ObjectiveKind::Outlast&&s.objectives.size()<jobs::ObjectivesMax)s.objectives.push_back(o);
        if(draft_.line&&!draft_.line->decoded.empty())draft_.finish=jobs::Zone{draft_.line->decoded.back(),finishRadius_};
        else if(!undo_.empty()&&undo_.back().line)draft_.finish.reset();   // it was the line's end
        // Cargo and a delivery point: bring it all there.
        if(const unsigned n=jobs::ownCargo(draft_);n&&draft_.finish){jobs::Objective o;o.kind=jobs::ObjectiveKind::Deliver;o.cases=std::min(n,jobs::CasesMax);o.to="finish";o.care=jobs::careOf(draft_);
            if(s.objectives.size()<jobs::ObjectivesMax)s.objectives.push_back(o);}
        // What everybody begins with, everybody brings.
        if(const unsigned n=jobs::givenOf(draft_);n&&draft_.finish){jobs::Objective o;o.kind=jobs::ObjectiveKind::Deliver;o.cases=std::min(n,jobs::CasesMax);o.to="finish";o.all=true;o.care=jobs::careOf(draft_);
            if(s.objectives.size()<jobs::ObjectivesMax)s.objectives.push_back(o);}
        // A points match is only about the points; a capture zone makes one of any job.
        const auto* was=jobs::pointsOf(draft_);bool zones=jobs::shoots(draft_);for(auto& a:draft_.areas)zones|=a.capture;
        if(was||zones){jobs::Objective o;if(was)o=*was;else{o.kind=jobs::ObjectiveKind::Points;o.cases=100;o.seconds=600;}s.objectives={o};}
        draft_.stages={s};}
    // What the menus change is a trigger's action: its object follows (jobs::adopt). An object no trigger places any more
    // because this change deleted what placed it goes with it; one that was already placed by nothing stays.
#ifndef MUTANT_STRANDBOX_OBJECT_LEFT
    if(!undo_.empty()){auto placed=[](const jobs::Job& j){std::set<std::string> v;for(auto& t:j.triggers)for(auto& a:t.actions)if(a.kind==jobs::ActionKind::Spawn&&!a.object.empty())v.insert(a.object);return v;};
        const auto before=placed(undo_.back()),now=placed(draft_);auto& l=draft_.objects;
        l.erase(std::remove_if(l.begin(),l.end(),[&](const jobs::Object& o){return before.count(o.id)&&!now.count(o.id);}),l.end());}
#endif
    jobs::adopt(draft_);
    errors_=problems(draft_);
    // A draft never published keeps no id: the local id follows the rules (localId), as the parser gives it.
    ++edits_;
}
std::string Editor::nextId(char prefix) const {
    for(unsigned n=1;;++n){const std::string id=std::string(1,prefix)+std::to_string(n);bool used=id=="start"||id=="finish";
        for(auto& c:draft_.checkpoints)used|=c.id==id;
        for(auto& a:draft_.areas)used|=a.id==id;
        for(auto& s:draft_.stages)used|=s.id==id;
        for(auto& t:draft_.triggers)used|=t.id==id;
        for(auto& p:draft_.paths)used|=p.id==id;
        if(!used)return id;}
}
std::optional<size_t> Editor::nearestCheckpoint(const Here& h) const {
    if(!h.known||draft_.checkpoints.empty())return std::nullopt;
    size_t best=0;for(size_t i=1;i<draft_.checkpoints.size();++i)if(route::ground(draft_.checkpoints[i].at,h.at)<route::ground(draft_.checkpoints[best].at,h.at))best=i;
    return best;
}
std::optional<size_t> Editor::nearestArea(const Here& h) const {
    if(!h.known||draft_.areas.empty())return std::nullopt;
    auto centre=[&](const jobs::Area& a){if(a.circle)return a.at;jobs::Point p;for(auto& c:a.corners){p.x+=c[0];p.z+=c[1];}p.x/=double(a.corners.size());p.z/=double(a.corners.size());return p;};
    size_t best=0;for(size_t i=1;i<draft_.areas.size();++i)if(route::ground(centre(draft_.areas[i]),h.at)<route::ground(centre(draft_.areas[best]),h.at))best=i;
    return best;
}
void Editor::setLine(const std::vector<jobs::Point>& points){
    jobs::Line l;if(draft_.line){l.width=draft_.line->width;l.mustFollow=draft_.line->mustFollow;l.grace=draft_.line->grace;}
    route::Route r;r.name="Job";r.points=route::fit(points);
    l.points=route::encode(r);   // throws with route::invalid's reason
    auto d=route::decode(l.points);if(!d)throw std::invalid_argument("the line could not be read back");
    l.decoded=d->points;draft_.line=l;
    if(managed_)draft_.start.at=l.decoded.front();
}
double Editor::recorded() const {double m=0;for(size_t i=1;i<raw_.size();++i)m+=route::ground(raw_[i-1],raw_[i]);return m;}
void Editor::sample(const Here& h,uint64_t ms){
    if(!recording_||!h.known)return;
    if(!raw_.empty()&&(ms<rawAt_+route::Recorder::MinGapMs||route::ground(raw_.back(),h.at)<route::Recorder::Step))return;
    if(raw_.size()>=route::Recorder::Samples)return;
    raw_.push_back(h.at);rawAt_=ms;
}
std::string Editor::stopRecording(){
    recording_=false;
    if(recordingPath_){recordingPath_=false;
        if(raw_.size()<2){raw_.clear();return "the patrol route is too short: nothing recorded";}
        if(draft_.paths.size()>=jobs::PathsMax){raw_.clear();return "at most 16 patrol routes";}
        jobs::Path p;p.id=nextId('r');route::Route r;r.name="Path";r.points=route::fit(raw_);
        try{p.points=route::encode(r);}catch(const std::exception& e){raw_.clear();return std::string("the patrol route was not kept: ")+e.what();}
        auto d=route::decode(p.points);if(!d){raw_.clear();return "the patrol route could not be read back";}
        p.decoded=d->points;remember();draft_.paths.push_back(p);raw_.clear();changed();
        return "recorded patrol route "+p.id+": "+metres(route::length(p.decoded))+", "+std::to_string(p.decoded.size())+" points (a spawn's option move.route names it)";}
    if(raw_.size()<2){raw_.clear();return "the line is too short: nothing recorded";}
    remember();
    try{setLine(raw_);}catch(const std::exception& e){undo_.pop_back();raw_.clear();return std::string("the line was not kept: ")+e.what();}
    raw_.clear();changed();
    return "line recorded: "+metres(route::length(draft_.line->decoded))+", "+std::to_string(draft_.line->decoded.size())+" points";
}
std::string Editor::optionValue(int64_t option,int64_t value) const {
    const auto* d=trapopts::at(size_t(std::max<int64_t>(option,0)));if(!d||value<0)return {};
    switch(d->type){
    case trapopts::Type::Enum:{const auto v=trapopts::values(*d);return size_t(value)<v.size()?v[size_t(value)]:std::string();}
    case trapopts::Type::Bool:return value==0?"false":value==1?"true":"";
    case trapopts::Type::Id:return value>=1&&size_t(value)<=draft_.paths.size()?draft_.paths[size_t(value-1)].id:std::string();
    case trapopts::Type::Int:return std::to_string(value);
    case trapopts::Type::Name:return {};}   // typed: spawnopt N player NAME
    return {};
}
bool Editor::when(jobs::Trigger& t,int64_t on,int64_t which,int64_t seconds,std::string& why) const {
    if(on<0||on>int64_t(OnLast)){why="the condition is 0 to "+std::to_string(OnLast);return false;}
    switch(On(on)){
    case On::Enter:case On::Leave:{
        if(draft_.areas.empty()){why="place an area first (Areas)";return false;}
        if(which<0||which>int64_t(draft_.areas.size())){why="there is no area "+std::to_string(which);return false;}
        t.when.kind=On(on)==On::Enter?jobs::WhenKind::Enter:jobs::WhenKind::Leave;t.when.ref=draft_.areas[which?size_t(which-1):draft_.areas.size()-1].id;return true;}
    case On::Checkpoint:{
        if(draft_.checkpoints.empty()){why="drop a checkpoint first (Points)";return false;}
        if(which<0||which>int64_t(draft_.checkpoints.size())){why="there is no checkpoint "+std::to_string(which);return false;}
        t.when.kind=jobs::WhenKind::Checkpoint;t.when.ref=draft_.checkpoints[which?size_t(which-1):draft_.checkpoints.size()-1].id;return true;}
    case On::After:
        if(seconds<1||seconds>int64_t(jobs::SecondsMax)){why="after 1 to 43200 seconds";return false;}
        t.when.kind=jobs::WhenKind::After;t.when.seconds=unsigned(seconds);return true;
    case On::StageStart:case On::StageEnd:{
        if(draft_.stages.empty()){why="there is no stage";return false;}
        if(which<0||which>int64_t(draft_.stages.size())){why="there is no stage "+std::to_string(which);return false;}
        t.when.kind=On(on)==On::StageStart?jobs::WhenKind::StageStart:jobs::WhenKind::StageEnd;t.when.ref=draft_.stages[which?size_t(which-1):draft_.stages.size()-1].id;return true;}
    case On::CasesBelow:   // the seconds picker's number is the cases
        if(seconds<1||seconds>int64_t(jobs::CasesMax)){why="cases below 1 to 40";return false;}
        t.when.kind=jobs::WhenKind::CasesBelow;t.when.cases=unsigned(seconds);return true;
    case On::Down:t.when.kind=jobs::WhenKind::Down;return true;
    case On::Caught:t.when.kind=jobs::WhenKind::Caught;return true;
    case On::Cleared:{   // a spawn trap's trigger: WHICH its number (0: the last spawn trap)
        std::vector<size_t> spawns;for(size_t i=0;i<draft_.triggers.size();++i)for(auto& a:draft_.triggers[i].actions)if(a.kind==jobs::ActionKind::Spawn){spawns.push_back(i);break;}
        if(spawns.empty()){why="place a spawn trap first (Traps)";return false;}
        if(which<0||size_t(which)>draft_.triggers.size()){why="there is no trigger "+std::to_string(which);return false;}
        const size_t i=which?size_t(which-1):spawns.back();
        if(std::find(spawns.begin(),spawns.end(),i)==spawns.end()){why="trigger "+std::to_string(which)+" has no spawn";return false;}
        t.when.kind=jobs::WhenKind::Cleared;t.when.ref=draft_.triggers[i].id;return true;}}
    return false;
}
Result Editor::trigger(jobs::Trigger t,const std::vector<std::string>& w,size_t at,const Here&){
    // w[at..at+2]: when, which, seconds
    if(w.size()<at+3)return refuse("the condition needs when, which and seconds");
    auto on=number(w[at]),which=number(w[at+1]),sec=number(w[at+2]);
    if(!on||!which||!sec)return refuse("the condition's numbers");
    std::string why;if(!when(t,*on,*which,*sec,why))return refuse(why);
    if(draft_.triggers.size()>=jobs::TriggersMax)return refuse("at most 500 triggers");
    remember();t.id=nextId('t');t.who=jobs::Who::First;t.once=true;draft_.triggers.push_back(t);changed();
    std::string cond=t.when.kind==jobs::WhenKind::After?"after "+std::to_string(t.when.seconds)+" s":t.when.kind==jobs::WhenKind::CasesBelow?"cases below "+std::to_string(t.when.cases):std::string(onName(unsigned(*on)))+(t.when.ref.empty()?"":" "+t.when.ref);
    return done(t.id+": "+cond+" -> "+jobs::actionName(t.actions.front().kind));
}
// ---- Places and actions shared by the trap verbs and "actadd" --------------------------------------------------------
std::optional<size_t> Editor::triggerAt(int64_t n) const {
    if(n<0||draft_.triggers.empty()||size_t(n)>draft_.triggers.size())return std::nullopt;
    return n?size_t(n-1):draft_.triggers.size()-1;
}
std::optional<size_t> Editor::stageAt(int64_t n) const {
    if(n<1||size_t(n)>draft_.stages.size())return std::nullopt;
    return size_t(n-1);
}
bool Editor::place(int64_t at,const Here& h,jobs::Action& a,std::string& why) const {
    if(at==0){why=unplaced(h);if(!why.empty())return false;a.at=h.at;return true;}
    if(at>0&&size_t(at)<=draft_.checkpoints.size()){a.at=draft_.checkpoints[size_t(at-1)].at;return true;}
    why="there is no checkpoint "+std::to_string(at);return false;
}
std::optional<jobs::Action> Editor::makeBoss(int64_t k,int64_t at,const Here& h,std::string& why) const {
    if(k<0||k>=int64_t(BossKinds)){why="the boss is 0 to 6";return std::nullopt;}
    if(auto no=bossUnavailable(unsigned(k));!no.empty()){why=std::string(bossName(unsigned(k)))+" boss trap: "+no;return std::nullopt;}
    jobs::Action a;a.kind=jobs::ActionKind::BossTrap;a.boss=bossName(unsigned(k));a.where=jobs::Where::Self;
    if(!place(at,h,a,why))return std::nullopt;
    return a;
}
std::optional<jobs::Action> Editor::makeMule(int64_t k,int64_t at,const Here& h,std::string& why) const {
    if(k<1||k>int64_t(jobs::MuleTrapMax)){why="a MULE trap has 1 to 8 MULEs";return std::nullopt;}
    jobs::Action a;a.kind=jobs::ActionKind::MuleTrap;a.count=unsigned(k);a.where=jobs::Where::Self;
    if(!place(at,h,a,why))return std::nullopt;
    return a;
}
std::optional<jobs::Action> Editor::makeSpawn(int64_t k,int64_t c,int64_t b,int64_t r,int64_t at,const Here& h,std::string& why) const {
    if(k<0||k>=int64_t(spawnKinds())){why="which kind (0 to "+std::to_string(spawnKinds()-1)+")";return std::nullopt;}
    const auto* info=spawnkinds::at(size_t(k));
    if(auto no=spawnUnavailable(size_t(k));!no.empty()){why=std::string(info->name)+": not available: "+no;return std::nullopt;}
    const int64_t most=int64_t(std::min(spawnkinds::CountMax,info->limit));   // the kind's own ceiling (a ghost 1, gazers 256)
    if(c<1||c>most){why=std::string("a spawn of ")+info->name+" has 1 to "+std::to_string(most);return std::nullopt;}
    if(b<0||b>2||!spawnkinds::allows(*info,spawnkinds::Behaviour(b))){why=std::string(info->name)+" cannot "+(b>=0&&b<=2?spawnkinds::behaviourName(spawnkinds::Behaviour(b)):"do that");return std::nullopt;}
    if(r<0||r>int64_t(spawnkinds::SpreadMax)){why="the spread is 0 to 500 m";return std::nullopt;}
    jobs::Action a;a.kind=jobs::ActionKind::Spawn;a.spawn=info->name;a.count=unsigned(c);a.behaviour=spawnkinds::Behaviour(b);
    a.spread=r?unsigned(r):unsigned(info->spread);
    if(a.spawn=="btarea"&&a.spread<10){why="a BT area's radius (spread) is 10 to 500 m";return std::nullopt;}
    a.where=jobs::Where::Self;
    if(!place(at,h,a,why))return std::nullopt;
    return a;
}
std::optional<jobs::Action> Editor::makeArena(int64_t replay,std::string& why) const {
    if(replay<int64_t(jobs::ReplayFirst)||replay>int64_t(jobs::ReplayLast)){why="the replay is "+std::to_string(jobs::ReplayFirst)+" to "+std::to_string(jobs::ReplayLast);return std::nullopt;}
    if(auto no=arenaUnavailable(unsigned(replay));!no.empty()){why=arenaName(unsigned(replay))+": "+no;return std::nullopt;}
    jobs::Action a;a.kind=jobs::ActionKind::Arena;a.replay=unsigned(replay);a.where=jobs::Where::Self;
    return a;
}
// ---- Polygons and height bands ---------------------------------------------------------------------------------------
std::optional<size_t> Editor::polygonAt(int64_t n,const Here& h) const {
    if(n<0)return std::nullopt;
    if(n>0){if(size_t(n)>draft_.areas.size()||draft_.areas[size_t(n-1)].circle)return std::nullopt;return size_t(n-1);}
    if(!h.known)return std::nullopt;
    std::optional<size_t> best;double bestAt=0;
    for(size_t i=0;i<draft_.areas.size();++i){const auto& a=draft_.areas[i];if(a.circle)continue;
        jobs::Point c;for(auto& k:a.corners){c.x+=k[0];c.z+=k[1];}c.x/=double(a.corners.size());c.z/=double(a.corners.size());
        const double d=route::ground(c,h.at);if(!best||d<bestAt){best=i;bestAt=d;}}
    return best;
}
Result Editor::polyEdit(const std::vector<std::string>& w,const Here& h){
    const std::string what=w.size()>1?w[1]:"";
    auto n=[&](size_t i)->std::optional<int64_t>{return i<w.size()?number(w[i]):std::nullopt;};
    auto here=[&]{return std::array<double,2>{quantised(h.at.x),quantised(h.at.z)};};
    if(what=="start"){
        if(placing_)return refuse("already placing a polygon: add corners, close it or cancel");
        if(draft_.areas.size()>=jobs::AreasMax)return refuse("at most 64 areas");
        placing_=true;corners_.clear();return done("polygon: stand at each corner and add it (3 to 32), then close");}
    if(what=="corner"){
        if(!placing_)return refuse("no polygon is being placed: start one first");
        if(auto no=unplaced(h);!no.empty())return refuse(no);
        if(corners_.size()>=jobs::CornersMax)return refuse("a polygon has at most 32 corners");
        const auto c=here();
        if(!corners_.empty()&&corners_.back()==c)return refuse("this is the last corner's place: move on first");
        corners_.push_back(c);return done("polygon corner "+std::to_string(corners_.size())+" at "+number1(c[0])+", "+number1(c[1]));}
    if(what=="undo"){
        if(!placing_||corners_.empty())return refuse("no corner to take back");
        corners_.pop_back();return done("the last corner taken back; "+std::to_string(corners_.size())+" left");}
    if(what=="cancel"){
        if(!placing_)return refuse("no polygon is being placed");
        placing_=false;corners_.clear();return done("polygon cancelled");}
    if(what=="close"){
        if(!placing_)return refuse("no polygon is being placed: start one first");
        const auto half=n(2).value_or(0);if(half<0||half>500)return refuse("the height band is 0 (none) to 500 m either side of your height");
        const auto check=polygonCheck(corners_);if(!check.error.empty())return refuse(check.error);
        if(draft_.areas.size()>=jobs::AreasMax)return refuse("at most 64 areas");
        if(half>0)if(auto no=unplaced(h);!no.empty())return refuse(no);
        remember();jobs::Area a;a.id=nextId('a');a.circle=false;a.corners=corners_;
#ifndef MUTANT_STRANDBOX_BAND_FLIPPED
        if(half>0){a.band=true;a.low=quantised(h.at.y-double(half));a.high=quantised(h.at.y+double(half));}
#else
        if(half>0){a.band=true;a.low=quantised(h.at.y+double(half));a.high=quantised(h.at.y-double(half));}
#endif
        draft_.areas.push_back(a);placing_=false;corners_.clear();changed();
        return done("area "+std::to_string(draft_.areas.size())+" ("+a.id+"): a polygon of "+std::to_string(a.corners.size())+" corners"+
                    (a.band?", height "+number1(a.low)+" to "+number1(a.high):std::string())+(check.warning.empty()?"":"; "+check.warning));}
    if(what=="move"||what=="ins"||what=="del"){
        const auto x=n(2),k=n(3);if(!x||!k)return refuse("poly "+what+" POLYGON CORNER");
        const auto i=polygonAt(*x,h);if(!i)return refuse(*x?"area "+std::to_string(*x)+" is not a polygon":"there is no polygon");
        jobs::Area& a=draft_.areas[*i];
        if(*k<1||size_t(*k)>a.corners.size())return refuse("polygon "+a.id+" has corners 1 to "+std::to_string(a.corners.size()));
        Corners c=a.corners;const size_t at=size_t(*k-1);
        if(what!="del")if(auto no=unplaced(h);!no.empty())return refuse(no);
        if(what=="move")c[at]=here();
        else if(what=="ins"){if(c.size()>=jobs::CornersMax)return refuse("a polygon has at most 32 corners");c.insert(c.begin()+long(at)+1,here());}
        else{if(c.size()<=jobs::CornersMin)return refuse("a polygon has at least 3 corners");c.erase(c.begin()+long(at));}
        const auto check=polygonCheck(c);if(!check.error.empty())return refuse(check.error);
        remember();a.corners=c;changed();
        return done("polygon "+a.id+": corner "+std::to_string(*k)+(what=="move"?" moved here":what=="ins"?" has a new corner after it":" deleted")+(check.warning.empty()?"":"; "+check.warning));}
    return refuse("poly start, corner, undo, close, cancel, move, ins or del");
}
Result Editor::bandEdit(const std::vector<std::string>& w,const Here& h){
    auto n=[&](size_t i)->std::optional<int64_t>{return i<w.size()?number(w[i]):std::nullopt;};
    const auto x=n(1),half=n(2);if(!x||!half||*half<0||*half>500)return refuse("band POLYGON METRES (0 takes it off; at most 500)");
    const auto i=polygonAt(*x,h);if(!i)return refuse(*x?"area "+std::to_string(*x)+" is not a polygon (only a polygon has a height band)":"there is no polygon");
    jobs::Area& a=draft_.areas[*i];
    if(*half==0){if(!a.band)return refuse("polygon "+a.id+" has no height band");remember();a.band=false;a.low=a.high=0;changed();return done("polygon "+a.id+": no height band");}
    if(auto no=unplaced(h);!no.empty())return refuse(no);
    remember();a.band=true;a.low=quantised(h.at.y-double(*half));a.high=quantised(h.at.y+double(*half));changed();
    return done("polygon "+a.id+": height "+number1(a.low)+" to "+number1(a.high)+" (your height +/- "+std::to_string(*half)+" m)");
}
// ---- Stages and objectives -------------------------------------------------------------------------------------------
std::string Editor::ownStages() const {
#ifndef MUTANT_STRANDBOX_MANAGED_EDIT
    if(managed_)return "Strandbox makes this draft's stage from its checkpoints and line: add a stage (Stages) to write the stages yourself";
#endif
    return {};
}
Result Editor::stageEdit(const std::string& v,const std::vector<std::string>& w,const Here& h){
    auto n=[&](size_t i)->std::optional<int64_t>{return i<w.size()?number(w[i]):std::nullopt;};
    if(v=="stageadd"){
        if(draft_.stages.size()>=jobs::StagesMax)return refuse("at most 32 stages");
        remember();const bool was=managed_;managed_=false;
        jobs::Stage s;s.id=nextId('s');draft_.stages.push_back(s);changed();
        return done("stage "+s.id+" added"+(was?": the stages are yours from now on (new checkpoints are no longer added to them)":"")+"; give it an objective");}
    if(v=="stagedel"){
        const auto i=n(1)?stageAt(*n(1)):std::nullopt;if(!i)return refuse("there is no such stage");
        if(draft_.stages.size()==1)return refuse("a job needs one stage");
        remember();const std::string id=draft_.stages[*i].id;draft_.stages.erase(draft_.stages.begin()+long(*i));changed();
        return done("stage "+id+" deleted");}
    if(v=="stageany"){
        if(auto no=ownStages();!no.empty())return refuse(no);
        const auto i=n(1)?stageAt(*n(1)):std::nullopt;if(!i)return refuse("there is no such stage");
        const auto a=n(2);if(!a||*a<0||*a>1)return refuse("stageany STAGE 0 (all objectives) or 1 (any)");
        remember();draft_.stages[*i].any=*a!=0;changed();
        return done("stage "+draft_.stages[*i].id+(*a?" ends when any objective is done":" ends when every objective is done"));}
    if(v=="finishhere"){
        if(auto no=ownStages();!no.empty())return refuse("the finish is the line's end: "+no);
        auto r=n(1);if(!r||*r<int64_t(jobs::ZoneMin)||*r>int64_t(jobs::ZoneMax))return refuse("the finish radius is 2 to 50 m");
        if(auto no=unplaced(h);!no.empty())return refuse(no);
        remember();draft_.finish=jobs::Zone{h.at,unsigned(*r)};finishRadius_=unsigned(*r);changed();return done("finish here, "+std::to_string(*r)+" m");}
    return refuse("unknown edit \""+v+"\"");
}
Result Editor::objectiveEdit(const std::string& v,const std::vector<std::string>& w){
    auto n=[&](size_t i)->std::optional<int64_t>{return i<w.size()?number(w[i]):std::nullopt;};
    if(auto no=ownStages();!no.empty())return refuse(no);
    if(v=="objdel"){
        const auto i=n(1)?stageAt(*n(1)):std::nullopt;if(!i)return refuse("there is no such stage");
        auto& obj=draft_.stages[*i].objectives;const auto k=n(2);
        if(!k||*k<0||size_t(*k)>obj.size()||obj.empty())return refuse("there is no such objective");
        remember();obj.erase(obj.begin()+long(*k?*k-1:long(obj.size())-1));changed();return done("objective deleted from stage "+draft_.stages[*i].id);}
    // obj KIND STAGE ...
    if(w.size()<3)return refuse("obj KIND STAGE ...");
    const std::string kind=w[1];const auto si=n(2)?stageAt(*n(2)):std::nullopt;if(!si)return refuse("there is no such stage");
    jobs::Stage& st=draft_.stages[*si];
    if(st.objectives.size()>=jobs::ObjectivesMax)return refuse("at most 8 objectives in a stage");
    jobs::Objective o;
    auto cp=[&](int64_t x,std::string& id)->bool{if(x<1||size_t(x)>draft_.checkpoints.size())return false;id=draft_.checkpoints[size_t(x-1)].id;return true;};
    if(kind=="reach"){
        const auto order=n(3),all=n(4);if(!order||!all||*order<0||*order>1||*all<0||*all>1||w.size()<6)return refuse("obj reach STAGE ORDER ALL CHECKPOINT...");
        o.kind=jobs::ObjectiveKind::Reach;o.order=*order!=0;o.all=*all!=0;
        for(size_t k=5;k<w.size();++k){const auto x=number(w[k]);std::string id;if(!x||!cp(*x,id))return refuse("there is no checkpoint "+w[k]);o.checkpoints.push_back(id);}}
    else if(kind=="follow"){if(!draft_.line)return refuse("record a line first");o.kind=jobs::ObjectiveKind::Follow;}
    else if(kind=="deliver"){
        const auto c=n(3),to=n(4);if(!c||!to||*c<1||*c>int64_t(jobs::CasesMax))return refuse("obj deliver STAGE CASES TO: 1 to 40 cases");
        o.kind=jobs::ObjectiveKind::Deliver;o.cases=unsigned(*c);
        if(*to==0){if(!draft_.finish)return refuse("deliver to the finish needs a finish (Stages: Set the finish here)");o.to="finish";}
        else if(!cp(*to,o.to))return refuse("there is no checkpoint "+std::to_string(*to));}
    else if(kind=="defeat"){
        const auto t=n(3);if(!t||*t<0||size_t(*t)>draft_.triggers.size())return refuse("there is no such trigger");
        size_t i=draft_.triggers.size();
        auto trap=[&](const jobs::Trigger& g){for(auto& a:g.actions)if(a.kind==jobs::ActionKind::Spawn||a.kind==jobs::ActionKind::BossTrap||a.kind==jobs::ActionKind::Arena)return true;return false;};
        if(*t)i=size_t(*t-1);else for(size_t k=0;k<draft_.triggers.size();++k)if(trap(draft_.triggers[k]))i=k;
        if(i>=draft_.triggers.size()||!trap(draft_.triggers[i]))return refuse("that trigger has no spawn, boss trap or arena");
        o.kind=jobs::ObjectiveKind::Defeat;o.trigger=draft_.triggers[i].id;}
    else if(kind=="survive"){
        const auto s=n(3),a=n(4);if(!s||*s<1||*s>int64_t(jobs::SecondsMax))return refuse("survive 1 to 43200 seconds");
        o.kind=jobs::ObjectiveKind::Survive;o.seconds=unsigned(*s);
        if(a&&*a>0){if(size_t(*a)>draft_.areas.size())return refuse("there is no area "+std::to_string(*a));o.area=draft_.areas[size_t(*a-1)].id;}}
    else if(kind=="hold"){
        const auto a=n(3),p=n(4),s=n(5);
        if(!a||*a<1||size_t(*a)>draft_.areas.size())return refuse("obj hold STAGE AREA PLAYERS SECONDS: there is no such area");
        if(!p||*p<1||*p>int64_t(jobs::TeamMax))return refuse("hold needs 1 to 32 players");
        if(!s||*s<1||*s>int64_t(jobs::SecondsMax))return refuse("hold 1 to 43200 seconds");
        o.kind=jobs::ObjectiveKind::Hold;o.area=draft_.areas[size_t(*a-1)].id;o.players=unsigned(*p);o.seconds=unsigned(*s);}
    else return refuse("the objective is reach, follow, deliver, defeat, survive or hold");
    remember();st.objectives.push_back(o);changed();
    return done("stage "+st.id+": objective "+std::to_string(st.objectives.size())+" "+kind);
}
// ---- Triggers: who, every, the condition; several actions ---------------------------------------------------------------
Result Editor::triggerEdit(const std::string& v,const std::vector<std::string>& w,const Here&){
    auto n=[&](size_t i)->std::optional<int64_t>{return i<w.size()?number(w[i]):std::nullopt;};
    const auto x=n(1);const auto i=x?triggerAt(*x):std::nullopt;if(!i)return refuse("there is no such trigger");
    jobs::Trigger& t=draft_.triggers[*i];
    if(v=="trigwho"){
        const auto k=n(2);if(!k||*k<0||*k>3)return refuse("trigwho TRIGGER WHO: 0 first, 1 each, 2 all, 3 team");
        remember();t.who=jobs::Who(*k);changed();return done(t.id+" fires for "+whoName(unsigned(*k)));}
    if(v=="trigevery"){
        const auto s=n(2);if(!s||(*s!=0&&(*s<int64_t(jobs::EveryMin)||*s>3600)))return refuse("every is 0 (once) or 10 to 3600 seconds");
        remember();
#ifndef MUTANT_STRANDBOX_EVERY_ONCE
        t.once=*s==0;
#endif
        t.every=unsigned(*s);changed();
        return done(*s?t.id+" fires every "+std::to_string(*s)+" s":t.id+" fires once");}
    // trigwhen TRIGGER WHEN WHICH SECONDS
    const auto on=n(2),which=n(3),sec=n(4);if(!on||!which||!sec)return refuse("trigwhen TRIGGER WHEN WHICH SECONDS");
    jobs::Trigger c=t;c.when=jobs::When{};std::string why;if(!when(c,*on,*which,*sec,why))return refuse(why);
#ifndef MUTANT_STRANDBOX_CLEARED_SELF
    if(c.when.kind==jobs::WhenKind::Cleared&&c.when.ref==t.id)return refuse("a trap cannot clear itself: name another trigger's trap");
#endif
    remember();t=c;changed();return done(t.id+": "+onName(unsigned(*on))+(t.when.ref.empty()?"":" "+t.when.ref));
}
Result Editor::actionEdit(const std::string& v,const std::vector<std::string>& w,const Here& h){
    auto n=[&](size_t i)->std::optional<int64_t>{return i<w.size()?number(w[i]):std::nullopt;};
    if(v=="actdel"||v=="actwhere"){
        const auto i=n(1)?triggerAt(*n(1)):std::nullopt;if(!i)return refuse("there is no such trigger");
        jobs::Trigger& t=draft_.triggers[*i];const auto m=n(2);
        if(!m||*m<0||size_t(*m)>t.actions.size())return refuse(t.id+" has "+std::to_string(t.actions.size())+" actions");
        const size_t k=*m?size_t(*m-1):t.actions.size()-1;
        if(v=="actdel"){
#ifndef MUTANT_STRANDBOX_ACTION_LAST
            if(t.actions.size()==1)return refuse("a trigger needs one action: delete the trigger (trigdel) instead");
#endif
            remember();t.actions.erase(t.actions.begin()+long(k));changed();return done(t.id+": action "+std::to_string(k+1)+" deleted");}
        const auto wh=n(3);if(!*m||!wh||*wh<0||*wh>2)return refuse("actwhere TRIGGER ACTION WHERE: 0 self, 1 team, 2 one");
        remember();t.actions[k].where=jobs::Where(*wh);changed();return done(t.id+": action "+std::to_string(k+1)+" is for "+whereName(unsigned(*wh)));}
    // actadd KIND TRIGGER ...
    if(w.size()<3)return refuse("actadd KIND TRIGGER ...");
    const std::string kind=w[1];const auto i=n(2)?triggerAt(*n(2)):std::nullopt;if(!i)return refuse("there is no such trigger");
    jobs::Trigger& t=draft_.triggers[*i];
    if(t.actions.size()>=jobs::ActionsMax)return refuse(t.id+" has 8 actions already");
    std::string why;jobs::Action a;
    auto fail=[&](const std::string& s){return refuse(s);};
    if(kind=="message"||kind=="succeed"||kind=="fail"){
        const std::string text=rest(w,3);if(!printable(text,jobs::MessageMax,false))return fail("a message is 1 to 120 characters that show");
        a.kind=kind=="message"?jobs::ActionKind::Message:kind=="succeed"?jobs::ActionKind::Succeed:jobs::ActionKind::Fail;a.text=text;
        a.where=kind=="message"?jobs::Where::Team:jobs::Where::Self;}
    else if(kind=="rain"){const auto s=n(3);if(!s||*s<int64_t(jobs::RainMin)||*s>int64_t(jobs::RainMax))return fail("timefall lasts 10 to 600 s");
        a.kind=jobs::ActionKind::Rain;a.seconds=unsigned(*s);a.where=jobs::Where::Team;}
    else if(kind=="marker"){const auto s=n(3);if(!s||*s<int64_t(jobs::MarkerMin)||*s>int64_t(jobs::MarkerMax))return fail("a marker lasts 5 to 600 s");
        a.kind=jobs::ActionKind::Marker;a.seconds=unsigned(*s);a.where=jobs::Where::Team;if(!place(n(4).value_or(0),h,a,why))return fail(why);}
    else if(kind=="alarm"){a.kind=jobs::ActionKind::Alarm;}
    else if(kind=="catcher"){a.kind=jobs::ActionKind::Catcher;}
    else if(kind=="mules"){const auto e=n(3);if(!e||*e<1||*e>int64_t(jobs::MulesEastMax))return fail("the MULEs go 1 to 50 (hundreds of metres) east");
        a.kind=jobs::ActionKind::MulesTo;a.east=unsigned(*e);}
    else if(kind=="boss"){const auto k=n(3);if(!k)return fail("which boss");auto b=makeBoss(*k,n(4).value_or(0),h,why);if(!b)return fail(why);a=*b;}
    else if(kind=="mule"){const auto k=n(3);if(!k)return fail("how many MULEs");auto b=makeMule(*k,n(4).value_or(0),h,why);if(!b)return fail(why);a=*b;}
    else if(kind=="spawn"){const auto k=n(3),c=n(4),b=n(5),r=n(6);if(!k||!c||!b||!r)return fail("actadd spawn TRIGGER KIND COUNT BEHAVIOUR SPREAD [AT]");
        auto s=makeSpawn(*k,*c,*b,*r,n(7).value_or(0),h,why);if(!s)return fail(why);a=*s;}
    else if(kind=="arena"){const auto r=n(3);if(!r)return fail("which replay");auto b=makeArena(*r,why);if(!b)return fail(why);a=*b;}
    else if(kind=="stage"){const auto s=n(3)?stageAt(*n(3)):std::nullopt;if(!s)return fail("there is no such stage");a.kind=jobs::ActionKind::Stage;a.stage=draft_.stages[*s].id;}
    else return fail("the action is message, rain, marker, alarm, catcher, mules, boss, mule, spawn, arena, succeed, fail or stage");
    remember();t.actions.push_back(a);changed();
    return done(t.id+": action "+std::to_string(t.actions.size())+" "+jobs::actionName(a.kind)+(a.kind==jobs::ActionKind::Arena?" (a fallback: needs job_arena_fallback on in the config and the server's job_fallback)":""));
}
// ---- The story catalogue -----------------------------------------------------------------------------------------------
Result Editor::storyEdit(const std::vector<std::string>& w){
    if(w.size()!=2)return refuse("story ENTRY (a catalogue entry's id, or order-HEX)");
    std::string why;auto e=jobs::storyEntry(jobs::CatalogueId,w[1],&why);
    if(!e)return refuse(why);
    recording_=false;recordingPath_=false;raw_.clear();undo_.clear();redo_.clear();dry_=false;placing_=false;corners_.clear();++draftSerial_;
    draft_=jobs::storyJob(*e);draft_.id.clear();managed_=false;finishRadius_=10;
    active_=true;shown_=true;level_=0;page_=0;row_=0;changed();edits_=0;
    return done("story job: "+e->name+"; add rules and triggers on top",Effect::Show);
}
std::vector<scene::Object> Editor::things() const {
    auto v=scenejob::objects(draft_);
    // A draft that Strandbox manages ends where its line ends: that finish is not a thing of its own.
    if(managed_&&draft_.line)v.erase(std::remove_if(v.begin(),v.end(),[](const scene::Object& o){return o.kind==scene::Kind::Finish;}),v.end());
    return v;
}
const jobs::Object* Editor::person() const {return selected_.size()==1?jobs::personOf(draft_,selected_.front()):nullptr;}
Writing Editor::writing() const {
    if(const auto* p=person();p&&!field_.empty()&&fieldOf_==p->id){   // one of the things they say, or can be told
        const auto nth=[&](const char* k)->int{const std::string s=k;return field_.rfind(s,0)==0?std::atoi(field_.c_str()+s.size()):0;};
        if(field_=="call")return {"What they call out",p->talk.call,personkinds::CallMax};
        if(field_=="then")return {"Shown to whoever hears it",scenejob::messageOf(draft_,heeded(p->id)),jobs::MessageMax};
        if(const int n=nth("say"))return {"What they say",size_t(n)<=p->talk.lines.size()?p->talk.lines[size_t(n)-1]:std::string(),personkinds::LineMax};
        if(const int n=nth("answer"))return {"An answer to it",size_t(n)<=p->talk.answers.size()?p->talk.answers[size_t(n)-1]:std::string(),personkinds::AnswerMax};}
    if(!selected_.empty())for(auto& o:things())if(o.id==selected_.front()){using K=scene::Kind;
        if(o.kind==K::Camera&&field_=="words"&&fieldOf_==o.id){const auto i=o.options.find("words");return {"Words under the picture",i==o.options.end()?std::string():i->second,shotkinds::TextMax};}
        if(o.kind==K::Sign){const auto t=scenejob::signOf(o).text;return {"What the sign says",t==signkinds::Fresh?std::string():t,signkinds::TextMax};}
        if(o.kind==K::Pick&&field_=="then"&&fieldOf_==o.id)return {"Shown once it is collected",scenejob::messageOf(draft_,o.id),jobs::MessageMax};
        if(o.kind==K::Area)return {"Message for whoever enters here",scenejob::messageOf(draft_,o.id),jobs::MessageMax};
        if(o.kind==K::Weather)return {"Name",o.name,jobs::NameMax};
        if(o.kind!=K::Start&&o.kind!=K::Finish&&o.kind!=K::Patrol)return {"Name",o.name,jobs::NameMax};}
    return {"Name of the job",draft_.name,jobs::NameMax};
}
std::optional<Result> Editor::settingEdit(const std::vector<std::string>& w,uint64_t now){
    if(w.size()!=3)return refuse("set KEY VALUE");
    const std::string& k=w[1];const std::string& value=w[2];const auto num=number(value);const auto keep=selected_;
    // Another step of the same setting belongs to the step of undo that began it.
    std::string mark=k;for(auto& id:keep)mark+=" "+id;
    const bool same=mark==setKey_&&now&&now<setAt_+1500&&!undo_.empty();
    jobs::Job j=draft_;std::string line;using M=jobs::Mode;
    auto rule=[&](jobs::Rule r,bool on,unsigned seconds=0){auto& l=j.restrictions;l.erase(std::remove_if(l.begin(),l.end(),[&](auto& x){return x.rule==r;}),l.end());
        if(on){jobs::Restriction x;x.rule=r;x.on=jobs::On::Fail;x.seconds=seconds;l.push_back(x);}};
    auto whole=[&](int64_t lo,int64_t hi){return num&&*num>=lo&&*num<=hi;};
    jobs::Objective* points=nullptr;if(!j.stages.empty())for(auto& o:j.stages[0].objectives)if(o.kind==jobs::ObjectiveKind::Points)points=&o;
    // ---- The job's ----
    if(k=="mode"){
        if(value!="convoy"&&value!="race"&&value!="hostile"&&value!="shoot")return refuse("mode convoy, race, hostile or shoot");
        if(value!="shoot"&&j.pvp&&j.pvp->shoot)j.pvp.reset();                    // nobody is shot in the others
        const bool hunts=points&&!points->chase.empty();if(hunts&&(value=="convoy"||value=="shoot")){scenejob::noChase(j);points=j.stages.empty()||!jobs::pointsOf(j)?nullptr:points;}   // together nobody catches anybody
        if(value=="convoy")j.modes={M::Coop};else if(value=="race"){if(hunts)j.modes={M::Race};else j.modes={M::Race,M::Coop};}else if(value=="hostile"){j.modes={M::Hostile,M::Race};if(!j.pvp)j.pvp=jobs::HostileRules{true,true};}
        else{if(!managed_)return refuse("this job has its own stages");
            j.modes={M::Hostile};j.pvp=jobs::HostileRules{true,false,true};unsigned sides=0;for(auto& a:j.areas)sides=std::max(sides,a.side);
            if(!points){jobs::Objective o;o.kind=jobs::ObjectiveKind::Points;o.cases=200;o.seconds=600;o.sides=sides>1?sides:0;j.stages[0].objectives={o};}}
        line=value=="convoy"?"played together":value=="race"?"a race: everyone for himself":value=="shoot"?"a shoot-out: players shoot each other, and whoever knocks one out has the points":"a hostile race: runners may shove and drain each other";}
    else if(k=="points"){
        if(!managed_)return refuse("this job has its own stages");
        bool zones=false;for(auto& a:j.areas)zones|=a.capture;
        if(!*num&&jobs::shoots(j))return refuse("a shoot-out is played for points");
        if(!whole(0,jobs::PointsLimit)||(*num&&*num<int64_t(jobs::PointsMin)))return refuse("points: 0 for none, or 10 to 10000");
        if(!*num&&zones)return refuse("a capture zone needs points: delete the zone first");
        if(!*num)j.stages[0].objectives.clear();
        else if(points)points->cases=unsigned(*num);
        else{jobs::Objective o;o.kind=jobs::ObjectiveKind::Points;o.cases=unsigned(*num);o.seconds=600;j.stages[0].objectives={o};}
        line=*num?"first to "+value+" points":"no points: the job ends when it is done";}
    else if(k=="survive"){if(!whole(0,120))return refuse("survive: 0 for no, to 120 minutes");
        if(!managed_||jobs::pointsOf(draft_))return refuse("a match for points ends with the points");
        auto& l=j.stages[0].objectives;l.erase(std::remove_if(l.begin(),l.end(),[](const jobs::Objective& o){return o.kind==jobs::ObjectiveKind::Survive;}),l.end());
        if(*num){jobs::Objective o;o.kind=jobs::ObjectiveKind::Survive;o.seconds=unsigned(*num)*60;l.push_back(o);}
        line=*num?"stay alive for "+value+" min":"no time to stay alive for";}
    // How many crystals: 0 none has to be, as many as there are or more: all of them (where they come back so many of them all the same).
    else if(k=="collect"||k=="collectof"){if(!managed_||jobs::pointsOf(draft_))return refuse("a match for points ends with the points");
        std::string tint=pickkinds::Any;const auto was=scenejob::toCollect(j,&tint);if(k=="collectof"){if(value!=pickkinds::Any&&pickkinds::tint(value)<0)return refuse("collectof: any, or a colour of crystals");tint=value;}
        else if(!whole(0,int64_t(jobs::PointsLimit)))return refuse("collect: 0 for none, or how many");
        const unsigned all=jobs::crystalsOf(j,tint);if(!all)return refuse("there are no such crystals in the job");
        bool back=false;for(auto& o:j.objects)back|=!o.tint.empty()&&o.back&&(tint==pickkinds::Any||o.tint==tint);
        std::optional<unsigned> want=was?was:std::optional<unsigned>(0);if(k=="collect")want=!*num?std::nullopt:std::optional<unsigned>(uint64_t(*num)==all||(uint64_t(*num)>all&&!back)?0:unsigned(*num));else if(*want>all&&!back)want=0;
        if(!scenejob::setToCollect(j,want,tint))return refuse("a job has room for eight goals");
        line=!want?"no crystal has to be collected":*want?std::to_string(*want)+" crystals are enough":"all crystals have to be collected";}
    // The enemies who live in the world take no notice of whoever plays it.
    else if(k=="calm"){if(!whole(0,1))return refuse("calm: 0 or 1");j.calm=*num>0;line=j.calm?"the enemies who live out there leave whoever plays alone":"the enemies who live out there notice whoever plays";}
    // Whose work it is, and what has to be finished first.
    else if(k=="faction"){if(value!="none"&&factions::index(value)<0)return refuse("faction: none, bridges, mules or drowned");j.faction=value=="none"?std::string():value;line=j.faction.empty()?"for everyone":std::string("only for ")+factions::Sides[size_t(factions::index(value))].name;}
    else if(k=="opensafter"){if(value!="none"&&(value.size()!=12||value.find_first_not_of("0123456789abcdefghjkmnpqrstvwxyz")!=std::string::npos||value==j.id))return refuse("opensafter: none, or the id of another job of the server");j.after=value=="none"?std::string():value;line=j.after.empty()?"open from the beginning":"opens after "+value;}
    // Whoever falls stands at his last checkpoint again.
    else if(k=="falls"){if(!whole(0,returns::FallsMax)||(*num&&*num<int64_t(returns::FallsMin)))return refuse("falls: 0, or 3 to 50 metres");j.falls=unsigned(*num);line=*num?"whoever falls more than "+value+" m is back at the last checkpoint":"whoever falls stays where they land";}
    // The floor is tar, and the last one who is not in it.
    else if(k=="tar"){const unsigned wait=j.tar.on?j.tar.wait:jobs::Tar().wait;
        if(value=="0"){j.tar=jobs::Tar();line="no tar";}
        else if(value=="1"||value=="rises"){j.tar=jobs::Tar();j.tar.on=true;j.tar.wait=wait;line="the tar rises";}
        else if(value=="ground"){j.tar=jobs::Tar();j.tar.on=j.tar.ground=true;j.tar.rise=0;j.tar.wait=wait;line="the ground is tar";}
        else if(value=="spreads"){j.tar=jobs::Tar();j.tar.on=true;j.tar.rise=0;j.tar.spread=300;j.tar.wait=wait;line="the tar comes from the start";}
        else return refuse("tar: 0, rises, ground or spreads");}
    else if(k=="tarrise"||k=="tarwait"||k=="tarfrom"||k=="tarspread"){if(!j.tar.on)return refuse("set tar rises, ground or spreads first");
        if(k=="tarspread"){if(!j.tar.spread||!whole(int(jobs::TarSpreadMin),int(jobs::TarSpreadMax)))return refuse(j.tar.spread?"tarspread: 10 to 6000 metres a minute":"set tar spreads first");j.tar.spread=unsigned(*num);line="the tar comes "+value+" m a minute";}
        else if(k=="tarrise"){if(j.tar.spread||!whole(j.tar.ground?0:1,jobs::TarRiseMax))return refuse(j.tar.spread?"tar that spreads does not rise":"tarrise: 1 to 600 metres a minute");j.tar.rise=unsigned(*num);line="the tar rises "+value+" m a minute";}
        else if(k=="tarwait"){if(!whole(0,jobs::TarWaitMax))return refuse("tarwait: 0 to 3600 seconds");j.tar.wait=unsigned(*num);line="the tar begins to rise after "+value+" s";}
        else{if(!whole(jobs::TarLow,jobs::TarHigh-1))return refuse("tarfrom: -1000 to 2999 metres over the start");j.tar.from=int(*num);j.tar.to=std::max(j.tar.to,j.tar.from+1);line="the tar begins "+value+" m over the start";}}
    else if(k=="outlast"){if(!whole(0,1))return refuse("outlast: 0 or 1");if(!managed_||jobs::pointsOf(draft_))return refuse("a match for points ends with the points");
        auto& l=j.stages[0].objectives;l.erase(std::remove_if(l.begin(),l.end(),[](const jobs::Objective& o){return o.kind==jobs::ObjectiveKind::Outlast;}),l.end());
        if(*num){jobs::Objective o;o.kind=jobs::ObjectiveKind::Outlast;l.push_back(o);if(j.modes.front()==M::Coop)j.modes={M::Race,M::Coop};}
        line=*num?"the last one standing wins":"no last one standing";}
    else if(k=="minutes"){if(!whole(0,720))return refuse("minutes: 0 for no end, to 720");
        if(points)points->seconds=unsigned(*num)*60;else rule(jobs::Rule::TimeLimit,*num>0,unsigned(*num)*60);
        line=*num?value+(*num==1?" minute":" minutes"):"no time limit";}
    else if(k=="teams"){if(!points)return refuse("teams play for points: set the points first");
        const bool own=value=="server";if(!own&&(!whole(0,jobs::SidesMax)||*num==1))return refuse("teams: 0 for none, 2 to 4, or server for its sides");
        const unsigned many=own?unsigned(factions::Count):unsigned(*num);
        points->factions=own;points->sides=many;if(!many)points->crate=0;else{points->chase.clear();points->hide=false;points->lead=0;}if(many&&j.modes.front()==M::Coop)j.modes={M::Race,M::Coop};line=own?std::string("the sides of the server against each other"):many?value+" teams":"everyone for himself";}
    else if(k=="back"){if(!points)return refuse("the quick return is for a points match: set the points first");
        if(!whole(0,jobs::BackMax))return refuse("back: 0 for the game's own way, to 60 seconds");points->back=unsigned(*num);line=*num?"knocked out: back after "+value+" s":"knocked out: the game's own way back";}
    else if(k=="crate"){if(!points)return refuse("crates to steal are for a points match: set the points first");
        if(!whole(0,raid::PointsMost))return refuse("crate: 0 for none, or 10 to 500 points");points->crate=unsigned(*num?std::max<int64_t>(*num,raid::PointsLeast):0);if(*num&&!points->sides){points->sides=2;if(j.modes.front()==M::Coop)j.modes={M::Race,M::Coop};}
        line=*num?"a crate brought home is worth "+std::to_string(points->crate)+" points":"no crates to steal";}
    else if(k=="catch"){   // they catch each other: a race for the most seconds in which one is free
        const auto* way=chase::find(value);if(!way&&value!="off")return refuse("catch: off, tag or spread");if(!managed_)return refuse("this job has its own stages");
        auto& l=j.stages[0].objectives;if(!points&&way){jobs::Objective o;o.kind=jobs::ObjectiveKind::Points;o.cases=jobs::PointsLimit;o.seconds=300;l={o};points=&l[0];}
        if(way){if(points->chase.empty()){points->cases=jobs::PointsLimit;points->lead=chase::LeadDefault;}points->chase=value;points->sides=points->crate=0;points->factions=false;points->seconds=std::max(points->seconds,300u);j.modes.erase(std::remove(j.modes.begin(),j.modes.end(),M::Coop),j.modes.end());if(j.modes.empty())j.modes={M::Race};line=std::string("they catch each other: ")+way->title;}
        else{scenejob::noChase(j);points=nullptr;}
        if(!way)line="nobody catches the others";}
    else if(k=="hide"){if(!points||points->chase.empty())return refuse("hide goes with catching each other");if(!whole(0,1))return refuse("hide: 0 or 1");
        points->hide=*num!=0;if(points->lead==(points->hide?chase::LeadDefault:chase::HideDefault))points->lead=points->hide?chase::HideDefault:chase::LeadDefault;line=points->hide?"hide and seek: nobody sees where the others are":"everybody sees the others";}
    else if(k=="lead"){if(!points||points->chase.empty())return refuse("a head start goes with catching each other");if(!whole(0,chase::LeadMax))return refuse("lead: 0 to 120 seconds");points->lead=unsigned(*num);line="a head start of "+value+" s";}
    else if(k=="leap"){if(!whole(0,forcekinds::LeapMax)||(*num&&*num<int64_t(forcekinds::LeapMin)))return refuse("leap: 0 for none, or 10 to 1000 m");j.powers.leap=unsigned(*num);if(!*num)j.powers.again=0;line=*num?"leaps of "+value+" m":"no leaps";}
    else if(k=="again"){if(!whole(0,forcekinds::AgainMax))return refuse("again: 0 to 5");if(!j.powers.leap)return refuse("again: set the leaps first");j.powers.again=unsigned(*num);line=*num?value+(*num==1?" more leap in the air":" more leaps in the air"):"no leaps in the air";}
    else if(k=="body"){if(!whole(int64_t(forcekinds::SizeMin),int64_t(forcekinds::SizeMax)))return refuse("body: 25 to 600 percent of a porter");j.powers.size=unsigned(*num);line=*num==100?"everyone is their own size":"everyone is "+value+" percent of their size";}
    else if(k=="giant"){if(!whole(0,int64_t(forcekinds::GiantMax))||(*num&&*num<int64_t(forcekinds::GiantMin)))return refuse("giant: 0 for nobody, or 150 to 800 percent of a porter");j.powers.giant=unsigned(*num);line=*num?"whoever starts it is a giant":"nobody is a giant";}
    else if(k=="strand"){if(!whole(0,forcekinds::StrandMax)||(*num&&*num<int64_t(forcekinds::StrandMin)))return refuse("strand: 0 for none, or 20 to 300 m");j.powers.strand=unsigned(*num);line=*num?"a strand that reaches "+value+" m":"no strand";}
    else if(k=="pain"){if(!whole(0,forcekinds::PainMax)||(*num&&*num<int64_t(forcekinds::PainMin)))return refuse("pain: 0 for none, or 10 to 100 percent");j.powers.pain=unsigned(*num);line=*num?"when one is hurt, the others lose "+value+" percent of that":"everyone only feels their own pain";}
    else if(k=="tied"){if(!whole(0,forcekinds::TiedMax)||(*num&&*num<int64_t(forcekinds::TiedMin)))return refuse("tied: 0 for no rope, or 5 to 60 m");j.powers.tied=unsigned(*num);line=*num?"everyone is on one rope, "+value+" m from one to the next":"no rope between them";}
    else if(k=="shove"){if(!whole(0,forcekinds::ShoveMax)||(*num&&*num<int64_t(forcekinds::ShoveMin)))return refuse("shove: 0 for nobody, or 3 to 100 m");j.powers.shove=unsigned(*num);line=*num?"everyone can shove the others "+value+" m":"nobody shoves";}
    else if(k=="glide"){if(!whole(0,1))return refuse("glide: 0 or 1");j.powers.glide=*num!=0;line=*num?"everyone can glide":"nobody glides";}
    else if(k=="players"){if(!whole(1,jobs::TeamMax))return refuse("players: 1 to 32");j.teamMax=unsigned(*num);j.teamMin=std::min(j.teamMin,j.teamMax);line="up to "+value+(*num==1?" player":" players");}
    // What everybody begins with: more of it is more of the first kind, less of it takes the last away.
    // How unharmed a crate has to be to count.
    else if(k=="care"){if(!whole(0,100))return refuse("care: 0 for crates in any condition, or up to 100 percent");
        bool any=false;for(auto& s:j.stages)for(auto& o:s.objectives)if(o.kind==jobs::ObjectiveKind::Deliver){o.care=unsigned(*num);any=true;}
        if(!any)return refuse("there is nothing to deliver yet: cargo and a delivery point first");
        line=*num?"a crate counts only with "+value+" percent of it unharmed":"crates count in any condition";}
    else if(k=="give"){auto& l=j.start.give;unsigned all=jobs::givenOf(j);if(!whole(0,int64_t(std::max(unsigned(jobs::GiveEach),all))))return refuse("give: 0 for nothing, to 20 crates");
        const unsigned want=unsigned(*num);if(l.empty()&&want)l.push_back(jobs::Give{cargokinds::Kinds[0].name,0});
        if(want>all)l.front().count+=want-all;
        for(;all>want;--all)if(!--l.back().count)l.pop_back();
        line=want?"everyone begins with "+value+(want==1?" crate":" crates"):"nobody begins with cargo";}
    else if(k=="giveof"){const auto* kind=cargokinds::find(value);if(!kind||kind->own())return refuse("giveof: a kind of crate");
        if(j.start.give.empty())return refuse("give: first say how many crates");
        j.start.give={jobs::Give{value,std::min(jobs::givenOf(j),unsigned(jobs::GiveEach))}};line="everyone begins with: "+std::string(kind->title);}
    else if(k=="vehicles"||k=="deaths"||k=="travel"){if(!whole(0,1))return refuse(k+": 0 or 1");
        rule(k=="vehicles"?jobs::Rule::NoVehicles:k=="deaths"?jobs::Rule::NoDeath:jobs::Rule::NoFastTravel,*num==0);
        line=k=="vehicles"?(*num?"vehicles allowed":"on foot only"):k=="deaths"?(*num?"dying does not end it":"dying ends it"):(*num?"fast travel allowed":"no fast travel");}
    // Of what is chosen, or with nothing chosen of the job's start.
    else if(k=="song"){if(!whole(0,int64_t(jobs::SongMax)))return refuse("set song NUMBER, 0 none");
        bool any=false;if(keep.empty())any=scenejob::setSong(j,"",unsigned(*num));else for(auto& id:keep)any|=scenejob::setSong(j,heeded(id),unsigned(*num));
        if(!any)return refuse("a song begins at an area, a checkpoint or the start of the job");
        line=*num?"a song begins here":"no song";}
    else if(k=="light"){const bool none=value=="none";if(!none&&value!=jobs::LightOwn&&!lightkinds::find(value))return refuse("set light NAME, own for the game's own, none");
        // From the chosen area or checkpoint on; with none of these chosen, from the start. There the game's own light is none.
        bool here=false;for(auto& id:keep)here|=scenejob::setLight(j,heeded(id),none?"":value);
        if(!here&&!scenejob::setLight(j,"",none||value==jobs::LightOwn?"":value))return refuse("at most 500 things happen in a job");
        const auto* l=lightkinds::find(value);line=l?std::string(here?"From here on: ":"From the start: ")+l->title:here&&!none?"From here on the light is the game's own":"The light is the game's own";}
    else if(k=="sendsback"){if(!whole(0,1))return refuse("set sendsback 0 or 1");bool any=false;for(auto& id:keep)any|=scenejob::setBack(j,id,*num!=0);
        if(!any)return refuse("choose an area first");
        line=*num?"whoever gets in here is back at the last checkpoint":"it sends nobody back";}
    else if(k=="lightover"){if(!whole(0,int64_t(jobs::LightOverMax)))return refuse("set lightover SECONDS, 0 to 120");   // how long the change there takes
        bool any=false;for(auto& given:keep.empty()?std::vector<std::string>{""}:keep){const auto id=given.empty()?given:heeded(given);const auto l=scenejob::lightAt(j,id);any|=!l.empty()&&scenejob::setLight(j,id,l,unsigned(*num));}
        if(!any)return refuse("no light changes here");
        line="the light changes within "+value+" s";}
    // ---- Of what is chosen ----
    else{
        if(keep.empty())return refuse("choose something first");
        scene::Scene s;s.load(scenejob::objects(j));s.select(std::vector<std::string>(keep));bool any=false;std::string why;using K=scene::Kind;
        if(k=="pick"){if(value!="0"&&value!="1")return refuse("set pick 0 or 1");
            jobs::Job j=draft_;if(!scenejob::pick(j,selected_,value=="1"))return refuse(value=="1"?"choose two to eight groups of enemies first":"they come each by itself already");
            remember();draft_=j;const auto held=selected_;changed();selected_=held;return done(value=="1"?"only one of them comes, another each time":"each of them comes");}
        if(k=="goal"){if(value!="0"&&value!="1")return refuse("set goal 0 or 1");
            if(!managed_||jobs::pointsOf(draft_))return refuse("a match for points ends with the points");
            jobs::Job j=draft_;bool any=false,folk=false;for(auto& id:selected_){const bool one=scenejob::setMustTalk(j,id,value=="1");folk|=one;any|=one||scenejob::goal(j,id,value=="1");}
            if(!any)return refuse(person()?"give them something to say first":"choose enemies; a job has room for eight goals");
            if(folk){remember();draft_=j;const auto held=selected_;changed();selected_=held;return done(value=="1"?"the job is done only once they were heard out":"nobody has to talk to them");}
            remember();draft_=j;const auto held=selected_;changed();selected_=held;return done(value=="1"?"the job is done only once they are beaten":"they need not be beaten");}
        if(k=="enough"&&s.find(keep.front())&&s.find(keep.front())->kind!=K::Pick){if(!num||*num<0)return refuse("set enough N, 0 all of them");
            jobs::Job j=draft_;bool any=false;for(auto& id:selected_)any|=scenejob::enough(j,id,unsigned(*num));
            if(!any)return refuse("it does not come after others");
            remember();draft_=j;const auto held=selected_;changed();selected_=held;return done(*num?"it comes once "+value+" of them are beaten":"it comes once all of them are beaten");}
        if(k=="comes"||k=="after"){   // what brings enemies nothing is linked with
            using C=scenejob::Comes;static const std::pair<const char*,C> names[]={{"near",C::Near},{"after",C::After},{"caught",C::Caught},{"down",C::Down}};
            scenejob::Coming c;c.seconds=scenejob::AfterDefault;bool ok=false;
            if(k=="after"){if(!num||*num<1||*num>int64_t(jobs::SecondsMax))return refuse("set after SECONDS, 1 to "+std::to_string(jobs::SecondsMax));c={C::After,unsigned(*num)};ok=true;}
            else for(auto& n:names)if(value==n.first){c.how=n.second;ok=true;}
            if(!ok)return refuse("set comes near, after, caught or down");
            jobs::Job j=draft_;bool any=false;for(auto& id:selected_)any|=scenejob::setComing(j,id,c);
            if(!any)return refuse("only enemies come");
            const std::string mark="after "+selected_.front();if(!(k=="after"&&mark==setKey_&&now&&now<setAt_+1500&&!undo_.empty()))remember();setKey_=k=="after"?mark:"";setAt_=now;
            draft_=j;const auto held=selected_;changed();selected_=held;
            return done(c.how==C::After?"they come "+std::to_string(c.seconds)+" s after the start":c.how==C::Caught?"they come when BTs catch someone":c.how==C::Down?"they come when someone goes down":"they come when someone is near");}
        if(k=="together"){if(value!="0"&&value!="1")return refuse("set together 0 or 1");
            jobs::Job j=draft_;bool any=false;for(auto& id:selected_)any|=scenejob::together(j,id,value=="1");
            if(!any)return refuse("it does not wait for two things");
            remember();draft_=j;const auto held=selected_;changed();selected_=held;return done(value=="1"?"it comes once all of them have happened":"it comes with each of them");}
        if(k=="row"){   // copies of a piece of scenery end to end beside it, to its right: a fence, a wall, a trench
            if(!num||*num<1||*num>int64_t(RowMax))return refuse("set row 1 to "+std::to_string(RowMax));
            if(!inRow())return refuse("choose one piece of scenery first");
            {const auto* o=s.find(keep.front());if(o&&!scenerykinds::is(o->asset)){if(*num<2)return refuse("a row has two or more");
                auto edge=[](double d){char b[32];std::snprintf(b,sizeof b,"%.2f",d);return std::string(b);};return *sceneEdit({"row",edge(fenceTo_.x),edge(fenceTo_.y),edge(fenceTo_.z),value},now);}}
            const std::string first=keep.front();std::vector<std::string> others(keep.begin()+1,keep.end()),ids{first};
            if(draft_.objects.size()-others.size()+size_t(*num)-1>jobs::ObjectsMax)return refuse("at most 1000 things");
            if(!others.empty())s.remove(others);
            s.change({first},"",[](scene::Object& o){o.group.clear();});const scene::Object one=*s.find(first);const auto* kind=scenerykinds::find(one.asset);if(!kind)return refuse("this build has no such piece of scenery");const auto piece=scenerykinds::grown(*kind,scene::sizeOf(one));
            const bool sits=sunk_.count(first)&&sunk_[first]==one.lift;const double a=one.yaw*3.14159265358979/180,wide=piece.w*.099;
            for(int64_t i=1;i<*num;++i){auto o=one;o.at.x+=double(i)*wide*std::cos(a);o.at.z-=double(i)*wide*std::sin(a);if(ground_)if(const auto y=ground_(o.at.x,o.at.z,o.at.y))o.at.y=*y;
                if(sits)o.lift=sunk(o.asset,o.at,o.yaw,scene::sizeOf(o));
                const auto id=s.place(o);if(sits)sunk_[id]=o.lift;ids.push_back(id);}
            if(ids.size()>1)s.group(ids);
            const std::string mark="row "+first;if(!(mark==setKey_&&now&&now<setAt_+1500&&!undo_.empty()))remember();setKey_=mark;setAt_=now;
            draft_=scenejob::compose(draft_,s.objects());changed();selected_=ids;fence_=ids;return done(*num>1?value+" in a row":"one alone");}
        // A person: who it is, how they stand, whether they turn to whoever comes; what follows when they were heard out, or with one answer (heed).
        if(k=="heed"){if(!person()||!whole(0,int64_t(scenejob::There)))return refuse("set heed 0 to 4");const bool there=*num==int64_t(scenejob::There);if(there?!person()->walks.any():uint64_t(*num)>person()->talk.answers.size())return refuse(there?"they stay where they are":"they have no such answer");heed_=unsigned(*num);heedOf_=person()->id;return done(there?std::string("once they are there"):heed_?"with answer "+value:std::string("when they were heard out"));}
        // Whether and how somebody walks; when they set out; where the job wants them to get.
        if(k=="walks"||k=="pace"||k=="within"||k=="rest"||k=="setsout"||k=="guides"||k=="bring"){
            if(!person())return refuse("choose somebody first");
            const std::string id=person()->id;jobs::Job j=draft_;jobs::Object* o=nullptr;for(auto& x:j.objects)if(x.id==id)o=&x;auto& g=o->walks;const bool speaks=o->talk.any();std::string said;
            if(k=="walks"){
                if(value!="no"&&walkkinds::kind(value)<0)return refuse("set walks no, about, route or along");
                if(value=="along"&&!speaks)return refuse("give them something to say first");
                if(value==(g.any()?g.as:"no"))return done("nothing to change");
                const bool was=g.told||g.as=="along";const auto answer=g.answer;const auto pace=g.pace,path=g.path;
                if(value=="route"){   // the first point of it a few steps ahead of them: to be moved, and more of them placed
                    const double a=o->yaw*3.14159265358979/180;jobs::Point to{o->spawn.at.x+8*std::sin(a),o->spawn.at.y,o->spawn.at.z+8*std::cos(a)};if(ground_)if(const auto y=ground_(to.x,to.z,to.y))to.y=*y;
                    std::string why;o->walks={};if(scenejob::patrol(j,id,to,&why).empty())return refuse(why);for(auto& x:j.objects)if(x.id==id)o=&x;}
                else{o->walks={};if(value!="no")o->walks.as=value;if(!path.empty())scenejob::dropRoute(j,path);}
                auto& now=o->walks;if(now.any()){o->lift=0;if(now.as!="along")now.pace=pace;if(was&&speaks){now.told=now.as!="along";now.answer=answer;now.guides=now.told&&now.as=="route";}}
                if(now.as=="along"&&managed_&&!jobs::pointsOf(j)&&j.finish&&scenejob::mustGet(j,id).empty())scenejob::setMustGet(j,id,"finish");
                const auto as=now.as;scenejob::prune(j,nullptr);scenejob::comeBack(j,draft_);if(j.triggers.size()>jobs::TriggersMax)return refuse("this job is full");
                said=as.empty()?"they stay here":as=="about"?"they walk about":as=="route"?"they walk to that point and back: move it, or place more":"they come along with whoever talked to them";}
            else if(!g.any())return refuse("they stay where they are");
            else if(k=="pace"){if(walkkinds::pace(value)<0||g.as=="along")return refuse(g.as=="along"?"they are as quick as you":"set pace walk, hurry or run");g.pace=value;said=walkkinds::Paces[walkkinds::pace(value)].title;}
            else if(k=="within"){if(g.as!="about"||!whole(int64_t(walkkinds::WithinMin),int64_t(walkkinds::WithinMax)))return refuse("set within 2 to 60, for whoever walks about");g.within=unsigned(*num);said="no further than "+value+" m";}
            else if(k=="rest"){if(g.as!="route"||!whole(0,int64_t(walkkinds::WaitMax)))return refuse("set rest 0 to 600, for whoever walks a route");g.wait=unsigned(*num);said=*num?"they rest there for "+value+" s":"they do not rest";}
            else if(k=="setsout"){if(!whole(-1,int64_t(personkinds::AnswersMax))||(*num>=0&&!speaks)||*num>int64_t(o->talk.answers.size())||(*num<0&&g.as=="along"))return refuse(speaks?"they have no such answer":"give them something to say first");
                const bool was=g.told;g.told=*num>=0&&g.as!="along";g.guides=g.told&&g.as=="route"&&(g.guides||!was);   // whoever is sent off leads the way, unless he says otherwise
                g.answer=*num>0?unsigned(*num):0;said=*num<0?"they are on the way from the start":*num?"they set out with answer "+value:"they set out once they were heard out";}
            else if(k=="guides"){if(!whole(0,1)||g.as!="route"||!g.told)return refuse("only whoever is told to walk a route waits for you");g.guides=*num>0;said=g.guides?"they wait for whoever sent them":"they go on, whoever falls behind";}
            else{if(!managed_||jobs::pointsOf(draft_))return refuse("a match for points ends with the points");if(!scenejob::setMustGet(j,id,value=="none"?std::string():value))return refuse("there is no such place in the job, or it has eight goals");said=value=="none"?"they need not get anywhere":"the job is done only once they are there";}
            const std::string mark=k+" "+id;if(!(mark==setKey_&&now&&now<setAt_+1500&&!undo_.empty()))remember();
            setKey_=mark;setAt_=now;draft_=j;const auto held=selected_;changed();selected_=held;return done(said);}
        if(k=="ending"){const auto* one=s.find(keep.front());const bool lies=one&&one->kind==K::Pick;if((!person()&&!lies)||!whole(-1,1))return refuse("set ending -1, 0 or 1");jobs::Job j=draft_;if(!scenejob::setEnding(j,lies?one->id:heeded(person()->id),int(*num)))return refuse(lies||person()->talk.any()?"at most 500 things happen in a job":"give them something to say first");
            remember();draft_=j;const auto held=selected_;changed();selected_=held;return done(*num>0?"the job is done with that":*num<0?"the job is lost with that":"the job goes on");}
        if(k=="field"){const auto* one=s.find(keep.front());const bool cam=one&&(((one->kind==K::Camera||one->kind==K::Sign)&&value=="words")||(one->kind==K::Pick&&value=="then"));if(!person()&&!cam)return refuse("choose somebody first");
            if(!cam){const auto numbered=[&](const char* of,size_t most){const std::string p=of;return value.size()==p.size()+1&&value.rfind(p,0)==0&&value.back()>='1'&&size_t(value.back()-'0')<=most;};if(value!="call"&&value!="then"&&!numbered("say",personkinds::LinesMax)&&!numbered("answer",personkinds::AnswersMax))return refuse("set field say1, answer1, call or then");}
            field_=value;fieldOf_=cam?one->id:person()->id;return done("write it");}
        if(k=="opens"){   // the list that opens once they were heard out
            if(value!="none"&&personkinds::shelf(value)<0)return refuse("there is no such list");
            if(!s.change(keep,"",[&](scene::Object& o){if(o.kind!=K::Person)return;if(value=="none")o.options.erase(k);else o.options[k]=value;}))return done("nothing to change");
            remember();draft_=scenejob::compose(draft_,s.objects());const auto held=selected_;changed();selected_=held;return done(value=="none"?std::string("no list"):std::string("opens the list: ")+personkinds::Shelves[personkinds::shelf(value)].title);}
        if(k=="pose"||k=="looks"||(k=="look"&&personkinds::is(value))){
            if(k=="pose"?personkinds::pose(value)<0:k=="look"?!jobs::characterKnown(value):!whole(0,1))return refuse(k=="pose"?"there is no such pose":k=="look"?"this build has nobody called "+value:"set looks 0 or 1");
            if(!s.change(keep,"",[&](scene::Object& o){if(o.kind!=K::Person)return;if(k=="look")o.asset=value;else if(k=="pose"){if(personkinds::pose(value))o.options[k]=value;else o.options.erase(k);}else if(*num)o.options.erase(k);else o.options[k]="0";}))return done("nothing to change");
            std::string mark=k;for(auto& id:keep)mark+=" "+id;if(!(mark==setKey_&&now&&now<setAt_+1500&&!undo_.empty()))remember();setKey_=mark;setAt_=now;
            draft_=scenejob::compose(draft_,s.objects());const auto held=selected_;changed();selected_=held;return done(k=="look"?"another one":k=="pose"?std::string("pose: ")+personkinds::Poses[personkinds::pose(value)].title:*num?"they turn to whoever comes near":"they look straight ahead");}
        if(k=="seconds"||k=="glides"||k=="lens"||(k=="tilt"&&s.find(keep.front())&&s.find(keep.front())->kind==K::Camera)){   // a camera: how long, how it moves, its lens, how far up it looks
            if(k=="glides"?shotkinds::move(value)<0:k=="lens"?shotkinds::lens(value)<0:k=="seconds"?!whole(int64_t(shotkinds::SecondsMin),int64_t(shotkinds::SecondsMax)):!whole(-shotkinds::TiltMax,shotkinds::TiltMax))return refuse(k=="seconds"?"2 to 20 seconds":k=="tilt"?"-89 to 89 degrees":"a camera has no such "+std::string(k=="lens"?"lens":"way to move"));
            if(!s.change(keep,"",[&](scene::Object& o){if(o.kind!=K::Camera)return;if(k=="tilt")o.tilt=int(*num);else o.options[k]=value;}))return done("nothing to change");
            std::string mark=k;for(auto& id:keep)mark+=" "+id;if(!(mark==setKey_&&now&&now<setAt_+1500&&!undo_.empty()))remember();setKey_=mark;setAt_=now;
            draft_=scenejob::compose(draft_,s.objects());const auto held=selected_;changed();selected_=held;return done(k=="glides"?std::string("it goes: ")+shotkinds::Moves[shotkinds::move(value)].title:k=="lens"?std::string("lens: ")+shotkinds::Lenses[shotkinds::lens(value)].title:k=="seconds"?value+" s":"looks "+value+"\xc2\xb0 up");}
        // Something to pick up: which one, how high it floats, when it is there again, what a crystal is worth and its colour; how many of that colour are enough for what follows.
        if(const auto* one=s.find(keep.front());one&&one->kind==K::Pick&&(k=="look"||k=="lift"||k=="returns"||k=="worth"||k=="tint"||k=="first"||k=="enough")){
            const auto* kind=k=="look"?pickkinds::find(value):nullptr;
            if(k=="look"?!kind:k=="tint"?pickkinds::tint(value)<0:k=="lift"?!whole(0,pickkinds::LiftMax):k=="returns"?!whole(0,int64_t(pickkinds::BackMax)):k=="worth"?!whole(int64_t(pickkinds::WorthMin),int64_t(pickkinds::WorthMax)):k=="first"?!whole(0,1):!whole(0,int64_t(pickkinds::Most)))
                return refuse(k=="look"?"there is nothing like that to pick up":k=="tint"?"there is no such colour":k=="lift"?"0 to 200 m":k=="returns"?"0 for never, to 600 seconds":k=="worth"?"1 to 100 points":k=="first"?"set first 0 or 1":"set enough N, 0 all of them");
            if(k=="enough"){const auto* is=pickkinds::find(one->asset);if(!is||is->id!=pickkinds::Id::Crystal)return refuse("only crystals are collected");const auto i=one->options.find("tint");scenejob::setEnoughOf(j,i==one->options.end()?std::string(pickkinds::Tints[0].id):i->second,unsigned(*num));scenejob::prune(j);if(!same)remember();setKey_=mark;setAt_=now;draft_=j;changed();selected_=keep;return done(*num?value+" of them are enough":"all of them");}
            if(!s.change(keep,"",[&](scene::Object& o){if(o.kind!=K::Pick)return;const auto* is=pickkinds::find(o.asset);const bool crystal=is&&is->id==pickkinds::Id::Crystal;
                if(k=="look"){if(o.asset==value)return;o.asset=value;const auto keepTint=o.options.count("tint")?o.options["tint"]:std::string();o.options.clear();if(kind->id==pickkinds::Id::Crystal&&!keepTint.empty())o.options["tint"]=keepTint;}
                else if(k=="lift")o.lift=int(*num);
                else if(k=="returns"){const unsigned v=*num?unsigned(std::max<int64_t>(*num,pickkinds::BackMin)):0;if(is&&v==is->back)o.options.erase(k);else o.options[k]=std::to_string(v);}
                else if(k=="worth"){if(!crystal)return;if(*num==int64_t(pickkinds::WorthDefault))o.options.erase(k);else o.options[k]=value;}
                else if(k=="tint"){if(!crystal)return;if(value==pickkinds::Tints[0].id)o.options.erase(k);else o.options[k]=value;}
                else if(k=="first"){if(crystal)return;if(*num)o.options[k]="1";else o.options.erase(k);}}))return done("nothing to change");
            if(!same)remember();
            setKey_=mark;setAt_=now;draft_=scenejob::compose(draft_,s.objects());changed();selected_=keep;
            return done(k=="look"?std::string(kind->title):k=="tint"?std::string(pickkinds::Tints[pickkinds::tint(value)].title):k=="lift"?"raised by "+metres(int(*num)):k=="returns"?*num?"there again after "+value+" s":std::string("there once"):k=="worth"?value+" points":*num?"for whoever is first":"each their own in a race");}
        // A sign: how it looks, its colour, how large its letters are, how high it hangs, whether it stands as it was placed or turns to whoever reads it.
        if(const auto* one=s.find(keep.front());one&&one->kind==K::Sign&&(k=="look"||k=="lift"||k=="tint"||k=="letters"||k=="stands")){
            if(k=="look"?signkinds::look(value)<0:k=="tint"?signkinds::tint(value)<0:k=="lift"?!whole(0,signkinds::LiftMax):k=="letters"?!whole(int64_t(signkinds::SizeMin),int64_t(signkinds::SizeMax)):!whole(0,1))
                return refuse(k=="look"?"a sign has no such look":k=="tint"?"there is no such colour":k=="lift"?"0 to 200 m":k=="letters"?"1 to 100 dm":"set stands 0 or 1");
            if(!s.change(keep,"",[&](scene::Object& o){if(o.kind!=K::Sign)return;if(k=="lift"){o.lift=int(*num);return;}
                if(k=="look"&&(value=="arrow")!=(scenejob::signOf(o).look==signkinds::Look::Arrow))o.yaw=std::fmod(o.yaw+180,360.f);   // its front was towards whoever placed it: an arrow points away from there
                if(k=="look"?!signkinds::look(value):k=="tint"?!signkinds::tint(value):k=="letters"?*num==int64_t(signkinds::SizeDefault):!*num)o.options.erase(k);else o.options[k]=value;}))return done("nothing to change");
            if(!same)remember();
            setKey_=mark;setAt_=now;draft_=scenejob::compose(draft_,s.objects());changed();selected_=keep;
            return done(k=="look"?std::string(signkinds::Looks[signkinds::look(value)].title):k=="tint"?std::string(signkinds::Tints[signkinds::tint(value)].title):k=="lift"?"raised by "+metres(int(*num)):k=="letters"?"letters of "+metres(int(*num)):*num?"it stands as you placed it":"it turns to whoever reads it");}
        if(k=="look"||k=="lift"||k=="tilt"){   // scenery: another piece in its place, higher or lower, tilted
            if(k=="look"?!scenerykinds::find(value):!num)return refuse(k=="look"?"this build has no such piece of scenery":k+" is a number");
            if(!s.change(keep,"",[&](scene::Object& o){if(o.kind==K::Force){const auto* f=forcekinds::find(o.asset);if(!f||k=="look")return;if(f->id==forcekinds::Id::Portal){if(k=="lift")o.lift=int(std::clamp<int64_t>(*num,0,forcekinds::PortalHigh));else o.tilt=int(std::clamp<int64_t>(*num,-forcekinds::PortalTilt,forcekinds::PortalTilt));}else if(k=="tilt"&&forcekinds::steep(f->id))o.tilt=int(std::clamp<int64_t>(*num,0,forcekinds::TiltMax));return;}
                if(o.asset==scene::Gate){if(k=="lift")o.lift=int(std::clamp<int64_t>(*num,0,int64_t(gate::UpMax)*10));else if(k=="tilt")o.tilt=int(std::clamp<int64_t>(*num,0,gate::TiltMax));return;}
                if(o.kind==K::Person&&k=="lift"){o.lift=int(std::clamp<int64_t>(*num,scenerykinds::LiftMin,scenerykinds::LiftMax));return;}
                if(o.kind!=K::Structure||!scenerykinds::is(o.asset))return;
                if(k=="look"){o.asset=value;const auto* piece=scenerykinds::find(value);if(piece->solid()||scene::sizeOf(o)>scenerykinds::sizeMost(*piece))o.options.erase("scale");o.radius=scenerykinds::grown(*piece,scene::sizeOf(o)).radius();}else if(k=="lift")o.lift=int(std::clamp<int64_t>(*num,scenerykinds::LiftMin,scenerykinds::LiftMax));else o.tilt=int(std::clamp<int64_t>(*num,-scenerykinds::TiltMax,scenerykinds::TiltMax));}))return done("nothing to change");
            if(k=="look")for(auto& id:keep)if(const auto* o=s.find(id);o&&scenerykinds::is(o->asset)&&sunk_.count(id)&&sunk_[id]==o->lift){const int to=sunk(o->asset,o->at,o->yaw,scene::sizeOf(*o));s.change({id},"",[&](scene::Object& x){x.lift=to;});sunk_[id]=to;}
            // Stepped through quickly it is one step of undo.
            std::string mark=k;for(auto& id:keep)mark+=" "+id;if(!(mark==setKey_&&now&&now<setAt_+1500&&!undo_.empty()))remember();setKey_=mark;setAt_=now;
            draft_=scenejob::compose(draft_,s.objects());const auto held=selected_;changed();selected_=held;return done(k=="look"?"another one":k=="lift"?"raised by "+metres(int(*num)):"tilted by "+value);}
        if(k=="scale"){   // a piece that nothing touches: percent of its own size
            if(!num||*num<int64_t(scenerykinds::SizeMin)||*num>int64_t(scenerykinds::SizeMax))return refuse("set scale PERCENT, 5 to 3000");
            if(!s.change(keep,"",[&](scene::Object& o){const auto* piece=o.kind==K::Structure?scenerykinds::find(o.asset):nullptr;if(!piece||piece->solid())return;
                const unsigned to=std::min(unsigned(*num),scenerykinds::sizeMost(*piece));if(to==scenerykinds::SizeOwn)o.options.erase(k);else o.options[k]=std::to_string(to);o.radius=scenerykinds::grown(*piece,to).radius();}))return done("nothing to change");
            for(auto& id:keep)if(const auto* o=s.find(id);o&&scenerykinds::is(o->asset)&&sunk_.count(id)&&sunk_[id]==o->lift){const int to=sunk(o->asset,o->at,o->yaw,scene::sizeOf(*o));if(to!=o->lift)s.change({id},"",[&](scene::Object& x){x.lift=to;});sunk_[id]=to;}
            std::string mark=k;for(auto& id:keep)mark+=" "+id;if(!(mark==setKey_&&now&&now<setAt_+1500&&!undo_.empty()))remember();setKey_=mark;setAt_=now;
            draft_=scenejob::compose(draft_,s.objects());const auto held=selected_;changed();selected_=held;return done(*num==int64_t(scenerykinds::SizeOwn)?"as large as it is by itself":value+"% of its size");}
        if(k=="shine"){   // a piece of scenery: the light it gives, "own" for what it does by itself
            if(value!="own"&&value!=lampkinds::Off&&!lampkinds::colour(value))return refuse("set shine COLOUR, off or own");
            if(!s.change(keep,"",[&](scene::Object& o){if(o.kind==K::Person?value==lampkinds::Off:o.kind!=K::Structure||!scenerykinds::is(o.asset))return;if(value=="own")o.options.erase(k);else o.options[k]=value;}))return done("nothing to change");
            remember();draft_=scenejob::compose(draft_,s.objects());const auto held=selected_;changed();selected_=held;return done(person()?value=="own"?"no light with them":"they carry a light":value=="own"?"as it is by itself":value==lampkinds::Off?"it does not shine":"it shines "+value);}
        if(k=="moves"&&value=="route"){   // along a route: its first point lies ahead of the piece, to be moved, and more of them placed. What else is chosen goes along with it
            jobs::Job j=draft_;const auto piece=[&](const std::string& id)->const jobs::Object*{for(auto& o:j.objects)if(o.id==id&&scenerykinds::is(o.structure))return &o;return nullptr;};
            std::string lead;bool some=false;for(auto& id:keep)if(const auto* o=piece(id);o&&lead.empty()&&movekinds::routed(o->moves))lead=id;
            if(lead.empty()){for(auto& id:keep)if(lead.empty()&&piece(id))lead=id;
                if(lead.empty())return refuse("choose a piece of scenery first");
                const auto* o=piece(lead);const double far=std::clamp(scenerykinds::find(o->structure)->d*.15,12.,60.),a=o->yaw*3.14159265358979/180;
                jobs::Point to{o->spawn.at.x+far*std::sin(a),o->spawn.at.y,o->spawn.at.z+far*std::cos(a)};if(ground_)if(const auto y=ground_(to.x,to.z,to.y))to.y=*y;
                std::string why;if(scenejob::patrol(j,lead,to,&why).empty())return refuse(why);some=true;}
            for(auto& id:keep)if(id!=lead&&piece(id)&&piece(id)->moves.path!=piece(lead)->moves.path){scenejob::along(j,id,lead);some=true;}
            if(!some)return done("nothing to change");
            remember();draft_=j;const auto held=selected_;changed();selected_=held;return done("it goes to that point and back: move it, or place more");}
        if(k.rfind("move",0)==0){   // a piece of scenery that moves (movekinds.h): how, how far, how long it takes
            namespace mk=movekinds;const auto* kind=mk::find(value);const bool first=k=="moves",none=first&&value=="no";if(first&&!kind&&!none)return refuse("set moves slide, door, bridge, round, mill, wheel, route or no");
            static const char* const Known[]={"moves","moveon","moveside","moveup","moveturn","movefar","movefor","moverest","moveafter","movepace","movelevel","movetrain","movewith"};if(std::find(std::begin(Known),std::end(Known),k)==std::end(Known)||(!first&&!num))return refuse(k+" N");
            auto those=keep;if(!first){std::set<std::string> ways;for(auto& o:draft_.objects)if(movekinds::routed(o.moves)&&std::find(keep.begin(),keep.end(),o.id)!=keep.end())ways.insert(o.moves.path);   // what goes along one route goes as one
                for(auto& o:draft_.objects)if(movekinds::routed(o.moves)&&ways.count(o.moves.path)&&std::find(keep.begin(),keep.end(),o.id)==keep.end())those.push_back(o.id);}
            const bool some=s.change(those,"",[&](scene::Object& o){const auto* piece=o.kind==K::Structure?scenerykinds::find(o.asset):nullptr;if(!piece)return;
                auto m=mk::read(o.options);if(first){mk::write(o.options,none?mk::Moves{}:mk::fresh(value,piece->d*.1));return;}
                const auto* as=mk::find(m.as);if(!as)return;const bool circle=as->how==motion::How::Round&&as->axis==motion::Axis::Up,route=as->how==motion::How::Route;
                const int n=int(std::clamp<int64_t>(*num,-100000,100000));const auto shift=std::clamp(n,circle?0:-mk::ShiftMax,mk::ShiftMax);
                if(k=="movepace"||k=="movelevel"||k=="movetrain"){if(!route)return;if(k=="movelevel")m.level=n!=0;else if(k=="movetrain")m.train=n!=0;else m.pace=unsigned(std::clamp(n,int(mk::PaceMin),int(mk::PaceMax)));mk::write(o.options,m);return;}
                if(k=="movewith"){if(!route)return;m.with=n<=0?0:unsigned(std::clamp(n,int(escort::NearMin),int(escort::NearMost)));if(m.with)m.wait=m.after=0;mk::write(o.options,m);return;}   // it goes when they do: no rest, no wait
                if(route&&(m.with||(k!="moverest"&&k!="moveafter")))return;
                if(k=="moveon"&&(as->shifts||circle))m.on=shift;else if(k=="moveside"&&as->shifts)m.side=shift;else if(k=="moveup"&&as->shifts)m.up=shift;
                else if(k=="moveturn"){if(n||as->shifts)m.turn=std::clamp(n,-mk::TurnMax,mk::TurnMax);}else if(k=="movefar"&&as->near!=as->far)m.far=n!=0;
                else if(k=="movefor")m.seconds=unsigned(std::clamp(n,int(mk::SecondsMin),int(mk::SecondsMost)));else if(k=="moverest")m.wait=unsigned(std::clamp(n,0,int(mk::SecondsMost)));else if(k=="moveafter")m.after=unsigned(std::clamp(n,0,int(mk::SecondsMost)));
                mk::write(o.options,m);});
            if(!some)return done("nothing to change");
            std::string mark=k;for(auto& id:keep)mark+=" "+id;if(!(!first&&mark==setKey_&&now&&now<setAt_+1500&&!undo_.empty()))remember();setKey_=mark;setAt_=now;
            bool byItself=true;for(auto& o:draft_.objects)byItself&=!(o.moves.with&&std::find(those.begin(),those.end(),o.id)!=those.end());
            draft_=scenejob::compose(draft_,s.objects());if(k=="movewith"&&*num>0&&byItself&&managed_&&!jobs::pointsOf(draft_))for(auto& id:keep)if(scenejob::setEscort(draft_,id,true))break;   // from then on that is what the job is about
            const auto held=selected_;changed();selected_=held;return done(none?"it stays where it is":first?std::string("it moves: ")+kind->title:k=="movewith"?*num>0?"it goes only while somebody is near it":"it goes by itself":"it moves that way");}
        if(k=="escort"){   // the job is done once it is at the end of its route
            if(value!="0"&&value!="1")return refuse("set escort 0 or 1");
            if(!managed_||jobs::pointsOf(draft_))return refuse("a match for points ends with the points");
            jobs::Job j=draft_;bool some=false;for(auto& id:keep)if(!some)some=scenejob::setEscort(j,id,value=="1");
            if(!some)return refuse("it goes by itself, or the job has eight goals");
            remember();draft_=j;const auto held=selected_;changed();selected_=held;return done(value=="1"?"the job is done only once it is there":"it need not get there");}
        if(k=="air"){   // a checkpoint becomes a gate over the same place, or comes down again
            if(value!="0"&&value!="1")return refuse("set air 0 or 1");
            if(!s.change(keep,"",[&](scene::Object& o){if(o.kind!=K::Checkpoint||(value=="1")==(o.asset==scene::Gate))return;
                o.asset=value=="1"?scene::Gate:"";o.lift=value=="1"?int(gate::UpDefault)*10:0;o.tilt=0;}))return done("nothing to change");
            remember();draft_=scenejob::compose(draft_,s.objects());const auto held=selected_;changed();selected_=held;return done(value=="1"?"it stands in the air":"it is on the ground");}
        if(k=="leads"){   // a portal: the one whoever goes in comes out of; "none": it is shut. The other one is asked for itself
            const std::string door=forcekinds::of(forcekinds::Id::Portal).name;const auto* to=value=="none"?nullptr:s.find(value);if(value!="none"&&(!to||to->asset!=door))return refuse("there is no portal called "+value);
            if(!s.change(keep,"",[&](scene::Object& o){if(o.asset!=door||o.id==value)return;if(!to)o.options.erase(k);else o.options[k]=value;}))return done("nothing to change");
            remember();draft_=scenejob::compose(draft_,s.objects());const auto held=selected_;changed();selected_=held;return done(to?"it leads to "+value:"it leads nowhere");}
        // Forces and machines: how strong it is, and what a vehicle has besides its engine.
        if(k=="strength"||k=="jets"||k=="wheels"||k=="wings"||k=="hover"||k=="train"||k=="changes"){
            if(!num)return refuse(k+" is a number");
            auto put=[&](scene::Object& o,int64_t v,int64_t none){if(v==none)o.options.erase(k);else o.options[k]=std::to_string(v);};
            if(!s.change(keep,"",[&](scene::Object& o){
                if(k=="strength"){if(const auto* f=o.kind==K::Force?forcekinds::find(o.asset):nullptr)o.options[k]=std::to_string(std::clamp<int64_t>(*num,f->low,f->high));return;}
                if(o.kind!=K::Vehicle)return;
                if(k=="jets")put(o,std::clamp<int64_t>(*num,0,forcekinds::JetsMax),0);else if(k=="wheels")put(o,std::clamp<int64_t>(*num,forcekinds::WheelsMin,forcekinds::WheelsMax),forcekinds::WheelsOwn);else if(k=="train")put(o,std::clamp<int64_t>(*num,0,forcekinds::TrainMost),0);else put(o,*num!=0,0);}))return done("nothing to change");
            std::string mark=k;for(auto& id:keep){mark+=" "+id;}
            if(!(mark==setKey_&&now&&now<setAt_+1500&&!undo_.empty())){remember();}
            setKey_=mark;setAt_=now;draft_=scenejob::compose(draft_,s.objects());const auto held=selected_;changed();selected_=held;return done(k+" "+value);}
        if(k=="refill"){if(!num||*num<0||*num>cargokinds::BackMax)return refuse("refill: 0 to 600 seconds, 0 for never");   // arms and gear: there again so long after somebody took one
            if(!s.change(keep,"",[&](scene::Object& o){if(o.kind!=K::Cargo||!cargokinds::own(o.asset))return;if(*num==0)o.options.erase(k);else o.options[k]=std::to_string(std::max<int64_t>(*num,cargokinds::BackMin));}))return done("nothing to change");
            std::string mark=k;for(auto& id:keep){mark+=" "+id;}
            if(!(mark==setKey_&&now&&now<setAt_+1500&&!undo_.empty())){remember();}
            setKey_=mark;setAt_=now;draft_=scenejob::compose(draft_,s.objects());const auto held=selected_;changed();selected_=held;return done(*num?"comes back after "+value+" s":std::string("does not come back"));}
        if(k=="size"||k=="count"||k=="yaw"){if(!num)return refuse(k+" is a number");auto edit=sceneEdit({k=="yaw"?"face":k,value},now);return edit;}
        if(k=="capture"){if(!whole(0,1))return refuse("capture: 0 or 1");any=s.change(keep,"",[&](scene::Object& o){if(o.kind==K::Area&&!scene::baseOf(o.asset))o.asset=*num?"capture":"";});line=*num?"whoever holds it alone scores":"no longer a capture zone";}
        else if(k=="side"){if(!whole(1,int(jobs::SidesMax)))return refuse("side: 1 to 4");any=s.change(keep,"",[&](scene::Object& o){if(scene::baseOf(o.asset))o.asset="base"+value;});line=std::string("the base of ")+jobs::SideNames[size_t(*num)-1];}
        else if(k=="behaviour"&&value=="follow"){   // who walks comes for him from wherever he is (move.mode follow) and fights on his own from FollowEngageM on. Not alerted: that only searches (live wu1)
            any=s.change(keep,"",[&](scene::Object& o){if(o.kind!=K::Enemy||!scenejob::follows(o.asset))return;
                o.behaviour="roam";o.options["move.mode"]="follow";o.options.erase("move.route");
                o.options.emplace("move.engage",std::to_string(scenejob::FollowEngageM));});line="comes for you";}
        else if(k=="behaviour"){any=s.change(keep,"",[&](scene::Object& o){
            if(const auto f=o.options.find("move.mode");o.kind==K::Enemy&&f!=o.options.end()&&f->second=="follow"){o.options.erase(f);const auto is=[&](const char* n,const std::string& v){const auto i=o.options.find(n);if(i!=o.options.end()&&i->second==v)o.options.erase(i);};is("move.engage",std::to_string(scenejob::FollowEngageM));}
            spawnkinds::Behaviour b;const auto* kind=spawnkinds::find(o.asset);if(o.kind==K::Enemy&&kind&&spawnkinds::behaviourNamed(value,b)&&spawnkinds::allows(*kind,b))o.behaviour=value;});line=value;}
        else if(k=="route"){const auto dot=keep.front().find('.');const auto id=dot==std::string::npos?scenejob::routeOf(j,keep.front()):keep.front().substr(0,dot);
            for(auto& p:j.paths)if(p.id==id)for(auto m:{jobs::PathMode::Loop,jobs::PathMode::Pingpong,jobs::PathMode::Once})if(value==jobs::pathModeName(m)){any=p.mode!=m;p.mode=m;}
            if(!any)return done("nothing to change");
            line="the route: "+value;}
        else if(k.rfind("opt.",0)==0){const auto name=k.substr(4);const auto* d=trapopts::find(name);if(!d)return refuse("there is no setting "+name);
            for(auto& o:j.objects){if(o.fixed()||std::find(keep.begin(),keep.end(),o.id)==keep.end()||!trapopts::takes(*d,o.spawn.spawn))continue;
                auto with=o.spawn.options;if(value=="-"){auto& l=with.set;l.erase(std::remove_if(l.begin(),l.end(),[&](auto& x){return x.first==name;}),l.end());}
                else if(auto no=trapopts::put(with,name,value);!no.empty()){why=no;continue;}
                if(name=="lead"&&value!="no"&&value!="-"&&!jobs::racing(j.modes.front())&&!with.has("games"))trapopts::put(with,"games","all");   // the one that is led is the same one for all of them
                std::vector<std::string> paths;for(auto& p:j.paths)paths.push_back(p.id);
                if(auto no=trapopts::check(with,o.spawn.spawn,o.spawn.behaviour,&paths);!no.empty()){why=no;continue;}
                if(auto no=trapopts::unbuilt(with,o.spawn.spawn,o.spawn.behaviour);!no.empty()){why=no;continue;}
                any|=!(with==o.spawn.options);o.spawn.options=with;}
            if(!any&&!why.empty())return refuse(why);
            if(name=="games"&&value=="rival"&&managed_)for(auto& id:keep)if(scenejob::goals(j).count(id))scenejob::goal(j,id,false);   // what comes to the others cannot be beaten here
            jobs::expand(j);line=std::string(d->name)+" "+(value=="-"?"as usual":value);}
        else return refuse("there is no setting "+k);
        if(!any)return done("nothing to change");
        if(k=="capture"||k=="behaviour"||k=="side")j=scenejob::compose(j,s.objects());}
    if(!same)remember();
    draft_=j;changed();selected_=keep;setKey_=mark;setAt_=now;return done(line);
}
bool Editor::take(const std::string& theirs,std::string* why){
    const auto mine=text();const bool only=mine==agreed_;
    auto j=buildmerge::together(agreed_,mine,theirs,why);if(!j)return false;
    // Each step of his undo has what they did as well; a long history of a large job is cut short.
    const size_t steps=std::max<size_t>(4,std::min<size_t>(UndoMax,400000/std::max<size_t>(1,mine.size())));
    for(auto* l:{&undo_,&redo_}){while(l->size()>steps)l->pop_front();
        for(auto i=l->begin();i!=l->end();)if(auto x=buildmerge::together(agreed_,jobs::canonical(*i),theirs)){*i=*x;++i;}else i=l->erase(i);}
    const auto held=selected_;draft_=*j;std::sort(draft_.modes.begin(),draft_.modes.end(),[](jobs::Mode a,jobs::Mode b){return a>b;});changed();   // the maker's mode first, as load does
   selected_.clear();
    for(auto& o:things())if(std::find(held.begin(),held.end(),o.id)!=held.end())selected_.push_back(o.id);
    std::stable_sort(selected_.begin(),selected_.end(),[&](auto& a,auto& b){return std::find(held.begin(),held.end(),a)<std::find(held.begin(),held.end(),b);});
    setKey_.clear();agreed_=only?text():theirs;return true;}
std::set<std::string> Editor::shownNow() const {
    if(!showAll_)return shownNow_;
    std::set<std::string> v;for(auto& o:draft_.objects)if(!o.fixed()&&!jobs::spawnBoss(o.spawn))v.insert(o.id);
    return v;}
std::optional<Result> Editor::sceneEdit(const std::vector<std::string>& w,uint64_t now){
    static const std::set<std::string> verbs{"put","pick","pickadd","sel","seladd","selnear","keep","moveto","airto","turn","dup","row","del","size","count","group","ungroup","drag","link","write","face","set","batch","view","film"};
    const std::string& v=w[0];if(!verbs.count(v))return std::nullopt;
    // Seen while he builds (`set shown 0|1`): the chosen groups of enemies, or with nothing chosen none any more. Not the job's.
    if(v=="set"&&w.size()==3&&w[1]=="shown"){if(w[2]!="0"&&w[2]!="1")return refuse("shown: 0 or 1");
        if(selected_.empty()){shownNow_.clear();showAll_=w[2]=="1";return done(showAll_?"all of it stands there now, the enemies asleep":"nothing is shown any more");}
        if(showAll_){shownNow_=shownNow();showAll_=false;}
        bool any=false;for(auto& id:selected_)for(auto& o:draft_.objects)if(o.id==id&&!o.fixed()&&!jobs::spawnBoss(o.spawn)){any=true;if(w[2]=="1")shownNow_.insert(id);else shownNow_.erase(id);}
        if(!any)return refuse("only enemies can be shown, and no bosses");
        return done(w[2]=="1"?"there to look at, asleep":"gone again");}
    if(v=="set"&&w.size()==3&&w[1]=="unhurt"){if(w[2]!="0"&&w[2]!="1")return refuse("unhurt: 0 or 1");unhurt_=w[2]=="1";return done(unhurt_?"nothing hurts you while you try it":"you can be hurt while you try it");}
    // Several things set out in a circle, a line or in rows around their middle, each on its own ground.
    if(v=="set"&&w.size()==3&&(w[1]=="arrange"||w[1]=="apart")){
        const auto was=arranged();std::string how=was.first;int apart=was.second;if(selected_.size()<3)return refuse("choose three things or more");
        scene::Scene c;c.load(things());double most=0;for(auto& id:selected_)if(const auto* o=c.find(id))most=std::max(most,double(o->kind==scene::Kind::Area||o->kind==scene::Kind::Weather?5.f:std::min(o->radius,20.f)));
        if(w[1]=="arrange"){if(w[2]!="ring"&&w[2]!="line"&&w[2]!="grid")return refuse("arrange ring, line or grid");how=w[2];if(!apart)apart=int(std::lround(2*most+3));}
        else{const auto m=number(w[2]);if(!m||*m<1||*m>200)return refuse("apart: 1 to 200 m");if(how.empty())return refuse("set them out first: in a circle, a line or rows");apart=int(*m);}
        const auto ids=selected_;const auto spots=formation::offsets(uint32_t(ids.size()),how=="ring"?std::max(1.0,apart*double(ids.size())/6.283185307179586):apart,how);
        jobs::Point mid{};for(auto& id:ids){const auto& p=c.find(id)->at;mid.x+=p.x/double(ids.size());mid.y+=p.y/double(ids.size());mid.z+=p.z/double(ids.size());}
        for(size_t i=0;i<ids.size();++i)c.change({ids[i]},"",[&](scene::Object& o){o.at.x=mid.x+spots[i][0];o.at.z=mid.z+spots[i][1];if(ground_)if(const auto y=ground_(o.at.x,o.at.z,mid.y))o.at.y=*y;});
        const std::string mark="arrange";const bool same=setKey_==mark&&arrangedOf_==ids&&now&&now<setAt_+1500&&!undo_.empty();if(!same)remember();
        draft_=scenejob::compose(draft_,c.objects());changed();selected_=ids;arranged_=how;fence_.clear();apart_=apart;arrangedOf_=ids;setKey_=mark;setAt_=now;
        return done(how=="ring"?"in a circle":how=="line"?"in a line":"in rows");}
    if(v=="set")return settingEdit(w,now);
    if(v=="batch"){if(w.size()!=2||(w[1]!="begin"&&w[1]!="end"))return refuse("batch begin or end");batch_=w[1]=="begin";batched_=false;return done(batch_?"...":"done");}
    if(draft_.story)return refuse("a story job has its own places");
    std::vector<double> n;   // the numbers after the verb (and after WHAT)
    for(size_t i=v=="put"?2:1;i<w.size();++i){char* e=nullptr;const double d=std::strtod(w[i].c_str(),&e);if(e==w[i].c_str()||*e||!std::isfinite(d)||std::fabs(d)>200000){n.clear();break;}n.push_back(d);}
    auto at=[&](size_t i){return jobs::Point{n[i],n[i+1],n[i+2]};};
    scene::Scene s;s.load(things());s.select(selected_);const auto chosen=s.selected();
    auto said=[&](size_t k){return k==1?std::string("1 thing"):std::to_string(k)+" things";};
    // ---- Choosing: no change of the draft ----
    if(v=="pick"||v=="pickadd"){
        if(n.size()!=6)return refuse(v+" X Y Z X Y Z");
        const auto id=s.pick(at(0),at(3));s.select(id,v=="pickadd");selected_=s.selected();
        return done(selected_.empty()?"nothing chosen":id.empty()?std::to_string(selected_.size())+" chosen":"chosen: "+id);}
    if(v=="sel"){
        if(w.size()!=2)return refuse("sel ID, next, prev or none");
        const std::string id=w[1]=="next"||w[1]=="prev"?s.next(chosen.empty()?std::string():chosen.front(),w[1]=="next"?1:-1):w[1]=="none"?std::string():w[1];
        if(w[1]!="none"&&!s.find(id))return refuse(s.size()?"there is no "+id:"nothing is placed yet");
        s.select(id);selected_=s.selected();return done(selected_.empty()?"nothing chosen":"chosen: "+id);}
    if(v=="seladd"){
        if(w.size()!=2||!s.find(w[1]))return refuse("there is no such thing");
        s.select(w[1],true);selected_=s.selected();return done(selected_.empty()?"nothing chosen":std::to_string(selected_.size())+" chosen");}
    if(v=="selnear"){
        if(n.size()!=4||n[3]<=0||n[3]>500)return refuse("selnear X Y Z METRES");
        s.selectWithin(at(0),n[3]);auto l=s.selected();l.erase(std::remove(l.begin(),l.end(),std::string("start")),l.end());selected_=l;
        return l.empty()?refuse("nothing is within "+std::to_string(int(n[3]))+" m"):done(std::to_string(l.size())+" chosen, within "+std::to_string(int(n[3]))+" m");}
    if(v=="keep"){
        std::vector<scene::Object> l;for(auto& id:chosen)l.push_back(*s.find(id));std::string why;
        const auto k=kits::of(rest(w,1),l,&why);if(!k)return refuse(why);
        if(kits_.size()>=kits::KitsMax&&std::none_of(kits_.begin(),kits_.end(),[&](auto& x){return x.id==k->id;}))return refuse("you have 200 things of your own: delete one first");
        kits_.erase(std::remove_if(kits_.begin(),kits_.end(),[&](auto& x){return x.id==k->id;}),kits_.end());kits_.push_back(*k);
        auto r=done("kept as your own: "+k->name+" ("+said(k->things.size())+")");r.effect=Effect::Keep;r.file=k->id;r.text=kits::encode(*k);return r;}
    if(v=="drag"){
        if(w.size()!=2||(w[1]!="begin"&&w[1]!="end"))return refuse("drag begin or end");
        dragging_=w[1]=="begin";dragged_=false;return done(dragging_?"moving":"moved");}
    if(v=="write"){
        const auto now=writing();const std::string t=rest(w,1);const bool job=now.what=="Name of the job",message=now.most==jobs::MessageMax;
        if(!printable(t,now.most,!job))return refuse(job?"a name is 1 to 48 characters that show":"at most "+std::to_string(now.most)+" characters that show");
        const auto keep=selected_;jobs::Job j=draft_;
        if(const auto* p=person();p&&!field_.empty()&&fieldOf_==p->id){                       // a person's words: with none the line is gone
            const std::string f=field_,id=p->id;field_.clear();const auto n=[&](const char* k)->size_t{const std::string s=k;return f.rfind(s,0)==0?size_t(std::max(0,std::atoi(f.c_str()+s.size()))):0;};
            jobs::Object* o=nullptr;for(auto& x:j.objects)if(x.id==id)o=&x;bool goes=false;   // goes: with the answer that is gone they were sent off
            const auto put=[&](std::vector<std::string>& l,size_t at,size_t most){if(at<=l.size()){if(t.empty())l.erase(l.begin()+long(at)-1);else l[at-1]=t;}else if(!t.empty()&&l.size()<most)l.push_back(t);};
            if(f=="call")o->talk.call=t;else if(f=="then"){if(!scenejob::setMessage(j,heeded(id),t))return refuse("give them something to say first");}
            else if(const size_t a=n("say")){
                if(t.empty()&&o->talk.lines.size()==1&&a==1){
                    if(o->walks.told||o->walks.as=="along")return refuse("give them something to say first");   // it is what they are told to go with
                    for(auto& x:j.triggers)if(x.when.kind==jobs::WhenKind::Talk&&x.when.ref==id)return refuse("give them something to say first");}   // something hangs on it
                put(o->talk.lines,a,personkinds::LinesMax);if(o->talk.lines.empty())o->talk.answers.clear();}
            else if(const size_t b=n("answer")){goes=t.empty()&&o->walks.answer==b;if(o->talk.lines.empty())return refuse("give them something to say first");
                // An answer that is gone takes what hangs on it with it, and those after it move up with theirs.
                if(t.empty()&&b<=o->talk.answers.size()){const auto up=[&](jobs::When& w){if(w.kind!=jobs::WhenKind::Talk||w.ref!=id||!w.answer)return;if(w.answer==b)w.answer=unsigned(personkinds::AnswersMax)+1;else if(w.answer>b)--w.answer;};for(auto& x:j.triggers){up(x.when);for(auto& y:x.also)up(y);}
                    if(auto& go=o->walks.answer;go==b)go=0;else if(go>b)--go;}
                put(o->talk.answers,b,personkinds::AnswersMax);}
            scenejob::prune(j,nullptr);scenejob::comeBack(j,draft_);if(j.triggers.size()>jobs::TriggersMax)return refuse("this job is full");
            remember();draft_=j;changed();selected_=keep;return done(goes?"they set out once they were heard out":t.empty()?"no text":f=="call"?"they call: "+t:f=="then"?"message: "+t:f[0]=='s'?"they say: "+t:"an answer: "+t);}
        if(field_=="then"&&!keep.empty()&&fieldOf_==keep.front()&&jobs::pickIndex(j,keep.front())>=0){if(!scenejob::setMessage(j,keep.front(),t))return refuse("at most 500 things happen in a job");field_.clear();remember();draft_=j;changed();selected_=keep;return done(t.empty()?"no message":"message: "+t);}
        if(!keep.empty())for(auto& x:j.objects)if(x.id==keep.front()&&!x.sign.text.empty()){if(signkinds::lines(t).empty())return refuse("a sign says something");x.sign.text=t;remember();draft_=j;changed();selected_=keep;return done("the sign says: "+t);}
        if(field_=="words"&&!keep.empty()&&fieldOf_==keep.front()&&now.most==shotkinds::TextMax){for(auto& x:j.objects)if(x.id==keep.front()&&x.camera)x.shot.text=t;field_.clear();remember();draft_=j;changed();selected_=keep;return done(t.empty()?"no text":"under the picture: "+t);}
        if(job)j.name=t;else if(message)scenejob::setMessage(j,keep.front(),t);
        else{for(auto& c:j.checkpoints)if(c.id==keep.front())c.name=t;for(auto& o:j.objects)if(o.id==keep.front())o.name=t;}
        if(j.triggers.size()>jobs::TriggersMax)return refuse("this job is full");
        remember();draft_=j;changed();selected_=keep;return done(job?"the job is named "+t:t.empty()?"no text":message?"message: "+t:"named "+t);}
    if(v=="put"&&w.size()>1){   // what is set for the whole job: where it is put does not matter
        const std::string& k=w[1];const auto keep=selected_;using M=jobs::Mode;auto set=[&](const std::string& line){changed();selected_=keep;return done(line);};
        if(k=="convoy"){remember();scenejob::noChase(draft_);draft_.modes={M::Coop};return set("played together, as a convoy");}
        if(k=="race"){remember();if(const auto* p=jobs::pointsOf(draft_);p&&!p->chase.empty())draft_.modes={M::Race};else draft_.modes={M::Race,M::Coop};return set("a race: everyone for himself");}
        if(k=="hostile"){remember();draft_.modes={M::Hostile,M::Race};draft_.pvp=jobs::HostileRules{true,true};return set("a hostile race: runners may shove and drain each other");}
        if(k=="teams"){
            if(!managed_)return refuse("this job has its own stages");
            remember();auto& l=draft_.stages[0].objectives;if(!jobs::pointsOf(draft_)){jobs::Objective o;o.kind=jobs::ObjectiveKind::Points;o.cases=100;o.seconds=600;l={o};}
            auto& n=l[0].sides;n=!n?2:n<jobs::SidesMax?n+1:0;l[0].factions=false;if(!n)l[0].crate=0;if(n&&draft_.modes.front()==M::Coop)draft_.modes={M::Race,M::Coop};
            return set(n?std::to_string(n)+" teams: a zone is held against the others, and a team's points count together":"no teams: everyone for himself");}
        if(k=="points"){
            if(!managed_)return refuse("this job has its own stages");
            bool zones=false;for(auto& a:draft_.areas)zones|=a.capture;
            const auto* p=jobs::pointsOf(draft_);const unsigned sides=p?p->sides:0,back=p?p->back:jobs::BackDefault,crate=p?p->crate:0;unsigned to=!p?100:p->cases<250?250:p->cases<500?500:p->cases<1000?1000:0;
            if(!to&&(zones||jobs::shoots(draft_)||crate))to=100;
            remember();auto& l=draft_.stages[0].objectives;l.clear();
            if(!to)return set("no points: the job ends when it is done");
            jobs::Objective o;o.kind=jobs::ObjectiveKind::Points;o.cases=to;o.seconds=600;o.sides=sides;o.back=back;o.crate=crate;l.push_back(o);
            return set("a points match: first to "+std::to_string(to)+", or the most after 10 minutes");}}
    if(v=="put"&&w.size()==5&&w[1]=="patrol"){
        if(n.size()!=3)return refuse("put patrol X Y Z");
        std::string why;jobs::Job j=draft_;const auto id=scenejob::patrol(j,chosen.empty()?std::string():chosen.front(),at(0),&why);
        if(id.empty())return refuse(why);
        remember();draft_=j;changed();selected_={id};return done("walks here ("+id+")");}
    if(v=="link"){   // between what is chosen and ID, whichever of them is the place; between two groups of enemies: ID comes once the chosen are beaten
        if(w.size()!=2||!s.find(w[1]))return refuse("link ID");
        auto place=[&](const std::string& id){const auto k=s.find(id)->kind;return k==scene::Kind::Area||k==scene::Kind::Checkpoint||k==scene::Kind::Person||k==scene::Kind::Pick;};
        const auto silent=[&](const std::string& id){const auto* p=jobs::personOf(draft_,id);return p&&!p->talk.any();};for(auto& id:chosen)if((silent(id)&&heeded(id)==id)||silent(w[1]))return refuse("give them something to say first");
        // Scenery that moves: from now on when this says so, or no longer.
        {bool film=false;auto piece=[&](const std::string& id){const auto* o=s.find(id);const bool shows=o&&o->kind==scene::Kind::Camera;film|=shows;return shows||(o&&o->kind==scene::Kind::Structure&&o->options.count("moves")>0);};
         auto source=[&](const std::string& id){const auto k=s.find(id)->kind;return k==scene::Kind::Area||k==scene::Kind::Checkpoint||k==scene::Kind::Enemy||k==scene::Kind::Person||k==scene::Kind::Pick;};
         jobs::Job j=draft_;unsigned on=0,off=0;bool any=false,left=true;for(auto& id:chosen)if(id!=w[1]&&((piece(w[1])&&source(id))||(piece(id)&&source(w[1])))){any=true;const auto& to=piece(w[1])?w[1]:id;if(const auto r=scenejob::tell(j,heeded(piece(w[1])?id:w[1]),to)){++(*r?on:off);left=!scenejob::tellers(j,to).empty();}}
         if(any){if(!on&&!off)return refuse("this job is full");remember();draft_=j;const auto keep=selected_;changed();selected_=keep;return done(film?on?"it is shown then":left?"it is no longer shown then":"it is part of the opening again":on?"it moves when this says so":left?"it is no longer told from here":"it moves all the time again");}}
        jobs::Job j=draft_;unsigned on=0,off=0;
        auto enemy=[&](const std::string& id){return s.find(id)->kind==scene::Kind::Enemy;};bool beaten=false;
        for(auto& id:chosen){const bool both=enemy(id)&&enemy(w[1]),from=place(id)||both;if(!both&&from==place(w[1]))continue;
            beaten|=both;if(const auto r=from?scenejob::link(j,heeded(id),w[1]):scenejob::link(j,heeded(w[1]),id))++(*r?on:off);}
        if(!on&&!off)return refuse(beaten?"these already come after it: that would go round in a circle":"choose an area, a checkpoint or enemies, then point at an enemy");
        if(j.triggers.size()>jobs::TriggersMax)return refuse("this job is full");
        remember();draft_=j;const auto keep=selected_;changed();selected_=keep;
        return done(on&&beaten?"these come once the others are beaten":on?person()?std::string(heed()==scenejob::There?"it comes once they are there":heed()?"it comes with that answer":"it comes once they were heard out"):std::string(chosen.size()&&((s.find(chosen.front())->kind==scene::Kind::Pick)||(s.find(w[1])->kind==scene::Kind::Pick))?"it comes once that is collected":"it comes when someone gets here"):"it comes when someone is near it again");}
    // ---- Changes ----
    if(v=="film"){   // the camera chosen, shown to whoever builds; none chosen: the opening
        std::string ids;for(auto& id:chosen)if(s.find(id)->kind==scene::Kind::Camera)ids+=(ids.empty()?"":" ")+id;
        if(ids.empty())for(auto* o:jobs::opening(draft_))ids+=(ids.empty()?"":" ")+o->id;
        if(ids.empty())return refuse("there is no camera in the job");
        auto r=done("the camera is shown");r.effect=Effect::Film;r.file=ids;return r;}
    if(v=="view"){   // the camera chosen stands here now and looks this way
        if(n.size()!=5||chosen.size()!=1||s.find(chosen.front())->kind!=scene::Kind::Camera)return refuse("view X Y Z YAW TILT, with one camera chosen");
        const auto to=at(0);if(!s.change(chosen,"",[&](scene::Object& o){o.at=to;o.yaw=float(n[3]);o.tilt=int(std::lround(std::clamp(n[4],double(-shotkinds::TiltMax),double(shotkinds::TiltMax))));}))return done("nothing to change");
        remember();draft_=scenejob::compose(draft_,s.objects());const auto keep=selected_;changed();selected_=keep;return done("it sees what you see now");}
    if(v=="row"){   // scenery: turned the way of the row, its pieces end to end (`set row`)
        if(n.size()!=3&&!(n.size()==4&&n[3]>=2&&n[3]<=RowMax&&n[3]==std::floor(n[3])))return refuse("row X Y Z [2 to "+std::to_string(RowMax)+"]");
        const auto* one=chosen.size()==1||chosen==fence_?s.find(chosen.front()):nullptr;if(!one)return refuse("choose one thing first: its row goes from there to here");
        if(one->kind==scene::Kind::Start||one->kind==scene::Kind::Finish||one->kind==scene::Kind::Patrol)return refuse("that is there once");
        const double x=n[0]-one->at.x,z=n[2]-one->at.z,far=std::hypot(x,z);if(far<1)return refuse("point further away: the row goes from what is chosen to there");
        if(const auto* piece=scenerykinds::find(one->asset)){
            const double wide=std::max(.5,piece->w*.099);const long k=std::clamp(std::lround(far/wide)+1,2l,long(RowMax));
            double yaw=std::atan2(-z,x)*180/3.14159265358979;if(yaw<0)yaw+=360;
            const auto was=draft_;const auto had=selected_;const bool held=batch_;if(!held){batch_=true;batched_=false;}
            selected_={one->id};if(chosen.size()>1){selected_=chosen;settingEdit({"set","row","1"},now);}
            char deg[24];std::snprintf(deg,sizeof deg,"%.1f",yaw);sceneEdit({"face",deg},now);const auto made=*settingEdit({"set","row",std::to_string(k)},now);
            if(!held)batch_=false;
            if(!made.ok){draft_=was;changed();selected_=had;if(!held&&!undo_.empty())undo_.pop_back();return made;}
            setKey_.clear();return done(std::to_string(k)+" in a row"+(k==long(RowMax)?": no more in one":""));}}
    std::string what;bool changedAny=false;std::vector<jobs::Path> routes;   // routes: of what was copied
    // Scenery sits in the ground where it is now, unless its height was set by hand. A copy's is by itself when it is sunk.
    auto sit=[&](const std::vector<std::string>& ids,bool fresh=false){
        if(!ground_||ids.size()>64)return;
        for(auto& id:ids){const auto* o=s.find(id);if(!o||!scenerykinds::is(o->asset))continue;
            const auto had=sunk_.find(id);if(had==sunk_.end()?!(fresh&&o->lift<=0):had->second!=o->lift)continue;
            const int to=sunk(o->asset,o->at,o->yaw,scene::sizeOf(*o));if(to!=o->lift)s.change({id},"",[&](scene::Object& x){x.lift=to;});sunk_[id]=to;}};
    // Things that go somewhere together each stand on their own ground; the first is where it was put.
    auto settle=[&](const std::vector<std::string>& ids){
        if(!ground_||ids.size()<2||ids.size()>64)return;
        // What stands on a piece of scenery that goes along keeps its place on it: the same way up or down as that piece.
        std::map<std::string,std::string> on;std::map<std::string,double> by;
        for(auto& a:ids){const auto* o=s.find(a);double lowest=0;for(auto& b:ids)if(const auto* q=s.find(b);a!=b&&restsOn(*o,*q)&&(on[a].empty()||q->at.y<lowest)){on[a]=b;lowest=q->at.y;}}
        for(size_t i=1;i<ids.size();++i)if(on[ids[i]].empty()&&s.find(ids[i])->kind!=scene::Kind::Camera){const auto p=s.find(ids[i])->at;if(const auto y=ground_(p.x,p.z,p.y)){by[ids[i]]=*y-p.y;s.change({ids[i]},"",[&](scene::Object& o){o.at.y=*y;});}}
        for(auto& id:ids)if(const auto& b=on[id];!b.empty()&&by.count(b))s.change({id},"",[&](scene::Object& o){o.at.y+=by[b];});};
    if(v=="put"&&w.size()==5&&w[1].rfind("kit:",0)==0){
        const kits::Kit* k=nullptr;for(auto& x:kits_)if("kit:"+x.id==w[1])k=&x;
        if(!k)return refuse("you have no "+w[1].substr(4)+" of your own");
        if(n.size()!=3)return refuse("put kit:ID X Y Z");
        std::vector<std::string> ids;unsigned enemies=0,cargo=jobs::ownCargo(draft_),gear=jobs::gearOf(draft_),cars=jobs::vehiclesOf(draft_),sky=jobs::weatherOf(draft_),forces=jobs::forcesOf(draft_);size_t areas=draft_.areas.size(),cps=draft_.checkpoints.size(),folk=jobs::peopleOf(draft_),cams=jobs::camerasOf(draft_),lies=jobs::picksOf(draft_),says=jobs::signsOf(draft_);
        for(auto o:k->things){using K=scene::Kind;
            const bool known=o.kind==K::Area?o.asset.empty()||o.asset=="capture"||scene::baseOf(o.asset):o.kind==K::Checkpoint||o.kind==K::Camera||o.kind==K::Sign?true:o.kind==K::Weather?skykinds::find(o.asset)!=nullptr:o.kind==K::Force?forcekinds::find(o.asset)!=nullptr:o.kind==K::Person?jobs::characterKnown(o.asset):o.kind==K::Pick?pickkinds::find(o.asset)!=nullptr:o.kind==K::Vehicle?vehiclekinds::find(o.asset)!=nullptr:o.kind==K::Cargo?cargokinds::find(o.asset)!=nullptr:o.kind==K::Structure?jobs::standing(o.asset):[&]{const auto* e=spawnkinds::find(o.asset);return e&&spawnkinds::ready(*e);}();
            if(!known)return refuse("this build cannot place the "+(o.asset.empty()?std::string("thing"):o.asset)+" in it");
            enemies+=o.kind==K::Enemy;cargo+=o.kind==K::Cargo&&!cargokinds::own(o.asset);gear+=o.kind==K::Cargo&&cargokinds::own(o.asset);cars+=o.kind==K::Vehicle;sky+=o.kind==K::Weather;forces+=o.kind==K::Force;areas+=o.kind==K::Area;cps+=o.kind==K::Checkpoint;folk+=o.kind==K::Person;cams+=o.kind==K::Camera;lies+=o.kind==K::Pick;says+=o.kind==K::Sign;
            const auto p=at(0);o.at={o.at.x+p.x,o.at.y+p.y,o.at.z+p.z};if(o.kind==K::Checkpoint&&(o.name.empty()||o.name.rfind("CP ",0)==0))o.name="CP "+std::to_string(cps);ids.push_back(s.place(o));}
        if(cargo>jobs::CasesMax)return refuse("at most 40 pieces of cargo");if(gear>cargokinds::GearMost)return refuse(ArmsFull);if(cars>vehiclekinds::Most)return refuse("at most 8 vehicles");if(sky>skykinds::Most)return refuse("at most 6 pieces of weather");if(forces>forcekinds::Most)return refuse("at most 64 forces");
        if(folk>personkinds::PeopleMax)return refuse("at most 40 people");if(cams>shotkinds::Most)return refuse("at most 40 cameras");if(lies>pickkinds::Most)return refuse(PicksFull);if(says>signkinds::Most)return refuse(SignsFull);
        if(areas>jobs::AreasMax)return refuse("at most 64 areas");if(cps>jobs::CheckpointsMax)return refuse("at most 200 checkpoints");if(draft_.triggers.size()+enemies>jobs::TriggersMax||draft_.objects.size()+ids.size()>jobs::ObjectsMax)return refuse("this job is full");
        settle(ids);sit(ids,true);if(ids.size()>1)s.group(ids);s.select(ids);what="placed "+k->name;changedAny=true;}
    else if(v=="put"){
        if(w.size()<5||(n.size()!=3&&n.size()!=4&&!(n.size()==6&&(w[1]==scene::Gate||w[1]==forcekinds::of(forcekinds::Id::Portal).name))&&!(n.size()==5&&w[1]==shotkinds::Asset)))return refuse("put WHAT X Y Z [COUNT]");
        scene::Object o;o.at=at(0);std::string k=w[1];if(k.rfind("folk:",0)==0)for(auto& f:personkinds::Folks)if(k.substr(5)==f.id){k=personkinds::bodies(f).front();break;}   // folk:CARD: the first of them
        if(k=="start"){o.kind=scene::Kind::Start;}
        else if(k=="checkpoint"||k==scene::Gate){o.kind=scene::Kind::Checkpoint;o.radius=10;
            if(k==scene::Gate){o.asset=k;o.radius=float(gate::RadiusDefault);o.lift=int(gate::UpDefault)*10;   // put gate X Y Z [YAW [TILT UP]]
                if(n.size()>=4)o.yaw=float(n[3]);if(n.size()==6){o.tilt=int(std::clamp(n[4],0.,double(gate::TiltMax)));o.lift=int(std::lround(std::clamp(n[5],0.,double(gate::UpMax))*10));}}
            o.name="CP "+std::to_string(draft_.checkpoints.size()+1);if(draft_.checkpoints.size()>=jobs::CheckpointsMax)return refuse("at most 200 checkpoints");}
        else if(k=="capture"||scene::baseOf(k)){o.kind=scene::Kind::Area;o.asset=k;o.radius=k=="capture"?20:12;if(draft_.areas.size()>=jobs::AreasMax)return refuse("at most 64 areas");}
        else if(skykinds::find(k)){if(jobs::weatherOf(draft_)>=skykinds::Most)return refuse("at most 6 pieces of weather");
            if(draft_.objects.size()>=jobs::ObjectsMax)return refuse("at most 1000 things");
            o.kind=scene::Kind::Weather;o.asset=k;o.radius=float(skykinds::RadiusDefault);}
        else if(const auto* f=forcekinds::find(k)){if(jobs::forcesOf(draft_)>=forcekinds::Most)return refuse("at most 64 forces");
            if(draft_.objects.size()>=jobs::ObjectsMax)return refuse("at most 1000 things");
            o.kind=scene::Kind::Force;o.asset=k;o.radius=float(f->radius);o.options["strength"]=std::to_string(f->strength);if(forcekinds::steep(f->id))o.tilt=int(forcekinds::TiltDefault);
            if(f->id==forcekinds::Id::Portal&&n.size()==6){o.yaw=float(n[3]);o.tilt=int(std::lround(std::clamp(n[4],-90.,90.)));o.lift=int(std::lround(std::clamp(n[5],0.,double(forcekinds::PortalHigh)/10)*10));}}   // put portal X Y Z [YAW [TILT UP]]
        else if(k=="area"||k=="message"||k.rfind("song:",0)==0){o.kind=scene::Kind::Area;o.radius=k=="area"?30:k=="message"?10:25;if(draft_.areas.size()>=jobs::AreasMax)return refuse("at most 64 areas");}
        else if(k==shotkinds::Asset){if(jobs::camerasOf(draft_)>=shotkinds::Most)return refuse("at most 40 cameras");if(draft_.objects.size()>=jobs::ObjectsMax)return refuse("at most 1000 things");   // put camera X Y Z [YAW [TILT]]
            o.kind=scene::Kind::Camera;o.asset=k;o.radius=1;if(n.size()>=4)o.yaw=float(n[3]);if(n.size()==5)o.tilt=int(std::lround(std::clamp(n[4],double(-shotkinds::TiltMax),double(shotkinds::TiltMax))));}
        else if(k==signkinds::Asset){if(jobs::signsOf(draft_)>=signkinds::Most)return refuse(SignsFull);if(draft_.objects.size()>=jobs::ObjectsMax)return refuse("at most 1000 things");
            o.kind=scene::Kind::Sign;o.asset=k;o.radius=1;o.lift=signkinds::LiftDefault;if(n.size()==4)o.yaw=float(n[3]);
            for(auto& y:s.objects())if(y.kind==o.kind){o.options=y.options;o.lift=y.lift;}   // like the last one of them, but for what it says
            o.options["words"]=signkinds::Fresh;if(scenejob::signOf(o).look==signkinds::Look::Arrow)o.yaw=std::fmod(o.yaw+180,360.f);}
        else if(pickkinds::is(k)){const auto* p=pickkinds::find(k);if(!p)return refuse("there is no "+k+" to place");if(jobs::picksOf(draft_)>=pickkinds::Most)return refuse(PicksFull);if(draft_.objects.size()>=jobs::ObjectsMax)return refuse("at most 1000 things");
            o.kind=scene::Kind::Pick;o.asset=k;o.radius=1;o.lift=pickkinds::LiftDefault;
            for(auto& y:s.objects())if(y.asset==k){o.options=y.options;o.lift=y.lift;}}   // like the last one of them: its colour, how high, when it is back
        else if(k=="finish"){if(draft_.line)return refuse("the end of the line is where this job ends");
            o.kind=scene::Kind::Finish;o.radius=float(draft_.finish?draft_.finish->radius:finishRadius_);}
        else if(personkinds::is(k)){if(!jobs::characterKnown(k))return refuse("this build has nobody called "+k);if(jobs::peopleOf(draft_)>=personkinds::PeopleMax)return refuse("at most 40 people");
            if(draft_.objects.size()>=jobs::ObjectsMax)return refuse("at most 1000 things");
            o.kind=scene::Kind::Person;o.asset=k;o.radius=1;}
        else if(const auto* c=vehiclekinds::find(k)){if(jobs::vehiclesOf(draft_)>=vehiclekinds::Most)return refuse("at most 8 vehicles");
            if(draft_.objects.size()>=jobs::ObjectsMax)return refuse("at most 1000 things");
            o.kind=scene::Kind::Vehicle;o.asset=k;o.radius=c->radius;}
        else if(cargokinds::find(k)){if(cargokinds::own(k)?jobs::gearOf(draft_)>=cargokinds::GearMost:jobs::ownCargo(draft_)>=jobs::CasesMax)return refuse(cargokinds::own(k)?ArmsFull:"at most 40 pieces of cargo");
            if(draft_.objects.size()>=jobs::ObjectsMax)return refuse("at most 1000 things");
            o.kind=scene::Kind::Cargo;o.asset=k;o.radius=1;}
        else if(const auto* f=k.rfind("look:",0)==0?scenerykinds::family(k.substr(5)):nullptr;f||jobs::standing(k)){if(draft_.objects.size()>=jobs::ObjectsMax)return refuse("at most 1000 things");
            o.kind=scene::Kind::Structure;o.asset=f?scenerykinds::asset(scenerykinds::Kinds[f->first+f->shown]):k;o.radius=jobs::standingRadius(o.asset);}   // look:CARD: the one shown first on it
        else if(scenerykinds::is(k))return refuse("this build has no such piece of scenery");
        else{const auto* kind=spawnkinds::find(k);if(!kind)return refuse("there is no "+k+" to place");
            if(!spawnkinds::ready(*kind))return refuse(k+": not available: "+spawnkinds::refusal(*kind));
            if(draft_.objects.size()>=jobs::ObjectsMax||draft_.triggers.size()>=jobs::TriggersMax)return refuse("this job is full: at most 500 groups of enemies");
            o.kind=scene::Kind::Enemy;o.asset=k;o.radius=float(kind->spread);o.count=1;}
        if(o.asset==scene::Gate||o.kind==scene::Kind::Camera||o.kind==scene::Kind::Sign);
        else if(n.size()==4&&(scenerykinds::is(o.asset)||o.kind==scene::Kind::Force||o.kind==scene::Kind::Person))o.yaw=float(n[3]);   // which way it stands, from the hand
        else if(n.size()==4){if(n[3]<1||n[3]!=std::floor(n[3])||n[3]>8192)return refuse("how many: 1 or more");o.count=unsigned(n[3]);}
        // The second portal belongs to the first: the last one that leads nowhere, and that nothing leads to.
        std::string open;if(o.asset==forcekinds::of(forcekinds::Id::Portal).name){std::set<std::string> led;for(auto& x:s.objects())if(const auto l=x.options.find("leads");l!=x.options.end())led.insert(l->second);
            for(auto& x:s.objects())if(x.asset==o.asset&&!x.options.count("leads")&&!led.count(x.id))open=x.id;}
        const auto id=s.place(o);if(!open.empty()){s.change({id},"",[&](scene::Object& x){x.options["leads"]=open;});s.change({open},"",[&](scene::Object& x){x.options["leads"]=id;});}
        sit({id},true);selected_=s.selected();what="placed "+k+" ("+id+")";changedAny=true;}
    else{
        if(chosen.empty())return refuse("choose something first");
        if(v=="moveto"){if(n.size()!=3)return refuse("moveto X Y Z");const auto from=s.find(chosen.front())->at,to=at(0);
            changedAny=s.move(chosen,{to.x-from.x,to.y-from.y,to.z-from.z});settle(chosen);sit(chosen);what="moved "+said(chosen.size());}
        else if(v=="airto"){if(n.size()!=4)return refuse("airto X Y Z UP");   // a gate carried through the air: what is chosen with it goes along, up and down too
            const auto was=*s.find(chosen.front());const auto to=at(0);const int up=int(std::lround(std::clamp(n[3],0.,double(gate::UpMax))*10))-was.lift;
            changedAny=s.move(chosen,{to.x-was.at.x,to.y-was.at.y,to.z-was.at.z});settle(chosen);sit(chosen);
            if(up)changedAny|=s.change(chosen,"",[&](scene::Object& o){if(o.asset==scene::Gate)o.lift=std::clamp(o.lift+up,0,int(gate::UpMax)*10);});
            what="moved "+said(chosen.size());}
        else if(v=="face"){if(n.size()!=1)return refuse("face DEGREES");changedAny=s.change(chosen,"",[&](scene::Object& o){o.yaw=float(n[0]);});what="faces "+w[1];}
        else if(v=="turn"){if(n.size()!=1)return refuse("turn DEGREES");changedAny=s.turn(chosen,float(n[0]));settle(chosen);sit(chosen);what="turned "+said(chosen.size());}
        else if(v=="dup"){if(n.size()!=3)return refuse("dup X Y Z");const auto from=s.find(chosen.front())->at,to=at(0);
            if(draft_.triggers.size()+chosen.size()>jobs::TriggersMax)return refuse("this job is full: at most 500 groups of enemies");
            {unsigned c=jobs::ownCargo(draft_),g=jobs::gearOf(draft_);for(auto& id:chosen)if(const auto* o=s.find(id);o->kind==scene::Kind::Cargo)++(cargokinds::own(o->asset)?g:c);if(c>jobs::CasesMax)return refuse("at most 40 pieces of cargo");if(g>cargokinds::GearMost)return refuse(ArmsFull);
             unsigned r=jobs::vehiclesOf(draft_);for(auto& id:chosen)r+=s.find(id)->kind==scene::Kind::Vehicle;if(r>vehiclekinds::Most)return refuse("at most 8 vehicles");
             unsigned y=jobs::weatherOf(draft_);for(auto& id:chosen)y+=s.find(id)->kind==scene::Kind::Weather;if(y>skykinds::Most)return refuse("at most 6 pieces of weather");
             unsigned q=jobs::forcesOf(draft_);for(auto& id:chosen)q+=s.find(id)->kind==scene::Kind::Force;if(q>forcekinds::Most)return refuse("at most 64 forces");
             unsigned p=jobs::peopleOf(draft_);for(auto& id:chosen)p+=s.find(id)->kind==scene::Kind::Person;if(p>personkinds::PeopleMax)return refuse("at most 40 people");
             unsigned c2=jobs::camerasOf(draft_);for(auto& id:chosen)c2+=s.find(id)->kind==scene::Kind::Camera;if(c2>shotkinds::Most)return refuse("at most 40 cameras");
             unsigned l=jobs::picksOf(draft_);for(auto& id:chosen)l+=s.find(id)->kind==scene::Kind::Pick;if(l>pickkinds::Most)return refuse(PicksFull);
             unsigned b=jobs::signsOf(draft_);for(auto& id:chosen)b+=s.find(id)->kind==scene::Kind::Sign;if(b>signkinds::Most)return refuse(SignsFull);}
            const auto made=s.copy(chosen,{to.x-from.x,to.y-from.y,to.z-from.z});if(made.empty())return refuse("the start is there once");changedAny=true;settle(made);sit(made,true);what="copied "+said(made.size());
            // Two portals copied together lead to each other as the first two do.
            for(size_t i=0;i<made.size()&&made.size()==chosen.size();++i)s.change({made[i]},"",[&](scene::Object& o){const auto l=o.options.find("leads");if(l==o.options.end())return;for(size_t k=0;k<chosen.size();++k)if(chosen[k]==l->second)l->second=made[k];});
            // A copy walks a route of its own beside the first one's.
            const jobs::Point by{to.x-from.x,to.y-from.y,to.z-from.z};
            std::map<std::string,std::string> beside;
            s.change(made,"",[&](scene::Object& o){const bool own=o.kind!=scene::Kind::Enemy;const auto r=o.options.find(own?"path":"move.route");if((own&&o.kind!=scene::Kind::Person&&o.kind!=scene::Kind::Structure)||r==o.options.end())return;
                if(const auto had=beside.find(r->second);had!=beside.end()){r->second=had->second;return;}
                std::set<std::string> ids;for(auto& x:draft_.paths)ids.insert(x.id);for(auto& x:routes)ids.insert(x.id);
                for(auto& p:draft_.paths)if(p.id==r->second&&draft_.paths.size()+routes.size()<jobs::PathsMax){jobs::Path c=p;auto l=p.decoded;for(auto& q:l){q.x+=by.x;q.y+=by.y;q.z+=by.z;}
                    c.id.clear();for(unsigned k=1;c.id.empty();++k)if(!ids.count("r"+std::to_string(k)+scene::tail()))c.id="r"+std::to_string(k)+scene::tail();
                    if(scenejob::setRoute(c,l)){routes.push_back(c);beside[r->second]=c.id;r->second=c.id;return;}}
                scene::noWay(o);});}
        else if(v=="row"){using K=scene::Kind;const std::string first=chosen.front();if(chosen.size()>1)s.remove(std::vector<std::string>(chosen.begin()+1,chosen.end()));
            const scene::Object one=*s.find(first);const auto to=at(0);const jobs::Point by{to.x-one.at.x,to.y-one.at.y,to.z-one.at.z};
            const size_t gone=chosen.size()-1;size_t room=jobs::ObjectsMax-std::min(jobs::ObjectsMax,draft_.objects.size()-(one.kind==K::Area||one.kind==K::Checkpoint?0:gone));
            auto most=[&](size_t limit,size_t now_){room=std::min(room,limit-std::min(limit,now_-gone));};
            if(one.kind==K::Cargo){if(cargokinds::own(one.asset))most(cargokinds::GearMost,jobs::gearOf(draft_));else most(jobs::CasesMax,jobs::ownCargo(draft_));}else if(one.kind==K::Person)most(personkinds::PeopleMax,jobs::peopleOf(draft_));else if(one.kind==K::Camera)most(shotkinds::Most,jobs::camerasOf(draft_));else if(one.kind==K::Pick)most(pickkinds::Most,jobs::picksOf(draft_));else if(one.kind==K::Sign)most(signkinds::Most,jobs::signsOf(draft_));else if(one.kind==K::Vehicle)most(vehiclekinds::Most,jobs::vehiclesOf(draft_));else if(one.kind==K::Weather)most(skykinds::Most,jobs::weatherOf(draft_));else if(one.kind==K::Force)most(forcekinds::Most,jobs::forcesOf(draft_));
            else if(one.kind==K::Area)most(jobs::AreasMax,draft_.areas.size());else if(one.kind==K::Checkpoint)most(jobs::CheckpointsMax,draft_.checkpoints.size());else if(one.kind==K::Enemy)most(jobs::TriggersMax,draft_.triggers.size());
            // How far apart by itself: as things stand beside each other; checkpoints and enemies so that there is a way between them.
            const double r=double(one.radius),gap=one.kind==K::Checkpoint?std::max(40.,4*r):one.kind==K::Enemy?std::max(8.,2.5*r):one.kind==K::Cargo?2.:one.kind==K::Pick?4.:one.kind==K::Sign?6.:one.kind==K::Vehicle?2*r+3:std::max(3.,2*r+1);
            size_t k=n.size()==4?size_t(n[3]):size_t(std::clamp(std::lround(std::hypot(by.x,by.z)/gap)+1,2l,long(RowMax)));
            const bool full=k>room+1;k=std::min(k,room+1);if(k<2)return refuse("there is no room for more of these in this job");
            std::vector<std::string> ids{first};s.change({first},"",[](scene::Object& o){o.group.clear();});
            for(size_t i=1;i<k;++i){const double t=double(i)/double(k-1);const auto made=s.copy({first},{by.x*t,by.y*t,by.z*t});if(made.empty())break;ids.push_back(made.front());}
            s.change(std::vector<std::string>(ids.begin()+1,ids.end()),"",[&](scene::Object& o){scene::noWay(o);});
            size_t cp=0;if(one.kind==K::Checkpoint&&(one.name.empty()||one.name.rfind("CP ",0)==0))for(auto& id:ids){if(!cp){for(auto& c:draft_.checkpoints)if(++cp&&c.id==first)break;}else s.change({id},"",[&](scene::Object& o){o.name="CP "+std::to_string(++cp);});}
            settle(ids);s.select("");for(auto& id:ids)s.select(id,true);changedAny=true;what=std::to_string(ids.size())+" in a row"+(full?": the job has no room for more":"");}
        else if(v=="del"){std::vector<std::string> l;for(auto& id:chosen)if(id!="start")l.push_back(id);
            if(l.empty())return refuse("a job needs its start: move it instead");changedAny=s.remove(l);what="deleted "+said(l.size());}
        else if(v=="size"){if(n.size()!=1||n[0]<0||n[0]>500)return refuse("size: 0 to 500 m");changedAny=s.change(chosen,"",[&](scene::Object& o){if(o.corners.empty()&&o.kind!=scene::Kind::Structure&&o.kind!=scene::Kind::Cargo&&o.kind!=scene::Kind::Vehicle&&o.kind!=scene::Kind::Person&&o.kind!=scene::Kind::Camera&&o.kind!=scene::Kind::Pick&&o.kind!=scene::Kind::Sign)o.radius=float(n[0]);});what="size "+w[1]+" m";}
        else if(v=="count"){if(n.size()!=1||n[0]<1||n[0]!=std::floor(n[0])||n[0]>8192)return refuse("count: 1 or more");
            changedAny=s.change(chosen,"",[&](scene::Object& o){if(o.kind==scene::Kind::Enemy)o.count=unsigned(n[0]);else if(cargokinds::own(o.asset))o.count=std::min(unsigned(n[0]),cargokinds::CountMax);});what="count "+w[1];}
        else if(v=="group"){changedAny=s.group(chosen);if(!changedAny)return refuse("choose two or more things to group");what="grouped "+said(chosen.size());}
        else if(v=="ungroup"){changedAny=s.ungroup(chosen);what="ungrouped";}}
    if(!changedAny)return done("nothing to change");
    // One drag is one step of undo, however many places it goes through.
#ifndef MUTANT_STRANDBOX_DRAG_STEPS
    const std::string mark=v=="size"||v=="count"||v=="face"||v=="turn"?[&]{std::string m=v;for(auto& id:chosen)m+=" "+id;return m;}():v=="row"&&n.size()==4?"row "+chosen.front():std::string();
    if((!dragging_||!dragged_)&&!(!mark.empty()&&mark==setKey_&&now&&now<setAt_+1500&&!undo_.empty()))remember();
    if(!mark.empty()){setKey_=mark;setAt_=now;}
#else
    remember();
#endif
    dragged_=dragging_;
    std::vector<std::string> removed;const auto finish=draft_.finish;
    draft_=scenejob::compose(draft_,s.objects(),&removed);draft_.paths.insert(draft_.paths.end(),routes.begin(),routes.end());if(managed_&&draft_.line)draft_.finish=finish;
    if(v=="put"&&w[1].rfind("song:",0)==0&&!s.selected().empty())scenejob::setSong(draft_,s.selected().front(),unsigned(std::atoi(w[1].c_str()+5)));
    if(v=="put"&&w[1]=="capture"&&draft_.modes==std::vector<jobs::Mode>{jobs::Mode::Coop}){draft_.modes={jobs::Mode::Race,jobs::Mode::Coop};what+="; whoever holds it alone scores";}
    if(const unsigned side=v=="put"?scene::baseOf(w[1]):0){   // bases are for sides: as many as the highest of them
        if(draft_.modes==std::vector<jobs::Mode>{jobs::Mode::Coop})draft_.modes={jobs::Mode::Race,jobs::Mode::Coop};
        if(managed_&&side>1&&!draft_.stages.empty()){if(!jobs::pointsOf(draft_)){jobs::Objective o;o.kind=jobs::ObjectiveKind::Points;o.cases=200;o.seconds=600;draft_.stages[0].objectives={o};}
            for(auto& o:draft_.stages[0].objectives)if(o.kind==jobs::ObjectiveKind::Points)o.sides=std::max(o.sides,side);}}
    changed();selected_=s.selected();if(v=="row"){fence_=selected_;fenceTo_=at(0);}
    if(!removed.empty())what+=". What hung on it is gone too";
    return done(what);
}
Result Editor::apply(const std::string& text,const Here& h,uint64_t now){
    (void)now;
    auto w=words(text);
    auto result=[&](Result r){if(r.ok)note(r.line);else{++refused_;note(r.line);}return r;};
    if(w.empty())return result(refuse("an empty edit"));
    if(w[0]=="spawnopt"&&!trapopts::splitWords(text,w))return result(refuse("invalid quoted option value"));
    struct Region {jobs::Job& d;const Here& h;~Region(){if(h.known&&h.region&&!d.start.anywhere&&route::ground(h.at,d.start.at)<3000)d.start.region=h.region;}} region{draft_,h};   // which map the job is on
    const std::string& v=w[0];
    auto n=[&](size_t i)->std::optional<int64_t>{return i<w.size()?number(w[i]):std::nullopt;};
    // Opening a draft works with none open.
    if(v=="new"){
        if(auto no=unplaced(h);!no.empty())return result(refuse(no));
        fresh(h);active_=true;shown_=true;level_=0;page_=0;row_=0;changed();edits_=0;
        return result(done("new job: start here; record a line (Line) or drop checkpoints (Points)",Effect::Show));}
    if(v=="open"){
        if(w.size()<2)return result(refuse("open what: a draft's name, server ID, paste or a DSJ1 string"));
        if(w[1]=="paste")return result(done("reading the clipboard",Effect::OpenPaste));
        if(w[1]=="last"){if(draft_.name.empty()){   // none in this game yet: the one kept on the disk, when there is one
                if(std::find(drafts_.begin(),drafts_.end(),Autosave)==drafts_.end())return result(refuse("no draft yet: start a new job"));
                Result r=done("opening your last draft",Effect::OpenFile);r.file=Autosave;return result(r);}
            active_=true;shown_=true;return result(done("back to "+draft_.name,Effect::Show));}
        if(w[1]=="server"){if(w.size()!=3)return result(refuse("open server ID"));Result r=done("asking the server for "+w[2],Effect::OpenServer);r.text=w[2];return result(r);}
        if(w[1].rfind("DSJ1-",0)==0||w[1].rfind("dsj1-",0)==0||w[1].rfind("DSR1-",0)==0){std::string why;
            if(!load(rest(w,1),&why))return result(refuse(why));return result(done("opened "+draft_.name,Effect::Show));}
        const std::string& name=w[1];
        if(w.size()!=2||name.size()>48||name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")!=std::string::npos)return result(refuse("a draft's name is a-z, 0-9, _ and -"));
        Result r=done("opening jobs/"+name+".dsjob.json",Effect::OpenFile);r.file=name;return result(r);}
    if(v=="story")return result(storyEdit(w));
    if(!active_)return result(refuse("no draft open: start a new job (edit new)"));
    if(v=="show"){shown_=true;return result(done("shown",Effect::Show));}
    if(v=="hide"){hide();return result(done("hidden (F7 shows it again)",Effect::Hide));}
    if(v=="close"){if(recording_)stopRecording();active_=false;shown_=false;level_=0;dry_=false;dryFrom_.reset();dryOnly_.clear();return result(done("Strandbox closed; your draft is kept",Effect::Close));}
    if(v=="undo"){
        if(undo_.empty())return result(refuse("nothing to undo"));
        redo_.push_back(draft_);setKey_.clear();draft_=undo_.back();undo_.pop_back();
#ifndef MUTANT_STRANDBOX_UNDO_KEEPS
        changed();
#endif
        stillThere();return result(done("undone"));}
    if(v=="redo"){
        if(redo_.empty())return result(refuse("nothing to do again"));
        undo_.push_back(draft_);setKey_.clear();draft_=redo_.back();redo_.pop_back();changed();stillThere();return result(done("done again"));}
    // During a dry run the draft stays as it is: what changes it waits; saving, copying and publishing it do not.
    if(dry_&&v!="back"&&v!="save"&&v!="copy"&&v!="publish"&&v!="goto")return result(refuse("a dry run is under way: stop it first (Dry run)"));
    if(auto r=sceneEdit(w,now))return result(*r);
    // ---- Job ----
    if(v=="name"||v=="text"){
        const std::string t=rest(w,1);const bool name=v=="name";
        if(!printable(t,name?jobs::NameMax:jobs::TextMax,!name))return result(refuse(name?"a name is 1 to 48 characters that show":"a description is at most 280 characters that show"));
        remember();(name?draft_.name:draft_.text)=t;changed();return result(done(std::string(name?"name: ":"description: ")+t));}
    if(v=="mode"){auto m=n(1);if(!m||*m<0||*m>4)return result(refuse("mode 0 convoy, 1 race, 2 both, 3 race and hostile, 4 all three"));
        using M=jobs::Mode;static const std::vector<M> sets[]={{M::Coop},{M::Race},{M::Coop,M::Race},{M::Race,M::Hostile},{M::Coop,M::Race,M::Hostile}};
        remember();draft_.modes=sets[*m];
        static const char* const said[]={"convoy","race","convoy and race","race and hostile race","convoy, race and hostile race"};
        changed();return result(done(said[*m]));}
    if(v=="hostile"){auto a=n(1),b=n(2);if(!a||!b||*a<0||*a>1||*b<0||*b>1)return result(refuse("hostile SHOVE BATTERY: each 0 or 1; team friendly fire stays off"));
        remember();draft_.pvp=jobs::HostileRules{bool(*a),bool(*b)};changed();return result(done("hostile actions saved; team friendly fire off"));}
    if(v=="team"){auto a=n(1),b=n(2);if(!a||!b||*a<1||*b<*a||*b>int64_t(jobs::TeamMax))return result(refuse("team: at least 1, at most 32, at most not below at least"));
        remember();draft_.teamMin=unsigned(*a);draft_.teamMax=unsigned(*b);changed();return result(done("team "+std::to_string(*a)+" to "+std::to_string(*b)));}
    if(v=="fork"){
        if(draft_.id.empty()||draft_.id.rfind("local-",0)==0)return result(refuse("this draft is already your own"));
        remember();
        if(draft_.author){jobs::Fork f;f.id=draft_.id;f.version=draft_.version;f.author=*draft_.author;draft_.forkedFrom=f;}
        draft_.id.clear();draft_.version=1;draft_.author.reset();++draftSerial_;changed();return result(done("your own copy: publishing makes a new job"));}
    // A story job's start and end are its catalogue entry's own: no line, start, finish or checkpoints of its own to place.
#ifndef MUTANT_STRANDBOX_STORY_PLACES
    if(draft_.story)for(const char* b:{"rec","line","width","grace","follow","start","finish","finishhere","cp","cphere","cpmove","cplater"})
        if(v==b)return result(refuse("a story job's start and end are the story entry's own"));
#endif
    // ---- Line ----
    if(v=="rec"){
        const std::string what=w.size()>1?w[1]:"";
        if(what=="path"){if(recording_)return result(refuse("already recording"));
            if(auto no=unplaced(h);!no.empty())return result(refuse(no));
            if(draft_.paths.size()>=jobs::PathsMax)return result(refuse("at most 16 patrol routes"));
            raw_.clear();recording_=true;recordingPath_=true;rawAt_=0;sample(h,now);
            return result(done("recording a patrol route: walk it, then stop"));}
        if(what=="start"){if(recording_)return result(refuse("already recording"));
            if(auto no=unplaced(h);!no.empty())return result(refuse(no));
            raw_.clear();if(draft_.line)raw_=draft_.line->decoded;
            recording_=true;recordingPath_=false;rawAt_=0;sample(h,now);
            return result(done(draft_.line?"recording: the line goes on from its end":"recording: walk or drive the line, then stop"));}
        if(what=="stop"){if(!recording_)return result(refuse("not recording"));sample(h,now+route::Recorder::MinGapMs);
            auto l=stopRecording();return result(l.rfind("line recorded",0)==0||l.rfind("recorded patrol route",0)==0?done(l):refuse(l));}
        if(what=="undo"){
            std::vector<jobs::Point>* p=recording_?&raw_:(draft_.line?&draft_.line->decoded:nullptr);
            if(!p||p->size()<2)return result(refuse("no line to undo"));
            // The line cut UndoLineMetres short of its end (on the ground), the last point placed on the cut.
            const double total=route::length(*p),keep=total-UndoLineMetres;std::vector<jobs::Point> pts;double cut=std::min(total,UndoLineMetres);
            if(keep>0){pts.push_back(p->front());double along=0;
                for(size_t i=1;i<p->size();++i){const double d=route::ground((*p)[i-1],(*p)[i]);
                    if(along+d>=keep){const double f=d>0?(keep-along)/d:0;const auto& a=(*p)[i-1];const auto& b=(*p)[i];
                        pts.push_back({a.x+(b.x-a.x)*f,a.y+(b.y-a.y)*f,a.z+(b.z-a.z)*f});break;}
                    along+=d;pts.push_back((*p)[i]);}}
            if(recording_){raw_=pts;return result(done("the last "+metres(cut)+" taken off; still recording"));}
            remember();
            if(pts.size()<2)draft_.line.reset();
            else try{setLine(pts);}catch(const std::exception& e){undo_.pop_back();return result(refuse(e.what()));}
            changed();return result(done("the last "+metres(cut)+" of the line taken off"));}
        return result(refuse("rec start, stop or undo"));}
    if(v=="line"){if(w.size()!=2||w[1]!="clear")return result(refuse("line clear"));
        if(!draft_.line&&!recording_)return result(refuse("no line"));
        recording_=false;raw_.clear();remember();draft_.line.reset();changed();return result(done("line cleared"));}
    if(v=="width"||v=="grace"||v=="follow"){
        if(!draft_.line)return result(refuse("record a line first"));
        auto x=n(1);const int64_t lo=v=="width"?route::WidthMin:0,hi=v=="width"?route::WidthMax:v=="grace"?route::GraceMax:1;
        if(!x||*x<lo||*x>hi)return result(refuse(v+" is "+std::to_string(lo)+" to "+std::to_string(hi)));
        remember();
        if(v=="width")draft_.line->width=unsigned(*x);else if(v=="grace")draft_.line->grace=unsigned(*x);else draft_.line->mustFollow=*x!=0;
        // A corridor rule needs a line to follow.
        if(!draft_.line->mustFollow)draft_.restrictions.erase(std::remove_if(draft_.restrictions.begin(),draft_.restrictions.end(),[](const jobs::Restriction& r){return r.rule==jobs::Rule::Corridor;}),draft_.restrictions.end());
        changed();return result(done(v=="follow"?(*x?"the line must be followed":"the line is a guide"):v+" "+std::to_string(*x)));}
    if(v=="finish"){auto x=n(1);if(!x||*x<int64_t(jobs::ZoneMin)||*x>int64_t(jobs::ZoneMax))return result(refuse("the finish radius is 2 to 50 m"));
        remember();finishRadius_=unsigned(*x);if(draft_.finish)draft_.finish->radius=finishRadius_;changed();return result(done("finish radius "+std::to_string(*x)+" m"));}
    // ---- Points ----
    if(v=="start"||v=="cp"){
        auto r=n(1);if(!r||*r<int64_t(jobs::ZoneMin)||*r>int64_t(jobs::ZoneMax))return result(refuse("a radius is 2 to 50 m"));
        if(auto no=unplaced(h);!no.empty())return result(refuse(no));
        if(v=="start"){remember();draft_.start.at=h.at;draft_.start.radius=unsigned(*r);changed();return result(done("start here, "+std::to_string(*r)+" m"));}
        if(draft_.checkpoints.size()>=jobs::CheckpointsMax)return result(refuse("at most 200 checkpoints"));
        remember();jobs::Checkpoint c;c.id=nextId('c');c.at=h.at;c.radius=unsigned(*r);c.name="CP "+std::to_string(draft_.checkpoints.size()+1);
        draft_.checkpoints.push_back(c);changed();
        return result(done("checkpoint "+std::to_string(draft_.checkpoints.size())+" ("+c.id+") here, "+std::to_string(*r)+" m"+(managed_?"":"; not in the stages (this job's stages are its own)")));}
    if(v=="cphere"||v=="cpdel"){
        auto x=n(1);if(!x||*x<0)return result(refuse("which checkpoint"));
        std::optional<size_t> i=*x?std::optional<size_t>(size_t(*x-1)):nearestCheckpoint(h);
        if(!i||*i>=draft_.checkpoints.size())return result(refuse("there is no such checkpoint"));
        if(v=="cphere"&&!h.known)return result(refuse("your place is not known"));
        remember();const std::string id=draft_.checkpoints[*i].id;
        if(v=="cphere"){draft_.checkpoints[*i].at=h.at;changed();return result(done("checkpoint "+std::to_string(*i+1)+" ("+id+") moved here"));}
        draft_.checkpoints.erase(draft_.checkpoints.begin()+long(*i));changed();
        return result(done("checkpoint "+std::to_string(*i+1)+" ("+id+") deleted"));}
    if(v=="cpmove"||v=="cplater"){
        auto x=n(1);if(!x||*x<1||size_t(*x)>draft_.checkpoints.size())return result(refuse("there is no such checkpoint"));
        const size_t i=size_t(*x-1);const bool later=v=="cplater"||(n(2)&&*n(2)>0);
        if(later?i+1>=draft_.checkpoints.size():i==0)return result(refuse(later?"it is already the last":"it is already the first"));
        remember();std::swap(draft_.checkpoints[i],draft_.checkpoints[later?i+1:i-1]);changed();
        return result(done("checkpoint "+std::to_string(*x)+" is now "+std::to_string(later?*x+1:*x-1)));}
    if(v=="cpname"){
        auto x=n(1);if(!x||*x<0||w.size()<2)return result(refuse("which checkpoint"));
        std::optional<size_t> i=*x?std::optional<size_t>(size_t(*x-1)):nearestCheckpoint(h);
        if(!i||*i>=draft_.checkpoints.size())return result(refuse("there is no such checkpoint"));
        const std::string t=rest(w,2);if(!printable(t,jobs::NameMax,true))return result(refuse("a name is at most 48 characters that show"));
        remember();auto& c=draft_.checkpoints[*i];c.name=t.empty()?"CP "+std::to_string(*i+1):t;changed();
        return result(done("checkpoint "+std::to_string(*i+1)+" ("+c.id+") is named \""+c.name+"\""));}
    // ---- Areas ----
    if(v=="poly")return result(polyEdit(w,h));
    if(v=="band")return result(bandEdit(w,h));
    if(v=="area"){auto r=n(1);if(!r||*r<2||*r>int64_t(jobs::CircleMax))return result(refuse("a circle's radius is 2 to 500 m"));
        if(auto no=unplaced(h);!no.empty())return result(refuse(no));
        if(draft_.areas.size()>=jobs::AreasMax)return result(refuse("at most 64 areas"));
        remember();jobs::Area a;a.id=nextId('a');a.circle=true;a.at=h.at;a.radius=unsigned(*r);draft_.areas.push_back(a);changed();
        return result(done("area "+std::to_string(draft_.areas.size())+" ("+a.id+") here, "+std::to_string(*r)+" m"));}
    if(v=="areadel"){auto x=n(1);if(!x||*x<0)return result(refuse("which area"));
        std::optional<size_t> i=*x?std::optional<size_t>(size_t(*x-1)):nearestArea(h);
        if(!i||*i>=draft_.areas.size())return result(refuse("there is no such area"));
        remember();const std::string id=draft_.areas[*i].id;draft_.areas.erase(draft_.areas.begin()+long(*i));changed();
        return result(done("area "+id+" deleted"));}
    // ---- Traps and triggers ----
    if(v=="boss"||v=="mule"){
        // boss KIND WHEN WHICH SECONDS [AT]; mule COUNT WHEN WHICH SECONDS [AT]. AT: 0 here, N checkpoint N.
        auto k=n(1);if(!k)return result(refuse(v=="boss"?"which boss":"how many MULEs"));
        std::string why;auto a=v=="boss"?makeBoss(*k,n(5).value_or(0),h,why):makeMule(*k,n(5).value_or(0),h,why);
        if(!a)return result(refuse(why));
        jobs::Trigger t;t.actions.push_back(*a);return result(trigger(t,w,2,h));}
    if(v=="spawn"){
        // spawn KIND COUNT BEHAVIOUR SPREAD WHEN WHICH SECONDS [AT]: KIND the registry's index, BEHAVIOUR 0 hold, 1 roam,
        // 2 toward, SPREAD 0 the kind's own; AT 0 here, N checkpoint N.
        auto k=n(1),c=n(2),b=n(3),r=n(4);
        if(!k||!c||!b||!r)return result(refuse("spawn KIND COUNT BEHAVIOUR SPREAD WHEN WHICH SECONDS [AT]"));
        std::string why;auto a=makeSpawn(*k,*c,*b,*r,n(8).value_or(0),h,why);
        if(!a)return result(refuse(why));
        jobs::Trigger t;t.actions.push_back(*a);return result(trigger(t,w,5,h));}
    if(v=="arena"){
        // arena REPLAY WHEN WHICH SECONDS: a Boss Battle replay in the private room, the temporary fallback.
        auto k=n(1);if(!k)return result(refuse("which replay"));
        std::string why;auto a=makeArena(*k,why);if(!a)return result(refuse(why));
        jobs::Trigger t;t.actions.push_back(*a);Result r=trigger(t,w,2,h);
        if(r.ok)r.line+=" (a fallback: needs job_arena_fallback on in the config and the server's job_fallback)";
        return result(r);}
    if(v=="message"){
        if(w.size()<5)return result(refuse("message WHEN WHICH SECONDS TEXT"));
        const std::string t=rest(w,4);if(!printable(t,jobs::MessageMax,false))return result(refuse("a message is 1 to 120 characters that show"));
        jobs::Action a;a.kind=jobs::ActionKind::Message;a.text=t;a.where=jobs::Where::Team;
        jobs::Trigger g;g.actions.push_back(a);return result(trigger(g,w,1,h));}
    if(v=="rain"){auto s=n(1);if(!s||*s<int64_t(jobs::RainMin)||*s>int64_t(jobs::RainMax))return result(refuse("timefall lasts 10 to 600 s"));
        jobs::Action a;a.kind=jobs::ActionKind::Rain;a.seconds=unsigned(*s);a.where=jobs::Where::Team;
        jobs::Trigger g;g.actions.push_back(a);return result(trigger(g,w,2,h));}
    if(v=="spawnopt"){
        // spawnopt TRIGGER OPTION VALUE: TRIGGER 0 the last with a spawn; OPTION a name or the table's index; VALUE the
        // text, or for the pickers a number (an enum's index, a path's number, -1 or "-": back to the default).
        if(w.size()!=4)return result(refuse("spawnopt TRIGGER OPTION VALUE"));
        auto t=n(1);if(!t||*t<0||size_t(*t)>draft_.triggers.size())return result(refuse("there is no such trigger"));
        jobs::Action* a=nullptr;std::string id;
        if(*t==0){for(auto& g:draft_.triggers)for(auto& x:g.actions)if(x.kind==jobs::ActionKind::Spawn){a=&x;id=g.id;}}
        else for(auto& x:draft_.triggers[size_t(*t-1)].actions)if(x.kind==jobs::ActionKind::Spawn&&!a){a=&x;id=draft_.triggers[size_t(*t-1)].id;}
        if(!a)return result(refuse(*t?"trigger "+std::to_string(*t)+" has no spawn":"no spawn trap yet"));
        const auto oi=number(w[2]);const trapopts::Def* d=oi?trapopts::at(size_t(std::max<int64_t>(*oi,0))):trapopts::find(w[2]);
        if(!d||(oi&&*oi<0))return result(refuse("no such option"));
        std::string value;if(auto why=trapopts::valueText(w[3],value);!why.empty())return result(refuse(why));
        if(d->type==trapopts::Type::Name&&value.empty())return result(refuse("player name must not be empty"));
        const auto vi=number(value);
        if(w[3]=="-"||w[3]=="-1")value.clear();
        else if(vi&&d->type==trapopts::Type::Enum){value=optionValue(int64_t(trapopts::indexOf(d->name)),*vi);if(value.empty())return result(refuse(std::string(d->name)+": no value "+w[3]));}
        else if(vi&&d->type==trapopts::Type::Id){if(*vi<1||size_t(*vi)>draft_.paths.size())return result(refuse("there is no patrol route "+w[3]));value=draft_.paths[size_t(*vi-1)].id;}
        auto o=a->options;const std::string name=d->name;const bool route=name=="move.route"||name=="move.mode";
        auto drop=[&](const std::string& k){for(size_t i=0;i<o.set.size();++i)if(o.set[i].first==k){o.set.erase(o.set.begin()+long(i));return;}};
        if(value.empty()){drop(name);if(route){drop("move.route");drop("move.mode");}}   // a route and its mode go together
        else{if(auto why=trapopts::put(o,name,value);!why.empty())return result(refuse(why));
            if(name=="move.route")trapopts::put(o,"move.mode","route");
            if(name=="move.mode"&&value!="route")drop("move.route");}
        std::vector<std::string> paths;for(auto& p:draft_.paths)paths.push_back(p.id);
        if(auto why=trapopts::check(o,a->spawn,a->behaviour,&paths);!why.empty())return result(refuse(name=="move.mode"&&value=="route"?"choose the patrol route with move.route (it sets the mode)":why));
        remember();a->options=o;changed();
        const auto no=trapopts::unbuilt(o,a->spawn,a->behaviour);
        return result(done(id+": "+d->name+(value.empty()?" back to its default":"="+value)+(no.empty()?"":" ("+no+": the trap is refused when it fires)")));}
    if(v=="defeat"){   // defeat N: the finish needs trigger N's trap beaten (0: the last trap); again: no longer
        auto x=n(1);if(!x||*x<0||size_t(*x)>draft_.triggers.size()||draft_.triggers.empty())return result(refuse("there is no such trigger"));
        if(!managed_)return result(refuse("this job has its own stages: edit its objectives in the document"));
        size_t i=draft_.triggers.size();
        if(*x)i=size_t(*x-1);else for(size_t k=0;k<draft_.triggers.size();++k)for(auto& a:draft_.triggers[k].actions)if(a.kind==jobs::ActionKind::Spawn||a.kind==jobs::ActionKind::BossTrap||a.kind==jobs::ActionKind::Arena)i=k;
        bool trap=false;if(i<draft_.triggers.size())for(auto& a:draft_.triggers[i].actions)trap|=a.kind==jobs::ActionKind::Spawn||a.kind==jobs::ActionKind::Arena||(a.kind==jobs::ActionKind::BossTrap&&jobs::trapRuns(a.boss));
        if(!trap)return result(refuse("that trigger has no spawn, boss trap or arena"));
        const std::string id=draft_.triggers[i].id;auto& obj=draft_.stages[0].objectives;
        remember();
        for(size_t k=0;k<obj.size();++k)if(obj[k].kind==jobs::ObjectiveKind::Defeat&&obj[k].trigger==id){obj.erase(obj.begin()+long(k));changed();return result(done(id+": no longer needed to finish"));}
        if(obj.size()>=jobs::ObjectivesMax){undo_.pop_back();return result(refuse("at most 8 objectives"));}
        jobs::Objective o;o.kind=jobs::ObjectiveKind::Defeat;o.trigger=id;obj.push_back(o);changed();
        return result(done(id+": the finish needs its trap beaten"));}
    if(v=="pathmode"){auto x=n(1),m=n(2);if(!x||*x<1||size_t(*x)>draft_.paths.size())return result(refuse("there is no such patrol route"));
        if(!m||*m<0||*m>2)return result(refuse("the mode is 0 loop, 1 pingpong, 2 once"));
        remember();auto& p=draft_.paths[size_t(*x-1)];p.mode=jobs::PathMode(*m);changed();return result(done("patrol route "+p.id+": "+jobs::pathModeName(p.mode)));}
    if(v=="pathdel"){auto x=n(1);if(!x||*x<0||size_t(*x)>draft_.paths.size()||draft_.paths.empty())return result(refuse("there is no such patrol route"));
        const size_t i=*x?size_t(*x-1):draft_.paths.size()-1;const std::string id=draft_.paths[i].id;
        for(auto& g:draft_.triggers)for(auto& a:g.actions)if(a.options.get("move.route")==id)return result(refuse("trigger "+g.id+"'s spawn walks "+id+": change its move.route first"));
        remember();draft_.paths.erase(draft_.paths.begin()+long(i));changed();return result(done("patrol route "+id+" deleted"));}
    if(v=="trigdel"){auto x=n(1);if(!x||*x<0||size_t(*x)>draft_.triggers.size()||draft_.triggers.empty())return result(refuse("there is no such trigger"));
        const size_t i=*x?size_t(*x-1):draft_.triggers.size()-1;remember();const std::string id=draft_.triggers[i].id;
        draft_.triggers.erase(draft_.triggers.begin()+long(i));changed();return result(done("trigger "+id+" deleted"));}
    if(v=="trigwho"||v=="trigevery"||v=="trigwhen")return result(triggerEdit(v,w,h));
    if(v=="actadd"||v=="actdel"||v=="actwhere")return result(actionEdit(v,w,h));
    if(v=="stageadd"||v=="stagedel"||v=="stageany"||v=="finishhere")return result(stageEdit(v,w,h));
    if(v=="obj"||v=="objdel")return result(objectiveEdit(v,w));
    // ---- Rules ----
    if(v=="rule"){
        // rule ROW ON VALUE PENALTY: ON 0 off, 1 warn, 2 fail, 3 penalty
        auto r=n(1),on=n(2);if(!r||*r<0||*r>=int64_t(RuleRows)||!on||*on<0||*on>3)return result(refuse("rule ROW (0..6) ON (0 off, 1 warn, 2 fail, 3 penalty)"));
        const jobs::Rule rule=Rules[*r];
        jobs::Restriction x;x.rule=rule;
        if(rule==jobs::Rule::TimeLimit){auto s=n(3);if(*on&&(!s||*s<1||*s>int64_t(jobs::SecondsMax)))return result(refuse("a time limit is 1 to 43200 s"));x.seconds=s?unsigned(*s):0;}
        if(rule==jobs::Rule::MinCases){auto c=n(3);if(*on&&(!c||*c<1||*c>int64_t(jobs::CasesMax)))return result(refuse("at least 1 to 40 cases"));x.cases=c?unsigned(*c):0;}
        if(*on==3){auto p=n(4);if(!p||*p<1||*p>int64_t(jobs::PenaltyMax))return result(refuse("a penalty is 1 to 3600 s"));x.penalty=unsigned(*p);}
        remember();
        draft_.restrictions.erase(std::remove_if(draft_.restrictions.begin(),draft_.restrictions.end(),[&](const jobs::Restriction& o){return o.rule==rule;}),draft_.restrictions.end());
        if(*on){x.on=jobs::On(*on-1);draft_.restrictions.push_back(x);}
        changed();return result(done(std::string(jobs::ruleName(rule))+": "+RuleOn[*on]));}
    // ---- Dry run, share ----
    if(v=="dry"){
        if(recording_)return result(refuse("stop recording first"));
        if(!dryReady())return result(refuse("the draft has problems: "+errors_.front()));
        const std::string d=dryRunDocument();if(d.empty())return result(refuse("the draft could not be written"));
        dry_=true;hide();Result r=done("dry run: at the start it begins after a 5 s countdown",Effect::DryRun);r.text=d;return result(r);}
    if(v=="back"){if(!dry_)return result(refuse("no dry run"));dry_=false;dryFrom_.reset();dryOnly_.clear();shown_=true;return result(done("dry run stopped",Effect::Back));}
    if(v=="goto"){Result r=done("to the start",Effect::Goto);return result(r);}
    if(v=="save"||v=="publish"||v=="copy"){
#ifndef MUTANT_STRANDBOX_SAVE_INVALID
        if(!valid())return result(refuse("the draft has problems: "+errors_.front()));
#endif
        if(recording_)return result(refuse("stop recording first"));
        Result r;r.ok=true;
        if(v=="copy"){r.text=jobs::encodePaste(identified(draft_));r.effect=Effect::Copy;r.file="draft-"+slug(draft_.name)+".dsj1.txt";r.line="DSJ1 string copied ("+std::to_string(r.text.size())+" characters)";}
        else{r.text=document();r.file="draft-"+slug(draft_.name);r.effect=v=="save"?Effect::Save:Effect::Publish;r.line=v=="save"?"saved: jobs/"+r.file+".dsjob.json":"publishing "+draft_.name;r.draft=draftSerial_;}
        return result(r);}
    return result(refuse("unknown edit \""+v+"\""));
}
bool Editor::load(const std::string& text,std::string* why,bool draft){
    std::string t;for(char c:text)if(c!='\n'&&c!='\r')t+=c;
    std::optional<jobs::Job> j;std::string w;
    if(t.rfind("DSJ1-",0)==0||t.rfind("dsj1-",0)==0)j=jobs::decodePaste(t,&w);
    else if(t.rfind("DSR1-",0)==0||t.rfind("dsr1-",0)==0)j=jobs::importRoute(t,&w);
    else j=jobs::parse(text,&w,draft);   // draft: one that others build, ready or not
    if(!j){if(why)*why=w;return false;}
    if(recording_){recording_=false;raw_.clear();}
    placing_=false;corners_.clear();
    draft_=*j;undo_.clear();redo_.clear();selected_.clear();shownNow_.clear();dragging_=false;dry_=false;++draftSerial_;
    if(draft_.id.rfind("local-",0)==0)draft_.id.clear();
    // A document lists its modes in a fixed order (together, race, hostile). The draft's first is what its maker wants, as the finder reads it:
    // a job is a convoy unless he says otherwise, so one that can be a race was made as one (live pu4: a race opened again was a convoy).
    std::sort(draft_.modes.begin(),draft_.modes.end(),[](jobs::Mode a,jobs::Mode b){return a>b;});
    // Managed: one stage of the editor's own shape (reach every checkpoint in order, follow the line).
    managed_=draft_.stages.size()==1;
    if(managed_)for(auto& o:draft_.stages[0].objectives)managed_&=o.kind==jobs::ObjectiveKind::Collect||(o.kind==jobs::ObjectiveKind::Reach&&o.order&&!o.all)||o.kind==jobs::ObjectiveKind::Follow||o.kind==jobs::ObjectiveKind::Defeat||o.kind==jobs::ObjectiveKind::Points||o.kind==jobs::ObjectiveKind::Outlast||(o.kind==jobs::ObjectiveKind::Survive&&o.area.empty())
        ||(o.kind==jobs::ObjectiveKind::Deliver&&o.to=="finish"&&(o.all?jobs::givenOf(draft_):jobs::ownCargo(draft_))&&o.cases==std::min(o.all?jobs::givenOf(draft_):jobs::ownCargo(draft_),jobs::CasesMax));
    if(managed_&&draft_.finish)finishRadius_=draft_.finish->radius;
    active_=true;shown_=true;level_=0;page_=0;row_=0;changed();edits_=0;
    return true;
}
void Editor::published(const std::string& id,unsigned version,uint64_t draft){
    if(!active_)return;
#ifndef MUTANT_STRANDBOX_PUBLISH_ANY
    if(draft!=draftSerial_){note("published as "+id+" v"+std::to_string(version)+" (an earlier draft: this one keeps its id)");return;}
#else
    (void)draft;
#endif
    draft_.id=id;draft_.version=version;note("published as "+id+" v"+std::to_string(version));
}
void Editor::dryRunOver(const std::string& line){dryFrom_.reset();dryOnly_.clear();dry_=false;if(active_)shown_=true;level_=std::min(level_,1u);note("dry run: "+line);}
// ---- The telop ----------------------------------------------------------------------------------------------------
std::string Editor::rowLine(size_t page,size_t r) const {
    if(page>=rows_.size()||r>=rows_[page].size())return {};
    const Row& x=rows_[page][r];if(!x.notYet.empty())return {};
    std::string l="edit "+x.verb;
    if(x.verb=="open"&&x.params.size()==1){const int64_t i=x.params[0].value;
        if(i<1||size_t(i)>drafts_.size())return {};return l+" "+drafts_[size_t(i-1)];}
    if(x.verb=="story"&&x.params.size()==1){const int64_t i=x.params[0].value;const auto& e=storyEntries();
        if(i<1||size_t(i)>e.size())return {};return l+" "+e[size_t(i-1)].id;}
    if(x.verb=="obj reach"&&x.params.size()==5){   // the picker's checkpoints FROM to TO, as a list
        const int64_t from=x.params[3].value,to=x.params[4].value;if(to<from)return {};
        for(size_t k=0;k<3;++k)l+=" "+std::to_string(x.params[k].value);
        for(int64_t c=from;c<=to;++c)l+=" "+std::to_string(c);return l;}
    if(x.verb.rfind("rule ",0)==0){   // the value slot is unused for most rules
        for(auto& p:x.params)l+=" "+std::to_string(p.value);return l;}
    // A trap "here" puts AT 0 last; "at a checkpoint" has it as its last picker.
    for(auto& p:x.params)l+=" "+std::to_string(std::clamp(p.value,p.min,p.max));
    if(((x.verb=="boss"||x.verb=="mule")&&x.params.size()==4)||(x.verb=="spawn"&&x.params.size()==7))l+=" 0";
    return l;
}
void Editor::post(size_t page,size_t r){
    std::string l=rowLine(page,r);
    if(l.empty()){++refused_;note("refused: "+(rows_[page][r].notYet.empty()?std::string("these values make no edit"):rows_[page][r].notYet));return;}
    if(rows_[page][r].text){if(typed_.empty()){note("refused: type the text first");++refused_;return;}l+=" "+typed_;}
    if(!post_||!post_(l)){++refused_;note("refused: the command queue is full");}
}
void Editor::key(Key k,const Here& h,uint64_t now){
    (void)h;(void)now;
    if(!shown_)return;
    auto& rows=rows_[page_];
    auto wrap=[](size_t& at,size_t n,long d){if(!n)return;at=size_t((long(at)+d%long(n)+long(n))%long(n));};
    if(level_==0){
        if(k==Key::Up)wrap(page_,PageCount,-1);
        else if(k==Key::Down)wrap(page_,PageCount,1);
        else if(k==Key::Right||k==Key::Enter){level_=1;row_=0;}
        else if(k==Key::Back||k==Key::Left)hide();
        return;}
    if(level_==1){
        if(k==Key::Up)wrap(row_,rows.size(),-1);
        else if(k==Key::Down)wrap(row_,rows.size(),1);
        else if(k==Key::PageUp)row_=row_>=RowsShown?row_-RowsShown:0;
        else if(k==Key::PageDown)row_=rows.empty()?0:std::min(rows.size()-1,row_+RowsShown);
        else if(k==Key::Back||k==Key::Left)level_=0;
        else if((k==Key::Enter||k==Key::Right)&&row_<rows.size()){
            const Row& x=rows[row_];
            if(!x.notYet.empty()){++refused_;note("not available: "+x.notYet);return;}
            if(!x.params.empty()){level_=2;param_=0;}
            else if(x.text){level_=3;typed_.clear();}
            else post(page_,row_);}
        return;}
    if(row_>=rows.size()){level_=1;return;}
    Row& x=rows[row_];
    if(level_==3){
        if(k==Key::Enter){post(page_,row_);typed_.clear();level_=1;}
        else if(k==Key::Back)level_=1;
        else if(k==Key::Erase&&!typed_.empty())typed_=unicode::cut(typed_,typed_.size()-1);
        return;}
    if(x.params.empty()){level_=1;return;}
    if(param_>=x.params.size())param_=0;
    Param& p=x.params[param_];
    if(k==Key::Up)wrap(param_,x.params.size(),-1);
    else if(k==Key::Down)wrap(param_,x.params.size(),1);
    else if(k==Key::Left||k==Key::Right||k==Key::PageUp||k==Key::PageDown){
        const int64_t step=(k==Key::PageUp||k==Key::PageDown?10:1)*p.step,sign=(k==Key::Left||k==Key::PageUp)?-1:1;
        p.value=std::clamp<int64_t>(p.value+sign*step,p.min,p.max);}
    else if(k==Key::Back)level_=1;
    else if(k==Key::Enter){if(x.text){level_=3;typed_.clear();}else{post(page_,row_);level_=1;}}
}
void Editor::type(char32_t c){
    if(level_!=3||!shown_||page_>=rows_.size()||row_>=rows_[page_].size())return;
    if(unicode::shows(c)&&unicode::characters(typed_)<rows_[page_][row_].textMax)unicode::append(typed_,c);
}
std::string Editor::title() const {
    std::string t="Strandbox";
    if(level_>0)t+=std::string(": ")+PageNames[page_];
    return t;
}
std::string Editor::status() const {
    const auto& j=draft_;std::string s=j.name+" | ";
    {std::string m;for(auto x:j.modes)m+=(m.empty()?"":", ")+std::string(x==jobs::Mode::Coop?"convoy":x==jobs::Mode::Race?"race":"hostile");s+=m;}
    s+=" "+std::to_string(j.teamMin)+"-"+std::to_string(j.teamMax);
    s+=" | "+std::to_string(j.checkpoints.size())+" cp, "+std::to_string(j.areas.size())+" areas, "+std::to_string(j.triggers.size())+" triggers";
    if(recording_)s+=" | recording "+metres(recorded());
    else if(j.line)s+=" | line "+metres(route::length(j.line->decoded));
    s+=std::string(" | tier ")+jobs::tierName(jobs::tier(j));
    if(j.story)s+=" | story "+j.contentRef.entry;
    else if(!managed_)s+=" | its own stages";
    if(placing_)s+=" | polygon "+std::to_string(corners_.size())+" corners";
    return s;
}
std::string Editor::body(const Here& h) const {
    std::string b;
    auto away=[&](const jobs::Point& p){return h.known?" "+metres(route::ground(p,h.at)):std::string();};
    if(level_==0){
        for(size_t i=0;i<PageCount;++i){b+=i==page_?"> ":"   ";b+=PageNames[i];b+="\n";}
        b+="Enter: open   Esc: hide (F7 shows it again)\n";
    }else{
        const auto& rows=rows_[page_];
        const size_t first=row_>=RowsShown?row_-row_%RowsShown:0;
        for(size_t i=first;i<rows.size()&&i<first+RowsShown;++i){
            const Row& x=rows[i];b+=i==row_?"> ":"   ";b+=x.name;
            if(!x.notYet.empty())b+="  (not available)";
            if(x.verb=="name")b+=": "+draft_.name;
            b+="\n";
            if(i==row_&&level_>=2)for(size_t k=0;k<x.params.size();++k){const Param& p=x.params[k];
                if(p.max==p.min&&p.max==0)continue;
                b+=k==param_&&level_==2?"      > ":"        ";b+=p.name+": < "+std::to_string(p.value)+" >";
                if(p.name=="boss"){b+=std::string(" ")+bossName(unsigned(p.value));if(!bossUnavailable(unsigned(p.value)).empty())b+=" (not available)";}
                else if(p.name=="kind"){b+=std::string(" ")+spawnName(size_t(p.value));const auto no=spawnUnavailable(size_t(p.value));
                    if(!no.empty())b+=" (not available: "+no+")";else if(const auto* k=spawnkinds::at(size_t(p.value)))b+=std::string(": ")+k->what;}
                else if(p.name=="behaviour")b+=std::string(" ")+spawnkinds::behaviourName(spawnkinds::Behaviour(std::clamp<int64_t>(p.value,0,2)));
                else if(p.name=="when")b+=std::string(" ")+onName(unsigned(p.value));
                else if(p.name=="option"&&x.verb=="spawnopt"){if(const auto* d=trapopts::at(size_t(std::max<int64_t>(p.value,0))))b+=std::string(" ")+d->name+": "+d->what;}
                else if(p.name=="value"&&x.verb=="spawnopt"&&x.params.size()==3){const auto v=optionValue(x.params[1].value,p.value);
                    b+=p.value<0?" (its default)":v.empty()?" (not a value of this option)":" "+v;}
                else if(p.name=="mode"&&x.verb=="pathmode")b+=std::string(" ")+jobs::pathModeName(jobs::PathMode(std::clamp<int64_t>(p.value,0,2)));
                else if(p.name=="who")b+=std::string(" ")+whoName(unsigned(std::clamp<int64_t>(p.value,0,3)));
                else if(p.name=="where")b+=std::string(" ")+whereName(unsigned(std::clamp<int64_t>(p.value,0,2)));
                else if(p.name=="replay"){b+=" "+arenaName(unsigned(p.value));const auto no=arenaUnavailable(unsigned(p.value));if(!no.empty())b+=" (not available: "+no+")";}
                else if(p.name=="entry"){const auto& e=storyEntries();
                    if(p.value>=1&&size_t(p.value)<=e.size()){const auto& y=e[size_t(p.value-1)];b+=" "+y.name+(y.verified?std::string():" (not available: "+y.why+")");}}
                else if(p.name=="on")b+=std::string(" ")+RuleOn[std::clamp<int64_t>(p.value,0,3)];
                else if(p.name=="modes")b+=p.value==0?" convoy":p.value==1?" race":p.value==2?" both":p.value==3?" race, hostile":" all three";
                else if(p.name=="draft")b+=p.value>=1&&size_t(p.value)<=drafts_.size()?" "+drafts_[size_t(p.value-1)]:" (none saved)";
                b+="\n";}
            if(i==row_&&level_==3)b+="      text: "+typed_+"_\n";}
        // What the page holds.
        const auto& j=draft_;
        switch(Page(page_)){
        case Page::Job:b+="id "+(j.id.empty()?std::string("not published"):j.id+" v"+std::to_string(j.version))+(j.text.empty()?"":" | "+j.text.substr(0,60))+"\n";break;
        case Page::Line:
            if(!j.paths.empty()){b+=std::to_string(j.paths.size())+" patrol routes";for(auto& p:j.paths)b+=" | "+p.id+" "+metres(route::length(p.decoded))+" "+jobs::pathModeName(p.mode);b+="\n";}
            if(recording_&&recordingPath_)b+="Recording a patrol route: "+metres(recorded())+", "+std::to_string(raw_.size())+" samples\n";
            else if(recording_)b+="Recording: "+metres(recorded())+", "+std::to_string(raw_.size())+" samples\n";
            else if(j.line)b+="Line "+metres(route::length(j.line->decoded))+", "+std::to_string(j.line->decoded.size())+" points, "+std::to_string(j.line->width)+" m wide, "+(j.line->mustFollow?"must follow":"a guide")+", grace "+std::to_string(j.line->grace)+" s\n";
            else b+="No line yet\n";
            break;
        case Page::Points:{b+="Start r"+std::to_string(j.start.radius)+away(j.start.at);
            for(size_t i=0;i<j.checkpoints.size()&&i<3;++i)b+=" | "+std::to_string(i+1)+" "+j.checkpoints[i].name+away(j.checkpoints[i].at);
            if(j.checkpoints.size()>3)b+=" | ...";b+="\n";break;}
        case Page::Areas:{b+=std::to_string(j.areas.size())+" areas";
            for(size_t i=0;i<j.areas.size()&&i<3;++i){const auto& a=j.areas[i];b+=" | "+std::to_string(i+1)+" "+a.id;
                if(a.circle)b+=" r"+std::to_string(a.radius)+away(a.at);
                else b+=" polygon "+std::to_string(a.corners.size())+" corners"+(a.band?", y "+number1(a.low)+" to "+number1(a.high):std::string());}
            b+="\n";
            if(placing_)b+="Placing a polygon: "+std::to_string(corners_.size())+" corners so far (3 to 32), then close it\n";
            break;}
        case Page::Traps:case Page::Triggers:{
            b+=std::to_string(j.triggers.size())+" triggers";
            for(size_t i=j.triggers.size()>3?j.triggers.size()-3:0;i<j.triggers.size();++i){auto& t=j.triggers[i];b+=" | "+std::to_string(i+1)+" "+t.id+" "+(t.when.ref.empty()?"":t.when.ref+" ")+jobs::actionName(t.actions.front().kind);
                if(t.actions.size()>1)b+=" +"+std::to_string(t.actions.size()-1);
                if(t.who!=jobs::Who::First)b+=std::string(" ")+whoName(unsigned(t.who));
                if(!t.once)b+=" every "+std::to_string(t.every)+"s";}
            b+="\n";break;}
        case Page::Rules:{b+="Hostile race: shove "+std::string(!j.pvp||j.pvp->shove?"on":"off")+", battery drain "+(j.pvp&&j.pvp->battery?"on":"off")+", never between friends\n";std::string r;for(auto& x:j.restrictions){if(!r.empty())r+=", ";r+=std::string(jobs::ruleName(x.rule))+" "+RuleOn[size_t(x.on)+1];}
            b+=(r.empty()?std::string("No rules"):r)+"\n";break;}
        case Page::Stages:{b+=std::to_string(j.stages.size())+" stages"+(managed_?" (Strandbox's own)":" (yours)");
            for(size_t i=0;i<j.stages.size()&&i<3;++i)b+=" | "+std::to_string(i+1)+" "+j.stages[i].id+" "+std::to_string(j.stages[i].objectives.size())+" objectives"+(j.stages[i].any?", any":"");
            b+="\n";break;}
        case Page::Actions:{b+="Actions of the last triggers";
            for(size_t i=j.triggers.size()>3?j.triggers.size()-3:0;i<j.triggers.size();++i){auto& t=j.triggers[i];b+=" | "+std::to_string(i+1)+" "+t.id+":";
                for(size_t k=0;k<t.actions.size();++k)b+=std::string(k?",":"")+" "+jobs::actionName(t.actions[k].kind);}
            b+="\n";break;}
        case Page::Story:b+=j.story?"A story job: "+j.contentRef.entry+"\n":std::string("The game's own content as a job; the entry replaces the draft\n");break;
        case Page::DryRun:b+=dry_?"A dry run is under way\n":"Runs the draft alone: at the start, a 5 s countdown\n";break;
        case Page::Share:b+=std::string(valid()?"Ready to save, copy and publish":"Fix the problems below first")+"\n";break;}
    }
    b+=status()+"\n";
    for(size_t i=0;i<errors_.size()&&i<ErrorsShown;++i)b+="! "+errors_[i]+"\n";
    const size_t n=std::min(LogShown,log_.size());
    for(size_t i=log_.size()-n;i<log_.size();++i)b+=log_[i]+"\n";
    while(!b.empty()&&b.back()=='\n')b.pop_back();
    return b;
}
std::vector<Mark> Editor::marks(const Here& h) const {
    std::vector<Mark> v;if(!active_)return v;
    v.push_back({draft_.start.at,"Start"});
    if(draft_.finish)v.push_back({draft_.finish->at,"Finish"});
    for(auto& c:draft_.checkpoints)v.push_back({c.at,c.name.empty()?c.id:c.name});
    for(auto& a:draft_.areas){
        if(a.circle)v.push_back({a.at,"Area "+a.id});
        else for(size_t k=0;k<a.corners.size();++k){jobs::Point p;p.x=a.corners[k][0];p.z=a.corners[k][1];p.y=a.band?(a.low+a.high)/2:h.known?h.at.y:draft_.start.at.y;
            v.push_back({p,a.id+" corner "+std::to_string(k+1)});}}
    for(size_t k=0;k<corners_.size();++k){jobs::Point p;p.x=corners_[k][0];p.z=corners_[k][1];p.y=h.known?h.at.y:draft_.start.at.y;v.push_back({p,"Corner "+std::to_string(k+1)});}
    for(auto& t:draft_.triggers)for(auto& a:t.actions)if(a.kind==jobs::ActionKind::BossTrap||a.kind==jobs::ActionKind::MuleTrap||a.kind==jobs::ActionKind::Spawn)v.push_back({a.at,"Trap "+t.id});
    for(auto& p:draft_.paths)if(!p.decoded.empty())v.push_back({p.decoded.front(),"Route "+p.id});
    for(auto& o:draft_.objects)if(const auto* c=vehiclekinds::find(o.vehicle))v.push_back({o.spawn.at,o.name.empty()?c->title:o.name});
    for(auto& o:draft_.objects)if(const auto* c=cargokinds::find(o.cargo))v.push_back({o.spawn.at,o.name.empty()?c->title:o.name});
    if(recording_&&!raw_.empty())v.push_back({raw_.back(),"Recording"});
    if(h.known)std::stable_sort(v.begin(),v.end(),[&](const Mark& a,const Mark& b){return route::ground(a.at,h.at)<route::ground(b.at,h.at);});
    if(v.size()>MarksMax)v.resize(MarksMax);
    return v;
}
}
