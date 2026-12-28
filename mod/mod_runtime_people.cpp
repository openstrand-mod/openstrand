// The people of a job (personkinds.h, acting.h, docs/design/people.md). Each is one of the bodies players can appear as (charbody.h), made in this game only, put into a pose of the
// mod's own in every frame (acting.h, through the animate hook as another player's body is), and somebody he can talk to in the game's own dialogue (dialog.h).
#include "runtime.h"
#include "runtime_headers.h"
#include "runtime_enemyanim.h"
#include "acting.h"
#include "animpose.h"
#include "bodymodel.h"
#include "charbody.h"
#include "charpose.h"
#include "creator.h"
#include "icons.h"
#include "lampkinds.h"
#include "lamps.h"
#include "motion.h"
#include "scenery.h"
#include "passenger.h"
#include "rideseat.h"
#include "strolls.h"
#include "talkview.h"
#include "walking.h"
#include "../common/hash.h"
#include "../common/tongue.h"
#include <cmath>
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
namespace {
constexpr unsigned CastsMost=250;                                                          // looks for what is in the way in one frame: whoever is not looked for now is in one of the next
constexpr size_t AtOnce=24,KindsAtOnce=10;constexpr double SeenMetres=160,KeptMetres=185;   // so many of them, of so many looks, and so near
constexpr const char* InHand="in the hand";
double apart(const std::array<double,3>& a,const std::array<double,3>& b){return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);}
}
struct Runtime::People {
    struct One { uint64_t key=0;uint8_t body=0;mod::personkinds::Pose pose=mod::personkinds::Pose::Stand;bool looks=true,hand=false,made=false,measured=false;std::string name,shine;mod::personkinds::Talk talk;
        mod::puppet::Transform at,place;double height=0;uint64_t groundAt=0,eyesAt=0;bool lifted=false;std::array<double,3> asked{};std::optional<double> ground;std::string on;mod::puppet::Transform rel;uint32_t seed=0;mod::acting::Bones bones=mod::acting::standard();float ratio=1;mod::acting::Look look;mod::acting::V3 eyes{0,.1,1.6};double talks=0;uint64_t entity=0,rate=0;
        // Whoever walks: how, along which points, since when (0: they stand at their place); and where they are by now. stirs: one who stands there, but turns to him or steps aside.
        mod::walkkinds::Walks walks;std::vector<mod::strolls::V3> route;mod::strolls::Ends ends=mod::strolls::Ends::Loop;mod::strolls::Way way;mod::strolls::Trail trail;mod::strolls::Detour detour;mod::strolls::Guide guide;std::string rides;mod::puppet::Transform rideWas;uint64_t ridesAt=0;   // rides: the moving piece under them
        uint64_t car=0;uint8_t carKind=0;size_t seat=0;mod::rideseat::Vec sits{};mod::personkinds::Pose sitting=mod::personkinds::Pose::Sit;   // the vehicle they ride along in, and how they sit there
        mod::walking::Walker walker;bool strolls=false,there=false,far=false,stirs=false;double up=1,late=0,round=0;uint64_t since=0,thereAt=0,comesAt=0,shortAt=0,nodAt=0;mod::strolls::Left left;
        bool brave=false,braveDead=false,quiet=false,hush=false;std::optional<std::array<double,3>> fears;double duck=0;   // what they duck from, and how far they are down; quiet: as from a BT; hush: the same of what they are afraid of by now
        struct Step { double x=0,y=0,z=0,near=0;uint64_t at=0;bool known=false; };std::array<Step,8> steps;size_t step=0; };
    std::map<std::string,One> all;uint64_t nextKey=1;
    std::unique_ptr<mod::charbody::Bodies> bodies;bool tried=false;std::unique_ptr<mod::charpose::Poser> poser;
    uint64_t fearsAt=0,porter=0,skeleton=0,tickAt=0,notedAt=0;std::vector<std::string> names;double frameAt=0;std::string noted;
    std::string near,with;size_t line=0;bool up=false,key=false;uint64_t shownAt=0,padAt=0;std::string last;unsigned answer=0;   // whom he can talk to; whom he talks to, at which line, and whether it is on the screen
    // A talk with a camera of its own: where that stands, and since when it goes there and back.
    struct View { mod::talkview::Talk talk;mod::flycam::View from,shot;std::array<double,3> face{},body{};double metres=2;uint64_t at=0,over=0;bool nods=false;uint32_t held=~0u;std::string who; };
    std::optional<View> view;
    std::array<double,3> faceOf(const One& o) const {std::array<double,3> p=o.at.position;for(size_t r=0;r<3;++r)for(size_t i=0;i<3;++i)p[i]+=o.eyes[r]*double(o.at.rotation[3*r+i]);return p;}
};
// Whom the job has, and the one in a builder's hand.
void Runtime::peopleWant(const mod::jobs::Job* job){
    auto& v=*people;std::set<std::string> there;
    const auto take=[&](const std::string& id,const std::string& person,const mod::jobs::Point& p,int lift,float yaw,const std::string& pose)->People::One*{
        const auto k=mod::personkinds::key(person);const auto* b=characters::findByKey(k.c_str());if(!b||!mod::jobs::characterKnown(person))return nullptr;
        there.insert(id);auto& o=v.all[id];if(!o.key){o.key=v.nextKey++;o.seed=uint32_t(o.key*7919+id.size()*131+(id.empty()?0:id.back()));}
        if(o.body!=b->id){o.body=b->id;o.measured=false;o.brave=mod::personkinds::brave(person,false);o.braveDead=mod::personkinds::brave(person,true);}
        o.pose=mod::personkinds::Pose(std::max(0,mod::personkinds::pose(pose)));const auto was=o.place.position;o.place=mod::scenery::placed({p.x,p.z,p.y+lift*.1},yaw);o.lifted=lift!=0;if(o.strolls&&was!=o.place.position){o.strolls=false;o.since=0;}return &o;};
    const auto folk=[&](const mod::jobs::Job& from){for(auto& o:from.objects)if(!o.person.empty())if(auto* x=take(o.id,o.person,o.spawn.at,o.lift,float(o.yaw),o.pose)){x->looks=o.looks;x->shine=o.shine;x->talk=o.talk;x->name=mod::jobs::callName(o);x->hand=false;
        std::vector<mod::strolls::V3> route;auto ends=mod::strolls::Ends::Loop;for(auto& p:from.paths)if(!o.walks.path.empty()&&p.id==o.walks.path){for(auto& q:p.decoded)route.push_back({q.x,q.z,q.y});ends=p.mode==mod::jobs::PathMode::Once?mod::strolls::Ends::Once:p.mode==mod::jobs::PathMode::Pingpong?mod::strolls::Ends::Back:mod::strolls::Ends::Loop;}
        if(!route.empty()&&std::hypot(route[0][0]-o.spawn.at.x,route[0][1]-o.spawn.at.z)>=1)route.insert(route.begin(),{o.spawn.at.x,o.spawn.at.z,o.spawn.at.y});   // from where they stand to the first of its points
        if(!(x->walks==o.walks)||x->route!=route||x->ends!=ends){x->walks=o.walks;x->route=std::move(route);x->ends=ends;x->since=0;x->strolls=false;}}};
    if(job)folk(*job);
    if(const auto* stays=homesJob())folk(*stays);                                             // (homes.cpp: of places, and whoever is on the way)
    if(flyEditing&&editor&&editor->active()&&flyHand&&flyReturn==FlyReturn::No&&!flyHand->open()&&!flyWriting&&!editor->dragging()&&flyAim.found&&flyAim.thing.empty()&&mod::personkinds::is(flyHand->held()))
        if(auto* x=take(InHand,flyHand->held(),flyAim.at,0,float(mod::flyedit::Hand::facing(flyAim)),"")){x->looks=false;x->hand=true;x->talk={};}
    for(auto i=v.all.begin();i!=v.all.end();)if(there.count(i->first))++i;else i=v.all.erase(i);
    // On the ground as it is here, or on what moves: looked at again now and then, for what they stand on may come later than they do.
    const uint64_t now=mod::nowMs();for(auto& [id,o]:v.all){
        if(o.strolls)continue;                                                                // (peopleWalk)
        const auto& p=o.place.position;if(o.asked!=p){o.asked=p;o.groundAt=0;o.ground.reset();o.on.clear();}
        if(now>=o.groundAt){o.groundAt=now+(o.ground?2500:std::hypot(p[0]-(flyEditing?flycamView.at[0]:cache.local.position[0]),p[1]-(flyEditing?flycamView.at[1]:cache.local.position[2]))>KeptMetres?4000:700);const auto g=floorUnder(p[0],p[1],p[2]);if(!o.lifted&&g.found&&std::fabs(g.z-p[2])<4&&o.on.empty())o.ground=double(g.z);
            if(o.on.empty()&&g.found){auto at=o.place;if(o.ground)at.position[2]=*o.ground;if(const auto piece=moversUnder(at.position);!piece.empty())if(const auto* is=moversIs(piece)){o.on=piece;o.rel=mod::motion::on(*is,at);}}}
        o.at=o.place;if(o.ground)o.at.position[2]=*o.ground;
        if(!o.on.empty()){if(const auto* is=moversIs(o.on))o.at=mod::motion::from(*is,o.rel);else o.on.clear();}}}
void Runtime::tickPeople(uint64_t now){
    if(!sampler)return;
    tickFilm(now);tickReturns(now);tickParty(now);tickPicks(now);tickSceneLock(now);
    if(!people){people=std::make_shared<People>();animHookUp();}                              // the hook goes in at the start, never in the middle of a game
    peopleLamps.clear();auto& v=*people;const mod::jobs::Job* job=nullptr;using S=mod::jobs::State;
    if(editor&&editor->active())job=&editor->draft();else if(jobGlue&&jobGlue->runner()){const auto st=jobGlue->runner()->state();if(st!=S::Finished&&st!=S::Failed&&st!=S::Abandoned)job=&jobGlue->runner()->job();}
    const bool own=job&&mod::jobs::peopleOf(*job),some=own||(homesJob()&&mod::jobs::peopleOf(*homesJob()))||(flyEditing&&flyHand&&mod::personkinds::is(flyHand->held()));
    if(!some&&v.all.empty()&&(!v.bodies||!v.bodies->size()))return;
    peopleWant(own?job:nullptr);peopleFears(now);peopleTalk(now);
    // A light with them, at the height of a hand that holds it.
    {const float day=mod::lampkinds::by(mod::lightkinds::bright(mod::worldlight::now()));for(auto& [id,o]:v.all)if(const auto* c=mod::lampkinds::colour(o.shine)){mod::lamps::Lamp x;const auto& r=o.at.rotation;for(size_t i=0;i<3;++i)x.at[i]=o.at.position[i]+.8*double(r[3+i])+.35*double(r[i]);
        x.at[2]+=std::clamp(o.eyes[2]*.7,.45,1.3);x.colour=c->rgb;x.strength=mod::lampkinds::Lantern*day;x.reach=12;   // as bright as a lamp on a wall it burnt out whoever holds it (live wk8)
        peopleLamps["person/"+id]=x;}}
    const auto anchor=anchorNow();const auto u=mod::ui::read(*sampler,sampler->base,cache.available);const bool loading=u.flagsKnown&&(u.flags&mod::ui::LoadingMask),away=inEvent&&!flyEditing&&v.with.empty();
    if(!animHookUp()){if(v.noted!="no hook"){v.noted="no hook";note("PEOPLE are not shown here: no body can be posed in this game\n");}return;}
    if(!v.bodies&&!v.tried&&!v.all.empty()){v.tried=true;
        try{auto api=mod::charbody::nativeApi(*sampler,[this]{return people->porter;},[this](const std::string& r){note(("PEOPLE "+r).c_str());},[]{return processMb();});
            api.detach=[this](uint64_t e){characterPoseBoard().clear(e);if(people->poser)people->poser->detach(e);};
            api.forgetWorld=[this,forget=api.forgetWorld]{if(people->poser)people->poser->forget();if(forget)forget();};
            mod::characterrules::Settings s;s.loadMs=config.characterLoadMs;s.retries=config.characterRetries;s.retryS=config.characterRetryS;s.hideS=config.characterHideS;
            v.bodies=std::make_unique<mod::charbody::Bodies>(std::move(api),s,[this](const std::string& r){note(("PEOPLE "+r).c_str());});}
        catch(const std::exception& e){note((std::string("PEOPLE unavailable: ")+e.what()+"\n").c_str());}}
    if(!v.bodies)return;
    v.porter=anchor.entity;v.tickAt=now;
    // The nearest of them, and no more different ones than the game has room for beside its own.
    const auto from=flyEditing||(filmOn()&&flycamCamera&&flycamCamera->held())?flycamView.at:anchor.pose.position;std::vector<std::pair<double,People::One*>> l;for(auto& [id,o]:v.all){const double d=apart(o.at.position,from);if(d<=(o.made?KeptMetres:SeenMetres)||o.hand)l.push_back({o.hand?0:d,&o});}
    std::sort(l.begin(),l.end(),[](auto& a,auto& b){return a.first<b.first;});std::set<uint8_t> kinds;std::vector<mod::charbody::Want> wants;for(auto& [id,o]:v.all)o.made=false;
    if(!away&&!loading)for(auto& [d,o]:l){if(wants.size()>=AtOnce)break;if(!kinds.count(o->body)&&kinds.size()>=KindsAtOnce)continue;kinds.insert(o->body);
        mod::charbody::Want w;w.player=o->key;w.id=o->body;w.at=o->at;wants.push_back(w);o->made=true;}
    mod::charbody::Context c;c.now=now;c.world=anchor.entity;c.stopped=loading||!anchor.entity;v.bodies->tick(c,wants);
    // Their poses: into the hook with the body's own bones once those are known (charpose.h).
    if(!v.poser){
        mod::charpose::Settings cs;cs.poseWaitMs=config.characterPoseWaitMs;cs.params.latchFrames=config.characterLatchFrames;mod::charpose::Api api;
        api.add=[](const mod::animpose::Registration& r){auto* h=mod::animpose::hook();return h&&h->add(r);};
        api.remove=[this](uint64_t model){auto* h=mod::animpose::hook();if(!h)return true;const bool ok=h->remove(model);if(!ok)animState->animLeft.insert(model);return ok;};
        api.counts=[](uint64_t model,uint64_t& w,uint64_t& r){if(auto* h=mod::animpose::hook())h->bodyCounters(model,w,r);};
        api.names=[this](const mod::charpose::Target& t,std::vector<std::string>& n){return sampler&&mod::bodymodel::names(*sampler,t.skeleton,t.joints,n);};
        api.readLocal=[this](const mod::charpose::Target& t,mod::charfit::Frame& f){return sampler&&mod::bodymodel::frame(*sampler,t.model,t.joints,f);};
        api.log=[this](const std::string& s){note(("PEOPLE "+s).c_str());};v.poser=std::make_unique<mod::charpose::Poser>(std::move(api),cs);}
    uint64_t pm=0,ps=0;if(anchor.entity&&mod::bodymodel::of(*sampler,anchor.entity,pm,ps)&&ps!=v.skeleton){std::vector<std::string> n;if(mod::bodymodel::names(*sampler,ps,uint16_t(mod::acting::Joints),n)){v.names=std::move(n);v.skeleton=ps;}}
    std::vector<mod::charpose::Player> players;size_t shown=0;
    for(auto& [id,o]:v.all){
        const uint64_t e=v.bodies->entity(o.key);if(e!=o.entity){if(o.entity)characterPoseBoard().clear(o.entity);o.entity=e;o.measured=false;o.rate=0;}
        if(!e||v.bodies->state(o.key)!=mod::charbody::State::Live)continue;
        mod::charpose::Player p;p.player=o.key;uint64_t m=0,s=0;if(!mod::bodymodel::of(*sampler,e,m,s))continue;
        p.body.entity=e;p.body.model=m;p.body.skeleton=s;p.body.joints=uint16_t(mod::acting::Joints);p.sameSkeleton=s==v.skeleton;p.posed=v.bodies->shownEntity(o.key)==e;p.shown=p.posed;players.push_back(p);shown+=p.posed;
        updateEveryFrame(e,o.rate,"a person of a job");
        if(!o.measured)if(const auto r=v.poser->registration(o.key)){o.measured=true;o.bones=r->latch?mod::acting::bones(*r->latch):mod::acting::standard();o.ratio=r->fit.ratio>.1f?r->fit.ratio:1;
            char b[160];std::snprintf(b,sizeof b,"PEOPLE %s is posed: legs %.2f, hips %.2f of a grown man's\n",id.c_str(),o.bones.height,double(o.ratio));note(b);}}
    peopleFrame();v.poser->tick(now,players,v.names);
    if(auto* h=mod::animpose::hook())h->tick(now,!loading,config.characterForceMs);
    const std::string say=std::to_string(shown)+" of "+std::to_string(v.all.size())+" shown";if(say!=v.noted&&now>=v.notedAt+1500){v.noted=say;v.notedAt=now;note(("PEOPLE "+say+"\n").c_str());}
}
// Enemies who are up, BTs and bosses, near or far: where, from how far they frighten people, whether they are of the dead, and whether one is quiet near them.
std::vector<Runtime::FoeUp> Runtime::foesUp(){
    std::vector<FoeUp> foes;
    for(auto& m:censusNow().mules(*sampler))if(m.state!=5&&mod::enemies::condition(m.state,m.flags)==mod::enemies::Up)foes.push_back({m.position,13,false,false});
    for(const auto& a:censusNow().units(*sampler).actors(mod::census::Kind::Gazer))if(a.life>0)foes.push_back({a.place,14,true,true});   // the job's own have no name in the world, and count as well (live wk8)
    if(mod::bts::readFights(*sampler,sampler->base).active>0)for(auto& c:mod::bts::readCatchers(*sampler,sampler->base))if(c.percent>0)for(const auto& a:censusNow().units(*sampler).actors(mod::census::Kind::Catcher))if(a.locator&&a.id==c.id)foes.push_back({a.place,45,true,false});
    return foes;}
// What they are afraid of: an enemy who is up, a BT, a boss, each from as far away as is fitting, and a while longer once they are. Looked at now and then and in this game only: it is about how
// they stand, not where.
void Runtime::peopleFears(uint64_t now){
    auto& v=*people;if(now<v.fearsAt)return;
    v.fearsAt=now+300;using S=mod::jobs::State;const auto* run=jobGlue?jobGlue->runner():nullptr;
    const bool runs=run&&(run->state()==S::Running||run->state()==S::Suspended)&&!(flyEditing&&editor&&editor->active());bool any=false;for(auto& [id,o]:v.all)any|=o.made&&!(o.brave&&o.braveDead);   // a job that is tried out counts: its builder has it open all the while (live wk7: nobody was afraid)
    if(!runs||!any){for(auto& [id,o]:v.all)o.fears.reset();return;}
    const auto foes=foesUp();
    for(auto& [id,o]:v.all){
        const bool was=o.fears.has_value();const double longer=was?1.45:1;o.fears.reset();double best=1;
        for(auto& f:foes)if(!(f.dead?o.braveDead:o.brave))if(const double d=apart(f.at,o.at.position)/(f.near*longer);d<best){best=d;o.fears=f.at;o.hush=f.hush;}
        if(was!=o.fears.has_value())note(("PEOPLE "+id+(was?" is calm again":o.hush?" is afraid of a BT":" is afraid of an enemy")+"\n").c_str());}}
// How somebody of a job sits where a porter would ride along: the place is that of his feet, or of the cushion under him.
namespace {
struct Sits { mod::personkinds::Pose pose;double up,ahead; };
Sits sitsOn(uint8_t kind,size_t place){using P=mod::personkinds::Pose;return kind==ds::Truck?place?Sits{P::Ground,-.33,0}:Sits{P::Sit,-.33,.08}:Sits{P::Astride,0,0};}   // looked at live ride1
}
// The vehicle that somebody drives, or rides along in, as this game draws it.
std::optional<Runtime::RiderVehicle> Runtime::peopleCar(uint64_t leader){
    const bool his=!jobGlue||leader==jobGlue->self();const auto* s=his?nullptr:shownOf(leader);uint64_t in=0;bool drives=false;
    if(his){if(localVehicle.riding&&localVehicle.at+1500>mod::nowMs())in=localVehicle.entity;else if(rider.riding())in=rider.truck();}
    else if(s&&s->visible){if(s->render.state.flags&ds::Passenger){const auto i=riderSeats.find(leader);if(i!=riderSeats.end())if(const auto h=i->second.held())in=h->vehicle;}else drives=s->render.state.vehicle!=0;}
    if(!in&&!drives)return std::nullopt;
    for(auto& v:riderVehicles())if((in&&v.entity==in)||(drives&&v.owner==leader&&v.kind==s->render.state.vehicle))if(v.kind==ds::Truck||v.kind==ds::Motorbike)return v;
    return std::nullopt;}
// After the vehicles of this frame: whoever rides along is where the seat is.
void Runtime::peopleSeats(){
    if(!people||!peopleRide||!people->bodies||photoGuard.paused())return;
    for(auto& [id,o]:people->all)if(o.car){const auto t=rideTracks.find(o.car);if(t==rideTracks.end()||t->second.empty())continue;
        auto v=t->second.newest();if(const auto vel=t->second.velocity())v=mod::rideseat::ahead(v,*vel,rideFrameMs);
        o.at=mod::rideseat::place(v,o.sits);people->bodies->follow(o.key,o.at);}}
// Where whoever walks is now. In a run from when they set out, by the run's own clock, so that all games agree; while somebody builds only the one who is chosen, to show it. Whoever stands there turns to him
// who talks to them, and steps aside for a player who comes too close.
void Runtime::peopleWalk(double dt){
    peopleRide=false;auto& v=*people;namespace st=mod::strolls;using S=mod::jobs::State;using V3=std::array<double,3>;const uint64_t now=mod::nowMs();constexpr double Round=6.283185307179586;
    const bool building=flyEditing&&editor&&editor->active();const auto* run=!building&&jobGlue?jobGlue->runner():nullptr;const bool runs=run&&(run->state()==S::Running||run->state()==S::Suspended);
    const auto me=anchorNow();const auto eye=flyEditing?flycamView.at:me.pose.position;const uint64_t self=jobGlue?jobGlue->self():0;std::map<uint64_t,unsigned> behind;   // how many already go with whom
    const auto put=[&](People::One& o,V3 p,double yaw,double most){const auto g=floorUnder(p[0],p[1],p[2]);if(g.found&&std::fabs(g.z-p[2])<most)p[2]=g.z;o.walker.stand(p,yaw,o.bones.height);};
    const auto sight=[&](const V3& p){const V3 d{p[0]-arenaEye[0],p[1]-arenaEye[1],p[2]-arenaEye[2]};const double n=std::hypot(d[0],d[1],d[2]);return arenaCamera&&n<150&&(d[0]*arenaAhead[0]+d[1]*arenaAhead[1]+d[2]*arenaAhead[2])>.6*n;};
    std::vector<V3> players;if(!building){if(me.pose.available)players.push_back(me.pose.position);for(auto& x:othersShown)if(x.visible)players.push_back(mod::puppet::fromState(x.render.state.position,x.render.state.yaw).position);}
    // How far a man could go that way: over steps and slopes, but not up a wall, not over an edge and not into anything solid.
    const auto ray=rays();unsigned casts=0;const st::Free free=[&](const V3& from,double yaw,double metres){
        if(!ray)return true;
        V3 at=from;const int n=std::max(1,int(std::ceil(metres/.7)));const double e=std::sin(yaw),k=std::cos(yaw);
        for(int i=1;i<=n;++i){V3 p{from[0]+e*metres*i/n,from[1]+k*metres*i/n,at[2]};const auto g=floorUnder(p[0],p[1],p[2]);casts+=6;if(!g.found)return true;
            if(g.z-at[2]>.75||g.z-at[2]<-1.3)return false;
            p[2]=g.z;for(const double side:{-.22,.22})for(const double up:{.6,1.4}){const auto hits=ray({at[0]+k*side,at[1]-e*side,at[2]+up},{p[0]+k*side,p[1]-e*side,p[2]+up},mod::groundz::WalkLayer);if(hits&&!hits->empty())return false;}
            at=p;}
        return true;};
    for(auto& [id,o]:v.all){
        const auto ground=[&](double x,double y,double z)->std::optional<double>{             // a look at the ground is dear: once for each place a foot comes down
            if(o.lifted&&!o.walks.any())return std::nullopt;
            for(auto& q:o.steps)if(q.at&&now<q.at+2500&&std::hypot(q.x-x,q.y-y)<.13&&std::fabs(q.near-z)<1.2){if(q.known)return q.z;return std::nullopt;}
            const auto g=floorUnder(x,y,z);auto& q=o.steps[o.step++%o.steps.size()];q={x,y,g.z,z,now,g.found};if(g.found)return double(g.z);return std::nullopt;};
        // On a piece that moves they go with it.
        if(o.strolls){
            if(now>=o.ridesAt){o.ridesAt=now+250;const auto piece=moversUnder(o.walker.at());if(piece!=o.rides){const auto* is=piece.empty()?nullptr:moversIs(piece);o.rides=is?piece:std::string();if(is)o.rideWas=*is;}}
            if(const auto* is=o.rides.empty()?nullptr:moversIs(o.rides);is&&(is->position!=o.rideWas.position||is->rotation!=o.rideWas.rotation)){
                const auto dir=[](const mod::puppet::Transform& t){return std::atan2(double(t.rotation[3]),double(t.rotation[4]));};o.walker.carried([&](const V3& p){return mod::motion::carried(o.rideWas,*is,p);},dir(*is)-dir(o.rideWas));o.rideWas=*is;o.steps={};}}
        else o.rides.clear();
        const bool stands=mod::acting::rises(o.pose)<=0||o.up>=1,talks=v.with==id&&me.pose.available;
        const auto towards=[&](const V3& p){return std::atan2(p[0]-o.at.position[0],p[1]-o.at.position[1]);};
        // Somebody walks into them: a step aside, as one does.
        const auto aside=[&]{double x=0,y=0;if(o.on.empty()&&(!talks))for(auto& p:players){const double dx=o.at.position[0]-p[0],dy=o.at.position[1]-p[1],d=std::hypot(dx,dy);if(d<.62&&std::fabs(p[2]-o.at.position[2])<1.4){const double k=std::min(1.1*dt,.62-d)/std::max(d,.05);x+=dx*k;y+=dy*k;}}
            if(x!=0||y!=0)o.walker.shift(x,y);return x!=0||y!=0;};
        const auto show=[&]{o.at=mod::scenery::placed(o.walker.at(),float(o.walker.yaw()*360/Round));if(v.bodies)v.bodies->follow(o.key,o.at);};
        const bool along=o.walks.as=="along";uint64_t since=0;double t=0;bool chosen=false;
        // Those of a place or on the way have walked since long before anybody came: by the server's clock, so that everybody sees them at the same spot.
        if(id.find('/')!=std::string::npos){if(o.walks.any()&&!along&&serverClock()){
            since=1;if(!o.strolls||o.since!=since)o.round=mod::strolls::Way(o.walks,o.route.empty()?std::vector<V3>{{o.place.position[0],o.place.position[1],o.at.position[2]}}:o.route,o.ends,0,common::fnv1a32(id)).round();
            const double s=double(serverClock())/1000;t=o.round>0?std::fmod(s,o.round):s;}}
        else if(building&&o.walks.any()&&!along&&editor->selected().size()==1&&editor->selected().front()==id&&!editor->dragging()){chosen=true;if(!o.since)o.since=now;since=o.since;t=double(now-since)/1000;}
        else if(runs&&o.walks.any()){since=run->setOut(id);t=double(run->walked(id))/1000;}
        // Out of the vehicle: beside it, where there is ground.
        const auto off=[&]{
            const auto i=rideTracks.find(o.car);const auto car=i!=rideTracks.end()&&!i->second.empty()?i->second.newest():o.at;const double wide=o.carKind==ds::Truck?2.3:1.4,behindIt=o.carKind==ds::Truck?-5.:-2.6;o.car=0;o.up=1;o.trail.clear();o.left={};
            V3 to=car.position;for(const auto& c:{mod::rideseat::Vec{wide,.6,0},mod::rideseat::Vec{-wide,.6,0},mod::rideseat::Vec{0,behindIt,0}}){auto p=mod::rideseat::place(car,c).position;const auto g=floorUnder(p[0],p[1],p[2]+.3);if(g.found&&std::fabs(g.z-p[2])<1.8){to={p[0],p[1],double(g.z)};break;}}
            o.walker.stand(to,std::atan2(double(car.rotation[3]),double(car.rotation[4])),o.bones.height);note(("PEOPLE "+id+" gets out\n").c_str());};
        if(o.car&&(!since||!along)){off();}
        if(!since){                                                                           // they stay at their place (peopleWant)
            const double set=std::atan2(double(o.place.rotation[3]),double(o.place.rotation[4]));const auto home=V3{o.place.position[0],o.place.position[1],o.at.position[2]};
            if(o.strolls&&!o.stirs){o.strolls=false;o.asked={};}
            o.since=0;o.there=false;if(mod::acting::rises(o.pose)>0||building||o.hand){   // (who sits, kneels or lies stays as they are)
                if(o.stirs){o.stirs=o.strolls=false;o.asked={};}continue;}
            const double to=talks&&o.looks?towards(me.pose.position):set;
            if(!o.stirs){bool close=false;for(auto& p:players)close|=std::hypot(p[0]-home[0],p[1]-home[1])<.6&&std::fabs(p[2]-home[2])<1.4;
                if(!o.on.empty()||!(close||std::fabs(std::remainder(to-set,Round))>.6))continue;
                o.stirs=o.strolls=true;o.up=1;o.walker.stand(o.at.position,set,o.bones.height);}
            const bool pushed=aside();o.walker.step(dt,pushed?o.walker.at():home,.9,to,ground);show();
            if(!pushed&&!talks&&o.walker.there()&&!o.walker.steps()){o.stirs=o.strolls=false;o.asked={};}
            continue;}
        if(o.stirs)o.stirs=o.strolls=false;
        // Where the job wants them to get, if it does.
        const auto* goal=run?mod::jobs::bringOf(run->job(),id):nullptr;mod::jobs::Point to;unsigned round=0;const bool place=goal&&mod::jobs::placeOf(run->job(),goal->area,to,round),there=run&&run->hasArrived(id);
        if(!o.strolls||(!chosen&&o.since!=since)){                                            // they set out; or he comes to them later
            o.strolls=true;o.since=since;o.there=o.far=false;o.thereAt=o.comesAt=0;o.up=mod::acting::rises(o.pose)>0?0:1;const double yaw=std::atan2(double(o.at.rotation[3]),double(o.at.rotation[4]));
            auto points=o.route;if(points.empty())points={{o.place.position[0],o.place.position[1],o.at.position[2]}};
            const uint32_t seed=common::fnv1a32(id);
            o.way=st::Way(o.walks,points,o.ends,yaw,seed);o.trail.clear();o.left={};o.detour={};o.guide={};o.walker.stand(o.at.position,yaw,o.bones.height);
            if(there&&along&&place)put(o,{to.x+std::min(1.8,round*.5)*std::sin(seed%628*.01),to.z+std::min(1.8,round*.5)*std::cos(seed%628*.01),to.y},yaw,20);
            else if(t>3&&o.way.any())put(o,o.way.place(t),yaw,20);
            if(t>3)o.up=1;}
        st::Aim a;a.to=o.walker.at();const auto is=o.walker.at();
        if(along){
            const auto who=run->leader(id);std::optional<V3> he;
            if(who==self){if(me.pose.available)he=me.pose.position;}
            else if(who)for(auto& x:othersShown)if(x.id==*who&&x.visible)he=mod::puppet::fromState(x.render.state.position,x.render.state.yaw).position;
            // Whoever leads them drives: they get in when he is slow and they are near, and out when he is.
            const auto car=he?peopleCar(*who):std::nullopt;mod::puppet::Transform carAt;if(car){if(mod::rideseat::placedUsable(car->placed))carAt=*car->placed;else{const auto p=mod::puppet::readEntityPose(*sampler,car->entity);if(p.available)carAt=mod::puppet::transform(p);else carAt.position=*he;}he=carAt.position;}
            if(o.car&&(!car||car->entity!=o.car||there)){off();o.at=mod::scenery::placed(o.walker.at(),float(o.walker.yaw()*360/Round));}
            if(he)o.trail.at(*he,dt);else o.trail.clear();
            if(!o.car&&car&&!there&&!talks&&o.up>=1&&o.trail.quick()<4&&apart(o.walker.at(),carAt.position)<6.5){
                std::set<size_t> taken;const auto places=mod::passenger::seats(car->kind,true);for(auto& [x,q]:v.all)if(q.car==car->entity)taken.insert(q.seat);for(auto& [player,s]:riderSeats)if(const auto h=s.held();h&&h->vehicle==car->entity)taken.insert(h->seat);
                if(rider.riding()&&rider.truck()==car->entity)for(size_t n=0;n<places.size();++n)if(apart(mod::rideseat::place(carAt,{places[n].right,places[n].forward,places[n].up}).position,me.pose.position)<.6)taken.insert(n);
                for(size_t n=0;n<(car->kind==ds::Truck?places.size():std::min<size_t>(1,places.size()));++n)if(!taken.count(n)&&places[n].place){   // (a trike has room for one)
                    const auto how=sitsOn(car->kind,n);o.car=car->entity;o.carKind=car->kind;o.seat=n;o.sitting=how.pose;o.sits={places[n].right,places[n].forward+how.ahead,places[n].up+how.up};note(("PEOPLE "+id+" rides along, place "+std::to_string(n)+"\n").c_str());break;}}
            if(o.car){peopleRide=true;o.walker.stand(carAt.position,std::atan2(double(carAt.rotation[3]),double(carAt.rotation[4])),o.bones.height);}
            if(he&&!there&&!o.car){
                if(now>=o.shortAt+240&&casts<CastsMost){o.shortAt=now;o.trail.shorten(is,free);}
                a=o.trail.aim(is,st::Keep+.95*behind[*who]++);
                const auto come=o.left.at(std::hypot((*he)[0]-is[0],(*he)[1]-is[1]),(*he)[2]-is[2],o.trail.quick(),now);
                if(come!=st::Left::Come::No&&now>=o.comesAt){o.comesAt=now+400;
                    // On the way he came, the further back the better; if he was put there, somewhere around him, first of all behind him.
                    std::vector<std::pair<V3,double>> spots;for(const double m:{25.,16.,9.,4.})if(const auto p=o.trail.back(m);p&&std::hypot((*p)[0]-(*he)[0],(*p)[1]-(*he)[1])>3)spots.push_back({*p,m});
                    const double back=std::atan2(-arenaAhead[0],-arenaAhead[1]);for(const double r:{6.,4.})for(const double turn:{0.,45.,-45.,90.,-90.,135.,-135.,180.})spots.push_back({{(*he)[0]+r*std::sin(back+turn/57.29577951),(*he)[1]+r*std::cos(back+turn/57.29577951),(*he)[2]},0});
                    for(auto& [p,m]:spots){const auto g=floorUnder(p[0],p[1],p[2]);const V3 on{p[0],p[1],double(g.z)};if(!g.found||std::fabs(g.z-p[2])>1.6||(come==st::Left::Come::Unseen&&sight(on)))continue;
                        const double to=std::atan2((*he)[0]-p[0],(*he)[1]-p[1]);if(m==0&&!free(on,to,std::hypot((*he)[0]-p[0],(*he)[1]-p[1])-1))continue;
                        o.walker.stand(on,to,o.bones.height);o.up=1;if(m>0)o.trail.cut(m);else o.trail.clear();o.left={};note(("PEOPLE "+id+" comes after him\n").c_str());break;}}}}
        else if(o.way.any()){
            a=o.way.aim(t,is);
            if(run&&o.walks.guides&&!o.way.over(t)){                                              // they lead the way: by how far behind whoever sent them is
                const auto who=run->leader(id);std::optional<V3> he;if(who==self){if(me.pose.available)he=me.pose.position;}else if(who)for(auto& x:othersShown)if(x.id==*who&&x.visible)he=mod::puppet::fromState(x.render.state.position,x.render.state.yaw).position;
                const double rate=!he?1:talks&&who==self?0:o.guide.rate(is,*he,o.way.place(t+st::FurtherM/o.walks.metres()),o.walks.metres(),dt);o.late+=(1-rate)*dt*1000;if(const auto ms=int64_t(o.late);ms){o.late-=double(ms);jobGlue->delayed(id,ms);}
                if(rate<=0){a={};a.to=is;a.rests=false;if(he)a.facing=towards(*he);}else a.pace=std::min(st::Quickest,a.pace*std::max(1.,rate));}
            if(apart(is,eye)<70){const auto by=o.detour.to(is,a.to,free,now,casts<CastsMost);if(o.detour.round()){a.to=by;a.passes=true;}}}
        if(talks){a={};a.to=is;a.facing=towards(me.pose.position);}                             // they stand still for whoever talks to them
        // From where they sit, kneel or lie they get up first, and there they sit down again when they rest: at their own place, or at the end of a route. Whoever comes along stays on their feet.
        if(const double takes=mod::acting::rises(o.pose);takes>0){
            const bool goes=std::hypot(a.to[0]-is[0],a.to[1]-is[1])>.35,rests=!along&&a.rests&&!goes&&!o.walker.moves()&&(o.walks.as!="about"||std::hypot(is[0]-o.place.position[0],is[1]-o.place.position[1])<.6);
            o.up=std::clamp(o.up+(goes||along?dt:rests?-dt:0)/takes,0.,1.);if(o.up<1){a.to=is;a.pace=0;a.facing.reset();}}
        const bool far=o.way.any()&&apart(is,eye)>260;                                          // nobody sees them there: only where they should be
        if(far)o.walker.stand(o.way.place(t),o.walker.yaw(),o.bones.height);else if(o.far)put(o,o.way.place(t),o.walker.yaw(),60);else if(!o.car){if(stands)aside();o.walker.step(dt,a.to,a.pace,a.facing,ground,a.passes);}
        o.far=far;if(!o.car)show();
        if(!run)continue;
        const auto& p=o.walker.at();jobGlue->whereabouts(id,{p[0],p[2],p[1]});
        // Are they there? The one they went with says so, or the first of those who play; the others only when he does not.
        if(there||o.there||run->state()!=S::Running)continue;
        const bool arrived=goal?place&&std::hypot(to.x-p[0],to.z-p[1])<=double(round)+.5:o.walks.as=="route"&&o.way.over(t)&&!o.walker.moves();
        if(!arrived){o.thereAt=0;continue;}
        if(!o.thereAt)o.thereAt=now;
        const auto& all=run->convoy().active();const auto who=run->leader(id);const bool his=who?*who==self:mod::jobs::racing(run->mode())||all.empty()||*all.begin()==self;
        if(his||now>o.thereAt+3000){o.there=true;jobGlue->arrived(id);note(("PEOPLE "+id+" is there\n").c_str());}}}
// In every frame: how each stands now, and where they look.
void Runtime::peopleFrame(){
    if(!people||people->all.empty()||!people->bodies||!sampler||photoGuard.paused())return;
    auto& v=*people;if(mod::nowMs()>v.tickAt+500||mod::puppet::readLocalAnchor(*sampler).entity!=v.porter)return;
    const double t=double(mod::nowUs())/1e6,dt=v.frameAt>0?std::clamp(t-v.frameAt,.001,.25):0;v.frameAt=t;
    const auto me=anchorNow();const auto his=flyEditing?flycamView.at:std::array<double,3>{me.pose.position[0],me.pose.position[1],me.pose.position[2]+1.6};
    peopleWalk(dt);
    for(auto& [id,o]:v.all){
        const uint64_t e=v.bodies->shownEntity(o.key);if(!e||!o.measured)continue;
        if(!o.on.empty()&&!o.strolls)if(const auto* is=moversIs(o.on)){o.at=mod::motion::from(*is,o.rel);v.bodies->follow(o.key,o.at);}
        mod::acting::Look want;
        if(o.looks&&o.pose!=mod::personkinds::Pose::Lie){                                      // at him, else at whoever else is near
            std::optional<std::array<double,3>> who;double least=mod::acting::LookMetres;const auto see=[&](const std::array<double,3>& p){const double d=apart(p,{o.at.position[0],o.at.position[1],o.at.position[2]+1.6});if(d<least){least=d;who=p;}};
            see(his);if(!who)for(auto& s:othersShown)if(s.visible){const auto p=mod::puppet::fromState(s.render.state.position,s.render.state.yaw).position;see({p[0],p[1],p[2]+1.6});}
            if(o.fears&&v.with!=id)who=std::array<double,3>{(*o.fears)[0],(*o.fears)[1],(*o.fears)[2]+1.4};   // (their eyes are on what they are afraid of)
            if(who){mod::acting::V3 d{};for(size_t i=0;i<3;++i)d[i]=(*who)[i]-o.at.position[i];mod::acting::V3 in{};for(size_t r=0;r<3;++r)for(size_t i=0;i<3;++i)in[r]+=d[i]*double(o.at.rotation[3*r+i]);want=mod::acting::towards(o.eyes,in);}}
        o.look=mod::acting::follow(o.look,want,dt);const bool his=v.with==id;const double talks=his&&(v.view?!v.view->over&&mod::nowMs()>=v.view->talk.from()&&v.view->talk.speaks(mod::nowMs()):v.up)?1:0;o.talks+=(talks-o.talks)*(1-std::exp(-dt*3));
        auto look=o.look;if(his&&v.view&&v.view->nods&&v.view->over){const double u=1-(double(v.view->over)-double(mod::nowMs()))/double(mod::talkview::NodMs);if(u>0&&u<1)look.pitch-=.2*std::pow(std::sin(u*3.14159265358979),2);}   // a nod for his answer
        if(const double u=(double(mod::nowMs())-double(o.nodAt))/double(mod::talkview::NodMs);o.nodAt&&u<1)look.pitch-=.2*std::pow(std::sin(u*3.14159265358979),2);
        if(o.duck<=0)o.quiet=o.hush;
        o.duck=std::clamp(o.duck+(o.fears&&!o.car&&!his&&o.quiet==o.hush?dt:-dt)/.45,0.,1.);
        const bool walks=o.strolls&&!o.car;auto gait=walks?o.walker.gait():mod::acting::Gait{};gait.up=walks?o.up:0;gait.duck=o.car?0:o.duck;gait.quiet=o.quiet;const auto a=mod::acting::act(o.bones,o.car?o.sitting:o.pose,t,o.seed,look,o.talks,walks||gait.duck>0?&gait:nullptr);
        mod::enemypose::Snapshot s;s.entity=e;s.joints=uint16_t(mod::acting::Joints);s.hipsJoint=1;s.weight=1;for(size_t i=0;i<3;++i)s.hips[i]=a.hips[i]/o.ratio;for(unsigned j=1;j<mod::acting::Joints;++j)s.set(j,a.q[j]);
        characterPoseBoard().publish(e,s);
        if(o.entity&&mod::nowMs()>=o.eyesAt){o.eyesAt=mod::nowMs()+400;const auto at=mod::acting::place(o.bones,a);o.eyes=at.at[31];o.eyes[2]+=.08;o.height=at.at[31][2]+.25;}}
}
// For the tools: where they are in this game, and with whom.
std::string Runtime::peopleStatus() const {
    std::string s="[";if(people)for(auto& [id,o]:people->all){const auto* run=jobGlue?jobGlue->runner():nullptr;const auto who=run?run->leader(id):std::nullopt;char b[200];
        std::snprintf(b,sizeof b,"%s{\"id\":\"%s\",\"at\":[%.2f,%.2f,%.2f],\"shown\":%s,\"walks\":%s,\"up\":%.2f,\"duck\":%.2f,\"with\":%s}",s.size()>1?",":"",id.c_str(),o.at.position[0],o.at.position[1],o.at.position[2],people->bodies&&people->bodies->shownEntity(o.key)?"true":"false",o.strolls?"true":"false",o.up,o.duck,who?("\""+std::to_string(*who)+"\"").c_str():"null");s+=b;}
    return s+"]";}
// Somebody who goes along with players and was told so: there is no more to talk about until they are there, but they can be told to wait, or to come on.
bool Runtime::peopleComes(const std::string& id) const {
    const auto* run=jobGlue?jobGlue->runner():nullptr;if(!run||!people)return false;
    const auto i=people->all.find(id);return i!=people->all.end()&&i->second.walks.as=="along"&&run->setOut(id)&&!run->hasArrived(id);}
// What that one has to say now: somebody of a job while it runs, somebody of a home or the hub (places.h, whose name has the place's in front of it) at any time.
mod::personkinds::Talk Runtime::personSays(const std::string& id) const {
    const auto* run=jobGlue?jobGlue->runner():nullptr;if(flyEditing||!people)return {};
    if(id.find('/')==std::string::npos)return run&&run->state()==mod::jobs::State::Running?run->says(id):mod::personkinds::Talk{};
    const auto i=people->all.find(id);return i==people->all.end()?mod::personkinds::Talk{}:i->second.talk;}
// The list he is sent to by whoever he heard out (Talk::opens): with answers by the first of them.
void Runtime::personOpens(const std::string& id,unsigned answer,uint64_t now){
    if(favourAsk(id,answer,now))return;
    const auto i=people->all.find(id);if(i==people->all.end()||!finder)return;const int n=mod::personkinds::shelf(i->second.talk.opens);
    if(n<0||answer>1)return;
    finder->openAt(size_t(n),now);cardsAt=0;note(("PEOPLE "+id+" shows what there is: "+i->second.talk.opens+"\n").c_str());}
// To talk to one of them: near enough and he presses the key; then line by line in the game's own dialogue, and an answer when they ask for one.
void Runtime::peopleTalk(uint64_t now){
    auto& v=*people;const auto* run=jobGlue?jobGlue->runner():nullptr;v.near.clear();
    if(v.view){talkTick(now);return;}
    if(!v.with.empty()){
        const auto i=v.all.find(v.with);const auto end=[&]{v.with.clear();v.up=false;v.shownAt=now;};
        if(i==v.all.end()||!dialogReady()){end();return;}
        auto& o=i->second;const auto t=personSays(v.with);if(!t.any()||v.line>=t.lines.size()){end();return;}
        if(!v.up){                                                                              // the next line
            if(!dialogApi->free()){if(now>v.shownAt+4000)end();return;}
            mod::dialog::Request r;r.body=mod::debugmenu::wide(common::tongue::say(o.name))+u"\n\n"+mod::debugmenu::wide(t.lines[v.line]);const bool last=v.line+1>=t.lines.size();
            const auto say=[](const char* s){return mod::debugmenu::wide(common::tongue::say(s));};if(!last)r.rows={say("Go on")};else if(t.answers.empty())r.rows={say("Goodbye")};else for(auto& a:t.answers)r.rows.push_back(mod::debugmenu::wide(a));
            if(!dialogApi->open(r)){end();return;}
            v.up=true;v.shownAt=now;return;}
        const unsigned a=dialogApi->take();const bool last=v.line+1>=t.lines.size();
        if(a==mod::dialog::NoAnswer){if(now>v.shownAt+1500&&!dialogApi->showing())end();return;}
        if(a!=mod::dialog::Dismissed&&!last){++v.line;v.up=false;v.shownAt=now;return;}
        const unsigned given=a==mod::dialog::Dismissed?0:t.answers.empty()?0:a+1;
        if(last&&(t.answers.empty()||given)){v.last=v.with;v.answer=given;if(run)jobGlue->talked(v.with,given);personOpens(v.with,given,now);note(("PEOPLE "+v.with+" was heard out"+(given?", answer "+std::to_string(given):std::string())+"\n").c_str());}
        else note(("PEOPLE he walked away from "+v.with+"\n").c_str());
        end();return;}
    const auto me=anchorNow();if(!me.pose.available||!inWorldNow()||(localVehicle.riding&&localVehicle.at+1500>now)||beastSits()||wildHeld()||jobBack.left(now))return;
    // The nearest who has something to say. Whoever goes with him already is always near: they are asked only when he stands still or looks at them, and when nobody else is there.
    double least=1e9;for(auto& [id,o]:v.all)if(personSays(id).any()&&v.bodies&&v.bodies->shownEntity(o.key)){const double x=o.at.position[0]-me.pose.position[0],y=o.at.position[1]-me.pose.position[1],d=std::hypot(x,y);if(d>=mod::personkinds::TalkMetres||std::fabs(o.at.position[2]-me.pose.position[2])>=2.2)continue;
        const bool his=peopleComes(id)&&run->leader(id)==jobGlue->self();if(his&&o.trail.quick()>.35&&arenaCamera&&x*arenaAhead[0]+y*arenaAhead[1]<.35*d*std::hypot(arenaAhead[0],arenaAhead[1]))continue;
        const double rank=d+(his?100:0);if(rank<least){least=rank;v.near=id;}}
    if(!v.near.empty())dialogReady();                                                         // the first look at the game's dialogue takes a moment
    if(flyPad().buttons)v.padAt=now;
    const bool key=!chatTyping.load()&&((config.passengerKey&&ownKey(config.passengerKey))||(flyPad().buttons&0x8000));const bool pressed=key&&!v.key;v.key=key;
    if(pressed&&!v.near.empty()&&now>v.shownAt+600&&peopleComes(v.near)){const bool waits=run->leader(v.near)==jobGlue->self();jobGlue->lead(v.near,!waits);v.all[v.near].nodAt=now;v.shownAt=now;note(("PEOPLE "+v.near+(waits?" waits here\n":" comes along\n")).c_str());return;}
    if(pressed&&!v.near.empty()&&now>v.shownAt+600&&talkBegin(now))return;
    if(pressed&&!v.near.empty()&&now>v.shownAt+600&&dialogReady()&&dialogApi->free()){v.with=v.near;v.line=0;v.up=false;v.shownAt=now;note(("PEOPLE he talks to "+v.with+"\n").c_str());peopleTalk(now);}
}
// ---- With a camera of its own ----
bool Runtime::talkView() const {return people&&people->view.has_value();}
// What he presses now, a bit for each of talkview::Key.
uint32_t Runtime::talkKeys() const {
    using K=mod::talkview::Key;uint32_t m=0;const auto on=[&](K k,bool is){if(is)m|=1u<<unsigned(k);};if(chatTyping.load())return 0;
    uint8_t mouse=0;const auto pad=flyPad(&mouse);
    on(K::On,tapped(0x0d)||tapped(0x20)||(config.passengerKey&&tapped(common::ownkeys::physical(config.passengerKey)))||(mouse&1)||(pad.buttons&0x1000));
    on(K::Back,tapped(0x1b)||tapped(0x08)||(mouse&2)||(pad.buttons&0x2000));
    on(K::Up,tapped(0x26)||tapped(flyBoard.at('W'))||(pad.buttons&1)||pad.ly>16000);on(K::Down,tapped(0x28)||tapped(flyBoard.at('S'))||(pad.buttons&2)||pad.ly<-16000);
    for(unsigned i=0;i<3;++i)on(K(unsigned(K::First)+i),tapped(0x31+i)||tapped(0x61+i));
    return m;}
// False: not here, the game's own dialogue then.
bool Runtime::talkBegin(uint64_t now){
    auto& v=*people;const auto i=v.all.find(v.near);
    if(i==v.all.end()||!config.overlay||!mod::overlay::drawing()||flyEditing||tourAt||filmOn()||!flycamReady()||!flycamApis.stack.available()||(flycamCamera&&flycamCamera->held())||!i->second.measured)return false;
    const auto me=anchorNow();if(!me.pose.available)return false;
    auto t=personSays(v.near);if(!t.any())return false;
    if(auto& o=i->second;o.duck>0){auto gait=o.strolls?o.walker.gait():mod::acting::Gait{};gait.up=o.strolls?o.up:0;const auto at=mod::acting::place(o.bones,mod::acting::act(o.bones,o.pose,0,o.seed,{},0,&gait));o.eyes=at.at[31];o.eyes[2]+=.08;}   // they come up to talk
    const auto face=v.faceOf(i->second);const auto& p=me.pose.position;
    const auto free=[this](const std::array<double,3>& a,const std::array<double,3>& b){if(!flycamApis.cast)return true;const auto hits=flycamApis.cast(a,b);if(!hits)return true;const double n=apart(a,b);for(auto& h:*hits){const double d=apart(a,h);if(d>.15&&d<n-.02)return false;}return true;};
    std::optional<double> front;{using P=mod::personkinds::Pose;const auto& o=i->second;const bool sits=o.pose==P::Sit||o.pose==P::Ground||o.pose==P::Lie||o.pose==P::Kneel||o.pose==P::Lean;if(sits&&!(o.strolls&&o.up>.5))front=std::atan2(double(o.at.rotation[3]),double(o.at.rotation[4]));}   // whoever sits does not turn round to him
    const auto shot=mod::talkview::shot(face,{p[0],p[1],p[2]+1.62},face[2]-i->second.at.position[2],free,front);if(!shot){note("PEOPLE there is no room for a camera here\n");return false;}
    std::string why;flyBlood.reset();flyBloodAt=0;if(!flycamStart(std::nullopt,why)){note(("PEOPLE no camera for the talk: "+why+"\n").c_str());return false;}
    for(auto& l:t.lines)l=mod::signkinds::spoken(common::tongue::say(l),[this](const std::string& what){return finder?finder->board(what,mod::nowMs()):std::string();});for(auto& a:t.answers)a=common::tongue::say(a);
    sceneLock(now);
    v.view.emplace();auto& w=*v.view;w.talk=mod::talkview::Talk(t.lines,t.answers,now+mod::talkview::InMs*3/5);w.from=flycamView;w.shot=*shot;w.face=face;w.body=i->second.at.position;w.metres=apart(face,shot->at);w.at=now;w.who=i->second.name;
    v.with=v.near;v.near.clear();v.shownAt=now;cardsAt=0;note(("PEOPLE he talks to "+v.with+"\n").c_str());return true;}
void Runtime::talkTick(uint64_t now){
    auto& v=*people;auto& w=*v.view;const auto* run=jobGlue?jobGlue->runner():nullptr;const bool held=flycamCamera&&flycamCamera->held();
    const auto done=[&](const char* why){if(flycamCamera&&flycamCamera->held())flycamStop(why);v.view.reset();v.with.clear();v.shownAt=now;v.key=true;cardsAt=0;};
    if(w.over){if(!held||now>=w.over+mod::talkview::OutMs)done("the talk is over");return;}
    const bool runs=personSays(v.with).any();
    if(const char* why=!held?"the camera was taken":!runs?"the job is over":!v.all.count(v.with)?"nobody is there any more":flyHurt(now)?"he is being hurt":!inWorldNow()?"not in play":nullptr){note(("PEOPLE the talk with "+v.with+" ends: "+why+"\n").c_str());done(why);return;}
    const uint32_t keys=talkKeys(),fresh=keys&~w.held;w.held=keys;if(flyPad().buttons)v.padAt=now;else if(keys)v.padAt=0;
    if(!fresh)return;
    cardsAt=0;auto k=mod::talkview::Key::No;for(unsigned i=1;i<=unsigned(mod::talkview::Key::Third);++i)if(fresh>>i&1){k=mod::talkview::Key(i);break;}
    const auto e=w.talk.press(k,now);if(!e.over)return;
    w.over=now+(e.heard?mod::talkview::NodMs:0);w.nods=e.heard&&e.answer;
    if(!e.heard){note(("PEOPLE he walked away from "+v.with+"\n").c_str());return;}
    v.last=v.with;v.answer=e.answer;note(("PEOPLE "+v.with+" was heard out"+(e.answer?", answer "+std::to_string(e.answer):std::string())+"\n").c_str());if(run)jobGlue->talked(v.with,e.answer);personOpens(v.with,e.answer,now);}
// In every frame: from the game's view to the one beside him, and back.
void Runtime::talkCamera(uint64_t now){
    auto& v=*people;auto& w=*v.view;namespace tv=mod::talkview;
    auto shot=w.shot;std::array<double,3> face=w.face;if(const auto i=v.all.find(v.with);i!=v.all.end()){const auto& o=i->second;face=v.faceOf(o);for(size_t n=0;n<3;++n)face[n]=w.face[n]+(o.strolls?o.at.position[n]-w.body[n]:o.on.empty()?0:face[n]-w.face[n]);for(size_t n=0;n<3;++n)shot.at[n]+=face[n]-w.face[n];}   // on something that moves it goes along, and with whoever still takes the last step
    shot=tv::drift(shot,face,double(now-w.at));const double in=double(now-w.at)/double(tv::InMs),out=w.over&&now>w.over?double(now-w.over)/double(tv::OutMs):0;
    flycamView=out>0?mod::flycam::between(mod::flycam::between(w.from,shot,in),w.from,out):mod::flycam::between(w.from,shot,in);
    flycamLens(tv::lens(double(flycamAcross),out>0?std::min(in,1-out):in,w.metres));}
bool Runtime::talkPaint(mod::overlay::Scene& scene,std::string& key){
    if(!talkView())return false;
    auto& v=*people;auto& w=*v.view;const uint64_t now=mod::nowMs();scene.play=true;auto& s=scene.speech;s.on=!w.over;s.alone=true;
    s.who=w.who;s.text=w.talk.text();s.color=0xffb093ff;s.at=mod::overlay::clock()+(double(w.talk.from())-double(now))/1000;for(auto x:w.talk.when())s.when.push_back(float(x)/1000);
    const bool last=w.talk.lastLine();if(last)s.answers=w.talk.answers();s.chosen=int(w.talk.chosen());const bool pad=v.padAt&&now<v.padAt+15000;
    s.keys={{pad?"A":"Enter",!last?"Go on":s.answers.empty()?"Goodbye":"Answer"},{pad?"B":"Esc","Walk away"}};
    key+="+speech|"+std::to_string(s.on)+std::to_string(w.talk.line())+"|"+std::to_string(s.chosen)+std::to_string(!s.when.empty()&&s.when.back()==0)+(pad?"p":"k");return true;}
// Their names, what they call out, and what he may press.
bool Runtime::peoplePaint(mod::overlay::Scene& scene){
    if(!people||people->all.empty())return false;
    auto& v=*people;const bool pad=v.padAt&&mod::nowMs()<v.padAt+15000;const auto* run=jobGlue?jobGlue->runner():nullptr;const auto me=anchorNow();if(!me.pose.available||!v.with.empty())return false;
    const auto* goal=run?run->seeks():nullptr;bool any=false;
    for(auto& [id,o]:v.all){
        if(!v.bodies||!v.bodies->shownEntity(o.key))continue;
        const auto& at=o.at.position;const double d=std::hypot(at[0]-me.pose.position[0],at[1]-me.pose.position[1]);const bool wanted=goal&&goal->id==id;
        const bool comes=peopleComes(id),waits=comes&&run->waits(id);
        if(d>mod::personkinds::CallMetres||(o.talk.call.empty()&&!o.talk.any()&&d>5)||(comes&&!waits&&v.near!=id&&d<9))continue;   // (whoever walks beside him needs no name over their head)
        mod::overlay::Label l;l.at={at[0],at[1],at[2]+std::max(1.,o.height)+.12};l.text=o.name;l.sub=waits?std::string("Waits here"):run&&run->heardOut(id)?std::string():o.talk.call;l.color=wanted?0xffffe08b:0xffe8dfd6;l.icon=mod::icons::Message;if(!o.talk.any())l.icon=0;l.weight=v.near==id?2:wanted?1:0;scene.labels.push_back(std::move(l));any=true;}
    if(!v.near.empty()){scene.keys.push_back({pad?"Y":keyCap(config.passengerKey),!peopleComes(v.near)?"Talk":run->leader(v.near)==jobGlue->self()?"Wait here":"Come along"});any=true;}
    return any;}
void Runtime::peopleEnd(){if(people){if(people->view){if(flycamCamera&&flycamCamera->held())flycamStop("the job is over");people->view.reset();}if(people->bodies)people->bodies->clear();people->all.clear();people->with.clear();}}
}
