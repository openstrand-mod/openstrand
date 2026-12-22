#include "scenejob.h"
#include <algorithm>
#include <cmath>
#include <set>
namespace mod::scenejob {
using scene::Kind;
namespace {
unsigned whole(float v,unsigned lo,unsigned hi){const float r=std::round(v);return r<float(lo)?lo:r>float(hi)?hi:unsigned(r);}
bool same(const jobs::Point& a,const jobs::Point& b){return a.x==b.x&&a.y==b.y&&a.z==b.z;}
template<class L> bool has(const L& l,const std::string& id){for(auto& x:l)if(x.id==id)return true;return false;}
bool byItself(const jobs::Trigger& t){   // made here for things placed with no trigger: they come when a runner is near
    if(t.when.kind!=jobs::WhenKind::Near||!t.once||t.who!=jobs::Who::First)return false;
    for(auto& a:t.actions)if(a.kind!=jobs::ActionKind::Spawn)return false;
    return true;}
}
namespace {
const jobs::Object* walkerAtStart(const jobs::Job& j,const jobs::Path& p){   // who walks it from where he stands
    for(auto& o:j.objects)if(!o.fixed()&&!p.decoded.empty()&&o.spawn.options.get("move.route")==p.id&&route::ground(o.spawn.at,p.decoded[0])<1)return &o;
    return nullptr;}
void noRoute(jobs::Job& j,const std::string& route){for(auto& o:j.objects)if(!o.fixed()&&o.spawn.options.get("move.route")==route){auto& l=o.spawn.options.set;
    l.erase(std::remove_if(l.begin(),l.end(),[](auto& x){return x.first=="move.route"||x.first=="move.mode";}),l.end());}}
}
std::string routeOf(const jobs::Job& j,const std::string& enemy){for(auto& o:j.objects)if(o.id==enemy&&!o.fixed())return o.spawn.options.get("move.route");return {};}
bool setRoute(jobs::Path& p,const std::vector<jobs::Point>& l){
    route::Route r;r.name="Path";r.points=l;
    try{const auto s=route::encode(r);const auto d=route::decode(s);if(!d)return false;p.points=s;p.decoded=d->points;return true;}catch(const std::exception&){return false;}}
std::string patrol(jobs::Job& j,const std::string& after,const jobs::Point& at,std::string* why){
    auto no=[&](const std::string& s){if(why)*why=s;return std::string();};
    std::string id=after;size_t place=0;
    if(const auto dot=after.find('.');dot!=std::string::npos){id=after.substr(0,dot);place=size_t(std::atoi(after.c_str()+dot+1))+1;}
    else{jobs::Object* e=nullptr;for(auto& o:j.objects)if(o.id==after&&!o.fixed())e=&o;
        if(!e)return no("choose an enemy first, then point at where it should walk");
        id=routeOf(j,after);
        if(id.empty()){
            if(j.paths.size()>=jobs::PathsMax)return no("at most 16 patrol routes");
            std::set<std::string> ids;for(auto& x:j.paths)ids.insert(x.id);
            for(unsigned k=1;id.empty();++k)if(!ids.count("r"+std::to_string(k)))id="r"+std::to_string(k);
            auto with=e->spawn.options;trapopts::put(with,"move.mode","route");trapopts::put(with,"move.route",id);const std::vector<std::string> known{id};
            if(!trapopts::check(with,e->spawn.spawn,e->spawn.behaviour,&known).empty()||!trapopts::unbuilt(with,e->spawn.spawn,e->spawn.behaviour).empty())return no("this one cannot walk a route: MULEs, Demens and soldiers can");
            jobs::Path p;p.id=id;if(!setRoute(p,{e->spawn.at,at}))return no("too near: point further away");
            e->spawn.options=with;j.paths.push_back(p);jobs::expand(j);return id+".1";}
        for(auto& p:j.paths)if(p.id==id)place=p.decoded.size();}
    for(auto& p:j.paths)if(p.id==id){
        if(p.decoded.size()>=PatrolMax)return no("at most 24 points in a route drawn by hand");
        auto l=p.decoded;place=std::min(place,l.size());l.insert(l.begin()+long(place),at);
        if(!setRoute(p,l))return no("this point cannot be part of the route");
        return id+"."+std::to_string(place);}
    return no("there is no such route");
}
std::string messageOf(const jobs::Job& j,const std::string& area){
    for(auto& t:j.triggers)if(t.when.kind==jobs::WhenKind::Enter&&t.when.ref==area)for(auto& a:t.actions)if(a.kind==jobs::ActionKind::Message)return a.text;
    return {};}
bool setMessage(jobs::Job& j,const std::string& area,const std::string& text){
    if(!has(j.areas,area))return false;
    for(size_t i=0;i<j.triggers.size();++i){auto& t=j.triggers[i];if(t.when.kind!=jobs::WhenKind::Enter||t.when.ref!=area)continue;
        for(size_t k=0;k<t.actions.size();++k)if(t.actions[k].kind==jobs::ActionKind::Message){
            if(!text.empty()){t.actions[k].text=text;return true;}
            t.actions.erase(t.actions.begin()+long(k));if(t.actions.empty())j.triggers.erase(j.triggers.begin()+long(i));
            return true;}}
    if(text.empty())return true;
    std::set<std::string> ids;for(auto& x:j.triggers)ids.insert(x.id);
    jobs::Trigger t;for(unsigned k=1;t.id.empty();++k)if(!ids.count("t"+std::to_string(k)))t.id="t"+std::to_string(k);
    t.when.kind=jobs::WhenKind::Enter;t.when.ref=area;t.who=jobs::Who::Each;   // each player reads it when he gets there
    jobs::Action a;a.kind=jobs::ActionKind::Message;a.text=text;t.actions.push_back(a);j.triggers.push_back(t);return true;
}
std::vector<scene::Object> objects(const jobs::Job& j){
    std::vector<scene::Object> v;
    auto add=[&](Kind k,const std::string& id,const jobs::Point& at,unsigned radius,const std::string& name)->scene::Object&{
        scene::Object o;o.kind=k;o.id=id;o.at=at;o.radius=float(radius);o.name=name;v.push_back(o);return v.back();};
    if(!j.start.anywhere)add(Kind::Start,"start",j.start.at,j.start.radius,"");
    if(j.finish)add(Kind::Finish,"finish",j.finish->at,j.finish->radius,"");
    for(auto& c:j.checkpoints)add(Kind::Checkpoint,c.id,c.at,c.radius,c.name);
    for(auto& a:j.areas){
        if(a.circle){auto& o=add(Kind::Area,a.id,a.at,a.radius,"");if(a.capture)o.asset="capture";continue;}
        double x=0,z=0;for(auto& k:a.corners){x+=k[0];z+=k[1];}
        x/=double(a.corners.size());z/=double(a.corners.size());
        auto& o=add(Kind::Area,a.id,{x,a.band?(a.low+a.high)/2:j.start.at.y,z},0,"");
        for(auto& k:a.corners)o.corners.push_back({k[0]-x,k[1]-z});
        if(a.capture)o.asset="capture";
        if(a.band){o.band=true;o.low=a.low-o.at.y;o.high=a.high-o.at.y;}}
    for(auto& e:j.objects){if(!e.structure.empty()){auto& b=add(Kind::Structure,e.id,e.spawn.at,0,e.name);b.asset=e.structure;b.group=e.group;b.yaw=float(e.yaw);b.radius=buildkinds::find(e.structure)->radius;continue;}
        if(!e.vehicle.empty()){auto& b=add(Kind::Vehicle,e.id,e.spawn.at,0,e.name);b.asset=e.vehicle;b.group=e.group;b.yaw=float(e.yaw);b.radius=vehiclekinds::find(e.vehicle)->radius;continue;}
        if(!e.weather.empty()){auto& b=add(Kind::Weather,e.id,e.spawn.at,e.spawn.spread,e.name);b.asset=e.weather;b.group=e.group;continue;}
        if(!e.cargo.empty()){auto& b=add(Kind::Cargo,e.id,e.spawn.at,1,e.name);b.asset=e.cargo;b.group=e.group;continue;}
        auto& o=add(Kind::Enemy,e.id,e.spawn.at,e.spawn.spread,e.name);
        o.asset=e.spawn.spawn;o.count=e.spawn.count;o.group=e.group;o.behaviour=spawnkinds::behaviourName(e.spawn.behaviour);
        for(auto& p:e.spawn.options.set){if(p.first=="yaw")o.yaw=float(std::atof(p.second.c_str()));else o.options[p.first]=p.second;}}
    for(auto& p:j.paths)if(p.decoded.size()<=PatrolMax)for(size_t i=walkerAtStart(j,p)?1:0;i<p.decoded.size();++i)add(Kind::Patrol,p.id+"."+std::to_string(i),p.decoded[i],1,"");
    return v;
}
void prune(jobs::Job& j,std::vector<std::string>* removed){
    using O=jobs::ObjectiveKind;using W=jobs::WhenKind;using A=jobs::ActionKind;
    auto say=[&](const std::string& s){if(removed)removed->push_back(s);};
    for(bool again=true;again;){again=false;
        // Triggers first: what sets them off, then what they do.
        for(size_t i=0;i<j.triggers.size();){auto& t=j.triggers[i];bool gone=false;
            if(t.when.kind==W::Enter||t.when.kind==W::Leave)gone=!has(j.areas,t.when.ref);
            if(t.when.kind==W::Checkpoint)gone=!has(j.checkpoints,t.when.ref);
            if(t.when.kind==W::StageStart||t.when.kind==W::StageEnd)gone=!has(j.stages,t.when.ref);
            if(t.when.kind==W::Cleared){gone=true;for(auto& x:j.triggers)if(x.id==t.when.ref)for(auto& a:x.actions)if(a.kind==A::Spawn)gone=false;}
            const size_t before=t.actions.size();
            t.actions.erase(std::remove_if(t.actions.begin(),t.actions.end(),[&](const jobs::Action& a){
                return (a.kind==A::Spawn&&!a.object.empty()&&!has(j.objects,a.object))||(a.kind==A::Stage&&!has(j.stages,a.stage));}),t.actions.end());
            again|=t.actions.size()!=before;
#ifndef MUTANT_SCENEJOB_DANGLING
            if(gone||t.actions.empty()){if(!byItself(t))say("trigger "+t.id);j.triggers.erase(j.triggers.begin()+long(i));again=true;continue;}
#else
            (void)gone;
#endif
            ++i;}
        for(auto& s:j.stages){const size_t before=s.objectives.size();
            for(auto& o:s.objectives)if(o.kind==O::Reach)o.checkpoints.erase(std::remove_if(o.checkpoints.begin(),o.checkpoints.end(),[&](const std::string& c){return !has(j.checkpoints,c);}),o.checkpoints.end());
            s.objectives.erase(std::remove_if(s.objectives.begin(),s.objectives.end(),[&](const jobs::Objective& o){
                switch(o.kind){case O::Reach:return o.checkpoints.empty();case O::Follow:return !j.line;case O::Deliver:return o.to=="finish"?!j.finish:!has(j.checkpoints,o.to);
                    case O::Survive:return !o.area.empty()&&!has(j.areas,o.area);case O::Hold:return !has(j.areas,o.area);
                    case O::Defeat:{for(auto& t:j.triggers)if(t.id==o.trigger)for(auto& a:t.actions)if(a.kind==A::Spawn||a.kind==A::BossTrap||a.kind==A::Arena)return false;return true;}
                    default:return false;}}),s.objectives.end());
            if(s.objectives.size()!=before){again=true;say("part of stage "+s.id);}}
        // The last stage stays, empty: the editor says there is nothing to do yet.
        for(size_t i=0;i<j.stages.size()&&j.stages.size()>1;)if(j.stages[i].objectives.empty()){say("stage "+j.stages[i].id);j.stages.erase(j.stages.begin()+long(i));again=true;}else ++i;}
}
namespace {
void nearTrigger(jobs::Job& j,const std::string& id){   // it comes when a runner is near it
    std::set<std::string> ids;for(auto& x:j.triggers)ids.insert(x.id);
    for(auto& e:j.objects)if(e.id==id){
        jobs::Trigger t;for(unsigned k=1;t.id.empty();++k)if(!ids.count("t"+std::to_string(k)))t.id="t"+std::to_string(k);
        t.when.kind=jobs::WhenKind::Near;t.when.metres=jobs::NearDefault;
        auto a=e.spawn;a.object=id;a.where=jobs::Where::Self;t.actions.push_back(a);j.triggers.push_back(t);return;}}
// A trigger the link made or could have: someone enters or reaches SOURCE, and enemies come.
bool fromPlace(const jobs::Trigger& t,const std::string& source){
    if((t.when.kind!=jobs::WhenKind::Enter&&t.when.kind!=jobs::WhenKind::Checkpoint)||(!source.empty()&&t.when.ref!=source)||!t.once||t.who!=jobs::Who::First)return false;
    for(auto& a:t.actions)if(a.kind!=jobs::ActionKind::Spawn)return false;
    return true;}
bool places(const jobs::Trigger& t,const std::string& id){for(auto& a:t.actions)if(a.kind==jobs::ActionKind::Spawn&&a.object==id)return true;return false;}
}
std::vector<std::pair<std::string,std::string>> links(const jobs::Job& j){
    std::vector<std::pair<std::string,std::string>> v;
    for(auto& t:j.triggers)if(t.when.kind==jobs::WhenKind::Enter||t.when.kind==jobs::WhenKind::Checkpoint)for(auto& a:t.actions)if(a.kind==jobs::ActionKind::Spawn&&!a.object.empty())v.push_back({t.when.ref,a.object});
    for(auto& t:j.triggers)if(t.when.kind==jobs::WhenKind::Cleared)for(auto& x:j.triggers)if(x.id==t.when.ref)
        for(auto& f:x.actions)for(auto& a:t.actions)if(f.kind==jobs::ActionKind::Spawn&&a.kind==jobs::ActionKind::Spawn&&!f.object.empty()&&!a.object.empty())v.push_back({f.object,a.object});
    return v;}
namespace {
bool leadsTo(const jobs::Job& j,const std::string& from,const std::string& to){   // beaten one after another, from FROM to TO
    std::set<std::string> seen;std::vector<std::string> at{from};const auto all=links(j);
    while(!at.empty()){const auto x=at.back();at.pop_back();if(x==to)return true;if(!seen.insert(x).second)continue;for(auto& l:all)if(l.first==x)at.push_back(l.second);}
    return false;}
void drop(jobs::Job& j,size_t i,const std::string& enemy){   // ENEMY out of this trigger; an empty one stays for the caller
    auto& l=j.triggers[i].actions;l.erase(std::remove_if(l.begin(),l.end(),[&](const jobs::Action& a){return a.kind==jobs::ActionKind::Spawn&&a.object==enemy;}),l.end());}
std::string freshId(const jobs::Job& j){std::set<std::string> ids;for(auto& x:j.triggers)ids.insert(x.id);for(unsigned k=1;;++k)if(!ids.count("t"+std::to_string(k)))return "t"+std::to_string(k);}
// ENEMY comes once SOURCE, another group, is beaten.
std::optional<bool> chain(jobs::Job& j,const std::string& source,const std::string& enemy,const jobs::Action& spawn){
    auto after=[&](const jobs::Trigger& t){if(t.when.kind!=jobs::WhenKind::Cleared||!places(t,enemy))return false;for(auto& x:j.triggers)if(x.id==t.when.ref)return places(x,source);return false;};
    bool was=false;for(size_t i=0;i<j.triggers.size();)if(after(j.triggers[i])){was=true;drop(j,i,enemy);if(j.triggers[i].actions.empty()){j.triggers.erase(j.triggers.begin()+long(i));continue;}++i;}else ++i;
    if(was){bool still=false;for(auto& t:j.triggers)still|=places(t,enemy);if(!still)nearTrigger(j,enemy);prune(j);jobs::expand(j);return false;}
    if(source==enemy||leadsTo(j,enemy,source))return std::nullopt;   // round in a circle: neither would ever come
    size_t from=j.triggers.size();for(size_t i=0;i<j.triggers.size()&&from==j.triggers.size();++i)if(places(j.triggers[i],source))from=i;
    if(from==j.triggers.size())return std::nullopt;
    // Beaten means every group of that trigger: SOURCE gets one of its own when it comes with others.
    unsigned spawns=0;for(auto& a:j.triggers[from].actions)spawns+=a.kind==jobs::ActionKind::Spawn;
    if(spawns>1){auto t=j.triggers[from];t.id=freshId(j);t.actions.erase(std::remove_if(t.actions.begin(),t.actions.end(),[&](const jobs::Action& a){return a.kind!=jobs::ActionKind::Spawn||a.object!=source;}),t.actions.end());
        drop(j,from,source);j.triggers.push_back(t);from=j.triggers.size()-1;}
    const std::string ref=j.triggers[from].id;
    for(size_t i=0;i<j.triggers.size();){if(byItself(j.triggers[i])&&places(j.triggers[i],enemy)){drop(j,i,enemy);if(j.triggers[i].actions.empty()){j.triggers.erase(j.triggers.begin()+long(i));continue;}}++i;}
    jobs::Trigger t;t.id=freshId(j);t.when.kind=jobs::WhenKind::Cleared;t.when.ref=ref;t.actions.push_back(spawn);j.triggers.push_back(t);
    jobs::expand(j);return true;}
}
std::optional<bool> link(jobs::Job& j,const std::string& source,const std::string& enemy){
    const bool area=has(j.areas,source),cp=has(j.checkpoints,source);
    const jobs::Object* e=nullptr;bool first=false;for(auto& o:j.objects)if(!o.fixed()){if(o.id==enemy)e=&o;first|=o.id==source;}
    if(!e||(!area&&!cp&&!first))return std::nullopt;
    if(first){auto a=e->spawn;a.object=enemy;a.where=jobs::Where::Self;return chain(j,source,enemy,a);}
    bool was=false;for(auto& t:j.triggers)was|=(t.when.kind==jobs::WhenKind::Enter||t.when.kind==jobs::WhenKind::Checkpoint)&&t.when.ref==source&&places(t,enemy);
    // Out of what brought it until now: this place, or its being near. Triggers written by hand for other reasons stay.
    for(size_t i=0;i<j.triggers.size();){auto& t=j.triggers[i];
        const bool here=was?(t.when.kind==jobs::WhenKind::Enter||t.when.kind==jobs::WhenKind::Checkpoint)&&t.when.ref==source:byItself(t);
        if(here&&places(t,enemy)){t.actions.erase(std::remove_if(t.actions.begin(),t.actions.end(),[&](const jobs::Action& a){return a.kind==jobs::ActionKind::Spawn&&a.object==enemy;}),t.actions.end());
            if(t.actions.empty()){j.triggers.erase(j.triggers.begin()+long(i));continue;}}
        ++i;}
    if(was){bool still=false;for(auto& t:j.triggers)still|=places(t,enemy);if(!still)nearTrigger(j,enemy);prune(j);jobs::expand(j);return false;}
    auto a=e->spawn;a.object=enemy;a.where=jobs::Where::Self;
    for(auto& t:j.triggers)if(fromPlace(t,source)&&t.actions.size()<jobs::ActionsMax){t.actions.push_back(a);jobs::expand(j);return true;}
    nearTrigger(j,enemy);auto& t=j.triggers.back();t.when=jobs::When();t.when.kind=area?jobs::WhenKind::Enter:jobs::WhenKind::Checkpoint;t.when.ref=source;
    jobs::expand(j);return true;
}
jobs::Job compose(const jobs::Job& given,const std::vector<scene::Object>& l,std::vector<std::string>* removed){
    jobs::Job j=given;const auto old=j.objects;j.checkpoints.clear();j.areas.clear();j.objects.clear();j.finish.reset();
    std::set<std::string> placed;for(auto& t:j.triggers)for(auto& a:t.actions)if(a.kind==jobs::ActionKind::Spawn)placed.insert(a.object);
    std::set<std::string> before;for(auto& o:old)before.insert(o.id);
    std::vector<std::string> fresh;
    for(auto& o:l)switch(o.kind){
        case Kind::Patrol:break;   // below
        case Kind::Start:j.start.at=o.at;if(o.radius>0)j.start.radius=whole(o.radius,jobs::ZoneMin,jobs::ZoneMax);j.start.anywhere=false;break;
        case Kind::Finish:j.finish=jobs::Zone{o.at,whole(o.radius,jobs::ZoneMin,jobs::ZoneMax)};break;
        case Kind::Checkpoint:j.checkpoints.push_back({o.id,o.at,whole(o.radius,jobs::ZoneMin,jobs::ZoneMax),o.name});break;
        case Kind::Area:{jobs::Area a;a.id=o.id;a.at=o.at;a.circle=o.corners.empty();if(a.circle)a.radius=whole(o.radius,2,jobs::CircleMax);
            for(auto& k:o.corners)a.corners.push_back({o.at.x+k[0],o.at.z+k[1]});
            if(o.band){a.band=true;a.low=o.at.y+o.low;a.high=o.at.y+o.high;}
            a.capture=o.asset=="capture";j.areas.push_back(a);break;}
        case Kind::Structure:{if(!buildkinds::find(o.asset))break;
            jobs::Object e;e.id=o.id;e.name=o.name;e.group=o.group;e.structure=o.asset;e.spawn.at=o.at;e.yaw=unsigned(std::lround(o.yaw))%360;j.objects.push_back(e);break;}
        case Kind::Vehicle:{if(!vehiclekinds::find(o.asset))break;
            jobs::Object e;e.id=o.id;e.name=o.name;e.group=o.group;e.vehicle=o.asset;e.spawn.at=o.at;e.yaw=unsigned(std::lround(o.yaw))%360;j.objects.push_back(e);break;}
        case Kind::Weather:{if(!skykinds::find(o.asset))break;
            jobs::Object e;e.id=o.id;e.name=o.name;e.group=o.group;e.weather=o.asset;e.spawn.at=o.at;e.spawn.spread=whole(o.radius,skykinds::RadiusMin,skykinds::RadiusMax);j.objects.push_back(e);break;}
        case Kind::Cargo:{if(!cargokinds::find(o.asset))break;
            jobs::Object e;e.id=o.id;e.name=o.name;e.group=o.group;e.cargo=o.asset;e.spawn.at=o.at;j.objects.push_back(e);break;}
        case Kind::Enemy:{const auto* k=spawnkinds::find(o.asset);if(!k)break;
            jobs::Object e;e.id=o.id;e.name=o.name;e.group=o.group;auto& a=e.spawn;a.kind=jobs::ActionKind::Spawn;a.spawn=k->name;a.at=o.at;
            a.count=std::max(1u,std::min(o.count,std::min(spawnkinds::CountMax,k->limit)));a.spread=whole(o.radius,0,unsigned(spawnkinds::SpreadMax));
            if(!spawnkinds::behaviourNamed(o.behaviour,a.behaviour)||!spawnkinds::allows(*k,a.behaviour)){
                for(auto b:{spawnkinds::Behaviour::Roam,spawnkinds::Behaviour::Hold,spawnkinds::Behaviour::Toward})if(spawnkinds::allows(*k,b)){a.behaviour=b;break;}}
            for(auto& p:o.options)trapopts::put(a.options,p.first,p.second);
            // A facing only for the kinds that have one.
            if(o.yaw!=0){auto with=a.options;if(trapopts::put(with,"yaw",std::to_string(int(std::lround(o.yaw))%360)).empty()&&trapopts::check(with,a.spawn,a.behaviour).empty()&&trapopts::unbuilt(with,a.spawn,a.behaviour).empty())a.options=with;}
            if(!before.count(o.id)&&!placed.count(o.id))fresh.push_back(o.id);
            j.objects.push_back(e);break;}}
    // The routes: their points where they are now, those deleted gone, the first one with who walks from there.
    for(size_t i=0;i<j.paths.size();){auto& p=j.paths[i];
        bool used=false,uses=false;for(auto& o:old)used|=!o.fixed()&&o.spawn.options.get("move.route")==p.id;for(auto& o:j.objects)uses|=!o.fixed()&&o.spawn.options.get("move.route")==p.id;
        if(used&&!uses){j.paths.erase(j.paths.begin()+long(i));continue;}   // nobody left to walk it
        if(p.decoded.size()>PatrolMax){++i;continue;}
        const auto* walker=walkerAtStart(given,p);std::vector<jobs::Point> now;
        for(size_t k=0;k<p.decoded.size();++k){
            if(!k&&walker){auto at=p.decoded[0];for(auto& o:j.objects)if(o.id==walker->id&&!same(o.spawn.at,walker->spawn.at))at=o.spawn.at;now.push_back(at);continue;}
            const std::string id=p.id+"."+std::to_string(k);for(auto& o:l)if(o.kind==Kind::Patrol&&o.id==id)now.push_back(o.at);}
        if(now.size()==p.decoded.size()&&std::equal(now.begin(),now.end(),p.decoded.begin(),same)){++i;continue;}
        if(now.size()<2||!setRoute(p,now)){if(now.size()<2){noRoute(j,p.id);j.paths.erase(j.paths.begin()+long(i));continue;}}
        ++i;}
    // One trigger each, so that each comes when a runner is near it, not all at once.
    for(auto& id:fresh)nearTrigger(j,id);
    prune(j,removed);
    // Whose area, checkpoint or beaten group is gone comes by itself again.
    std::set<std::string> now;for(auto& t:j.triggers)for(auto& a:t.actions)if(a.kind==jobs::ActionKind::Spawn)now.insert(a.object);
    for(auto& o:j.objects)if(!o.fixed()&&placed.count(o.id)&&!now.count(o.id))nearTrigger(j,o.id);
    jobs::expand(j);return j;
}
}
