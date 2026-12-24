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
#include "talkview.h"
#include "../common/tongue.h"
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
    // A talk with a camera of its own: where that stands, and since when it goes there and back.
    struct View { mod::talkview::Talk talk;mod::flycam::View from,shot;std::array<double,3> face{};double metres=2;uint64_t at=0,over=0;bool nods=false;uint32_t held=~0u;std::string who; };
    std::optional<View> view;bool locked=false;uint64_t unlockBy=0,quietFrom=0;   // the game's controls, until nothing is held down any more
    std::array<double,3> faceOf(const One& o) const {std::array<double,3> p=o.at.position;for(size_t r=0;r<3;++r)for(size_t i=0;i<3;++i)p[i]+=o.eyes[r]*double(o.at.rotation[3*r+i]);return p;}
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
    talkingNow.store(people&&(people->view||people->locked),std::memory_order_relaxed);
    if(people&&people->locked&&!people->view){auto& v=*people;if(talkKeys())v.quietFrom=now;if(now>=v.quietFrom+250||now>=v.unlockBy){if(flyLock.give)flyLock.give();v.locked=false;}}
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
        o.look=mod::acting::follow(o.look,want,dt);const bool his=v.with==id;const double talks=his&&(v.view?!v.view->over&&mod::nowMs()>=v.view->talk.from()&&v.view->talk.speaks(mod::nowMs()):v.up)?1:0;o.talks+=(talks-o.talks)*(1-std::exp(-dt*3));
        auto look=o.look;if(his&&v.view&&v.view->nods&&v.view->over){const double u=1-(double(v.view->over)-double(mod::nowMs()))/double(mod::talkview::NodMs);if(u>0&&u<1)look.pitch-=.2*std::pow(std::sin(u*3.14159265358979),2);}   // a nod for his answer
        const auto a=mod::acting::act(o.bones,o.pose,t,o.seed,look,o.talks);
        mod::enemypose::Snapshot s;s.entity=e;s.joints=uint16_t(mod::acting::Joints);s.hipsJoint=1;s.weight=1;for(size_t i=0;i<3;++i)s.hips[i]=a.hips[i]/o.ratio;for(unsigned j=1;j<mod::acting::Joints;++j)s.set(j,a.q[j]);
        characterPoseBoard().publish(e,s);
        if(o.entity&&mod::nowMs()>=o.eyesAt){o.eyesAt=mod::nowMs()+400;const auto at=mod::acting::place(o.bones,a);o.eyes=at.at[31];o.eyes[2]+=.08;o.height=at.at[31][2]+.25;}}
}
// To talk to one of them: near enough and he presses the key; then line by line in the game's own dialogue, and an answer when they ask for one.
void Runtime::peopleTalk(uint64_t now){
    auto& v=*people;const auto* run=jobGlue?jobGlue->runner():nullptr;const bool runs=run&&run->state()==mod::jobs::State::Running&&!flyEditing;v.near.clear();
    if(v.view){talkTick(now);return;}
    if(!v.with.empty()){
        const auto i=v.all.find(v.with);const auto end=[&]{v.with.clear();v.up=false;v.shownAt=now;};
        if(!runs||i==v.all.end()||!dialogReady()){end();return;}
        auto& o=i->second;const auto t=run->says(v.with);if(!t.any()||v.line>=t.lines.size()){end();return;}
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
        if(last&&(t.answers.empty()||given)){v.last=v.with;v.answer=given;jobGlue->talked(v.with,given);note(("PEOPLE "+v.with+" was heard out"+(given?", answer "+std::to_string(given):std::string())+"\n").c_str());}
        else note(("PEOPLE he walked away from "+v.with+"\n").c_str());
        end();return;}
    const auto me=anchorNow();if(!runs||!me.pose.available||!inWorldNow()||(localVehicle.riding&&localVehicle.at+1500>now)||beastSits()||wildHeld()||jobBack.left(now))return;
    double least=mod::personkinds::TalkMetres;for(auto& [id,o]:v.all)if(run->says(id).any()&&v.bodies&&v.bodies->shownEntity(o.key)){const double d=std::hypot(o.at.position[0]-me.pose.position[0],o.at.position[1]-me.pose.position[1]);if(d<least&&std::fabs(o.at.position[2]-me.pose.position[2])<2.2){least=d;v.near=id;}}
    if(!v.near.empty())dialogReady();                                                         // the first look at the game's dialogue takes a moment
    if(flyPad().buttons)v.padAt=now;
    const bool key=!chatTyping.load()&&((config.passengerKey&&rawKeyDown(config.passengerKey))||(flyPad().buttons&0x8000));const bool pressed=key&&!v.key;v.key=key;
    if(pressed&&!v.near.empty()&&now>v.shownAt+600&&talkBegin(now))return;
    if(pressed&&!v.near.empty()&&now>v.shownAt+600&&dialogReady()&&dialogApi->free()){v.with=v.near;v.line=0;v.up=false;v.shownAt=now;note(("PEOPLE he talks to "+v.with+"\n").c_str());peopleTalk(now);}
}
// ---- With a camera of its own ----
bool Runtime::talkView() const {return people&&people->view.has_value();}
// What he presses now, a bit for each of talkview::Key.
uint32_t Runtime::talkKeys() const {
    using K=mod::talkview::Key;uint32_t m=0;const auto on=[&](K k,bool is){if(is)m|=1u<<unsigned(k);};if(chatTyping.load())return 0;
    uint8_t mouse=0;const auto pad=flyPad(&mouse);
    on(K::On,rawKeyDown(0x0d)||rawKeyDown(0x20)||(config.passengerKey&&rawKeyDown(config.passengerKey))||(mouse&1)||(pad.buttons&0x1000));
    on(K::Back,rawKeyDown(0x1b)||rawKeyDown(0x08)||(mouse&2)||(pad.buttons&0x2000));
    on(K::Up,rawKeyDown(0x26)||rawKeyDown(flyBoard.at('W'))||(pad.buttons&1)||pad.ly>16000);on(K::Down,rawKeyDown(0x28)||rawKeyDown(flyBoard.at('S'))||(pad.buttons&2)||pad.ly<-16000);
    for(unsigned i=0;i<3;++i)on(K(unsigned(K::First)+i),rawKeyDown(0x31+i)||rawKeyDown(0x61+i));
    return m;}
// False: not here, the game's own dialogue then.
bool Runtime::talkBegin(uint64_t now){
    auto& v=*people;const auto i=v.all.find(v.near);const auto* run=jobGlue?jobGlue->runner():nullptr;
    if(i==v.all.end()||!run||!config.overlay||!mod::overlay::drawing()||flyEditing||tourAt||!flycamReady()||!flycamApis.stack.available()||(flycamCamera&&flycamCamera->held())||!i->second.measured)return false;
    const auto me=anchorNow();if(!me.pose.available)return false;
    auto t=run->says(v.near);if(!t.any())return false;
    const auto face=v.faceOf(i->second);const auto& p=me.pose.position;
    const auto free=[this](const std::array<double,3>& a,const std::array<double,3>& b){if(!flycamApis.cast)return true;const auto hits=flycamApis.cast(a,b);if(!hits)return true;const double n=apart(a,b);for(auto& h:*hits){const double d=apart(a,h);if(d>.15&&d<n-.02)return false;}return true;};
    const auto shot=mod::talkview::shot(face,{p[0],p[1],p[2]+1.62},face[2]-i->second.at.position[2],free);if(!shot){note("PEOPLE there is no room for a camera here\n");return false;}
    std::string why;flyBlood.reset();flyBloodAt=0;if(!flycamStart(std::nullopt,why)){note(("PEOPLE no camera for the talk: "+why+"\n").c_str());return false;}
    for(auto& l:t.lines)l=common::tongue::say(l);for(auto& a:t.answers)a=common::tongue::say(a);
    if(!flyLock.take&&sampler)flyLock=mod::dialog::nativeLock(*sampler,0x4d464c59);
    if(!v.locked)v.locked=flyLock.take&&flyLock.take();
    v.view.emplace();auto& w=*v.view;w.talk=mod::talkview::Talk(t.lines,t.answers,now+mod::talkview::InMs*3/5);w.from=flycamView;w.shot=*shot;w.face=face;w.metres=apart(face,shot->at);w.at=now;w.who=i->second.name;
    v.with=v.near;v.near.clear();v.shownAt=now;cardsAt=0;note(("PEOPLE he talks to "+v.with+"\n").c_str());return true;}
void Runtime::talkTick(uint64_t now){
    auto& v=*people;auto& w=*v.view;const auto* run=jobGlue?jobGlue->runner():nullptr;const bool held=flycamCamera&&flycamCamera->held();
    const auto done=[&](const char* why){if(flycamCamera&&flycamCamera->held())flycamStop(why);v.view.reset();v.with.clear();v.shownAt=now;v.key=true;cardsAt=0;v.unlockBy=now+4000;v.quietFrom=now;};
    if(w.over){if(!held||now>=w.over+mod::talkview::OutMs)done("the talk is over");return;}
    const bool runs=run&&run->state()==mod::jobs::State::Running&&!flyEditing;
    if(const char* why=!held?"the camera was taken":!runs?"the job is over":!v.all.count(v.with)?"nobody is there any more":flyHurt(now)?"he is being hurt":!inWorldNow()?"not in play":nullptr){note(("PEOPLE the talk with "+v.with+" ends: "+why+"\n").c_str());done(why);return;}
    const uint32_t keys=talkKeys(),fresh=keys&~w.held;w.held=keys;if(flyPad().buttons)v.padAt=now;else if(keys)v.padAt=0;
    if(!fresh)return;
    cardsAt=0;auto k=mod::talkview::Key::No;for(unsigned i=1;i<=unsigned(mod::talkview::Key::Third);++i)if(fresh>>i&1){k=mod::talkview::Key(i);break;}
    const auto e=w.talk.press(k,now);if(!e.over)return;
    w.over=now+(e.heard?mod::talkview::NodMs:0);w.nods=e.heard&&e.answer;
    if(!e.heard){note(("PEOPLE he walked away from "+v.with+"\n").c_str());return;}
    v.last=v.with;v.answer=e.answer;note(("PEOPLE "+v.with+" was heard out"+(e.answer?", answer "+std::to_string(e.answer):std::string())+"\n").c_str());jobGlue->talked(v.with,e.answer);}
// In every frame: from the game's view to the one beside him, and back.
void Runtime::talkCamera(uint64_t now){
    auto& v=*people;auto& w=*v.view;namespace tv=mod::talkview;
    auto shot=w.shot;std::array<double,3> face=w.face;if(const auto i=v.all.find(v.with);i!=v.all.end()){face=v.faceOf(i->second);for(size_t n=0;n<3;++n)face[n]=w.face[n]+(i->second.on.empty()?0:face[n]-w.face[n]);for(size_t n=0;n<3;++n)shot.at[n]+=face[n]-w.face[n];}   // on something that moves it goes along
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
    auto& v=*people;const bool pad=v.padAt&&mod::nowMs()<v.padAt+15000;const auto* run=jobGlue?jobGlue->runner():nullptr;const auto me=anchorNow();if(!run||!me.pose.available||!v.with.empty())return false;
    const auto goal=run->target();bool any=false;
    for(auto& [id,o]:v.all){
        if(!v.bodies||!v.bodies->shownEntity(o.key))continue;
        const auto& at=o.at.position;const double d=std::hypot(at[0]-me.pose.position[0],at[1]-me.pose.position[1]);const bool wanted=goal&&std::hypot(goal->second.x-at[0],goal->second.z-at[1])<.5;
        if(d>mod::personkinds::CallMetres||(o.talk.call.empty()&&!o.talk.any()&&d>5))continue;
        mod::overlay::Label l;l.at={at[0],at[1],at[2]+std::max(1.,o.height)+.12};l.text=o.name;l.sub=run->heardOut(id)?std::string():o.talk.call;l.color=wanted?0xffffe08b:0xffe8dfd6;l.icon=mod::icons::Message;if(!o.talk.any())l.icon=0;l.weight=v.near==id?2:wanted?1:0;scene.labels.push_back(std::move(l));any=true;}
    if(!v.near.empty()){scene.keys.push_back({pad?"Y":keyName(config.passengerKey),"Talk"});any=true;}
    return any;}
void Runtime::peopleEnd(){if(people){if(people->view){if(flycamCamera&&flycamCamera->held())flycamStop("the job is over");people->view.reset();people->unlockBy=mod::nowMs()+4000;}if(people->bodies)people->bodies->clear();people->all.clear();people->with.clear();}}
}
