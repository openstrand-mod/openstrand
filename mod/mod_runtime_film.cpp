// What a camera of the job shows (film.h, docs/design/film.md): the picture goes dark, is the camera's for some seconds, and the game's again. Told by a trigger, the opening of a job, or
// whoever builds one and wants to see it. The camera is the one of the flights (flycam.h); while he builds it is there already.
#include "runtime.h"
#include "runtime_headers.h"
#include "film.h"
#include "tour.h"
#include "../common/tongue.h"
#include <cmath>
#include <deque>
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::Film {
    struct Ask { std::vector<mod::film::Shot> shots;std::string why,title,sub;bool builds=false,hero=false;uint64_t by=0; };   // by: too late after that; hero: whoever finished the job, with how it went over the picture
    std::deque<Ask> asks;std::optional<Ask> now;mod::film::Reel reel;
    mod::jobs::State was=mod::jobs::State::Idle;uint64_t heroAt=0;
    bool camera=false,key=true;mod::flycam::View back;std::array<float,7> lens{};uint64_t textOf=0;size_t shot=~size_t(0);   // back, lens: the builder's own view and glass
};
bool Runtime::filmOn() const {return film&&film->now.has_value();}
void Runtime::filmAsk(const mod::jobs::Job& job,const std::vector<std::string>& ids,const std::string& why,bool builds){
    if(!film)film=std::make_shared<Film>();
    Film::Ask a;a.why=why;a.builds=builds;a.by=mod::nowMs()+8000;
    for(auto& id:ids)for(auto& o:job.objects)if(o.id==id&&o.camera){auto s=o.shot;s.text=common::tongue::say(s.text);a.shots.push_back(mod::film::shotOf({o.spawn.at.x,o.spawn.at.z,o.spawn.at.y},double(o.yaw),double(o.tilt),s));}
    if(why=="opening"){a.title=job.name;a.sub=mod::tour::facts(job,jobGlue&&jobGlue->runner()?jobGlue->runner()->mode():mod::jobs::Mode::Coop);a.by=mod::nowMs()+2000;}
    if(a.shots.empty()||film->asks.size()>=8)return;
    if(builds){film->asks.clear();if(film->now)film->reel.skip(mod::nowMs());}
    film->asks.push_back(std::move(a));}
void Runtime::tickFilm(uint64_t now){
    if(jobGlue)if(const auto ids=jobGlue->takeShots();!ids.empty()&&jobGlue->runner()&&config.overlay)filmAsk(jobGlue->runner()->job(),ids,"told");
    if(!film){if(!jobGlue||!jobGlue->runner())return;film=std::make_shared<Film>();}
    auto& f=*film;using I=mod::film::Reel::Is;const auto* run=jobGlue?jobGlue->runner():nullptr;
    // He has finished a job: a moment later he is seen from before him.
    if(const auto st=run?run->state():mod::jobs::State::Idle;st!=f.was){f.heroAt=st==mod::jobs::State::Finished&&f.was==mod::jobs::State::Running&&config.jobTour&&config.overlay&&!editorDry?now+1100:0;f.was=st;}
    if(f.heroAt&&now>=f.heroAt){f.heroAt=0;const auto me=anchorNow();if(me.pose.available&&flycamReady()){
        const auto& r=me.pose.rotation;const auto free=[this](const mod::flycam::Vec3& a,const mod::flycam::Vec3& b){if(!flycamApis.cast)return true;const auto hits=flycamApis.cast(a,b);return !hits||!mod::flycam::nearest(*hits,a,b);};
        const bool low=(cache.local.flags&ds::Crouch)||(passengerReady()&&passengerApi.still.rests&&passengerApi.still.rests(me.entity).has_value());
        if(const auto s=mod::film::hero(me.pose.position,std::atan2(double(r[3]),double(r[4])),free,low)){Film::Ask a;a.shots={*s};a.why="the end";a.hero=true;a.by=now+1500;f.asks.push_back(std::move(a));}}}
    const auto give=[&](const char* why){if(!f.camera)return;f.camera=false;
        if(f.now&&f.now->builds){flycamView=f.back;mod::flycam::Lens l;l.across=f.lens[0];l.nearFuzzy=f.lens[1];l.nearSharp=f.lens[2];l.farFuzzy=f.lens[3];l.farSharp=f.lens[4];l.softNear=f.lens[5];l.softFar=f.lens[6];flycamLens(l);if(flyHand)flyHand->stop();}
        else if(flycamCamera&&flycamCamera->held())flycamStop(why);};
    if(f.now){
        const bool any=anyKey(),press=any&&!f.key;f.key=any;const bool held=flycamCamera&&flycamCamera->held();
        const bool ended=f.now->builds?!flyEditing||!editor:f.now->why=="opening"?!run||run->state()!=mod::jobs::State::Ready||jobGlue->goAt():f.now->hero?!run||run->state()!=mod::jobs::State::Finished:!run||run->state()!=mod::jobs::State::Running;
        if(press||ended||(!f.now->builds&&flyHurt(now)))f.reel.skip(now);
        const auto n=f.reel.at(now);
        if(n.is==I::Shows&&!f.camera){
            std::string why;
            if(f.now->builds){f.back=flycamView;f.lens={flycamOwn};if(sampler&&held){sampler->read(flycamCamera->camera()+mod::flycam::CameraFov,&f.lens[0],4);sampler->read(flycamCamera->camera()+mod::flycam::CameraNearFuzzy,&f.lens[1],24);}f.camera=held;}
            else{flyBlood.reset();flyBloodAt=0;f.camera=flycamStart(mod::film::view(f.reel.shots()[n.shot],n.u),why);}
            if(!f.camera){note(("FILM not shown: "+(why.empty()?std::string("no camera"):why)+"\n").c_str());f.now.reset();cardsAt=0;return;}}
        else if(n.is==I::Shows&&f.camera&&!held){note("FILM the camera was taken\n");f.camera=false;f.now.reset();cardsAt=0;return;}
        if(n.is==I::Coming||n.is==I::Over)give("the film is over");
        if(n.is==I::Over){note(("FILM over after "+std::to_string(now-f.reel.from())+" ms\n").c_str());f.now.reset();cardsAt=0;}
        return;}
    if(f.asks.empty())return;
    auto& a=f.asks.front();const auto me=anchorNow();const auto drop=[&](const std::string& why){note(("FILM not shown ("+a.why+"): "+why+"\n").c_str());f.asks.pop_front();};
    if(now>a.by){drop("too late");return;}
    if(!config.overlay||!mod::overlay::drawing()){drop("the overlay does not draw");return;}
    if(a.builds?!flyEditing||flyReturn!=FlyReturn::No:flyEditing||flyWanted){if(!a.builds)drop("he builds");return;}
    if(!a.builds){
        if(talkView()||tourAt||(finder&&finder->shown())||!inWorldNow()||inEvent||(flycamCamera&&flycamCamera->held())||!me.pose.available)return;   // in a moment
        if((localVehicle.riding&&localVehicle.at+1500>now)||(cache.local.flags&ds::Vehicle)||beastSits()||wildHeld()||jobBack.left(now)){drop("he drives, or is held");return;}
        const auto& p=me.pose.position;const auto& q=a.shots.front().at.at;if(std::hypot(p[0]-q[0],p[1]-q[1])>mod::film::ReachMetres){drop("too far away");return;}}
    if(!flycamReady())return;
    // What each looks at, and how much room it has the way it goes.
    if(!a.hero)for(auto& s:a.shots)if(flycamApis.cast){
        const auto look=mod::flycam::aim(flycamApis.cast,s.at,mod::film::FocusMax);s.focus=look.found?look.distance:mod::film::FocusNone;
        const auto way=mod::film::heads(s);const double m=mod::film::far(s)+1;if(way[0]||way[1]||way[2]){const mod::flycam::Vec3 to{s.at.at[0]+way[0]*m,s.at.at[1]+way[1]*m,s.at.at[2]+way[2]*m};
            if(const auto hits=flycamApis.cast(s.at.at,to))if(const auto h=mod::flycam::nearest(*hits,s.at.at,to))s.room=std::hypot((*h)[0]-s.at.at[0],(*h)[1]-s.at.at[1],(*h)[2]-s.at.at[2]);}}
    f.now=std::move(a);f.asks.pop_front();f.reel=mod::film::Reel(f.now->shots,now);f.key=true;f.shot=~size_t(0);cardsAt=0;if(!f.now->builds)sceneLock(now);
    note(("FILM "+f.now->why+": "+std::to_string(f.now->shots.size())+" camera(s), "+std::to_string((f.reel.end()-f.reel.cut())/1000)+" s\n").c_str());}
bool Runtime::filmFrame(uint64_t now){
    if(!filmOn()||!film->camera||!flycamCamera||!flycamCamera->held())return false;
    const auto n=film->reel.at(now);if(n.is!=mod::film::Reel::Is::Shows)return true;                 // the last picture stays until it is dark
    if(flycamInput.poll)(void)flycamInput.poll();
    const auto& s=film->reel.shots()[n.shot];flycamView=mod::film::view(s,n.u);if(const auto t=mod::flycam::transform(flycamView))flycamCamera->write(*t);
    mod::flycam::Lens l;l.across=float(s.across>0?s.across:double(flycamOwn));l.nearSharp=.1f;l.farSharp=float(s.focus*3+60);l.farFuzzy=l.farSharp+400;
    if(s.across>0&&s.across<40){l.nearSharp=float(s.focus*.35);l.farSharp=float(s.focus*1.8+8);l.farFuzzy=l.farSharp+float(s.focus*3);l.softNear=.5f;l.softFar=.8f;}   // a long one is only sharp about what it looks at
    flycamLens(l);return true;}
bool Runtime::filmPaint(mod::overlay::Scene& scene,std::string& key){
    if(!filmOn())return false;
    auto& f=*film;const uint64_t now=mod::nowMs();const double zero=mod::overlay::clock()-double(now)/1000;const auto at=[&](uint64_t t){return zero+double(t)/1000;};
    auto& o=scene.film;o.on=true;o.through=f.now->hero;o.from=at(f.reel.from());o.cut=at(f.reel.cut());o.end=at(f.reel.end());const auto n=f.reel.at(now);
    uint64_t t=f.reel.cut();for(size_t i=0;i<n.shot&&i<f.reel.shots().size();++i)t+=uint64_t(f.reel.shots()[i].seconds*1000);
    if(n.shot<f.reel.shots().size()){const auto& s=f.reel.shots()[n.shot];o.text=s.text;o.textAt=at(t);o.textTo=at(std::min(f.reel.end(),t+uint64_t(s.seconds*1000)));}
    if(!n.shot){o.title=f.now->title;o.sub=f.now->sub;}
    o.keys={{flyPadUsed||(people&&flyPad().buttons)?"B":"Esc","Skip"}};scene.play|=!f.now->builds;
    key+="+film|"+std::to_string(n.shot)+"|"+std::to_string(int(n.is))+"|"+std::to_string(f.reel.end());return true;}
// ---- The game's controls while somebody speaks to him or a camera shows something: locked, and given back once nothing is held down any more ----
void Runtime::sceneLock(uint64_t){if(!sceneKeys.take&&sampler)sceneKeys=mod::dialog::nativeLock(*sampler,0x4d53434e);if(!sceneLocked)sceneLocked=sceneKeys.take&&sceneKeys.take();}   // 'MSCN': its own, so that nobody else's end gives his keys back
void Runtime::tickSceneLock(uint64_t now){
    const bool on=talkView()||(filmOn()&&!film->now->builds)||partyBlind>now;talkingNow.store(on||sceneLocked,std::memory_order_relaxed);
    if(on||talkKeys())sceneQuietFrom=now;
    if(on)sceneUnlockBy=now+4000;
    if(sceneLocked&&!on&&(now>=sceneQuietFrom+250||now>=sceneUnlockBy)){if(sceneKeys.give)sceneKeys.give();sceneLocked=false;}}
}
