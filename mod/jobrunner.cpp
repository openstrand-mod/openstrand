#include "jobrunner.h"
#include <algorithm>
#include <cstdio>
namespace mod::jobrunner {
namespace bc=ds::broadcast;
namespace {
std::string clean(const std::string& s){std::string o;for(unsigned char c:s)o+=char(c>=0x20&&c<0x7f&&c!='"'&&c!='\\'?c:'?');return o;}
std::string seconds(uint64_t ms){const uint64_t s=ms/1000;char b[32];if(s>=3600)std::snprintf(b,sizeof b,"%llu:%02llu:%02llu",(unsigned long long)(s/3600),(unsigned long long)(s/60%60),(unsigned long long)(s%60));else std::snprintf(b,sizeof b,"%llu:%02llu",(unsigned long long)(s/60),(unsigned long long)(s%60));return b;}
uint8_t stateCode(jobs::State s){return uint8_t(std::min<unsigned>(unsigned(s),bc::JobStateLast));}
}
Caption::Step Caption::tick(const std::string& text,bool busy,uint64_t now){
    Step s;
    if(busy){up_=false;shown_.clear();return s;}
    if(text.empty()){if(up_)s.hide=true;up_=false;shown_.clear();return s;}
    if(up_&&text==shown_)return s;
#ifndef MUTANT_JOB_CAPTION_PILE
    if(up_&&now<at_+CaptionEveryMs)return s;
    s.hide=up_;
#endif
    s.show=true;shown_=text;at_=now;up_=true;return s;
}
std::string orderStateName(uint16_t s){
    switch(s){case 1:return "available";case 2:return "ready";case 4:return "under way";case 8:return "failed";case 16:return "completed";
        case 32:return "cancelled";case 64:return "not available";default:return "state "+std::to_string(s);}
}
namespace {std::string hexId(uint64_t v){char b[24];std::snprintf(b,sizeof b,"%llx",(unsigned long long)v);return b;}}
std::string OrderWatch::ready() const {
    if(!seen_)return "the order's state is not read yet";
    if(!last_.found)return "this save has no order "+hexId(id_);
#ifndef MUTANT_STORY_ANY_DETAIL
    if(last_.detail!=2&&last_.detail!=3)return "order "+hexId(id_)+" is not a standard delivery or collection (category "+std::to_string(last_.detail)+")";
#endif
    if(last_.state!=1)return "order "+hexId(id_)+" is not available in this save ("+orderStateName(last_.state)+")";
    return {};
}
OrderWatch::Step OrderWatch::see(const OrderSeen& o,uint64_t now,std::string* why){
    seen_=true;last_=o;if(o.found&&started_&&o.delivered>most_)most_=o.delivered;
    if(!asked_||over_)return Step::None;
    auto said=[&](const std::string& w){if(why)*why=w;};
    if(!started_){
        if(o.found&&o.state==4){started_=true;most_=o.delivered;return Step::Started;}
#ifdef MUTANT_STORY_ORDER_NO_PROGRESS
        if(o.found&&(o.state==16||o.result==4)){over_=true;said("completed");return Step::Done;}   // the mutant: done without ever being under way
#endif
        if(now>askedAt_+OrderStartMs){over_=true;said("the game did not start order "+hexId(id_)+" ("+(o.found?orderStateName(o.state):std::string("not in the save"))+")");return Step::Failed;}
        return Step::None;}
    if(!o.found){over_=true;said("order "+hexId(id_)+" is gone from the save");return Step::Failed;}
    if(o.state==16||(o.state!=8&&o.result==4)){over_=true;
        said(o.units?std::to_string(std::max(most_,o.delivered))+" of "+std::to_string(o.units)+" cases delivered":std::string("its cases not read"));return Step::Done;}
    if(o.state==8){over_=true;said("the order failed");return Step::Failed;}
    if(o.state==32){over_=true;said("the order was cancelled");return Step::Failed;}
    if(o.state==1){over_=true;said("the order was given up");return Step::Failed;}
    return Step::None;
}
uint64_t Glue::storyOrder() const {
    if(!runner_||!order_.id())return 0;
    const auto st=runner_->state();
    return st==jobs::State::Finished||st==jobs::State::Failed||st==jobs::State::Abandoned?0:order_.id();
}
void Glue::orderSeen(const OrderSeen& o,uint64_t now){
    if(!storyOrder())return;
    std::string why;const auto step=order_.see(o,now,&why);
    if(!order_.asked()){   // before the start: said once when it cannot start here, and when that changes
        const auto no=order_.ready();
        if(no!=orderTold_){if(!no.empty())say(runner_->job().name+" cannot start here: "+no+".",true);else if(orderTold_!="-")say(runner_->job().name+" can start now.");orderTold_=no;}
        return;}
    jobs::Out out;
    switch(step){
    case OrderWatch::Step::Started:runner_->storyStarted(out);log_.push_back("JOB story order under way\n");break;
    case OrderWatch::Step::Done:runner_->storyEnd(true,why,out);log_.push_back("JOB story order completed: "+clean(why)+"\n");break;
    case OrderWatch::Step::Failed:runner_->storyEnd(false,why,out);log_.push_back("JOB story order failed: "+clean(why)+"\n");break;
    default:return;}
    pending_.push_back(std::move(out));
}
bool Glue::load(const std::string& text,const std::string& mode,const jobaction::Facts& f,std::string* why){
    std::optional<jobs::Job> j;std::string w;
    std::string t;for(char c:text)if(c!='\n'&&c!='\r')t+=c;
    if(t.rfind("DSJ1-",0)==0||t.rfind("dsj1-",0)==0)j=jobs::decodePaste(t,&w);
    else if(t.rfind("DSR1-",0)==0||t.rfind("dsr1-",0)==0)j=jobs::importRoute(t,&w);
    else j=jobs::parse(text,&w);
    if(!j){if(why)*why=w;return false;}
    jobs::Mode m=j->modes.front();
    if(mode=="coop")m=jobs::Mode::Coop;else if(mode=="race")m=jobs::Mode::Race;else if(mode=="hostile")m=jobs::Mode::Hostile;
    else if(!mode.empty()){if(why)*why="the mode is coop, race or hostile";return false;}
    if(!j->has(m)){if(why)*why=std::string("this job has no ")+(m==jobs::Mode::Coop?"convoy":m==jobs::Mode::Race?"race":"hostile race")+" mode";return false;}
#ifndef MUTANT_HOSTILE_DEFAULT_ON
    if(m==jobs::Mode::Hostile&&!f.hostile){if(why)*why="hostile mode is off here (the config's hostile, the server's policy)";return false;}
#endif
    if(m==jobs::Mode::Hostile&&jobs::shoots(*j)&&hostiledmg::of(f.hostileLevel,true)!=hostiledmg::Level::Full){if(why)*why="players cannot shoot each other on this server";return false;}
    if(auto no=jobaction::Gate::allowed(*j,f);!no.empty()){if(why)*why="not on this server: "+no;return false;}
    if(runner_&&(runner_->state()==jobs::State::Running||runner_->state()==jobs::State::Suspended)){abandon("another job was loaded",0);leave(1);}
    cleanupTraps("another job was loaded");spawns_.clear();arenaFights_.clear();preloading_.clear();
    digest32_=jobs::digest32(*j);digestHex_=jobs::digestHex(*j);
#ifndef MUTANT_JOB_RUN_SERIAL
    ++serial_;
#endif
    runner_=std::make_unique<jobs::Runner>(*j,self_,m);gate_=jobaction::Gate();marks_.clear();joiners_.clear();coming_.clear();joined_.clear();history_.clear();again_.clear();told_.clear();shoved_.clear();strands_.clear();catches_.clear();againAt_=0;rivalSaid_=0;countdown_=route::Countdown();
    posted_.clear();refused_.clear();notMade_.clear();left_=false;askedAt_=0;sideSaid_={99,0,0};broughtSaid_.clear();outcomeAt_=0;lastState_=jobs::State::Loaded;own_.clear();verdict_.clear();
    bossOwn_=bossTotal_=0;bossKnown_=bossPrimed_=false;
#ifndef MUTANT_HOSTILE_SCORE_RESET
    shoves_=landedOut_=hitsIn_=hitsLanded_=hitsRefused_=0;shoveAt_=0;shoveSeq_=0;
#endif
    hostileGate_=hostile::Gate();hits_.clear();shovesOut_.clear();standings_.clear();standSeen_.clear();mine_={};last_.reset();hostileOk_=f.hostile;hostileLevel_=hostiledmg::of(f.hostileLevel,jobs::shoots(runner_->job()));hostileHitCap_=f.hostileHitCap;hostileBudget_=f.hostileBudget;hostileRoundBlood_=f.hostileRoundBlood;
    order_=OrderWatch();orderTold_="-";dry_=false;started_=false;
    if(auto e=runner_->story();e&&e->kind==jobs::StoryKind::StandardOrder)order_=OrderWatch(e->order);
    tell({j->name+" loaded ("+(m==jobs::Mode::Coop?"convoy":m==jobs::Mode::Race?"race":"hostile race")+", "+std::to_string(j->stages.size())+(j->stages.size()==1?" stage":" stages")+")."+(j->start.anywhere?" Start it when ready.":" Go to its start."),false,true});
    if(auto e=runner_->story())log_.push_back("JOB story "+e->id+" ("+(e->kind==jobs::StoryKind::BossReplay?"replay "+std::to_string(e->replay):"order "+std::to_string(e->order))+")\n");
    log_.push_back("JOB loaded "+clean(j->id)+" v"+std::to_string(j->version)+" digest "+digestHex_+" tier "+jobs::tierName(jobs::tier(*j))+" as "+jobs::modeName(m)+"\n");
    return true;
}
void Glue::leave(unsigned how){
    if(left_||!runner_||!runner_->team())return;
    left_=true;queue({bc::SignalKind::JobLeave,digest32_,bc::jobTarget(runner_->team(),uint8_t(how),0,0)});}
// Taken away while the run is on: the convoy is told, or it would count him as one who is still there (live uw3).
void Glue::unload(){
    if(runner_&&(lastState_==jobs::State::Running||lastState_==jobs::State::Suspended))leave(1);
    else if(runner_&&!dry_&&(lastState_==jobs::State::Loaded||lastState_==jobs::State::Ready))queue({bc::SignalKind::JobJoin,digest32_,bc::jobTarget(0,uint8_t(runner_->mode()),bc::JobStateNone,0)});   // nor does he want to play it any more
    cleanupTraps("unloaded");runner_.reset();
#ifdef MUTANT_LASTRUN_UNLOAD
    last_run_.reset();   // the mutant: the last run forgotten with the job
#endif
}
std::optional<uint64_t> Glue::startedBy(const std::set<uint64_t>& others) const {
    if(!runner_)return std::nullopt;
    const auto team=runner_->team();if(!team||jobs::Runner::teamId(self_,digest32_)==team)return self_;
    for(auto id:others)if(jobs::Runner::teamId(id,digest32_)==team)return id;
    return std::nullopt;}
void Glue::fall(const std::string& why,uint64_t now){
    if(!runner_||runner_->state()!=jobs::State::Running)return;
    jobs::Out o;runner_->fall(why,now,o);ended(o,why,now);}
void Glue::knockedOut(uint64_t by){if(!runner_)return;jobs::Out o;runner_->knocked(by,runner_->elapsed(),o);pending_.push_back(std::move(o));}
void Glue::talked(const std::string& person,unsigned answer){if(!runner_)return;jobs::Out o;runner_->talked(person,answer,o);pending_.push_back(std::move(o));}
void Glue::lead(const std::string& person,bool comes){if(!runner_)return;jobs::Out o;runner_->lead(person,comes,o);pending_.push_back(std::move(o));}
void Glue::shove(uint64_t player){if(!runner_)return;jobs::Out o;runner_->shove(player,o);pending_.push_back(std::move(o));}
void Glue::pain(uint16_t word){if(!runner_)return;jobs::Out o;runner_->pain(word,o);pending_.push_back(std::move(o));}
void Glue::strand(uint16_t word){if(!runner_)return;jobs::Out o;runner_->strand(word,o);pending_.push_back(std::move(o));}
void Glue::arrived(const std::string& person){if(!runner_)return;jobs::Out o;runner_->arrived(person,o);pending_.push_back(std::move(o));}
void Glue::abandon(const std::string& why,uint64_t now){
    if(!runner_){return;}jobs::Out o;runner_->abandon(why,o);ended(o,why.empty()?std::string("abandoned"):why,now);}
void Glue::ended(jobs::Out& o,const std::string& why,uint64_t now){
    cleanupTraps(why);
    for(auto& n:o.notes)tell(n);
    for(auto x:o.songs)song_=x;
    for(auto& x:o.lights)light_=x;
    if(moved_.size()<256)moved_.insert(moved_.end(),o.told.begin(),o.told.end());
    if(shots_.size()<64)shots_.insert(shots_.end(),o.shots.begin(),o.shots.end());
    back_|=o.back;if(picked_.size()<512)picked_.insert(picked_.end(),o.picks.begin(),o.picks.end());
    if(shoved_.size()<32)shoved_.insert(shoved_.end(),o.shoves.begin(),o.shoves.end());
    if(pains_.size()<64)pains_.insert(pains_.end(),o.pains.begin(),o.pains.end());
    for(auto& x:o.strands)strands_[x.first]=x.second;
    if(catches_.size()<64)catches_.insert(catches_.end(),o.catches.begin(),o.catches.end());
    for(auto& e:o.send){mine(e);queue({bc::SignalKind::JobEvent,digest32_,bc::jobTarget(runner_->team(),uint8_t(e.kind),e.arg,e.seq)});if(!jobs::convoyOnly(e.kind)&&own_.size()<4096)own_.push_back({e,runner_->elapsed()});}
    keepEnd(now);
}
void Glue::keepEnd(uint64_t now){
    if(!runner_)return;
    const auto st=runner_->state();
    if(st==jobs::State::Running||st==jobs::State::Suspended)started_=true;
    if(st!=jobs::State::Finished&&st!=jobs::State::Failed&&st!=jobs::State::Abandoned)return;
    if(last_run_&&last_run_->serial==serial_)return;   // this run's end is kept already (an abandon after the end changes nothing)
    const auto& r=*runner_;const auto& j=r.job();LastRun k;
    k.serial=serial_;k.state=st;k.started=started_;k.dry=dry_;k.id=j.id;k.name=j.name;k.digest=digestHex_;k.mode=jobs::modeName(r.mode());
    k.timeMs=st==jobs::State::Abandoned?r.elapsed():r.result();k.endedAt=now;k.reason=r.reason();k.verdict=verdict_;
    k.stage=r.stage();k.stages=unsigned(j.stages.size());
    last_run_=k;
}
std::string Glue::lastRunJson(uint64_t now) const {
    if(!last_run_)return "{\"run\":false,\"outcome\":\"none\",\"loaded\":"+std::string(runner_?"true":"false")+"}";
    const auto& k=*last_run_;auto q=[](const std::string& s){return "\""+clean(s)+"\"";};
    std::string o="{\"run\":true,\"outcome\":"+q(jobs::stateName(k.state))+",\"started\":"+(k.started?"true":"false")+",\"serial\":"+std::to_string(k.serial);
    o+=",\"id\":"+q(k.id)+",\"name\":"+q(k.name)+",\"digest\":"+q(k.digest)+",\"mode\":"+q(k.mode)+",\"time_ms\":"+std::to_string(k.timeMs);
    o+=",\"reason\":"+q(k.reason)+",\"verdict\":"+q(k.verdict)+",\"stage\":"+std::to_string(k.stage)+",\"stages\":"+std::to_string(k.stages);
    o+=",\"ended_ms\":"+std::to_string(k.endedAt)+",\"ago_ms\":"+std::to_string(now>k.endedAt?now-k.endedAt:0)+",\"dry\":"+(k.dry?"true":"false");
    o+=",\"loaded\":"+std::string(runner_?"true":"false")+",\"current\":"+(runner_&&k.serial==serial_?"true":"false")+"}";
    return o;
}
std::string Glue::go(uint64_t now,bool online){
    if(!runner_)return "no job loaded";
    const auto s=runner_->state();
    if(s==jobs::State::Held||countdown_.armed())return "a countdown runs";
    if(s!=jobs::State::Ready)return s==jobs::State::Loaded?(runner_->job().start.anywhere?"not in the world":"not at the start"):"the run is under way or over";
    if(order_.id())if(auto no=order_.ready();!no.empty())return no;   // a story order: only one this save has available
    size_t here=1;for(auto& [id,at]:joiners_)if(now<at+jobs::JoinFreshMs)++here;
    const auto& j=runner_->job();
    if(runner_->mode()==jobs::Mode::Coop&&here<j.teamMin)return "the convoy needs "+std::to_string(j.teamMin)+" at the start ("+std::to_string(here)+" here)";
    if(online){queue({bc::SignalKind::RaceStart,digest32_,0});askedAt_=now;tell({"Starting "+j.name+" together...",false,true});return {};}
    runner_->hold(now+CountdownMs,jobs::Runner::teamId(self_,digest32_));countdown_.arm(now+CountdownMs,"You");starter_=self_;
    log_.push_back("JOB countdown here (offline)\n");return {};
}
std::string Glue::join(uint32_t team,uint64_t startedMs,uint64_t now){
    if(!runner_)return "no job loaded";
    if(runner_->state()!=jobs::State::Ready||countdown_.armed())return "not at the start";
    if(!team||!runner_->hold(now+LateMs,team))return "it cannot be joined";
#ifndef MUTANT_JOB_LATE_HOSTS
    starter_=Nobody;
#endif
    runner_->late(startedMs);lateAt_=now+LateMs;joinAt_=0;say("You join "+runner_->job().name+" in "+std::to_string(LateMs/1000)+" s.");
    log_.push_back("JOB joins convoy "+std::to_string(team)+", under way for "+std::to_string((now-std::min(now,startedMs))/1000)+" s\n");return {};
}
void Glue::queue(SignalOut s){
    using E=jobs::EventKind;const auto what=[](const SignalOut& x){return x.kind==bc::SignalKind::JobEvent?E(bc::jobField(x.target)):E(0);};const E k=what(s);
#ifndef MUTANT_JOB_QUEUE_PLAIN
    if(k==E::Strand||k==E::Points||k==E::Rolls||k==E::Brought)for(auto& x:out_)if(what(x)==k&&bc::jobTeam(x.target)==bc::jobTeam(s.target)&&(k!=E::Rolls||escort::routeOf(bc::jobArg(x.target))==escort::routeOf(bc::jobArg(s.target)))&&(k!=E::Brought||bc::jobArg(x.target)>>8==bc::jobArg(s.target)>>8)){x=s;return;}
    if(k==E::Caught){auto i=out_.begin();while(i!=out_.end()&&what(*i)==k)++i;out_.insert(i,s);return;}
#endif
    if(out_.size()<SendQueueMax)out_.push_back(s);else ++dropped_;}
void Glue::remember(const jobs::TeamEvent& e){
    using E=jobs::EventKind;if(e.kind==E::Out||e.kind==E::Shove||e.kind==E::Strand||e.kind==E::Caught||e.kind==E::Pain)return;   // whoever was knocked out plays on; the others are over in a moment
    auto same=[&](const jobs::TeamEvent& x){
        if(e.kind==E::AreaIn||e.kind==E::AreaOut)return (x.kind==E::AreaIn||x.kind==E::AreaOut)&&x.arg==e.arg;
        if(x.kind!=e.kind)return false;
        return e.kind==E::Points||(e.kind==E::Delivered&&(x.arg&0xffc0)==(e.arg&0xffc0))||(e.kind==E::Brought&&(x.arg&0xff00)==(e.arg&0xff00))||(e.kind==E::TrapLife&&x.arg>>7==e.arg>>7)||(e.kind==E::Pick&&picks::blockOf(x.arg)==picks::blockOf(e.arg))||(e.kind==E::Raid&&(x.arg&3)==(e.arg&3))||((e.kind==E::Talk||e.kind==E::Arrived)&&x.arg==e.arg)||(e.kind==E::Lead&&(x.arg&63)==(e.arg&63))||(e.kind==E::Rolls&&escort::routeOf(x.arg)==escort::routeOf(e.arg));};   // the last there is to say of a crate; an answer once
    history_.erase(std::remove_if(history_.begin(),history_.end(),same),history_.end());
    if(history_.size()<HistoryMax)history_.push_back(e);
}
// Someone new names this convoy while the run is on: he is told who is in it, and what has happened.
void Glue::tellAgain(uint64_t source,uint64_t now){
    const auto st=runner_->state();if((st!=jobs::State::Running&&st!=jobs::State::Suspended)||runner_->elapsed()<LateAfterMs||source==self_)return;
    const auto& known=(jobs::racing(runner_->mode())?runner_->field():runner_->convoy()).members();
    const auto was=told_.find(source);                                         // twice, some seconds apart: a signal can be lost, and what comes again changes nothing
    if(was==told_.end()?known.count(source)>0:was->second.first>=2||now<was->second.second+8000)return;
    const bool first=was==told_.end();auto& t=told_[source];++t.first;t.second=now;
    again_.push_back({bc::SignalKind::JobJoin,digest32_,bc::jobTarget(runner_->team(),uint8_t(runner_->mode()),stateCode(jobs::State::Running),0)});
    for(auto& e:history_)again_.push_back({bc::SignalKind::JobEvent,digest32_,bc::jobTarget(runner_->team(),uint8_t(e.kind),e.arg,e.seq)});
    {jobs::Out o;runner_->welcome(o);for(auto& e:o.send)again_.push_back({bc::SignalKind::JobEvent,digest32_,bc::jobTarget(runner_->team(),uint8_t(e.kind),e.arg,e.seq)});}
    againAt_=now;log_.push_back("JOB tells player "+std::to_string(source)+" what happened: "+std::to_string(history_.size())+" events\n");if(!first)return;
    const auto i=names_.find(source);say((i==names_.end()?std::string("Someone"):i->second)+" joins.");
}
void Glue::signal(const SignalIn& n,uint64_t now){
    if(runner_&&bc::hostileKind(n.kind)){hostileSignal(n,now);return;}
    if(!runner_||n.serial!=digest32_)return;
    if(!n.name.empty())names_[n.source]=n.name;
    switch(n.kind){
    case bc::SignalKind::RaceGo:{
        const std::string who=n.source==self_?std::string("You"):(n.name.empty()?"player "+std::to_string(n.source):n.name);
        if(countdown_.armed()||!runner_->hold(now+CountdownMs,jobs::Runner::teamId(n.source,digest32_))){log_.push_back("JOB start together from "+clean(who)+" ignored\n");return;}
        countdown_.arm(now+CountdownMs,who);askedAt_=0;starter_=n.source;log_.push_back("JOB start together from "+clean(who)+": convoy "+std::to_string(runner_->team())+"\n");return;}
    case bc::SignalKind::JobJoin:if(!bc::jobTeam(n.target)&&bc::jobArg(n.target)==bc::JobStateNone){coming_.erase(n.source);joiners_.erase(n.source);return;}
        if(bc::jobArg(n.target)==stateCode(jobs::State::Loaded)){coming_[n.source]=now;return;}   // on his way: not at the start yet
        coming_.erase(n.source);joiners_[n.source]=now;if(bc::jobTeam(n.target)){joined_[n.source]=bc::jobTeam(n.target);if(bc::jobTeam(n.target)==runner_->team()){if(bc::jobArg(n.target)==stateCode(jobs::State::Held)&&runner_->elapsed()>=LateAfterMs){const auto t=told_.find(n.source);if((t==told_.end()||now>=t->second.second+LateAfterMs)&&runner_->comesBack(n.source))told_.erase(n.source);}tellAgain(n.source,now);}}return;
    case bc::SignalKind::JobEvent:case bc::SignalKind::JobLeave:{
        if(bc::jobTeam(n.target)!=runner_->team()||!runner_->team()){if(runner_->isLate()&&dropped_<20){++dropped_;log_.push_back("JOB an event of convoy "+std::to_string(bc::jobTeam(n.target))+", not "+std::to_string(runner_->team())+"\n");}return;}
#ifndef MUTANT_JOB_MEMBERS_ONLY
        // Only a member's: a player whose JobJoin at the countdown named this convoy (the relay routes the same way).
        {auto m=joined_.find(n.source);if(m==joined_.end()||m->second!=runner_->team())return;}
#endif
        jobs::TeamEvent e;e.player=n.source;
        if(n.kind==bc::SignalKind::JobEvent){e.seq=bc::jobSeq(n.target);e.kind=jobs::EventKind(bc::jobField(n.target));e.arg=bc::jobArg(n.target);}
        else{e.seq=0;e.kind=bc::jobField(n.target)==3?jobs::EventKind::Finished:jobs::EventKind::Failed;e.arg=0xffff;}
        if(jobs::racing(runner_->mode()))standing(n.source,e.kind,e.seq,e.arg,now);
        if(runner_->isLate()&&eventsIn_<40)log_.push_back("JOB hears of player "+std::to_string(n.source)+": event "+std::to_string(unsigned(e.kind))+" "+std::to_string(e.arg)+" seq "+std::to_string(e.seq)+"\n");
        ++eventsIn_;
        if(e.kind==jobs::EventKind::Lead)history_.erase(std::remove_if(history_.begin(),history_.end(),[&](const jobs::TeamEvent& x){return x.kind==e.kind&&(x.arg&63)==(e.arg&63);}),history_.end());   // what he said of them is over: whoever joins later hears it from the other one
        jobs::Out o;runner_->remote(e,o);pending_.push_back(std::move(o));return;}
    default:return;}
}
static_assert(bc::JobEventKindLast==jobs::EventKindLast,"the server passes on every event a job has");
namespace { bool cannotNow(const jobaction::Facts& f){return f.down||f.inEvent||!f.inWorld;} }
void Glue::handle(jobs::Out& o,const jobaction::Facts& f,uint64_t now,const jobs::Point& here){
    for(auto& n:o.notes)tell(n);
    for(auto x:o.songs)song_=x;
    for(auto& x:o.lights)light_=x;
    if(moved_.size()<256)moved_.insert(moved_.end(),o.told.begin(),o.told.end());
    if(shots_.size()<64)shots_.insert(shots_.end(),o.shots.begin(),o.shots.end());
    back_|=o.back;if(picked_.size()<512)picked_.insert(picked_.end(),o.picks.begin(),o.picks.end());
    if(shoved_.size()<32)shoved_.insert(shoved_.end(),o.shoves.begin(),o.shoves.end());
    if(pains_.size()<64)pains_.insert(pains_.end(),o.pains.begin(),o.pains.end());
    for(auto& x:o.strands)strands_[x.first]=x.second;
    if(catches_.size()<64)catches_.insert(catches_.end(),o.catches.begin(),o.catches.end());
    for(auto& e:o.send){++eventsOut_;mine(e);remember(e);queue({bc::SignalKind::JobEvent,digest32_,bc::jobTarget(runner_->team(),uint8_t(e.kind),e.arg,e.seq)});
#ifndef MUTANT_JOB_TRAP_SYNC_REPORTED
        if(jobs::convoyOnly(e.kind))continue;   // never reported to the server
#endif
        if(own_.size()<4096)own_.push_back({e,runner_->elapsed()});}
    for(auto& t:o.traps)trapSync(t);
    for(auto& k:o.knocks){   // who is out, and whose doing it is
        const auto name=[&](uint64_t id){const auto i=names_.find(id);return i==names_.end()||i->second.empty()?std::string("Somebody"):i->second;};
        const bool scores=jobs::shoots(runner_->job())||jobs::bossOf(runner_->job())||runner_->job().powers.giant;
        say(k.who==self_?k.by?name(k.by)+" knocked you out.":std::string("You are knocked out."):k.by==self_?"You knocked out "+name(k.who)+(scores?": +"+std::to_string(jobs::PointsKnock)+" points.":std::string(".")):k.by?name(k.by)+" knocked out "+name(k.who)+".":name(k.who)+" is knocked out.",k.who==self_);}
    for(auto& t:o.picks){   // what he picked up, and whoever is a giant now
        const auto& k=pickkinds::of(t.gives);if(t.gives==pickkinds::Id::Crystal)continue;
        const bool surprise=t.index<runner_->picks().things().size()&&runner_->picks().things()[t.index].kind==pickkinds::Id::Surprise;const std::string for_=k.seconds?" for "+std::to_string(k.seconds)+" s":std::string();
        if(t.who==self_)tell({std::string(surprise?"A surprise: ":"")+k.gives+for_+".",false,true});
        else if(t.gives==pickkinds::Id::Giant){const auto i=names_.find(t.who);say((i==names_.end()||i->second.empty()?std::string("Somebody"):i->second)+" is a giant"+for_+".",jobs::racing(runner_->mode()));}}
    for(auto& r:o.raids){   // the crates of the sides
        const auto name=[&](uint64_t id){const auto i=names_.find(id);return i==names_.end()||i->second.empty()?std::string("Somebody"):i->second;};
        const auto* p=jobs::pointsOf(runner_->job());const bool me=r.who==self_,ours=r.what.side==runner_->side();const std::string whose=jobs::sideName(runner_->job(),r.what.side,true),crate=ours?"your crate":"the "+whose+" crate",worth=p?std::to_string(p->crate):"0";
        switch(r.what.did){
            case raid::Did::Took:say(me?"You have "+crate+". Bring it to your base.":name(r.who)+" has "+crate+".",ours);break;
            case raid::Did::Dropped:say(me?"You lost "+crate+".":name(r.who)+" lost "+crate+".",me);break;
            case raid::Did::SentHome:say(me?"You sent your crate home.":ours?"Your crate is home again.":"The "+whose+" crate is home again.",false);break;
            case raid::Did::Brought:say(me?"The "+whose+" crate is yours: +"+worth+" points.":name(r.who)+(runner_->ally(r.who)?" brought "+crate+" home: +":" got away with "+crate+": +")+worth+" points.",ours);break;}}
    for(auto& d:o.actions){
        if(d.story){   // the story entry's start: its own lines and gates (jobaction.h storyLine)
            const auto& e=runner_->story();if(!e)continue;
            auto no=jobaction::Gate::story(d,*e,f);
            if(!no.empty()){refused_.push_back("story "+e->id+": "+no);if(refused_.size()>PostsKept)refused_.erase(refused_.begin());
                say("The story start did not run: "+no+".",true);jobs::Out r;runner_->storyRefused(no,r);handle(r,f,now,here);continue;}
            if(auto l=jobaction::storyLine(*e,d.step)){post(*l,"story "+e->id);if(e->kind==jobs::StoryKind::StandardOrder)order_.ask(now);}
            continue;}
        if(d.action.kind==jobs::ActionKind::Marker){marks_.push_back({d.action.at,now+uint64_t(d.action.seconds)*1000,runner_->job().triggers[d.trigger].id});continue;}
        const std::string what=std::string(jobs::actionName(d.action.kind))+(d.remote?" (from the convoy)":"");
#ifndef MUTANT_JOB_HELD_LOST
        // What BTs or a fall set off comes at the very moment he cannot get it: it waits until he stands again.
        if((d.action.kind==jobs::ActionKind::Spawn||d.action.kind==jobs::ActionKind::Rain)&&(lies_||cannotNow(f))&&later_.size()<LaterMax){
            later_.push_back({d,0,trapStage(d.trigger,d.remote?remoteStage():d.stage),now,Wait::Held});log_.push_back("JOB trap "+what+": waits until he is up and about\n");continue;}
#endif
        if(!toRunner(d,here)){if(later_.size()<LaterMax)later_.push_back({d,0,trapStage(d.trigger,remoteStage()),now,Wait::Unseen});log_.push_back("JOB trap "+what+": who set it off is not in sight, it waits until he is\n");continue;}
        const bool chosen=d.action.kind==jobs::ActionKind::Spawn&&!d.action.options.get("games").empty();
        if(chosen){   // the trap says which games make it (its games option)
            std::string why;const double away=route::ground(here,d.action.at),range=double(d.action.options.number("range",300));
            if(!makesHere(d,away,why)){if(d.remote&&(d.action.options.get("games")=="all"||d.action.options.get("games")=="rival")&&!sentAlready(d)&&later_.size()<LaterMax)later_.push_back({d,range,trapStage(d.trigger,remoteStage()),now});log_.push_back("JOB trap "+what+": not made here ("+why+")\n");continue;}}
        else if(d.remote&&(d.action.kind==jobs::ActionKind::BossTrap||d.action.kind==jobs::ActionKind::MuleTrap||d.action.kind==jobs::ActionKind::Spawn)){
            // A convoy member's trap (ConvoyTrapMetres): this game's part of it, near the trap's place only.
            const double away=route::ground(here,d.action.at);char b[32];std::snprintf(b,sizeof b,"%.0f m",away);
#ifndef MUTANT_JOB_TRAP_COPY_ANYWHERE
            if(!(away<=ConvoyTrapMetres)){if(d.action.kind==jobs::ActionKind::Spawn&&!jobs::spawnBoss(d.action)&&later_.size()<LaterMax)later_.push_back({d,ConvoyTrapMetres,trapStage(d.trigger,remoteStage()),now});log_.push_back("JOB trap "+what+": "+b+" from its place, not made here\n");continue;}
#endif
#ifndef MUTANT_JOB_ARENA_VISIT
            if(d.action.kind==jobs::ActionKind::Spawn&&jobs::spawnBoss(d.action)){   // a boss spawned is the member's own fight
                log_.push_back("JOB trap "+what+": "+b+" away; the "+d.action.spawn+" spawned is the member's own (bosses are not copied)\n");
                say("A convoy member set off a trap: "+d.action.spawn+" in their game only.");continue;}
            if(d.action.kind==jobs::ActionKind::BossTrap&&!jobs::catcherType(d.action.boss)&&jobs::arenaType(d.action.boss)){   // never a second titan, never a visit
                log_.push_back("JOB trap "+what+": "+b+" away; a "+d.action.boss+" fight is the member's own (titan and whale fights are not shared with visitors)\n");
                say("A convoy member set off a "+d.action.boss+" trap: the fight is in their game only.");continue;}
#endif
#ifndef MUTANT_JOB_BOSS_TRAP_TWICE
            if(d.action.kind==jobs::ActionKind::BossTrap){   // no second fight: the member's, joined as a visitor
                if(!jobs::catcherType(d.action.boss))continue;   // no spawner: it did not run in the member's game either
                traps_.push_back(Trap{d.action.kind,d.trigger,remoteStage(),0,true});
                log_.push_back("JOB trap "+what+": "+b+" away; its fight is the member's, joined as a visitor (join_fights)\n");
                say("A convoy member set off a trap: a catcher fight near.");continue;}
#endif
        }
        auto no=gate_.check(d,f,now);
        if(!no.empty()){
            refused_.push_back(what+": "+no);if(refused_.size()>PostsKept)refused_.erase(refused_.begin());
            log_.push_back("JOB trap "+what+" refused: "+no+"\n");say("Something did not come: "+no+".",true);
            if(d.action.kind==jobs::ActionKind::Arena&&d.step==0){jobs::Out r;runner_->arenaRefused(d.trigger,r);for(auto& n:r.notes)say(n.text,n.warning);}
            if(d.action.kind==jobs::ActionKind::BossTrap){jobs::Out r;runner_->trapRefused(d.trigger,no,r);}
            if(d.action.kind==jobs::ActionKind::Spawn&&!d.remote)notMade(d.trigger,no);
            continue;}
        if(d.action.kind==jobs::ActionKind::BossTrap&&!jobs::catcherType(d.action.boss)&&jobs::arenaType(d.action.boss)){
            // A titan or whale trap: no command line; the arena driver (bosstrap.h, mod.cpp) loads the arena when it is
            // not loaded yet and makes the fight at the place. One fight per boss (a driver each), so a titan and a whale at
            // once, never two of one boss here (the second titan's pool is a lab route).
            std::string no;
            for(auto& [serial,w]:arenaFights_)if(w.boss==d.action.boss)no="another "+d.action.boss+" trap's fight runs";
            if(!no.empty()){refused_.push_back(what+": "+no);if(refused_.size()>PostsKept)refused_.erase(refused_.begin());
                log_.push_back("JOB trap "+what+" refused: "+no+"\n");say("Something did not come: "+no+".",true);jobs::Out r;runner_->trapRefused(d.trigger,no,r);continue;}
            Trap k{d.action.kind,d.trigger,trapStage(d.trigger,d.stage),0,false,true,++arenaSerial_};traps_.push_back(k);
            arenaFights_[k.serial]=ArenaWant{true,true,d.action.boss,d.action.at,k.serial,d.trigger};
            const std::string place=jobaction::gamePlace(d.action.at);
            posted_.push_back("arena "+d.action.boss+" "+place);if(posted_.size()>PostsKept)posted_.erase(posted_.begin());
            log_.push_back("JOB action "+what+" -> the arena driver: "+d.action.boss+" at "+place+" (the arena load, then catcherfar), fight "+std::to_string(k.serial)+"\n");
            continue;}
        if(d.remote&&d.from&&d.action.options.get("games")=="rival"){const auto n=names_.find(d.from);say((n==names_.end()||n->second.empty()?std::string("Another runner"):n->second)+" sent you trouble.",true);}
        const uint32_t key=d.action.kind==jobs::ActionKind::MuleTrap||d.action.kind==jobs::ActionKind::Spawn?nextTrapKey():0;
        auto l=jobaction::line(d.action,d.step,key,runner_?&runner_->job().paths:nullptr);if(!l)continue;
        post(*l,what,false,key);
#ifndef MUTANT_JOB_TRAP_STAGE_AFTER
        const unsigned own=d.stage;        // the stage it fired in (a checkpoint can fire it and end that stage in one sample)
#else
        const unsigned own=runner_->stage();
#endif
        if(jobaction::cleanup(d.action.kind,key)){Trap k{d.action.kind,d.trigger,trapStage(d.trigger,d.remote?remoteStage():own),key};
            k.remote=d.remote;k.run=d.action.options.get("until.after")=="run";k.all=d.action.options.get("games")=="all";k.owner=d.action.options.get("owner");k.authority=k.all&&mod::trapopts::syncOf(d.action.options,d.action.kind==jobs::ActionKind::Spawn?d.action.spawn:std::string())=="authority";
#ifdef MUTANT_JOB_TRAP_COPY_KEPT
            if(!d.remote)   // the mutant: a convoy member's copy is never cleaned up here
#endif
            traps_.push_back(k);
            spawns_.push_back({d.action.kind==jobs::ActionKind::BossTrap?"catcherat":d.action.kind==jobs::ActionKind::Spawn?"spawn":"mulereinforce",k});if(spawns_.size()>8192)spawns_.pop_front();}}
}
// The stage a convoy member's trap fired in: the convoy's, which this runner may not have taken yet (its stage moves on
// the next sample; the member's StageDone came before the trigger).
void Glue::late(const jobaction::Facts& f,uint64_t now,const jobs::Point& here){
    if(later_.empty()||!runner_)return;
    const auto st=runner_->state();if(st!=jobs::State::Running){if(st!=jobs::State::Suspended)later_.clear();return;}
    for(size_t i=0;i<later_.size();){auto& l=later_[i];
        if(runner_->trapOver(l.d.trigger)||(l.stage<remoteStage()&&l.d.action.options.get("until.after")!="run")){later_.erase(later_.begin()+long(i));continue;}
        if(l.wait==Wait::Held?lies_||cannotNow(f):l.wait==Wait::Unseen?!others_.count(l.d.from):route::ground(here,l.d.action.at)>l.range){++i;continue;}
        jobs::Out o;auto d=l.d;
        // What it still has to wait, not all of it again.
        if(const int wait=d.action.options.number("wait",0)){const int left=wait-int((now-std::min(now,l.at))/1000);auto& set=d.action.options.set;
            set.erase(std::remove_if(set.begin(),set.end(),[](const auto& x){return x.first=="wait";}),set.end());if(left>0)trapopts::put(d.action.options,"wait",std::to_string(left));}
        log_.push_back(std::string("JOB trap ")+jobs::actionName(d.action.kind)+": he is "+(l.wait==Wait::Held?"up":l.wait==Wait::Unseen?"in sight":"near")+" now, set off "+std::to_string((now-std::min(now,l.at))/1000)+" s ago\n");
        later_.erase(later_.begin()+long(i));o.actions.push_back(d);handle(o,f,now,here);}
}
unsigned Glue::remoteStage() const {return std::max<unsigned>(runner_->stage(),unsigned(runner_->convoy().stagesDone()));}
unsigned Glue::trapStage(unsigned trigger,unsigned fired) const {
    unsigned stage=fired;
#ifndef MUTANT_JOB_TRAP_DEFEAT_STAGE
    const auto& j=runner_->job();
    if(trigger<j.triggers.size())
        for(unsigned s=fired;s<j.stages.size();++s)
            for(const auto& o:j.stages[s].objectives)if(o.kind==jobs::ObjectiveKind::Defeat&&o.trigger==j.triggers[trigger].id)stage=s;
#else
    (void)trigger;   // the mutant: the stage it fired in only, so the sample that ends it gives the trap back at once
#endif
    return stage;
}
std::vector<Glue::SteerTrap> Glue::steerTraps() const {
    std::vector<SteerTrap> v;
    if(!runner_||runner_->mode()!=jobs::Mode::Coop||!runner_->team())return v;
    for(const auto& k:traps_){
        if(k.kind!=jobs::ActionKind::Spawn||!k.key||!k.all)continue;
        const auto fired=runner_->convoy().fired(k.trigger);
        const uint64_t setOff=fired?fired->second:self_;
#ifndef MUTANT_JOB_STEER_OWNER_SELF
        v.push_back({k.trigger,k.key,runner_->team(),k.owner=="host"?host():setOff});
#else
        v.push_back({k.trigger,k.key,runner_->team(),self_});   // the mutant: every game believes it owns the trap
#endif
    }
    return v;
}
// What the others send stands once for each trigger: ten runners past one checkpoint are not ten camps.
bool Glue::sentAlready(const jobs::Dispatch& d) const {
    for(auto& k:traps_)if(k.trigger==d.trigger&&k.remote)return true;
    for(auto& l:later_)if(l.d.trigger==d.trigger)return true;
    return false;}
void Glue::Way::at(const jobs::Point& p){
    const double dx=p.x-from.x,dz=p.z-from.z,l=std::hypot(dx,dz);
    if(begun&&l<2)return;
    if(begun&&l<100){x=dx/l;z=dz/l;}
    from=p;begun=true;}
void Glue::others(std::map<uint64_t,jobs::Point> at){
    for(auto i=ways_.begin();i!=ways_.end();)i=at.count(i->first)?std::next(i):ways_.erase(i);
    for(auto& [id,p]:at){ways_[id].at(p);if(runner_)runner_->sees(id,p);}
    others_=std::move(at);}
bool Glue::toRunner(jobs::Dispatch& d,const jobs::Point& here) const {
    if(d.action.kind!=jobs::ActionKind::Spawn||!d.action.options.has("near"))return true;
    jobs::Point from=here;const Way* way=&way_;
    if(d.remote&&d.from&&d.from!=self_&&d.action.options.get("games")!="rival"){const auto i=others_.find(d.from);if(i==others_.end())return false;from=i->second;if(const auto w=ways_.find(d.from);w!=ways_.end())way=&w->second;}
    const double metres=d.action.options.number("near",0);double x=way->x,z=way->z;
    if(const auto to=runner_->target())if(const double l=route::ground(from,to->second);l>=5){x=(to->second.x-from.x)/l;z=(to->second.z-from.z)/l;}
    // Several of one trigger stand beside each other, not in each other: a little to the right, a little to the left.
    unsigned before=0;if(const auto& j=runner_->job();d.trigger<j.triggers.size())for(auto& a:j.triggers[d.trigger].actions){if(a.object==d.action.object&&a.spawn==d.action.spawn&&route::ground(a.at,d.action.at)==0)break;before+=a.kind==jobs::ActionKind::Spawn&&a.options.has("near")&&!j.triggers[d.trigger].pick;}
    const double turn=double((before+1)/2)*(before%2?25:-25)*3.14159265358979/180;
    jobs::Point at=from;at.x+=metres*(x*std::cos(turn)+z*std::sin(turn));at.z+=metres*(z*std::cos(turn)-x*std::sin(turn));
    if(floor_)if(const auto y=floor_(at))at.y=*y;
    d.action.at=at;auto& set=d.action.options.set;set.erase(std::remove_if(set.begin(),set.end(),[](const auto& o){return o.first=="near";}),set.end());
    return true;}
bool Glue::makesHere(const jobs::Dispatch& d,double away,std::string& why) const {
    const std::string games=d.action.options.get("games");
    if(games=="trigger"){if(d.remote){why="games trigger: the game of who set it off";return false;}return true;}
    if(games=="host"){
#ifndef MUTANT_JOB_GAMES_ANY
        if(host()!=self_){why="games host: the convoy's host makes it";return false;}
#endif
        return true;}
    if(games=="player"){const std::string name=d.action.options.get("player");
        auto lower=[](std::string x){for(auto& c:x)c=char(std::tolower(static_cast<unsigned char>(c)));return x;};
#ifndef MUTANT_JOB_GAMES_ANY
        if(selfName_.empty()||lower(selfName_)!=lower(name)){why="games player: "+name+"'s game makes it";return false;}
#endif
        return true;}
    if(games=="nearest"&&runner_&&jobs::racing(runner_->mode()))return true;   // (in a race the others never hear of it: his alone, as one that says nothing)
    if(games=="nearest"){   // whoever of them is nearest its place, of those who still play. Two games never see the same place at the same moment: when it is close both make it rather than neither
        const auto with=runner_?runner_->playing():std::set<uint64_t>{};
        for(const auto& [id,at]:others_){if(id==self_||!with.count(id))continue;const double nearer=away-route::ground(at,d.action.at);
#ifndef MUTANT_JOB_NEAREST_NEITHER
            const bool his=nearer>NearestClearMetres||(std::fabs(nearer)<=NearestClearMetres/2&&id<self_);
#else
            const bool his=nearer>NearestClearMetres/2||id<self_;
#endif
            if(his){why="games nearest: another player is nearer";return false;}}
        return true;}
    const bool race=runner_&&jobs::racing(runner_->mode());
    if(games=="all"||(games=="rival"&&!race)){   // every member near (rival outside a race: there are no others to send it to), bosses too: each game its own copy at the same place
        const double range=double(d.action.options.number("range",300));
        if(d.remote&&!(away<=range)){char b[64];std::snprintf(b,sizeof b,"%.0f m from its place, range %.0f m",away,range);why=b;return false;}
        return true;}
    if(games=="rival"){   // from a runner to the others: never in his own game, but when nobody else is there to get it (he tries it out)
        if(!d.remote){if(!runner_->others())return true;why="games rival: the other runners get it";return false;}
        if(sentAlready(d)){why="games rival: one of it stands here";return false;}
        const double range=double(d.action.options.number("range",300));
        if(!(away<=range)){char b[64];std::snprintf(b,sizeof b,"%.0f m from its place, range %.0f m",away,range);why=b;return false;}
        return true;}
    why="games "+games+" is not built";return false;
}
void Glue::trapSync(const jobs::TrapSync& t){
    for(auto it=traps_.begin();it!=traps_.end();){
        if(it->kind!=jobs::ActionKind::Spawn||it->trigger!=t.trigger||!it->key){++it;continue;}
        if(t.despawn){
#ifndef MUTANT_JOB_BEATEN_VANISHES
            // sync=authority: the members' conditions come from their authorities (enemyhit.h), so this game's copies fall as
            // theirs did and lie until their own group gives them back, like a trap beaten here.
            if(it->authority&&t.cause==jobs::EventKind::TrapCleared){it->clearedElsewhere=true;++it;continue;}
#endif
            const char* why=t.cause==jobs::EventKind::TrapCleared?" (the convoy's: beaten in a member's game)"
                           :t.cause==jobs::EventKind::TrapDespawned?" (the convoy's: despawned in a member's game)"
                           :" (the convoy's: given back by its lifetime in a member's game)";
            cleanup(*it,why);it=traps_.erase(it);continue;}
        if(t.member>=0)post(jobaction::trapLife(it->key,unsigned(t.member),unsigned(t.percent)),"shared life of a spawn trap");
        ++it;}
}
void Glue::post(const jobaction::Line& l,const std::string& what,bool visit,uint32_t key){
    posts_.push_back({l.file,l.text,visit,key});
    posted_.push_back(l.file+" "+l.text);if(posted_.size()>PostsKept)posted_.erase(posted_.begin());
    log_.push_back("JOB action "+what+" -> "+l.file+" "+l.text+(visit?" (if this game shows the fight)":"")+"\n");
}
void Glue::cleanup(const Trap& k,const std::string& why){
    if(k.arena){   // the arena driver ends the fight and gives the arena back once nothing wants it (arenaWant)
        arenaFights_.erase(k.serial);
        posted_.push_back("arena release");if(posted_.size()>PostsKept)posted_.erase(posted_.begin());
        log_.push_back("JOB cleanup of boss_trap (titan or whale, fight "+std::to_string(k.serial)+")"+why+": the arena driver ends the fight and gives the arena back\n");return;}
    if(auto l=jobaction::cleanup(k.kind,k.key))post(*l,"cleanup of "+std::string(jobs::actionName(k.kind))+(k.visit?" (from the convoy)":"")+why,k.visit);
}
void Glue::cleanupTraps(const std::string& why){
    for(auto& k:traps_)cleanup(k," ("+why+")");
    traps_.clear();later_.clear();
}
void Glue::postRefused(const Post& p,const std::string& why){
#ifndef MUTANT_JOB_POST_REFUSED_SILENT
    const std::string verb=p.text.substr(0,p.text.find(' '));
    if(verb=="spawn"||verb=="mulereinforce"||verb=="catcherat")spawnResult(verb,why,p.key);
#else
    (void)p;(void)why;
#endif
}
void Glue::spawnResult(const std::string& verb,const std::string& refused,uint32_t key){
    for(auto it=spawns_.begin();it!=spawns_.end();++it){
        if(it->first!=verb)continue;
#ifndef MUTANT_JOB_SPAWN_RESULT_ANY
        if(key&&it->second.key!=key)continue;
#endif
        const Trap k=it->second;spawns_.erase(it);
        if(refused.empty()){log_.push_back("JOB trap "+verb+" ran\n");return;}
        log_.push_back(std::string("JOB trap ")+jobs::actionName(k.kind)+" refused by the game: "+refused+"\n");say("They did not come: "+refused+".",true);
        refused_.push_back(std::string(jobs::actionName(k.kind))+": "+refused);if(refused_.size()>PostsKept)refused_.erase(refused_.begin());
        for(auto t=traps_.begin();t!=traps_.end();++t)if(t->kind==k.kind&&t->trigger==k.trigger&&t->key==k.key){traps_.erase(t);break;}   // nothing to clean up
        if(k.kind==jobs::ActionKind::Spawn&&!k.remote)notMade(k.trigger,refused);
        if(runner_&&k.kind==jobs::ActionKind::BossTrap){jobs::Out o;runner_->trapRefused(k.trigger,refused,o);for(auto& n:o.notes)log_.push_back("JOB "+n.text+"\n");}
        return;}
}
ArenaWant Glue::arenaWant(const jobs::Point& here,double preloadMetres){
    const auto w=arenaWants(here,preloadMetres);
    for(auto& x:w)if(x.fight)return x;
    for(auto& x:w)if(x.on)return x;
    return {};
}
std::array<ArenaWant,2> Glue::arenaWants(const jobs::Point& here,double preloadMetres){
    std::array<ArenaWant,2> out;
    if(!runner_){preloading_.clear();return out;}
    auto index=[](const std::string& boss){return boss=="whale"?size_t(1):size_t(0);};
    for(auto& [serial,w]:arenaFights_)out[index(w.boss)]=w;
    const auto st=runner_->state();
    if(!arenaOk_||!(preloadMetres>0)||!(st==jobs::State::Loaded||st==jobs::State::Ready||st==jobs::State::Held||st==jobs::State::Running)){preloading_.clear();return out;}
    const auto& j=runner_->job();ArenaWant best;double nearest=0;
    for(unsigned t=0;t<j.triggers.size();++t){
        const auto& g=j.triggers[t];
        if(g.once&&(runner_->convoy().firedBy(t,self_)||(runner_->mode()==jobs::Mode::Coop&&runner_->convoy().fired(t))))continue;   // fired: not ahead
        for(const auto& a:g.actions){
            if(a.kind!=jobs::ActionKind::BossTrap||jobs::catcherType(a.boss)||!jobs::arenaType(a.boss)||out[index(a.boss)].fight)continue;
            const double d=route::ground(here,a.at);
            if(!(d<=preloadMetres+(a.boss==preloading_?PreloadSlackMetres:0))||(best.on&&d>=nearest))continue;
            best=ArenaWant{true,false,a.boss,a.at,0,t};nearest=d;}}
    preloading_=best.on?best.boss:std::string();
    if(best.on)out[index(best.boss)]=best;
    return out;
}
void Glue::arenaFight(uint32_t serial,bool running,const std::string& why){
    auto it=arenaFights_.find(serial);
    if(!runner_||it==arenaFights_.end())return;
    if(running){arenaRan_.insert(serial);log_.push_back("JOB trap boss_trap "+it->second.boss+": its fight runs (fight "+std::to_string(serial)+")\n");return;}
    const unsigned trigger=it->second.trigger;const std::string boss=it->second.boss;arenaFights_.erase(it);
    for(auto t=traps_.begin();t!=traps_.end();++t)if(t->arena&&t->serial==serial){traps_.erase(t);break;}   // nothing of it to clean up but the arena (arenaWant)
    say((arenaRan_.erase(serial)?"The trap's fight is over (boss_trap ":"The trap did not start (boss_trap ")+boss+"): "+why+".",true);
    refused_.push_back("boss_trap "+boss+": "+why);if(refused_.size()>PostsKept)refused_.erase(refused_.begin());
    jobs::Out o;runner_->trapRefused(trigger,why,o,boss);for(auto& n:o.notes)log_.push_back("JOB "+n.text+"\n");
}
void Glue::fallTick(const jobs::Sample& s,uint64_t now){
    for(auto it=traps_.begin();it!=traps_.end();){
        if(!it->clearedElsewhere){++it;continue;}
        if(!it->clearedAt)it->clearedAt=now;
        const auto seen=s.spawns.find(it->trigger);
        if(seen!=s.spawns.end()&&(seen->second.cleared||seen->second.gone||seen->second.despawned)){it->clearedElsewhere=false;it->clearedAt=0;++it;continue;}   // they fell (they lie and are given back as any beaten trap's)
#ifndef MUTANT_JOB_BEATEN_STANDS
        if(now>=it->clearedAt+FallMs){cleanup(*it," (the convoy's: beaten in a member's game, its members there gone)");it=traps_.erase(it);continue;}
#endif
        ++it;}
}
void Glue::tick(const jobs::Sample& s,const jobaction::Facts& f,uint64_t now){
    if(!runner_)return;
    last_=s;hostileOk_=f.hostile;hostileLevel_=hostiledmg::of(f.hostileLevel,jobs::shoots(runner_->job()));hostileHitCap_=f.hostileHitCap;hostileBudget_=f.hostileBudget;hostileRoundBlood_=f.hostileRoundBlood;down_=f.down;runner_->faction(f.faction);
    arenaOk_=f.arenaBosses&&f.spawner&&f.cargoCommands&&jobaction::tierOf(jobs::ActionKind::BossTrap)<=f.limit;
    lies_=s.vitals==jobs::Vitals::Caught||s.vitals==jobs::Vitals::Down||s.vitals==jobs::Vitals::Dead;
    if(s.inWorld)way_.at(s.at);
    if(starter_==Nobody){auto known=runner_->players();for(auto& o:others_)known.insert(o.first);if(const auto who=startedBy(known))starter_=*who;}
    for(auto& o:pending_){handle(o,f,now,s.at);}pending_.clear();
    late(f,now,s.at);
    fallTick(s,now);
    if(auto line=countdown_.tick(now,runner_->job().name)){if(drawn_)log_.push_back("JOB countdown: "+clean(*line)+"\n");else say(*line);}
    if(askedAt_&&now>askedAt_+3000){askedAt_=0;say("No answer: this server cannot start jobs together.",true);}
    jobs::Out o;runner_->feed(s,o);handle(o,f,now,s.at);
    // A trap that did not start, with none of its other groups made: a run that needs it beaten cannot be finished.
    if(!notMade_.empty()){auto none=std::move(notMade_);notMade_.clear();
        for(auto& [t,why]:none){bool made=false;for(auto& k:traps_)made|=k.kind==jobs::ActionKind::Spawn&&k.trigger==t;
            if(!made){jobs::Out r;runner_->spawnRefused(t,why,r);handle(r,f,now,s.at);}}}
    const auto st=runner_->state();
    // Traps: cleaned up when the stage they fired in is over, or the run is.
    {const bool over=st==jobs::State::Finished||st==jobs::State::Failed||st==jobs::State::Abandoned;
#ifdef MUTANT_JOB_CLEANUP_SKIPPED
     const bool end=st==jobs::State::Finished;   // the mutant: a failed or abandoned run leaves its traps behind
#else
     const bool end=over;
#endif
     std::vector<Trap> keep;
#ifndef MUTANT_JOB_RUN_TRAP_STAGE
     for(auto& k:traps_){if(end||(runner_->stage()>k.stage&&!k.run))cleanup(k,"");else keep.push_back(k);}
#else
     for(auto& k:traps_){if(end||runner_->stage()>k.stage)cleanup(k,"");else keep.push_back(k);}
#endif
     traps_=keep;}
    // At the start: JobJoin every 2 s (the others count who is there).
    if((st==jobs::State::Ready||st==jobs::State::Held||(st==jobs::State::Loaded&&!dry_))&&now>=joinAt_+(st==jobs::State::Loaded?uint64_t(10000):jobs::JoinEveryMs)){joinAt_=now;
        queue({bc::SignalKind::JobJoin,digest32_,bc::jobTarget(st==jobs::State::Held?runner_->team():0,uint8_t(runner_->mode()),stateCode(st),0)});}
    // A run others may come into says so (the server's list has it), at once when it begins.
    if(st==jobs::State::Running&&lastState_==jobs::State::Held)joinAt_=0;
    if(st==jobs::State::Running&&!dry_&&runner_->team()&&runner_->joinable()&&now>=joinAt_+JoinRunningMs){joinAt_=now;
        queue({bc::SignalKind::JobJoin,digest32_,bc::jobTarget(runner_->team(),uint8_t(runner_->mode()),stateCode(st),0)});}
    if(!again_.empty()&&out_.empty()&&now>=againAt_+AgainEveryMs){againAt_=now;queue(again_.front());again_.pop_front();}
    // Who came later: what the convoy has set off by now is his too (later_), and nobody there means it is over.
    if(runner_->isLate()&&st==jobs::State::Running){
        if(lastState_==jobs::State::Held&&runner_->mode()==jobs::Mode::Coop){const auto& j=runner_->job();
            for(unsigned t=0;t<j.triggers.size();++t)if(j.triggers[t].who!=jobs::Who::Each&&runner_->convoy().fired(t)&&!runner_->trapOver(t))
                for(auto& a:j.triggers[t].actions)if(runner_->does(t,size_t(&a-j.triggers[t].actions.data()))&&a.kind==jobs::ActionKind::Spawn&&later_.size()<LaterMax){
                    jobs::Dispatch d;d.trigger=t;d.action=runner_->sized(t,a);const auto games=d.action.options.get("games");if(!games.empty()&&games!="all")continue;d.remote=true;d.from=runner_->convoy().fired(t)->second;later_.push_back({d,double(a.options.number("range",300)),trapStage(t,remoteStage()),0,a.options.has("near")?Wait::Unseen:Wait::Far});}}
        if(!runner_->others()&&runner_->elapsed()&&now>=lateAt_+AloneMs){abandon("the others are done",now);}}
    // The end: JobLeave for the convoy (abandoned 1, failed out 2, finished 3).
    if(!left_&&runner_->team()&&(st==jobs::State::Finished||st==jobs::State::Failed||st==jobs::State::Abandoned)&&
       (lastState_==jobs::State::Running||lastState_==jobs::State::Suspended)){
        leave(st==jobs::State::Abandoned?1:st==jobs::State::Failed?2:3);
        char b[160];std::snprintf(b,sizeof b,"JOB result %s %llu ms%s%s\n",jobs::stateName(st),(unsigned long long)runner_->result(),runner_->casesVerified()?"":", cases unverified",
                                    runner_->reason().empty()?"":(" ("+clean(runner_->reason())+")").c_str());
        log_.push_back(b);
        if(runner_->mode()==jobs::Mode::Hostile){log_.push_back("JOB hostile score "+scoreJson()+"\n");say("Hostile result: "+std::to_string(landedOut_)+" hits landed, "+std::to_string(hitsLanded_)+" taken.");}}
    if(st!=lastState_&&st==jobs::State::Finished&&!mine_.finished&&!jobs::pointsOf(runner_->job())){mine_.finished=true;mine_.finishedAt=beganAt_?beganAt_+runner_->result():now;}
    if(st!=lastState_&&st==jobs::State::Finished&&jobs::pointsOf(runner_->job()))outcomeAt_=now+(standings_.empty()?0:LastWordMs);   // what the others had in their last second is on its way
    if(outcomeAt_&&now>=outcomeAt_){outcomeAt_=0;if(st==jobs::State::Finished)say(outcome());}
    if(st!=lastState_&&(st==jobs::State::Failed||st==jobs::State::Abandoned)){mine_.out=true;mine_.outAt=now;}
    if(st==jobs::State::Running&&lastState_!=jobs::State::Running&&lastState_!=jobs::State::Suspended)beganAt_=now-std::min(now,runner_->elapsed());
    for(unsigned at=0;at<runner_->job().stages.size()&&at<=runner_->stage();++at)   // what has been brought, for whoever reads the log
        for(unsigned i=0;i<runner_->job().stages[at].objectives.size();++i){
            const auto& o=runner_->job().stages[at].objectives[i];if(o.kind!=jobs::ObjectiveKind::Deliver)continue;
            const std::pair<unsigned,unsigned> n{runner_->broughtTo(at,i),runner_->broughtBy(at,i,self_)};auto& said=broughtSaid_[{at,i}];if(n==said)continue;
            said=n;log_.push_back("JOB brought "+std::to_string(n.first)+" of "+std::to_string(o.cases)+(o.all?" each":"")+" to "+clean(o.to)+", "+std::to_string(n.second)+" by him\n");}
    if(st!=lastState_){log_.push_back(std::string("JOB state ")+jobs::stateName(lastState_)+" -> "+jobs::stateName(st)+"\n");lastState_=st;}
    if(jobs::pointsOf(runner_->job())&&jobs::racing(runner_->mode())&&runner_->pointsRival()/5!=rivalSaid_/5){rivalSaid_=runner_->pointsRival();log_.push_back("JOB points "+std::to_string(runner_->points())+", best rival "+std::to_string(rivalSaid_)+", together "+std::to_string(runner_->pointsTeam())+"\n");}
    if(const unsigned n=runner_->sides();n&&st==jobs::State::Running){   // a team match: whose side, and its score with the best other's
        const std::array<unsigned,3> seen{runner_->side(),runner_->pointsMine()/5,runner_->pointsRival()/5};
        if(seen!=sideSaid_){sideSaid_=seen;log_.push_back("JOB side "+std::to_string(seen[0])+" of "+std::to_string(n)+" has "+std::to_string(runner_->pointsMine())+", best other "+std::to_string(runner_->pointsRival())+"\n");}}
    keepEnd(now);
    marks_.erase(std::remove_if(marks_.begin(),marks_.end(),[&](const Mark& m){return now>=m.until;}),marks_.end());
}
std::string Glue::trackText() const {
    if(!runner_||runner_->track().empty())return {};
    jobs::Track k;k.digest32=digest32_;k.claimedMs=runner_->result();k.points=runner_->track();
    try{return jobs::encodeTrack(k,runner_->job().start.at);}catch(const std::exception&){return {};}
}
std::vector<Mark> Glue::marks(uint64_t now) const {
    std::vector<Mark> v;if(!runner_)return v;
    const auto st=runner_->state();
    if(st==jobs::State::Finished||st==jobs::State::Failed||st==jobs::State::Abandoned)return v;
    if(auto t=runner_->target())v.push_back({t->second,now+1000,t->first});
    if(runner_->job().finish&&(!runner_->target()||runner_->target()->first!="Finish"))v.push_back({runner_->job().finish->at,now+1000,"Finish"});
    for(auto& m:marks_)if(now<m.until)v.push_back(m);
    return v;
}
std::string Glue::telop(const jobs::Point& here,uint64_t) const {
    if(!runner_)return {};
    const auto& r=*runner_;const auto& j=r.job();const auto st=r.state();
    if(st==jobs::State::Idle||st==jobs::State::Abandoned)return {};
    std::string a=j.name;
    if(j.stages.size()>1&&(st==jobs::State::Running||st==jobs::State::Suspended))a+=" - stage "+std::to_string(std::min<size_t>(r.stage()+1,j.stages.size()))+"/"+std::to_string(j.stages.size());
    if(st==jobs::State::Running||st==jobs::State::Suspended||st==jobs::State::Finished||st==jobs::State::Failed){
        a+=" - "+(st==jobs::State::Finished?route::clock(r.result()):seconds(r.elapsed()));   // running: whole seconds (Caption)
        for(auto& x:j.restrictions)if(x.rule==jobs::Rule::TimeLimit)a+=" (limit "+seconds(uint64_t(x.seconds)*1000)+")";
        if(r.penalty())a+=" +"+seconds(r.penalty());}
    std::string b;
    if(st==jobs::State::Finished&&jobs::pointsOf(j)){const auto [p,n]=place();b=outcome()+(n>2&&p>1?" Place "+std::to_string(p)+" of "+std::to_string(n)+".":std::string())+(verdict_.empty()?std::string():" ("+verdict_+")");}
    else if(st==jobs::State::Finished)b="Finished"+(verdict_.empty()?std::string():": "+verdict_);
    else if(st==jobs::State::Failed)b="Failed: "+r.reason()+(verdict_.empty()?std::string():" ("+verdict_+")");
    else b=r.objectiveLine(here);
    std::string c=r.mode()==jobs::Mode::Coop?"Convoy":r.mode()==jobs::Mode::Race?"Race":"Hostile race";
    if(r.mode()==jobs::Mode::Coop&&r.team())c+=" of "+std::to_string(r.convoy().active().size());
    if(auto [p,n]=place();n>1)c+=" - place "+std::to_string(p)+" of "+std::to_string(n);
    for(auto& x:j.restrictions)if(x.rule==jobs::Rule::NoVehicles)c+=" - no vehicles";
    if(r.mode()==jobs::Mode::Hostile&&(st==jobs::State::Finished||st==jobs::State::Failed))
        c+=" | hits "+std::to_string(landedOut_)+" landed / "+std::to_string(hitsLanded_)+" taken"+(bossKnown_&&bossTotal_>0?" | boss "+std::to_string(int(100*bossOwn_/bossTotal_))+"%":jobs::pointsOf(j)?std::string():std::string(" | boss unknown"));
    return a+"\n"+b+"\n"+c;
}
std::string Glue::statusJson() const {
    std::string o="{\"on\":";
    if(!runner_)return o+"false,\"state\":\"idle\"}";
    const auto& r=*runner_;const auto& j=r.job();
    o+="true,\"state\":\""+std::string(jobs::stateName(r.state()))+"\",\"id\":\""+clean(j.id)+"\",\"version\":"+std::to_string(j.version)+",\"digest\":\""+digestHex_+"\"";
    o+=",\"mode\":\""+std::string(jobs::modeName(r.mode()))+"\",\"stage\":"+std::to_string(r.stage())+",\"stages\":"+std::to_string(j.stages.size());
    o+=",\"elapsed_ms\":"+std::to_string(r.elapsed())+",\"result_ms\":"+std::to_string(r.result())+",\"penalty_ms\":"+std::to_string(r.penalty());
    o+=",\"reason\":\""+clean(r.reason())+"\",\"team\":"+std::to_string(r.team())+",\"together\":"+(r.together()?"true":"false");
    o+=",\"points\":"+std::to_string(r.points())+",\"points_rival\":"+std::to_string(r.pointsRival())+",\"points_team\":"+std::to_string(r.pointsTeam());
    if(r.sides())o+=",\"side\":"+std::to_string(r.side())+",\"sides\":"+std::to_string(r.sides())+",\"points_side\":"+std::to_string(r.pointsMine());
    o+=",\"members\":"+std::to_string(r.convoy().members().size())+",\"active\":"+std::to_string(r.convoy().active().size());
    o+=",\"events_out\":"+std::to_string(eventsOut_)+",\"events_in\":"+std::to_string(eventsIn_)+",\"queued\":"+std::to_string(out_.size())+",\"dropped\":"+std::to_string(dropped_);
    o+=",\"arena_fight\":"+std::to_string(arenaFights_.empty()?0:arenaFights_.begin()->second.serial)+",\"arena_fights\":"+std::to_string(arenaFights_.size())+",\"arena_preload\":\""+clean(preloading_)+"\"";
    o+=",\"arena_step\":"+std::to_string(r.arenaStep())+",\"breaches\":"+std::to_string(r.breaches().size())+",\"cases_verified\":"+(r.casesVerified()?"true":"false");
    auto list=[&](const std::vector<std::string>& v){std::string s="[";for(size_t i=0;i<v.size();++i)s+=std::string(i?",":"")+"\""+clean(v[i])+"\"";return s+"]";};
    o+=",\"fired\":"+list(r.firedIds())+",\"posted\":"+list(posted_)+",\"refused\":"+list(refused_);
    std::vector<std::string> cps;for(unsigned c=0;c<j.checkpoints.size();++c)if(r.convoy().reachedAny(c)||r.convoy().reached(c,self_))cps.push_back(j.checkpoints[c].id);
    o+=",\"reached\":"+list(cps)+",\"verdict\":\""+clean(verdict_)+"\"";
    if(const auto& e=r.story()){
        o+=",\"story\":{\"entry\":\""+clean(e->id)+"\",\"kind\":\""+(e->kind==jobs::StoryKind::BossReplay?"boss_replay":"standard_order")+"\",\"done\":"+(r.storyDone()?"true":"false");
        if(order_.id())o+=",\"order\":"+std::to_string(order_.id())+",\"order_state\":\""+(order_.seen()&&order_.last().found?orderStateName(order_.last().state):std::string("unread"))+"\",\"order_ready\":\""+clean(order_.ready())+"\",\"asked\":"+(order_.asked()?"true":"false")+",\"started\":"+(order_.started()?"true":"false");
        o+="}";}
    {auto [p,n]=place();o+=",\"place\":"+std::to_string(p)+",\"field\":"+std::to_string(n);}
    o+=",\"score\":"+scoreJson();
    o+=",\"hostile\":{\"on\":"+std::string(r.mode()==jobs::Mode::Hostile&&hostileOk_?"true":"false")+",\"shoves\":"+std::to_string(shoves_)+",\"landed_out\":"+std::to_string(landedOut_)
      +",\"hits_in\":"+std::to_string(hitsIn_)+",\"hits_landed\":"+std::to_string(hitsLanded_)+",\"hits_refused\":"+std::to_string(hitsRefused_)
      +",\"immune_until\":"+std::to_string(hostileGate_.immuneUntil())+",\"why\":\""+clean(hostileWhy_)+"\"}}";
    return o;
}
void Glue::bossTotals(double own,double total,bool known){
    if(!std::isfinite(own)||!std::isfinite(total)||own<0||total<own)return;
    if(bossPrimed_&&runner_&&runner_->mode()==jobs::Mode::Hostile&&(runner_->state()==jobs::State::Running||runner_->state()==jobs::State::Suspended)){
        bossOwn_+=std::max(0.0,own-bossPrevOwn_);bossTotal_+=std::max(0.0,total-bossPrevTotal_);bossKnown_|=known;}
    bossPrevOwn_=own;bossPrevTotal_=total;bossPrimed_=true;
}
std::string Glue::scoreJson() const {
    if(!runner_||runner_->mode()!=jobs::Mode::Hostile)return "null";
    const auto ms=runner_->state()==jobs::State::Finished?runner_->result():runner_->elapsed();
    const auto own=uint64_t(std::llround(bossOwn_*1000)),total=std::max(own,uint64_t(std::llround(bossTotal_*1000)));
    return "{\"hits_landed\":"+std::to_string(landedOut_)+",\"hits_taken\":"+std::to_string(hitsLanded_)+",\"boss_damage_milli\":"+std::to_string(own)+",\"boss_total_milli\":"+std::to_string(total)+",\"boss_share_bp\":"+(bossKnown_&&total?std::to_string(own*10000/total):std::string("null"))+",\"ms\":"+std::to_string(ms)+"}";
}
// ---- Hostile mode and a race's places (hostile.h) -----------------------------------------------------------------
void Glue::mine(const jobs::TeamEvent& e){
    if(runner_&&jobs::pointsOf(runner_->job())){
        if(e.kind==jobs::EventKind::Points&&runner_->points()/5!=mine_.score/5)log_.push_back("JOB points "+std::to_string(runner_->points())+", best rival "+std::to_string(runner_->pointsRival())+", together "+std::to_string(runner_->pointsTeam())+"\n");
        mine_.score=runner_->points();return;}
    if(e.kind==jobs::EventKind::Checkpoint||e.kind==jobs::EventKind::StageDone){++mine_.score;mine_.scoreAt=beganAt_+runner_->elapsed();}}
void Glue::standing(uint64_t source,jobs::EventKind k,uint16_t seq,uint16_t arg,uint64_t now){
    if(source==self_)return;
    if(seq&&!standSeen_.insert({source,seq}).second)return;   // a repeated event counts once
    auto& r=standings_[source];
    if(runner_&&jobs::pointsOf(runner_->job())){   // a points match: only the points place him, whoever ends it
        if(k==jobs::EventKind::Points)r.score=std::max<unsigned>(r.score,arg);else if(k==jobs::EventKind::Failed)r.out=true;
        return;}
    if(k==jobs::EventKind::Checkpoint||k==jobs::EventKind::StageDone){++r.score;r.scoreAt=now;}
    else if(k==jobs::EventKind::Finished&&!r.finished&&!r.out){r.finished=true;r.finishedAt=arg&&arg!=0xffff&&beganAt_?beganAt_+uint64_t(arg)*100:now;}
    else if(k==jobs::EventKind::Failed&&!r.finished){if(!r.out)r.outAt=now;r.out=true;}}
std::string Glue::nameOf(const jobs::Runner::Score& x) const {
    if(runner_&&runner_->sides())return jobs::sideName(runner_->job(),x.side);
    if(x.mine)return selfName_.empty()?"You":selfName_;
    const auto it=names_.find(x.player);return it==names_.end()?"A player":it->second;}
std::string Glue::outcome() const {
    const auto v=runner_?runner_->scores():std::vector<jobs::Runner::Score>{};if(v.empty())return {};
    const auto n=[](unsigned p){return std::to_string(p)+(p==1?" point":" points");};
    if(!jobs::racing(runner_->mode())){unsigned all=0;for(auto& x:v)all+=x.points;return n(all)+" together.";}
    if(v.size()<2)return n(v[0].points)+".";
    if(v[0].points==v[1].points)return "A draw at "+n(v[0].points)+".";
    const std::string to=n(v[0].points)+" to "+std::to_string(v[1].points)+".";
    if(v[0].mine)return (runner_->sides()?"Your side wins, ":"You win, ")+to;
    unsigned mine=0;for(auto& x:v)if(x.mine)mine=x.points;
    return nameOf(v[0])+" wins, "+n(v[0].points)+" to "+std::to_string(mine)+".";}
std::pair<unsigned,unsigned> Glue::place() const {
    if(!runner_||!jobs::racing(runner_->mode())||!runner_->team()||standings_.empty())return {0,0};
    if(runner_->sides())return runner_->sidePlace();
    return {hostile::place(mine_,standings_),hostile::field(standings_)};}
std::vector<Glue::Runner_> Glue::field() const {
    std::vector<Runner_> v;if(!runner_||!jobs::racing(runner_->mode())||!runner_->team()||standings_.empty()||jobs::pointsOf(runner_->job()))return v;
    auto add=[&](const hostile::Standing& s,const std::string& name,bool mine){Runner_ r;r.name=name;r.done=s.score;r.finished=s.finished;r.out=s.out;r.mine=mine;
        r.ms=s.finished?mine?runner_->result():s.finishedAt>beganAt_?s.finishedAt-beganAt_:0:s.out&&s.outAt>beganAt_&&beganAt_?s.outAt-beganAt_:0;v.push_back(std::move(r));};
    add(mine_,selfName_.empty()?"You":selfName_,true);for(auto& [id,s]:standings_){const auto it=names_.find(id);add(s,it==names_.end()?"A player":it->second,false);}
    const bool last=jobs::outlastOf(runner_->job());   // the last one standing: who was in it longer comes first
    std::stable_sort(v.begin(),v.end(),[last](const Runner_& a,const Runner_& b){const int x=a.finished?0:a.out?2:1,y=b.finished?0:b.out?2:1;return x!=y?x<y:x==0?a.ms<b.ms:x==2&&last?a.ms>b.ms:a.done>b.done;});
    return v;}
hostile::Facts Glue::hostileFacts() const {
    hostile::Facts f;f.optedIn=hostileOk_;f.damage=hostileLevel_;f.hitCap=hostileHitCap_;f.budget=hostileBudget_;f.roundBlood=hostileRoundBlood_;
    if(!runner_)return f;
    const auto& r=*runner_;f.hostileRun=r.mode()==jobs::Mode::Hostile;f.running=r.state()==jobs::State::Running;f.team=r.team();
    if(last_){
        f.inWorld=last_->inWorld;f.down=down_||last_->vitals==jobs::Vitals::Down||last_->vitals==jobs::Vitals::Caught||last_->vitals==jobs::Vitals::Dead;
        auto inside=[&](const jobs::Point& c,unsigned radius){const double dx=last_->at.x-c.x,dz=last_->at.z-c.z;return dx*dx+dz*dz<=double(radius)*radius;};
        const auto& j=r.job();bool bases=false;for(auto& a:j.areas)bases|=a.side!=0;   // where there are bases the start is no shelter: nobody comes back to it
        f.safeZone=bases?r.sheltered(self_,last_->at):inside(j.start.at,j.start.radius)||(j.finish&&inside(j.finish->at,j.finish->radius));}
    return f;}
std::set<uint64_t> Glue::rivalIds() const {
    std::set<uint64_t> r;
    if(!runner_||runner_->mode()!=jobs::Mode::Hostile)return r;
    for(auto& [id,st]:standings_)if(!st.out&&!st.finished&&!(runner_&&runner_->sides()&&runner_->side(id)==runner_->side()))r.insert(id);   // his own side is no rival
    return r;}
std::string Glue::shove(const jobs::Point& here,const std::vector<hostile::Rival>& rivals,uint64_t now,bool battery){
    if(!runner_)return "no job loaded";
    const auto& r=*runner_;
    if(r.mode()!=jobs::Mode::Hostile)return "not a hostile race";
    if(!hostileOk_)return "hostile mode is off here";
#ifndef MUTANT_HOSTILE_ACTION_RULE
    if(battery?(!r.job().pvp||!r.job().pvp->battery):(r.job().pvp&&!r.job().pvp->shove))return "action disabled by this job";
#endif
    if(r.state()!=jobs::State::Running)return "the run is not under way";
    if(shoveAt_&&now<shoveAt_+hostile::ShoveEveryMs)return "one shove every 1.5 s";
    const auto runners=rivalIds();
    auto t=hostile::target({here.x,here.y,here.z},rivals,runners);
    if(!t)return "no rival within 3 m";
    if(++shoveSeq_==0)shoveSeq_=1;
    const uint32_t serial=bc::hostileSerial(r.team(),shoveSeq_);
    queue({battery?bc::SignalKind::HostileBattery:bc::SignalKind::HostileHit,serial,*t});shoveAt_=now;++shoves_;shovesOut_[serial]={*t,battery};
    if(shovesOut_.size()>64)shovesOut_.erase(shovesOut_.begin());
    const auto nm=names_.find(*t);
    log_.push_back(std::string("JOB hostile ")+(battery?"battery ":"shove ")+std::to_string(serial)+" at "+(nm!=names_.end()?clean(nm->second):std::to_string(*t))+"\n");
    return {};}
void Glue::hostileSignal(const SignalIn& n,uint64_t now){
    if(!n.name.empty())names_[n.source]=n.name;
    const std::string who=n.name.empty()?(names_.count(n.source)?names_[n.source]:"player "+std::to_string(n.source)):n.name;
    if(n.kind==bc::SignalKind::HostileAck){
        if(!hostileOk_||runner_->state()!=jobs::State::Running)return;
        auto it=shovesOut_.find(n.serial);
        if(it==shovesOut_.end()||it->second.first!=n.source){log_.push_back("JOB hostile answer from "+clean(who)+" ignored: no such shove\n");return;}
        const bool battery=it->second.second;
        shovesOut_.erase(it);++landedOut_;say(std::string("Your ")+(battery?"battery drain":"shove")+" landed on "+who+".");return;}
    ++hitsIn_;
    const bool battery=n.kind==bc::SignalKind::HostileBattery;
#ifndef MUTANT_HOSTILE_ACTION_RULE
    if(battery?(!runner_->job().pvp||!runner_->job().pvp->battery):(runner_->job().pvp&&!runner_->job().pvp->shove)){
        ++hitsRefused_;hostileWhy_="action disabled by this job";log_.push_back(std::string("JOB hostile ")+(battery?"battery":"shove")+" from "+clean(who)+" refused: "+hostileWhy_+"\n");return;}
#endif
    auto why=hostileGate_.accept(n.source,n.serial,hostileFacts(),now);
    if(!why.empty()){++hitsRefused_;hostileWhy_=why;log_.push_back(std::string("JOB hostile ")+(battery?"battery":"shove")+" from "+clean(who)+" refused: "+why+"\n");return;}
    hits_.push_back({n.source,n.serial,who,battery});}
void Glue::landed(const Hit& h,float before,float after){
    ++hitsLanded_;queue({bc::SignalKind::HostileAck,h.serial,h.source});
    char b[160];std::snprintf(b,sizeof b,"JOB hostile %s from %s landed: %s %.0f -> %.0f\n",h.battery?"battery":"shove",clean(h.name).c_str(),h.battery?"battery":"stamina",double(before),double(after));log_.push_back(b);
    say(h.name+(h.battery?" drained your battery.":" shoved you."),true);}
void Glue::missed(const Hit& h,const std::string& why){
    ++hitsRefused_;hostileWhy_=why;log_.push_back(std::string("JOB hostile ")+(h.battery?"battery":"shove")+" from "+clean(h.name)+" not applied: "+clean(why)+"\n");}
}
