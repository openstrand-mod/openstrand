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
bool Glue::load(const std::string& text,const std::string& mode,const jobaction::Facts& f,std::string* why){
    std::optional<jobs::Job> j;std::string w;
    std::string t;for(char c:text)if(c!='\n'&&c!='\r')t+=c;
    if(t.rfind("DSJ1-",0)==0||t.rfind("dsj1-",0)==0)j=jobs::decodePaste(t,&w);
    else if(t.rfind("DSR1-",0)==0||t.rfind("dsr1-",0)==0)j=jobs::importRoute(t,&w);
    else j=jobs::parse(text,&w);
    if(!j){if(why)*why=w;return false;}
    jobs::Mode m=j->modes.front();
    if(mode=="coop")m=jobs::Mode::Coop;else if(mode=="race")m=jobs::Mode::Race;else if(!mode.empty()){if(why)*why="the mode is coop or race";return false;}
    if(!j->has(m)){if(why)*why=std::string("this job has no ")+(m==jobs::Mode::Coop?"convoy":"race")+" mode";return false;}
    if(auto no=jobaction::Gate::allowed(*j,f);!no.empty()){if(why)*why="not on this server: "+no;return false;}
    if(runner_&&(runner_->state()==jobs::State::Running||runner_->state()==jobs::State::Suspended))abandon("another job was loaded",0);
    cleanupTraps("another job was loaded");spawns_.clear();
    digest32_=jobs::digest32(*j);digestHex_=jobs::digestHex(*j);
#ifndef MUTANT_JOB_RUN_SERIAL
    ++serial_;
#endif
    runner_=std::make_unique<jobs::Runner>(*j,self_,m);gate_=jobaction::Gate();marks_.clear();joiners_.clear();joined_.clear();countdown_=route::Countdown();
    posted_.clear();refused_.clear();left_=false;askedAt_=0;lastState_=jobs::State::Loaded;own_.clear();verdict_.clear();
    say(j->name+" loaded ("+(m==jobs::Mode::Coop?"convoy":"race")+", "+std::to_string(j->stages.size())+(j->stages.size()==1?" stage":" stages")+"). Go to its start.");
    log_.push_back("JOB loaded "+clean(j->id)+" v"+std::to_string(j->version)+" digest "+digestHex_+" tier "+jobs::tierName(jobs::tier(*j))+"\n");
    return true;
}
void Glue::abandon(const std::string& why,uint64_t){
    if(!runner_){return;}jobs::Out o;runner_->abandon(why,o);cleanupTraps(why.empty()?std::string("abandoned"):why);
    for(auto& n:o.notes)say(n.text,n.warning);
    for(auto& e:o.send){queue({bc::SignalKind::JobEvent,digest32_,bc::jobTarget(runner_->team(),uint8_t(e.kind),e.arg,e.seq)});if(own_.size()<4096)own_.push_back({e,runner_->elapsed()});}
}
std::string Glue::go(uint64_t now,bool online){
    if(!runner_)return "no job loaded";
    const auto s=runner_->state();
    if(s==jobs::State::Held||countdown_.armed())return "a countdown runs";
    if(s!=jobs::State::Ready)return s==jobs::State::Loaded?"not at the start":"the run is under way or over";
    size_t here=1;for(auto& [id,at]:joiners_)if(now<at+jobs::JoinFreshMs)++here;
    const auto& j=runner_->job();
    if(runner_->mode()==jobs::Mode::Coop&&here<j.teamMin)return "the convoy needs "+std::to_string(j.teamMin)+" at the start ("+std::to_string(here)+" here)";
    if(online){queue({bc::SignalKind::RaceStart,digest32_,0});askedAt_=now;say("Starting "+j.name+" together...");return {};}
    runner_->hold(now+CountdownMs,jobs::Runner::teamId(self_,digest32_));countdown_.arm(now+CountdownMs,"You");
    log_.push_back("JOB countdown here (offline)\n");return {};
}
void Glue::signal(const SignalIn& n,uint64_t now){
    if(!runner_||n.serial!=digest32_)return;
    if(!n.name.empty())names_[n.source]=n.name;
    switch(n.kind){
    case bc::SignalKind::RaceGo:{
        const std::string who=n.source==self_?std::string("You"):(n.name.empty()?"player "+std::to_string(n.source):n.name);
        if(countdown_.armed()||!runner_->hold(now+CountdownMs,jobs::Runner::teamId(n.source,digest32_))){log_.push_back("JOB start together from "+clean(who)+" ignored\n");return;}
        countdown_.arm(now+CountdownMs,who);askedAt_=0;log_.push_back("JOB start together from "+clean(who)+": convoy "+std::to_string(runner_->team())+"\n");return;}
    case bc::SignalKind::JobJoin:joiners_[n.source]=now;if(bc::jobTeam(n.target))joined_[n.source]=bc::jobTeam(n.target);return;
    case bc::SignalKind::JobEvent:case bc::SignalKind::JobLeave:{
        if(bc::jobTeam(n.target)!=runner_->team()||!runner_->team())return;
#ifndef MUTANT_JOB_MEMBERS_ONLY
        // Only a member's: a player whose JobJoin at the countdown named this convoy (the relay routes the same way).
        {auto m=joined_.find(n.source);if(m==joined_.end()||m->second!=runner_->team())return;}
#endif
        jobs::TeamEvent e;e.player=n.source;
        if(n.kind==bc::SignalKind::JobEvent){e.seq=bc::jobSeq(n.target);e.kind=jobs::EventKind(bc::jobField(n.target));e.arg=bc::jobArg(n.target);}
        else{e.seq=0;e.kind=bc::jobField(n.target)==3?jobs::EventKind::Finished:jobs::EventKind::Failed;e.arg=0xffff;}
        ++eventsIn_;jobs::Out o;runner_->remote(e,o);pending_.push_back(std::move(o));return;}
    default:return;}
}
void Glue::handle(jobs::Out& o,const jobaction::Facts& f,uint64_t now,const jobs::Point& here){
    for(auto& n:o.notes)say(n.text,n.warning);
    for(auto& e:o.send){++eventsOut_;queue({bc::SignalKind::JobEvent,digest32_,bc::jobTarget(runner_->team(),uint8_t(e.kind),e.arg,e.seq)});if(own_.size()<4096)own_.push_back({e,runner_->elapsed()});}
    for(auto& d:o.actions){
        if(d.action.kind==jobs::ActionKind::Marker){marks_.push_back({d.action.at,now+uint64_t(d.action.seconds)*1000,runner_->job().triggers[d.trigger].id});continue;}
        const std::string what=std::string(jobs::actionName(d.action.kind))+(d.remote?" (from the convoy)":"");
        if(d.remote&&(d.action.kind==jobs::ActionKind::BossTrap||d.action.kind==jobs::ActionKind::MuleTrap)){
            // A convoy member's trap (ConvoyTrapMetres): this game's part of it, near the trap's place only.
            const double away=route::ground(here,d.action.at);char b[32];std::snprintf(b,sizeof b,"%.0f m",away);
#ifndef MUTANT_JOB_TRAP_COPY_ANYWHERE
            if(!(away<=ConvoyTrapMetres)){log_.push_back("JOB trap "+what+": "+b+" from its place, not made here\n");continue;}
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
            say("A trap did not run ("+what+"): "+no+".",true);
            if(d.action.kind==jobs::ActionKind::Arena&&d.step==0){jobs::Out r;runner_->arenaRefused(d.trigger,r);for(auto& n:r.notes)say(n.text,n.warning);}
            if(d.action.kind==jobs::ActionKind::BossTrap){jobs::Out r;runner_->trapRefused(d.trigger,no,r);}
            continue;}
        const uint32_t key=d.action.kind==jobs::ActionKind::MuleTrap?nextTrapKey():0;
        auto l=jobaction::line(d.action,d.step,key);if(!l)continue;
        post(*l,what);
#ifndef MUTANT_JOB_TRAP_STAGE_AFTER
        const unsigned own=d.stage;        // the stage it fired in (a checkpoint can fire it and end that stage in one sample)
#else
        const unsigned own=runner_->stage();
#endif
        if(jobaction::cleanup(d.action.kind)){Trap k{d.action.kind,d.trigger,d.remote?remoteStage():own,key};
#ifdef MUTANT_JOB_TRAP_COPY_KEPT
            if(!d.remote)   // the mutant: a convoy member's copy is never cleaned up here
#endif
            traps_.push_back(k);
            spawns_.push_back({d.action.kind==jobs::ActionKind::BossTrap?"catcherat":"mulereinforce",k});if(spawns_.size()>8)spawns_.pop_front();}}
}
// The stage a convoy member's trap fired in: the convoy's, which this runner may not have taken yet (its stage moves on
// the next sample; the member's StageDone came before the trigger).
unsigned Glue::remoteStage() const {return std::max<unsigned>(runner_->stage(),unsigned(runner_->convoy().stagesDone()));}
void Glue::post(const jobaction::Line& l,const std::string& what,bool visit){
    posts_.push_back({l.file,l.text,visit});
    posted_.push_back(l.file+" "+l.text);if(posted_.size()>PostsKept)posted_.erase(posted_.begin());
    log_.push_back("JOB action "+what+" -> "+l.file+" "+l.text+(visit?" (if this game shows the fight)":"")+"\n");
}
void Glue::cleanup(const Trap& k,const std::string& why){
    if(auto l=jobaction::cleanup(k.kind,k.key))post(*l,"cleanup of "+std::string(jobs::actionName(k.kind))+(k.visit?" (from the convoy)":"")+why,k.visit);
}
void Glue::cleanupTraps(const std::string& why){
    for(auto& k:traps_)cleanup(k," ("+why+")");
    traps_.clear();
}
void Glue::spawnResult(const std::string& verb,const std::string& refused){
    for(auto it=spawns_.begin();it!=spawns_.end();++it){
        if(it->first!=verb)continue;
        const Trap k=it->second;spawns_.erase(it);
        if(refused.empty()){log_.push_back("JOB trap "+verb+" ran\n");return;}
        say("The trap did not start ("+std::string(jobs::actionName(k.kind))+"): "+refused+".",true);
        refused_.push_back(std::string(jobs::actionName(k.kind))+": "+refused);if(refused_.size()>PostsKept)refused_.erase(refused_.begin());
        for(auto t=traps_.begin();t!=traps_.end();++t)if(t->kind==k.kind&&t->trigger==k.trigger){traps_.erase(t);break;}   // nothing to clean up
        if(runner_&&k.kind==jobs::ActionKind::BossTrap){jobs::Out o;runner_->trapRefused(k.trigger,refused,o);for(auto& n:o.notes)log_.push_back("JOB "+n.text+"\n");}
        return;}
}
void Glue::tick(const jobs::Sample& s,const jobaction::Facts& f,uint64_t now){
    if(!runner_)return;
    for(auto& o:pending_){handle(o,f,now,s.at);}pending_.clear();
    if(auto line=countdown_.tick(now,runner_->job().name))say(*line);
    if(askedAt_&&now>askedAt_+3000){askedAt_=0;say("No answer: this server cannot start jobs together.",true);}
    jobs::Out o;runner_->feed(s,o);handle(o,f,now,s.at);
    const auto st=runner_->state();
    // Traps: cleaned up when the stage they fired in is over, or the run is.
    {const bool over=st==jobs::State::Finished||st==jobs::State::Failed||st==jobs::State::Abandoned;
#ifdef MUTANT_JOB_CLEANUP_SKIPPED
     const bool end=st==jobs::State::Finished;   // the mutant: a failed or abandoned run leaves its traps behind
#else
     const bool end=over;
#endif
     std::vector<Trap> keep;
     for(auto& k:traps_){if(end||runner_->stage()>k.stage)cleanup(k,"");else keep.push_back(k);}
     traps_=keep;}
    // At the start: JobJoin every 2 s (the others count who is there).
    if((st==jobs::State::Ready||st==jobs::State::Held)&&now>=joinAt_+jobs::JoinEveryMs){joinAt_=now;
        queue({bc::SignalKind::JobJoin,digest32_,bc::jobTarget(st==jobs::State::Held?runner_->team():0,uint8_t(runner_->mode()),stateCode(st),0)});}
    // The end: JobLeave for the convoy (abandoned 1, failed out 2, finished 3).
    if(!left_&&runner_->team()&&(st==jobs::State::Finished||st==jobs::State::Failed||st==jobs::State::Abandoned)&&
       (lastState_==jobs::State::Running||lastState_==jobs::State::Suspended)){
        left_=true;queue({bc::SignalKind::JobLeave,digest32_,bc::jobTarget(runner_->team(),st==jobs::State::Abandoned?1:st==jobs::State::Failed?2:3,0,0)});
        char b[160];std::snprintf(b,sizeof b,"JOB result %s %llu ms%s%s\n",jobs::stateName(st),(unsigned long long)runner_->result(),runner_->casesVerified()?"":", cases unverified",
                                    runner_->reason().empty()?"":(" ("+clean(runner_->reason())+")").c_str());
        log_.push_back(b);}
    if(st!=lastState_){log_.push_back(std::string("JOB state ")+jobs::stateName(lastState_)+" -> "+jobs::stateName(st)+"\n");lastState_=st;}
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
    if(st==jobs::State::Finished)b="Finished"+(verdict_.empty()?std::string():": "+verdict_);
    else if(st==jobs::State::Failed)b="Failed: "+r.reason()+(verdict_.empty()?std::string():" ("+verdict_+")");
    else b=r.objectiveLine(here);
    std::string c=r.mode()==jobs::Mode::Coop?"Convoy":"Race";
    if(r.mode()==jobs::Mode::Coop&&r.team())c+=" of "+std::to_string(r.convoy().active().size());
    for(auto& x:j.restrictions)if(x.rule==jobs::Rule::NoVehicles)c+=" - no vehicles";
    return a+"\n"+b+"\n"+c;
}
std::string Glue::statusJson() const {
    std::string o="{\"on\":";
    if(!runner_)return o+"false,\"state\":\"idle\"}";
    const auto& r=*runner_;const auto& j=r.job();
    o+="true,\"state\":\""+std::string(jobs::stateName(r.state()))+"\",\"id\":\""+clean(j.id)+"\",\"version\":"+std::to_string(j.version)+",\"digest\":\""+digestHex_+"\"";
    o+=",\"mode\":\""+std::string(r.mode()==jobs::Mode::Coop?"coop":"race")+"\",\"stage\":"+std::to_string(r.stage())+",\"stages\":"+std::to_string(j.stages.size());
    o+=",\"elapsed_ms\":"+std::to_string(r.elapsed())+",\"result_ms\":"+std::to_string(r.result())+",\"penalty_ms\":"+std::to_string(r.penalty());
    o+=",\"reason\":\""+clean(r.reason())+"\",\"team\":"+std::to_string(r.team())+",\"together\":"+(r.together()?"true":"false");
    o+=",\"members\":"+std::to_string(r.convoy().members().size())+",\"active\":"+std::to_string(r.convoy().active().size());
    o+=",\"events_out\":"+std::to_string(eventsOut_)+",\"events_in\":"+std::to_string(eventsIn_)+",\"queued\":"+std::to_string(out_.size())+",\"dropped\":"+std::to_string(dropped_);
    o+=",\"arena_step\":"+std::to_string(r.arenaStep())+",\"breaches\":"+std::to_string(r.breaches().size())+",\"cases_verified\":"+(r.casesVerified()?"true":"false");
    auto list=[&](const std::vector<std::string>& v){std::string s="[";for(size_t i=0;i<v.size();++i)s+=std::string(i?",":"")+"\""+clean(v[i])+"\"";return s+"]";};
    o+=",\"fired\":"+list(r.firedIds())+",\"posted\":"+list(posted_)+",\"refused\":"+list(refused_);
    std::vector<std::string> cps;for(unsigned c=0;c<j.checkpoints.size();++c)if(r.convoy().reachedAny(c)||r.convoy().reached(c,self_))cps.push_back(j.checkpoints[c].id);
    o+=",\"reached\":"+list(cps)+",\"verdict\":\""+clean(verdict_)+"\"}";
    return o;
}
}
