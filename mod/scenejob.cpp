#include "scenejob.h"
#include <algorithm>
#include <cmath>
#include <set>
namespace mod::scenejob {
using scene::Kind;
bool follows(const std::string& kind){const auto* k=spawnkinds::find(kind);return k&&!spawnkinds::allows(*k,spawnkinds::Behaviour::Toward)&&trapopts::listed(trapopts::Walking,kind)&&kind!="mule_friendly";}   // one on his side hardly walks after him (live co2)
namespace {
unsigned whole(float v,unsigned lo,unsigned hi){const float r=std::round(v);return r<float(lo)?lo:r>float(hi)?hi:unsigned(r);}
bool same(const jobs::Point& a,const jobs::Point& b){return a.x==b.x&&a.y==b.y&&a.z==b.z;}
template<class L> bool has(const L& l,const std::string& id){for(auto& x:l)if(x.id==id)return true;return false;}
bool byItself(const jobs::Trigger& t){   // made here for things nothing is linked with: they come when a runner is near, after a time, when BTs catch one or he goes down
    using W=jobs::WhenKind;const auto k=t.when.kind;
    if((k!=W::Near&&k!=W::Caught&&k!=W::Down&&(k!=W::After||t.when.sinceStage))||(k!=W::Near&&!t.also.empty())||!t.once||t.who!=jobs::Who::First)return false;
    for(auto& a:t.actions)if(a.kind!=jobs::ActionKind::Spawn)return false;
    return true;}
}
namespace {
// The route an enemy or a person walks; "" none.
std::string routeIn(const jobs::Object& o){return !o.person.empty()?o.walks.path:!o.structure.empty()?o.moves.path:o.fixed()?std::string():o.spawn.options.get("move.route");}
const jobs::Object* walkerAtStart(const jobs::Job& j,const jobs::Path& p){   // who walks it from where he stands
    for(auto& o:j.objects)if(!p.decoded.empty()&&routeIn(o)==p.id&&route::ground(o.spawn.at,p.decoded[0])<1)return &o;
    return nullptr;}
void noRoute(jobs::Job& j,const std::string& route){for(auto& o:j.objects)if(routeIn(o)==route){if(!o.person.empty()){o.walks={};continue;}
    if(!o.structure.empty()){o.moves={};continue;}
    auto& l=o.spawn.options.set;l.erase(std::remove_if(l.begin(),l.end(),[](auto& x){return x.first=="move.route"||x.first=="move.mode";}),l.end());}}
}
std::string routeOf(const jobs::Job& j,const std::string& walker){for(auto& o:j.objects)if(o.id==walker)return routeIn(o);return {};}
void dropRoute(jobs::Job& j,const std::string& route){for(auto& o:j.objects)if(routeIn(o)==route)return;j.paths.erase(std::remove_if(j.paths.begin(),j.paths.end(),[&](const jobs::Path& p){return p.id==route;}),j.paths.end());}
bool setRoute(jobs::Path& p,const std::vector<jobs::Point>& l){
    route::Route r;r.name="Path";r.points=l;
    try{const auto s=route::encode(r);const auto d=route::decode(s);if(!d)return false;p.points=s;p.decoded=d->points;return true;}catch(const std::exception&){return false;}}
void noChase(jobs::Job& j){
    for(auto& st:j.stages)for(auto i=st.objectives.begin();i!=st.objectives.end();++i){auto& o=*i;if(o.chase.empty())continue;
        o.chase.clear();o.hide=false;o.lead=0;bool any=!j.checkpoints.empty()||jobs::crystalsOf(j)||jobs::shoots(j);for(auto& a:j.areas)any|=a.capture;for(auto& t:j.triggers)for(auto& a:t.actions)any|=a.kind==jobs::ActionKind::Spawn;
        if(any)o.cases=250;else st.objectives.erase(i);
        break;}}
std::string patrol(jobs::Job& j,const std::string& after,const jobs::Point& at,std::string* why){
    auto no=[&](const std::string& s){if(why)*why=s;return std::string();};
    std::string id=after;size_t place=0;
    if(const auto dot=after.find('.');dot!=std::string::npos){id=after.substr(0,dot);place=size_t(std::atoi(after.c_str()+dot+1))+1;}
    else{jobs::Object* e=nullptr;for(auto& o:j.objects)if(o.id==after&&(!o.fixed()||!o.person.empty()||scenerykinds::is(o.structure)))e=&o;
        if(!e)return no("choose an enemy, a person or a piece of scenery first, then point at where it should go");
        id=routeOf(j,after);
        if(id.empty()){
            if(j.paths.size()>=jobs::PathsMax)return no("at most 16 patrol routes");
            std::set<std::string> ids;for(auto& x:j.paths)ids.insert(x.id);
            for(unsigned k=1;id.empty();++k)if(!ids.count("r"+std::to_string(k)+scene::tail()))id="r"+std::to_string(k)+scene::tail();
            if(!e->structure.empty()){   // a ferry: there, a rest, and back
                jobs::Path p;p.id=id;p.mode=jobs::PathMode::Pingpong;if(!setRoute(p,{e->spawn.at,at}))return no("too near: point further away");
                movekinds::Moves m;m.as="route";m.path=id;m.wait=3;m.after=e->moves.after;m.told=e->moves.told;e->moves=m;j.paths.push_back(p);return id+".1";}
            if(!e->person.empty()){
                jobs::Path p;p.id=id;if(!setRoute(p,{e->spawn.at,at}))return no("too near: point further away");
                auto g=e->walks;g.as="route";g.path=id;g.within=walkkinds::WithinDefault;if(e->walks.as=="along")g.told=true;e->walks=g;e->lift=0;j.paths.push_back(p);return id+".1";}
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
unsigned enoughOf(const jobs::Job& j,const std::string& tint){for(auto& t:j.triggers){if(t.when.kind==jobs::WhenKind::Crystals&&t.when.ref==tint)return t.when.cases;for(auto& w:t.also)if(w.kind==jobs::WhenKind::Crystals&&w.ref==tint)return w.cases;}return 0;}
void setEnoughOf(jobs::Job& j,const std::string& tint,unsigned n){const auto set=[&](jobs::When& w){if(w.kind==jobs::WhenKind::Crystals&&w.ref==tint)w.cases=n;};for(auto& t:j.triggers){set(t.when);for(auto& w:t.also)set(w);}}
std::optional<unsigned> toCollect(const jobs::Job& j,std::string* tint){if(!j.stages.empty())for(auto& o:j.stages[0].objectives)if(o.kind==jobs::ObjectiveKind::Collect){if(tint)*tint=o.to;return o.cases;}return std::nullopt;}
bool setToCollect(jobs::Job& j,std::optional<unsigned> n,const std::string& tint){
    if(j.stages.empty()||!jobs::crystalsOf(j,tint))return false;
    auto& l=j.stages[0].objectives;l.erase(std::remove_if(l.begin(),l.end(),[](const jobs::Objective& o){return o.kind==jobs::ObjectiveKind::Collect;}),l.end());
    if(!n)return true;
    if(l.size()>=jobs::ObjectivesMax)return false;
    jobs::Objective o;o.kind=jobs::ObjectiveKind::Collect;o.to=tint;o.cases=*n;l.push_back(o);return true;}
bool told(const jobs::When& w){using W=jobs::WhenKind;return w.kind==W::Talk||w.kind==W::Picked||w.kind==W::Crystals||w.kind==W::Arrived;}   // somebody was heard out or is there, something was taken
std::optional<jobs::When> saidBy(const jobs::Job& j,const std::string& source){
    for(auto& o:j.objects)if(!o.pick.empty()&&o.id==source){jobs::When w;if(o.tint.empty()){w.kind=jobs::WhenKind::Picked;w.ref=o.id;}else{w.kind=jobs::WhenKind::Crystals;w.ref=o.tint;w.cases=enoughOf(j,o.tint);}return w;}
    const auto at=source.find('#');const auto id=source.substr(0,at);const auto* p=jobs::personOf(j,id);
    if(p&&p->walks.any()&&at!=std::string::npos&&unsigned(std::max(0,std::atoi(source.c_str()+at+1)))==There){jobs::When w;w.kind=jobs::WhenKind::Arrived;w.ref=id;return w;}
    if(!p||!p->talk.any())return std::nullopt;
    jobs::When w;w.kind=jobs::WhenKind::Talk;w.ref=id;if(at!=std::string::npos)w.answer=unsigned(std::max(0,std::atoi(source.c_str()+at+1)));if(w.answer>p->talk.answers.size())return std::nullopt;
    return w;}
void writePerson(std::map<std::string,std::string>& o,const jobs::Object& e){
    if(!e.pose.empty()){o["pose"]=e.pose;}if(!e.shine.empty()){o["shine"]=e.shine;}if(!e.looks)o["looks"]="0";
    if(!e.talk.call.empty())o["call"]=e.talk.call;
    if(!e.talk.opens.empty())o["opens"]=e.talk.opens;
    for(size_t i=0;i<e.talk.lines.size();++i)o["say"+std::to_string(i+1)]=e.talk.lines[i];
    for(size_t i=0;i<e.talk.answers.size();++i)o["answer"+std::to_string(i+1)]=e.talk.answers[i];
    if(const auto& g=e.walks;g.any()){o["walks"]=g.as;if(g.pace!="walk")o["pace"]=g.pace;if(g.as=="about"&&g.within!=walkkinds::WithinDefault)o["within"]=std::to_string(g.within);if(!g.path.empty())o["path"]=g.path;if(g.wait)o["rest"]=std::to_string(g.wait);
        if(g.told||g.as=="along")o["sets out"]=std::to_string(g.answer);if(g.guides)o["guides"]="1";}}
void readPerson(jobs::Object& e,const std::map<std::string,std::string>& o){
    const auto get=[&](const std::string& k){const auto i=o.find(k);return i==o.end()?std::string():i->second;};
    const auto pose=get("pose");e.pose=personkinds::pose(pose)>0?pose:std::string();e.looks=get("looks")!="0";e.shine=get("shine");e.talk={};e.talk.call=get("call");if(personkinds::shelf(get("opens"))>=0)e.talk.opens=get("opens");
    for(size_t i=1;i<=personkinds::LinesMax;++i)if(auto t=get("say"+std::to_string(i));!t.empty())e.talk.lines.push_back(t);
    if(!e.talk.lines.empty())for(size_t i=1;i<=personkinds::AnswersMax;++i)if(auto t=get("answer"+std::to_string(i));!t.empty())e.talk.answers.push_back(t);
    e.walks={};const auto as=get("walks");if(walkkinds::kind(as)<0||(as=="route"&&get("path").empty()))return;
    auto& g=e.walks;g.as=as;const auto num=[&](const char* k,unsigned lo,unsigned hi,unsigned d){const auto v=get(k);return v.empty()?d:unsigned(std::clamp(std::atoi(v.c_str()),int(lo),int(hi)));};
    if(as!="along"&&walkkinds::pace(get("pace"))>=0)g.pace=get("pace");
    if(as=="about")g.within=num("within",walkkinds::WithinMin,walkkinds::WithinMax,walkkinds::WithinDefault);
    if(as=="route"){g.path=get("path");g.wait=num("rest",0,walkkinds::WaitMax,0);}
    // Told to go they are once they have been heard out: with nothing to say they go at once, or stay with nobody.
    const bool told=as=="along"||!get("sets out").empty();if(told&&e.talk.lines.empty()){if(as=="along")g={};return;}
    g.told=told&&as!="along";g.guides=g.told&&as=="route"&&get("guides")=="1";if(told)g.answer=std::min(num("sets out",0,unsigned(personkinds::AnswersMax),0),unsigned(e.talk.answers.size()));}
std::string messageOf(const jobs::Job& j,const std::string& area){
    if(const auto w=saidBy(j,area)){for(auto& t:j.triggers)if(t.when.kind==w->kind&&t.when.ref==w->ref&&t.when.answer==w->answer&&t.also.empty())for(auto& a:t.actions)if(a.kind==jobs::ActionKind::Message)return a.text;return {};}
    for(auto& t:j.triggers)if(t.when.kind==jobs::WhenKind::Enter&&t.when.ref==area)for(auto& a:t.actions)if(a.kind==jobs::ActionKind::Message)return a.text;
    return {};}
bool setMessage(jobs::Job& j,const std::string& area,const std::string& text){
    const auto said=saidBy(j,area);if(!said&&!has(j.areas,area))return false;
    for(size_t i=0;i<j.triggers.size();++i){auto& t=j.triggers[i];if(said?t.when.kind!=said->kind||t.when.ref!=said->ref||t.when.answer!=said->answer||!t.also.empty():t.when.kind!=jobs::WhenKind::Enter||t.when.ref!=area)continue;
        for(size_t k=0;k<t.actions.size();++k)if(t.actions[k].kind==jobs::ActionKind::Message){
            if(!text.empty()){t.actions[k].text=text;return true;}
            t.actions.erase(t.actions.begin()+long(k));if(t.actions.empty())j.triggers.erase(j.triggers.begin()+long(i));
            return true;}}
    if(text.empty())return true;
    std::set<std::string> ids;for(auto& x:j.triggers)ids.insert(x.id);
    jobs::Trigger t;for(unsigned k=1;t.id.empty();++k)if(!ids.count("t"+std::to_string(k)+scene::tail()))t.id="t"+std::to_string(k)+scene::tail();
    if(said){t.when=*said;if(said->kind==jobs::WhenKind::Talk){t.once=false;t.every=jobs::EveryMin;}}else{t.when.kind=jobs::WhenKind::Enter;t.when.ref=area;}   // each time they are told so
    t.who=jobs::Who::Each;                                                   // each player reads it when he gets there
    jobs::Action a;a.kind=jobs::ActionKind::Message;a.text=text;t.actions.push_back(a);j.triggers.push_back(t);return true;
}
std::vector<scene::Object> objects(const jobs::Job& j){
    std::vector<scene::Object> v;
    auto add=[&](Kind k,const std::string& id,const jobs::Point& at,unsigned radius,const std::string& name)->scene::Object&{
        scene::Object o;o.kind=k;o.id=id;o.at=at;o.radius=float(radius);o.name=name;v.push_back(o);return v.back();};
    if(!j.start.anywhere)add(Kind::Start,"start",j.start.at,j.start.radius,"");
    if(j.finish)add(Kind::Finish,"finish",j.finish->at,j.finish->radius,"");
    for(auto& c:j.checkpoints){auto& o=add(Kind::Checkpoint,c.id,c.at,c.radius,c.name);if(c.gate.on){o.asset=scene::Gate;o.yaw=float(c.gate.yaw);o.tilt=int(c.gate.tilt);o.lift=int(c.gate.up)*10;}}
    for(auto& a:j.areas){
        if(a.circle){auto& o=add(Kind::Area,a.id,a.at,a.radius,"");if(a.capture)o.asset="capture";else if(a.side)o.asset="base"+std::to_string(a.side);continue;}
        double x=0,z=0;for(auto& k:a.corners){x+=k[0];z+=k[1];}
        x/=double(a.corners.size());z/=double(a.corners.size());
        auto& o=add(Kind::Area,a.id,{x,a.band?(a.low+a.high)/2:j.start.at.y,z},0,"");
        for(auto& k:a.corners)o.corners.push_back({k[0]-x,k[1]-z});
        if(a.capture)o.asset="capture";else if(a.side)o.asset="base"+std::to_string(a.side);
        if(a.band){o.band=true;o.low=a.low-o.at.y;o.high=a.high-o.at.y;}}
    for(auto& e:j.objects){if(!e.structure.empty()){auto& b=add(Kind::Structure,e.id,e.spawn.at,0,e.name);b.asset=e.structure;b.group=e.group;b.yaw=float(e.yaw);b.lift=e.lift;b.tilt=e.tilt;b.radius=jobs::standingRadius(e.structure);if(e.size!=scenerykinds::SizeOwn){b.options["scale"]=std::to_string(e.size);if(const auto* k=scenerykinds::find(e.structure))b.radius=scenerykinds::grown(*k,e.size).radius();}if(!e.shine.empty())b.options["shine"]=e.shine;movekinds::write(b.options,e.moves);continue;}
        if(!e.vehicle.empty()){auto& b=add(Kind::Vehicle,e.id,e.spawn.at,0,e.name);b.asset=e.vehicle;b.group=e.group;b.yaw=float(e.yaw);b.radius=vehiclekinds::find(e.vehicle)->radius;
            if(e.machine.jets){b.options["jets"]=std::to_string(e.machine.jets);}
            if(e.machine.wings){b.options["wings"]="1";}
            if(e.machine.hover){b.options["hover"]="1";}
            if(e.machine.wheels!=forcekinds::WheelsOwn){b.options["wheels"]=std::to_string(e.machine.wheels);}
            if(e.machine.train){b.options["train"]=std::to_string(e.machine.train);}
            if(e.machine.changes){b.options["changes"]="1";}
            continue;}
        if(!e.person.empty()){auto& b=add(Kind::Person,e.id,e.spawn.at,1,e.name);b.asset=e.person;b.group=e.group;b.yaw=float(e.yaw);b.lift=e.lift;writePerson(b.options,e);continue;}
        if(e.camera){auto& b=add(Kind::Camera,e.id,e.spawn.at,1,e.name);b.asset=shotkinds::Asset;b.group=e.group;b.yaw=float(e.yaw);b.tilt=e.tilt;b.options=std::map<std::string,std::string>{{"seconds",std::to_string(e.shot.seconds)},{"glides",e.shot.move},{"lens",e.shot.lens},{"words",e.shot.text}};continue;}
        if(!e.sign.text.empty()){const auto& g=e.sign;auto& b=add(Kind::Sign,e.id,e.spawn.at,1,e.name);b.asset=signkinds::Asset;b.group=e.group;b.yaw=float(e.yaw);b.lift=e.lift;b.options["words"]=g.text;
            if(g.size!=signkinds::SizeDefault){b.options["letters"]=std::to_string(g.size);}if(g.tint){b.options["tint"]=signkinds::Tints[g.tint].id;}if(g.look!=signkinds::Look::Light){b.options["look"]=signkinds::Looks[size_t(g.look)].id;}if(!g.turns)b.options["stands"]="1";continue;}
        if(!e.pick.empty()){auto& b=add(Kind::Pick,e.id,e.spawn.at,1,e.name);b.asset=e.pick;b.group=e.group;b.lift=e.lift;if(const auto* k=pickkinds::find(e.pick);k&&e.back!=k->back)b.options["returns"]=std::to_string(e.back);
            if(!e.tint.empty()){if(e.worth!=pickkinds::WorthDefault){b.options["worth"]=std::to_string(e.worth);}if(e.tint!=pickkinds::Tints[0].id)b.options["tint"]=e.tint;}else if(e.first)b.options["first"]="1";continue;}
        if(!e.force.empty()){auto& b=add(Kind::Force,e.id,e.spawn.at,e.spawn.spread,e.name);b.asset=e.force;b.group=e.group;b.yaw=float(e.yaw);b.tilt=e.tilt;b.lift=e.lift;b.options["strength"]=std::to_string(e.strength);if(!e.leads.empty())b.options["leads"]=e.leads;continue;}
        if(!e.weather.empty()){auto& b=add(Kind::Weather,e.id,e.spawn.at,e.spawn.spread,e.name);b.asset=e.weather;b.group=e.group;continue;}
        if(!e.cargo.empty()){auto& b=add(Kind::Cargo,e.id,e.spawn.at,1,e.name);b.asset=e.cargo;b.group=e.group;if(cargokinds::own(e.cargo)){b.count=e.spawn.count;if(e.back)b.options["refill"]=std::to_string(e.back);}continue;}
        auto& o=add(Kind::Enemy,e.id,e.spawn.at,e.spawn.spread,e.name);
        o.asset=e.spawn.spawn;o.count=e.spawn.count;o.group=e.group;o.behaviour=spawnkinds::behaviourName(e.spawn.behaviour);
        for(auto& p:e.spawn.options.set){if(p.first=="yaw")o.yaw=float(std::atof(p.second.c_str()));else o.options[p.first]=p.second;}}
    for(auto& p:j.paths)if(p.decoded.size()<=PatrolMax)for(size_t i=walkerAtStart(j,p)?1:0;i<p.decoded.size();++i)add(Kind::Patrol,p.id+"."+std::to_string(i),p.decoded[i],1,"");
    return v;
}
namespace {
bool moves(const jobs::Job& j,const std::string& id){for(auto& o:j.objects)if(o.id==id)return o.moves.any();return false;}
}
signkinds::Sign signOf(const scene::Object& o){
    signkinds::Sign g;const auto get=[&](const char* k){const auto i=o.options.find(k);return i==o.options.end()?std::string():i->second;};
    g.text=get("words");if(signkinds::lines(g.text).empty())g.text=signkinds::Fresh;
    if(const auto v=get("letters");!v.empty())g.size=unsigned(std::clamp(std::atoi(v.c_str()),int(signkinds::SizeMin),int(signkinds::SizeMax)));
    g.tint=unsigned(std::max(0,signkinds::tint(get("tint"))));g.look=signkinds::Looks[size_t(std::max(0,signkinds::look(get("look"))))].look;g.turns=g.look==signkinds::Look::Arrow||get("stands")!="1";return g;}
namespace {
bool films(const jobs::Job& j,const std::string& id){for(auto& o:j.objects)if(o.id==id)return o.camera;return false;}
}
void prune(jobs::Job& j,std::vector<std::string>* removed){
    using O=jobs::ObjectiveKind;using W=jobs::WhenKind;using A=jobs::ActionKind;
    auto say=[&](const std::string& s){if(removed)removed->push_back(s);};
    // More crystals than there are now can only be had where they come back: then all of them.
    const auto fewer=[&](const std::string& tint,unsigned& n){bool back=false;for(auto& o:j.objects)back|=!o.tint.empty()&&o.back&&(tint==pickkinds::Any||o.tint==tint);if(!back&&n>=jobs::crystalsOf(j,tint))n=0;};
    for(auto& t:j.triggers){if(t.when.kind==W::Crystals)fewer(t.when.ref,t.when.cases);for(auto& w:t.also)if(w.kind==W::Crystals)fewer(w.ref,w.cases);}
    for(auto& s:j.stages)for(auto& o:s.objectives)if(o.kind==O::Collect)fewer(o.to,o.cases);
    // Nobody is told to go who has nothing to say: they go by themselves, or with nobody.
    for(auto& o:j.objects)if(auto& g=o.walks;g.any()){if(!o.talk.any()){if(g.as=="along")g={};g.told=g.guides=false;g.answer=0;}if(g.answer>o.talk.answers.size())g.answer=0;}
    for(bool again=true;again;){again=false;
        // Triggers first: what sets them off, then what they do.
        for(size_t i=0;i<j.triggers.size();){auto& t=j.triggers[i];bool gone=false;
            auto lost=[&](const jobs::When& w){
                if(w.kind==W::Enter||w.kind==W::Leave)return !has(j.areas,w.ref);
                if(w.kind==W::Checkpoint)return !has(j.checkpoints,w.ref);
                if(w.kind==W::StageStart||w.kind==W::StageEnd)return !has(j.stages,w.ref);
                if(w.kind==W::Talk){const auto* p=jobs::personOf(j,w.ref);return !p||!p->talk.any()||w.answer>p->talk.answers.size();}
                if(w.kind==W::Arrived){const auto* p=jobs::personOf(j,w.ref);return !p||!p->walks.any();}
                if(w.kind==W::Picked)return jobs::pickIndex(j,w.ref)<0;
                if(w.kind==W::Crystals)return !jobs::crystalsOf(j,w.ref);
                if(w.kind==W::Cleared){for(auto& x:j.triggers)if(x.id==w.ref)for(auto& a:x.actions)if(a.kind==A::Spawn)return false;return true;}
                return false;};
            // Of several conditions the others stay.
            t.also.erase(std::remove_if(t.also.begin(),t.also.end(),lost),t.also.end());
            gone=lost(t.when);if(gone&&!t.also.empty()){t.when=t.also.front();t.also.erase(t.also.begin());gone=false;}
            if(gone&&t.pick&&t.once&&t.who==jobs::Who::First){t.when=jobs::When();t.when.kind=W::Near;t.when.metres=jobs::NearDefault;gone=false;again=true;}   // one of several stays one of several
            const size_t before=t.actions.size();
            t.actions.erase(std::remove_if(t.actions.begin(),t.actions.end(),[&](const jobs::Action& a){
                return (a.kind==A::Spawn&&!a.object.empty()&&!has(j.objects,a.object))||(a.kind==A::Stage&&!has(j.stages,a.stage))||(a.kind==A::Move&&!moves(j,a.object))||(a.kind==A::Show&&!films(j,a.object));}),t.actions.end());
            again|=t.actions.size()!=before;
            if(t.pick){unsigned n=0;for(auto& a:t.actions)n+=a.kind==A::Spawn;if(n<2)t.pick=false;}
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
                    case O::Talk:{const auto* p=jobs::personOf(j,o.to);return !p||!p->talk.any();}
                    case O::Bring:{const auto* p=jobs::personOf(j,o.to);return !p||!p->walks.any()||(o.area=="finish"?!j.finish:!has(j.checkpoints,o.area));}
                    case O::Escort:{for(auto& x:j.objects)if(x.id==o.to)return !movekinds::routed(x.moves)||!x.moves.with;return true;}
                    case O::Collect:return !jobs::crystalsOf(j,o.to);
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
        jobs::Trigger t;for(unsigned k=1;t.id.empty();++k)if(!ids.count("t"+std::to_string(k)+scene::tail()))t.id="t"+std::to_string(k)+scene::tail();
        t.when.kind=jobs::WhenKind::Near;t.when.metres=jobs::NearDefault;
        auto a=e.spawn;a.object=id;a.where=jobs::Where::Self;t.actions.push_back(a);j.triggers.push_back(t);return;}}
// A trigger the link made or could have: someone enters or reaches SOURCE, and enemies come.
bool fromPlace(const jobs::Trigger& t,const std::string& source){
    if((t.when.kind!=jobs::WhenKind::Enter&&t.when.kind!=jobs::WhenKind::Checkpoint)||(!source.empty()&&t.when.ref!=source)||!t.once||t.who!=jobs::Who::First)return false;
    for(auto& a:t.actions)if(a.kind!=jobs::ActionKind::Spawn)return false;
    return true;}
bool places(const jobs::Trigger& t,const std::string& id){for(auto& a:t.actions)if(a.kind==jobs::ActionKind::Spawn&&a.object==id)return true;return false;}
}
namespace {
std::vector<jobs::When> conditions(const jobs::Trigger& t){std::vector<jobs::When> v{t.when};v.insert(v.end(),t.also.begin(),t.also.end());return v;}
const jobs::Trigger* named(const jobs::Job& j,const std::string& id){for(auto& t:j.triggers)if(t.id==id)return &t;return nullptr;}
bool byPlace(const jobs::When& w){return w.kind==jobs::WhenKind::Enter||w.kind==jobs::WhenKind::Checkpoint;}
bool isFrom(const jobs::Job& j,const jobs::When& w,const std::string& source){   // SOURCE, an area, a checkpoint, enemies or what somebody was told, makes this true
    if(byPlace(w))return w.ref==source;
    if(told(w)){const auto s=saidBy(j,source);return s&&s->kind==w.kind&&s->ref==w.ref&&s->answer==w.answer;}
    const auto* t=w.kind==jobs::WhenKind::Cleared?named(j,w.ref):nullptr;return t&&places(*t,source);}
std::string freshId(const jobs::Job& j){for(unsigned k=1;;++k){const auto id="t"+std::to_string(k)+scene::tail();if(!named(j,id))return id;}}
void without(jobs::Job& j,size_t i,const std::string& enemy){auto& l=j.triggers[i].actions;l.erase(std::remove_if(l.begin(),l.end(),[&](const jobs::Action& a){return a.kind==jobs::ActionKind::Spawn&&a.object==enemy;}),l.end());}
void sweep(jobs::Job& j){for(auto& t:j.triggers)if(t.pick){unsigned n=0;for(auto& a:t.actions)n+=a.kind==jobs::ActionKind::Spawn;if(n<2)t.pick=false;}
    j.triggers.erase(std::remove_if(j.triggers.begin(),j.triggers.end(),[](const jobs::Trigger& t){return t.actions.empty();}),j.triggers.end());}
// One condition less; false: there is none left.
bool lose(jobs::Trigger& t,size_t i){
    if(i){t.also.erase(t.also.begin()+long(i-1));return true;}
    if(t.also.empty())return false;
    t.when=t.also.front();t.also.erase(t.also.begin());return true;}
bool plain(const jobs::Trigger& t){return t.once&&t.who==jobs::Who::First;}
std::vector<std::string> companions(const jobs::Job& j,const std::string& enemy){   // it, or all it is one of
    for(auto& t:j.triggers)if(t.pick&&places(t,enemy)){std::vector<std::string> v;for(auto& a:t.actions)if(a.kind==jobs::ActionKind::Spawn)v.push_back(a.object);return v;}
    return {enemy};}
// All these come with it: one, or one of them.
void bring(const jobs::Job& j,jobs::Trigger& t,const std::vector<std::string>& ids){
    t.pick=ids.size()>1;for(auto& id:ids)for(auto& o:j.objects)if(o.id==id){auto a=o.spawn;a.object=id;a.where=jobs::Where::Self;t.actions.push_back(a);}}
}
namespace { std::string firstOf(const jobs::Job& j,const jobs::When& w){if(w.kind!=jobs::WhenKind::Crystals)return w.ref;for(auto& o:j.objects)if(!o.tint.empty()&&(w.ref==pickkinds::Any||o.tint==w.ref))return o.id;return {};} }   // of crystals of a colour the first stands for all
std::vector<std::pair<std::string,std::string>> links(const jobs::Job& j){
    std::vector<std::pair<std::string,std::string>> v;
    for(auto& t:j.triggers)for(auto& a:t.actions)if((a.kind==jobs::ActionKind::Spawn||a.kind==jobs::ActionKind::Move||a.kind==jobs::ActionKind::Show)&&!a.object.empty())for(auto& w:conditions(t)){
        if(byPlace(w)||told(w))v.push_back({firstOf(j,w),a.object});
        else if(const auto* x=w.kind==jobs::WhenKind::Cleared?named(j,w.ref):nullptr)for(auto& f:x->actions)if(f.kind==jobs::ActionKind::Spawn&&!f.object.empty())v.push_back({f.object,a.object});}
    return v;}
namespace {
bool leadsTo(const jobs::Job& j,const std::string& from,const std::string& to){   // beaten one after another, from FROM to TO
    std::set<std::string> seen;std::vector<std::string> at{from};const auto all=links(j);
    while(!at.empty()){const auto x=at.back();at.pop_back();if(x==to)return true;if(!seen.insert(x).second)continue;for(auto& l:all)if(l.first==x)at.push_back(l.second);}
    return false;}
}
std::set<std::string> goals(const jobs::Job& j){
    std::set<std::string> v;if(!j.stages.empty())for(auto& o:j.stages[0].objectives)if(o.kind==jobs::ObjectiveKind::Defeat)if(const auto* t=named(j,o.trigger))for(auto& a:t->actions)if(a.kind==jobs::ActionKind::Spawn&&!a.object.empty())v.insert(a.object);
    return v;}
namespace {
void setGoals(jobs::Job& j,const std::set<std::string>& want){
    if(j.stages.empty())return;
    auto& l=j.stages[0].objectives;
    l.erase(std::remove_if(l.begin(),l.end(),[&](const jobs::Objective& o){if(o.kind!=jobs::ObjectiveKind::Defeat)return false;const auto* t=named(j,o.trigger);if(!t)return true;for(auto& a:t->actions)if(a.kind==jobs::ActionKind::Spawn)return true;return false;}),l.end());
    std::set<std::string> done;
    for(size_t i=0;i<j.triggers.size();++i){std::vector<std::string> yes;bool others=false;
        for(auto& a:j.triggers[i].actions)if(a.kind==jobs::ActionKind::Spawn){if(want.count(a.object)&&!done.count(a.object))yes.push_back(a.object);else if(!want.count(a.object))others=true;}
        if(yes.empty())continue;
        std::vector<std::string> ids;
        if(!others)ids={j.triggers[i].id};
        else for(auto& id:yes){auto t=j.triggers[i];t.id=freshId(j);t.actions.erase(std::remove_if(t.actions.begin(),t.actions.end(),[&](const jobs::Action& a){return a.kind!=jobs::ActionKind::Spawn||a.object!=id;}),t.actions.end());without(j,i,id);ids.push_back(t.id);j.triggers.push_back(t);}
        done.insert(yes.begin(),yes.end());
        for(auto& id:ids)if(l.size()<jobs::ObjectivesMax){jobs::Objective o;o.kind=jobs::ObjectiveKind::Defeat;o.trigger=id;l.push_back(o);}}
    sweep(j);}
std::optional<bool> linked(jobs::Job&,const std::string&,const std::string&);
bool joined(jobs::Job&,const std::string&,bool);
}
bool goal(jobs::Job& j,const std::string& enemy,bool on){
    bool known=false;for(auto& o:j.objects)known|=!o.fixed()&&o.id==enemy;
    if(!known||j.stages.empty())return false;
    auto want=goals(j);for(auto& id:companions(j,enemy)){if(on)want.insert(id);else want.erase(id);}
    setGoals(j,want);jobs::expand(j);return goals(j).count(enemy)==size_t(on);}
// What tells a piece of scenery to move has a trigger of its own, for all the pieces it tells. An area does so each time somebody walks in; a checkpoint and enemies once.
std::vector<std::string> tellers(const jobs::Job& j,const std::string& piece){
    std::vector<std::string> v;for(auto& t:j.triggers)for(auto& a:t.actions)if((a.kind==jobs::ActionKind::Move||a.kind==jobs::ActionKind::Show)&&a.object==piece){
        if(byPlace(t.when)||told(t.when))v.push_back(firstOf(j,t.when));else if(const auto* x=t.when.kind==jobs::WhenKind::Cleared?named(j,t.when.ref):nullptr){for(auto& f:x->actions)if(f.kind==jobs::ActionKind::Spawn&&!f.object.empty()){v.push_back(f.object);break;}}}
    return v;}
namespace {
std::vector<std::string> fellows(const jobs::Job& j,const std::string& piece){   // what else goes along its route
    std::vector<std::string> v;const auto way=routeOf(j,piece);if(!way.empty())for(auto& o:j.objects)if(o.id!=piece&&!o.structure.empty()&&o.moves.path==way)v.push_back(o.id);
    return v;}
std::optional<bool> tellOne(jobs::Job&,const std::string&,const std::string&);
}
void along(jobs::Job& j,const std::string& piece,const std::string& lead){
    jobs::Object *o=nullptr;const jobs::Object* l=nullptr;for(auto& x:j.objects){if(x.id==piece)o=&x;if(x.id==lead)l=&x;}
    if(!o||!l||o==l)return;
    const auto old=o->moves.path;o->moves=l->moves;const auto is=[](const jobs::Action& a,const std::string& id){return a.kind==jobs::ActionKind::Move&&a.object==id;};
    for(auto& t:j.triggers){auto& v=t.actions;v.erase(std::remove_if(v.begin(),v.end(),[&](const jobs::Action& a){return is(a,piece);}),v.end());
        for(size_t i=0;i<v.size();++i)if(is(v[i],lead)&&v.size()<jobs::ActionsMax){auto a=v[i];a.object=piece;v.push_back(a);break;}}
    sweep(j);if(!old.empty())dropRoute(j,old);jobs::expand(j);}
std::optional<bool> tell(jobs::Job& j,const std::string& source,const std::string& piece){
    const auto r=tellOne(j,source,piece);if(r)for(auto& id:fellows(j,piece))if(brings(j,source,id)!=*r)tellOne(j,source,id);
    return r;}
namespace {
std::optional<bool> tellOne(jobs::Job& j,const std::string& source,const std::string& piece){
    const bool area=has(j.areas,source),cp=has(j.checkpoints,source);const auto said=saidBy(j,source);bool enemies=false;for(auto& o:j.objects)enemies|=!o.fixed()&&o.id==source;
    const bool film=films(j,piece);if((!moves(j,piece)&&!film)||(!area&&!cp&&!enemies&&!said))return std::nullopt;
    const auto kind=film?jobs::ActionKind::Show:jobs::ActionKind::Move;const auto tells=[kind](const jobs::Trigger& t){for(auto& a:t.actions)if(a.kind!=kind)return false;return true;};
    for(size_t i=0;i<j.triggers.size();++i){auto& t=j.triggers[i];if(!tells(t)||!isFrom(j,t.when,source))continue;
        const auto at=std::find_if(t.actions.begin(),t.actions.end(),[&](const jobs::Action& a){return a.object==piece;});
        if(at!=t.actions.end()){t.actions.erase(at);if(t.actions.empty())j.triggers.erase(j.triggers.begin()+long(i));jobs::expand(j);return false;}}
    jobs::Action a;a.kind=kind;a.where=film?jobs::Where::Self:jobs::Where::Team;a.object=piece;
    for(auto& t:j.triggers)if(tells(t)&&isFrom(j,t.when,source)&&t.actions.size()<jobs::ActionsMax){t.actions.push_back(a);jobs::expand(j);return true;}
    if(j.triggers.size()>=jobs::TriggersMax)return std::nullopt;
    jobs::Trigger t;t.id=freshId(j);if(said)t.when=*said;else{t.when.kind=area?jobs::WhenKind::Enter:cp?jobs::WhenKind::Checkpoint:jobs::WhenKind::Cleared;t.when.ref=source;}
    if(enemies){for(auto& x:j.triggers)if(places(x,source)){t.when.ref=x.id;break;}if(t.when.ref==source)return std::nullopt;}
    // A picture is for whoever gets there himself, once; what somebody was told, for whoever they told it.
    const bool told=said&&said->kind==jobs::WhenKind::Talk,taken=said&&said->kind==jobs::WhenKind::Picked;
    if(film){t.who=told?jobs::Who::First:jobs::Who::Each;}else if(area||told||taken){t.once=false;t.every=1;}
    t.actions.push_back(a);j.triggers.push_back(t);jobs::expand(j);return true;}
}
bool brings(const jobs::Job& j,const std::string& source,const std::string& id){
    for(auto& t:j.triggers)for(auto& a:t.actions)if((a.kind==jobs::ActionKind::Spawn||a.kind==jobs::ActionKind::Move||a.kind==jobs::ActionKind::Show)&&a.object==id)for(auto& w:conditions(t))if(isFrom(j,w,source))return true;
    return false;}
std::optional<bool> link(jobs::Job& j,const std::string& source,const std::string& enemy){if(moves(j,enemy)||films(j,enemy))return tell(j,source,enemy);const auto want=goals(j);const auto r=linked(j,source,enemy);if(r)setGoals(j,want);return r;}
bool together(jobs::Job& j,const std::string& enemy,bool all){const auto want=goals(j);const bool r=joined(j,enemy,all);if(r)setGoals(j,want);return r;}
namespace {
std::optional<bool> linked(jobs::Job& j,const std::string& source,const std::string& enemy){
    const bool area=has(j.areas,source),cp=has(j.checkpoints,source);const auto said=saidBy(j,source);
    const jobs::Object* e=nullptr;bool enemies=false;for(auto& o:j.objects)if(!o.fixed()){if(o.id==enemy)e=&o;enemies|=o.id==source;}
    if(!e||(!area&&!cp&&!enemies&&!said))return std::nullopt;
    const auto ids=companions(j,enemy);
    // No more: out of what brought it, or this one condition less where it waits for several.
    bool was=false;
    for(auto& t:j.triggers)if(places(t,enemy))for(size_t i=0;i<conditions(t).size();)if(isFrom(j,conditions(t)[i],source)){was=true;
        if(t.also.empty()||!lose(t,i)){for(auto& id:ids)without(j,size_t(&t-j.triggers.data()),id);break;}}else ++i;
    if(was){sweep(j);bool still=false;for(auto& t:j.triggers)still|=places(t,enemy);if(!still){nearTrigger(j,enemy);if(ids.size()>1){auto& t=j.triggers.back();t.actions.clear();bring(j,t,ids);}}prune(j);jobs::expand(j);return false;}
    if(enemies)for(auto& id:ids)if(source==id||leadsTo(j,id,source))return std::nullopt;   // round in a circle: neither would ever come
    jobs::When w;if(said)w=*said;else{w.kind=area?jobs::WhenKind::Enter:cp?jobs::WhenKind::Checkpoint:jobs::WhenKind::Cleared;w.ref=source;}
    if(enemies){   // beaten means every group of that trigger: SOURCE gets one of its own when it comes with others
        size_t from=0;while(from<j.triggers.size()&&!places(j.triggers[from],source))++from;
        if(from==j.triggers.size())return std::nullopt;
        unsigned spawns=0;for(auto& a:j.triggers[from].actions)spawns+=a.kind==jobs::ActionKind::Spawn;
        if(spawns>1&&!j.triggers[from].pick){auto t=j.triggers[from];t.id=freshId(j);t.actions.erase(std::remove_if(t.actions.begin(),t.actions.end(),[&](const jobs::Action& a){return a.kind!=jobs::ActionKind::Spawn||a.object!=source;}),t.actions.end());
            without(j,from,source);j.triggers.push_back(t);from=j.triggers.size()-1;}
        w.ref=j.triggers[from].id;}
    for(size_t i=0;i<j.triggers.size();++i)if(byItself(j.triggers[i]))for(auto& id:ids)without(j,i,id);
    sweep(j);
    for(auto& t:j.triggers)if(!t.also.empty()&&places(t,enemy)&&t.also.size()<jobs::AlsoMax){t.also.push_back(w);jobs::expand(j);return true;}   // it waits for this one too
    if(!enemies&&ids.size()==1)for(auto& t:j.triggers)if(t.also.empty()&&!t.pick&&fromPlace(t,source)&&t.actions.size()<jobs::ActionsMax){bring(j,t,ids);jobs::expand(j);return true;}
    jobs::Trigger t;t.id=freshId(j);t.when=w;bring(j,t,ids);j.triggers.push_back(t);jobs::expand(j);return true;
}
}
namespace {
bool at(const jobs::Job& j,const jobs::Trigger& t,const std::string& source){
    bool back=!t.actions.empty();for(auto& a:t.actions)back&=a.kind==jobs::ActionKind::Back;
    if((!t.once&&t.when.kind!=jobs::WhenKind::Talk&&!back)||!t.also.empty())return false;
    if(source.empty())return t.when.kind==jobs::WhenKind::StageStart&&!j.stages.empty()&&t.when.ref==j.stages[0].id;
    return (byPlace(t.when)||told(t.when))&&isFrom(j,t.when,source);}
}
std::optional<jobs::Job> only(const jobs::Job& whole,const std::vector<std::string>& enemies,const jobs::Point& from){
    jobs::Job j=whole;std::vector<std::string> ids;
    for(auto& o:whole.objects)if(!o.fixed()&&std::find(enemies.begin(),enemies.end(),o.id)!=enemies.end())ids.push_back(o.id);
    if(ids.empty()||whole.story)return std::nullopt;
    j.line.reset();j.restrictions.clear();j.triggers.clear();j.checkpoints.clear();j.areas.clear();j.finish.reset();
    j.objects.erase(std::remove_if(j.objects.begin(),j.objects.end(),[&](const jobs::Object& o){return !o.fixed()&&std::find(ids.begin(),ids.end(),o.id)==ids.end();}),j.objects.end());
    j.modes={jobs::Mode::Coop};j.stages={jobs::Stage{"s1",false,{}}};
    for(size_t i=0;i<ids.size();i+=jobs::ActionsMax){
        jobs::Trigger t;t.id=freshId(j);t.when.kind=jobs::WhenKind::StageStart;t.when.ref="s1";
        bring(j,t,{ids.begin()+long(i),ids.begin()+long(std::min(ids.size(),i+jobs::ActionsMax))});
#ifndef MUTANT_SCENEJOB_ONLY_ONE
        t.pick=false;
#endif
        jobs::Objective o;o.kind=jobs::ObjectiveKind::Defeat;o.trigger=t.id;j.triggers.push_back(t);if(j.stages[0].objectives.size()<jobs::ObjectivesMax)j.stages[0].objectives.push_back(o);}
    j.start.at=from;j.start.anywhere=false;jobs::expand(j);return j;}
void bringAll(jobs::Job& j){std::vector<std::string> l;for(auto& o:j.objects)if(!o.fixed()){bool some=false;for(auto& t:j.triggers)some|=places(t,o.id);if(!some)l.push_back(o.id);}for(auto& id:l)if(j.triggers.size()<jobs::TriggersMax)nearTrigger(j,id);}
namespace {
// What happens to whoever is there first at a place: one action of a kind. what null: none any more.
bool setAt(jobs::Job& j,const std::string& source,jobs::ActionKind kind,const jobs::Action* what){
    const bool area=has(j.areas,source);const auto said=saidBy(j,source);if(source.empty()?j.stages.empty():!area&&!has(j.checkpoints,source)&&!said)return false;
    for(size_t i=0;i<j.triggers.size();++i)if(at(j,j.triggers[i],source)){auto& l=j.triggers[i].actions;
        for(size_t k=0;k<l.size();++k)if(l[k].kind==kind){if(what){const auto where=l[k].where;l[k]=*what;l[k].where=where;return true;}
            l.erase(l.begin()+long(k));if(l.empty())j.triggers.erase(j.triggers.begin()+long(i));return true;}}
    if(!what)return true;
    if(j.triggers.size()>=jobs::TriggersMax)return false;
    jobs::Trigger t;t.id=freshId(j);t.when.kind=source.empty()?jobs::WhenKind::StageStart:area?jobs::WhenKind::Enter:jobs::WhenKind::Checkpoint;t.when.ref=source.empty()?j.stages[0].id:source;if(said){t.when=*said;if(said->kind==jobs::WhenKind::Talk){t.once=false;t.every=jobs::EveryMin;}}
    t.who=jobs::Who::Each;t.actions.push_back(*what);j.triggers.push_back(t);return true;}
const jobs::Action* actionAt(const jobs::Job& j,const std::string& source,jobs::ActionKind kind){for(auto& t:j.triggers)if(at(j,t,source))for(auto& a:t.actions)if(a.kind==kind)return &a;return nullptr;}
}
bool mustTalk(const jobs::Job& j,const std::string& person){if(!j.stages.empty())for(auto& o:j.stages[0].objectives)if(o.kind==jobs::ObjectiveKind::Talk&&o.to==person)return true;return false;}
bool setMustTalk(jobs::Job& j,const std::string& person,bool on){
    const auto* p=jobs::personOf(j,person);if(!p||!p->talk.any()||j.stages.empty())return false;
    auto& l=j.stages[0].objectives;l.erase(std::remove_if(l.begin(),l.end(),[&](const jobs::Objective& o){return o.kind==jobs::ObjectiveKind::Talk&&o.to==person;}),l.end());
    if(on){if(l.size()>=jobs::ObjectivesMax)return false;jobs::Objective o;o.kind=jobs::ObjectiveKind::Talk;o.to=person;l.push_back(o);}
    return true;}
void comeBack(jobs::Job& j,const jobs::Job& before){
    std::set<std::string> had,now;for(auto& t:before.triggers)for(auto& a:t.actions)if(a.kind==jobs::ActionKind::Spawn)had.insert(a.object);for(auto& t:j.triggers)for(auto& a:t.actions)if(a.kind==jobs::ActionKind::Spawn)now.insert(a.object);
    for(auto& o:j.objects)if(!o.fixed()&&had.count(o.id)&&!now.count(o.id))nearTrigger(j,o.id);
    jobs::expand(j);}
std::string escorted(const jobs::Job& j,const std::string& piece){
    const auto way=routeOf(j,piece);if(!way.empty()&&!j.stages.empty())for(auto& o:j.stages[0].objectives)if(o.kind==jobs::ObjectiveKind::Escort&&routeOf(j,o.to)==way)return o.to;
    return {};}
bool setEscort(jobs::Job& j,const std::string& piece,bool on){
    bool goes=false;for(auto& o:j.objects)goes|=o.id==piece&&movekinds::routed(o.moves)&&o.moves.with;if(!goes||j.stages.empty())return false;
    auto& l=j.stages[0].objectives;const auto way=routeOf(j,piece);l.erase(std::remove_if(l.begin(),l.end(),[&](const jobs::Objective& o){return o.kind==jobs::ObjectiveKind::Escort&&routeOf(j,o.to)==way;}),l.end());
    if(on){if(l.size()>=jobs::ObjectivesMax)return false;jobs::Objective o;o.kind=jobs::ObjectiveKind::Escort;o.to=piece;l.push_back(o);}
    return true;}
std::string mustGet(const jobs::Job& j,const std::string& person){if(!j.stages.empty())for(auto& o:j.stages[0].objectives)if(o.kind==jobs::ObjectiveKind::Bring&&o.to==person)return o.area;return {};}
bool setMustGet(jobs::Job& j,const std::string& person,const std::string& to){
    const auto* p=jobs::personOf(j,person);if(!p||!p->walks.any()||j.stages.empty()||(!to.empty()&&(to=="finish"?!j.finish:!has(j.checkpoints,to))))return false;
    auto& l=j.stages[0].objectives;l.erase(std::remove_if(l.begin(),l.end(),[&](const jobs::Objective& o){return o.kind==jobs::ObjectiveKind::Bring&&o.to==person;}),l.end());
    if(!to.empty()){if(l.size()>=jobs::ObjectivesMax)return false;jobs::Objective o;o.kind=jobs::ObjectiveKind::Bring;o.to=person;o.area=to;l.push_back(o);}
    return true;}
int ending(const jobs::Job& j,const std::string& source){return actionAt(j,source,jobs::ActionKind::Succeed)?1:actionAt(j,source,jobs::ActionKind::Fail)?-1:0;}
bool setEnding(jobs::Job& j,const std::string& source,int how){
    if(!setAt(j,source,jobs::ActionKind::Succeed,nullptr)||!setAt(j,source,jobs::ActionKind::Fail,nullptr))return false;
    if(!how)return true;
    jobs::Action a;a.kind=how>0?jobs::ActionKind::Succeed:jobs::ActionKind::Fail;a.text=how>0?"The job is done":"It ends here.";return setAt(j,source,a.kind,&a);}
unsigned songAt(const jobs::Job& j,const std::string& source){const auto* a=actionAt(j,source,jobs::ActionKind::Song);return a?a->song:0;}
bool setSong(jobs::Job& j,const std::string& source,unsigned song){
    if(song>jobs::SongMax)return false;
    jobs::Action a;a.kind=jobs::ActionKind::Song;a.song=song;return setAt(j,source,a.kind,song?&a:nullptr);}
bool sendsBack(const jobs::Job& j,const std::string& area){return actionAt(j,area,jobs::ActionKind::Back)!=nullptr;}
bool setBack(jobs::Job& j,const std::string& area,bool on){
    if(!has(j.areas,area))return false;
    if(sendsBack(j,area)==on)return true;
    if(!on)return setAt(j,area,jobs::ActionKind::Back,nullptr);
    if(j.triggers.size()>=jobs::TriggersMax)return false;
    jobs::Trigger t;t.id=freshId(j);t.when.kind=jobs::WhenKind::Enter;t.when.ref=area;t.who=jobs::Who::Each;t.once=false;t.every=1;jobs::Action a;a.kind=jobs::ActionKind::Back;t.actions.push_back(a);j.triggers.push_back(t);return true;}
std::string lightAt(const jobs::Job& j,const std::string& source){const auto* a=actionAt(j,source,jobs::ActionKind::Light);return a?a->light:std::string();}
unsigned lightOver(const jobs::Job& j,const std::string& source){const auto* a=actionAt(j,source,jobs::ActionKind::Light);return a?a->seconds:jobs::LightOver;}
bool setLight(jobs::Job& j,const std::string& source,const std::string& light,std::optional<unsigned> seconds){
    const unsigned over=seconds.value_or(lightOver(j,source));if(over>jobs::LightOverMax)return false;
    jobs::Action a;a.kind=jobs::ActionKind::Light;a.light=light;a.seconds=over;return setAt(j,source,a.kind,light.empty()?nullptr:&a);}
unsigned picks(const jobs::Job& j,const std::string& enemy){const auto n=companions(j,enemy).size();return n>1?unsigned(n):0;}
bool pick(jobs::Job& j,const std::vector<std::string>& given,bool on){
    auto want=goals(j);std::vector<std::string> ids;for(auto& id:given)for(auto& o:j.objects)if(o.id==id&&!o.fixed()&&std::find(ids.begin(),ids.end(),id)==ids.end())ids.push_back(id);
    if(!on){bool any=false;
        for(auto& id:ids){const auto all=companions(j,id);if(all.size()<2)continue;
            any=true;for(size_t i=0,n=j.triggers.size();i<n;++i)if(j.triggers[i].pick&&places(j.triggers[i],id)){j.triggers[i].pick=false;
                if(!byItself(j.triggers[i]))continue;   // the same brings them all; near is each one's own
                for(size_t k=1;k<all.size();++k){auto t=j.triggers[i];t.id=freshId(j);t.actions.clear();bring(j,t,{all[k]});without(j,i,all[k]);j.triggers.push_back(t);}}}
        if(any){setGoals(j,want);prune(j);jobs::expand(j);}
        return any;}
    if(ids.size()<2||ids.size()>jobs::ActionsMax)return false;
    // What brings the first of them brings the one; who waited for any of them waits for it. Never round in a circle: then the next one's.
    for(auto& first:ids){const jobs::Trigger* from=nullptr;for(auto& t:j.triggers)if(!from&&places(t,first)&&plain(t))from=&t;
        if(!from)continue;
        bool round=false;for(auto& c:conditions(*from))if(c.kind==jobs::WhenKind::Cleared)if(const auto* x=named(j,c.ref))for(auto& a:x->actions)for(auto& id:ids)round|=a.kind==jobs::ActionKind::Spawn&&leadsTo(j,id,a.object);
        if(round)continue;
        auto t=*from;t.id=freshId(j);t.actions.clear();bring(j,t,ids);
        std::set<std::string> gone;for(auto& x:j.triggers)if(plain(x)){bool some=false,others=false;for(auto& a:x.actions){const bool mine=a.kind==jobs::ActionKind::Spawn&&std::find(ids.begin(),ids.end(),a.object)!=ids.end();some|=mine;others|=!mine;}if(some&&!others)gone.insert(x.id);}
        for(auto& x:j.triggers){for(auto* c:{&x.when})if(c->kind==jobs::WhenKind::Cleared&&gone.count(c->ref))c->ref=t.id;for(auto& c:x.also)if(c.kind==jobs::WhenKind::Cleared&&gone.count(c.ref))c.ref=t.id;}
        for(size_t i=0;i<j.triggers.size();++i)if(plain(j.triggers[i]))for(auto& id:ids)without(j,i,id);
        for(auto& id:ids)if(want.count(id)){want.insert(ids.begin(),ids.end());break;}   // one of them had to be beaten: the one that comes has to
        sweep(j);j.triggers.push_back(t);setGoals(j,want);prune(j);jobs::expand(j);return picks(j,ids[0])==ids.size();}
    return false;}
std::optional<Coming> coming(const jobs::Job& j,const std::string& enemy){
    const jobs::Trigger* by=nullptr;for(auto& t:j.triggers)if(places(t,enemy)){if(by||!byItself(t)||!t.also.empty())return std::nullopt;by=&t;}
    if(!by)return std::nullopt;
    using W=jobs::WhenKind;const auto k=by->when.kind;return Coming{k==W::After?Comes::After:k==W::Caught?Comes::Caught:k==W::Down?Comes::Down:Comes::Near,k==W::After?by->when.seconds:0};}
bool setComing(jobs::Job& j,const std::string& enemy,const Coming& c){
    bool known=false;for(auto& o:j.objects)known|=!o.fixed()&&o.id==enemy;
    if(!known)return false;
    const auto want=goals(j);const auto ids=companions(j,enemy);
    // Others wait for this group to be beaten: the trigger they name stays the one that brings it.
    std::set<std::string> asked;for(auto& t:j.triggers)if(places(t,enemy)&&(t.pick||t.actions.size()==1))for(auto& x:j.triggers)for(auto& w:conditions(x))if(w.kind==jobs::WhenKind::Cleared&&w.ref==t.id)asked.insert(t.id);
    const jobs::Job was=j;
    for(size_t i=0;i<j.triggers.size();++i)for(auto& id:ids)without(j,i,id);
    sweep(j);
    if(j.triggers.size()>=jobs::TriggersMax){j=was;return false;}   // full: as it was, nobody is left without what brings him
    jobs::Trigger t;t.id=asked.empty()?freshId(j):*asked.begin();using W=jobs::WhenKind;
    t.when.kind=c.how==Comes::After?W::After:c.how==Comes::Caught?W::Caught:c.how==Comes::Down?W::Down:W::Near;
    if(c.how==Comes::After)t.when.seconds=c.seconds;else if(c.how==Comes::Near)t.when.metres=jobs::NearDefault;
    for(auto& x:j.triggers){if(x.when.kind==W::Cleared&&asked.count(x.when.ref))x.when.ref=t.id;for(auto& w:x.also)if(w.kind==W::Cleared&&asked.count(w.ref))w.ref=t.id;}   // it came by two of them: there is one now
    bring(j,t,ids);j.triggers.push_back(t);setGoals(j,want);prune(j);jobs::expand(j);return true;}
unsigned sources(const jobs::Job& j,const std::string& enemy,bool* all){
    unsigned n=0;if(all)*all=false;
    for(auto& t:j.triggers)if(places(t,enemy)&&plain(t)&&!byItself(t)){n+=unsigned(conditions(t).size());if(all&&!t.also.empty())*all=true;}
    return n;}
namespace {
unsigned bodies(const jobs::Trigger& t){unsigned n=0,least=0;for(auto& a:t.actions)if(a.kind==jobs::ActionKind::Spawn){const unsigned k=std::max(1u,a.count)*unsigned(std::max(1,a.options.number("wave.count",1)));n+=k;least=least?std::min(least,k):k;}return t.pick?least:n;}   // of several one: as many as come in any case
}
unsigned after(const jobs::Job& j,const std::string& enemy,unsigned* of){
    unsigned most=0,n=0;for(auto& t:j.triggers)if(places(t,enemy)&&plain(t))for(auto& w:conditions(t))if(w.kind==jobs::WhenKind::Cleared)if(const auto* x=named(j,w.ref);x&&bodies(*x)>most){most=bodies(*x);n=w.beaten<most?w.beaten:0;}
    if(of)*of=most>1?most:0;
    return n;}
bool enough(jobs::Job& j,const std::string& enemy,unsigned n){
    bool any=false;for(auto& t:j.triggers)if(places(t,enemy)&&plain(t)){auto set=[&](jobs::When& w){if(w.kind!=jobs::WhenKind::Cleared)return;const auto* x=named(j,w.ref);if(!x)return;w.beaten=n&&n<bodies(*x)?n:0;any=true;};
        set(t.when);for(auto& w:t.also)set(w);}
    return any;}
namespace {
bool joined(jobs::Job& j,const std::string& enemy,bool all){
    const jobs::Object* e=nullptr;for(auto& o:j.objects)if(o.id==enemy&&!o.fixed())e=&o;
    if(!e)return false;
    std::vector<jobs::When> w;for(auto& t:j.triggers)if(places(t,enemy)&&plain(t))for(auto& c:conditions(t)){if(!jobs::canWait(c.kind))return false;w.push_back(c);}
    if(w.size()<2||(all&&w.size()>jobs::AlsoMax+1))return false;
    const auto ids=companions(j,enemy);
    // Others wait for this group to be beaten: the trigger they name stays the one that brings it.
    std::string keep;for(auto& t:j.triggers)if(places(t,enemy)&&plain(t)&&(t.pick||t.actions.size()==1)){bool asked=false;for(auto& x:j.triggers)for(auto& c:conditions(x))asked|=c.kind==jobs::WhenKind::Cleared&&c.ref==t.id;if(asked)keep=t.id;}
    for(size_t i=0;i<j.triggers.size();++i)if(places(j.triggers[i],enemy)&&plain(j.triggers[i]))for(auto& id:ids)without(j,i,id);
    sweep(j);
    for(size_t i=0;i<w.size();++i){if(all&&i){j.triggers.back().also.push_back(w[i]);continue;}
        jobs::Trigger t;t.id=!keep.empty()&&!i?keep:freshId(j);t.when=w[i];bring(j,t,ids);j.triggers.push_back(t);}
    jobs::expand(j);return true;}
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
        case Kind::Checkpoint:{jobs::Checkpoint c;c.id=o.id;c.at=o.at;c.radius=whole(o.radius,jobs::ZoneMin,jobs::ZoneMax);c.name=o.name;
            if(o.asset==scene::Gate){c.gate.on=true;c.gate.yaw=unsigned((std::lround(o.yaw)%360+360)%360);c.gate.tilt=unsigned(std::clamp(o.tilt,0,int(gate::TiltMax)));c.gate.up=unsigned(std::clamp(o.lift/10,0,int(gate::UpMax)));}
            j.checkpoints.push_back(c);break;}
        case Kind::Area:{jobs::Area a;a.id=o.id;a.at=o.at;a.circle=o.corners.empty();if(a.circle)a.radius=whole(o.radius,2,jobs::CircleMax);
            for(auto& k:o.corners)a.corners.push_back({o.at.x+k[0],o.at.z+k[1]});
            if(o.band){a.band=true;a.low=o.at.y+o.low;a.high=o.at.y+o.high;}
            a.capture=o.asset=="capture";a.side=scene::baseOf(o.asset);j.areas.push_back(a);break;}
        case Kind::Structure:{if(!jobs::standing(o.asset))break;
            jobs::Object e;e.id=o.id;e.name=o.name;e.group=o.group;e.structure=o.asset;e.spawn.at=o.at;e.yaw=unsigned(std::lround(o.yaw))%360;if(scenerykinds::is(o.asset)){e.lift=o.lift;e.tilt=o.tilt;if(const auto i=o.options.find("shine");i!=o.options.end())e.shine=i->second;if(const auto* k=scenerykinds::find(o.asset);k&&!k->solid())e.size=std::clamp(sizeOf(o),scenerykinds::SizeMin,scenerykinds::sizeMost(*k));e.moves=movekinds::read(o.options);}j.objects.push_back(e);break;}
        case Kind::Camera:{jobs::Object e;e.id=o.id;e.name=o.name;e.group=o.group;e.camera=true;e.spawn.at=o.at;e.yaw=unsigned((std::lround(o.yaw)%360+360)%360);e.tilt=std::clamp(o.tilt,-shotkinds::TiltMax,shotkinds::TiltMax);
            const auto get=[&](const char* k){const auto i=o.options.find(k);return i==o.options.end()?std::string():i->second;};
            if(const auto v=get("seconds");!v.empty()){e.shot.seconds=unsigned(std::clamp(std::atoi(v.c_str()),int(shotkinds::SecondsMin),int(shotkinds::SecondsMax)));}
            if(shotkinds::move(get("glides"))>=0)e.shot.move=get("glides");
            if(shotkinds::lens(get("lens"))>=0)e.shot.lens=get("lens");
            e.shot.text=get("words");j.objects.push_back(e);break;}
        case Kind::Sign:{jobs::Object e;e.id=o.id;e.name=o.name;e.group=o.group;e.spawn.at=o.at;e.yaw=unsigned((std::lround(o.yaw)%360+360)%360);e.lift=std::clamp(o.lift,0,signkinds::LiftMax);e.sign=signOf(o);j.objects.push_back(e);break;}
        case Kind::Pick:{const auto* k=pickkinds::find(o.asset);if(!k)break;
            jobs::Object e;e.id=o.id;e.name=o.name;e.group=o.group;e.pick=k->name;e.spawn.at=o.at;e.lift=std::clamp(o.lift,0,pickkinds::LiftMax);const auto get=[&](const char* q)->const std::string*{const auto i=o.options.find(q);return i==o.options.end()?nullptr:&i->second;};
            e.back=k->back;if(const auto* v=get("returns")){const int n=std::atoi(v->c_str());e.back=n<=0?0:unsigned(std::clamp(n,int(pickkinds::BackMin),int(pickkinds::BackMax)));}
            if(k->id==pickkinds::Id::Crystal){e.worth=pickkinds::WorthDefault;if(const auto* v=get("worth"))e.worth=unsigned(std::clamp(std::atoi(v->c_str()),int(pickkinds::WorthMin),int(pickkinds::WorthMax)));
                const auto* t=get("tint");e.tint=t&&pickkinds::tint(*t)>=0?*t:std::string(pickkinds::Tints[0].id);}
            else if(const auto* v=get("first"))e.first=*v=="1";
            j.objects.push_back(e);break;}
        case Kind::Person:{if(!jobs::characterKnown(o.asset))break;
            jobs::Object e;e.id=o.id;e.name=o.name;e.group=o.group;e.person=o.asset;e.spawn.at=o.at;e.yaw=unsigned(std::lround(o.yaw))%360;e.lift=o.lift;readPerson(e,o.options);j.objects.push_back(e);break;}
        case Kind::Vehicle:{if(!vehiclekinds::find(o.asset))break;
            jobs::Object e;e.id=o.id;e.name=o.name;e.group=o.group;e.vehicle=o.asset;e.spawn.at=o.at;e.yaw=unsigned(std::lround(o.yaw))%360;
            auto number=[&](const char* n,unsigned lo,unsigned hi,unsigned d){const auto i=o.options.find(n);return i==o.options.end()?d:unsigned(std::clamp(std::atoi(i->second.c_str()),int(lo),int(hi)));};
            e.machine.jets=number("jets",0,forcekinds::JetsMax,0);e.machine.wings=number("wings",0,1,0);e.machine.hover=number("hover",0,1,0);e.machine.train=number("train",0,forcekinds::TrainMost,0);e.machine.changes=number("changes",0,1,0);e.machine.wheels=number("wheels",forcekinds::WheelsMin,forcekinds::WheelsMax,forcekinds::WheelsOwn);j.objects.push_back(e);break;}
        case Kind::Force:{const auto* f=forcekinds::find(o.asset);if(!f)break;
            jobs::Object e;e.id=o.id;e.name=o.name;e.group=o.group;e.force=o.asset;e.spawn.at=o.at;e.spawn.spread=whole(o.radius,forcekinds::RadiusMin,forcekinds::RadiusMax);
            const auto s=o.options.find("strength");e.strength=s==o.options.end()?f->strength:unsigned(std::clamp(std::atoi(s->second.c_str()),int(f->low),int(f->high)));
            if(f->aimed){e.yaw=unsigned(std::lround(o.yaw))%360;}
            if(forcekinds::steep(f->id))e.tilt=std::clamp(o.tilt,0,int(forcekinds::TiltMax));
            if(f->id==forcekinds::Id::Portal){e.spawn.spread=std::min(e.spawn.spread,forcekinds::PortalWide);e.tilt=std::clamp(o.tilt,-forcekinds::PortalTilt,forcekinds::PortalTilt);e.lift=std::clamp(o.lift,0,forcekinds::PortalHigh);
                if(const auto to=o.options.find("leads");to!=o.options.end()&&to->second!=o.id)for(auto& x:l)if(x.id==to->second&&x.asset==o.asset)e.leads=x.id;}   // one that is gone leads nowhere
            j.objects.push_back(e);break;}
        case Kind::Weather:{if(!skykinds::find(o.asset))break;
            jobs::Object e;e.id=o.id;e.name=o.name;e.group=o.group;e.weather=o.asset;e.spawn.at=o.at;e.spawn.spread=whole(o.radius,skykinds::RadiusMin,skykinds::RadiusMax);j.objects.push_back(e);break;}
        case Kind::Cargo:{if(!cargokinds::find(o.asset))break;
            jobs::Object e;e.id=o.id;e.name=o.name;e.group=o.group;e.cargo=o.asset;e.spawn.at=o.at;
            if(cargokinds::own(o.asset)){e.spawn.count=std::clamp(o.count,1u,cargokinds::CountMax);if(const auto b=o.options.find("refill");b!=o.options.end()&&std::atoi(b->second.c_str())>0)e.back=unsigned(std::clamp(std::atoi(b->second.c_str()),int(cargokinds::BackMin),int(cargokinds::BackMax)));}
            j.objects.push_back(e);break;}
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
        bool used=false,uses=false;for(auto& o:old)used|=routeIn(o)==p.id;for(auto& o:j.objects)uses|=routeIn(o)==p.id;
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
    const auto want=goals(given);prune(j,removed);
    // Whose area, checkpoint or beaten group is gone comes by itself again.
    std::set<std::string> now;for(auto& t:j.triggers)for(auto& a:t.actions)if(a.kind==jobs::ActionKind::Spawn)now.insert(a.object);
    for(auto& o:j.objects)if(!o.fixed()&&placed.count(o.id)&&!now.count(o.id))nearTrigger(j,o.id);
    setGoals(j,want);
    jobs::expand(j);return j;
}
}
