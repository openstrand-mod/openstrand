#include "jobs.h"
#include "../common/factions.h"
#include "../common/characters.h"
#include "image.h"
#include "../world/json.h"
#include "../vendor/monocypher/monocypher-ed25519.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
namespace mod::jobs {
namespace {
struct Bad : std::runtime_error { using std::runtime_error::runtime_error; };
[[noreturn]] void bad(const std::string& why){throw Bad(why);}
const char* const ModeNames[]={"","coop","race","hostile"};
const char* const WhoNames[]={"first","each","all","team"};
const char* const OnNames[]={"warn","fail","penalty"};
const char* const WhereNames[]={"self","team","one"};
const char* const BossNames[]={"catcher","octopus","quad","whale","titan","higgs","cliff"};
const char* const Phase2Rules[]={"vehicle","cargo_damage","max_weight","min_weight","no_structures","equipment","night","timefall"};
const char* const Phase2Actions[]={"spawn_mules","bt_area","spawn_boss","spawn_vehicle","weather","time"};
using V=json::Value;

// ---- Reading --------------------------------------------------------------------------------------------------------
void only(const V& o,const std::string& where,std::initializer_list<const char*> keys){
    if(!o.isObject())bad(where+" must be an object");
    for(auto& m:o.members()){
        bool known=false;for(auto k:keys)if(m.first==k)known=true;
        if(!known)bad(where+": unknown field \""+m.first+"\"");
        for(auto& n:o.members())if(&n!=&m&&n.first==m.first)bad(where+": \""+m.first+"\" twice");}
}
bool number(const V& v){return v.kind()==V::Int||v.kind()==V::Real;}
unsigned whole(const V& v,const std::string& what,unsigned lo,unsigned hi){
    if(!number(v))bad(what+" must be a whole number");
    double d=v.real();
    if(v.kind()==V::Real&&(!std::isfinite(d)||d!=std::floor(d)))bad(what+" must be a whole number");
    if(d<lo||d>hi)bad(what+" must be "+std::to_string(lo)+" to "+std::to_string(hi));
    return unsigned(d);
}
unsigned whole(const V& o,const char* k,const std::string& where,unsigned lo,unsigned hi,unsigned d){
    if(!o.has(k)){return d;}return whole(o.get(k),where+"."+k,lo,hi);}
int signedWhole(const V& o,const char* k,const std::string& where,int lo,int hi){   // 0 when it is not there
    if(!o.has(k))return 0;
    const V& v=o.get(k);const double d=number(v)?v.real():0.5;if(!std::isfinite(d)||d!=std::floor(d)||d<lo||d>hi)bad(where+"."+k+" must be a whole number from "+std::to_string(lo)+" to "+std::to_string(hi));
    return int(d);}
bool flag(const V& o,const char* k,const std::string& where,bool d){
    if(!o.has(k)){return d;}const V& v=o.get(k);if(v.kind()!=V::Bool)bad(where+"."+k+" must be true or false");return v.boolean();}
double coordinate(const V& v,const std::string& what){
    if(!number(v))bad(what+" must be a number");
    double d=v.real();if(!std::isfinite(d)||std::fabs(d)>WorldMax)bad(what+" is outside the world (200 km)");
    double q=std::round(d/Quantum)*Quantum;return q==0?0:q;
}
Point point(const V& v,const std::string& what){
    if(!v.isArray()||v.items().size()!=3)bad(what+" must be [x, y, z]");
    return {coordinate(v.items()[0],what),coordinate(v.items()[1],what),coordinate(v.items()[2],what)};
}
std::string text(const V& v,const std::string& what,size_t most,bool empty){
    if(!v.isString())bad(what+" must be text");
    if(!route::nameText(v.string(),most,empty))bad(what+" must be "+(empty?"0":"1")+" to "+std::to_string(most)+" characters that show, no space at either end");
    return v.string();
}
std::string text(const V& o,const char* k,const std::string& where,size_t most,bool empty,const std::string& d){
    if(!o.has(k)){return d;}return text(o.get(k),where+"."+k,most,empty);}
bool idText(const std::string& s){
    if(s.empty()||s.size()>IdMax)return false;
    for(char c:s)if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return false;
    return true;
}
std::string ident(const V& v,const std::string& what){
    if(!v.isString()||!idText(v.string()))bad(what+" must be an id: 1 to 16 of a-z, 0-9, _ and -");
    return v.string();
}
template<size_t N> int pick(const V& v,const std::string& what,const char* const (&names)[N],int from=0){
    if(v.isString())for(size_t i=size_t(from);i<N;++i)if(v.string()==names[i])return int(i);
    std::string list;for(size_t i=size_t(from);i<N;++i){if(!list.empty())list+=", ";list+=names[i];}
    bad(what+" must be one of "+list);
}
bool jobId(const std::string& s){
    if(s.size()==14&&s.compare(0,6,"local-")==0){for(size_t i=6;i<14;++i)if(!std::isxdigit(static_cast<unsigned char>(s[i]))||std::isupper(static_cast<unsigned char>(s[i])))return false;return true;}
    if(s.size()!=12)return false;
    for(char c:s)if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')))return false;
    return true;
}
Author author(const V& v,const std::string& where){
    only(v,where,{"key","name"});
    if(!v.has("key")||!v.has("name"))bad(where+" needs key and name");
    return {text(v.get("key"),where+".key",AuthorKeyMax,false),text(v.get("name"),where+".name",route::AuthorMax,false)};
}
Objective objective(const V& v,const std::string& w){
    if(!v.isObject()||v.members().empty())bad(w+" must be an objective");
    const std::string& k=v.members()[0].first;Objective o;
    for(auto p:{"content","custom"})if(v.has(p))bad(w+": \""+p+"\" objectives are not in format 1");
    if(v.has("reach")){
        only(v,w,{"reach","order","by"});o.kind=ObjectiveKind::Reach;
        const V& l=v.get("reach");if(!l.isArray()||l.items().empty()||l.items().size()>CheckpointsMax)bad(w+".reach must list 1 to 200 checkpoints");
        for(auto& c:l.items())o.checkpoints.push_back(ident(c,w+".reach"));
        o.order=flag(v,"order",w,true);
        if(v.has("by")){const V& b=v.get("by");if(!b.isString()||(b.string()!="any"&&b.string()!="all"))bad(w+".by must be any or all");o.all=b.string()=="all";}
    }else if(v.has("follow")){
        only(v,w,{"follow"});o.kind=ObjectiveKind::Follow;if(!(v.get("follow").kind()==V::Bool&&v.get("follow").boolean()))bad(w+".follow must be true");
    }else if(v.has("deliver")){
        only(v,w,{"deliver"});o.kind=ObjectiveKind::Deliver;const V& d=v.get("deliver");only(d,w+".deliver",{"cases","to","each","condition"});o.all=flag(d,"each",w+".deliver",false);o.care=whole(d,"condition",w+".deliver",0,100,0);
        if(!d.has("cases"))bad(w+".deliver needs cases");
        o.cases=whole(d.get("cases"),w+".deliver.cases",1,CasesMax);
        o.to=d.has("to")?(d.get("to").isString()&&d.get("to").string()=="finish"?std::string("finish"):ident(d.get("to"),w+".deliver.to")):"finish";
    }else if(v.has("defeat")){
        only(v,w,{"defeat"});o.kind=ObjectiveKind::Defeat;o.trigger=ident(v.get("defeat"),w+".defeat");
    }else if(v.has("survive")){
        only(v,w,{"survive"});o.kind=ObjectiveKind::Survive;const V& d=v.get("survive");only(d,w+".survive",{"seconds","in"});
        if(!d.has("seconds"))bad(w+".survive needs seconds");
        o.seconds=whole(d.get("seconds"),w+".survive.seconds",1,SecondsMax);
        if(d.has("in")&&!d.get("in").isNull())o.area=ident(d.get("in"),w+".survive.in");
    }else if(v.has("story")){
        only(v,w,{"story"});o.kind=ObjectiveKind::Story;if(!(v.get("story").kind()==V::Bool&&v.get("story").boolean()))bad(w+".story must be true");
    }else if(v.has("hold")){
        only(v,w,{"hold"});o.kind=ObjectiveKind::Hold;const V& d=v.get("hold");only(d,w+".hold",{"area","players","seconds"});
        if(!d.has("area")||!d.has("seconds"))bad(w+".hold needs area and seconds");
        o.area=ident(d.get("area"),w+".hold.area");o.players=whole(d,"players",w+".hold",1,TeamMax,1);o.seconds=whole(d.get("seconds"),w+".hold.seconds",1,SecondsMax);
    }else if(v.has("points")){
        only(v,w,{"points"});o.kind=ObjectiveKind::Points;const V& d=v.get("points");only(d,w+".points",{"to","seconds","teams","factions","back","crate","catch","hide","lead"});
        if(!d.has("to"))bad(w+".points needs to");
        o.cases=whole(d.get("to"),w+".points.to",PointsMin,PointsLimit);o.sides=whole(d,"teams",w+".points",0,SidesMax,0);if(o.sides==1)bad(w+".points.teams must be 0 or 2 to 4");o.factions=flag(d,"factions",w+".points",false);if(o.factions&&o.sides!=factions::Count)bad(w+".points.factions needs teams 3");o.seconds=whole(d,"seconds",w+".points",0,SecondsMax,0);o.back=whole(d,"back",w+".points",0,BackMax,BackDefault);
        if(d.has("crate")&&!(number(d.get("crate"))&&d.get("crate").real()==0))o.crate=whole(d.get("crate"),w+".points.crate",raid::PointsLeast,raid::PointsMost);
        if(o.crate&&!o.sides)bad(w+".points.crate needs teams");
        if(d.has("catch")&&!d.get("catch").isNull()){const V& c=d.get("catch");if(!c.isString()||!chase::find(c.string()))bad(w+".points.catch is tag or spread");o.chase=c.string();if(o.sides)bad(w+".points.catch goes without teams");if(o.seconds<chase::SecondsLeast)bad(w+".points.catch needs seconds, 30 or more");}
        o.hide=flag(d,"hide",w+".points",false);if(o.chase.empty()&&(o.hide||d.has("lead")))bad(w+".points: hide and lead go with catch");if(!o.chase.empty())o.lead=whole(d,"lead",w+".points",0,chase::LeadMax,o.hide?chase::HideDefault:chase::LeadDefault);
    }else if(v.has("bring")){
        only(v,w,{"bring","to"});o.kind=ObjectiveKind::Bring;o.to=ident(v.get("bring"),w+".bring");o.area="finish";
        if(v.has("to")){const V& t=v.get("to");o.area=t.isString()&&t.string()=="finish"?std::string("finish"):ident(t,w+".to");}
    }else if(v.has("escort")){
        only(v,w,{"escort"});o.kind=ObjectiveKind::Escort;o.to=ident(v.get("escort"),w+".escort");
    }else if(v.has("talk")){
        only(v,w,{"talk"});o.kind=ObjectiveKind::Talk;o.to=ident(v.get("talk"),w+".talk");
    }else if(v.has("outlast")){
        only(v,w,{"outlast"});o.kind=ObjectiveKind::Outlast;if(!(v.get("outlast").kind()==V::Bool&&v.get("outlast").boolean()))bad(w+".outlast must be true");
    }else if(v.has("collect")){   // so many crystals of a colour, or all of them
        only(v,w,{"collect","count"});o.kind=ObjectiveKind::Collect;o.to=ident(v.get("collect"),w+".collect");if(o.to!=pickkinds::Any&&pickkinds::tint(o.to)<0)bad(w+".collect: a colour of crystals, or any");o.cases=whole(v,"count",w,0,PointsLimit,0);
    }else bad(w+": unknown objective \""+k+"\"");
    return o;
}
When when(const V& v,const std::string& w){
    if(!v.isObject()||v.members().empty())bad(w+" must be a condition");
    When c;
    if(v.has("enter")||v.has("leave")){only(v,w,{"enter","leave"});if(v.members().size()!=1)bad(w+": one condition");
        c.kind=v.has("enter")?WhenKind::Enter:WhenKind::Leave;c.ref=ident(v.has("enter")?v.get("enter"):v.get("leave"),w);}
    else if(v.has("checkpoint")){only(v,w,{"checkpoint"});c.kind=WhenKind::Checkpoint;c.ref=ident(v.get("checkpoint"),w+".checkpoint");}
    else if(v.has("stage")){only(v,w,{"stage","at"});c.ref=ident(v.get("stage"),w+".stage");c.kind=WhenKind::StageStart;
        if(v.has("at")){const V& a=v.get("at");if(!a.isString()||(a.string()!="start"&&a.string()!="end"))bad(w+".at must be start or end");if(a.string()=="end")c.kind=WhenKind::StageEnd;}}
    else if(v.has("after")){only(v,w,{"after","since"});c.kind=WhenKind::After;c.seconds=whole(v.get("after"),w+".after",0,SecondsMax);
        if(v.has("since")){const V& a=v.get("since");if(!a.isString()||(a.string()!="start"&&a.string()!="stage"))bad(w+".since must be start or stage");c.sinceStage=a.string()=="stage";}}
    else if(v.has("down")||v.has("caught")){only(v,w,{"down","caught"});if(v.members().size()!=1)bad(w+": one condition");
        const V& b=v.members()[0].second;if(!(b.kind()==V::Bool&&b.boolean()))bad(w+": must be true");c.kind=v.has("down")?WhenKind::Down:WhenKind::Caught;}
    else if(v.has("cases_below")){only(v,w,{"cases_below"});c.kind=WhenKind::CasesBelow;c.cases=whole(v.get("cases_below"),w+".cases_below",1,CasesMax);}
    else if(v.has("cleared")){only(v,w,{"cleared","beaten"});c.kind=WhenKind::Cleared;c.ref=ident(v.get("cleared"),w+".cleared");if(v.has("beaten"))c.beaten=whole(v.get("beaten"),w+".beaten",1,spawnkinds::CountMax);}
    else if(v.has("near")){only(v,w,{"near"});c.kind=WhenKind::Near;c.metres=whole(v.get("near"),w+".near",NearMin,NearMax);}
    else if(v.has("talk")){only(v,w,{"talk","answer"});c.kind=WhenKind::Talk;c.ref=ident(v.get("talk"),w+".talk");if(v.has("answer"))c.answer=whole(v.get("answer"),w+".answer",1,unsigned(personkinds::AnswersMax));}
    else if(v.has("arrived")){only(v,w,{"arrived"});c.kind=WhenKind::Arrived;c.ref=ident(v.get("arrived"),w+".arrived");}
    else if(v.has("picked")){only(v,w,{"picked"});c.kind=WhenKind::Picked;c.ref=ident(v.get("picked"),w+".picked");}
    else if(v.has("crystals")){only(v,w,{"crystals","count"});c.kind=WhenKind::Crystals;c.ref=ident(v.get("crystals"),w+".crystals");if(c.ref!=pickkinds::Any&&pickkinds::tint(c.ref)<0)bad(w+".crystals: a colour of crystals, or any");c.cases=whole(v,"count",w,0,PointsLimit,0);}
    else if(v.has("damage_above"))bad(w+": damage_above is not checkable in this build");
    else bad(w+": unknown condition \""+v.members()[0].first+"\"");
    return c;
}
// A spawn's `options` (format 3, trapopts.h): each option once, a group's members in its object; values by the option's
// type. Kind and behaviour are checked by the caller.
trapopts::Options options(const V& o,const std::string& at){
    if(!o.isObject())bad(at+" must be an object");
    trapopts::Options out;std::set<std::string> seen;
    auto one=[&](const std::string& name,const V& x){
        const auto* d=trapopts::find(name);if(!d)bad(at+": unknown option \""+name+"\"");
        if(!seen.insert(name).second)bad(at+": \""+name+"\" twice");
        std::string text;
        if(d->type==trapopts::Type::Int){if(!number(x)||(x.kind()==V::Real&&x.real()!=std::floor(x.real())))bad(at+"."+name+" must be a whole number");
            const double r=x.real();if(r<d->lo||r>d->hi)bad(at+"."+name+" must be "+std::to_string(d->lo)+" to "+std::to_string(d->hi));text=std::to_string(long(r));}
        else if(d->type==trapopts::Type::Bool){if(x.kind()!=V::Bool)bad(at+"."+name+" must be true or false");text=x.boolean()?"true":"false";}
        else{if(!x.isString())bad(at+"."+name+" must be text");text=x.string();}
        if(auto why=trapopts::put(out,name,text);!why.empty())bad(at+": "+why);};
    for(auto& m:o.members()){
        if(trapopts::group(m.first)){if(!m.second.isObject())bad(at+"."+m.first+" must be an object");
            std::set<std::string> inner;
            for(auto& x:m.second.members()){if(!inner.insert(x.first).second)bad(at+"."+m.first+": \""+x.first+"\" twice");one(m.first+"."+x.first,x.second);}}
        else one(m.first,m.second);}
    return out;
}
// What an object (or an old spawn action) places; `what`: the field with its kind ("asset", "kind").
Action spawnOf(const V& p,const std::string& at,const char* what){
    if(!p.has(what)||!p.has("count")||!p.has("at"))bad(at+" needs "+what+", count and at");
    Action a;a.kind=ActionKind::Spawn;
    const V& k=p.get(what);if(!k.isString())bad(at+"."+what+" must be text");
    const auto* info=spawnkinds::find(k.string());if(!info)bad(at+"."+what+" \""+k.string()+"\" is not a spawn kind");
        // At most the kind's own ceiling alive at once (spawnkinds.h limit: a ghost 1, gazers 256, a soldier kind 8192).
#ifndef MUTANT_JOB_SPAWN_LIMIT
        const unsigned most=std::min(spawnkinds::CountMax,info->limit);
#else
        const unsigned most=spawnkinds::CountMax;
#endif
        a.spawn=info->name;a.count=whole(p.get("count"),at+".count",1,most);a.at=point(p.get("at"),at+".at");
        if(p.has("behaviour")){const V& b=p.get("behaviour");if(!b.isString()||!spawnkinds::behaviourNamed(b.string(),a.behaviour))bad(at+".behaviour must be hold, roam or toward");}
#ifndef MUTANT_JOB_SPAWN_BEHAVIOUR
        if(!spawnkinds::allows(*info,a.behaviour))bad(at+": "+a.spawn+" cannot "+spawnkinds::behaviourName(a.behaviour));
#endif
        a.spread=whole(p,"spread",at,0,unsigned(spawnkinds::SpreadMax),unsigned(info->spread));
        if(a.spawn=="btarea"&&a.spread<10)bad(at+".spread is a BT area's radius: 10 to 500");
        if(p.has("options")){a.options=options(p.get("options"),at+".options");
            if(auto why=trapopts::check(a.options,a.spawn,a.behaviour);!why.empty())bad(at+".options: "+why);}
    return a;
}
// How somebody walks (walkkinds.h).
walkkinds::Walks walksOf(const V& v,const std::string& at){
    only(v,at,{"as","within","path","pace","wait","told","answer","guides"});walkkinds::Walks g;if(!v.has("as")||!v.get("as").isString())bad(at+" needs as");
    g.as=v.get("as").string();if(walkkinds::kind(g.as)<0)bad(at+".as: this build knows no \""+g.as+"\"");const bool about=g.as=="about",route=g.as=="route",along=g.as=="along";
    if(v.has("within")&&!about)bad(at+".within is for whoever walks about");
    if((v.has("path")||v.has("wait"))&&!route)bad(at+": path and wait are for whoever walks a route");
    if((v.has("pace")||v.has("told"))&&along)bad(at+": whoever comes along goes as quick as you, once they were heard out");
    g.within=whole(v,"within",at,walkkinds::WithinMin,walkkinds::WithinMax,walkkinds::WithinDefault);if(route){if(!v.has("path"))bad(at+" needs the path of the route");g.path=ident(v.get("path"),at+".path");}
    if(v.has("pace")){const V& p=v.get("pace");if(!p.isString()||walkkinds::pace(p.string())<0)bad(at+".pace is walk, hurry or run");g.pace=p.string();}
    g.wait=whole(v,"wait",at,0,walkkinds::WaitMax,0);g.told=flag(v,"told",at,false);g.answer=whole(v,"answer",at,1,unsigned(personkinds::AnswersMax),0);
    if(g.answer&&!g.told&&!along)bad(at+".answer: only for whoever is told to go");
    g.guides=flag(v,"guides",at,false);if(g.guides&&!(route&&g.told))bad(at+".guides: only for whoever is told to walk a route");
    return g;}
// How a piece of scenery moves (movekinds.h).
movekinds::Moves moves(const V& v,const std::string& at){
    if(!v.isObject()||!v.has("as")||!v.get("as").isString())bad(at+" needs as");
    movekinds::Moves m;m.as=v.get("as").string();const auto* k=movekinds::find(m.as);if(!k)bad(at+".as: this build knows no \""+m.as+"\"");
    if(k->how==motion::How::Route){   // along one of the job's paths
        only(v,at,{"as","path","pace","level","train","with","wait","after"});if(!v.has("path"))bad(at+" needs a path");
        m.path=ident(v.get("path"),at+".path");m.pace=whole(v,"pace",at,movekinds::PaceMin,movekinds::PaceMax,movekinds::PaceDefault);m.level=flag(v,"level",at,false);m.train=flag(v,"train",at,false);m.wait=whole(v,"wait",at,0,movekinds::SecondsMost,0);m.after=whole(v,"after",at,0,movekinds::SecondsMost,0);
        if(v.has("with")){m.with=whole(v,"with",at,escort::NearMin,escort::NearMost,escort::NearDefault);if(m.wait||m.after)bad(at+": what goes with somebody has no wait and no after");}
        return m;}
    only(v,at,{"as","on","side","up","turn","far","seconds","wait","after"});if(!v.has("seconds"))bad(at+" needs seconds");
    const bool round=k->how==motion::How::Round,circle=round&&k->axis==motion::Axis::Up;
    auto shift=[&](const char* n,bool may){if(!v.has(n))return 0;if(!may)bad(at+"."+n+": not for "+m.as);return signedWhole(v,n,at,circle?0:-movekinds::ShiftMax,movekinds::ShiftMax);};
    m.on=shift("on",k->shifts||circle);m.side=shift("side",k->shifts);m.up=shift("up",k->shifts);
    m.turn=v.has("turn")?signedWhole(v,"turn",at,-movekinds::TurnMax,movekinds::TurnMax):k->turn;if(!m.turn&&!k->shifts)bad(at+".turn must not be 0");
    m.far=flag(v,"far",at,false);if(m.far&&k->near==k->far)bad(at+".far: "+m.as+" has no hinge");
    m.seconds=whole(v,"seconds",at,movekinds::SecondsMin,movekinds::SecondsMost,movekinds::SecondsDefault);m.wait=whole(v,"wait",at,0,movekinds::SecondsMost,0);m.after=whole(v,"after",at,0,movekinds::SecondsMost,0);
    return m;}
Action action(const V& v,const std::string& w){
    if(!v.isObject()||v.members().empty())bad(w+" must be an action");
    Action a;std::string kind;
    for(auto& m:v.members())if(m.first!="where"){if(!kind.empty())bad(w+": one action kind per entry");kind=m.first;}
    if(kind.empty())bad(w+": no action kind");
    for(auto p:Phase2Actions)if(kind==p)bad(w+": "+kind+" needs the open-world spawner");
    if(v.has("where"))a.where=Where(pick(v.get("where"),w+".where",WhereNames));
    const V& p=v.get(kind);const std::string at=w+"."+kind;
    if(kind=="message"){a.kind=ActionKind::Message;a.text=text(p,at,MessageMax,false);}
    else if(kind=="marker"){a.kind=ActionKind::Marker;only(p,at,{"at","seconds"});if(!p.has("at"))bad(at+" needs at");a.at=point(p.get("at"),at+".at");a.seconds=whole(p,"seconds",at,MarkerMin,MarkerMax,30);}
    else if(kind=="rain"){a.kind=ActionKind::Rain;only(p,at,{"seconds"});if(!p.has("seconds"))bad(at+" needs seconds");a.seconds=whole(p.get("seconds"),at+".seconds",RainMin,RainMax);}
    else if(kind=="song"){a.kind=ActionKind::Song;a.song=whole(p,at,0,SongMax);}
    else if(kind=="light"){a.kind=ActionKind::Light;only(p,at,{"to","seconds"});if(!p.has("to"))bad(at+" needs to");a.light=ident(p.get("to"),at+".to");a.seconds=whole(p,"seconds",at,0,LightOverMax,LightOver);}
    else if(kind=="move"){bad(at+" lists pieces of scenery");}   // (taken apart where the triggers are read)
    else if(kind=="back"){a.kind=ActionKind::Back;if(!(p.kind()==V::Bool&&p.boolean()))bad(at+" must be true");}
    else if(kind=="alarm"){a.kind=ActionKind::Alarm;if(!(p.kind()==V::Bool&&p.boolean()))bad(at+" must be true");}
    else if(kind=="catcher"){a.kind=ActionKind::Catcher;if(!(p.kind()==V::Bool&&p.boolean()))bad(at+" must be true");}
    else if(kind=="mules_to"){a.kind=ActionKind::MulesTo;only(p,at,{"east"});if(!p.has("east"))bad(at+" needs east");a.east=whole(p.get("east"),at+".east",1,MulesEastMax);}
    else if(kind=="boss_trap"){a.kind=ActionKind::BossTrap;only(p,at,{"boss","at"});if(!p.has("boss")||!p.has("at"))bad(at+" needs boss and at");
        a.boss=BossNames[pick(p.get("boss"),at+".boss",BossNames)];a.at=point(p.get("at"),at+".at");}
    else if(kind=="mule_trap"){a.kind=ActionKind::MuleTrap;only(p,at,{"count","at"});if(!p.has("count")||!p.has("at"))bad(at+" needs count and at");
        a.count=whole(p.get("count"),at+".count",1,MuleTrapMax);a.at=point(p.get("at"),at+".at");}
    else if(kind=="spawn"){only(p,at,{"kind","count","at","behaviour","spread","options"});const auto where=a.where;a=spawnOf(p,at,"kind");a.where=where;}
    else if(kind=="arena"){a.kind=ActionKind::Arena;only(p,at,{"replay"});if(!p.has("replay"))bad(at+" needs replay");a.replay=whole(p.get("replay"),at+".replay",ReplayFirst,ReplayLast);}
    else if(kind=="succeed"||kind=="fail"){a.kind=kind=="succeed"?ActionKind::Succeed:ActionKind::Fail;a.text=text(p,at,MessageMax,false);}
    else if(kind=="stage"){a.kind=ActionKind::Stage;a.stage=ident(p,at);}
    else bad(w+": unknown action \""+kind+"\"");
    return a;
}
}
std::optional<unsigned> catcherType(const std::string& b){
#ifdef MUTANT_JOB_TRAP_ANY_BOSS
    if(b=="whale"){return 2u;}if(b=="titan"){return 3u;}   // the mutant: a boss with no open-world spawner sent to the catcher's
#endif
    if(b=="catcher"){return 8u;}if(b=="octopus"){return 0u;}if(b=="quad"){return 1u;}return std::nullopt;}
std::optional<unsigned> arenaType(const std::string& b){if(b=="titan")return 3u;if(b=="whale")return 2u;return std::nullopt;}
const char* tierName(Tier t){static const char* const n[]={"message","weather","enemies","boss"};return n[size_t(t)];}
const char* modeName(Mode m){return m==Mode::Hostile?"hostile":m==Mode::Race?"race":"coop";}
std::optional<Tier> tierOf(const std::string& s){for(unsigned i=0;i<4;++i)if(s==tierName(Tier(i)))return Tier(i);return std::nullopt;}
const char* ruleName(Rule r){static const char* const n[]={"corridor","no_vehicles","time_limit","min_cases","no_death","no_down","no_caught","no_fast_travel"};return n[size_t(r)];}
const char* actionName(ActionKind k){static const char* const n[]={"message","marker","rain","boss_trap","arena","catcher","alarm","mules_to","succeed","fail","stage","mule_trap","spawn","song","light","move","show","back"};return n[size_t(k)];}
const char* pathModeName(PathMode m){static const char* const n[]={"loop","pingpong","once"};return n[size_t(m)];}
const char* stateName(State s){static const char* const n[]={"idle","loaded","ready","held","running","suspended","finished","failed","abandoned"};return n[size_t(s)];}

// ---- Objects and the actions that place them ---------------------------------------------------------------------------
namespace {
bool samePlacement(const Action& a,const Action& b){
    return a.spawn==b.spawn&&a.count==b.count&&a.at.x==b.at.x&&a.at.y==b.at.y&&a.at.z==b.at.z&&a.behaviour==b.behaviour&&a.spread==b.spread&&a.options.set==b.options.set;}
Object* objectOf(Job& j,const std::string& id){for(auto& o:j.objects)if(o.id==id)return &o;return nullptr;}
}
void expand(Job& j){
    for(auto& o:j.objects)o.moves.told=false;
    for(auto& t:j.triggers)for(auto& a:t.actions)if(a.kind==ActionKind::Move)if(Object* o=objectOf(j,a.object))o->moves.told=true;
    for(auto& t:j.triggers)for(auto& a:t.actions)if(a.kind==ActionKind::Spawn)if(const Object* o=objectOf(j,a.object)){
        const auto where=a.where;const std::string id=a.object;a=o->spawn;a.where=where;a.object=id;}
}
unsigned ownCargo(const Job& j){unsigned n=0;for(auto& o:j.objects)n+=!o.cargo.empty()&&!cargokinds::own(o.cargo);return n;}
unsigned givenOf(const Job& j){unsigned n=0;for(auto& g:j.start.give)n+=g.count;return n;}
unsigned careOf(const Job& j){for(auto& s:j.stages)for(auto& o:s.objectives)if(o.kind==ObjectiveKind::Deliver&&o.care)return o.care;return 0;}
bool eachBrings(const Job& j){for(auto& s:j.stages)for(auto& o:s.objectives)if(o.kind==ObjectiveKind::Deliver&&o.all)return true;return false;}
unsigned gearOf(const Job& j){unsigned n=0;for(auto& o:j.objects)n+=cargokinds::own(o.cargo);return n;}
unsigned weatherOf(const Job& j){unsigned n=0;for(auto& o:j.objects)n+=!o.weather.empty();return n;}
unsigned forcesOf(const Job& j){unsigned n=0;for(auto& o:j.objects)n+=!o.force.empty();return n;}
unsigned portalsOf(const Job& j){unsigned n=0;for(auto& o:j.objects)if(const auto* f=forcekinds::find(o.force))n+=f->id==forcekinds::Id::Portal;return n;}
double wayBetween(const Job& j,const Point& from,const Point& to){
    double best=route::ground(from,to);
    std::vector<std::pair<Point,Point>> doors;for(auto& o:j.objects)if(!o.leads.empty())for(auto& x:j.objects)if(x.id==o.leads&&!x.force.empty())doors.push_back({o.spawn.at,x.spawn.at});
    // One after another as well: how far it is to the way out of each, the shorter ones found first.
    std::vector<double> out;for(auto& d:doors)out.push_back(route::ground(from,d.first));
    for(size_t n=0;n<doors.size();++n){bool nearer=false;for(size_t i=0;i<doors.size();++i)for(size_t k=0;k<doors.size();++k)if(const double w=out[k]+route::ground(doors[k].second,doors[i].first);w<out[i]){out[i]=w;nearer=true;}if(!nearer)break;}
    for(size_t i=0;i<doors.size();++i)best=std::min(best,out[i]+route::ground(doors[i].second,to));
    return best;}
track::Track trackOf(const Path& p,bool with){
    using E=track::Ends;std::vector<track::Vec3> l;for(auto& q:p.decoded)l.push_back({q.x,q.z,q.y});
    if(with&&p.mode==PathMode::Loop&&!l.empty())l.push_back(l.front());
    return track::Track(l,with||p.mode==PathMode::Once?E::Once:p.mode==PathMode::Loop?E::Loop:E::Back);}
bool party(const Job& j){for(auto& o:j.objects)if(movekinds::routed(o.moves))return true;for(auto& s:j.stages)for(auto& o:s.objectives)if(!o.chase.empty())return true;return j.powers.party()||portalsOf(j);}
const Checkpoint* checkpointAt(const Job& j,const Point& p){for(auto& c:j.checkpoints)if(gate::apart(middle(c),p)<1)return &c;return nullptr;}
bool outlastOf(const Job& j){for(auto& s:j.stages)for(auto& o:s.objectives)if(o.kind==ObjectiveKind::Outlast)return true;return false;}
double tarLevel(const Job& j,uint64_t ms){
    const uint64_t wait=uint64_t(j.tar.wait)*1000;const double up=ms>wait?double(ms-wait)/60000*j.tar.rise:0;return j.start.at.y+std::min(double(j.tar.to),j.tar.from+up);}
double tarSpread(const Job& j,uint64_t ms){const uint64_t wait=uint64_t(j.tar.wait)*1000;return ms>wait?double(ms-wait)/60000*j.tar.spread:0;}
std::vector<std::string> kindsOf(const Job& j){
    std::set<std::string> v;const auto take=[&](const Action& a){
        if(a.kind==ActionKind::Spawn&&!a.spawn.empty())v.insert(a.spawn);
        else if(a.kind==ActionKind::Catcher||(a.kind==ActionKind::BossTrap&&a.boss=="catcher")){v.insert("octopus");v.insert("quad");}   // either may come
        else if(a.kind==ActionKind::BossTrap&&!a.boss.empty())v.insert(a.boss);};
    for(auto& o:j.objects)if(!o.fixed())take(o.spawn);
    for(auto& t:j.triggers)for(auto& a:t.actions)take(a);
    return {v.begin(),v.end()};}
bool wild(const Job& j){if(!j.powers.none()||j.tar.on||outlastOf(j))return true;for(auto& c:j.checkpoints)if(c.gate.on)return true;const auto led=[](const Action& a){return a.kind==ActionKind::Spawn&&a.options.has("lead");};
    for(auto& o:j.objects)if(!o.force.empty()||!o.machine.plain()||led(o.spawn))return true;
    for(auto& t:j.triggers)for(auto& a:t.actions)if(led(a))return true;
    return false;}
bool shoots(const Job& j){return j.pvp&&j.pvp->shoot;}
bool lights(const Job& j){
    for(auto& o:j.objects){if(!o.shine.empty())return true;}
    for(auto& t:j.triggers){for(auto& a:t.actions)if(a.kind==ActionKind::Light)return true;}
    return false;}
unsigned peopleOf(const Job& j){unsigned n=0;for(auto& o:j.objects)n+=!o.person.empty();return n;}
unsigned picksOf(const Job& j){unsigned n=0;for(auto& o:j.objects)n+=!o.pick.empty();return n;}
unsigned crystalsOf(const Job& j,const std::string& tint){unsigned n=0;for(auto& o:j.objects)n+=!o.pick.empty()&&!o.tint.empty()&&(tint==pickkinds::Any||o.tint==tint);return n;}
int pickIndex(const Job& j,const std::string& id){int n=0;for(auto& o:j.objects)if(!o.pick.empty()){if(o.id==id)return n;++n;}return -1;}
std::vector<picks::Thing> thingsOf(const Job& j,Mode m){
    std::vector<picks::Thing> v;const bool own=racing(m)&&!pointsOf(j);   // a race is run as if nobody else were there; what lies in a match is for whoever comes first
    for(auto& o:j.objects)if(const auto* k=pickkinds::find(o.pick)){picks::Thing t;t.at={o.spawn.at.x,o.spawn.at.y+o.lift*.1,o.spawn.at.z};t.kind=k->id;t.back=o.back;t.own=own&&!o.first;t.tint=unsigned(std::max(0,pickkinds::tint(o.tint)));v.push_back(t);}
    return v;}
namespace {
// The place of the crystal nearest to this one, of that colour.
std::optional<Point> nearestCrystal(const Job& j,const std::string& tint,const Point& from){
    std::optional<Point> p;for(auto& o:j.objects)if(!o.pick.empty()&&!o.tint.empty()&&(tint==pickkinds::Any||o.tint==tint)&&(!p||route::ground(o.spawn.at,from)<route::ground(*p,from)))p=o.spawn.at;
    return p;}
}
int personIndex(const Job& j,const std::string& id){int n=0;for(auto& o:j.objects)if(!o.person.empty()){if(o.id==id)return n;++n;}return -1;}
const Object* personOf(const Job& j,const std::string& id){for(auto& o:j.objects)if(!o.person.empty()&&o.id==id)return &o;return nullptr;}
const Objective* bringOf(const Job& j,const std::string& person){for(auto& s:j.stages)for(auto& o:s.objectives)if(o.kind==ObjectiveKind::Bring&&o.to==person)return &o;return nullptr;}
bool placeOf(const Job& j,const std::string& to,Point& at,unsigned& radius){
    if(to=="finish"){if(!j.finish)return false;at=j.finish->at;radius=j.finish->radius;return true;}
    for(auto& c:j.checkpoints)if(c.id==to){at=c.at;radius=c.radius;return true;}
    return false;}
bool getsThere(const Job& j,const Object& o,const std::string& to){
    const auto& g=o.walks;if(g.as=="along")return !to.empty();
    const Path* p=nullptr;for(auto& x:j.paths)if(x.id==g.path)p=&x;
    if(to.empty())return p&&p->mode==PathMode::Once;
    Point at;unsigned radius=0;if(!placeOf(j,to,at,radius))return false;
    if(g.as=="about")return route::ground(at,o.spawn.at)<=double(radius)+g.within;
    if(!p||p->decoded.empty())return false;
    auto l=p->decoded;if(p->mode==PathMode::Loop)l.push_back(l.front());
    l.insert(l.begin(),o.spawn.at);
    for(size_t i=1;i<l.size();++i){const double x=l[i].x-l[i-1].x,z=l[i].z-l[i-1].z,n=x*x+z*z,k=n>0?std::clamp(((at.x-l[i-1].x)*x+(at.z-l[i-1].z)*z)/n,0.,1.):0;if(std::hypot(l[i-1].x+x*k-at.x,l[i-1].z+z*k-at.z)<=double(radius))return true;}
    return false;}
std::string callName(const Checkpoint& c,size_t index){
#ifndef MUTANT_JOB_CP_NAME
    const bool numbered=c.name.size()>3&&c.name.rfind("CP ",0)==0&&c.name.find_first_not_of("0123456789",3)==std::string::npos;
#else
    const bool numbered=false;
#endif
    return c.name.empty()||numbered?"Checkpoint "+std::to_string(index+1):c.name;}
std::string callName(const Object& o){if(!o.name.empty())return o.name;const auto k=personkinds::key(o.person);const auto* b=characters::findByKey(k.c_str());std::string n=b?b->label:k;const auto at=n.find(" (");return at==std::string::npos?n:n.substr(0,at);}
bool sendsBack(const Job& j){for(auto& t:j.triggers)for(auto& a:t.actions)if(a.kind==ActionKind::Back)return true;return false;}
unsigned signsOf(const Job& j){unsigned n=0;for(auto& o:j.objects)n+=!o.sign.text.empty();return n;}
unsigned camerasOf(const Job& j){unsigned n=0;for(auto& o:j.objects)n+=o.camera;return n;}
std::vector<const Object*> opening(const Job& j){
    std::set<std::string> shown;for(auto& t:j.triggers)for(auto& a:t.actions)if(a.kind==ActionKind::Show)shown.insert(a.object);
    std::vector<const Object*> v;for(auto& o:j.objects)if(o.camera&&!shown.count(o.id))v.push_back(&o);return v;}
std::optional<Point> looksTo(const Job& j){
    if(auto p=firstGoal(j))return p;
    Point m{};double n=0;for(auto& o:j.objects){const bool stands=!o.structure.empty();if((!stands&&o.force.empty())||route::ground(o.spawn.at,j.start.at)>400)continue;const double k=stands?standingRadius(o.structure):4;m.x+=o.spawn.at.x*k;m.y+=o.spawn.at.y*k;m.z+=o.spawn.at.z*k;n+=k;}   // the larger the more
    if(n<=0)return std::nullopt;
    m={m.x/n,m.y/n,m.z/n};return route::ground(m,j.start.at)>1.5?std::optional<Point>(m):std::nullopt;}
std::optional<Point> firstGoal(const Job& j){
    const auto cp=[&](const std::string& id)->std::optional<Point>{for(auto& c:j.checkpoints)if(c.id==id)return middle(c);return std::nullopt;};
    const auto area=[&](const std::string& id)->std::optional<Point>{for(auto& a:j.areas)if(a.id==id)return middle(a);return std::nullopt;};
    if(!j.stages.empty())for(auto& o:j.stages[0].objectives){std::optional<Point> p;
        switch(o.kind){
        case ObjectiveKind::Reach:{if(!o.checkpoints.empty())p=cp(o.checkpoints[0]);}break;
        case ObjectiveKind::Follow:{if(j.line)for(auto& x:j.line->decoded)if(!p&&route::ground(x,j.start.at)>15)p=x;}break;
        case ObjectiveKind::Deliver:{for(auto& x:j.objects)if(!x.cargo.empty()&&!cargokinds::own(x.cargo)&&(!p||route::ground(x.spawn.at,j.start.at)<route::ground(*p,j.start.at)))p=x.spawn.at;
            if(!p||route::ground(*p,j.start.at)<12)p=o.to=="finish"?j.finish?std::optional<Point>(j.finish->at):std::nullopt:cp(o.to);}break;   // (it lies beside him: the way he goes with it)
        case ObjectiveKind::Points:{for(auto& a:j.areas)if(a.capture&&(!p||route::ground(middle(a),j.start.at)<route::ground(*p,j.start.at)))p=middle(a);
            if(!p&&!j.checkpoints.empty())p=middle(j.checkpoints[0]);
            if(!p)p=nearestCrystal(j,pickkinds::Any,j.start.at);}break;
        case ObjectiveKind::Collect:p=nearestCrystal(j,o.to,j.start.at);break;
        case ObjectiveKind::Defeat:{for(auto& g:j.triggers)if(g.id==o.trigger)for(auto& a:g.actions)if(!p&&(a.kind==ActionKind::Spawn||a.kind==ActionKind::BossTrap))p=a.at;}break;
        case ObjectiveKind::Talk:case ObjectiveKind::Bring:{if(const auto* x=personOf(j,o.to))p=x->spawn.at;}break;
        case ObjectiveKind::Escort:{for(auto& x:j.objects)if(x.id==o.to)p=x.spawn.at;}break;
        case ObjectiveKind::Hold:case ObjectiveKind::Survive:{if(!o.area.empty())p=area(o.area);}break;
        default:break;}
        if(p&&route::ground(*p,j.start.at)>1.5)return p;}
    if(j.finish&&route::ground(j.finish->at,j.start.at)>1.5)return j.finish->at;
    if(!j.checkpoints.empty())return middle(j.checkpoints[0]);
    return std::nullopt;}
bool characterKnown(const std::string& asset){const auto k=personkinds::key(asset);const auto* b=characters::findByKey(k.c_str());return b&&k==b->key&&b->id!=characters::SamId&&characters::isOffered(b->id)&&personkinds::dressed(k);}   // Sam himself is whoever plays
bool moving(const Job& j){for(auto& o:j.objects)if(o.moves.any())return true;return false;}
int workOf(const Job& j){
    if(!j.faction.empty())return factions::index(j.faction);
    if(const auto* p=pointsOf(j);p&&p->factions)return factions::Shared;
    // Against each other: a raid, a chase, a match with sides, or everyone may be hurt.
    if(j.has(Mode::Hostile))return 1;
    for(auto& s:j.stages)for(auto& o:s.objectives)if(o.crate||o.sides>1||!o.chase.empty())return 1;
    // BTs, bosses and the tar.
    if(j.tar.on)return 2;
    for(auto& t:j.triggers)for(auto& a:t.actions){if(a.kind==ActionKind::Catcher||a.kind==ActionKind::BossTrap||(a.kind==ActionKind::Light&&(a.light=="night"||a.light=="dark")))return 2;
        if(a.kind==ActionKind::Spawn)if(const auto* k=spawnkinds::find(a.spawn);k&&(k->family==spawnkinds::Family::Bt||(k->family==spawnkinds::Family::Boss&&k->boss)))return 2;}
    return 0;}
std::string eventMode(const Job& j){
#ifndef MUTANT_JOB_EVENT_OF_ONE_SIDE
    if(!j.faction.empty()||!j.after.empty())return {};   // for one side only, or closed to most of them: nothing to call everybody to
#endif
    if(grows(j)&&j.has(Mode::Coop))return "coop";
    const auto* p=pointsOf(j);return p&&p->factions&&p->seconds&&j.has(Mode::Race)?"race":"";}
unsigned formatOf(const Job& j){bool bases=false;for(auto& a:j.areas)bases|=a.side!=0;bool crates=false;for(auto& s:j.stages)for(auto& o:s.objectives){crates|=o.crate!=0;if(o.factions)return Format;}for(auto& g:j.start.give)if(g.item!="resins")return Format;if(eachBrings(j)||careOf(j)||j.calm||j.powers.tied||j.powers.pain||grows(j)||!j.faction.empty()||!j.after.empty())return Format;for(auto& o:j.objects)if(!o.talk.opens.empty())return Format;if(party(j))return FormatParty;for(auto& o:j.objects)if(o.size!=scenerykinds::SizeOwn)return FormatStory;return bases||shoots(j)||lights(j)||moving(j)||crates||peopleOf(j)||camerasOf(j)||picksOf(j)||signsOf(j)||j.falls||sendsBack(j)?FormatStory:wild(j)||gearOf(j)?FormatWild:FormatPlain;}
Action crowded(const Action& given,unsigned players){
    const int more=given.options.number("crowd",0);if(given.kind!=ActionKind::Spawn||!more)return given;
    auto a=given;trapopts::put(a.options,"crowd","0");if(players<2)return a;
    const uint64_t of=100+uint64_t(more)*(players-1);
    if(spawnBoss(a)){trapopts::put(a.options,"life",std::to_string(std::min<uint64_t>(1000,uint64_t(a.options.number("life",100))*of/100)));return a;}
    const auto* k=spawnkinds::find(a.spawn);a.count=unsigned(std::min<uint64_t>(k?k->limit:spawnkinds::CountMax,(uint64_t(a.count)*of+99)/100));return a;}
Action everyones(Action a,Mode mode){
#ifndef MUTANT_JOB_BOSS_ALONE
    if(mode==Mode::Coop&&spawnBoss(a)&&a.options.get("games").empty())trapopts::put(a.options,"games","all");
#endif
    return a;}
uint16_t playerTag(uint64_t id){id^=id>>32;id^=id>>16;const auto t=uint16_t(id*0x9e37u);return t?t:uint16_t(1);}
bool swift(const Job& j){
    if(j.powers.leaps()||j.powers.giant||j.powers.size>100||j.powers.shove||j.powers.tied)return true;
    for(auto& o:j.objects)if(const auto* k=pickkinds::find(o.pick);k&&(k->id==pickkinds::Id::Leap||k->id==pickkinds::Id::Speed||k->id==pickkinds::Id::Giant||k->id==pickkinds::Id::Surprise))return true;
    const auto led=[](const Action& a){return a.kind==ActionKind::Spawn&&a.options.has("lead");};
    for(auto& o:j.objects)if(!o.force.empty()||!o.machine.plain()||led(o.spawn))return true;
    for(auto& o:j.objects)if(o.moves.any())if(const auto* k=scenerykinds::find(o.structure);k&&movekinds::fastest(o.moves,.05*std::hypot(double(k->w),double(k->d),double(k->h)))>20)return true;   // it takes people along, or throws them
    for(auto& t:j.triggers)for(auto& a:t.actions)if(led(a))return true;
    return false;}
bool bossOf(const Job& j){
    const auto boss=[](const Action& a){return a.kind==ActionKind::Spawn&&a.options.get("lead")=="boss";};
    for(auto& o:j.objects)if(boss(o.spawn))return true;
    for(auto& t:j.triggers)for(auto& a:t.actions)if(boss(a))return true;
    return false;}
const Objective* pointsOf(const Job& j,unsigned stage){if(stage<j.stages.size())for(auto& o:j.stages[stage].objectives)if(o.kind==ObjectiveKind::Points)return &o;return nullptr;}
static bool knocksScore(const Job& j){return shoots(j)||bossOf(j)||j.powers.giant;}
static unsigned beatenWorth(const Trigger& t){for(auto& a:t.actions)if(a.kind==ActionKind::BossTrap||a.kind==ActionKind::Arena||(a.kind==ActionKind::Spawn&&spawnBoss(a)))return PointsBoss;return PointsTrap;}
uint64_t pointsMost(const Job& j,uint64_t ms){
    const uint64_t s=ms/1000+3;uint64_t n=j.checkpoints.size()*uint64_t(PointsCheckpoint);          // three seconds more: the player's clock is not the server's
    for(auto& a:j.areas)if(a.capture)n+=s;
    for(auto& t:j.triggers)if(std::any_of(t.actions.begin(),t.actions.end(),[](auto& a){return a.kind==ActionKind::BossTrap||a.kind==ActionKind::Arena||a.kind==ActionKind::Spawn||a.kind==ActionKind::MuleTrap||a.kind==ActionKind::Catcher;}))n+=beatenWorth(t);
    for(auto& o:j.objects)if(const auto* k=pickkinds::find(o.pick);k&&k->id==pickkinds::Id::Crystal)n+=uint64_t(o.worth)*(1+(o.back?ms/(o.back*1000ull):0));
    if(knocksScore(j))n+=s*PointsKnock;                                                               // knock-outs and the others' crates: as quickly as anybody could
    for(auto& g:j.stages)for(auto& o:g.objectives)if(o.kind==ObjectiveKind::Points){n+=uint64_t(o.crate)*(ms/3000+1);
#ifndef MUTANT_JOB_MOST_NOT_FREE
        if(!o.chase.empty())n+=s;                                                                    // a second in which nobody has caught him is a point
#endif
    }
    return n;}
unsigned vehiclesOf(const Job& j){unsigned n=0;for(auto& o:j.objects)n+=!o.vehicle.empty();return n;}
void adopt(Job& j){
    std::set<std::string> ids;
    for(auto& x:j.paths)ids.insert(x.id);
    for(auto& x:j.checkpoints)ids.insert(x.id);
    for(auto& x:j.areas)ids.insert(x.id);
    for(auto& x:j.stages)ids.insert(x.id);
    for(auto& x:j.triggers)ids.insert(x.id);
    for(auto& x:j.objects)ids.insert(x.id);
    unsigned n=0;
    for(auto& t:j.triggers)for(auto& a:t.actions){if(a.kind!=ActionKind::Spawn)continue;
        Object* o=a.object.empty()?nullptr:objectOf(j,a.object);
        if(o){if(!samePlacement(o->spawn,a)){o->spawn=a;o->spawn.object.clear();o->spawn.where=Where::Self;}continue;}
        if(a.object.empty()){do a.object="o"+std::to_string(++n);while(ids.count(a.object));}
        ids.insert(a.object);Object made;made.id=a.object;made.spawn=a;made.spawn.object.clear();made.spawn.where=Where::Self;j.objects.push_back(made);}
    expand(j);
}

// ---- The document -----------------------------------------------------------------------------------------------------
std::optional<Job> parse(const std::string& s,std::string* why,bool draft){
    try{
        if(s.size()>BytesMax)bad("a job is at most 64 KB");
        V v;
        try{v=json::Parser::parse(s,BytesMax);}catch(const Bad&){throw;}catch(const std::exception& e){bad(std::string("not JSON (")+e.what()+")");}
        only(v,"the job",{"format","id","version","author","forked_from","name","text","kind","content","modes","team","start","route","paths",
                          "checkpoints","areas","objects","stages","finish","restrictions","triggers","pvp","powers","tar","falls","calm","faction","after"});
        for(auto k:{"format","name","stages"})if(!v.has(k))bad(std::string("the job needs ")+k);
        Job j;
        j.format=whole(v.get("format"),"format",0,1000);
        if(j.format<FormatFirst||j.format>Format)bad(j.format>Format?"this job needs a newer OpenStrand than yours":"format must be 1 or more");
        j.format=Format;
        if(v.has("id")){const V& i=v.get("id");if(!i.isString()||(!jobId(i.string())&&!(draft&&i.string().empty())))bad("id must be 12 of a-z and 0-9, or local- and 8 hex digits");j.id=i.string();}
        j.version=whole(v,"version","the job",1,VersionMax,1);
        if(v.has("author")&&!v.get("author").isNull())j.author=author(v.get("author"),"author");
        if(v.has("forked_from")&&!v.get("forked_from").isNull()){
            const V& f=v.get("forked_from");only(f,"forked_from",{"id","version","author"});
            if(!f.has("id")||!f.has("version")||!f.has("author"))bad("forked_from needs id, version and author");
            Fork k;if(!f.get("id").isString()||!jobId(f.get("id").string()))bad("forked_from.id is not a job id");k.id=f.get("id").string();
            k.version=whole(f.get("version"),"forked_from.version",1,VersionMax);k.author=author(f.get("author"),"forked_from.author");j.forkedFrom=k;}
        j.name=text(v.get("name"),"name",NameMax,false);
        j.text=text(v,"text","the job",TextMax,true,"");
        if(v.has("kind")){const V& k=v.get("kind");if(!k.isString()||(k.string()!="player"&&k.string()!="story"))bad("kind must be player or story");
            j.story=k.string()=="story";}
        if(!j.story&&v.has("content")&&!v.get("content").isNull())bad("content must be null for a player job");
        if(j.story){
            if(!v.has("content")||v.get("content").isNull())bad("a story job needs content (its catalogue and entry)");
            const V& c=v.get("content");only(c,"content",{"catalogue","entry"});
            if(!c.has("catalogue")||!c.get("catalogue").isString()||!c.has("entry")||!c.get("entry").isString())bad("content needs catalogue and entry");
            j.contentRef={c.get("catalogue").string(),c.get("entry").string()};std::string w;
            if(!storyEntry(j.contentRef.catalogue,j.contentRef.entry,&w))bad("content: "+w);}
        if(v.has("pvp")&&!v.get("pvp").isNull()){
            const auto& p=v.get("pvp");only(p,"pvp",{"actions","friendly_fire"});
#ifndef MUTANT_HOSTILE_TEAM_RULE
            if(flag(p,"friendly_fire","pvp",false))bad("pvp.friendly_fire must be false: team members cannot hit each other");
#endif
            const auto& actions=p.get("actions");
            if(!actions.isArray()||actions.items().size()>3)bad("pvp.actions lists shove, battery and shoot, each once (or none)");
            HostileRules r;r.shove=false;std::set<std::string> seen;
            for(const auto& a:actions.items()){
                if(!a.isString()||!seen.insert(a.string()).second)bad("pvp.actions: each action once");
                if(a.string()=="shove")r.shove=true;else if(a.string()=="battery")r.battery=true;else if(a.string()=="shoot")r.shoot=true;else bad("pvp.actions: unknown action");}
            j.pvp=r;}
        if(v.has("falls")){j.falls=whole(v.get("falls"),"falls",0,returns::FallsMax);if(j.falls&&j.falls<returns::FallsMin)bad("falls is 0 or 3 to 50 metres");}
        j.calm=flag(v,"calm","the job",false);
        if(v.has("faction")){j.faction=v.get("faction").isString()?v.get("faction").string():"?";if(factions::index(j.faction)<0)bad("faction is bridges, mules or drowned");}
        if(v.has("after")){j.after=v.get("after").isString()?v.get("after").string():"";if(j.after.size()!=12||j.after.find_first_not_of("0123456789abcdefghjkmnpqrstvwxyz")!=std::string::npos)bad("after is the id of a job of the server");}
        if(v.has("tar")&&!v.get("tar").isNull()){const V& t=v.get("tar");only(t,"tar",{"from","to","rise","wait","ground","spread"});const Tar d;j.tar.on=true;
            j.tar.from=t.has("from")?signedWhole(t,"from","tar",TarLow,TarHigh):d.from;j.tar.to=t.has("to")?signedWhole(t,"to","tar",TarLow,TarHigh):d.to;if(j.tar.to<=j.tar.from)bad("tar.to must be over tar.from");
            j.tar.ground=flag(t,"ground","tar",false);
            j.tar.spread=whole(t,"spread","tar",0,TarSpreadMax,0);if(j.tar.spread&&j.tar.spread<TarSpreadMin)bad("tar.spread is 0 or 10 to 6000 metres a minute");
            j.tar.rise=whole(t,"rise","tar",0,TarRiseMax,j.tar.ground||j.tar.spread?0:d.rise);j.tar.wait=whole(t,"wait","tar",0,TarWaitMax,d.wait);
            if(j.tar.spread&&(j.tar.rise||j.tar.ground))bad("tar.spread goes alone");
            if(!j.tar.spread&&!j.tar.rise&&!j.tar.ground)bad("tar: it rises, spreads, or the ground is tar");}
        if(v.has("powers")&&!v.get("powers").isNull()){const V& m=v.get("powers");only(m,"powers",{"leap","again","glide","size","giant","strand","shove","tied","pain"});
            j.powers.leap=whole(m,"leap","powers",0,forcekinds::LeapMax,0);if(j.powers.leap&&j.powers.leap<forcekinds::LeapMin)bad("powers.leap is 0 or 10 to 1000");
            j.powers.again=whole(m,"again","powers",0,forcekinds::AgainMax,0);j.powers.glide=flag(m,"glide","powers",false);if(!j.powers.leap)j.powers.again=0;
            j.powers.size=whole(m,"size","powers",forcekinds::SizeMin,forcekinds::SizeMax,100);j.powers.giant=whole(m,"giant","powers",0,forcekinds::GiantMax,0);if(j.powers.giant&&j.powers.giant<forcekinds::GiantMin)bad("powers.giant is 0 or 150 to 800");
            j.powers.strand=whole(m,"strand","powers",0,forcekinds::StrandMax,0);if(j.powers.strand&&j.powers.strand<forcekinds::StrandMin)bad("powers.strand is 0 or 20 to 300");
            j.powers.shove=whole(m,"shove","powers",0,forcekinds::ShoveMax,0);if(j.powers.shove&&j.powers.shove<forcekinds::ShoveMin)bad("powers.shove is 0 or 3 to 100");
            j.powers.tied=whole(m,"tied","powers",0,forcekinds::TiedMax,0);if(j.powers.tied&&j.powers.tied<forcekinds::TiedMin)bad("powers.tied is 0 or 5 to 60");
            j.powers.pain=whole(m,"pain","powers",0,forcekinds::PainMax,0);if(j.powers.pain&&j.powers.pain<forcekinds::PainMin)bad("powers.pain is 0 or 10 to 100");}
        if(v.has("modes")){
            const V& m=v.get("modes");if(!m.isArray()||m.items().empty()||m.items().size()>3)bad("modes must list coop, race or hostile");
            bool seen[4]={};for(auto& x:m.items()){int i=pick(x,"modes",ModeNames,1);if(seen[i])bad("modes: each once");seen[i]=true;}
            j.modes.clear();for(int i=1;i<=3;++i)if(seen[i])j.modes.push_back(Mode(i));}
        if(v.has("team")){const V& t=v.get("team");only(t,"team",{"min","max"});j.teamMin=whole(t,"min","team",1,TeamMax,1);j.teamMax=whole(t,"max","team",1,TeamMax,8);
            if(j.teamMax<j.teamMin)bad("team.max must be at least team.min");}
        if(!v.has("start")&&!j.story)bad("the job needs start");
        if(j.story&&(!v.has("start")||v.get("start").isNull()))j.start.anywhere=true;   // started where the porter is, by the countdown
        else{const V& t=v.get("start");only(t,"start",{"at","region","radius","cases","give","countdown"});if(!t.has("at"))bad("start needs at");
            j.start.at=point(t.get("at"),"start.at");j.start.region=whole(t,"region","start",0,1000,0);j.start.radius=whole(t,"radius","start",ZoneMin,ZoneMax,10);j.start.cases=whole(t,"cases","start",0,CasesMax,0);
            j.start.countdown=flag(t,"countdown","start",true);
            if(t.has("give")){const V& g=t.get("give");if(!g.isArray()||g.items().size()>GiveMax)bad("start.give lists at most 4 items");
                for(auto& x:g.items()){only(x,"start.give",{"item","count"});if(!x.has("item"))bad("start.give needs item");
                    Give gi;const V& i=x.get("item");if(!i.isString()||!cargokinds::find(i.string())||cargokinds::own(i.string()))bad("start.give.item must be a kind of crate");gi.item=i.string();gi.count=whole(x,"count","start.give",1,GiveEach,1);j.start.give.push_back(gi);}
                if(givenOf(j)>CasesMax)bad("start.give: at most 40 crates");}}
        if(v.has("route")&&!v.get("route").isNull()){
            const V& r=v.get("route");only(r,"route",{"points","width","must_follow","grace"});if(!r.has("points")||!r.get("points").isString())bad("route needs points (a DSR1 string)");
            Line l;std::string w;auto d=route::decode(r.get("points").string(),&w);if(!d)bad("route.points: "+w);
            l.decoded=d->points;l.width=whole(r,"width","route",route::WidthMin,route::WidthMax,10);l.mustFollow=flag(r,"must_follow","route",true);
            l.grace=whole(r,"grace","route",0,route::GraceMax,5);
            route::Route e;e.name="Job";e.points=l.decoded;l.points=route::encode(e);j.line=l;}
        std::set<std::string> ids;
        auto fresh=[&](const std::string& id,const std::string& w){if(id=="start"||id=="finish")bad(w+": \""+id+"\" is reserved");if(!ids.insert(id).second)bad(w+": the id \""+id+"\" is used twice");};
        if(v.has("paths")){const V& l=v.get("paths");if(!l.isArray()||l.items().size()>PathsMax)bad("paths: at most 16");
            for(auto& x:l.items()){only(x,"paths",{"id","points","mode"});if(!x.has("id")||!x.has("points")||!x.get("points").isString())bad("a path needs id and points (a DSR1 string)");
                Path pa;pa.id=ident(x.get("id"),"paths.id");fresh(pa.id,"paths");const std::string w="path "+pa.id;
                std::string why;auto d=route::decode(x.get("points").string(),&why);if(!d)bad(w+".points: "+why);
                pa.decoded=d->points;route::Route e;e.name="Path";e.points=pa.decoded;pa.points=route::encode(e);
                if(x.has("mode")){const V& m=x.get("mode");bool ok=false;
                    for(unsigned i=0;i<3;++i)if(m.isString()&&m.string()==pathModeName(PathMode(i))){pa.mode=PathMode(i);ok=true;}
                    if(!ok)bad(w+".mode must be loop, pingpong or once");}
                j.paths.push_back(pa);}}
        if(v.has("checkpoints")){const V& l=v.get("checkpoints");if(!l.isArray()||l.items().size()>CheckpointsMax)bad("checkpoints: at most 200");
            for(auto& x:l.items()){only(x,"checkpoints",{"id","at","radius","name","gate"});if(!x.has("id")||!x.has("at"))bad("a checkpoint needs id and at");
                Checkpoint c;c.id=ident(x.get("id"),"checkpoints.id");fresh(c.id,"checkpoints");c.at=point(x.get("at"),"checkpoint "+c.id+".at");
                c.radius=whole(x,"radius","checkpoint "+c.id,ZoneMin,ZoneMax,10);c.name=text(x,"name","checkpoint "+c.id,NameMax,true,"");
                if(x.has("gate")){const V& g=x.get("gate");const std::string q="checkpoint "+c.id+".gate";only(g,q,{"yaw","tilt","up"});c.gate.on=true;
                    c.gate.yaw=whole(g,"yaw",q,0,359,0);c.gate.tilt=whole(g,"tilt",q,0,gate::TiltMax,0);c.gate.up=whole(g,"up",q,0,gate::UpMax,gate::UpDefault);}
                j.checkpoints.push_back(c);}}
        if(v.has("areas")){const V& l=v.get("areas");if(!l.isArray()||l.items().size()>AreasMax)bad("areas: at most 64");
            for(auto& x:l.items()){only(x,"areas",{"id","circle","polygon","y","capture","side"});if(!x.has("id"))bad("an area needs id");
                Area a;a.id=ident(x.get("id"),"areas.id");fresh(a.id,"areas");const std::string w="area "+a.id;
                if(x.has("circle")==x.has("polygon"))bad(w+" is a circle or a polygon");
                if(x.has("circle")){if(x.has("y"))bad(w+": y is for polygons");const V& c=x.get("circle");only(c,w+".circle",{"at","radius"});
                    if(!c.has("at")||!c.has("radius")){bad(w+".circle needs at and radius");}a.at=point(c.get("at"),w+".circle.at");a.radius=whole(c.get("radius"),w+".circle.radius",2,CircleMax);}
                else{a.circle=false;const V& p=x.get("polygon");if(!p.isArray()||p.items().size()<CornersMin||p.items().size()>CornersMax)bad(w+".polygon has 3 to 32 corners");
                    for(auto& k:p.items()){if(!k.isArray()||k.items().size()!=2)bad(w+".polygon: a corner is [x, z]");a.corners.push_back({coordinate(k.items()[0],w),coordinate(k.items()[1],w)});}
                    if(x.has("y")&&!x.get("y").isNull()){const V& y=x.get("y");if(!y.isArray()||y.items().size()!=2)bad(w+".y is [low, high]");
                        a.band=true;a.low=coordinate(y.items()[0],w+".y");a.high=coordinate(y.items()[1],w+".y");if(a.high<=a.low)bad(w+".y: high must be above low");}}
                a.capture=flag(x,"capture",w,false);a.side=whole(x,"side",w,1,SidesMax,0);if(a.side&&a.capture)bad(w+": a base is no capture zone");j.areas.push_back(a);}}
        if(v.has("objects")){const V& l=v.get("objects");if(!l.isArray()||l.items().size()>ObjectsMax)bad("objects: at most 1000");
            for(auto& x:l.items()){if(!x.isObject()||!x.has("id"))bad("an object needs id");
                Object o;o.id=ident(x.get("id"),"objects.id");fresh(o.id,"objects");const std::string w="object "+o.id;
                if(x.get("asset").isString()&&buildkinds::find(x.get("asset").string())){
                    only(x,w,{"id","asset","at","yaw","name","group"});if(!x.has("at"))bad(w+" needs at");
                    o.structure=x.get("asset").string();o.spawn.at=point(x.get("at"),w+".at");o.yaw=whole(x,"yaw",w,0,359,0);}
                else if(x.get("asset").isString()&&personkinds::is(x.get("asset").string())){
                    only(x,w,{"id","asset","at","yaw","lift","pose","looks","talk","walks","shine","name","group"});if(!x.has("at"))bad(w+" needs at");if(x.has("shine"))o.shine=ident(x.get("shine"),w+".shine");
                    o.person=x.get("asset").string();if(!characterKnown(o.person))bad(w+": this build has nobody called "+o.person);
                    o.spawn.at=point(x.get("at"),w+".at");o.yaw=whole(x,"yaw",w,0,359,0);o.lift=signedWhole(x,"lift",w,scenerykinds::LiftMin,scenerykinds::LiftMax);o.looks=flag(x,"looks",w,true);
                    if(x.has("pose")){const V& p=x.get("pose");if(!p.isString()||personkinds::pose(p.string())<0)bad(w+".pose: this build has no such pose");if(personkinds::pose(p.string()))o.pose=p.string();}
                    if(x.has("talk")){const V& t=x.get("talk");const std::string q=w+".talk";only(t,q,{"lines","answers","call","opens"});
                        const auto list=[&](const char* k,size_t most,size_t longest){std::vector<std::string> l;if(!t.has(k))return l;const V& a=t.get(k);if(!a.isArray()||a.items().size()>most)bad(q+"."+k+": at most "+std::to_string(most));for(auto& y:a.items())l.push_back(text(y,q+"."+k,longest,false));return l;};
                        o.talk.lines=list("lines",personkinds::LinesMax,personkinds::LineMax);o.talk.answers=list("answers",personkinds::AnswersMax,personkinds::AnswerMax);o.talk.call=text(t,"call",q,personkinds::CallMax,true,"");
                        if(t.has("opens")){o.talk.opens=ident(t.get("opens"),q+".opens");if(personkinds::shelf(o.talk.opens)<0)bad(q+".opens: this build has no such list");}
                        if(!o.talk.answers.empty()&&o.talk.lines.empty())bad(q+": answers need something to answer");}
                    if(x.has("walks")){o.walks=walksOf(x.get("walks"),w+".walks");const auto& g=o.walks;bool known=g.path.empty();for(auto& p:j.paths)known|=p.id==g.path;
                        if(draft){if(!known){o.walks={};}else if((g.told||g.as=="along")&&g.answer>o.talk.answers.size())o.walks.answer=0;}
                        else{if(!known)bad(w+".walks.path: "+g.path+" does not exist");if((g.told||g.as=="along")&&!o.talk.any())bad(w+".walks: they have nothing to say yet, so nobody can tell them to go");if(g.answer>o.talk.answers.size())bad(w+".walks: they take no answer "+std::to_string(g.answer));}}}
                else if(x.get("asset").isString()&&x.get("asset").string()==shotkinds::Asset){   // at: where it is itself, its height too; tilt: up
                    only(x,w,{"id","asset","at","yaw","tilt","seconds","move","lens","text","name","group"});if(!x.has("at"))bad(w+" needs at");
                    o.camera=true;o.spawn.at=point(x.get("at"),w+".at");o.yaw=whole(x,"yaw",w,0,359,0);o.tilt=signedWhole(x,"tilt",w,-shotkinds::TiltMax,shotkinds::TiltMax);
                    o.shot.seconds=whole(x,"seconds",w,shotkinds::SecondsMin,shotkinds::SecondsMax,shotkinds::SecondsDefault);o.shot.text=text(x,"text",w,shotkinds::TextMax,true,"");
                    if(x.has("move")){const V& m=x.get("move");if(!m.isString()||shotkinds::move(m.string())<0)bad(w+".move: this build knows no such one");o.shot.move=m.string();}
                    if(x.has("lens")){const V& m=x.get("lens");if(!m.isString()||shotkinds::lens(m.string())<0)bad(w+".lens is wide, normal or long");o.shot.lens=m.string();}}
                else if(x.get("asset").isString()&&x.get("asset").string()==signkinds::Asset){   // words in the world; with a yaw it stands that way, without one it turns to whoever reads it
                    only(x,w,{"id","asset","at","text","lift","size","tint","look","yaw","name","group"});if(!x.has("at"))bad(w+" needs at");auto& g=o.sign;
                    g.text=text(x,"text",w,signkinds::TextMax,false,"");if(signkinds::lines(g.text).empty())bad(w+".text: a sign says something");
                    o.spawn.at=point(x.get("at"),w+".at");o.lift=int(whole(x,"lift",w,0,unsigned(signkinds::LiftMax),unsigned(signkinds::LiftDefault)));g.size=whole(x,"size",w,signkinds::SizeMin,signkinds::SizeMax,signkinds::SizeDefault);
                    if(x.has("tint")){const V& t=x.get("tint");const int n=t.isString()?signkinds::tint(t.string()):-1;if(n<0)bad(w+".tint: this build knows no such colour");g.tint=unsigned(n);}
                    if(x.has("look")){const V& t=x.get("look");const int n=t.isString()?signkinds::look(t.string()):-1;if(n<0)bad(w+".look is light, board or arrow");g.look=signkinds::Looks[n].look;}
                    o.yaw=whole(x,"yaw",w,0,359,0);g.turns=!x.has("yaw")||g.look==signkinds::Look::Arrow;}
                else if(x.get("asset").isString()&&pickkinds::is(x.get("asset").string())){   // something to pick up: over its place, there again after a while
                    const auto* k=pickkinds::find(x.get("asset").string());if(!k)bad(w+": this build has no "+x.get("asset").string());const bool crystal=k->id==pickkinds::Id::Crystal;
                    if(crystal)only(x,w,{"id","asset","at","lift","back","worth","tint","name","group"});else only(x,w,{"id","asset","at","lift","back","first","name","group"});
                    if(!x.has("at"))bad(w+" needs at");
                    o.pick=k->name;o.spawn.at=point(x.get("at"),w+".at");o.lift=int(whole(x,"lift",w,0,unsigned(pickkinds::LiftMax),unsigned(pickkinds::LiftDefault)));
                    o.back=whole(x,"back",w,0,pickkinds::BackMax,k->back);if(o.back&&o.back<pickkinds::BackMin)bad(w+".back is 0 or 5 to 600 seconds");
                    if(crystal){o.worth=whole(x,"worth",w,pickkinds::WorthMin,pickkinds::WorthMax,pickkinds::WorthDefault);o.tint=pickkinds::Tints[0].id;if(x.has("tint")){const V& t=x.get("tint");if(!t.isString()||pickkinds::tint(t.string())<0)bad(w+".tint: this build knows no such colour");o.tint=t.string();}}
                    else o.first=flag(x,"first",w,false);}
                else if(x.get("asset").isString()&&scenerykinds::is(x.get("asset").string())){
                    only(x,w,{"id","asset","at","yaw","lift","tilt","size","shine","moves","name","group"});if(!x.has("at"))bad(w+" needs at");
                    if(x.has("moves")){o.moves=moves(x.get("moves"),w+".moves");if(movekinds::routed(o.moves)){bool known=false;for(auto& p:j.paths)known|=p.id==o.moves.path;if(!known&&!draft)bad(w+".moves.path: "+o.moves.path+" does not exist");}}
                    o.structure=x.get("asset").string();if(!scenerykinds::find(o.structure))bad(w+": this build has no "+o.structure);
                    o.spawn.at=point(x.get("at"),w+".at");o.yaw=whole(x,"yaw",w,0,359,0);o.lift=signedWhole(x,"lift",w,scenerykinds::LiftMin,scenerykinds::LiftMax);o.tilt=signedWhole(x,"tilt",w,-scenerykinds::TiltMax,scenerykinds::TiltMax);if(x.has("shine"))o.shine=ident(x.get("shine"),w+".shine");
                    if(x.has("size")){const auto* k=scenerykinds::find(o.structure);o.size=whole(x,"size",w,scenerykinds::SizeMin,scenerykinds::SizeMax,scenerykinds::SizeOwn);if(k->solid())bad(w+".size: only what nothing touches can be of another size");if(o.size>scenerykinds::sizeMost(*k))bad(w+".size: at most 100 m");}}
                else if(x.get("asset").isString()&&vehiclekinds::find(x.get("asset").string())){
                    only(x,w,{"id","asset","at","yaw","machine","name","group"});if(!x.has("at"))bad(w+" needs at");
                    o.vehicle=x.get("asset").string();o.spawn.at=point(x.get("at"),w+".at");o.yaw=whole(x,"yaw",w,0,359,0);
                    if(x.has("machine")){const V& m=x.get("machine");const std::string q=w+".machine";only(m,q,{"jets","wings","hover","wheels","train","changes"});o.machine.changes=flag(m,"changes",q,false);o.machine.train=whole(m,"train",q,0,forcekinds::TrainMost,0);
                        o.machine.jets=whole(m,"jets",q,0,forcekinds::JetsMax,0);o.machine.wings=flag(m,"wings",q,false);o.machine.hover=flag(m,"hover",q,false);o.machine.wheels=whole(m,"wheels",q,forcekinds::WheelsMin,forcekinds::WheelsMax,forcekinds::WheelsOwn);}}
                else if(const auto* f=x.get("asset").isString()?forcekinds::find(x.get("asset").string()):nullptr){
                    const bool door=f->id==forcekinds::Id::Portal;if(door)only(x,w,{"id","asset","at","radius","strength","yaw","tilt","lift","to","name","group"});
                    else if(f->aimed)only(x,w,{"id","asset","at","radius","strength","yaw","tilt","name","group"});else only(x,w,{"id","asset","at","radius","strength","name","group"});
                    if(!x.has("at"))bad(w+" needs at");
                    o.force=f->name;o.spawn.at=point(x.get("at"),w+".at");o.spawn.spread=whole(x,"radius",w,forcekinds::RadiusMin,door?forcekinds::PortalWide:forcekinds::RadiusMax,f->radius);o.strength=whole(x,"strength",w,f->low,f->high,f->strength);
                    if(door){o.tilt=signedWhole(x,"tilt",w,-forcekinds::PortalTilt,forcekinds::PortalTilt);o.lift=int(whole(x,"lift",w,0,unsigned(forcekinds::PortalHigh),0));if(x.has("to"))o.leads=ident(x.get("to"),w+".to");}
                    if(f->aimed){o.yaw=whole(x,"yaw",w,0,359,0);if(forcekinds::steep(f->id))o.tilt=int(whole(x,"tilt",w,0,forcekinds::TiltMax,forcekinds::TiltDefault));else if(x.has("tilt")&&!door)bad(w+": only a launch pad or a cannon has a tilt");}}
                else if(x.get("asset").isString()&&skykinds::find(x.get("asset").string())){
                    only(x,w,{"id","asset","at","radius","name","group"});if(!x.has("at"))bad(w+" needs at");
                    o.weather=x.get("asset").string();o.spawn.at=point(x.get("at"),w+".at");o.spawn.spread=whole(x,"radius",w,skykinds::RadiusMin,skykinds::RadiusMax,skykinds::RadiusDefault);}
                else if(x.get("asset").isString()&&cargokinds::find(x.get("asset").string())){
                    const bool own=cargokinds::own(x.get("asset").string());   // each player's own: several of it, and it may come back
                    if(own)only(x,w,{"id","asset","at","count","back","name","group"});else only(x,w,{"id","asset","at","name","group"});
                    if(!x.has("at"))bad(w+" needs at");
                    o.cargo=x.get("asset").string();o.spawn.at=point(x.get("at"),w+".at");
                    if(own){o.spawn.count=whole(x,"count",w,1,cargokinds::CountMax,1);if(x.has("back")&&whole(x,"back",w,0,cargokinds::BackMax,0)){o.back=whole(x,"back",w,cargokinds::BackMin,cargokinds::BackMax,0);}}}
                else{only(x,w,{"id","asset","count","at","behaviour","spread","options","name","group"});o.spawn=spawnOf(x,w,"asset");}
                o.name=text(x,"name",w,NameMax,true,"");if(x.has("group"))o.group=ident(x.get("group"),w+".group");j.objects.push_back(o);}}
        {const V& l=v.get("stages");if(!l.isArray()||l.items().empty()||l.items().size()>StagesMax)bad("stages: 1 to 32");
            for(auto& x:l.items()){only(x,"stages",{"id","any","objectives"});if(!x.has("id")||!x.has("objectives"))bad("a stage needs id and objectives");
                Stage st;st.id=ident(x.get("id"),"stages.id");fresh(st.id,"stages");st.any=flag(x,"any","stage "+st.id,false);
                const V& o=x.get("objectives");if(!o.isArray()||(o.items().empty()&&!draft)||o.items().size()>ObjectivesMax)bad("stage "+st.id+": 1 to 8 objectives");
                for(auto& y:o.items())st.objectives.push_back(objective(y,"stage "+st.id));
                j.stages.push_back(st);}}
        if(v.has("finish")&&!v.get("finish").isNull()){const V& f=v.get("finish");only(f,"finish",{"at","radius"});if(!f.has("at"))bad("finish needs at");
            Zone z;z.at=point(f.get("at"),"finish.at");z.radius=whole(f,"radius","finish",ZoneMin,ZoneMax,10);j.finish=z;}
        if(v.has("restrictions")){const V& l=v.get("restrictions");if(!l.isArray()||l.items().size()>RestrictionsMax)bad("restrictions: at most 16");
            for(auto& x:l.items()){
                if(!x.isObject()||!x.has("rule")||!x.get("rule").isString())bad("a restriction needs a rule");
                const std::string name=x.get("rule").string();
                for(auto p:Phase2Rules)if(name==p)bad("rule "+name+" is not checkable in this build");
                Restriction r;bool known=false;for(unsigned i=0;i<8;++i)if(name==ruleName(Rule(i))){r.rule=Rule(i);known=true;}
                if(!known)bad("unknown rule \""+name+"\"");
                const std::string w="rule "+name;
                if(x.has("on"))r.on=On(pick(x.get("on"),w+".on",OnNames));
                if(x.has("who")){const V& k=x.get("who");if(!k.isString()||(k.string()!="each"&&k.string()!="team"))bad(w+".who must be each or team");r.team=k.string()=="team";}
                if(r.rule==Rule::TimeLimit){only(x,w,{"rule","on","who","seconds","penalty"});if(!x.has("seconds"))bad(w+" needs seconds");r.seconds=whole(x.get("seconds"),w+".seconds",1,SecondsMax);}
                else if(r.rule==Rule::MinCases){only(x,w,{"rule","on","who","cases","penalty"});if(!x.has("cases"))bad(w+" needs cases");r.cases=whole(x.get("cases"),w+".cases",1,CasesMax);}
                else only(x,w,{"rule","on","who","penalty"});
                if(r.on==On::Penalty){if(!x.has("penalty"))bad(w+": a penalty needs penalty (seconds)");r.penalty=whole(x.get("penalty"),w+".penalty",1,PenaltyMax);}
                else if(x.has("penalty"))bad(w+": penalty is only for on: penalty");
                if(r.rule==Rule::Corridor&&!(j.line&&j.line->mustFollow))bad("rule corridor needs a route with must_follow");
                for(auto& o:j.restrictions)if(o.rule==r.rule)bad(w+" is given twice");
                j.restrictions.push_back(r);}}
        if(v.has("triggers")){const V& l=v.get("triggers");if(!l.isArray()||l.items().size()>TriggersMax)bad("triggers: at most 500");
            for(auto& x:l.items()){only(x,"triggers",{"id","when","also","who","once","every","pick","do"});if(!x.has("id")||!x.has("when")||!x.has("do"))bad("a trigger needs id, when and do");
                Trigger t;t.id=ident(x.get("id"),"triggers.id");fresh(t.id,"triggers");const std::string w="trigger "+t.id;
                t.when=when(x.get("when"),w+".when");
                if(x.has("who"))t.who=Who(pick(x.get("who"),w+".who",WhoNames));
                t.once=flag(x,"once",w,true);t.every=x.has("every")?whole(x.get("every"),w+".every",0,3600):0;
                if(t.once&&t.every)bad(w+": every is for once: false");
                if(!t.once&&!t.every)bad(w+": once: false needs every (10 to 3600 s)");
                t.pick=flag(x,"pick",w,false);
                if(x.has("also")){const V& a=x.get("also");if(!a.isArray()||a.items().empty()||a.items().size()>AlsoMax)bad(w+".also: 1 to 7 conditions");
                    for(auto& y:a.items())t.also.push_back(when(y,w+".also"));
                    if(!t.once)bad(w+": also is for once: true");
                    if(!canWait(t.when.kind))bad(w+": also goes with enter, checkpoint, stage, after, cleared, talk, picked or crystals");
                    for(auto& y:t.also)if(!canWait(y.kind))bad(w+".also: enter, checkpoint, stage, after, cleared, talk, picked or crystals");}
                const V& d=x.get("do");if(!d.isArray()||d.items().empty()||d.items().size()>ActionsMax)bad(w+".do: 1 to 8 actions");
                for(auto& y:d.items()){
                    if(y.isObject()&&y.has("move")){   // the pieces it tells to move, each as an action of its own
                        only(y,w+".do",{"move","where"});const V& l=y.get("move");if(!l.isArray()||l.items().empty())bad(w+".do.move lists pieces of scenery");
                        if(y.has("where"))pick(y.get("where"),w+".do.where",WhereNames);   // (it moves for everyone, whatever this says)
                        std::set<std::string> once;for(auto& i:l.items()){const auto id=ident(i,w+".do.move");if(!once.insert(id).second)bad(w+".do.move: "+id+" twice");
                            const Object* o=nullptr;for(auto& x:j.objects)if(x.id==id)o=&x;
                            if(draft&&(!o||!o->moves.any()))continue;
                            if(!o||!o->moves.any())bad(w+": "+id+" is no piece of scenery that moves");
                            Action a;a.kind=ActionKind::Move;a.where=Where::Team;a.object=id;t.actions.push_back(a);}
                        continue;}
                    if(y.isObject()&&y.has("show")){   // the cameras it shows, one after the other, each as an action of its own
                        only(y,w+".do",{"show","where"});const V& l=y.get("show");if(!l.isArray()||l.items().empty())bad(w+".do.show lists cameras");
                        const auto where=y.has("where")?Where(pick(y.get("where"),w+".do.where",WhereNames)):Where::Self;std::set<std::string> once;
                        for(auto& i:l.items()){const auto id=ident(i,w+".do.show");if(!once.insert(id).second)bad(w+".do.show: "+id+" twice");
                            const Object* o=nullptr;for(auto& x:j.objects)if(x.id==id)o=&x;
                            if(draft&&(!o||!o->camera))continue;
                            if(!o||!o->camera)bad(w+": "+id+" is no camera");
                            Action a;a.kind=ActionKind::Show;a.where=where;a.object=id;t.actions.push_back(a);}
                        continue;}
                    if(!y.isObject()||!y.has("place")){t.actions.push_back(action(y,w+".do"));continue;}
                    // The objects it places, each as a spawn action of its own.
                    only(y,w+".do",{"place","where"});const V& l=y.get("place");if(!l.isArray()||l.items().empty())bad(w+".do.place lists objects");
                    const auto where=y.has("where")?Where(pick(y.get("where"),w+".do.where",WhereNames)):Where::Self;std::set<std::string> once;
                    for(auto& i:l.items()){const auto id=ident(i,w+".do.place");if(!once.insert(id).second)bad(w+".do.place: "+id+" twice");
                        const Object* o=nullptr;for(auto& x:j.objects)if(x.id==id)o=&x;
                        if(draft&&(!o||o->fixed()))continue;   // gone, or another thing has its name now
                        if(!o)bad(w+": object "+id+" does not exist");
                        if(!o->structure.empty())bad(w+": "+id+" is a structure: it stands without a trigger");
                        if(!o->cargo.empty())bad(w+": "+id+" is cargo: it lies there without a trigger");
                        if(!o->vehicle.empty())bad(w+": "+id+" is a vehicle: it stands there without a trigger");
                        if(!o->weather.empty())bad(w+": "+id+" is weather: it is there without a trigger");
                        if(!o->force.empty())bad(w+": "+id+" is a force: it is there without a trigger");
                        if(!o->person.empty())bad(w+": "+id+" stands there without a trigger");
                        if(o->camera)bad(w+": "+id+" is a camera: show it");
                        if(!o->pick.empty())bad(w+": "+id+" lies there without a trigger");
                        if(!o->sign.text.empty())bad(w+": "+id+" is a sign: it stands there without a trigger");
                        Action a=o->spawn;a.where=where;a.object=id;t.actions.push_back(a);}}
                bool tells=!t.actions.empty();for(auto& a:t.actions)tells&=a.kind==ActionKind::Move||a.kind==ActionKind::Back;   // a lift may be called again after a second, and whoever walks into the wrong place twice is sent back twice
                if(t.every&&t.every<EveryMin&&!tells)bad(w+".every must be 0 or 10 to 3600");
                if(t.pick){unsigned n=0;for(auto& a:t.actions)n+=a.kind==ActionKind::Spawn;if(n<2)bad(w+": pick needs two things it places");if(!t.once)bad(w+": pick is for once: true");}
                j.triggers.push_back(t);}}
        // References.
        if(!draft){
        auto cp=[&](const std::string& id,const std::string& w){for(auto& c:j.checkpoints)if(c.id==id)return;bad(w+": checkpoint "+id+" does not exist");};
        auto area=[&](const std::string& id,const std::string& w){for(auto& a:j.areas)if(a.id==id)return;bad(w+": area "+id+" does not exist");};
        auto stage=[&](const std::string& id,const std::string& w){for(auto& s:j.stages)if(s.id==id)return;bad(w+": stage "+id+" does not exist");};
        auto person=[&](const std::string& id,unsigned answer,const std::string& w){const auto* o=personOf(j,id);if(!o)bad(w+": there is nobody called "+id);if(!o->talk.any())bad(w+": "+id+" has nothing to say yet");if(answer>o->talk.answers.size())bad(w+": "+id+" takes no answer "+std::to_string(answer));};
        auto walker=[&](const std::string& id,const std::string& w){const auto* o=personOf(j,id);if(!o)bad(w+": there is nobody called "+id);if(!o->walks.any()&&!draft)bad(w+": "+id+" stays where they are");const auto* b=bringOf(j,id);const std::string to=b?b->area:"";if(!draft&&!getsThere(j,*o,to))bad(w+": the way of "+id+(to.empty()?std::string(" has no end"):" never comes to "+to));};
        auto crystals=[&](const std::string& tint,unsigned count,const std::string& w){   // enough of them, if they do not come back
            const unsigned n=crystalsOf(j,tint);if(!n)bad(w+": there are no "+(tint==pickkinds::Any?std::string():tint+" ")+"crystals");
            bool back=false;for(auto& o:j.objects)back|=!o.tint.empty()&&o.back&&(tint==pickkinds::Any||o.tint==tint);
            if(!back&&count>n)bad(w+": there are only "+std::to_string(n)+" crystals to collect");};
        for(auto& st:j.stages)for(auto& o:st.objectives){const std::string w="stage "+st.id;
            for(auto& c:o.checkpoints)cp(c,w);
            if(o.kind==ObjectiveKind::Follow&&!j.line)bad(w+": follow needs a route");
            if(o.kind==ObjectiveKind::Deliver){if(o.to=="finish"){if(!j.finish)bad(w+": deliver to the finish needs a finish");}else cp(o.to,w);}
            if(o.kind==ObjectiveKind::Survive&&!o.area.empty())area(o.area,w);
            if(o.kind==ObjectiveKind::Hold){area(o.area,w);if(o.players>j.teamMax)bad(w+": hold needs more players than the team may have");}
            if(o.kind==ObjectiveKind::Points){bool any=!j.checkpoints.empty()||shoots(j)||o.crate||!o.chase.empty()||crystalsOf(j);for(auto& a:j.areas)any|=a.capture;for(auto& t:j.triggers)for(auto& a:t.actions)any|=a.kind==ActionKind::Spawn||a.kind==ActionKind::BossTrap||a.kind==ActionKind::Arena;
                if(!any)bad(w+": nothing gives points: add a capture zone, a checkpoint, crystals or enemies");}
            if(!o.chase.empty())for(auto m:j.modes)if(!racing(m))bad(w+": who catch each other play against each other: a race, not a convoy");
            if(o.crate)for(unsigned n=1;n<=o.sides;++n){bool has=false;for(auto& a:j.areas)has|=a.side==n;if(!has)bad(w+": crates to steal need a base for every side");}
            if(o.kind==ObjectiveKind::Talk)person(o.to,0,w);
            if(o.kind==ObjectiveKind::Bring){if(o.area=="finish"){if(!j.finish)bad(w+": bring to the finish needs a finish");}else cp(o.area,w);walker(o.to,w);if(bringOf(j,o.to)->area!=o.area)bad(w+": "+o.to+" can only be brought to one place");}
            if(o.kind==ObjectiveKind::Escort){bool goes=false;for(auto& x:j.objects)goes|=x.id==o.to&&movekinds::routed(x.moves)&&x.moves.with;if(!goes)bad(w+": "+o.to+" is nothing that goes along with somebody");}
            if(o.kind==ObjectiveKind::Collect)crystals(o.to,o.cases,w);
            if(o.kind==ObjectiveKind::Story&&!j.story)bad(w+": the story objective is for a story job");
            if(o.kind==ObjectiveKind::Defeat){bool ok=false,spawn=false;
                for(auto& t:j.triggers)if(t.id==o.trigger)for(auto& a:t.actions){if(a.kind==ActionKind::BossTrap||a.kind==ActionKind::Arena)ok=true;if(a.kind==ActionKind::Spawn)spawn=true;}
                // A spawn trap's defeat: every group of it beaten, its waves and respawns too.
                if(!ok&&!spawn)bad(w+": defeat names "+o.trigger+", which is not a trigger with a boss trap, an arena or a spawn");}}
        for(auto& t:j.triggers){const std::string w="trigger "+t.id;
            std::vector<When> all{t.when};all.insert(all.end(),t.also.begin(),t.also.end());
            for(auto& x:all){
                if(x.kind==WhenKind::Enter||x.kind==WhenKind::Leave)area(x.ref,w);
                if(x.kind==WhenKind::Checkpoint)cp(x.ref,w);
                if(x.kind==WhenKind::Talk)person(x.ref,x.answer,w);
                if(x.kind==WhenKind::Arrived)walker(x.ref,w);
                if(x.kind==WhenKind::Picked&&pickIndex(j,x.ref)<0)bad(w+": "+x.ref+" is nothing to pick up");
                if(x.kind==WhenKind::Crystals)crystals(x.ref,x.cases,w);
                if(x.kind==WhenKind::StageStart||x.kind==WhenKind::StageEnd)stage(x.ref,w);}
            if(t.when.kind==WhenKind::Near){bool places=false;for(auto& a:t.actions)places|=a.kind==ActionKind::Spawn;if(!places)bad(w+": near needs something it places");}
            for(auto& c:all)if(c.kind==WhenKind::Cleared){bool spawn=false;   // another trigger that places something
                if(c.ref==t.id)bad(w+": cleared names its own trigger");
                for(auto& x:j.triggers)if(x.id==c.ref)for(auto& a:x.actions)spawn|=a.kind==ActionKind::Spawn;
                if(!spawn)bad(w+": cleared names "+c.ref+", which is not a trigger with a spawn");}
            for(auto& a:t.actions)if(a.kind==ActionKind::Stage)stage(a.stage,w);
            std::vector<std::string> paths;for(auto& x:j.paths)paths.push_back(x.id);
            for(auto& a:t.actions)if(a.kind==ActionKind::Spawn)if(auto why=trapopts::check(a.options,a.spawn,a.behaviour,&paths);!why.empty())bad(w+": "+why);}
        {std::vector<std::string> paths;for(auto& x:j.paths)paths.push_back(x.id);
         for(auto& o:j.objects)if(!o.fixed())if(auto why=trapopts::check(o.spawn.options,o.spawn.spawn,o.spawn.behaviour,&paths);!why.empty())bad("object "+o.id+": "+why);}}
        if(!draft&&peopleOf(j)>personkinds::PeopleMax)bad("at most "+std::to_string(personkinds::PeopleMax)+" people");
        adopt(j);if(j.objects.size()>ObjectsMax)bad("objects: at most 1000");
        if(!draft&&vehiclesOf(j)>vehiclekinds::Most)bad("objects: at most 8 vehicles");
        if(!draft&&weatherOf(j)>skykinds::Most)bad("objects: at most 6 of weather");
        if(!draft&&camerasOf(j)>shotkinds::Most)bad("objects: at most 40 cameras");
        if(!draft&&signsOf(j)>signkinds::Most)bad("objects: at most 100 signs");
        if(!draft&&picksOf(j)>pickkinds::Most)bad("objects: at most 300 things to pick up");
        if(!draft&&forcesOf(j)>forcekinds::Most)bad("objects: at most 64 forces");
        for(auto& o:j.objects)if(!o.leads.empty()){bool there=false;for(auto& x:j.objects)if(x.id==o.leads&&x.id!=o.id)if(const auto* f=forcekinds::find(x.force))there|=f->id==forcekinds::Id::Portal;if(!there&&!draft)bad("object "+o.id+": it leads to "+o.leads+", which is no other portal");}
        if(!draft&&gearOf(j)>cargokinds::GearMost)bad("objects: at most 60 of arms and gear");
        if(j.story){unsigned n=0,first=0;
            for(size_t i=0;i<j.stages.size();++i)for(auto& o:j.stages[i].objectives)if(o.kind==ObjectiveKind::Story){++n;if(i==0)++first;}
            if(n!=1||first!=1)bad("a story job has one story objective, in its first stage");}
        j.format=formatOf(j);
        if(j.id.empty()&&!draft)j.id=localId(j);
        return j;
    }catch(const Bad& e){if(why)*why=e.what();return std::nullopt;}
}

// ---- The canonical form -----------------------------------------------------------------------------------------------
namespace {
using json::quote;
std::string num(double d){
    char b[48];std::snprintf(b,sizeof b,"%.2f",std::round(d/Quantum)*Quantum);std::string s=b;
    if(s.find('.')!=std::string::npos){while(s.back()=='0')s.pop_back();if(s.back()=='.')s.pop_back();}
    if(s=="-0")s="0";
    return s;
}
std::string pt(const Point& p){return "["+num(p.x)+","+num(p.y)+","+num(p.z)+"]";}
std::string b(bool v){return v?"true":"false";}
std::string u(unsigned v){return std::to_string(v);}
std::string authorJson(const Author& a){return "{\"key\":"+quote(a.key)+",\"name\":"+quote(a.name)+"}";}
std::string objectiveJson(const Objective& o){
    switch(o.kind){
    case ObjectiveKind::Reach:{std::string l;for(auto& c:o.checkpoints){if(!l.empty())l+=",";l+=quote(c);}
        return "{\"reach\":["+l+"],\"order\":"+b(o.order)+",\"by\":\""+(o.all?"all":"any")+"\"}";}
    case ObjectiveKind::Follow:return "{\"follow\":true}";
    case ObjectiveKind::Deliver:return "{\"deliver\":{\"cases\":"+u(o.cases)+",\"to\":"+quote(o.to)+(o.all?",\"each\":true":"")+(o.care?",\"condition\":"+u(o.care):std::string())+"}}";
    case ObjectiveKind::Defeat:return "{\"defeat\":"+quote(o.trigger)+"}";
    case ObjectiveKind::Outlast:return "{\"outlast\":true}";
    case ObjectiveKind::Talk:return "{\"talk\":"+quote(o.to)+"}";
    case ObjectiveKind::Escort:return "{\"escort\":"+quote(o.to)+"}";
    case ObjectiveKind::Bring:return "{\"bring\":"+quote(o.to)+",\"to\":"+quote(o.area)+"}";
    case ObjectiveKind::Collect:return "{\"collect\":"+quote(o.to)+",\"count\":"+u(o.cases)+"}";
    case ObjectiveKind::Survive:return "{\"survive\":{\"seconds\":"+u(o.seconds)+",\"in\":"+(o.area.empty()?std::string("null"):quote(o.area))+"}}";
    case ObjectiveKind::Hold:return "{\"hold\":{\"area\":"+quote(o.area)+",\"players\":"+u(o.players)+",\"seconds\":"+u(o.seconds)+"}}";
    case ObjectiveKind::Points:return "{\"points\":{\"to\":"+u(o.cases)+",\"seconds\":"+u(o.seconds)+",\"teams\":"+u(o.sides)+(o.factions?",\"factions\":true":"")+",\"back\":"+u(o.back)+(o.crate?",\"crate\":"+u(o.crate):std::string())+(o.chase.empty()?std::string():",\"catch\":\""+o.chase+"\""+(o.hide?",\"hide\":true":"")+",\"lead\":"+u(o.lead))+"}}";
    case ObjectiveKind::Story:return "{\"story\":true}";}
    return "{}";
}
std::string whenJson(const When& w){
    switch(w.kind){
    case WhenKind::Enter:return "{\"enter\":"+quote(w.ref)+"}";
    case WhenKind::Leave:return "{\"leave\":"+quote(w.ref)+"}";
    case WhenKind::Checkpoint:return "{\"checkpoint\":"+quote(w.ref)+"}";
    case WhenKind::StageStart:return "{\"stage\":"+quote(w.ref)+",\"at\":\"start\"}";
    case WhenKind::StageEnd:return "{\"stage\":"+quote(w.ref)+",\"at\":\"end\"}";
    case WhenKind::After:return "{\"after\":"+u(w.seconds)+",\"since\":\""+(w.sinceStage?"stage":"start")+"\"}";
    case WhenKind::Down:return "{\"down\":true}";
    case WhenKind::Caught:return "{\"caught\":true}";
    case WhenKind::CasesBelow:return "{\"cases_below\":"+u(w.cases)+"}";
    case WhenKind::Cleared:return "{\"cleared\":"+quote(w.ref)+(w.beaten?",\"beaten\":"+u(w.beaten):std::string())+"}";
    case WhenKind::Talk:return "{\"talk\":"+quote(w.ref)+(w.answer?",\"answer\":"+u(w.answer):std::string())+"}";
    case WhenKind::Picked:return "{\"picked\":"+quote(w.ref)+"}";
    case WhenKind::Arrived:return "{\"arrived\":"+quote(w.ref)+"}";
    case WhenKind::Crystals:return "{\"crystals\":"+quote(w.ref)+",\"count\":"+u(w.cases)+"}";
    case WhenKind::Near:return "{\"near\":"+u(w.metres)+"}";}
    return "{}";
}
// Only what is not as its kind begins, but for how it moves and how long it takes.
std::string movesJson(const movekinds::Moves& m){
    const auto* k=movekinds::find(m.as);auto i=[](int v){return std::to_string(v);};
    if(k&&k->how==motion::How::Route)return "{\"as\":"+quote(m.as)+",\"path\":"+quote(m.path)+",\"pace\":"+u(m.pace)+(m.level?",\"level\":true":"")+(m.train?",\"train\":true":"")+(m.with?",\"with\":"+u(m.with):"")+(m.wait?",\"wait\":"+u(m.wait):"")+(m.after?",\"after\":"+u(m.after):"")+"}";
    return "{\"as\":"+quote(m.as)+(m.on?",\"on\":"+i(m.on):"")+(m.side?",\"side\":"+i(m.side):"")+(m.up?",\"up\":"+i(m.up):"")+(k&&m.turn!=k->turn?",\"turn\":"+i(m.turn):"")+(m.far?",\"far\":true":"")
        +",\"seconds\":"+u(m.seconds)+(m.wait?",\"wait\":"+u(m.wait):"")+(m.after?",\"after\":"+u(m.after):"")+"}";}
std::string alsoJson(const Trigger& t){if(t.also.empty())return {};std::string o=",\"also\":[";for(size_t i=0;i<t.also.size();++i)o+=(i?",":"")+whenJson(t.also[i]);return o+"]";}
std::string actionJson(const Action& a){
    std::string k=std::string("\"")+actionName(a.kind)+"\":",p;
    switch(a.kind){
    case ActionKind::Message:case ActionKind::Succeed:case ActionKind::Fail:p=quote(a.text);break;
    case ActionKind::Marker:p="{\"at\":"+pt(a.at)+",\"seconds\":"+u(a.seconds)+"}";break;
    case ActionKind::Rain:p="{\"seconds\":"+u(a.seconds)+"}";break;
    case ActionKind::Song:p=u(a.song);break;
    case ActionKind::Light:p="{\"to\":"+quote(a.light)+",\"seconds\":"+u(a.seconds)+"}";break;
    case ActionKind::BossTrap:p="{\"boss\":"+quote(a.boss)+",\"at\":"+pt(a.at)+"}";break;
    case ActionKind::MuleTrap:p="{\"count\":"+u(a.count)+",\"at\":"+pt(a.at)+"}";break;
    case ActionKind::Spawn:case ActionKind::Move:case ActionKind::Show:break;   // written as `place`, `move` and `show`, several together (write)
    case ActionKind::Arena:p="{\"replay\":"+u(a.replay)+"}";break;
    case ActionKind::Catcher:case ActionKind::Alarm:case ActionKind::Back:p="true";break;
    case ActionKind::MulesTo:p="{\"east\":"+u(a.east)+"}";break;
    case ActionKind::Stage:p=quote(a.stage);break;}
    return "{"+k+p+",\"where\":\""+WhereNames[size_t(a.where)]+"\"}";
}
// The whole form; `rules`: without name, text, author, forked_from, version; `id`: with the id.
std::string write(const Job& given,bool rules,bool id){
    Job j=given;adopt(j);
    std::string o="{\"format\":"+u(formatOf(j)>FormatPlain?formatOf(j):std::min(j.format,FormatPlain));
    if(id)o+=",\"id\":"+quote(j.id);
    if(!rules){o+=",\"version\":"+u(j.version)+",\"author\":"+(j.author?authorJson(*j.author):"null");
        o+=",\"forked_from\":"+(j.forkedFrom?"{\"id\":"+quote(j.forkedFrom->id)+",\"version\":"+u(j.forkedFrom->version)+",\"author\":"+authorJson(j.forkedFrom->author)+"}":std::string("null"));
        o+=",\"name\":"+quote(j.name)+",\"text\":"+quote(j.text);}
    o+=j.story?",\"kind\":\"story\",\"content\":{\"catalogue\":"+quote(j.contentRef.catalogue)+",\"entry\":"+quote(j.contentRef.entry)+"},\"modes\":[":",\"kind\":\"player\",\"content\":null,\"modes\":[";
    {auto modes=j.modes;std::sort(modes.begin(),modes.end());   // the document's order, whatever the maker's: the same job is the same text
     for(size_t i=0;i<modes.size();++i)o+=std::string(i?",":"")+"\""+ModeNames[size_t(modes[i])]+"\"";}
    o+="],\"team\":{\"min\":"+u(j.teamMin)+",\"max\":"+u(j.teamMax)+"}";
    if(j.start.anywhere)o+=",\"start\":null";
    else{o+=",\"start\":{\"at\":"+pt(j.start.at)+(j.start.region?",\"region\":"+u(j.start.region):std::string())+",\"radius\":"+u(j.start.radius)+",\"cases\":"+u(j.start.cases)+",\"give\":[";
        for(size_t i=0;i<j.start.give.size();++i)o+=std::string(i?",":"")+"{\"item\":"+quote(j.start.give[i].item)+",\"count\":"+u(j.start.give[i].count)+"}";
        o+="],\"countdown\":"+b(j.start.countdown)+"}";}
    o+=",\"route\":"+(j.line?"{\"points\":"+quote(j.line->points)+",\"width\":"+u(j.line->width)+",\"must_follow\":"+b(j.line->mustFollow)+",\"grace\":"+u(j.line->grace)+"}":std::string("null"));
    o+=",\"paths\":[";
    for(size_t i=0;i<j.paths.size();++i){auto& x=j.paths[i];o+=std::string(i?",":"")+"{\"id\":"+quote(x.id)+",\"points\":"+quote(x.points)+",\"mode\":\""+pathModeName(x.mode)+"\"}";}
    o+="]";
    o+=",\"checkpoints\":[";
    for(size_t i=0;i<j.checkpoints.size();++i){auto& c=j.checkpoints[i];o+=std::string(i?",":"")+"{\"id\":"+quote(c.id)+",\"at\":"+pt(c.at)+",\"radius\":"+u(c.radius)+",\"name\":"+quote(c.name)
        +(c.gate.on?",\"gate\":{\"yaw\":"+u(c.gate.yaw)+",\"tilt\":"+u(c.gate.tilt)+",\"up\":"+u(c.gate.up)+"}":std::string())+"}";}
    o+="],\"areas\":[";
    for(size_t i=0;i<j.areas.size();++i){auto& a=j.areas[i];o+=std::string(i?",":"")+"{\"id\":"+quote(a.id);
        if(a.circle)o+=",\"circle\":{\"at\":"+pt(a.at)+",\"radius\":"+u(a.radius)+"}"+(a.capture?",\"capture\":true":"")+(a.side?",\"side\":"+u(a.side):"")+"}";
        else{o+=",\"polygon\":[";for(size_t k=0;k<a.corners.size();++k)o+=std::string(k?",":"")+"["+num(a.corners[k][0])+","+num(a.corners[k][1])+"]";
            o+="],\"y\":"+(a.band?"["+num(a.low)+","+num(a.high)+"]":std::string("null"))+(a.capture?",\"capture\":true":"")+(a.side?",\"side\":"+u(a.side):"")+"}";}}
    o+="],\"objects\":[";
    for(size_t i=0;i<j.objects.size();++i){auto& x=j.objects[i];auto& a=x.spawn;
        if(!x.structure.empty()||!x.vehicle.empty()){o+=std::string(i?",":"")+"{\"id\":"+quote(x.id)+",\"asset\":"+quote(x.structure.empty()?x.vehicle:x.structure)+",\"at\":"+pt(a.at)+",\"yaw\":"+u(x.yaw)+(x.lift?",\"lift\":"+std::to_string(x.lift):std::string())+(x.tilt?",\"tilt\":"+std::to_string(x.tilt):std::string())+(x.size!=scenerykinds::SizeOwn?",\"size\":"+u(x.size):std::string())+(x.shine.empty()?std::string():",\"shine\":"+quote(x.shine))+(x.moves.any()?",\"moves\":"+movesJson(x.moves):std::string());
            if(!x.machine.plain()){const auto& m=x.machine;std::string q;auto put=[&](const std::string& t){q+=(q.empty()?"":",")+t;};
                if(m.jets){put("\"jets\":"+u(m.jets));}if(m.wings){put("\"wings\":true");}if(m.hover){put("\"hover\":true");}if(m.wheels!=forcekinds::WheelsOwn)put("\"wheels\":"+u(m.wheels));
                if(m.train){put("\"train\":"+u(m.train));}if(m.changes)put("\"changes\":true");
                o+=",\"machine\":{"+q+"}";}
            if(!rules)o+=(x.name.empty()?std::string():",\"name\":"+quote(x.name))+(x.group.empty()?std::string():",\"group\":"+quote(x.group));
            o+="}";continue;}
        if(!x.person.empty()){o+=std::string(i?",":"")+"{\"id\":"+quote(x.id)+",\"asset\":"+quote(x.person)+",\"at\":"+pt(a.at)+",\"yaw\":"+u(x.yaw)+(x.lift?",\"lift\":"+std::to_string(x.lift):std::string())+(x.pose.empty()?std::string():",\"pose\":"+quote(x.pose))+(x.looks?"":",\"looks\":false")+(x.shine.empty()?std::string():",\"shine\":"+quote(x.shine));
            if(!(x.talk==personkinds::Talk())){const auto list=[&](const std::vector<std::string>& l){std::string t="[";for(auto& y:l)t+=(t.size()>1?",":"")+quote(y);return t+"]";};
                o+=",\"talk\":{\"lines\":"+list(x.talk.lines)+",\"answers\":"+list(x.talk.answers)+",\"call\":"+quote(x.talk.call)+(x.talk.opens.empty()?std::string():",\"opens\":"+quote(x.talk.opens))+"}";}
            if(const auto& g=x.walks;g.any())o+=",\"walks\":{\"as\":"+quote(g.as)+(g.as=="about"?",\"within\":"+u(g.within):g.as=="route"?",\"path\":"+quote(g.path):std::string())+(g.pace!="walk"?",\"pace\":"+quote(g.pace):std::string())+(g.wait?",\"wait\":"+u(g.wait):std::string())+(g.told?",\"told\":true":"")+(g.answer?",\"answer\":"+u(g.answer):std::string())+(g.guides?",\"guides\":true":"")+"}";
            if(!rules)o+=(x.name.empty()?std::string():",\"name\":"+quote(x.name))+(x.group.empty()?std::string():",\"group\":"+quote(x.group));
            o+="}";continue;}
        if(x.camera){o+=std::string(i?",":"")+"{\"id\":"+quote(x.id)+",\"asset\":"+quote(shotkinds::Asset)+",\"at\":"+pt(a.at)+",\"yaw\":"+u(x.yaw)+(x.tilt?",\"tilt\":"+std::to_string(x.tilt):std::string())+",\"seconds\":"+u(x.shot.seconds)
                +(x.shot.move=="nearer"?std::string():",\"move\":"+quote(x.shot.move))+(x.shot.lens=="normal"?std::string():",\"lens\":"+quote(x.shot.lens))+(x.shot.text.empty()?std::string():",\"text\":"+quote(x.shot.text));
            if(!rules)o+=(x.name.empty()?std::string():",\"name\":"+quote(x.name))+(x.group.empty()?std::string():",\"group\":"+quote(x.group));
            o+="}";continue;}
        if(!x.sign.text.empty()){const auto& g=x.sign;o+=std::string(i?",":"")+"{\"id\":"+quote(x.id)+",\"asset\":"+quote(signkinds::Asset)+",\"at\":"+pt(a.at)+",\"text\":"+quote(g.text)+(x.lift!=signkinds::LiftDefault?",\"lift\":"+std::to_string(x.lift):std::string())
                +(g.size!=signkinds::SizeDefault?",\"size\":"+u(g.size):std::string())+(g.tint?",\"tint\":"+quote(signkinds::Tints[g.tint].id):std::string())+(g.look!=signkinds::Look::Light?",\"look\":"+quote(signkinds::Looks[size_t(g.look)].id):std::string())
                +(!g.turns||g.look==signkinds::Look::Arrow?",\"yaw\":"+u(x.yaw):std::string());
            if(!rules)o+=(x.name.empty()?std::string():",\"name\":"+quote(x.name))+(x.group.empty()?std::string():",\"group\":"+quote(x.group));
            o+="}";continue;}
        if(const auto* k=pickkinds::find(x.pick)){o+=std::string(i?",":"")+"{\"id\":"+quote(x.id)+",\"asset\":"+quote(x.pick)+",\"at\":"+pt(a.at)+(x.lift!=pickkinds::LiftDefault?",\"lift\":"+std::to_string(x.lift):std::string())+(x.back!=k->back?",\"back\":"+u(x.back):std::string());
            if(k->id==pickkinds::Id::Crystal)o+=(x.worth!=pickkinds::WorthDefault?",\"worth\":"+u(x.worth):std::string())+(x.tint!=pickkinds::Tints[0].id?",\"tint\":"+quote(x.tint):std::string());else if(x.first)o+=",\"first\":true";
            if(!rules)o+=(x.name.empty()?std::string():",\"name\":"+quote(x.name))+(x.group.empty()?std::string():",\"group\":"+quote(x.group));
            o+="}";continue;}
        if(!x.force.empty()){const auto* f=forcekinds::find(x.force);o+=std::string(i?",":"")+"{\"id\":"+quote(x.id)+",\"asset\":"+quote(x.force)+",\"at\":"+pt(a.at)+",\"radius\":"+u(a.spread)+",\"strength\":"+u(x.strength);
            if(f&&f->aimed)o+=",\"yaw\":"+u(x.yaw)+(forcekinds::steep(f->id)||(x.tilt&&f->id==forcekinds::Id::Portal)?",\"tilt\":"+std::to_string(x.tilt):std::string());
            if(f&&f->id==forcekinds::Id::Portal)o+=(x.lift?",\"lift\":"+std::to_string(x.lift):std::string())+(x.leads.empty()?std::string():",\"to\":"+quote(x.leads));
            if(!rules)o+=(x.name.empty()?std::string():",\"name\":"+quote(x.name))+(x.group.empty()?std::string():",\"group\":"+quote(x.group));
            o+="}";continue;}
        if(!x.weather.empty()){o+=std::string(i?",":"")+"{\"id\":"+quote(x.id)+",\"asset\":"+quote(x.weather)+",\"at\":"+pt(a.at)+",\"radius\":"+u(a.spread);
            if(!rules)o+=(x.name.empty()?std::string():",\"name\":"+quote(x.name))+(x.group.empty()?std::string():",\"group\":"+quote(x.group));
            o+="}";continue;}
        if(!x.cargo.empty()){o+=std::string(i?",":"")+"{\"id\":"+quote(x.id)+",\"asset\":"+quote(x.cargo)+",\"at\":"+pt(a.at);
            if(cargokinds::own(x.cargo)){if(a.count!=1)o+=",\"count\":"+u(a.count);if(x.back)o+=",\"back\":"+u(x.back);}
            if(!rules)o+=(x.name.empty()?std::string():",\"name\":"+quote(x.name))+(x.group.empty()?std::string():",\"group\":"+quote(x.group));
            o+="}";continue;}
        o+=std::string(i?",":"")+"{\"id\":"+quote(x.id)+",\"asset\":"+quote(a.spawn)+",\"count\":"+u(a.count)+",\"at\":"+pt(a.at)+",\"behaviour\":\""+spawnkinds::behaviourName(a.behaviour)+"\",\"spread\":"+u(a.spread)
          +(a.options.empty()?std::string():",\"options\":"+trapopts::json(a.options));
#ifndef MUTANT_JOB_OBJECT_NAME_RULES
        if(!rules)
#endif
            o+=(x.name.empty()?std::string():",\"name\":"+quote(x.name))+(x.group.empty()?std::string():",\"group\":"+quote(x.group));
        o+="}";}
    o+="],\"stages\":[";
    for(size_t i=0;i<j.stages.size();++i){auto& s=j.stages[i];o+=std::string(i?",":"")+"{\"id\":"+quote(s.id)+",\"any\":"+b(s.any)+",\"objectives\":[";
        for(size_t k=0;k<s.objectives.size();++k){o+=std::string(k?",":"")+objectiveJson(s.objectives[k]);}o+="]}";}
    o+="],\"finish\":"+(j.finish?"{\"at\":"+pt(j.finish->at)+",\"radius\":"+u(j.finish->radius)+"}":std::string("null"));
    o+=",\"restrictions\":[";
    for(size_t i=0;i<j.restrictions.size();++i){auto& r=j.restrictions[i];
        o+=std::string(i?",":"")+"{\"rule\":\""+ruleName(r.rule)+"\",\"on\":\""+OnNames[size_t(r.on)]+"\",\"who\":\""+(r.team?"team":"each")+"\"";
        if(r.rule==Rule::TimeLimit)o+=",\"seconds\":"+u(r.seconds);
        if(r.rule==Rule::MinCases)o+=",\"cases\":"+u(r.cases);
        if(r.on==On::Penalty)o+=",\"penalty\":"+u(r.penalty);
        o+="}";}
    o+="],\"triggers\":[";
    for(size_t i=0;i<j.triggers.size();++i){auto& t=j.triggers[i];
        o+=std::string(i?",":"")+"{\"id\":"+quote(t.id)+",\"when\":"+whenJson(t.when)+alsoJson(t)+",\"who\":\""+WhoNames[size_t(t.who)]+"\",\"once\":"+b(t.once)+",\"every\":"+u(t.every)+(t.pick?",\"pick\":true":"")+",\"do\":[";
        for(size_t k=0;k<t.actions.size();++k){const auto& a=t.actions[k];o+=std::string(k?",":"");
            if(a.kind!=ActionKind::Spawn&&a.kind!=ActionKind::Move&&a.kind!=ActionKind::Show){o+=actionJson(a);continue;}
            // Objects placed one after another, by the same games, are one action; an object placed again begins another. So are the pieces told to move.
            std::set<std::string> once{a.object};o+=std::string(a.kind==ActionKind::Move?"{\"move\":[":a.kind==ActionKind::Show?"{\"show\":[":"{\"place\":[")+quote(a.object);
            while(k+1<t.actions.size()&&t.actions[k+1].kind==a.kind&&t.actions[k+1].where==a.where&&once.insert(t.actions[k+1].object).second){o+=","+quote(t.actions[k+1].object);++k;}
            o+=std::string("],\"where\":\"")+WhereNames[size_t(a.where)]+"\"}";}
        o+="]}";}
    o+="],\"pvp\":";
    if(!j.pvp)o+="null";
    else{o+="{\"actions\":[";if(j.pvp->shove)o+="\"shove\"";if(j.pvp->battery)o+=std::string(j.pvp->shove?",":"")+"\"battery\"";if(j.pvp->shoot)o+=std::string(j.pvp->shove||j.pvp->battery?",":"")+"\"shoot\"";o+="],\"friendly_fire\":false}";}
    if(j.falls)o+=",\"falls\":"+u(j.falls);
    if(j.calm)o+=",\"calm\":true";
    if(!j.faction.empty())o+=",\"faction\":\""+j.faction+"\"";
    if(!j.after.empty())o+=",\"after\":\""+j.after+"\"";
    if(j.tar.on)o+=",\"tar\":{\"from\":"+std::to_string(j.tar.from)+",\"to\":"+std::to_string(j.tar.to)+",\"rise\":"+u(j.tar.rise)+",\"wait\":"+u(j.tar.wait)+(j.tar.ground?",\"ground\":true":"")+(j.tar.spread?",\"spread\":"+u(j.tar.spread):"")+"}";
    if(!j.powers.none())o+=std::string(",\"powers\":{\"leap\":")+u(j.powers.leap)+",\"again\":"+u(j.powers.again)+",\"glide\":"+b(j.powers.glide)+(j.powers.size!=100?",\"size\":"+u(j.powers.size):"")+(j.powers.giant?",\"giant\":"+u(j.powers.giant):"")+(j.powers.strand?",\"strand\":"+u(j.powers.strand):"")+(j.powers.shove?",\"shove\":"+u(j.powers.shove):"")+(j.powers.tied?",\"tied\":"+u(j.powers.tied):"")+(j.powers.pain?",\"pain\":"+u(j.powers.pain):"")+"}";
    o+="}";
    return o;
}
}
std::string canonical(const Job& j){return write(j,false,true);}
std::string rulesText(const Job& j){return write(j,true,true);}
std::array<uint8_t,16> digest(const Job& j){
    const std::string t=rulesText(j);uint8_t h[64];crypto_sha512(h,reinterpret_cast<const uint8_t*>(t.data()),t.size());
    std::array<uint8_t,16> out{};std::memcpy(out.data(),h,16);return out;
}
std::string digestHex(const Job& j){auto d=digest(j);char b[40];for(int i=0;i<16;++i)std::snprintf(b+2*i,3,"%02x",d[size_t(i)]);return std::string(b,32);}
uint32_t digest32(const std::string& hex){
    if(hex.size()<8){return 1;}uint32_t v=uint32_t(std::stoul(hex.substr(0,8),nullptr,16));return v?v:1;}
uint32_t digest32(const Job& j){return digest32(digestHex(j));}
std::string localId(const Job& j){
    const std::string t=write(j,true,false);char b[16];std::snprintf(b,sizeof b,"%08x",route::crc32(reinterpret_cast<const uint8_t*>(t.data()),t.size()));
    return std::string("local-")+b;
}
Tier tier(const Job& j){
    Tier t=Tier::Message;
    if(auto e=storyOf(j))t=e->tier();   // a Boss Battle replay is a boss job
    for(auto& g:j.triggers)for(auto& a:g.actions){
        Tier x=Tier::Message;
        switch(a.kind){
        case ActionKind::Rain:x=Tier::Weather;break;
        case ActionKind::Alarm:case ActionKind::MulesTo:case ActionKind::MuleTrap:x=Tier::Enemies;break;
        case ActionKind::BossTrap:case ActionKind::Arena:case ActionKind::Catcher:x=Tier::Boss;break;
        case ActionKind::Spawn:x=spawnBoss(a)?Tier::Boss:Tier::Enemies;break;
        default:break;}
        if(x>t)t=x;}
    return t;
}
bool writesSave(const Job& j){for(auto& g:j.triggers)for(auto& a:g.actions)if(a.kind==ActionKind::Catcher)return true;return false;}
bool usesFallback(const Job& j){for(auto& g:j.triggers)for(auto& a:g.actions)if(a.kind==ActionKind::Arena)return true;return false;}
bool suspends(const Job& j){auto e=storyOf(j);return usesFallback(j)||(e&&e->kind==StoryKind::BossReplay);}

// ---- Story jobs -------------------------------------------------------------------------------------------------------
namespace {
const char* const CatalogueJson=
#include "storyjobs.inc"
;
std::optional<uint64_t> orderHex(const std::string& s){   // "order-HEX": 1..8 hex digits
    if(s.size()<7||s.size()>14||s.compare(0,6,"order-")!=0)return std::nullopt;
    uint64_t v=0;for(size_t i=6;i<s.size();++i){const char c=s[i];int d=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;if(d<0)return std::nullopt;v=v*16+unsigned(d);}
    if(!v||v>OrderIdMax){return std::nullopt;}
    return v;}
}
std::optional<std::vector<StoryEntry>> parseCatalogue(const std::string& doc,std::string* why){
    try{
        V v;try{v=json::Parser::parse(doc,BytesMax);}catch(const std::exception& e){bad(std::string("the catalogue is not JSON (")+e.what()+")");}
        only(v,"the catalogue",{"catalogue","build","entries"});
        if(!v.has("catalogue")||!v.get("catalogue").isString()||v.get("catalogue").string()!=CatalogueId)bad(std::string("the catalogue must be ")+CatalogueId);
        if(!v.has("entries")||!v.get("entries").isArray())bad("the catalogue needs entries");
        std::vector<StoryEntry> out;std::set<std::string> ids;
        for(auto& x:v.get("entries").items()){
            only(x,"an entry",{"id","kind","replay","order","display","verified","name","evidence","why"});
            StoryEntry e;e.id=text(x,"id","an entry",IdMax*2,false,"");e.name=text(x,"name","entry "+e.id,NameMax,false,"");
            if(e.id.empty()||e.name.empty())bad("an entry needs id and name");
            if(!ids.insert(e.id).second)bad("entry "+e.id+" twice");
            if(!x.has("kind")||!x.get("kind").isString())bad("entry "+e.id+" needs kind");
            const std::string k=x.get("kind").string();
            e.kind=k=="boss_replay"?StoryKind::BossReplay:k=="standard_order"?StoryKind::StandardOrder:StoryKind::Other;
            if(e.kind==StoryKind::Other&&k!="story_order"&&k!="activity")bad("entry "+e.id+": unknown kind "+k);
            e.verified=flag(x,"verified","entry "+e.id,false);
            e.evidence=text(x,"evidence","entry "+e.id,TextMax,true,"");e.why=text(x,"why","entry "+e.id,TextMax,true,"");
            if(e.verified==!e.why.empty())bad("entry "+e.id+": a verified entry has evidence, the others why");
            if(e.verified&&e.kind==StoryKind::Other)bad("entry "+e.id+": only boss replays and standard orders run");
            if(e.kind==StoryKind::BossReplay){if(!x.has("replay"))bad("entry "+e.id+" needs replay");e.replay=whole(x.get("replay"),"entry "+e.id+".replay",ReplayFirst,ReplayLast);}
            if(e.kind==StoryKind::StandardOrder&&e.id=="order-*")e.family=true;
            else if(e.kind==StoryKind::StandardOrder&&e.verified){
                if(!x.has("order")||!x.get("order").isString())bad("entry "+e.id+" needs order (its native id, hex)");
                const std::string o=x.get("order").string();auto id=o.size()>2&&o.compare(0,2,"0x")==0?orderHex("order-"+o.substr(2)):std::nullopt;
                if(!id){bad("entry "+e.id+": order must be 0x and 1 to 8 hex digits");}
                e.order=*id;
                e.display=whole(x,"display","entry "+e.id,0,100000,0);}
            out.push_back(e);}
        return out;
    }catch(const Bad& e){if(why)*why=e.what();return std::nullopt;}
}
const std::vector<StoryEntry>& storyCatalogue(){
    static const std::vector<StoryEntry> c=[]{std::string why;auto v=parseCatalogue(CatalogueJson,&why);return v?*v:std::vector<StoryEntry>{};}();
    return c;
}
std::optional<StoryEntry> storyEntry(const std::string& catalogue,const std::string& entry,std::string* why){
    auto no=[&](const std::string& w){if(why)*why=w;return std::optional<StoryEntry>();};
    if(catalogue!=CatalogueId)return no("catalogue "+catalogue+" is not this build's ("+CatalogueId+")");
    const StoryEntry* family=nullptr;
    for(auto& e:storyCatalogue()){
        if(e.family){family=&e;continue;}
        if(e.id!=entry)continue;
#ifndef MUTANT_STORY_UNVERIFIED
        if(!e.verified)return no("story entry "+entry+" is not verified in this build: "+e.why);
#endif
        return e;}
    if(auto id=orderHex(entry);id&&family&&family->verified){
        for(auto& e:storyCatalogue())if(!e.family&&e.kind==StoryKind::StandardOrder&&e.order==*id)return e;   // a listed order by its id
        StoryEntry e=*family;e.family=false;e.id=entry;e.order=*id;char b[48];std::snprintf(b,sizeof b,"Standard order %llx",(unsigned long long)*id);e.name=b;return e;}
    return no("no story entry "+entry+" in "+catalogue);
}
std::optional<StoryEntry> storyOf(const Job& j){
    if(!j.story)return std::nullopt;
    return storyEntry(j.contentRef.catalogue,j.contentRef.entry);
}
Job storyJob(const StoryEntry& e){
    Job j;j.name=e.name.substr(0,NameMax);j.text=e.kind==StoryKind::BossReplay?"A Boss Battle replay from the private room.":"A standard order, when this save has it available.";
    j.story=true;j.contentRef={CatalogueId,e.id};j.modes={Mode::Coop,Mode::Race};j.teamMin=1;j.teamMax=8;j.start.anywhere=true;
    Stage s;s.id="s1";Objective o;o.kind=ObjectiveKind::Story;s.objectives.push_back(o);j.stages.push_back(s);
    j.id=localId(j);return j;
}

std::optional<Job> importRoute(const std::string& dsr1,std::string* why){
    auto r=route::decode(dsr1,why);if(!r)return std::nullopt;
    Job j;j.name=r->name;j.text=r->author.empty()?std::string("Route challenge"):"Route challenge by "+r->author;
    j.modes={Mode::Coop,Mode::Race};j.teamMin=1;j.teamMax=8;
    j.start.at=r->points.front();j.start.radius=r->rules.startRadius;j.start.cases=r->rules.minCases;j.start.countdown=false;
    Line l;l.decoded=r->points;l.width=r->rules.width;l.mustFollow=true;l.grace=r->rules.grace;
    route::Route e;e.name="Job";e.points=l.decoded;l.points=route::encode(e);j.line=l;
    Stage s;s.id="s1";Objective o;o.kind=ObjectiveKind::Follow;s.objectives.push_back(o);j.stages.push_back(s);
    j.finish=Zone{r->points.back(),r->rules.finishRadius};
    j.restrictions.push_back({Rule::Corridor,On::Fail,false,0,0,0});
    if(r->rules.noVehicles)j.restrictions.push_back({Rule::NoVehicles,On::Fail,false,0,0,0});
    if(r->rules.timeLimit)j.restrictions.push_back({Rule::TimeLimit,On::Fail,false,r->rules.timeLimit,0,0});
    if(r->rules.minCases)j.restrictions.push_back({Rule::MinCases,On::Fail,false,0,r->rules.minCases,0});
    j.restrictions.push_back({Rule::NoFastTravel,On::Fail,false,0,0,0});
    // Positions to quarter metres as every job stores them (the route's start may be finer).
    for(Point* p:{&j.start.at,&j.finish->at}){p->x=std::round(p->x/Quantum)*Quantum;p->y=std::round(p->y/Quantum)*Quantum;p->z=std::round(p->z/Quantum)*Quantum;}
    j.id=localId(j);
    // Through the parser once, so an imported job is exactly what its canonical form reads back as.
    return parse(canonical(j),why);
}

// ---- The paste string -------------------------------------------------------------------------------------------------
std::vector<uint8_t> compress(const std::string& in){
    std::vector<uint8_t> out;std::vector<int> head(1<<14,-1),prev(in.size(),-1);
    const size_t n=in.size();size_t lit=0,i=0;
    auto flush=[&](size_t end){while(lit<end){size_t k=std::min<size_t>(128,end-lit);out.push_back(uint8_t(k-1));out.insert(out.end(),in.begin()+long(lit),in.begin()+long(lit+k));lit+=k;}};
    auto hash=[&](size_t p){return ((uint8_t(in[p])<<6)^(uint8_t(in[p+1])<<3)^uint8_t(in[p+2]))&((1<<14)-1);};
    auto insert=[&](size_t p){if(p+2<n){int h=int(hash(p));prev[p]=head[size_t(h)];head[size_t(h)]=int(p);}};
    while(i<n){
        size_t best=0,dist=0;
        if(i+2<n){int c=head[hash(i)];int tries=64;
            while(c>=0&&tries--&&i-size_t(c)<=65535){size_t l=0;while(l<130&&i+l<n&&in[size_t(c)+l]==in[i+l])++l;if(l>best){best=l;dist=i-size_t(c);}c=prev[size_t(c)];}}
        if(best>=3){flush(i);out.push_back(uint8_t(128|(best-3)));out.push_back(uint8_t(dist&0xff));out.push_back(uint8_t(dist>>8));
            for(size_t k=0;k<best;++k){insert(i+k);}i+=best;lit=i;}
        else{insert(i);++i;}}
    flush(n);
    return out;
}
std::optional<std::string> decompress(const std::vector<uint8_t>& in,size_t most){
    std::string out;size_t i=0;
    while(i<in.size()){
        uint8_t c=in[i++];
        if(c<128){size_t k=size_t(c)+1;if(i+k>in.size()||out.size()+k>most)return std::nullopt;out.append(reinterpret_cast<const char*>(in.data()+i),k);i+=k;}
        else{if(i+2>in.size())return std::nullopt;size_t l=size_t(c&127)+3,d=size_t(in[i])|size_t(in[i+1])<<8;i+=2;
            if(!d||d>out.size()||out.size()+l>most)return std::nullopt;
            for(size_t k=0;k<l;++k)out.push_back(out[out.size()-d]);}}
    return out;
}
std::string encodePaste(const Job& j){
    auto z=compress(canonical(j));uint32_t c=route::crc32(z.data(),z.size());
    std::vector<uint8_t> b;for(int i=0;i<4;++i)b.push_back(uint8_t(c>>(8*i)));b.insert(b.end(),z.begin(),z.end());
    return "DSJ1-"+route::base32(b);
}
std::optional<Job> decodePaste(const std::string& s,std::string* why){
    const char* damaged="This job string is incomplete. Ask for the whole string again.";
    std::string t;for(char c:s)if(c!=' '&&c!='\n'&&c!='\r'&&c!='\t')t+=c;
    if(t.size()<5||(t.compare(0,5,"DSJ1-")!=0&&t.compare(0,5,"dsj1-")!=0)){if(why)*why="not a job string (DSJ1-...)";return std::nullopt;}
    auto b=route::unbase32(t.substr(5));
    if(!b||b->size()<5){if(why)*why=damaged;return std::nullopt;}
    uint32_t c=0;for(int i=0;i<4;++i)c|=uint32_t((*b)[size_t(i)])<<(8*i);
    std::vector<uint8_t> z(b->begin()+4,b->end());
    if(route::crc32(z.data(),z.size())!=c){if(why)*why=damaged;return std::nullopt;}
    auto json=decompress(z);if(!json){if(why)*why=damaged;return std::nullopt;}
    return parse(*json,why);
}

// ---- A convoy's merged state ------------------------------------------------------------------------------------------
const char* eventName(EventKind k){
    static const char* const n[]={"","started","checkpoint","stage","trigger","delivered","objective","breach","area_in","area_out","finished","failed","trap_life","trap_cleared","trap_gone","trap_despawned","points","out","raid","talk","pick","lead","arrived","shove","strand","caught","rolls","brought","pain"};
    static_assert(sizeof n/sizeof*n==EventKindLast+1,"every kind has a name");
    const unsigned i=unsigned(k);return i<=EventKindLast?n[i]:"";
}
void Team::forget(uint64_t p){
    for(auto i=seen_.lower_bound({p,0});i!=seen_.end()&&i->first==p;)i=seen_.erase(i);
    members_.erase(p);out_.erase(p);points_.erase(p);late_.erase(p);for(auto& a:inside_)a.second.erase(p);}
bool Team::apply(const TeamEvent& e){
#ifndef MUTANT_JOB_MERGE_DOUBLE
    if(!seen_.insert({e.player,e.seq}).second)return false;
#endif
    switch(e.kind){
    case EventKind::Started:members_.insert(e.player);if(e.arg)late_[e.player]=e.arg;break;
    case EventKind::Checkpoint:reached_[e.arg].insert(e.player);break;
    case EventKind::StageDone:stagesDone_=std::max<unsigned>(stagesDone_,unsigned(e.arg)+1);break;
    case EventKind::Trigger:{
        const unsigned t=triggerOf(e.arg);firedBy_.insert({t,e.player});
        auto it=fired_.find(t);std::pair<uint16_t,uint64_t> mine{e.seq,e.player};
        if(it==fired_.end()||mine<it->second)fired_[t]=mine;
        if(const unsigned p=pickOf(e.arg)){auto i=picks_.find(t);if(i==picks_.end()||mine<i->second.first)picks_[t]={mine,p};}
        break;}
    case EventKind::Delivered:{
        const uint16_t key=uint16_t(e.arg&0xffc0);   // stage and objective
        auto& m=delivered_[key][e.player];
#ifndef MUTANT_JOB_MERGE_DOUBLE
        m=std::max<unsigned>(m,e.arg&63);
#else
        m+=e.arg&63;
#endif
        break;}
    case EventKind::Brought:brought_[{unsigned(e.arg)>>13,unsigned(e.arg)>>8&31}][e.player]|=e.arg&255u;break;
    case EventKind::ObjectiveDone:done_.insert(e.arg);break;
    case EventKind::Breach:if(teamRules_.count(e.arg))teamFailed_=true;break;
    case EventKind::AreaIn:inside_[e.arg][e.player]=true;break;
    case EventKind::AreaOut:inside_[e.arg][e.player]=false;break;
    case EventKind::Points:{auto& p=points_[e.player];p=std::max<unsigned>(p,e.arg);break;}
    case EventKind::Finished:finished_=true;out_.insert(e.player);break;
    case EventKind::Failed:out_.insert(e.player);break;
    case EventKind::TrapLife:case EventKind::TrapCleared:case EventKind::TrapGone:case EventKind::TrapDespawned:case EventKind::Out:case EventKind::Raid:case EventKind::Pick:case EventKind::Lead:case EventKind::Arrived:case EventKind::Shove:case EventKind::Strand:case EventKind::Caught:case EventKind::Rolls:case EventKind::Pain:break;   // the runner acts on them (remote)
    case EventKind::Talk:talks_[e.arg&63u]|=1u|1u<<(e.arg>>6&3u);break;
    }
    return true;
}
std::set<uint64_t> Team::active() const {std::set<uint64_t> a;for(auto p:members_)if(!out_.count(p))a.insert(p);return a;}
bool Team::reached(unsigned cp,uint64_t player) const {auto it=reached_.find(cp);return it!=reached_.end()&&it->second.count(player);}
bool Team::reachedAny(unsigned cp) const {auto it=reached_.find(cp);return it!=reached_.end()&&!it->second.empty();}
bool Team::reachedAll(unsigned cp) const {
    auto a=active();if(a.empty())return false;auto it=reached_.find(cp);if(it==reached_.end())return false;
    for(auto p:a){if(!it->second.count(p))return false;}return true;}
unsigned Team::delivered(unsigned stage,unsigned objective) const {
    auto it=delivered_.find(uint16_t(deliveredArg(stage,objective,0)));if(it==delivered_.end())return 0;
    unsigned n=0;for(auto& m:it->second)n+=m.second;return n;}
unsigned Team::deliveredBy(unsigned stage,unsigned objective,uint64_t player) const {
    auto it=delivered_.find(uint16_t(deliveredArg(stage,objective,0)));if(it==delivered_.end())return 0;const auto m=it->second.find(player);return m==it->second.end()?0:m->second;}
unsigned Team::brought(unsigned goal,unsigned number) const {
    unsigned n=0;for(auto i=brought_.lower_bound({goal,0});i!=brought_.end()&&i->first.first==goal;++i){unsigned all=0;
#ifndef MUTANT_JOB_BROUGHT_TWICE
        for(auto& p:i->second)all|=p.second;
        for(unsigned b=0;b<8;++b)if(all>>b&1&&(!number||number==i->first.second*8+b+1))++n;}
#else
        for(auto& p:i->second){all=p.second;for(unsigned b=0;b<8;++b)if(all>>b&1&&(!number||number==i->first.second*8+b+1))++n;}}   // the mutant: once for everybody who has had it there
#endif
    return n;}
unsigned Team::broughtBy(unsigned goal,uint64_t player,unsigned number) const {
    unsigned n=0;for(auto i=brought_.lower_bound({goal,0});i!=brought_.end()&&i->first.first==goal;++i){const auto p=i->second.find(player);if(p==i->second.end())continue;
        for(unsigned b=0;b<8;++b)if(p->second>>b&1&&(!number||number==i->first.second*8+b+1))++n;}
    return n;}
std::optional<std::pair<uint16_t,uint64_t>> Team::fired(unsigned t) const {auto it=fired_.find(t);if(it==fired_.end())return std::nullopt;return it->second;}
bool Team::firedBy(unsigned t,uint64_t p) const {return firedBy_.count({t,p})!=0;}
std::set<uint64_t> Team::insideWho(unsigned area) const {
    std::set<uint64_t> w;auto it=inside_.find(area);if(it==inside_.end())return w;const auto a=active();for(auto& m:it->second)if(m.second&&a.count(m.first))w.insert(m.first);return w;}
unsigned Team::inside(unsigned area) const {
    auto it=inside_.find(area);if(it==inside_.end())return 0;auto a=active();unsigned n=0;
    for(auto& m:it->second){if(m.second&&a.count(m.first))++n;}return n;}
bool Team::insideAll(unsigned area) const {auto a=active();return !a.empty()&&inside(area)==a.size();}

// ---- One runner ---------------------------------------------------------------------------------------------------------
namespace {
bool inPolygon(const Area& a,const Point& p){
    bool in=false;const size_t n=a.corners.size();
#ifndef MUTANT_JOB_POLYGON_OPEN
    for(size_t i=0,k=n-1;i<n;k=i++){
#else
    for(size_t i=1,k=0;i<n;k=i++){   // the mutant: the edge from the last corner back to the first is never tested
#endif
        const double xi=a.corners[i][0],zi=a.corners[i][1],xk=a.corners[k][0],zk=a.corners[k][1];
        if(((zi>p.z)!=(zk>p.z))&&(p.x<(xk-xi)*(p.z-zi)/(zk-zi)+xi))in=!in;}
    return in;
}
std::string metres(double d){return std::to_string(long(std::lround(d)))+" m";}
}
uint32_t Runner::teamId(uint64_t starter,uint32_t d){
    uint64_t x=starter*0x9E3779B97F4A7C15ull^(uint64_t(d)*0xC2B2AE3D27D4EB4Full);
    x^=x>>31;x*=0xBF58476D1CE4E5B9ull;x^=x>>29;
    uint32_t t=uint32_t(x&0xffffff);return t?t:1;
}
Runner::Runner(Job j,uint64_t self,Mode mode):doc_(j),job_(std::move(j)),digest_(digestHex(doc_)),self_(self),mode_(mode){
    story_=storyOf(doc_);picks_.begin(thingsOf(job_,mode_),self_);
    // Race: no fast travel, always (the doc's rule); a line to follow: its corridor unless a rule says how.
    bool fast=false,corridor=false;for(auto& r:job_.restrictions){fast|=r.rule==Rule::NoFastTravel;corridor|=r.rule==Rule::Corridor;}
    if(racing(mode_)&&!fast&&!pointsOf(job_))job_.restrictions.push_back({Rule::NoFastTravel,On::Fail,false,0,0,0});
    if(job_.line&&job_.line->mustFollow&&!corridor)job_.restrictions.push_back({Rule::Corridor,On::Fail,false,0,0,0});
    for(unsigned i=0;i<job_.restrictions.size();++i)if(job_.restrictions[i].team&&job_.restrictions[i].on==On::Fail)convoy_.teamBreach(i);
    if(job_.line)total_=route::length(job_.line->decoded);
    rolls_.clear();
    for(auto& p:job_.paths){Rolling r;r.path=p.id;const Object* first=nullptr;for(auto& o:job_.objects)if(movekinds::routed(o.moves)&&o.moves.with&&o.moves.path==p.id){if(!first)first=&o;r.told|=o.moves.told;for(auto& g:job_.stages)for(auto& x:g.objectives)if(x.kind==ObjectiveKind::Escort&&x.to==o.id)r.piece=o.id;}
        if(first){if(r.piece.empty())r.piece=first->id;r.roll=escort::Roll(std::make_shared<const track::Track>(trackOf(p,true)),first->moves.pace*.1,first->moves.with);}
        if(rolls_.size()<escort::RoutesMost)rolls_.push_back(std::move(r));}                      // one for every route: its place in the list is what an event names
#ifdef MUTANT_JOB_DIGEST_RUNNER
    digest_=digestHex(job_);   // the mutant: the digest of the runner's copy, with the rules the mode added (live jb4)
#endif
    episode_.assign(job_.restrictions.size(),0);broken_.assign(job_.restrictions.size(),false);
    lastFired_.assign(job_.triggers.size(),0);movedOnce_.clear();walkers_.clear();folk_.clear();arrived_.clear();arrivedNow_.clear();condition_.assign(job_.triggers.size(),false);met_.assign(job_.triggers.size(),0);fallen_.clear();everIn_.assign(job_.triggers.size(),false);
    areaIn_.assign(job_.areas.size(),false);holdSince_.assign(ObjectivesMax,0);surviveSince_.assign(ObjectivesMax,0);
    for(unsigned a=0;a<job_.areas.size();++a){
        const Area& r=job_.areas[a];double x0,x1,z0,z1;
        if(r.circle){x0=r.at.x-r.radius;x1=r.at.x+r.radius;z0=r.at.z-r.radius;z1=r.at.z+r.radius;}
        else{x0=z0=1e300;x1=z1=-1e300;for(auto& c:r.corners){x0=std::min(x0,c[0]);x1=std::max(x1,c[0]);z0=std::min(z0,c[1]);z1=std::max(z1,c[1]);}}
        const int cx0=int(std::floor(x0/GridMetres)),cx1=int(std::floor(x1/GridMetres)),cz0=int(std::floor(z0/GridMetres)),cz1=int(std::floor(z1/GridMetres));
        if(double(cx1-cx0+1)*double(cz1-cz0+1)>256){wide_.push_back(a);continue;}
        for(int x=cx0;x<=cx1;++x)for(int z=cz0;z<=cz1;++z)grid_[{x,z}].push_back(a);}
    if(mode_==Mode::Coop){
        for(auto& t:job_.triggers)if(t.who==Who::All&&(t.when.kind==WhenKind::Enter||t.when.kind==WhenKind::Leave))
            for(unsigned a=0;a<job_.areas.size();++a)if(job_.areas[a].id==t.when.ref)trapAreas_.insert(a);
        for(auto& t:job_.triggers)if(!t.also.empty()){auto tell=[&](const When& w){if(w.kind==WhenKind::Enter)for(unsigned a=0;a<job_.areas.size();++a)if(job_.areas[a].id==w.ref)trapAreas_.insert(a);};
            tell(t.when);for(auto& w:t.also)tell(w);}
        for(auto& s:job_.stages)for(auto& o:s.objectives)if(o.kind==ObjectiveKind::Hold)
            for(unsigned a=0;a<job_.areas.size();++a)if(job_.areas[a].id==o.area)trapAreas_.insert(a);}
    if(pointsOf(job_))for(unsigned a=0;a<job_.areas.size();++a)if(job_.areas[a].capture)trapAreas_.insert(a);
}
double Runner::slack() const {
#ifndef MUTANT_JOB_REPLAY_EXACT
    return trust_?ReplaySlackMetres:0;
#else
    return 0;   // the mutant: the replay judges quantised track points as the game judged its exact samples
#endif
}
bool Runner::inZone(const Point& at,unsigned radius,const Point& p) const {return route::ground(at,p)<=radius+slack();}
// A gate counts for as long as the triggers are looked at every so often: what he went through a moment ago is not missed by them.
bool Runner::reaches(unsigned c,const Sample& s) const {
    const Checkpoint& x=job_.checkpoints[c];if(!s.inWorld)return false;
    return x.gate.on?through_[c]&&s.ms<through_[c]+TriggerEveryMs:inZone(x.at,x.radius,s.at);}
void Runner::gates(const Sample& s){
    if(!prev_||!s.inWorld||!prev_->inWorld)return;
    for(unsigned c=0;c<job_.checkpoints.size();++c){const Checkpoint& x=job_.checkpoints[c];
        if(!x.gate.on||!gate::through(x.at,x.radius,x.gate,prev_->at,s.at,s.ms-prev_->ms,trust_?GateSlackMetres:0))continue;
        through_[c]=std::max<uint64_t>(1,s.ms);
#ifndef MUTANT_JOB_GATE_TRACK
        // Both sides of it go into the track: the server's replay sees him go through as he did.
        if(!convoy_.reached(c,self_)){keep(*prev_,true);if(!track_.empty())track_.back().kept=true;keep(s,true);track_.back().kept=true;}
#endif
    }}
bool Runner::inArea(unsigned a,const Point& p) const {
    const Area& r=job_.areas[a];
    if(r.circle)return route::ground(r.at,p)<=r.radius+slack();
    if(r.band&&(p.y<r.low||p.y>r.high))return false;
    return inPolygon(r,p);
}
uint64_t Runner::elapsed() const {
    if(state_==State::Running||state_==State::Suspended)return lastMs_>startMs_?lastMs_-startMs_:0;
    if(state_==State::Finished||state_==State::Failed||state_==State::Abandoned)return startMs_&&endMs_>startMs_?endMs_-startMs_:0;
    return 0;
}
void Runner::send(EventKind k,uint16_t arg,Out& out){
    TeamEvent e;e.player=self_;e.seq=++seq_;e.kind=k;e.arg=arg;convoy_.apply(e);out.send.push_back(e);
}
void Runner::keep(const Sample& s,bool force){
    if(!force&&!track_.empty()&&s.ms<trackAt_+TrackEveryMs)return;
    if(!track_.empty()&&track_.back().ms==s.ms)return;
    trackAt_=s.ms;track_.push_back({s.ms,s.at,s.vehicle,state_==State::Suspended,storyDone_});
}
void Runner::pain(uint16_t word,Out& out){if(state_==State::Running&&job_.powers.pain&&word)send(EventKind::Pain,word,out);}
void Runner::shove(uint64_t player,Out& out){if(state_==State::Running&&job_.powers.shove&&player!=self_)send(EventKind::Shove,playerTag(player),out);}
void Runner::strand(uint16_t word,Out& out){if(state_==State::Running)send(EventKind::Strand,word,out);}
bool Runner::hold(uint64_t goMs,uint32_t team){
    if(state_!=State::Loaded&&state_!=State::Ready)return false;
    goMs_=goMs;team_=team;state_=State::Held;return true;
}
void Runner::abandon(const std::string& why,Out& out){
    if(state_==State::Finished||state_==State::Failed||state_==State::Abandoned||state_==State::Idle)return;
    end(State::Abandoned,why,lastMs_,out);
}
void Runner::fall(const std::string& why,uint64_t ms,Out& out){if(state_==State::Running)end(State::Failed,why,std::max(ms,lastMs_),out);}
void Runner::end(State s,const std::string& why,uint64_t ms,Out& out){
    const bool started=state_==State::Running||state_==State::Suspended;
    state_=s;reason_=why;endMs_=ms;
    if(started){if(prev_)keep(*prev_,true);}
    if(s==State::Finished){result_=(endMs_>startMs_?endMs_-startMs_:0)+penaltyMs_;
#ifndef MUTANT_JOB_POINTS_LAST
        if(!trust_&&pointsOf(job_)&&points_!=pointsSent_){pointsSent_=points_;send(EventKind::Points,uint16_t(points_),out);}   // his last second as well, whatever ended it (live pc3: 7 to 0 in the one game, 8 to 0 in the other)
#endif
        send(EventKind::Finished,uint16_t(std::min<uint64_t>(65534,result_/100)),out);   // his time goes with it: the others need not guess it from when they hear of it
        if(!pointsOf(job_))out.notes.push_back({job_.name+" finished in "+route::clock(result_)+(penaltyMs_?" ("+route::clock(penaltyMs_)+" of penalties)":"")+".",false,true});}
    else if(s==State::Failed){result_=endMs_>startMs_?endMs_-startMs_:0;
        if(started)send(EventKind::Failed,failedRule_,out);
        out.notes.push_back({job_.name+" failed: "+why+".",true});}
    else{result_=0;out.notes.push_back({job_.name+" abandoned"+(why.empty()?std::string():": "+why)+".",false});}
}
void Runner::start(const Sample& s,uint64_t at,Out& out){
    state_=State::Running;startMs_=at;stageMs_=at;lastMs_=s.ms;
    if(lateFrom_){startMs_=stageMs_=std::min(at,lateFrom_);lateArg_=1;
        if(const unsigned n=sides()){std::vector<std::pair<size_t,unsigned>> on(n);for(auto id:field_.active()){auto& x=on[side(id)];++x.first;x.second+=field_.points(id);}   // the smallest, then the one with fewer points
            lateArg_=1+unsigned(std::min_element(on.begin(),on.end())-on.begin());}}
#ifndef MUTANT_JOB_FACTION_SIDE
    if(const auto* p=racing(mode_)?pointsOf(job_):nullptr;p&&p->factions&&faction_>=0)lateArg_=1+unsigned(faction_);   // (whoever is on none is dealt out, or helps the smallest)
#endif
    if(!team_)team_=teamId(self_,digest32(digest_));
    if(ready_)keep(*ready_,true);
    through_.assign(job_.checkpoints.size(),0);swift_=swift(job_);
    keep(s,true);prev_=s;speedFrom_=s;footFrom_=s;
    send(EventKind::Started,uint16_t(lateArg_),out);
    out.notes.push_back({job_.name+(together_?" started together.":" started."),false,true});
    if(job_.stages.size()>1)out.notes.push_back({"Stage 1/"+std::to_string(job_.stages.size())+".",false});
    if(story_&&!trust_)storyStart(s,out);
}
// A story job's start: a Boss Battle replay goes the arena's way (the private room, then its code); a standard order is
// the glue's start request (jobrunner.h OrderWatch), whose answer comes back through storyStarted and storyEnd.
void Runner::storyStart(const Sample& s,Out& out){
    Dispatch d;d.trigger=StoryTrigger;d.story=true;
    if(story_->kind==StoryKind::BossReplay){
        arena_={};arena_.step=1;arena_.trigger=StoryTrigger;arena_.code=story_->replay;arena_.askedAt=s.ms;arena_.since=s.ms;arena_.from=s.at;state_=State::Suspended;
        d.action.kind=ActionKind::Arena;d.action.replay=story_->replay;
        if(s.flagsKnown&&(s.flags&FlagPrivateRoom)){arena_.step=2;d.step=1;out.notes.push_back({story_->name+": the replay starts.",false});}   // already in the room
        else out.notes.push_back({story_->name+": to the private room.",false});}
    else out.notes.push_back({story_->name+": asking the game to start it.",false});
    out.actions.push_back(d);
}
void Runner::storyRefused(const std::string& why,Out& out){
    if(!story_||(state_!=State::Running&&state_!=State::Suspended))return;
    arena_={};failedRule_=0xffff;end(State::Failed,"the story start was refused: "+why,lastMs_,out);
}
void Runner::storyStarted(Out& out){if(story_&&state_==State::Running)out.notes.push_back({story_->name+" is under way.",false});}
void Runner::storyEnd(bool done,const std::string& why,Out& out){
    if(!story_||(state_!=State::Running&&state_!=State::Suspended)||storyDone_)return;
    if(done){storyDone_=true;out.notes.push_back({story_->name+" done"+(why.empty()?std::string():" ("+why+")")+".",false});return;}
    failedRule_=0xffff;end(State::Failed,why,lastMs_,out);
}
void Runner::feed(const Sample& s,Out& out){
    if(state_==State::Idle||state_==State::Finished||state_==State::Failed||state_==State::Abandoned)return;
    if(s.ms<lastMs_)return;
    if(state_==State::Running||state_==State::Suspended){lastMs_=s.ms;cargo_=s.cargo;here_=s.at;running(s,out);return;}
    lastMs_=s.ms;
    // A story Boss Battle replay started anywhere may also start in the private room (the replay's code at once).
    const bool room=s.flagsKnown&&(s.flags&FlagPrivateRoom)&&job_.start.anywhere&&story_&&story_->kind==StoryKind::BossReplay;
    const bool zone=(s.inWorld||room)&&(job_.start.anywhere||inZone(job_.start.at,job_.start.radius,s.at));
    const bool enough=!job_.start.cases||!s.cases||*s.cases>=job_.start.cases;
    const bool ready=zone&&enough;
    if(state_==State::Held){
        if(s.ms>=goMs_){
            goMs_=0;
            if(ready){together_=true;ready_=s;start(s,s.ms,out);running(s,out);return;}
            state_=State::Loaded;out.notes.push_back({"Not at the start of "+job_.name+" when it started: go back and start it again.",true});return;}
        if(ready)ready_=s;
        return;}
    // Leaving a zone needs the opposite tolerance to entering one. The first running sample can round back onto
    // the start boundary (even onto the last ready sample), but it must still start the replay and count objectives.
    bool leftStart=!zone;
#ifndef MUTANT_JOB_REPLAY_START_EXACT
    if(trust_&&s.inWorld)leftStart=route::ground(job_.start.at,s.at)>job_.start.radius-slack();
#endif
    if(state_==State::Ready&&leftStart&&!job_.start.countdown&&s.inWorld){start(s,s.ms,out);running(s,out);return;}
    if(ready){
        if(state_!=State::Ready)out.notes.push_back({"At the start of "+job_.name+". "+(job_.start.countdown?"Start it when everyone is here.":"Go when ready."),false,true});
        state_=State::Ready;ready_=s;return;}
    if(state_==State::Ready&&!zone&&job_.start.countdown)out.notes.push_back({job_.name+" starts with the countdown: go back to the start.",false});
    if(zone&&!enough&&state_!=State::Loaded)out.notes.push_back({"Carry at least "+std::to_string(job_.start.cases)+" cases to start "+job_.name+".",false});
    state_=State::Loaded;
    if(!quiet_&&s.inWorld&&(!awayTold_||s.ms>=awayTold_+60000)){awayTold_=s.ms;
        out.notes.push_back({job_.name+": go to the start ("+metres(route::ground(s.at,job_.start.at))+").",false,true});}
}
void Runner::breach(unsigned r,const std::string& why,uint64_t ms,Out& out){
    const Restriction& x=job_.restrictions[r];
    breaches_.push_back({r,ms,why});send(EventKind::Breach,uint16_t(r),out);
    switch(x.on){
    case On::Warn:out.notes.push_back({"Against the rules: "+why+".",true});break;
    case On::Penalty:penaltyMs_+=uint64_t(x.penalty)*1000;out.notes.push_back({"Penalty "+std::to_string(x.penalty)+" s: "+why+".",true});break;
    case On::Fail:failedRule_=uint16_t(r);end(State::Failed,why,ms,out);break;}
}
void Runner::running(const Sample& s,Out& out){
    if(trust_&&s.story&&story_)storyDone_=true;   // the server's replay: the track says where the story entry ended
    // The arena (the temporary fallback): the private room, the replay, the fight, back, within ArenaMaxMs of the trap and
    // ArenaBackMetres of where it fired. A story job's Boss Battle replay is the job itself: within ArenaMaxMs, back
    // wherever the game puts the porter.
    auto away=[&]{
#ifndef MUTANT_JOB_ARENA_BOUND
        if(arena_.trigger!=StoryTrigger&&route::ground(arena_.from,s.at)>ArenaBackMetres){end(State::Failed,"back from the arena far from where it began",s.ms,out);return true;}
#endif
        return false;};
    if(state_==State::Suspended){
        const bool room=s.flagsKnown&&(s.flags&FlagPrivateRoom),fight=s.flagsKnown&&(s.flags&FlagBossBattle);
#ifndef MUTANT_JOB_ARENA_BOUND
        if(s.ms>arena_.since+ArenaMaxMs){end(State::Failed,"the arena took too long",s.ms,out);return;}
#endif
        if(trust_){   // the server's replay: the track's suspended points are the trip; a boss beaten is taken as said
            if(!s.suspended||(story_&&storyDone_)){if(away())return;arena_.beaten=true;beaten_.insert(arena_.trigger);arena_={};state_=State::Running;prev_=s;speedFrom_=s;footFrom_=s;keep(s,true);}
            else{keep(s);return;}
        }else{
            if(arena_.step==1&&room){arena_.step=2;Dispatch d;d.trigger=arena_.trigger;d.action.kind=ActionKind::Arena;d.action.replay=arena_.code;d.step=1;d.stage=stage_;d.story=arena_.trigger==StoryTrigger;out.actions.push_back(d);}
            else if(arena_.step==1&&s.ms>arena_.askedAt+ArenaRoomMs&&arena_.trigger==StoryTrigger){arena_={};end(State::Failed,"the private room never opened",s.ms,out);return;}
            else if(arena_.step==1&&s.ms>arena_.askedAt+ArenaRoomMs){
                if(away())return;
                out.notes.push_back({"The private room never opened: the trap did not start.",true});arena_={};state_=State::Running;prev_=s;speedFrom_=s;footFrom_=s;}
            if(arena_.step==2&&fight)arena_.step=3;
#ifdef MUTANT_STORY_BOSS_NO_BEAT
            if(arena_.step==3&&arena_.trigger==StoryTrigger&&!arena_.beaten){arena_.beaten=true;storyDone_=true;}   // the mutant: the fight begun counts as the boss beaten
#endif
            if(arena_.step>=2&&s.flagsKnown&&(s.flags&FlagAfterBeat)&&!arena_.beaten){arena_.beaten=true;beaten_.insert(arena_.trigger);if(arena_.trigger==StoryTrigger)storyDone_=true;out.notes.push_back({"Boss beaten.",false});keep(s,true);}
            if(arena_.step>=2&&s.flagsKnown&&(s.flags&FlagGameOver)&&!arena_.beaten){end(State::Failed,"the boss won",s.ms,out);return;}
            // A story replay is the job: beaten is its end, wherever the game puts the porter next.
            if(arena_.trigger==StoryTrigger&&arena_.beaten){arena_={};state_=State::Running;prev_=s;speedFrom_=s;footFrom_=s;}
            // Back: once the porter has left the arena (the private room or a loading screen after the boss) and is in
            // the world again with no fight, no room and no boss result.
            if(arena_.beaten&&(!s.inWorld||room))arena_.left=true;
            if(arena_.beaten&&arena_.left&&s.inWorld&&s.flagsKnown&&!room&&!fight&&!(s.flags&FlagAfterBeat)){
                if(away())return;
                out.notes.push_back({"Back from the fight: "+job_.name+" goes on.",false});
                arena_={};state_=State::Running;
                for(unsigned r=0;r<job_.restrictions.size();++r)if(job_.restrictions[r].rule==Rule::Corridor){episode_[r]=0;broken_[r]=false;}   // the grace again from here
                prev_=s;speedFrom_=s;footFrom_=s;keep(s,true);}
            if(state_==State::Suspended){
                keep(s);
#ifndef MUTANT_JOB_SUSPEND_CHECKS
                for(unsigned r=0;r<job_.restrictions.size();++r)   // the clock runs: only the time limit
                    if(job_.restrictions[r].rule==Rule::TimeLimit&&!broken_[r]&&s.ms-startMs_>uint64_t(job_.restrictions[r].seconds)*1000){broken_[r]=true;breach(r,"out of time",s.ms,out);if(state_!=State::Suspended)return;}
                return;
#endif
            }
        }
    }else if(s.suspended&&trust_){
        // The replay: a trip begins only where this run's own arena trap fired, armed by the replay already or firing on
        // this very point (the game keeps the trigger's sample as the trip's first point; the replay's triggers run at
        // 10 Hz and may not have looked at it). Anything else is a track that skipped part of the course.
        // A story job's Boss Battle replay is the trip itself (no trigger of the job fires it).
        const bool replayed=story_&&story_->kind==StoryKind::BossReplay;
#ifndef MUTANT_JOB_ARENA_TRUST
        if(!replayed){
            if(!arena_.step){Sample here=s;here.suspended=false;here.inWorld=true;triggerAt_=0;running(here,out);if(state_!=State::Running)return;}
            if(!arena_.step){end(State::Failed,"suspended where no arena trap fired",s.ms,out);return;}}
#endif
        if(replayed){arena_={};arena_.step=1;arena_.trigger=StoryTrigger;}
        state_=State::Suspended;arena_.from=s.at;arena_.since=s.ms;keep(s,true);return;}
    // The replay: an armed trap the track never left the world for (the room never opened, or the replay fired it
    // where the game did not) is dropped after ArenaRoomMs.
    if(trust_&&arena_.step&&s.ms>arena_.askedAt+ArenaRoomMs)arena_={};
    // A boss trap's catcher (the open-world spawner): awaited, fighting, then gone with no game over: beaten (unless
    // annihilated by the catcher notify feed). An arena trap's titan or whale: beaten by its life (ArenaBeatenPercent) or
    // by a matched Defeat from the catcher notify feed (never when annihilated).
    if(!watched_.empty()&&state_==State::Running){
        for(size_t i=0;i<watched_.size();){
            Trap& trap=watched_[i];bool drop=false;
            std::optional<bool> fight=s.fight;std::optional<float> life=s.bossLife;
            CatchOutcome outcome=s.fightOutcome;
#ifndef MUTANT_JOB_TRAP_PER_FIGHT
            if(trap.arena)if(auto x=s.arenas.find(arenaKey(trap.trigger,trap.boss));x!=s.arenas.end()){fight=x->second.fight;life=x->second.life;outcome=x->second.outcome;}   // its own fight id's
#endif
            const std::string who=trap.arena?trap.boss:std::string("catcher");
            if(trap.arena&&life)trap.life=life;
            // Latch a matched catch-feed outcome only once this trap's fight is observed active (never before it spawns).
            if(trap.fighting||(fight&&*fight)){
                if(outcome==CatchOutcome::Annihilated)trap.outcome=CatchOutcome::Annihilated;
                else if(outcome==CatchOutcome::Defeated&&trap.outcome!=CatchOutcome::Annihilated)trap.outcome=CatchOutcome::Defeated;}
            // A trigger's defeat is done when its last trap is beaten and none of its traps left unbeaten.
            auto beaten=[&]{bool sibling=false;for(size_t j=0;j<watched_.size();++j)if(j!=i&&watched_[j].trigger==trap.trigger)sibling=true;
                if(!sibling&&!unbeaten_.count(trap.trigger))beaten_.insert(trap.trigger);
                drop=true;std::string w=who;w[0]=char(w[0]-32);out.notes.push_back({w+" beaten.",false});};
            if(trust_){beaten_.insert(trap.trigger);drop=true;}
            else if(s.flagsKnown&&(s.flags&FlagGameOver)){
                if(pointsOf(job_,stage_)){watched_.erase(watched_.begin()+long(i));unbeaten_.insert(trap.trigger);continue;}   // a match goes on: he comes back
                end(State::Failed,"the "+who+" won",s.ms,out);return;}
            else if(fight&&*fight){trap.fighting=true;
#ifndef MUTANT_JOB_ARENA_LIFE
                if(trap.arena
#ifndef MUTANT_JOB_CATCHFEED_ANNIHILATE_BEATS
                    &&trap.outcome!=CatchOutcome::Annihilated
#endif
                    &&((trap.life&&*trap.life<=ArenaBeatenPercent)
#ifndef MUTANT_JOB_CATCHFEED_DEFEAT_IGNORED
                    ||trap.outcome==CatchOutcome::Defeated
#endif
                ))beaten();
#endif
            }
            else if(trap.fighting&&fight&&!*fight){
#ifndef MUTANT_JOB_CATCHFEED_ANNIHILATE_BEATS
                if(trap.outcome==CatchOutcome::Annihilated){
                    drop=true;unbeaten_.insert(trap.trigger);out.notes.push_back({"The "+who+" caused a voidout: not beaten. "+job_.name+" goes on.",true});}
                else
#endif
#ifndef MUTANT_JOB_ARENA_LIFE
                if(trap.arena&&!(trap.life&&*trap.life<=ArenaBeatenPercent)
#ifndef MUTANT_JOB_CATCHFEED_DEFEAT_IGNORED
                    &&trap.outcome!=CatchOutcome::Defeated
#endif
                ){
                    char b[48];if(trap.life)std::snprintf(b,sizeof b," with %.0f%% of its life",double(*trap.life));else std::snprintf(b,sizeof b," (its life not read)");
                    drop=true;unbeaten_.insert(trap.trigger);out.notes.push_back({"The "+who+" left the fight"+b+": not beaten. "+job_.name+" goes on.",true});}
                else
#endif
                beaten();}
            else if(!trap.fighting&&s.ms>trap.askedAt+(trap.arena?ArenaTrapFightMs:TrapFightMs)){drop=true;unbeaten_.insert(trap.trigger);out.notes.push_back({"The trap's "+who+" never came. "+job_.name+" goes on.",true});}
            if(drop)watched_.erase(watched_.begin()+long(i));else ++i;}}
    // Spawn traps (format 3): a trigger whose spawn groups this game reads all beaten is cleared (its defeat done).
    for(auto& [t,seen]:s.spawns)if(seen.cleared&&t<job_.triggers.size()&&!beaten_.count(t)&&state_==State::Running){
#ifndef MUTANT_JOB_CLEARED_UNFIRED
        if(!(convoy_.firedBy(t,self_)||convoy_.fired(t)))continue;   // only a trap this run set off
#endif
        beaten_.insert(t);out.notes.push_back({"They are beaten.",false});
        // A convoy: cleared once for everyone (the others take it as cleared and give their copies back).
        auto& y=trapSync_[t];if(mode_==Mode::Coop&&!y.cleared){y.cleared=true;send(EventKind::TrapCleared,uint16_t(t),out);}}
    // A convoy's spawn traps: each boss member's life sent when it drops (one shared life), a trap given back here (its
    // lifetime, or a despawn) sent so the others give theirs back. Once per trap: not again after the convoy's own
    // TrapGone or TrapDespawned gave this game's copy back (no echo).
    if(mode_==Mode::Coop&&state_==State::Running)for(auto& [t,seen]:s.spawns){
        if(t>=job_.triggers.size()||beaten_.count(t))continue;
        auto& y=trapSync_[t];
        if(seen.gone&&!y.gone&&!y.despawned){y.gone=true;send(EventKind::TrapGone,uint16_t(t),out);continue;}
#ifndef MUTANT_JOB_TRAP_DESPAWN_LOCAL
        if(seen.despawned&&!y.despawned&&!y.gone){y.despawned=true;out.notes.push_back({"Trap despawned: the convoy's copies go too.",false});
            send(EventKind::TrapDespawned,uint16_t(t),out);continue;}
#endif
        if(y.gone||y.despawned)continue;
        if(s.ms<y.at+TrapLifeEveryMs)continue;
        for(unsigned i=0;i<seen.lives.size()&&i<TrapSharedMembers;++i){
            if(!seen.lives[i])continue;
            const float life=std::clamp(*seen.lives[i],0.f,100.f);
            if(y.sent[i]==0)y.sent[i]=100.f;   // nothing sent yet: full
#ifndef MUTANT_JOB_TRAP_LIFE_SILENT
            if(life<=y.sent[i]-1.f){y.sent[i]=life;y.at=s.ms;send(EventKind::TrapLife,trapLifeArg(t,i,unsigned(std::floor(life))),out);break;}
#endif
        }}
    // Set back to his last checkpoint after a fall: no fast travel and no speed of his own.
    const bool setBack=prev_&&returned(*prev_,s);if(setBack){speedFrom_=s;footFrom_=s;}
    // Restrictions.
    for(unsigned r=0;r<job_.restrictions.size()&&(state_==State::Running||state_==State::Suspended);++r){
        const Restriction& x=job_.restrictions[r];bool now=false;std::string why;
        switch(x.rule){
        case Rule::Corridor:{
            if(!job_.line||!s.inWorld)break;
            const double off=route::nearest(job_.line->decoded,s.at).distance-job_.line->width/2.0-slack();
            const bool inside=off<=0||(!job_.start.anywhere&&inZone(job_.start.at,job_.start.radius,s.at))||(job_.finish&&inZone(job_.finish->at,job_.finish->radius,s.at));
            if(inside){if(episode_[r]){episode_[r]=0;broken_[r]=false;out.notes.push_back({"Back in the corridor.",false});}break;}
            if(!episode_[r]){episode_[r]=s.ms;
                if(job_.line->grace)out.notes.push_back({"Leaving the line's corridor: "+std::to_string(job_.line->grace)+" s. Corridor: "+metres(off)+" away.",true});}
            if(!broken_[r]&&s.ms-episode_[r]>=uint64_t(job_.line->grace)*1000){broken_[r]=true;breach(r,"left the corridor",s.ms,out);}
            continue;}
        case Rule::NoVehicles:{
            bool fast=false;
            if(!swift_&&footFrom_&&s.ms-footFrom_->ms>=route::FootWindowMs){   // where people leap and are thrown, speed says nothing
                fast=route::ground(footFrom_->at,s.at)*1000.0/double(s.ms-footFrom_->ms)>route::FootSpeed;footFrom_=s;
                if(fast)why="too fast on foot";}
            now=s.vehicle||fast;if(s.vehicle)why="rode a vehicle";break;}
        case Rule::TimeLimit:now=s.ms-startMs_>uint64_t(x.seconds)*1000;why="out of time";if(now&&!broken_[r]){broken_[r]=true;breach(r,why,s.ms,out);}continue;
        case Rule::MinCases:
            if(!s.cases){casesVerified_=false;break;}
            if(*s.cases<x.cases){if(!episode_[r])episode_[r]=s.ms;if(!broken_[r]&&s.ms-episode_[r]>=CasesGraceMs){broken_[r]=true;breach(r,"put the cargo down",s.ms,out);}}
            else{episode_[r]=0;broken_[r]=false;}
            continue;
        case Rule::NoDeath:now=s.out||s.vitals==Vitals::Dead;why="died";break;
        case Rule::NoDown:now=s.out||s.vitals==Vitals::Down||s.vitals==Vitals::Dead;why="went down";break;   // the game's "dead" is dead or collapsed
        case Rule::NoCaught:now=s.vitals==Vitals::Caught;why="was caught by BTs";break;
        case Rule::NoFastTravel:{
            // A job with jets and launch pads: only what no machine of it can do is a teleport.
            if(!setBack&&prev_&&s.ms>prev_->ms&&s.ms-prev_->ms<route::JumpMs&&wayBetween(job_,prev_->at,s.at)>(swift_?gate::JumpFree+gate::SpeedMost*double(s.ms-prev_->ms)/1000:route::JumpMetres))now=true;
            if(speedFrom_&&s.ms-speedFrom_->ms>=route::SpeedWindowMs){if(route::ground(speedFrom_->at,s.at)*1000.0/double(s.ms-speedFrom_->ms)>(swift_?gate::SpeedMost:route::TeleportSpeed))now=true;speedFrom_=s;}
            why="teleported";break;}
        }
        if(now){if(!broken_[r]){broken_[r]=true;breach(r,why,s.ms,out);}}
        else if(x.rule!=Rule::NoVehicles||!s.vehicle)broken_[r]=false;
    }
    if(job_.tar.on&&s.inWorld&&state_==State::Running&&s.ms>startMs_){   // a track has a place every two seconds, in whole metres: the replay looks for one who stayed in it
        const auto& t=job_.tar;const uint64_t run=s.ms-startMs_;bool in=false,drowned=false;
        if(t.spread)in=tarSpread(job_,run)-route::ground(job_.start.at,s.at)>(trust_?60:1);
        else if(t.rise){const double under=tarLevel(job_,run)-s.at.y;in=under>(trust_?TarDrowned:TarDeep);drowned=!trust_&&under>TarDrowned;}
        if(t.ground&&run>=uint64_t(t.wait)*1000&&s.bare.value_or(false))in=true;   // (a track does not say what he stood on)
        if(!in)tarIn_=0;
        else if(!tarIn_){tarIn_=s.ms;out.notes.push_back({"The tar has you: get out of it!",true});}
        else if(s.ms-tarIn_>=(trust_?6000:TarMs)||drowned){end(State::Failed,"taken by the tar",s.ms,out);return;}}
    gates(s);picking(s,out);escorting(s,out);prev_=s;
    if(state_!=State::Running)return;
    // Progress along the line.
    if(job_.line){auto a=route::nearest(job_.line->decoded,s.at,progress_,progress_+route::Lookahead);
        if(a.distance<=job_.line->width/2.0&&a.along>progress_)progress_=a.along;}
    if(s.ms>=triggerAt_+TriggerEveryMs){triggerAt_=s.ms;triggers(s,out);}
    if(state_!=State::Running||armedNow())return;
    objectives(s,out);
    if(state_==State::Running)keep(s);
}
std::optional<size_t> Runner::deliverPlace(const std::string& to,Point& at,unsigned& radius) const {
    if(to=="finish"){if(!job_.finish)return std::nullopt;at=job_.finish->at;radius=job_.finish->radius;return size_t(0);}
    for(size_t i=0;i<job_.checkpoints.size();++i)if(job_.checkpoints[i].id==to){at=job_.checkpoints[i].at;radius=job_.checkpoints[i].radius;return i;}
    return std::nullopt;
}
bool Runner::objectiveDone(unsigned si,unsigned oi) const {
    if(convoy_.objectiveDone(si,oi))return true;
    const Objective& o=job_.stages[si].objectives[oi];
    auto cpIndex=[&](const std::string& id){for(unsigned i=0;i<job_.checkpoints.size();++i)if(job_.checkpoints[i].id==id)return i;return 0u;};
    switch(o.kind){
    case ObjectiveKind::Reach:
        for(auto& c:o.checkpoints){const unsigned i=cpIndex(c);
            const bool ok=racing(mode_)?convoy_.reached(i,self_):(o.all&&!trust_?convoy_.reachedAll(i):convoy_.reachedAny(i));
            if(!ok)return false;}
        return true;
    case ObjectiveKind::Points:   // everyone in the match reads the same end from the same points; a track does not show it
        return !trust_&&((racing(mode_)&&field_.finished())||chase_.over(playing())||(racing(mode_)?std::max(pointsMine(),pointsRival()):convoy_.pointsAll())>=o.cases||(o.seconds&&lastMs_>=stageMs_+uint64_t(o.seconds)*1000));
    case ObjectiveKind::Deliver:{
#ifndef MUTANT_JOB_EACH_TOGETHER
        if(o.all&&!trust_){const auto a=convoy_.active();bool all=!a.empty();for(auto p:a)all&=broughtBy(si,oi,p)>=o.cases;return all;}   // (in a race there is nobody but himself in it)
#endif
        return trust_||broughtTo(si,oi)>=o.cases;}
    case ObjectiveKind::Defeat:for(unsigned t=0;t<job_.triggers.size();++t)if(job_.triggers[t].id==o.trigger&&beaten_.count(t))return true;return trust_&&false;
    case ObjectiveKind::Hold:return false;   // said by the member whose clock reached it (ObjectiveDone)
    case ObjectiveKind::Story:return storyDone_;
    case ObjectiveKind::Collect:return picks_.done(pickkinds::tint(o.to),o.cases);   // (any: no colour, -1)
    default:return false;
    }
}
unsigned Runner::sides() const {const auto* p=racing(mode_)?pointsOf(job_,stage_<job_.stages.size()?stage_:0):nullptr;return p?p->sides:0;}
unsigned Runner::chosen(uint64_t player) const {
    if(player!=self_)return field_.late(player);
    if(lateArg_||state_==State::Running)return lateArg_;
    const auto* p=racing(mode_)?pointsOf(job_):nullptr;return p&&p->factions&&faction_>=0?1+unsigned(faction_):0;}   // before the start: what he will say
std::string sideName(const Job& j,unsigned side,bool before){
    const auto* p=pointsOf(j);if(p&&p->factions){const auto& f=factions::Sides[side%factions::Count];return before?f.mark:f.name;}
    return SideNames[side%SidesMax];}
unsigned Runner::side(uint64_t player) const {
    const unsigned n=sides();if(!n)return 0;
    if(const unsigned l=chosen(player))return (l-1)%n;                     // who came later said his own, and so does everybody in a match between the sides of the server
    auto all=field_.members();all.insert(self_);unsigned i=0;for(auto id:all){if(chosen(id))continue;if(id==player)return i%n;++i;}return 0;}
const Area* Runner::base(uint64_t player) const {
    std::vector<const Area*> all;for(auto& a:job_.areas)if(a.side)all.push_back(&a);
    if(all.empty())return nullptr;
    if(sides()){const unsigned s=side(player);for(auto* a:all)if(a->side==s+1)return a;return nullptr;}
    auto ids=(racing(mode_)?field_:convoy_).members();ids.insert(self_);size_t i=0;for(auto id:ids){if(id==player)break;++i;}return all[i%all.size()];}
bool Runner::sheltered(uint64_t player,const Point& p) const {for(unsigned a=0;a<job_.areas.size();++a)if(job_.areas[a].side&&(!sides()||job_.areas[a].side==side(player)+1)&&inArea(a,p))return true;return false;}
bool Runner::foe(uint64_t player) const {return player!=self_&&racing(mode_)&&field_.members().count(player)&&!(sides()&&side(player)==side());}
bool Runner::ally(uint64_t player) const {return player!=self_&&sides()&&racing(mode_)&&field_.members().count(player)&&side(player)==side();}
void Runner::knocked(uint64_t by,uint64_t ms,Out& out){
    (void)ms;if(state_!=State::Running||trust_)return;
    send(EventKind::Out,by?playerTag(by):uint16_t(0),out);out.knocks.push_back({self_,by});}
bool Runner::joinable() const {return state_==State::Running&&!job_.story&&(mode_==Mode::Coop||pointsOf(job_,stage_<job_.stages.size()?stage_:0))&&others()+1<job_.teamMax;}
std::vector<Runner::Score> Runner::scores() const {
    std::vector<Score> v;if(!pointsOf(job_,stage_<job_.stages.size()?stage_:0))return v;
    const Team& t=racing(mode_)?field_:convoy_;auto all=t.members();all.insert(self_);
    if(const unsigned n=sides()){for(unsigned s=0;s<n;++s)v.push_back({0,s,0,s==side()});std::set<unsigned> there;
        for(auto id:all){const unsigned s=side(id);there.insert(s);v[s].points+=id==self_?points_:t.points(id);}
        v.erase(std::remove_if(v.begin(),v.end(),[&](const Score& x){return !there.count(x.side);}),v.end());}
    else for(auto id:all)v.push_back({id,0,id==self_?points_:t.points(id),id==self_});
    std::stable_sort(v.begin(),v.end(),[](const Score& a,const Score& b){return a.points>b.points;});return v;}
Runner::TarNow Runner::tar() const {
    TarNow n;const auto& t=job_.tar;if(!t.on||(state_!=State::Ready&&state_!=State::Held&&state_!=State::Running))return n;
    const uint64_t run=state_==State::Running&&lastMs_>startMs_?lastMs_-startMs_:0;
    if(t.spread)n.radius=tarSpread(job_,run);else if(t.rise)n.level=tarLevel(job_,run);
    n.ground=t.ground&&run>=uint64_t(t.wait)*1000&&state_==State::Running;return n;}
std::string Runner::tarLine(const Point& here) const {
    const auto n=tar();if(!job_.tar.on||state_!=State::Running)return {};
    if(inTar())return "you are in the tar";
    const uint64_t run=lastMs_-std::min(lastMs_,startMs_),wait=uint64_t(job_.tar.wait)*1000;
    if(n.radius){if(*n.radius<=0)return "the tar comes in "+std::to_string((wait-std::min(wait,run)+999)/1000)+" s";return "the tar "+metres(std::max(0.,route::ground(job_.start.at,here)-*n.radius))+" behind you";}
    if(job_.tar.ground&&run<wait)return "the ground turns to tar in "+std::to_string((wait-run+999)/1000)+" s";
    if(n.ground&&!n.level)return "stay off the bare ground";
    if(n.level){const double d=here.y-*n.level;return d>0?"the tar "+metres(d)+" below you":"you are in the tar";}
    return {};}
std::vector<ZoneNow> Runner::zones() const {
    std::vector<ZoneNow> v(job_.areas.size());
    for(unsigned a=0;a<v.size();++a){if(!job_.areas[a].capture)continue;
        auto& z=v[a];z.teams=racing(mode_)&&sides();std::set<uint64_t> in;for(auto id:racing(mode_)?field_.insideWho(a):convoy_.insideWho(a))if(id!=self_)in.insert(id);
        if((holding_||contested_)&&inArea(a,here_))in.insert(self_);
        if(in.empty())continue;
        if(!racing(mode_)){z.who=ZoneNow::Who::Mine;continue;}
        std::set<uint64_t> held;for(auto id:in)held.insert(z.teams?side(id):id);
        if(held.size()>1){z.who=ZoneNow::Who::Fought;continue;}
        z.side=side(*in.begin());z.who=*held.begin()==(z.teams?uint64_t(side()):self_)?ZoneNow::Who::Mine:ZoneNow::Who::Rival;}
    return v;}
unsigned Runner::pointsMine() const {
    if(!sides())return points_;
    unsigned n=points_;for(auto id:field_.members())if(side(id)==side())n+=field_.points(id);return n;}
unsigned Runner::pointsRival() const {
    const unsigned n=sides();if(!n)return field_.pointsBest();
    std::array<unsigned,SidesMax> sum{};for(auto id:field_.members())sum[side(id)]+=field_.points(id);
    unsigned best=0;for(unsigned s=0;s<n;++s)if(s!=side())best=std::max(best,sum[s]);return best;}
std::pair<unsigned,unsigned> Runner::sidePlace() const {
    const unsigned n=sides();if(!n)return {0,0};
    std::array<unsigned,SidesMax> sum{};std::set<unsigned> there{side()};for(auto id:field_.members()){sum[side(id)]+=field_.points(id);there.insert(side(id));}
    unsigned place=1;for(auto s:there)if(s!=side()&&sum[s]>pointsMine())++place;return {place,unsigned(there.size())};}
namespace { std::string minutes(uint64_t ms){const auto s=ms/1000;char b[24];std::snprintf(b,sizeof b,"%u:%02u",unsigned(s/60),unsigned(s%60));return b;} }
uint64_t Runner::pointsLeft() const {
    const auto* p=pointsOf(job_,stage_);if(!p||!p->seconds)return 0;const uint64_t end=stageMs_+uint64_t(p->seconds)*1000;return lastMs_<end?end-lastMs_:0;}
// The crates the sides steal from each other (raid.h): what this player does with them now.
void Runner::stealing(const Sample& s,bool up,Out& out){
    const auto* p=pointsOf(job_,stage_);if(!p||!p->crate||!sides())return;
    if(!raidOn_){raidOn_=true;std::vector<std::pair<unsigned,raid::Vec3>> homes;
        for(auto& a:job_.areas)if(a.side&&a.side<=sides()){auto m=middle(a);if(!a.circle&&!a.band)m.y=job_.start.at.y;homes.push_back({a.side-1,{m.x,m.y,m.z}});}
        raid_.begin(homes);}
    for(auto& [id,p]:seen_)if(id!=self_)raid_.follow(id,{p.x,p.y,p.z},s.ms);
    const auto in=field_.active();for(auto& c:raid_.crates())if(c.is==raid::Is::Carried&&c.by!=self_&&!in.count(c.by)){raid_.gone(c.by,c.at,s.ms);break;}
    // On foot: who gets into a vehicle, is knocked out, dies or goes to his room loses it there. With a page open he keeps it, and takes none.
    const bool fit=!s.out&&!s.vehicle&&!(s.flagsKnown&&(s.flags&(FlagsAway|FlagPrivateRoom)))&&s.vitals!=Vitals::Dead&&s.vitals!=Vitals::Down&&s.vitals!=Vitals::Caught;
    raid::Self me{self_,side(),{s.at.x,s.at.y,s.at.z},fit,false,!up};for(unsigned a=0;a<job_.areas.size();++a)me.home|=job_.areas[a].side==side()+1&&inArea(a,s.at);
    for(auto& d:raid_.step(me,s.ms)){send(EventKind::Raid,raid::word(d),out);if(!d.again)out.raids.push_back({self_,d});if(d.did==raid::Did::Brought)points_+=p->crate;}}
// They catch each other (chase.h). Everybody who plays, he with them; and who began it: the run's number comes from him.
std::set<uint64_t> Runner::playing() const {auto all=(racing(mode_)?field_:convoy_).active();all.insert(self_);return all;}
std::map<uint64_t,Point> Runner::beside() const {
    std::map<uint64_t,Point> v;const auto in=(racing(mode_)?field_:convoy_).active();
    for(auto& [id,at]:seen_)if(const auto t=seenAt_.find(id);id!=self_&&in.count(id)&&t!=seenAt_.end()&&lastMs_<t->second+1500)v[id]=at;
    return v;}
std::optional<uint64_t> Runner::starter() const {const uint32_t d=digest32(doc_);for(auto id:playing())if(team_&&teamId(id,d)==team_)return id;return std::nullopt;}
Runner::ChaseNow Runner::chaseNow() const {
    ChaseNow n;const auto* p=pointsOf(job_,stage_);if(!chase_.on()||!p||state_!=State::Running)return n;
    const uint64_t run=lastMs_-std::min(lastMs_,stageMs_),lead=uint64_t(p->lead)*1000;n.on=true;n.hide=p->hide;n.it=chase_.it();n.mine=chase_.catches(self_);n.spread=chase_.kind()==chase::Kind::Spread;n.lead=run<lead?lead-run:0;n.free=chase_.free(playing());return n;}
void Runner::chasing(const Sample& s,bool up,uint64_t dt,Out& out){
    const auto* p=pointsOf(job_,stage_);if(!p||p->chase.empty()||!racing(mode_))return;
    if(!chase_.on()){chase_.begin(chase::find(p->chase)->kind,self_);}
    if(!chaseFrom_)chaseFrom_=s.ms;
    const auto all=playing();const uint64_t from=stageMs_+uint64_t(p->lead)*1000;const bool early=s.ms<std::max(from,stageMs_+2000);
    // Whoever comes later is told who catches: until then, and for a while, nobody does, least of all he.
    if(isLate()&&!chase_.knows()&&s.ms<chaseFrom_+ChaseToldMs){if(up)freeMs_+=dt;return;}
    // Who catches is worked out alike in every game, and said once by the one it is: at the beginning, and when whoever caught has left.
    const bool other=chase_.there(all,starter(),s.ms,early);if(early)chaseSaid_=false;else if((!chaseSaid_||other)&&chase_.catches(self_)&&(chase_.kind()==chase::Kind::Tag||chase_.it().size()==1)){send(EventKind::Caught,playerTag(self_),out);chaseSaid_=true;}else chaseSaid_=true;
    if(s.ms<from)return;                                                                                                // the others get away first
    if(!chase_.catches(self_)){if(up)freeMs_+=dt;while(freeMs_>=1000){freeMs_-=1000;++points_;}return;}
    if(!up)return;
    std::map<uint64_t,chase::Vec3> others;for(auto& [id,at]:seen_)if(const auto t=seenAt_.find(id);t!=seenAt_.end()&&s.ms<t->second+1500)others[id]={at.x,at.y,at.z};
    if(const auto whom=chase_.touch({s.at.x,s.at.y,s.at.z},others,all,s.ms)){chase_.caught(self_,*whom,s.ms);send(EventKind::Caught,playerTag(*whom),out);out.catches.push_back({self_,*whom});}}
// What he takes on the way from the last place he was seen at to this one.
void Runner::picking(const Sample& s,Out& out){
    if(!picks_.on())return;
    const bool up=s.inWorld&&!s.out&&!(s.flagsKnown&&(s.flags&(FlagsAway|FlagPrivateRoom)))&&s.vitals!=Vitals::Dead&&s.vitals!=Vitals::Down&&s.vitals!=Vitals::Caught;
    if(!up)picks_.lose(self_);                                   // and what he had of them is over
    else if(prev_){
        // Put somewhere else (a set-back, a fast travel): nothing that lies between.
        const bool put=!prev_->inWorld||route::ground(prev_->at,s.at)>gate::JumpFree+gate::SpeedMost*double(s.ms-prev_->ms)/1000||returned(*prev_,s);
        const auto at=[](const Point& p){return picks::Vec3{p.x,p.y,p.z};};
        for(auto& t:picks_.step(at(put?s.at:prev_->at),at(s.at),s.vehicle,s.ms,trust_?PickSlackMetres:0)){
            out.picks.push_back(t);pickNow_.push_back(t.index);if(trust_)continue;
            if(picks_.things()[t.index].kind==pickkinds::Id::Crystal&&pointsOf(job_,stage_)){unsigned n=0,k=0;for(auto& o:job_.objects)if(!o.pick.empty()&&k++==t.index)n=o.worth;points_=std::min(points_+n,65535u);}
#ifndef MUTANT_JOB_PICK_TRACK
            // Both ends of the way it was on: the server's replay finds it where he did, however quick he was.
            if(racing(mode_)){if(!put){keep(*prev_,true);if(!track_.empty())track_.back().kept=true;}keep(s,true);if(!track_.empty())track_.back().kept=true;}
#endif
        }}
    if(const auto w=picks_.say(s.ms);w&&!trust_)send(EventKind::Pick,*w,out);}
// What this player has scored since the last sample. In a convoy each thing is scored by one of them: a zone by the first of those
// in it, a checkpoint by who got there first, a trap by who set it off.
void Runner::scorePoints(const Sample& s,Out& out){
    if(trust_||!pointsOf(job_,stage_))return;
    const uint64_t dt=pointsAt_&&s.ms>pointsAt_?std::min<uint64_t>(s.ms-pointsAt_,1000):0;pointsAt_=s.ms;
    const bool up=s.inWorld&&!s.out&&!(s.flagsKnown&&(s.flags&FlagsAway))&&s.vitals!=Vitals::Dead&&s.vitals!=Vitals::Down&&s.vitals!=Vitals::Caught;
    contested_=holding_=false;const unsigned before=points_;
    for(unsigned a=0;a<job_.areas.size();++a){if(!job_.areas[a].capture||!up||!inArea(a,s.at))continue;
        if(racing(mode_)){bool foe=false,mate=false;for(auto id:field_.insideWho(a)){if(!sides()||side(id)!=side())foe=true;else mate|=id<self_;}   // a side scores once however many hold it
            if(foe){contested_=true;continue;}if(mate){holding_=true;continue;}}
        else{const auto who=convoy_.insideWho(a);if(!who.empty()&&*who.begin()!=self_){holding_=true;continue;}}
        holding_=true;heldMs_+=dt;}
    while(heldMs_>=1000){heldMs_-=1000;++points_;}
    for(unsigned c=0;c<job_.checkpoints.size();++c){if(!up||pointsCp_.count(c)||!reaches(c,s))continue;
        pointsCp_.insert(c);lastCp_=int(c);if(mode_==Mode::Coop&&convoy_.reachedAny(c))continue;
        if(!convoy_.reached(c,self_))send(EventKind::Checkpoint,uint16_t(c),out);
        points_+=PointsCheckpoint;out.notes.push_back({callName(job_.checkpoints[c],c)+": +"+std::to_string(PointsCheckpoint)+" points.",false});}
    for(auto t:beaten_)if(pointsTrap_.insert(t).second){
        if(mode_==Mode::Coop){const auto f=convoy_.fired(t);if(f&&f->second!=self_)continue;}
        const unsigned n=beatenWorth(job_.triggers[t]);points_+=n;out.notes.push_back({std::string(n==PointsBoss?"Boss":"Enemies")+" beaten: +"+std::to_string(n)+" points.",false});}
    stealing(s,up,out);chasing(s,up,dt,out);
    points_=std::min(points_,65535u);
    const auto* goal=pointsOf(job_,stage_);   // the last one always goes out: it ends the match for the others too (live jm1: it did not)
    if(points_!=pointsSent_&&(points_>before+1||s.ms>=pointsSentAt_+1000||(racing(mode_)?pointsMine():convoy_.pointsAll())+points_-pointsSent_>=goal->cases||(goal->seconds&&!pointsLeft()))){pointsSent_=points_;pointsSentAt_=s.ms;send(EventKind::Points,uint16_t(points_),out);}
}
void Runner::objectives(const Sample& s,Out& out){
    if(stage_>=job_.stages.size())return;
    if(trust_&&mode_==Mode::Coop)return;   // the server's replay of one convoy member: the others' part is not in his track
    // Another member finished stages: this game follows.
    while(mode_==Mode::Coop&&convoy_.stagesDone()>stage_&&stage_<job_.stages.size()){
        ++stage_;stageMs_=s.ms;std::fill(holdSince_.begin(),holdSince_.end(),0);std::fill(surviveSince_.begin(),surviveSince_.end(),0);
        if(stage_<job_.stages.size())out.notes.push_back({"Stage "+std::to_string(stage_+1)+"/"+std::to_string(job_.stages.size())+".",false});}
    if(stage_>=job_.stages.size()){end(State::Finished,"",s.ms,out);return;}
    const Stage& st=job_.stages[stage_];scorePoints(s,out);
    for(unsigned oi=0;oi<st.objectives.size();++oi){
        const Objective& o=st.objectives[oi];
        if(objectiveDone(stage_,oi))continue;
        bool done=false;
        switch(o.kind){
        case ObjectiveKind::Reach:{
            for(size_t k=0;k<o.checkpoints.size();++k){
                unsigned i=0;for(unsigned c=0;c<job_.checkpoints.size();++c)if(job_.checkpoints[c].id==o.checkpoints[k])i=c;
                const bool mine=convoy_.reached(i,self_);
                if(!mine&&reaches(i,s)){
                    lastCp_=int(i);send(EventKind::Checkpoint,uint16_t(i),out);keep(s,true);
                    const std::string name=callName(job_.checkpoints[i],i);
                    out.notes.push_back({name+" reached.",false,true});}
                // In order: the next one counts only once this one is done by the objective's rule.
                const bool ok=racing(mode_)?convoy_.reached(i,self_):(o.all?convoy_.reachedAll(i):convoy_.reachedAny(i));
#ifndef MUTANT_JOB_ORDER_IGNORED
                if(o.order&&!ok)break;
#endif
            }
            done=objectiveDone(stage_,oi);break;}
        case ObjectiveKind::Follow:{
            Point end=job_.line->decoded.back();unsigned radius=job_.finish?job_.finish->radius:std::max(2u,job_.line->width/2);
            if(job_.finish&&route::ground(job_.finish->at,end)<1)end=job_.finish->at;
            done=s.inWorld&&route::ground(s.at,end)<=radius&&progress_>=total_-radius-route::FinishSlack;break;}
        case ObjectiveKind::Deliver:{
            Point at;unsigned radius=0;if(!deliverPlace(o.to,at,radius))break;
            careful(oi,o,s.ms,out);if(state_!=State::Running)return;
            if(s.inWorld&&inZone(at,radius,s.at)){
                unsigned n=o.cases;
                // A job with cargo of its own: only that counts, in his hands or set down inside the zone.
                if(s.cargo){n=0;const unsigned goal=goalOf(stage_,oi);std::map<unsigned,unsigned> more;
                    for(auto& x:pieces(o)){if(!counts(o,x,at,radius))continue;
                        if(!x.number||x.number>BroughtMax||goal>=BroughtGoals)++n;
                        else if(!counted(stage_,oi,x))more[(x.number-1)/8]|=1u<<((x.number-1)%8);}
                    for(auto& [block,mask]:more)send(EventKind::Brought,broughtArg(goal,block,mask|convoy_.broughtMask(goal,block,self_)),out);
                    n=std::min(n,63u);}
                else if(s.cases)n=std::min<unsigned>(*s.cases,63);else casesVerified_=false;
                auto& said=deliveredSaid_[{stage_,oi}];
                if(n>said){said=n;send(EventKind::Delivered,deliveredArg(stage_,oi,n),out);}}
            done=objectiveDone(stage_,oi);break;}
        case ObjectiveKind::Defeat:done=objectiveDone(stage_,oi);break;
        case ObjectiveKind::Talk:done=heardOut(o.to);break;
        case ObjectiveKind::Bring:done=hasArrived(o.to);break;
        case ObjectiveKind::Escort:for(auto& r:rolls_)if(r.roll.there())for(auto& x:job_.objects)done|=x.id==o.to&&x.moves.path==r.path;
            break;
        case ObjectiveKind::Collect:done=objectiveDone(stage_,oi);break;
        case ObjectiveKind::Points:done=objectiveDone(stage_,oi);break;
        case ObjectiveKind::Story:done=storyDone_;break;
        case ObjectiveKind::Survive:{
            bool inside=true;if(!o.area.empty())for(unsigned a=0;a<job_.areas.size();++a)if(job_.areas[a].id==o.area)inside=s.inWorld&&inArea(a,s.at);
            if(!inside){surviveSince_[oi]=0;break;}
            if(!surviveSince_[oi])surviveSince_[oi]=o.area.empty()?stageMs_+1:s.ms+1;
            done=s.ms+1-surviveSince_[oi]>=uint64_t(o.seconds)*1000;break;}
        case ObjectiveKind::Outlast:{
            if(trust_)break;   // what the others did is not in his track
            bool over=false;for(unsigned k=0;k<st.objectives.size();++k)over|=st.objectives[k].kind==ObjectiveKind::Survive&&objectiveDone(stage_,k);
            const auto& all=(racing(mode_)?field_:convoy_).members();done=over||(all.size()>all.count(self_)&&!others());break;}
        case ObjectiveKind::Hold:{
            unsigned a=0;for(unsigned k=0;k<job_.areas.size();++k)if(job_.areas[k].id==o.area)a=k;
            const unsigned n=mode_==Mode::Coop?convoy_.inside(a):(s.inWorld&&inArea(a,s.at)?1u:0u);
            if(trust_||n>=o.players){if(!holdSince_[oi])holdSince_[oi]=s.ms+1;done=trust_||s.ms+1-holdSince_[oi]>=uint64_t(o.seconds)*1000;}
            else holdSince_[oi]=0;
            break;}
        }
        if(trust_&&(o.kind==ObjectiveKind::Deliver||o.kind==ObjectiveKind::Defeat||o.kind==ObjectiveKind::Talk||o.kind==ObjectiveKind::Bring||o.kind==ObjectiveKind::Escort))done=true;
        if(done&&!convoy_.objectiveDone(stage_,oi))send(EventKind::ObjectiveDone,objectiveArg(stage_,oi),out);
    }
    // The stage: all its objectives, or one with "any".
    unsigned n=0;for(unsigned oi=0;oi<st.objectives.size();++oi)if(objectiveDone(stage_,oi))++n;
    if(st.any?n>0:n==st.objectives.size()){
#ifndef MUTANT_JOB_LAST_UNSAID
        // Goals are looked at in every step, triggers ten times a second: what hangs on the very thing that ends the run comes before the end, or it never would (live pq4: somebody was home, and one of two was not told).
        if(stage_+1==job_.stages.size()&&triggerAt_!=s.ms){const unsigned at=stage_;triggerAt_=s.ms;triggers(s,out);if(state_!=State::Running||armedNow()||stage_!=at)return;}
#endif
        send(EventKind::StageDone,uint16_t(stage_),out);++stage_;stageMs_=s.ms;
        std::fill(holdSince_.begin(),holdSince_.end(),0);std::fill(surviveSince_.begin(),surviveSince_.end(),0);
        if(stage_>=job_.stages.size()){end(State::Finished,"",s.ms,out);return;}
        out.notes.push_back({"Stage "+std::to_string(stage_+1)+"/"+std::to_string(job_.stages.size())+".",false});}
}
void Runner::triggers(const Sample& s,Out& out){
    auto isBeaten=[&](const When& c){for(unsigned x=0;x<job_.triggers.size();++x)if(job_.triggers[x].id==c.ref){const auto f=fallen_.find(x);return beaten_.count(x)>0||(c.beaten&&f!=fallen_.end()&&f->second>=c.beaten);}return false;};
    for(auto& [t,seen]:s.spawns)if(t<job_.triggers.size()&&(convoy_.firedBy(t,self_)||convoy_.fired(t))){auto& n=fallen_[t];n=std::max(n,seen.fallen);}
    // Which areas the porter is in: the grid's cell, and the areas too big for it.
    std::vector<bool> in(job_.areas.size(),false);
    if(s.inWorld){
        auto it=grid_.find({int(std::floor(s.at.x/GridMetres)),int(std::floor(s.at.z/GridMetres))});
        if(it!=grid_.end())for(auto a:it->second)in[a]=inArea(a,s.at);
        for(auto a:wide_)in[a]=inArea(a,s.at);
        // Who is dead holds no zone and keeps nobody from one (live jm7: from the Seam he scored).
        if(s.out||(s.flagsKnown&&(s.flags&FlagsAway))||s.vitals==Vitals::Dead)for(unsigned a=0;a<in.size();++a)if(job_.areas[a].capture)in[a]=false;}
    for(unsigned a=0;a<job_.areas.size();++a)if(in[a]!=areaIn_[a]&&trapAreas_.count(a))send(in[a]?EventKind::AreaIn:EventKind::AreaOut,uint16_t(a),out);
    const std::vector<bool> was=areaIn_;areaIn_=in;
    for(unsigned t=0;t<job_.triggers.size()&&state_==State::Running;++t){
        const Trigger& g=job_.triggers[t];const When& w=g.when;bool now=false;
        const bool convoy=mode_==Mode::Coop&&g.who!=Who::Each;
        auto areaOf=[&](const std::string& id){for(unsigned a=0;a<job_.areas.size();++a)if(job_.areas[a].id==id)return a;return 0u;};
        auto cpOf=[&](const std::string& id){for(unsigned c=0;c<job_.checkpoints.size();++c)if(job_.checkpoints[c].id==id)return c;return 0u;};
        auto stageOf=[&](const std::string& id){for(unsigned c=0;c<job_.stages.size();++c)if(job_.stages[c].id==id)return c;return 0u;};
        switch(w.kind){
        case WhenKind::Enter:{unsigned a=areaOf(w.ref);now=convoy&&g.who==Who::All?convoy_.insideAll(a):in[a];break;}
        case WhenKind::Leave:{unsigned a=areaOf(w.ref);
            if(convoy&&g.who==Who::All){const bool any=convoy_.inside(a)>0;if(any)everIn_[t]=true;now=!any&&everIn_[t];if(now)everIn_[t]=false;}   // everyone out again
            else now=was[a]&&!in[a];
            break;}
        case WhenKind::Checkpoint:{unsigned c=cpOf(w.ref);
            now=convoy&&g.who==Who::All?convoy_.reachedAll(c):convoy&&g.who==Who::Team?convoy_.reachedAny(c):reaches(c,s);break;}
        case WhenKind::StageStart:now=stage_==stageOf(w.ref);break;
        case WhenKind::StageEnd:now=stage_>stageOf(w.ref);break;
        case WhenKind::After:now=s.ms>=(w.sinceStage?stageMs_:startMs_)+uint64_t(w.seconds)*1000;break;
        case WhenKind::Down:now=s.vitals==Vitals::Down||s.vitals==Vitals::Dead;break;
        case WhenKind::Caught:now=s.vitals==Vitals::Caught;break;
#ifndef MUTANT_JOB_LOST_UNHAD
        case WhenKind::CasesBelow:if(s.cases&&*s.cases>=w.cases)everIn_[t]=true;now=s.cases&&everIn_[t]&&*s.cases<w.cases;break;   // he had so many: whoever never did has lost nothing (it came as the run began)
#else
        case WhenKind::CasesBelow:now=s.cases&&*s.cases<w.cases;break;
#endif
        case WhenKind::Cleared:now=isBeaten(w);break;
        case WhenKind::Talk:for(auto& x:talkNow_)now|=int(x.first)==personIndex(job_,w.ref)&&(!w.answer||x.second==w.answer);break;
        case WhenKind::Picked:for(auto i:pickNow_)now|=int(i)==pickIndex(job_,w.ref);break;
        case WhenKind::Arrived:for(auto i:arrivedNow_)now|=int(i)==personIndex(job_,w.ref);break;
        case WhenKind::Crystals:now=picks_.done(pickkinds::tint(w.ref),w.cases);break;
#ifndef MUTANT_JOB_NEAR_ANYWHERE
        case WhenKind::Near:if(s.inWorld)for(auto& a:g.actions)if(a.kind==ActionKind::Spawn&&route::ground(a.at,s.at)<=double(w.metres))now=true;
            break;
#else
        case WhenKind::Near:now=true;break;
#endif
        }
        if(!g.also.empty()){   // each counts from when it came true, whoever of the convoy did it
            auto done=[&](const When& c){switch(c.kind){
                case WhenKind::Enter:{const unsigned a=areaOf(c.ref);return bool(in[a])||(convoy&&convoy_.inside(a)>0);}
                case WhenKind::Checkpoint:{const unsigned p=cpOf(c.ref);return convoy?convoy_.reachedAny(p)||reaches(p,s):reaches(p,s);}
                case WhenKind::StageStart:return stage_>=stageOf(c.ref);
                case WhenKind::StageEnd:return stage_>stageOf(c.ref);
                case WhenKind::After:return s.ms>=(c.sinceStage?stageMs_:startMs_)+uint64_t(c.seconds)*1000;
                case WhenKind::Cleared:return isBeaten(c);
                case WhenKind::Talk:return convoy_.talked(unsigned(std::max(0,personIndex(job_,c.ref))),c.answer);
                case WhenKind::Picked:return picks_.times(unsigned(std::max(0,pickIndex(job_,c.ref))))>0;
                case WhenKind::Arrived:return hasArrived(c.ref);
                case WhenKind::Crystals:return picks_.done(pickkinds::tint(c.ref),c.cases);
                default:return false;}};
            if(done(w))met_[t]|=1;
            for(size_t i=0;i<g.also.size();++i)if(done(g.also[i]))met_[t]|=uint8_t(2u<<i);
            now=met_[t]==uint8_t((2u<<g.also.size())-1);}
        if(now&&grows(g)&&s.ms<startMs_+CrowdMs)continue;                       // first he has to have heard who begins with him: each game calls its own of them (live ps31: two for the one, four for the other)
        bool edge=now&&!condition_[t];condition_[t]=now;
        // A clock that repeats: with `every`, "after N s" comes again each time that long has gone by (matrix dm3: it came once).
        if(!edge&&now&&!g.once&&g.also.empty()&&w.kind==WhenKind::After&&lastFired_[t]&&s.ms>=lastFired_[t]+uint64_t(g.every)*1000)edge=true;
        if(!edge)continue;
        if(g.once){
#ifndef MUTANT_JOB_ONCE_TWICE
            if(convoy?convoy_.fired(t).has_value():convoy_.firedBy(t,self_))continue;
#endif
        }else if(lastFired_[t]&&s.ms<lastFired_[t]+uint64_t(g.every)*1000)continue;
        fire(t,out);
        if(state_!=State::Running||armedNow()){talkNow_.clear();pickNow_.clear();arrivedNow_.clear();return;}
    }
    talkNow_.clear();pickNow_.clear();arrivedNow_.clear();
}
bool Runner::heardOut(const std::string& id) const {const int n=personIndex(job_,id);return n>=0&&convoy_.talked(unsigned(n));}
// Where a job sets back whoever falls: from A to B at once, and B is at the start or at a checkpoint he had already. A track of a run tells no more than that.
bool Runner::returned(const Sample& a,const Sample& b) const {
    if((!job_.falls&&!sendsBack(job_))||b.ms<=a.ms)return false;
    const double far=route::ground(a.at,b.at);if(far<6||far*1000/double(b.ms-a.ms)<12)return false;
    constexpr double Near=35;if(route::ground(job_.start.at,b.at)<=job_.start.radius+Near)return true;
    for(unsigned c=0;c<job_.checkpoints.size();++c)if((convoy_.reached(c,self_)||int(c)==lastCp_)&&route::ground(middle(job_.checkpoints[c]),b.at)<=job_.checkpoints[c].radius+Near)return true;
    return false;}
personkinds::Talk Runner::says(const std::string& id) const {
    const auto* p=personOf(job_,id);if(!p)return {};
    auto t=p->talk;const int n=personIndex(job_,id);if(n<0||t.answers.empty())return t;
    // An answer that only said or showed something, or moved a piece of scenery, can be given again, and so can another one. One that brought somebody or changed the job is final.
    bool done=false;using A=ActionKind;
    for(unsigned a=1;a<=t.answers.size();++a)if(convoy_.talked(unsigned(n),a))for(auto& g:job_.triggers){
        const auto is=[&](const When& w){return w.kind==WhenKind::Talk&&w.ref==id&&(!w.answer||w.answer==a);};bool his=is(g.when);for(auto& w:g.also)his|=is(w);
        if(his)for(auto& x:g.actions)done|=x.kind!=A::Message&&x.kind!=A::Marker&&x.kind!=A::Song&&x.kind!=A::Light&&x.kind!=A::Move&&x.kind!=A::Show&&x.kind!=A::Back;}
    if(done){t.answers.clear();t.lines.pop_back();}
    return t;}
void Runner::talked(const std::string& id,unsigned answer,Out& out){
    const int n=personIndex(job_,id);if(n<0||n>63||state_!=State::Running||trust_)return;
    answer=std::min(answer,unsigned(personkinds::AnswersMax));talkNow_.push_back({unsigned(n),answer});send(EventKind::Talk,uint16_t(unsigned(n)|answer<<6),out);walksOn(unsigned(n),answer,self_);}
// Somebody who walks once they are told to: whoever heard them out has told them, and leads those who come along.
void Runner::walksOn(unsigned n,unsigned answer,uint64_t player){
    int at=-1;const Object* o=nullptr;for(auto& x:job_.objects)if(!x.person.empty()&&++at==int(n))o=&x;
    if(!o||!o->walks.any()||(o->walks.as!="along"&&!o->walks.told)||(o->walks.answer&&o->walks.answer!=answer))return;
    auto& w=walkers_[n];if(w.out&&o->walks.as=="along")return;                          // with whom they go by now is said by Lead, in whatever order one hears of it
    if(!w.out){w.out=true;w.since=state_==State::Running||state_==State::Suspended?lastMs_:0;}
    w.with=player;w.waits=false;}
void Runner::whereabouts(const std::string& id,const Point& at){if(const int n=personIndex(job_,id);n>=0)folk_[unsigned(n)]=at;}
Point Runner::folkAt(const Object& p) const {const auto i=folk_.find(unsigned(personIndex(job_,p.id)));return i==folk_.end()?p.spawn.at:i->second;}
void Runner::welcome(Out& out){
    if(chase_.on()&&chase_.catches(self_)&&state_==State::Running&&!trust_)send(EventKind::Caught,playerTag(self_),out);   // whoever comes now has to know whom to run from
    if(racing(mode_)||trust_||(state_!=State::Running&&state_!=State::Suspended))return;
    int n=-1;for(auto& o:job_.objects)if(!o.person.empty()){++n;if(const auto i=walkers_.find(unsigned(n));i!=walkers_.end()&&i->second.out&&i->second.with==self_&&o.walks.told)send(EventKind::Lead,uint16_t(unsigned(n)|std::min<uint64_t>(511,walked(o.id)/2000)<<7),out);}}
uint64_t Runner::setOut(const std::string& id) const {
    const auto* o=personOf(job_,id);if(!o||!o->walks.any()||(state_!=State::Running&&state_!=State::Suspended))return 0;
    if(o->walks.as!="along"&&!o->walks.told)return std::max<uint64_t>(startMs_,1);
    const auto i=walkers_.find(unsigned(personIndex(job_,id)));return i==walkers_.end()||!i->second.out?0:std::max<uint64_t>(i->second.since?i->second.since:startMs_,1);}
uint64_t Runner::walked(const std::string& id) const {
    const uint64_t since=setOut(id);const auto i=walkers_.find(unsigned(personIndex(job_,id)));const int64_t t=int64_t(lastMs_)-int64_t(since)-(i==walkers_.end()?0:i->second.paused);return since&&t>0?uint64_t(t):0;}
void Runner::delayed(const std::string& id,int64_t ms,Out& out){
    const int n=personIndex(job_,id);const auto i=walkers_.find(unsigned(n));if(n<0||n>63||i==walkers_.end()||!i->second.out||state_!=State::Running||trust_)return;
    auto& w=i->second;w.paused+=ms;w.untold+=ms;if(racing(mode_)||w.with!=self_||std::llabs(w.untold)<3000||lastMs_<w.toldAt+5000)return;
    w.untold=0;w.toldAt=lastMs_;send(EventKind::Lead,uint16_t(unsigned(n)|std::min<uint64_t>(511,walked(id)/2000)<<7),out);}
std::optional<uint64_t> Runner::leader(const std::string& id) const {const auto i=walkers_.find(unsigned(personIndex(job_,id)));return i==walkers_.end()||i->second.waits?std::nullopt:i->second.with;}
bool Runner::waits(const std::string& id) const {const auto i=walkers_.find(unsigned(personIndex(job_,id)));return i!=walkers_.end()&&i->second.waits;}
void Runner::lead(const std::string& id,bool comes,Out& out){
    const int n=personIndex(job_,id);if(n<0||n>63||state_!=State::Running||trust_)return;
    const auto i=walkers_.find(unsigned(n));if(i==walkers_.end()||!i->second.out||personOf(job_,id)->walks.as!="along")return;
    i->second.waits=!comes;if(comes)i->second.with=self_;send(EventKind::Lead,uint16_t(unsigned(n)|(comes?64u:0u)),out);}
bool Runner::hasArrived(const std::string& id) const {return arrived_.count(unsigned(personIndex(job_,id)))>0;}
void Runner::arrived(const std::string& id,Out& out){
    const int n=personIndex(job_,id);if(n<0||n>63||state_!=State::Running||trust_||!arrived_.insert(unsigned(n)).second)return;
    arrivedNow_.insert(unsigned(n));send(EventKind::Arrived,uint16_t(n),out);}
void Runner::fire(unsigned t,Out& out){
    const Trigger& g=job_.triggers[t];lastFired_[t]=lastMs_;
    // Of several one: what the others heard before him, else his own pick.
    unsigned picked=0;if(g.pick){picked=std::max(convoy_.picked(t),field_.picked(t));
        if(!picked){std::vector<unsigned> l;for(size_t i=0;i<g.actions.size();++i)if(g.actions[i].kind==ActionKind::Spawn)l.push_back(unsigned(i)+1);
            uint64_t h=lastMs_*0x9e3779b97f4a7c15ull+self_*31+t;h^=h>>29;h*=0xbf58476d1ce4e5b9ull;h^=h>>32;if(!l.empty())picked=l[size_t(h%l.size())];}}
    else if(grows(g))picked=crowd(t);
    send(EventKind::Trigger,triggerArg(t,picked),out);bool moves=false;
    for(auto& a:g.actions){
        if(!does(t,size_t(&a-g.actions.data())))continue;
        switch(a.kind){
        case ActionKind::Message:out.notes.push_back({a.text,false});break;
        case ActionKind::Song:out.songs.push_back(a.song);break;
        case ActionKind::Light:out.lights.push_back({a.light,a.seconds});break;
        case ActionKind::Move:if(!g.once||!movedOnce_.count(t))setOff(a.object,out);moves=true;break;   // once is once for all of them, in a race too
        case ActionKind::Show:out.shots.push_back(a.object);break;
        case ActionKind::Back:out.back=true;break;
        case ActionKind::Succeed:if(!a.text.empty())out.notes.push_back({a.text,false});stage_=unsigned(job_.stages.size());end(State::Finished,"",lastMs_,out);return;
        case ActionKind::Fail:failedRule_=0xffff;end(State::Failed,a.text,lastMs_,out);return;
        case ActionKind::Stage:{unsigned to=0;for(unsigned c=0;c<job_.stages.size();++c)if(job_.stages[c].id==a.stage)to=c;
            if(to>0)send(EventKind::StageDone,uint16_t(to-1),out);
            stage_=to;stageMs_=lastMs_;out.notes.push_back({"Stage "+std::to_string(stage_+1)+"/"+std::to_string(job_.stages.size())+".",false});break;}
        case ActionKind::Arena:
            if(arena_.step){out.notes.push_back({"A trap is already running.",true});break;}
            arena_.step=1;arena_.trigger=t;arena_.code=a.replay;arena_.askedAt=lastMs_;arena_.since=lastMs_;arena_.from=prev_?prev_->at:Point{};arena_.beaten=false;
            out.actions.push_back({t,a,false,0,stage_});
            if(trust_)break;   // the replay: armed; the track's suspended points are the trip (running())
            state_=State::Suspended;
            if(prev_)keep(*prev_,true);
            break;
        case ActionKind::BossTrap:
            if(trapRuns(a.boss)){
                // A catcher trap is watched alone (its fight is "any catcher fight"); arena traps beside each other, each by
                // its own fight, at most MaxArenaTraps.
                const bool arena=arenaType(a.boss).has_value();size_t arenas=0;bool catcher=false,same=false;
                bool sibling=false;
                for(auto& x:watched_){if(x.arena)++arenas;else catcher=true;if(x.trigger==t){sibling=true;if(x.boss==a.boss)same=true;}}
                if(!sibling)unbeaten_.erase(t);
                bool room=watched_.empty();
#ifndef MUTANT_JOB_ARENA_ONE
                if(arena)room=!catcher&&!same&&arenas<MaxArenaTraps;
#endif
                if(room){Trap k;k.on=true;k.arena=arena;k.boss=a.boss;k.trigger=t;k.askedAt=lastMs_;watched_.push_back(k);}}
            out.actions.push_back({t,a,false,0,stage_});break;
        default:out.actions.push_back({t,sized(t,a),false,0,stage_});break;
        }
    }
    if(moves)movedOnce_.insert(t);
}
void Runner::resetCatchOutcomes(){
#ifndef MUTANT_JOB_CATCHFEED_OUTCOME_KEPT
    for(auto& trap:watched_)trap.outcome=CatchOutcome::Unknown;
#endif
}
void Runner::trapRefused(unsigned t,const std::string& why,Out& out,const std::string& boss){
    auto it=std::find_if(watched_.begin(),watched_.end(),[&](const Trap& x){return x.trigger==t&&(boss.empty()||x.boss==boss);});
    if(it==watched_.end())return;
    if(it->arena)unbeaten_.insert(t);
    watched_.erase(it);out.notes.push_back({"The trap did not start"+(why.empty()?std::string():": "+why)+". "+job_.name+" goes on.",true});
}
void Runner::spawnRefused(unsigned t,const std::string& why,Out& out){
    if(state_!=State::Running||t>=job_.triggers.size()||beaten_.count(t)||!job_.triggers[t].once)return;   // not once: it may come next time
    if(mode_==Mode::Coop)for(auto id:convoy_.active())if(id!=self_)return;
#ifndef MUTANT_JOB_SPAWN_REFUSED_WAITS
    for(size_t s=stage_;s<job_.stages.size();++s){if(job_.stages[s].any)continue;
        for(auto& o:job_.stages[s].objectives)if(o.kind==ObjectiveKind::Defeat&&o.trigger==job_.triggers[t].id){
            failedRule_=0xffff;end(State::Failed,"what has to be beaten did not come"+(why.empty()?std::string():" ("+why+")"),lastMs_,out);return;}}
#else
    (void)why;(void)out;
#endif
}
void Runner::arenaRefused(unsigned t,Out& out){
    if(state_!=State::Suspended||arena_.trigger!=t)return;
    arena_={};state_=State::Running;out.notes.push_back({"The trap did not start: "+job_.name+" goes on.",true});
}
void Runner::setOff(const std::string& piece,Out& out){out.told.push_back(piece);for(auto& o:job_.objects)if(o.id==piece)for(auto& r:rolls_)r.out|=o.moves.with&&r.path==o.moves.path;}
// What only goes on while somebody is with it. Each game counts those around it as it sees them; the first of them by number says every now and then how far it is, and when it stops.
void Runner::escorting(const Sample& s,Out& out){
    if(rolls_.empty()||trust_||state_!=State::Running)return;
    const double dt=prev_&&s.ms>prev_->ms?double(std::min<uint64_t>(s.ms-prev_->ms,1000))/1000:0;
    const bool up=s.inWorld&&!s.out&&!(s.flagsKnown&&(s.flags&FlagsAway))&&s.vitals!=Vitals::Dead&&s.vitals!=Vitals::Down&&s.vitals!=Vitals::Caught;
    for(size_t i=0;i<rolls_.size();++i){auto& r=rolls_[i];if(!r.roll.on()||(r.told&&!r.out))continue;
        std::set<uint64_t> with;if(up&&r.roll.with({s.at.x,s.at.z,s.at.y}))with.insert(self_);
        for(auto& [id,at]:seen_)if(const auto t=seenAt_.find(id);id!=self_&&t!=seenAt_.end()&&s.ms<t->second+1500&&r.roll.with({at.x,at.z,at.y}))with.insert(id);
        const bool was=r.roll.there();r.with=with.size();const bool first=!with.empty()&&*with.begin()==self_,stands=first?r.held:r.stoodAt&&s.ms<r.stoodAt+2*escort::SayMs;
        r.roll.step(dt,unsigned(with.size()),stands);const bool goes=r.roll.speed()>0,stops=(r.went&&!goes)||(!was&&r.roll.there());r.went=goes;
#ifndef MUTANT_JOB_ROLLS_UNSAID
        if(first&&!was&&(s.ms>=r.saidAt+escort::SayMs||stops)){r.saidAt=s.ms;send(EventKind::Rolls,escort::word(unsigned(i),goes,r.roll.part()),out);}
#else
        (void)stops;
#endif
    }}
const Runner::Rolling* Runner::rolling(const std::string& path) const {for(auto& r:rolls_)if(r.path==path&&r.roll.on())return &r;return nullptr;}
double Runner::rolled(const std::string& path,double ms) const {const auto* r=rolling(path);if(!r||(state_!=State::Running&&state_!=State::Suspended&&state_!=State::Finished))return 0;return std::clamp(r->roll.metres()+r->roll.speed()*std::clamp(ms-double(lastMs_),-2000.,250.)/1000,0.,r->roll.track()->length());}
void Runner::held(const std::string& path,bool on){for(auto& r:rolls_)if(r.path==path)r.held=on;}
// Scenery moves for everyone, whoever set it off and however they play: the same bridge is down in every game.
void Runner::tells(const TeamEvent& e,Out& out){
    const unsigned t=triggerOf(e.arg);if(e.kind!=EventKind::Trigger||t>=job_.triggers.size())return;
    const Trigger& g=job_.triggers[t];bool any=false,all=true;for(auto& a:g.actions)if(a.kind==ActionKind::Move){if(!g.once||!movedOnce_.count(t))setOff(a.object,out);any=true;}else all=false;
    if(!any)return;
    movedOnce_.insert(t);if(all||mode_==Mode::Coop)lastFired_[t]=lastMs_;}                                  // and nobody here sets it off a second time in the same moment
void Runner::remote(const TeamEvent& e,Out& out){
    if(e.player==self_||state_==State::Idle)return;
    if(e.kind==EventKind::Rolls){   // how far it is, says one who is with it; of two who say so at once the first by number is right
        if(!(racing(mode_)?field_:convoy_).apply(e)||escort::routeOf(e.arg)>=rolls_.size())return;
        auto& r=rolls_[escort::routeOf(e.arg)];r.out=true;if(e.player<self_||!r.saidAt||lastMs_>=r.saidAt+2*escort::SayMs){r.roll.heard(escort::partOf(e.arg));r.stoodAt=escort::goesOf(e.arg)?0:lastMs_;}
        return;}
    if(e.kind==EventKind::Caught){   // the game of whoever caught them says so
        if(!racing(mode_)||!field_.apply(e))return;
        const auto* p=pointsOf(job_,stage_);if(!p||p->chase.empty())return;
        if(!chase_.on())chase_.begin(chase::find(p->chase)->kind,self_);
        uint64_t whom=e.arg==playerTag(self_)?self_:0;for(auto id:field_.members())if(!whom&&playerTag(id)==e.arg)whom=id;
        if(!whom||(whom!=e.player&&chase_.catches(whom)&&chase_.kind()==chase::Kind::Spread))return;
        chase_.caught(e.player,whom,lastMs_);if(whom!=e.player&&state_==State::Running)out.catches.push_back({e.player,whom});
        return;}
    if(e.kind==EventKind::Shove||e.kind==EventKind::Strand||e.kind==EventKind::Pain){   // of this moment only, and the same however they play
        if(!(racing(mode_)?field_:convoy_).apply(e)||state_!=State::Running)return;
        if(e.kind==EventKind::Pain){if(job_.powers.pain&&e.arg&&(!sides()||side(e.player)==side()))out.pains.push_back({e.player,e.arg});return;}   // in a match with sides his own side's only
        if(e.kind==EventKind::Strand)out.strands.push_back({e.player,e.arg});else if(job_.powers.shove&&e.arg==playerTag(self_))out.shoves.push_back(e.player);
        return;}
    if(racing(mode_)){   // a race: others' progress is only shown, but for the traps they send the others (games=rival)
        if(!field_.apply(e))return;
        if(e.kind==EventKind::Pick)for(auto& t:picks_.heard(e.player,e.seq,e.arg,lastMs_))out.picks.push_back(t);   // (heard before he plays as well: what is gone is gone)
        if(state_!=State::Running||e.kind==EventKind::Pick)return;
#ifndef MUTANT_JOB_MOVES_ALONE
        tells(e,out);
#endif
        if(e.kind==EventKind::Out){   // whoever hit him last has the points for it
            uint64_t by=0;if(e.arg&&foe(e.player)&&e.arg==playerTag(self_))by=self_;else if(e.arg)for(auto id:field_.members())if(id!=e.player&&playerTag(id)==e.arg)by=id;
            if(by==self_&&knocksScore(job_)&&pointsOf(job_,stage_))points_=std::min(points_+PointsKnock,65535u);
            out.knocks.push_back({e.player,by});return;}
        if(e.kind==EventKind::Raid){const auto w=raid::read(e.arg);const auto at=seen_.find(e.player);if(!w||!raidOn_)return;
            const auto& c=raid_.crates()[w->side];const raid::Vec3 where=at==seen_.end()?c.at:raid::Vec3{at->second.x,at->second.y,at->second.z};
            if(raid_.heard(e.player,side(e.player),*w,where,lastMs_))out.raids.push_back({e.player,*w});
            return;}
        if(e.kind!=EventKind::Trigger||(sides()&&side(e.player)==side()))return;
        const unsigned t=triggerOf(e.arg);if(t>=job_.triggers.size())return;
        const Trigger& g=job_.triggers[t];
        for(auto& a:g.actions)if(a.kind==ActionKind::Spawn&&a.options.get("games")=="rival"&&does(t,size_t(&a-g.actions.data())))out.actions.push_back({t,sized(t,a),true,0,stage_,false,e.player});
        return;}
    if(!convoy_.apply(e))return;
    // (Also before he plays: whoever joins later has them with the one they went with.)
    if(e.kind==EventKind::Talk)walksOn(e.arg&63u,e.arg>>6&3u,e.player);
    if(e.kind==EventKind::Lead){auto& w=walkers_[e.arg&63u];int n=-1;const Object* o=nullptr;for(auto& x:job_.objects)if(!x.person.empty()&&++n==int(e.arg&63u))o=&x;
        if(o&&o->walks.told){   // sent off a while ago: that they are where they are by now
            const int64_t ago=int64_t(e.arg>>7)*2000,here=w.out?int64_t(walked(o->id)):-100000;
            if(std::llabs(here-ago)>4000){if(!w.since)w.since=std::max<uint64_t>(startMs_,1);w.paused=int64_t(lastMs_)-int64_t(w.since)-ago;}w.out=true;if(!w.with)w.with=e.player;return;}
        w.waits=!(e.arg&64u);if(!w.waits)w.with=e.player;w.out=true;return;}
    if(e.kind==EventKind::Arrived){
        if(!arrived_.insert(e.arg&63u).second||state_!=State::Running)return;
        // Seen by another: what is for each is for him too, at once, for with their arrival the job may be over (live wm2: one of two heard the message); the rest that other one tells.
        for(unsigned t=0;t<job_.triggers.size()&&state_==State::Running;++t){const auto& g=job_.triggers[t];if(g.who==Who::Each&&g.also.empty()&&g.when.kind==WhenKind::Arrived&&personIndex(job_,g.when.ref)==int(e.arg&63u)&&!(g.once&&convoy_.firedBy(t,self_)))fire(t,out);}
        return;}
#ifndef MUTANT_JOB_PICK_BEFORE
    if(e.kind==EventKind::Pick)for(auto& t:picks_.heard(e.player,e.seq,e.arg,lastMs_))out.picks.push_back(t);
#endif
    if((state_!=State::Running&&state_!=State::Suspended)||e.kind==EventKind::Pick)return;
    tells(e,out);
    if(e.kind==EventKind::Out){out.knocks.push_back({e.player,0});return;}      // they play together: nobody's doing
    if(e.kind==EventKind::Started)out.notes.push_back({"A player joined the convoy.",false});
    // A convoy's spawn trap (trapsync): a member's boss life lowers this game's copy; beaten or given back in a member's
    // game: this game's copy given back, and beaten counts as cleared here (once for the convoy).
    if(mode_==Mode::Coop&&trapSync(e.kind)){
        const unsigned t=e.kind==EventKind::TrapLife?trapLifeTrigger(e.arg):e.arg;
        if(t>=job_.triggers.size())return;
        auto& y=trapSync_[t];
        if(e.kind==EventKind::TrapLife){if(!beaten_.count(t))out.traps.push_back({t,int(trapLifeMember(e.arg)),float(trapLifePercent(e.arg)),false});return;}
        if(e.kind==EventKind::TrapCleared){
#ifndef MUTANT_JOB_TRAP_CLEARED_LOCAL
            y.cleared=true;
            if(!beaten_.count(t)){beaten_.insert(t);out.notes.push_back({"They are beaten (by the convoy).",false});}
#endif
            out.traps.push_back({t,-1,0,true,e.kind});return;}
        // TrapGone, TrapDespawned: this game's copy given back once (not when it is gone or beaten here already); the
        // flag also keeps this game from sending it back when its registry then reads the copy given back.
        if(e.kind==EventKind::TrapDespawned){
            if(y.gone||y.despawned||beaten_.count(t))return;
#ifndef MUTANT_JOB_TRAP_DESPAWN_ECHO
            y.despawned=true;
#endif
            out.notes.push_back({"Trap despawned (by the convoy).",false});out.traps.push_back({t,-1,0,true,e.kind});return;}
        if(!y.gone&&!y.despawned){y.gone=true;out.traps.push_back({t,-1,0,true,e.kind});}
        return;}
    if(const unsigned t=triggerOf(e.arg);e.kind==EventKind::Trigger&&t<job_.triggers.size()&&!convoy_.firedBy(t,self_)){
        const Trigger& g=job_.triggers[t];
        if(g.who!=Who::Each){
            if(g.once)condition_[t]=true;   // honoured: it fired for the convoy
            // A trap is the convoy's whatever its `where`: the glue makes the member's copy (jobrunner.h, "Traps in a
            // convoy"). Once per trigger here: never when this game fired it itself (firedBy above).
            for(auto& a:g.actions){
#ifndef MUTANT_JOB_TRAP_SELF_ONLY
                const bool trap=a.kind==ActionKind::BossTrap||a.kind==ActionKind::MuleTrap||a.kind==ActionKind::Spawn;
#else
                const bool trap=false;   // the mutant: a trap only in the game of the member who set it off
#endif
                if(a.kind==ActionKind::Move||(a.where!=Where::Team&&!trap)||!does(t,size_t(&a-g.actions.data())))continue;
                if(a.kind==ActionKind::Message)out.notes.push_back({a.text,false});
                else if(a.kind==ActionKind::Song)out.songs.push_back(a.song);
                else if(a.kind==ActionKind::Light)out.lights.push_back({a.light,a.seconds});
                else if(a.kind==ActionKind::Show)out.shots.push_back(a.object);
                else if(a.kind==ActionKind::Back)out.back=true;
                else if(a.kind!=ActionKind::Succeed&&a.kind!=ActionKind::Fail&&a.kind!=ActionKind::Stage&&a.kind!=ActionKind::Arena)out.actions.push_back({t,sized(t,a),true,0,stage_,false,e.player});}}}
    if(convoy_.teamFailed()&&(state_==State::Running||state_==State::Suspended)){failedRule_=0xffff;end(State::Failed,"the convoy broke a rule",lastMs_,out);}
}
unsigned Runner::crowd(unsigned t) const {
    if(t>=job_.triggers.size()||!grows(job_.triggers[t]))return 1;
    if(!job_.triggers[t].pick)if(const unsigned said=std::max(convoy_.picked(t),racing(mode_)?field_.picked(t):0u))return said;
    return unsigned(std::clamp<size_t>((racing(mode_)?field_:convoy_).active().size(),1,CrowdMost));}
bool Runner::does(unsigned t,size_t action) const {
    if(t>=job_.triggers.size()||action>=job_.triggers[t].actions.size())return false;
    if(!job_.triggers[t].pick||job_.triggers[t].actions[action].kind!=ActionKind::Spawn)return true;
    const unsigned p=std::max(convoy_.picked(t),racing(mode_)?field_.picked(t):0u);return p==action+1;}
std::vector<std::string> Runner::firedIds() const {
    std::vector<std::string> v;for(unsigned t=0;t<job_.triggers.size();++t)if(convoy_.firedBy(t,self_)||(mode_==Mode::Coop&&convoy_.fired(t)))v.push_back(job_.triggers[t].id);return v;}
std::optional<std::pair<Point,unsigned>> Runner::afterNext() const {
    if(state_!=State::Running||stage_>=job_.stages.size())return std::nullopt;
    bool next=false;
    for(size_t k=stage_;k<job_.stages.size();++k)for(unsigned oi=0;oi<job_.stages[k].objectives.size();++oi){const Objective& o=job_.stages[k].objectives[oi];
        if(k==stage_&&objectiveDone(stage_,oi))continue;
        if(o.kind==ObjectiveKind::Reach){for(auto& id:o.checkpoints)for(unsigned c=0;c<job_.checkpoints.size();++c)if(job_.checkpoints[c].id==id&&!has(c)){if(next)return std::make_pair(middle(job_.checkpoints[c]),job_.checkpoints[c].radius);next=true;}}
        else if(next&&o.kind==ObjectiveKind::Deliver&&o.to=="finish"&&job_.finish)return std::make_pair(job_.finish->at,job_.finish->radius);
        else return std::nullopt;}
    return std::nullopt;}
unsigned Runner::goalOf(unsigned stage,unsigned objective) const {
    unsigned n=0;for(unsigned s=0;s<job_.stages.size();++s)for(unsigned i=0;i<job_.stages[s].objectives.size();++i){if(s==stage&&i==objective)return n;n+=job_.stages[s].objectives[i].kind==ObjectiveKind::Deliver;}
    return n;}
unsigned Runner::broughtTo(unsigned stage,unsigned objective) const {const unsigned goal=goalOf(stage,objective);return convoy_.delivered(stage,objective)+(goal<BroughtGoals?convoy_.brought(goal):0);}
unsigned Runner::broughtBy(unsigned stage,unsigned objective,uint64_t p) const {const unsigned goal=goalOf(stage,objective);return convoy_.deliveredBy(stage,objective,p)+(goal<BroughtGoals?convoy_.broughtBy(goal,p):0);}
bool Runner::counted(unsigned stage,unsigned objective,const Sample::Piece& x) const {
    const unsigned goal=goalOf(stage,objective);if(!x.number||x.number>BroughtMax||goal>=BroughtGoals)return false;
    return (job_.stages[stage].objectives[objective].all||racing(mode_)?convoy_.broughtBy(goal,self_,x.number):convoy_.brought(goal,x.number))>0;}
// It lies there or he has it with him. Where each works for himself (a race, or everybody brings their own) only what he has had: the others set theirs
// down in the same place. One that is counted by how many there are, too: everybody there would count it.
bool Runner::counts(const Objective& o,const Sample::Piece& x,const Point& at,unsigned radius) const {
    if(!x.there||x.others||!(x.carried||inZone(at,radius,x.at)))return false;
#ifndef MUTANT_JOB_CARE_COUNTS
    if(ruined(o,x))return false;
#endif
#ifndef MUTANT_JOB_BROUGHT_ANYONES
    return x.carried||x.his||x.mine||!x.number||(!racing(mode_)&&!o.all&&x.number<=BroughtMax);
#else
    (void)o;return true;
#endif
}
// Handle with care: whoever carries one is told as it gets too bad to count, and with too few left that could, the run is over. Where each brings
// their own that is about theirs; in a race over what lies there another may still have what is missing, and nothing is over by it.
void Runner::careful(unsigned oi,const Objective& o,uint64_t ms,Out& out){
    if(!o.care||!cargo_||trust_)return;
    unsigned left=0;const auto all=pieces(o);
    for(auto& x:all){
        if(counted(stage_,oi,x)||!ruined(o,x)){++left;continue;}
        if(x.carried&&ruinedSaid_.insert(x.number).second)out.notes.push_back({"This crate is too damaged to count: "+std::to_string(int(x.life*100+0.5))+" percent of it is left.",true});}
#ifndef MUTANT_JOB_CARE_FOR_EVER
    if((racing(mode_)&&!o.all)||left>=o.cases){hopelessSince_=0;return;}
    if(!hopelessSince_)hopelessSince_=ms;
    if(ms-hopelessSince_>=CareMs){failedRule_=0xffff;end(State::Failed,"too much of the cargo is damaged",ms,out);}   // (not at once: after a load the crates come again one by one)
#else
    (void)left;(void)ms;
#endif
}
std::vector<Sample::Piece> Runner::pieces(const Objective& o) const {
#ifndef MUTANT_JOB_CRATES_MIXED
    std::vector<Sample::Piece> v;const bool mine=givenOf(job_)&&(o.all||!ownCargo(job_));if(cargo_)for(auto& x:*cargo_)if(x.mine==mine)v.push_back(x);return v;
#else
    (void)o;return cargo_?*cargo_:std::vector<Sample::Piece>{};
#endif
}
std::optional<std::pair<std::string,Point>> Runner::target(unsigned* which) const {   // which: of the objectives of this stage; none of them: as many as there are
    if(which)*which=~0u;
    if(state_==State::Loaded||state_==State::Ready||state_==State::Held){if(job_.start.anywhere)return std::nullopt;return std::make_pair(std::string("Start"),job_.start.at);}
    if(state_!=State::Running||stage_>=job_.stages.size())return std::nullopt;
    const Stage& st=job_.stages[stage_];
    for(unsigned oi=0;oi<st.objectives.size();++oi){
        if(objectiveDone(stage_,oi)){continue;}const Objective& o=st.objectives[oi];if(which)*which=oi;
        switch(o.kind){
        case ObjectiveKind::Reach:for(auto& id:o.checkpoints)for(unsigned c=0;c<job_.checkpoints.size();++c)if(job_.checkpoints[c].id==id){
                const bool ok=racing(mode_)?convoy_.reached(c,self_):(o.all?convoy_.reached(c,self_):convoy_.reachedAny(c));
                if(!ok)return std::make_pair(callName(job_.checkpoints[c],c),middle(job_.checkpoints[c]));}
            break;
        case ObjectiveKind::Follow:return std::make_pair(std::string("Finish"),job_.finish?job_.finish->at:job_.line->decoded.back());
        case ObjectiveKind::Deliver:{Point at;unsigned r=0;if(!deliverPlace(o.to,at,r))break;
            // Its own cargo first: the nearest piece still lying about, until enough of it is with him or there.
            // What has been brought counts, wherever it is by now; in a convoy what somebody else has is on its way; in a race it is out of reach.
            if(cargo_){const unsigned goal=goalOf(stage_,oi);const bool own=o.all||racing(mode_);unsigned have=goal<BroughtGoals?(own?convoy_.broughtBy(goal,self_):convoy_.brought(goal)):0;
                const Sample::Piece* next=nullptr;const auto all=pieces(o);
                for(auto& x:all){if(counted(stage_,oi,x)||ruined(o,x))continue;
#ifndef MUTANT_JOB_TO_WHO_HAS_IT
                    if(x.others){have+=!own;continue;}
#endif
                    if(x.there&&(x.carried||inZone(at,r,x.at)))++have;else if(!next||route::ground(x.at,here_)<route::ground(next->at,here_))next=&x;}
                if(have<o.cases&&next)return std::make_pair(std::string("Cargo"),next->at);}
            return std::make_pair(o.to=="finish"?std::string("Finish"):o.to,at);}
        case ObjectiveKind::Points:{const Area* z=nullptr;auto mid=[](const Area& a){Point c=a.at;if(!a.circle){c={0,0,0};for(auto& k:a.corners){c.x+=k[0];c.z+=k[1];}c.x/=double(a.corners.size());c.z/=double(a.corners.size());}return c;};
            for(auto& a:job_.areas)if(a.capture&&(!z||route::ground(mid(a),here_)<route::ground(mid(*z),here_)))z=&a;
            if(o.crate&&raidOn_&&sides()){                       // home with what he has; else to the nearest one there is something to do about
                if(raid_.carries(self_)){for(auto& a:job_.areas)if(a.side==side()+1)return std::make_pair(std::string("Your base"),mid(a));}
                const raid::Crate* c=nullptr;unsigned whose=0;Point to;for(unsigned i=0;i<raid::SidesMost;++i){const auto& x=raid_.crates()[i];if(!x.there||(i==side()?x.is==raid::Is::Home:x.is==raid::Is::Carried&&ally(x.by)))continue;
                    const Point p{x.at[0],x.at[1],x.at[2]};if(!c||route::ground(p,here_)<route::ground(to,here_)){c=&x;whose=i;to=p;}}
                if(c&&(!z||route::ground(to,here_)<route::ground(mid(*z),here_)))return std::make_pair(whose==side()?std::string("Your crate"):sideName(job_,whose,true)+" crate",to);}
            if(z)return std::make_pair(std::string("Zone"),mid(*z));
            for(unsigned c=0;c<job_.checkpoints.size();++c)if(!pointsCp_.count(c))return std::make_pair(callName(job_.checkpoints[c],c),middle(job_.checkpoints[c]));
            break;}
        case ObjectiveKind::Defeat:for(auto& g:job_.triggers)if(g.id==o.trigger)for(auto& a:g.actions)if((a.kind==ActionKind::Spawn&&!a.options.has("near"))||a.kind==ActionKind::BossTrap)return std::make_pair(std::string("Enemies"),a.at);   // near: they come to him, there is no way to show
            break;
        case ObjectiveKind::Talk:if(const auto* p=personOf(job_,o.to))return std::make_pair(callName(*p),folkAt(*p));
            break;
        case ObjectiveKind::Bring:if(const auto* p=personOf(job_,o.to)){Point at;unsigned radius=0;   // to them, until they are on the way; then to where they have to get
            if(toFetch(*p))return std::make_pair(callName(*p),folkAt(*p));   // (or where they were left)
            if(placeOf(job_,o.area,at,radius)){std::string name=o.area=="finish"?std::string("Finish"):o.area;for(size_t c=0;c<job_.checkpoints.size();++c)if(job_.checkpoints[c].id==o.area)name=callName(job_.checkpoints[c],c);return std::make_pair(name,at);}}
            break;
        case ObjectiveKind::Escort:for(auto& x:job_.objects)if(const auto* r=x.id==o.to?rolling(x.moves.path):nullptr){const auto at=r->roll.at();return std::make_pair(x.name.empty()?std::string("the transport"):x.name,Point{at[0],at[2],at[1]});}
            break;
        case ObjectiveKind::Collect:return std::nullopt;   // to be found: how far the nearest is, not where (objectiveLine)
        case ObjectiveKind::Hold:case ObjectiveKind::Survive:
            for(auto& a:job_.areas)if(a.id==o.area){Point c=a.at;if(!a.circle){c={0,0,0};for(auto& k:a.corners){c.x+=k[0];c.z+=k[1];}c.x/=double(a.corners.size());c.z/=double(a.corners.size());}return std::make_pair(a.id,c);}
            break;
        default:break;}}
    if(which)*which=~0u;
    if(job_.finish)return std::make_pair(std::string("Finish"),job_.finish->at);
    return std::nullopt;
}
bool Runner::escorts() const {unsigned which=~0u;return target(&which)&&which!=~0u&&job_.stages[stage_].objectives[which].kind==ObjectiveKind::Escort;}
bool Runner::toFetch(const Object& p) const {return !setOut(p.id)||(p.walks.as=="along"&&!leader(p.id));}
const Object* Runner::seeks() const {
    unsigned which=~0u;if(!target(&which)||which==~0u)return nullptr;
    const auto& o=job_.stages[stage_].objectives[which];if(o.kind!=ObjectiveKind::Talk&&o.kind!=ObjectiveKind::Bring)return nullptr;
    const auto* p=personOf(job_,o.to);return p&&(o.kind==ObjectiveKind::Talk||toFetch(*p))?p:nullptr;}
std::string Runner::objectiveLine(const Point& here) const {
    unsigned which=~0u;const auto t=target(&which);
    if(state_==State::Suspended)return arena_.trigger==StoryTrigger&&arena_.step==1?std::string("To the private room..."):arena_.trigger==StoryTrigger?std::string("Beat the boss."):std::string("Trap: beat the boss.");
    if(const auto c=chaseNow();c.on){const std::string wait=std::to_string((c.lead+999)/1000)+" s";
        if(c.lead)return c.mine?(c.hide?"They are hiding: ":"They are running: ")+wait:(c.hide?"Hide! They come in ":"Run! They come in ")+wait;
        // How near the nearest of them is, once that matters: nobody's name says it in hide and seek.
        double least=60;if(!c.mine)for(auto id:c.it)if(const auto at=seen_.find(id);at!=seen_.end())if(const auto t=seenAt_.find(id);t!=seenAt_.end()&&lastMs_<t->second+3000)least=std::min(least,route::ground(at->second,here));
        return (c.mine?"Catch them: "+std::to_string(c.free)+" still free":std::string(c.hide?"Stay hidden":"Stay free")+(least<60?": "+metres(least):std::string()))+", "+minutes(pointsLeft())+" left";}
    if(job_.start.anywhere&&(state_==State::Loaded||state_==State::Ready))return "Start it when ready";
    if(job_.start.anywhere&&state_==State::Held)return "Starting together...";
    if(story_&&state_==State::Running&&!storyDone_&&stage_==0)return "Complete "+story_->name;
    if(const auto* p=!t&&state_==State::Running?pointsOf(job_,stage_):nullptr)return std::to_string(racing(mode_)?pointsMine():convoy_.pointsAll())+" of "+std::to_string(p->cases)+" points";
    // Nothing to go to: how many are left, and how far the tar has come.
    if(!t&&state_==State::Running&&stage_<job_.stages.size())for(auto& o:job_.stages[stage_].objectives)if(o.kind==ObjectiveKind::Outlast){
        const size_t all=(racing(mode_)?field_:convoy_).members().size()+((racing(mode_)?field_:convoy_).members().count(self_)?0:1);std::string l=all>1?"Be the last one standing: "+std::to_string(standing())+" of "+std::to_string(all)+" left":std::string("Stay in it as long as you can");
        return l;}
    if(!t&&state_==State::Running&&stage_<job_.stages.size())for(unsigned oi=0;oi<job_.stages[stage_].objectives.size();++oi){const auto& o=job_.stages[stage_].objectives[oi];if(o.kind!=ObjectiveKind::Collect||objectiveDone(stage_,oi))continue;
        const int tint=pickkinds::tint(o.to);const unsigned all=o.cases?o.cases:picks_.crystals(tint);double near=1e18;
        for(unsigned i=0;i<picks_.things().size();++i){const auto& x=picks_.things()[i];if(x.kind==pickkinds::Id::Crystal&&(tint<0||x.tint==unsigned(tint))&&picks_.there(i,lastMs_))near=std::min(near,std::hypot(x.at[0]-here.x,x.at[2]-here.z));}
        return "Collect the "+(tint<0?std::string():std::string(pickkinds::Tints[tint].id)+" ")+"crystals: "+std::to_string(std::min(all,o.cases?picks_.taken(tint):picks_.found(tint)))+" of "+std::to_string(all)+(near<1e17?", the nearest "+metres(near)+" away":std::string());}
    // How long he still has to stay alive.
    if(!t&&state_==State::Running&&stage_<job_.stages.size())for(auto& o:job_.stages[stage_].objectives)if(o.kind==ObjectiveKind::Survive&&o.area.empty()){const uint64_t been=lastMs_-std::min(lastMs_,stageMs_),all=uint64_t(o.seconds)*1000;if(been<all)return "Stay alive: "+minutes(all-been)+" left";}
    if(!t)return state_==State::Running?std::string("Stage "+std::to_string(stage_+1)):std::string();
    const double d=route::ground(here,t->second);
    if(state_==State::Loaded)return "Go to the start: "+metres(d);
    if(state_==State::Ready)return "At the start";
    if(state_==State::Held)return "Starting together...";
    if(const auto* p=pointsOf(job_,stage_)){const bool race=racing(mode_);
        std::string l=(sides()?(p->factions?"You play for ":"You are ")+sideName(job_,side())+": ":std::string())+std::to_string(race?pointsMine():convoy_.pointsAll())+" of "+std::to_string(p->cases)+" points";
        if(race&&pointsRival())l+=std::string(sides()?" (their best ":" (best rival ")+std::to_string(pointsRival())+")";
        if(p->seconds)l+=", "+minutes(pointsLeft())+" left";
        return l+(contested_?" - contested!":holding_?" - holding":" - "+t->first+": "+metres(d));}
    const Objective* now=stage_<job_.stages.size()&&which<job_.stages[stage_].objectives.size()?&job_.stages[stage_].objectives[which]:nullptr;
    if(now&&now->kind==ObjectiveKind::Deliver&&now->all&&broughtBy(stage_,which,self_)>=now->cases){   // his are there: whom they wait for
        const auto a=convoy_.active();const auto n=std::count_if(a.begin(),a.end(),[&](uint64_t p){return broughtBy(stage_,which,p)>=now->cases;});
        return "Your crates are there. Waiting for the others: "+std::to_string(n)+" of "+std::to_string(a.size());}
    if(cargo_&&t->first=="Cargo"){const auto all=now?pieces(*now):*cargo_;const auto n=std::count_if(all.begin(),all.end(),[](auto& x){return x.carried;});
        return "Pick up the cargo"+(all.size()>1?" ("+std::to_string(n)+" of "+std::to_string(all.size())+" with you)":std::string())+": "+metres(d);}
    if(cargo_&&t->first=="Finish")for(auto& x:*cargo_)if(x.carried)return "Bring the cargo to the finish: "+metres(d);
    // Nothing is left for him to fetch, and the others have what is still missing.
    if(cargo_&&now&&now->kind==ObjectiveKind::Deliver&&!now->all&&!racing(mode_)){const auto all=pieces(*now);const auto open=[&](bool others){return std::any_of(all.begin(),all.end(),[&](auto& x){return x.others==others&&(others||x.carried)&&!counted(stage_,which,x)&&!ruined(*now,x);});};
        if(open(true)&&!open(false))return (t->first=="Finish"?std::string("Meet the others at the finish"):"Meet the others at "+t->first)+": "+metres(d);}
    if(t->first=="Enemies")return "Beat the enemies: "+metres(d);
    if(stage_<job_.stages.size()&&which<job_.stages[stage_].objectives.size()){const auto& o=job_.stages[stage_].objectives[which];
        if(o.kind==ObjectiveKind::Talk)return "Talk to "+t->first+": "+metres(d);
        if(o.kind==ObjectiveKind::Bring)if(const auto* p=personOf(job_,o.to))return toFetch(*p)?(setOut(o.to)?"Fetch ":"Talk to ")+t->first+": "+metres(d):"Bring "+callName(*p)+" to "+(o.area=="finish"?std::string("the finish"):t->first)+": "+metres(d);
        if(o.kind==ObjectiveKind::Escort)for(auto& x:job_.objects)if(const auto* r=x.id==o.to?rolling(x.moves.path):nullptr){
            if(r->told&&!r->out)return "Set "+t->first+" going";
            return r->with&&(r->held||r->stoodAt)&&!r->went?"Enemies hold up "+t->first+": "+metres(r->roll.left())+" to go":r->with?"Stay with "+t->first+": "+metres(r->roll.left())+" to go":"Go to "+t->first+": "+metres(d);}
        if(o.kind==ObjectiveKind::Deliver)return "Deliver "+std::to_string(o.cases)+(o.cases==1?" case to ":" cases to ")+t->first+": "+metres(d);
        if(o.kind==ObjectiveKind::Hold)return "Hold "+t->first+": "+metres(d);
        if(o.kind==ObjectiveKind::Survive)return "Survive";}
    return "Reach "+t->first+": "+metres(d);
}

// ---- The track and its replay -----------------------------------------------------------------------------------------
std::string encodeTrack(const Track& t,const Point& o){
    std::vector<TrackPoint> p=t.points;
    // Thinning keeps the first two points, the last, and both ends of an arena trip (the replay bounds a trip by them).
    auto edge=[&](size_t i){return p[i].kept||(i&&p[i].suspended!=p[i-1].suspended)||(i+1<p.size()&&p[i].suspended!=p[i+1].suspended);};
    while(p.size()>TrackPointsMax){std::vector<TrackPoint> q;for(size_t i=0;i<p.size();++i)if(i<2||i+1==p.size()||i%2==0||edge(i))q.push_back(p[i]);
        if(q.size()==p.size()){bool any=false;for(auto& x:p){any|=x.kept;x.kept=false;}if(!any)break;continue;}   // nothing but gates left: those too, then
        p=q;}
    std::vector<uint8_t> b;auto put=[&](uint64_t v,int n){for(int i=0;i<n;++i)b.push_back(uint8_t(v>>(8*i)));};
    put(t.digest32,4);put(std::min<uint64_t>(t.claimedMs,0xffffffffu),4);put(p.size(),2);
    const uint64_t base=p.empty()?0:p.front().ms;
    for(auto& x:p){put((x.ms-base)/100,4);put(uint32_t(int32_t(std::llround((x.at.x-o.x)*2))),4);put(uint32_t(int32_t(std::llround((x.at.z-o.z)*2))),4);
        put(uint16_t(int16_t(std::clamp<long long>(std::llround(x.at.y-o.y),-32768,32767))),2);put((x.vehicle?1:0)|(x.suspended?2:0)|(x.story?4:0),1);}
    return "DJT1-"+route::base32(b);
}
std::optional<Track> decodeTrack(const std::string& s,const Point& o,std::string* why){
    auto fail=[&](const char* w){if(why)*why=w;return std::optional<Track>();};
    if(s.size()<5||s.compare(0,5,"DJT1-")!=0)return fail("not a job track (DJT1-...)");
    auto b=route::unbase32(s.substr(5));if(!b||b->size()<10)return fail("the track is damaged");
    size_t at=0;auto get=[&](int n){uint64_t v=0;for(int i=0;i<n;++i)v|=uint64_t((*b)[at++])<<(8*i);return v;};
    Track t;t.digest32=uint32_t(get(4));t.claimedMs=get(4);const size_t n=size_t(get(2));
    if(n>TrackPointsMax||b->size()!=10+15*n)return fail("the track is damaged");
    uint64_t last=0;
    for(size_t i=0;i<n;++i){TrackPoint p;p.ms=get(4)*100;if(i&&p.ms<last)return fail("the track goes back in time");last=p.ms;
        p.at.x=o.x+double(int32_t(uint32_t(get(4))))/2;p.at.z=o.z+double(int32_t(uint32_t(get(4))))/2;p.at.y=o.y+double(int16_t(uint16_t(get(2))));
        unsigned f=unsigned(get(1));if(f>7)return fail("the track is damaged");p.vehicle=f&1;p.suspended=f&2;p.story=f&4;t.points.push_back(p);}
    return t;
}
bool endsUnseen(const Job& j){
    for(auto& s:j.stages)for(auto& o:s.objectives)if(o.kind==ObjectiveKind::Deliver||o.kind==ObjectiveKind::Defeat||o.kind==ObjectiveKind::Talk||o.kind==ObjectiveKind::Bring||o.kind==ObjectiveKind::Escort)return true;
    const auto unseen=[](const When& w){return w.kind==WhenKind::Talk||w.kind==WhenKind::Arrived||w.kind==WhenKind::Cleared||w.kind==WhenKind::Down||w.kind==WhenKind::Caught||w.kind==WhenKind::CasesBelow;};
    for(auto& t:j.triggers){bool ends=false;for(auto& a:t.actions)ends|=a.kind==ActionKind::Succeed||a.kind==ActionKind::Stage;
        if(ends&&(unseen(t.when)||std::any_of(t.also.begin(),t.also.end(),unseen)))return true;}
    return false;}
// A track shows where he was and whether he rode: not that he went down, was caught or put his cargo down, nor how often he got off and on again between two
// of its points. Where such things cost time, a claim longer than the track is his to make: it is to his own cost.
static bool penalised(const Job& j){
#ifndef MUTANT_JOB_PENALTY_REFUSED
    return std::any_of(j.restrictions.begin(),j.restrictions.end(),[](auto& r){return r.on==On::Penalty;});
#else
    (void)j;return false;
#endif
}
uint64_t unseenPenalty(const Job& j,uint64_t claimedMs,uint64_t replayedMs){return penalised(j)&&claimedMs>replayedMs+ClaimSlackMs?(claimedMs-replayedMs+500)/1000*1000:0;}
std::string verify(const Job& j,const Track& t,Mode m,bool together){
    if(t.digest32!=digest32(j))return "the track is for another job";
    if(t.points.size()<2)return "the track is too short";
    if(!j.has(m))return "the job has no such mode";
    Runner r(j,0,m);r.quiet(true);r.trustUnseen(true);Out out;
    const uint64_t base=1000;   // the replay's clock: never 0
    if(together)r.hold(base+t.points.front().ms,Runner::teamId(0,t.digest32));
    for(auto& p:t.points){
        Sample s;s.ms=base+p.ms;s.at=p.at;s.vehicle=p.vehicle;s.suspended=p.suspended;s.story=p.story;s.inWorld=!p.suspended;
        r.feed(s,out);
        if(r.state()==State::Failed)return "the replay failed: "+r.reason();
        if(r.state()==State::Finished)break;}
    // A convoy member's track: the convoy's objectives are not all in it (the others reached what he did not), so the
    // replay checks the rules over the whole track and the claimed time against its span from the start.
    // Nor is what somebody said, or who was beaten: such a run is over when he says so, and its time is that of the track.
    if(m==Mode::Coop||pointsOf(j)||outlastOf(j)||endsUnseen(j)){   // nor does a points match, or a last one standing: the others are not in it either
        if(r.state()!=State::Running&&r.state()!=State::Suspended&&!((outlastOf(j)||endsUnseen(j))&&r.state()==State::Finished))return "the replay does not start";
        const uint64_t span=t.points.back().ms-(together?t.points.front().ms:std::min<uint64_t>(t.points.back().ms,t.points[1].ms));
        if(t.claimedMs>span+r.penalty()+ClaimSlackMs&&!penalised(j))return "the claimed time "+route::clock(t.claimedMs)+" is longer than the track's "+route::clock(span);
#ifndef MUTANT_JOB_COOP_SPAN
        // Nor shorter: a member's time is the run's, from its start to his last point (the convoy's finish).
        if(t.claimedMs+ClaimSlackMs<span)return "the claimed time "+route::clock(t.claimedMs)+" is shorter than the track's "+route::clock(span);
#endif
        return {};}
    if(r.state()!=State::Finished)return "the replay does not finish";
    const uint64_t replay=r.result();
    if(t.claimedMs+ClaimSlackMs<replay||(t.claimedMs>replay+ClaimSlackMs&&!penalised(j)))
        return "the claimed time "+route::clock(t.claimedMs)+" is not the track's "+route::clock(replay);
    return {};
}
}
