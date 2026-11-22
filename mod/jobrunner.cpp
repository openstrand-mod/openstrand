#include "jobrunner.h"
#include <algorithm>
#include <cstdio>
namespace mod::jobrunner {
namespace bc=ds::broadcast;
namespace {
std::string clean(const std::string& s){std::string o;for(unsigned char c:s)o+=char(c>=0x20&&c<0x7f&&c!='"'&&c!='\\'?c:'?');return o;}
uint8_t stateCode(jobs::State s){return uint8_t(std::min<unsigned>(unsigned(s),bc::JobStateLast));}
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
    digest32_=jobs::digest32(*j);digestHex_=jobs::digestHex(*j);
    runner_=std::make_unique<jobs::Runner>(*j,self_,m);gate_=jobaction::Gate();marks_.clear();joiners_.clear();countdown_=route::Countdown();
    posted_.clear();refused_.clear();left_=false;askedAt_=0;lastState_=jobs::State::Loaded;
    say(j->name+" loaded ("+(m==jobs::Mode::Coop?"convoy":"race")+", "+std::to_string(j->stages.size())+(j->stages.size()==1?" stage":" stages")+"). Go to its start.");
    log_.push_back("JOB loaded "+clean(j->id)+" v"+std::to_string(j->version)+" digest "+digestHex_+" tier "+jobs::tierName(jobs::tier(*j))+"\n");
    return true;
}
void Glue::abandon(const std::string& why,uint64_t){
    if(!runner_){return;}jobs::Out o;runner_->abandon(why,o);
    for(auto& n:o.notes)say(n.text,n.warning);
    for(auto& e:o.send)queue({bc::SignalKind::JobEvent,digest32_,bc::jobTarget(runner_->team(),uint8_t(e.kind),e.arg,e.seq)});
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
    case bc::SignalKind::JobJoin:joiners_[n.source]=now;return;
    case bc::SignalKind::JobEvent:case bc::SignalKind::JobLeave:{
        if(bc::jobTeam(n.target)!=runner_->team()||!runner_->team())return;
        jobs::TeamEvent e;e.player=n.source;
        if(n.kind==bc::SignalKind::JobEvent){e.seq=bc::jobSeq(n.target);e.kind=jobs::EventKind(bc::jobField(n.target));e.arg=bc::jobArg(n.target);}
        else{e.seq=0;e.kind=bc::jobField(n.target)==3?jobs::EventKind::Finished:jobs::EventKind::Failed;e.arg=0xffff;}
        ++eventsIn_;jobs::Out o;runner_->remote(e,o);pending_.push_back(std::move(o));return;}
    default:return;}
}
void Glue::handle(jobs::Out& o,const jobaction::Facts& f,uint64_t now){
    for(auto& n:o.notes)say(n.text,n.warning);
    for(auto& e:o.send){++eventsOut_;queue({bc::SignalKind::JobEvent,digest32_,bc::jobTarget(runner_->team(),uint8_t(e.kind),e.arg,e.seq)});}
    for(auto& d:o.actions){
        if(d.action.kind==jobs::ActionKind::Marker){marks_.push_back({d.action.at,now+uint64_t(d.action.seconds)*1000,runner_->job().triggers[d.trigger].id});continue;}
        const std::string what=std::string(jobs::actionName(d.action.kind))+(d.remote?" (from the convoy)":"");
        auto no=gate_.check(d,f,now);
        if(!no.empty()){
            refused_.push_back(what+": "+no);if(refused_.size()>PostsKept)refused_.erase(refused_.begin());
            say("A trap did not run ("+what+"): "+no+".",true);
            if(d.action.kind==jobs::ActionKind::Arena&&d.step==0){jobs::Out r;runner_->arenaRefused(d.trigger,r);for(auto& n:r.notes)say(n.text,n.warning);}
            continue;}
        auto l=jobaction::line(d.action,d.step);if(!l)continue;
        posts_.push_back({l->file,l->text});
        posted_.push_back(l->file+" "+l->text);if(posted_.size()>PostsKept)posted_.erase(posted_.begin());
        log_.push_back("JOB action "+what+" -> "+l->file+" "+l->text+"\n");}
}
void Glue::tick(const jobs::Sample& s,const jobaction::Facts& f,uint64_t now){
    if(!runner_)return;
    for(auto& o:pending_){handle(o,f,now);}pending_.clear();
    if(auto line=countdown_.tick(now,runner_->job().name))say(*line);
    if(askedAt_&&now>askedAt_+3000){askedAt_=0;say("No answer: this server cannot start jobs together.",true);}
    jobs::Out o;runner_->feed(s,o);handle(o,f,now);
    const auto st=runner_->state();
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
        a+=" - "+route::clock(st==jobs::State::Finished?r.result():r.elapsed());
        for(auto& x:j.restrictions)if(x.rule==jobs::Rule::TimeLimit)a+=" (limit "+route::clock(uint64_t(x.seconds)*1000)+")";
        if(r.penalty())a+=" +"+route::clock(r.penalty());}
    std::string b;
    if(st==jobs::State::Finished)b="Finished";
    else if(st==jobs::State::Failed)b="Failed: "+r.reason();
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
    o+=",\"reached\":"+list(cps)+"}";
    return o;
}
}
