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
#include "motion.h"
#include "scenery.h"
#include <cmath>
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
namespace {
constexpr size_t AtOnce=24,KindsAtOnce=10;constexpr double SeenMetres=160,KeptMetres=185;   // so many of them, of so many looks, and so near
constexpr const char* InHand="in the hand";
double apart(const std::array<double,3>& a,const std::array<double,3>& b){return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);}
}
struct Runtime::People {
    struct One { uint64_t key=0;uint8_t body=0;mod::personkinds::Pose pose=mod::personkinds::Pose::Stand;bool looks=true,hand=false,made=false,measured=false;std::string name;mod::personkinds::Talk talk;
        mod::puppet::Transform at,place;double height=0;uint64_t groundAt=0,eyesAt=0;bool lifted=false;std::array<double,3> asked{};std::optional<double> ground;std::string on;mod::puppet::Transform rel;uint32_t seed=0;mod::acting::Bones bones=mod::acting::standard();float ratio=1;mod::acting::Look look;mod::acting::V3 eyes{0,.1,1.6};double talks=0;uint64_t entity=0,rate=0; };
    std::map<std::string,One> all;uint64_t nextKey=1;
    std::unique_ptr<mod::charbody::Bodies> bodies;bool tried=false;std::unique_ptr<mod::charpose::Poser> poser;
    uint64_t porter=0,skeleton=0,tickAt=0,notedAt=0;std::vector<std::string> names;double frameAt=0;std::string noted;
    std::string near,with;size_t line=0;bool up=false,key=false;uint64_t shownAt=0,padAt=0;std::string last;unsigned answer=0;   // whom he can talk to; whom he talks to, at which line, and whether it is on the screen
    std::set<std::string> called;
};
// Whom the job has, and the one in a builder's hand.
void Runtime::peopleWant(const mod::jobs::Job* job){
    auto& v=*people;std::set<std::string> there;
    const auto take=[&](const std::string& id,const std::string& person,const mod::jobs::Point& p,int lift,float yaw,const std::string& pose)->People::One*{
        const auto k=mod::personkinds::key(person);const auto* b=characters::findByKey(k.c_str());if(!b||!mod::jobs::characterKnown(person))return nullptr;
        there.insert(id);auto& o=v.all[id];if(!o.key){o.key=v.nextKey++;o.seed=uint32_t(o.key*7919+id.size()*131+(id.empty()?0:id.back()));}
        if(o.body!=b->id){o.body=b->id;o.measured=false;}
        o.pose=mod::personkinds::Pose(std::max(0,mod::personkinds::pose(pose)));o.place=mod::scenery::placed({p.x,p.z,p.y+lift*.1},yaw);o.lifted=lift!=0;return &o;};
    if(job)for(auto& o:job->objects)if(!o.person.empty())if(auto* x=take(o.id,o.person,o.spawn.at,o.lift,float(o.yaw),o.pose)){x->looks=o.looks;x->talk=o.talk;x->name=mod::jobs::callName(o);x->hand=false;}
    if(flyEditing&&editor&&editor->active()&&flyHand&&flyReturn==FlyReturn::No&&!flyHand->open()&&!flyWriting&&!editor->dragging()&&flyAim.found&&flyAim.thing.empty()&&mod::personkinds::is(flyHand->held()))
        if(auto* x=take(InHand,flyHand->held(),flyAim.at,0,float(mod::flyedit::Hand::facing(flyAim)),"")){x->looks=false;x->hand=true;x->talk={};}
    for(auto i=v.all.begin();i!=v.all.end();)if(there.count(i->first))++i;else i=v.all.erase(i);
    // On the ground as it is here, or on what moves: looked at again now and then, for what they stand on may come later than they do.
    const uint64_t now=mod::nowMs();for(auto& [id,o]:v.all){
        const auto& p=o.place.position;if(o.asked!=p){o.asked=p;o.groundAt=0;o.ground.reset();o.on.clear();}
        if(now>=o.groundAt){o.groundAt=now+(o.ground?2500:700);const auto g=groundUnder(p[0],p[1],p[2]);if(!o.lifted&&g.found&&std::fabs(g.z-p[2])<4&&o.on.empty())o.ground=double(g.z);
            if(o.on.empty()&&g.found){auto at=o.place;if(o.ground)at.position[2]=*o.ground;if(const auto piece=moversUnder(at.position);!piece.empty())if(const auto* is=moversIs(piece)){o.on=piece;o.rel=mod::motion::on(*is,at);}}}
        o.at=o.place;if(o.ground)o.at.position[2]=*o.ground;
        if(!o.on.empty()){if(const auto* is=moversIs(o.on))o.at=mod::motion::from(*is,o.rel);else o.on.clear();}}}
void Runtime::tickPeople(uint64_t now){
    if(!sampler)return;
    if(!people){people=std::make_shared<People>();animHookUp();}                              // the hook goes in at the start, never in the middle of a game
    auto& v=*people;const mod::jobs::Job* job=nullptr;using S=mod::jobs::State;
    if(editor&&editor->active())job=&editor->draft();else if(jobGlue&&jobGlue->runner()){const auto st=jobGlue->runner()->state();if(st!=S::Finished&&st!=S::Failed&&st!=S::Abandoned)job=&jobGlue->runner()->job();}
    const bool some=(job&&mod::jobs::peopleOf(*job))||(flyEditing&&flyHand&&mod::personkinds::is(flyHand->held()));
    if(!some&&v.all.empty()&&(!v.bodies||!v.bodies->size()))return;
    peopleWant(some?job:nullptr);peopleTalk(now);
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
    const auto from=flyEditing?flycamView.at:anchor.pose.position;std::vector<std::pair<double,People::One*>> l;for(auto& [id,o]:v.all){const double d=apart(o.at.position,from);if(d<=(o.made?KeptMetres:SeenMetres)||o.hand)l.push_back({o.hand?0:d,&o});}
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
// In every frame: how each stands now, and where they look.
void Runtime::peopleFrame(){
    if(!people||people->all.empty()||!people->bodies||!sampler||photoGuard.paused())return;
    auto& v=*people;if(mod::nowMs()>v.tickAt+500||mod::puppet::readLocalAnchor(*sampler).entity!=v.porter)return;
    const double t=double(mod::nowUs())/1e6,dt=v.frameAt>0?std::clamp(t-v.frameAt,.001,.25):0;v.frameAt=t;
    const auto me=anchorNow();const auto his=flyEditing?flycamView.at:std::array<double,3>{me.pose.position[0],me.pose.position[1],me.pose.position[2]+1.6};
    for(auto& [id,o]:v.all){
        const uint64_t e=v.bodies->shownEntity(o.key);if(!e||!o.measured)continue;
        if(!o.on.empty())if(const auto* is=moversIs(o.on)){o.at=mod::motion::from(*is,o.rel);v.bodies->follow(o.key,o.at);}
        mod::acting::Look want;
        if(o.looks&&o.pose!=mod::personkinds::Pose::Lie){                                      // at him, else at whoever else is near
            std::optional<std::array<double,3>> who;double least=mod::acting::LookMetres;const auto see=[&](const std::array<double,3>& p){const double d=apart(p,{o.at.position[0],o.at.position[1],o.at.position[2]+1.6});if(d<least){least=d;who=p;}};
            see(his);if(!who)for(auto& s:othersShown)if(s.visible){const auto p=mod::puppet::fromState(s.render.state.position,s.render.state.yaw).position;see({p[0],p[1],p[2]+1.6});}
            if(who){mod::acting::V3 d{};for(size_t i=0;i<3;++i)d[i]=(*who)[i]-o.at.position[i];mod::acting::V3 in{};for(size_t r=0;r<3;++r)for(size_t i=0;i<3;++i)in[r]+=d[i]*double(o.at.rotation[3*r+i]);want=mod::acting::towards(o.eyes,in);}}
        o.look=mod::acting::follow(o.look,want,dt);const double talks=v.with==id&&v.up?1:0;o.talks+=(talks-o.talks)*(1-std::exp(-dt*3));
        const auto a=mod::acting::act(o.bones,o.pose,t,o.seed,o.look,o.talks);
        mod::enemypose::Snapshot s;s.entity=e;s.joints=uint16_t(mod::acting::Joints);s.hipsJoint=1;s.weight=1;for(size_t i=0;i<3;++i)s.hips[i]=a.hips[i]/o.ratio;for(unsigned j=1;j<mod::acting::Joints;++j)s.set(j,a.q[j]);
        characterPoseBoard().publish(e,s);
        if(o.entity&&mod::nowMs()>=o.eyesAt){o.eyesAt=mod::nowMs()+400;const auto at=mod::acting::place(o.bones,a);o.eyes=at.at[31];o.eyes[2]+=.08;o.height=at.at[31][2]+.25;}}
}
// To talk to one of them: near enough and he presses the key; then line by line in the game's own dialogue, and an answer when they ask for one.
void Runtime::peopleTalk(uint64_t now){
    auto& v=*people;const auto* run=jobGlue?jobGlue->runner():nullptr;const bool runs=run&&run->state()==mod::jobs::State::Running&&!flyEditing;v.near.clear();
    if(!v.with.empty()){
        const auto i=v.all.find(v.with);const auto end=[&]{v.with.clear();v.up=false;v.shownAt=now;};
        if(!runs||i==v.all.end()||!dialogReady()){end();return;}
        auto& o=i->second;const auto& t=o.talk;
        if(!v.up){                                                                              // the next line
            if(!dialogApi->free()){if(now>v.shownAt+4000)end();return;}
            mod::dialog::Request r;r.body=mod::debugmenu::wide(o.name)+u"\n\n"+mod::debugmenu::wide(t.lines[v.line]);const bool last=v.line+1>=t.lines.size();
            if(!last)r.rows={u"Go on"};else if(t.answers.empty())r.rows={u"Goodbye"};else for(auto& a:t.answers)r.rows.push_back(mod::debugmenu::wide(a));
            if(!dialogApi->open(r)){end();return;}
            v.up=true;v.shownAt=now;return;}
        const unsigned a=dialogApi->take();const bool last=v.line+1>=t.lines.size();
        if(a==mod::dialog::NoAnswer){if(now>v.shownAt+1500&&!dialogApi->showing())end();return;}
        if(a!=mod::dialog::Dismissed&&!last){++v.line;v.up=false;v.shownAt=now;return;}
        const unsigned given=a==mod::dialog::Dismissed?0:t.answers.empty()?0:a+1;
        if(last&&(t.answers.empty()||given)){v.last=v.with;v.answer=given;jobGlue->talked(v.with,given);note(("PEOPLE "+v.with+" was heard out"+(given?", answer "+std::to_string(given):std::string())+"\n").c_str());}
        else note(("PEOPLE he walked away from "+v.with+"\n").c_str());
        end();return;}
    const auto me=anchorNow();if(!runs||!me.pose.available||!inWorldNow()||(localVehicle.riding&&localVehicle.at+1500>now)||beastSits()||wildHeld()||jobBack.left(now))return;
    double least=mod::personkinds::TalkMetres;for(auto& [id,o]:v.all)if(o.talk.any()&&v.bodies&&v.bodies->shownEntity(o.key)){const double d=std::hypot(o.at.position[0]-me.pose.position[0],o.at.position[1]-me.pose.position[1]);if(d<least&&std::fabs(o.at.position[2]-me.pose.position[2])<2.2){least=d;v.near=id;}}
    if(!v.near.empty())dialogReady();                                                         // the first look at the game's dialogue takes a moment
    if(flyPad().buttons)v.padAt=now;
    const bool key=!chatTyping.load()&&((config.passengerKey&&rawKeyDown(config.passengerKey))||(flyPad().buttons&0x8000));const bool pressed=key&&!v.key;v.key=key;
    if(pressed&&!v.near.empty()&&now>v.shownAt+600&&dialogReady()&&dialogApi->free()){v.with=v.near;v.line=0;v.up=false;v.shownAt=now;note(("PEOPLE he talks to "+v.with+"\n").c_str());peopleTalk(now);}
}
// Their names, what they call out, and what he may press.
bool Runtime::peoplePaint(mod::overlay::Scene& scene){
    if(!people||people->all.empty())return false;
    auto& v=*people;const bool pad=v.padAt&&mod::nowMs()<v.padAt+15000;const auto* run=jobGlue?jobGlue->runner():nullptr;const auto me=anchorNow();if(!run||!me.pose.available||!v.with.empty())return false;
    const auto goal=run->target();bool any=false;
    for(auto& [id,o]:v.all){
        if(!v.bodies||!v.bodies->shownEntity(o.key))continue;
        const auto& at=o.at.position;const double d=std::hypot(at[0]-me.pose.position[0],at[1]-me.pose.position[1]);const bool wanted=goal&&std::hypot(goal->second.x-at[0],goal->second.z-at[1])<.5;
        if(d>mod::personkinds::CallMetres||(o.talk.call.empty()&&!o.talk.any()&&d>5))continue;
        mod::overlay::Label l;l.at={at[0],at[1],at[2]+std::max(1.,o.height)+.12};l.text=o.name;l.sub=run->heardOut(id)?std::string():o.talk.call;l.color=wanted?0xffffe08b:0xffe8dfd6;l.icon=mod::icons::Message;if(!o.talk.any())l.icon=0;l.weight=v.near==id?2:wanted?1:0;scene.labels.push_back(std::move(l));any=true;}
    if(!v.near.empty()){scene.keys.push_back({pad?"Y":keyName(config.passengerKey),"Talk"});any=true;}
    return any;}
void Runtime::peopleEnd(){if(people){if(people->bodies)people->bodies->clear();people->all.clear();people->with.clear();}}
}
