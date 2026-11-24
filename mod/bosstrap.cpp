#include "bosstrap.h"
#include <algorithm>
#include <cstdio>
namespace mod::bosstrap {
namespace {
std::string clean(const std::string& s){std::string o;for(unsigned char c:s)o+=char(c>=0x20&&c<0x7f&&c!='"'&&c!='\\'?c:'?');return o;}
}
const char* name(Boss b){return b==Boss::Titan?"titan":"whale";}
uint8_t catcherType(Boss b){return b==Boss::Titan?3:2;}
std::optional<Boss> of(const std::string& s){if(s=="titan")return Boss::Titan;if(s=="whale")return Boss::Whale;return std::nullopt;}
const char* stepName(Step s){static const char* const n[]={"none","load","poll","spawn","end","dropfar","dropkept","unload"};return n[size_t(s)];}
const char* phaseName(Phase p){static const char* const n[]={"idle","loading","ready","fighting","releasing"};return n[size_t(p)];}
void Driver::release(const std::string& why,uint64_t){
    phase_=Phase::Releasing;releasing_=mine_?Step::End:Step::DropFar;releaseAt_=0;releaseEvery_=ReleaseEveryMs;why_=why;
}
Step Driver::next(const Want& want,const Look& look,uint64_t now){
    pending_=Step::None;
    if(phase_==Phase::Idle){
        if(!look.loaded)return Step::None;
        porter_=look.porter;manager_=look.manager;between_=false;
    }else{
        // Nothing runs in a load or a Game Over, nor once the job said the boss won (the Game Over may not show yet);
        // the world after one is another, once it settled.
        const bool sameWorld=(!porter_||look.porter==porter_)&&(!manager_||look.manager==manager_);
        const bool going=!look.loaded
#ifndef MUTANT_BOSSTRAP_LOST
            ||want.lost
#endif
            ||!sameWorld;
        porter_=look.porter;manager_=look.manager;
        if(going&&!between_){standing_=sameWorld;overSeen_=false;dyingAt_=0;}   // the boss won (or a load): from here
        if(going){between_=true;calmAt_=0;}
        // The fight's world stands until a load shows or the porter or manager changes; then never again before the next.
#ifndef MUTANT_BOSSTRAP_DYING_LOADING
        if(between_&&(look.loading||!sameWorld))standing_=false;
#endif
        if(between_&&standing_&&look.gameOver)overSeen_=true;
#ifndef MUTANT_BOSSTRAP_LOADING
        if(between_){
#ifndef MUTANT_BOSSTRAP_DYING
            // A titan's fight ended in its own world before the load tears it down (bosstrap.h, live ate2).
            if(mine_&&boss_==Boss::Titan&&standing_&&overSeen_&&now>=dyingAt_){dying_=true;return pending_=Step::End;}
#endif
            if(!look.loaded||going){calmAt_=0;return Step::None;}
#ifndef MUTANT_BOSSTRAP_SETTLE
            if(!look.inWorld){calmAt_=0;return Step::None;}   // a cutscene or an event after the load: not settled yet
            if(!calmAt_)calmAt_=now;
            if(now<calmAt_+SettleMs)return Step::None;
#endif
        }
#endif
        const bool changed=between_;
        if(changed&&look.loaded){
            between_=false;calmAt_=0;++worlds_;const bool had=mine_||endedDying_;standing_=overSeen_=endedDying_=false;
#ifndef MUTANT_BOSSTRAP_WORLD
            mine_=false;   // its actor id names another actor in this world: never released here
#endif
            say(News::Kind::WorldChanged,had?fightSerial_:0,had?"the fight was lost in a load or a Game Over":"");
            if(phase_!=Phase::Releasing)release("another world (a load or a Game Over)",now);
            else if(releasing_==Step::End&&!mine_)releasing_=Step::DropFar;}
    }
    switch(phase_){
    case Phase::Idle:
        if(!want.on)return Step::None;
        if(now<againAt_&&want.boss==boss_)return Step::None;   // a load refused a moment ago
        boss_=want.boss;phase_=Phase::Loading;loadAt_=now;pollAt_=0;why_.clear();++loads_;
        return pending_=Step::Load;
    case Phase::Loading:
        if(!want.on||want.boss!=boss_){release("not wanted any more",now);break;}
        if(now>loadAt_+LoadMs){say(News::Kind::LoadRefused,want.serial,"the arena did not load in "+std::to_string(LoadMs/1000)+" s"+(why_.empty()?std::string():" ("+why_+")"));
            againAt_=now+AgainMs;release("the arena did not load",now);break;}
        if(pollAt_&&now<pollAt_+PollEveryMs)return Step::None;
        pollAt_=now;return pending_=Step::Poll;
    case Phase::Ready:
#ifndef MUTANT_BOSSTRAP_RELEASE
        if(!want.on||want.boss!=boss_){release("not wanted any more",now);break;}
#endif
        if(want.on&&want.fight&&want.serial>spent_){   // each trap's fight once: not again after a refusal or a load
            if(spawnSerial_!=want.serial){spawnSerial_=want.serial;spawnFirst_=now;spawnAt_=0;why_.clear();}
            if(now>spawnFirst_+SpawnMs){spent_=want.serial;say(News::Kind::SpawnRefused,want.serial,why_.empty()?std::string("the fight did not start"):why_);return Step::None;}
            if(spawnAt_&&now<spawnAt_+SpawnEveryMs)return Step::None;
            spawnAt_=now;at_=want.at;++spawns_;return pending_=Step::Spawn;}
        return Step::None;
    case Phase::Fighting:
#ifndef MUTANT_BOSSTRAP_RELEASE
        if(!want.on||!want.fight||want.serial!=fightSerial_||want.boss!=boss_){release("the trap is over",now);break;}
#endif
        return Step::None;
    case Phase::Releasing:break;
    }
    if(phase_!=Phase::Releasing||now<releaseAt_)return Step::None;
    return pending_=releasing_;
}
void Driver::done(Step step,Result r,const std::string& why,uint64_t now){
    if(step==Step::None)return;
    pending_=Step::None;
    if(dying_){   // the titan's fight ended before the load: the rest waits for the world after it
        dying_=false;
        if(step==Step::End&&r==Result::Ok){mine_=false;endedDying_=true;why_.clear();
            say(News::Kind::EndedBeforeLoad,fightSerial_,"the boss won; its fight ended in its own world before the load");}
        else{why_=why;dyingAt_=now+DyingEndEveryMs;}
        return;}
    switch(step){
    case Step::Load:
        if(r!=Result::Refused)break;
        // Refused before anything was asked (arenaload writes nothing then).
        why_=why;say(News::Kind::LoadRefused,0,why);phase_=Phase::Idle;againAt_=now+AgainMs;break;
    case Step::Poll:
        if(r==Result::Ok){phase_=Phase::Ready;why_.clear();say(News::Kind::Loaded,0,"");}
        else if(r==Result::Refused){why_=why;say(News::Kind::LoadRefused,0,why);againAt_=now+AgainMs;release("the arena load was refused: "+why,now);}
        else why_=why;
        break;
    case Step::Spawn:
        if(r==Result::Ok){phase_=Phase::Fighting;mine_=true;fightSerial_=spent_=spawnSerial_;why_.clear();say(News::Kind::Fighting,fightSerial_,"");}
        else why_=why;
        break;
    default:{   // a release step
        const bool moveOn=r==Result::Ok
#ifdef MUTANT_BOSSTRAP_SKIP
            ||true
#endif
            ;
        if(!moveOn){why_=why;releaseAt_=now+releaseEvery_;releaseEvery_=std::min(releaseEvery_*2,ReleaseEveryMaxMs);break;}
        releaseAt_=0;releaseEvery_=ReleaseEveryMs;
#ifndef MUTANT_BOSSTRAP_ORDER
        if(step==Step::End){mine_=false;releasing_=Step::DropFar;}
        else if(step==Step::DropFar)releasing_=Step::DropKept;
        else if(step==Step::DropKept)releasing_=Step::Unload;
#else
        if(step==Step::End){mine_=false;releasing_=Step::DropFar;}
        else if(step==Step::DropFar)releasing_=Step::Unload;
        else if(step==Step::Unload)releasing_=Step::DropKept;
#endif
        else{phase_=Phase::Idle;releasing_=Step::None;++releases_;say(News::Kind::Released,fightSerial_,"");fightSerial_=0;mine_=false;}
        break;}
    }
}
std::string Driver::statusJson() const {
    char b[96];std::snprintf(b,sizeof b,"%llu,\"spawns\":%llu,\"releases\":%llu,\"worlds\":%llu",(unsigned long long)loads_,(unsigned long long)spawns_,(unsigned long long)releases_,(unsigned long long)worlds_);
    return std::string("{\"phase\":\"")+phaseName(phase_)+"\",\"boss\":\""+name(boss_)+"\",\"mine\":"+(mine_?"true":"false")+",\"serial\":"+std::to_string(fightSerial_)
        +",\"releasing\":\""+(phase_==Phase::Releasing?stepName(releasing_):"")+"\",\"why\":\""+clean(why_)+"\",\"loads\":"+b+"}";
}
// ---- Sandbox ----
Result Sandbox::run(Step s,const Vec3& at,Boss,std::string& why){
    auto no=[&](const char* w){why=w;return Result::Refused;};
    switch(s){
    case Step::Load:calls.push_back("load");
        if(!loaded)return no("world/room unavailable or loading");
        if(requested)return no("arenaload already asked for an arena: arenaunload first");
        if(!loadable)return no("no streaming manager");
        requested=true;polls_=0;return Result::Ok;
    case Step::Poll:
        if(!requested)return no("arenaload asked for nothing");
        if(++polls_<pollsToLoad){why="the collection is streaming";return Result::Waiting;}
        listed=kept=true;return Result::Ok;
    case Step::Spawn:{char b[96];std::snprintf(b,sizeof b,"spawn %.0f %.0f %.0f",at[0],at[1],at[2]);calls.push_back(b);
        if(!listed||!kept)return no("no intact kept territory of the boss's type");
        if(borrowed)return no("a far fight's territory is still borrowed (catcherfar_drop first)");
        if(!spawnable)return no("the point is inside a cleared sphere (0x2a158e0)");
        borrowed=true;fight=true;life=100;id=0x1c0042;fightWorld_=porter;return Result::Ok;}
    case Step::End:calls.push_back("end");
        if(fightWorld_&&fightWorld_!=porter)++staleEnds;
        if(fight){fight=false;id=0;}
        fightWorld_=0;return Result::Ok;
    case Step::DropFar:calls.push_back("dropfar");
        if(fight)return no("a catcher fight still runs");
        borrowed=false;return Result::Ok;
    case Step::DropKept:calls.push_back("dropkept");kept=false;return Result::Ok;
    case Step::Unload:calls.push_back("unload");
        if(kept)return no("catcherkeep still holds the territory: catcherfar_drop 1 first");
        if(borrowed)return no("a far fight borrows a territory: catcherat_end and catcherfar_drop first");
        requested=false;listed=false;return Result::Ok;
    default:return Result::Ok;}
}
std::string Sandbox::json() const {
    std::string c="[";for(size_t i=0;i<calls.size();++i)c+=std::string(i?",":"")+"\""+clean(calls[i])+"\"";c+="]";
    char b[64];std::snprintf(b,sizeof b,"%.2f",double(life));
    return std::string("{\"requested\":")+(requested?"true":"false")+",\"listed\":"+(listed?"true":"false")+",\"kept\":"+(kept?"true":"false")+",\"borrowed\":"+(borrowed?"true":"false")
        +",\"fight\":"+(fight?"true":"false")+",\"life\":"+b+",\"stale_ends\":"+std::to_string(staleEnds)+",\"porter\":"+std::to_string(porter)+",\"calls\":"+c+"}";
}
}
