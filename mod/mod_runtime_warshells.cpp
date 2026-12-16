#include "runtime.h"
#include "runtime_shots.h"
#include "warshell.h"
#include "join.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <sstream>
namespace mod_runtime {
namespace {
double dist3(const std::array<double,3>& a,const double (&b)[3]){
    double d=0;for(int k=0;k<3;++k)d+=(a[k]-b[k])*(a[k]-b[k]);return std::sqrt(d);
}
bool finite3(const std::array<double,3>& p){
    for(double v:p){if(!std::isfinite(v)||std::fabs(v)>mod::throwrules::MaxCoord)return false;}
    return true;
}
}
// War shells (warshell.h): the launcher-fire observer's consumer. The detour queues a valid fire; here the game thread
// decides whose launcher it is (the pure rule, from every player's place), starts tracking that DSShell and queues its flight
// samples into the throw channel tickThrows already sends. A non-authority stops sending; with war_shells_freeze it also holds
// its own launcher of every tag whose shells it hears from the player its own rule names as the authority (warshell.h "The
// freeze"), so each shell shows once. Every fire of this game's own launchers, held ones included, also teaches which shell
// resource that launcher's tag uses (war_shells_draw draws the other players' shells with it).
void Runtime::tickWarShells(uint64_t now){
    namespace ws=mod::warshell;namespace tr=mod::throwrules;
    if(!(config.warShells||config.warShellsDraw)||!config.shotSync||!config.gameThread||!crowd||!sampler)return;
    auto& st=*shotsState;
    if(!st.warTried){
        st.warTried=true;st.warOn=ws::install(*sampler,st.warWhy);
        note((st.warOn?std::string("WARSHELLS on: the launcher fire is observed; the authority's shells go out on the throw channel\n")
                      :"WARSHELLS off: "+st.warWhy+"\n").c_str());}
    if(!st.warOn)return;
    const bool online=crowd->client().online();
    const auto anchor=anchorNow();
    if(anchor.entity!=st.warWorld){st.warWorld=anchor.entity;ws::clearFires();st.warTracker.clear();st.warAuthorities.clear();st.warLaunchers.clear();st.warHeard.clear();}
    if(int(gameArea)!=st.warArea){st.warArea=int(gameArea);st.warTracker.clear();st.warAuthorities.clear();st.warLaunchers.clear();st.warHeard.clear();}
    auto publish=[&](std::vector<uint16_t> tags){
        std::sort(tags.begin(),tags.end());
        if(tags==st.warHeldNow)return;
        ws::setHeld(tags.data(),tags.size());
        if(st.warHoldNoted<16){++st.warHoldNoted;std::ostringstream o;o<<"WARSHELLS hold: "<<tags.size()<<" launcher(s) held here (another player's game runs them):";
            for(uint16_t t:tags){o<<" 0x"<<std::hex<<t<<std::dec;}
            o<<"\n";note(o.str().c_str());}
        st.warHeldNow=std::move(tags);};
    if(!online||!tr::warArea(st.warArea)){ws::clearFires();st.warTracker.clear();publish({});return;}
    // Every player's place: ours in the game's axes, the others' from the relay, whose State axes are y up ({x, z, y}).
    const auto me=mod::join::readPorter(*sampler);
    bool known=me.readable&&config.playerId!=0;
    std::vector<std::pair<uint64_t,std::array<double,3>>> places;
    if(known)places.push_back({config.playerId,me.position});
    if(others&&others->size()>0&&othersShown.size()<others->size())known=false;   // not every member's place was read this tick
    for(const auto& o:othersShown){
        if(!o.connected)continue;
        const std::array<double,3> at{o.render.state.position[0],o.render.state.position[2],o.render.state.position[1]};
        if(!finite3(at)){known=false;continue;}
        places.push_back({o.id,at});}
    // The freeze: every other player's war shell heard names its launcher's tag, its sender and where it starts; a tag is held
    // here while its sender is the launcher's authority by this game's own rule (the sender as the current one).
    for(const auto& [src,t]:st.throws.table().all()){
        if(t->kind!=tr::Kind::WarShell||src==config.playerId||src==ShotsState::WarTestSource)continue;
        st.warHeard.hear(tr::warTag(*t),src,t->pos,t->samples==1,uint64_t(t->rxMs));}
    {const bool freeze=config.warShellsFreeze&&config.warShellsDraw&&!st.throwPropsFailed;
     std::vector<uint16_t> hold;
     for(const auto& h:st.warHeard.rows()){
         std::vector<tr::Porter> ps;ps.reserve(places.size());double senderDist=-1;
         for(const auto& [id,at]:places){const double d=dist3(at,h.at);ps.push_back({id,d});if(id==h.source)senderDist=d;}
         if(ws::holdVerdict(freeze,st.warArea,h.tag,&h,now,known,tr::launcherAuthority(ps,h.source),config.playerId,senderDist)==ws::Hold::Hold
            &&hold.size()<ws::HeldMax)hold.push_back(h.tag);}
     publish(std::move(hold));}
    // A fire: a held one only teaches its launcher's look; a valid one is whose launcher it is, then whether its shell goes out.
    ws::FireRead f;
    while(ws::take(f)){
        if(f.held){++st.warHeld;st.warLaunchers.learn(f.tag,f.resource,now);continue;}
        ++st.warFires;
        if(!ws::valid(f)){++st.warFull;continue;}
        st.warLaunchers.learn(f.tag,f.resource,now);   // this game's own launcher: its shells' look, for drawing the others'
        if(const auto* h=st.warHeard.find(f.tag);h&&(now<=h->lastMs||now-h->lastMs<=ws::HeardHoldMs))++st.warDoubled;   // another game sends it too
        if(!config.warShells)continue;
        if(!known){++st.warNoAuthority;continue;}   // no authority is guessed while a place is missing
        std::vector<tr::Porter> ps;ps.reserve(places.size());
        for(const auto& [id,at]:places)ps.push_back({id,dist3(at,f.spawn)});
        uint64_t current=0;
        if(auto it=st.warAuthorities.find(f.actor);it!=st.warAuthorities.end())current=it->second.first;
        const uint64_t authority=tr::launcherAuthority(ps,current);
        if(st.warAuthorities.size()>=ShotsState::WarAuthoritiesMax&&!st.warAuthorities.count(f.actor))st.warAuthorities.clear();
        st.warAuthorities[f.actor]={authority,now};
        const double selfDist=me.readable?dist3(me.position,f.spawn):-1;
        switch(ws::produceVerdict(config.warShells,online,st.warArea,known,authority,config.playerId,selfDist,unsigned(st.warTracker.live()))){
            case ws::Produce::Send:{tr::Sample s;if(!st.warTracker.start(f,now,s)){++st.warFull;break;}
                if(st.throws.queue(s))++st.warSent;else ++st.warQueueFull;break;}
            case ws::Produce::NotAuthority:++st.warNotAuthority;break;
            case ws::Produce::NoAuthority:++st.warNoAuthority;break;
            case ws::Produce::TooFar:++st.warTooFar;break;
            case ws::Produce::Full:++st.warFull;break;
            default:break;}}
    // The shells this game started: their flight, as samples; a removed shell ends.
    st.warTracker.tick(now,[&](uint64_t at,void* p,size_t n){return sampler->read(at,p,n);},sampler->base,[&](const tr::Sample& s){
        if(!st.throws.queue(s)){++st.warQueueFull;return;}
        if(s.type==tr::Type::End){++st.warEnded;if(s.flags&tr::FlagImpact)++st.warImpacts;}else ++st.warSamples;});
    // A load makes new actor pointers: forget the launchers no fire has named for a minute.
    for(auto it=st.warAuthorities.begin();it!=st.warAuthorities.end();)it=(now>=it->second.second&&now-it->second.second>60000)?st.warAuthorities.erase(it):std::next(it);
    if(now>=st.warNotedAt+30000&&(st.warFires||st.warSent||st.warSamples||st.warEnded||st.warHeld)){
        st.warNotedAt=now;
        std::string ref;
        for(unsigned w=1;w<ws::ReadWhyMax;++w){const uint64_t n=ws::firesRefused(ws::ReadWhy(w));if(n){ref+=" [";ref+=ws::readWhyText(ws::ReadWhy(w));ref+=" ";ref+=std::to_string(n);ref+="]";}}
        note(("WARSHELLS fires "+std::to_string(st.warFires)+" sent "+std::to_string(st.warSent)+" samples "+std::to_string(st.warSamples)+" ended "+std::to_string(st.warEnded)
            +" burst "+std::to_string(st.warImpacts)+" launchers "+std::to_string(st.warLaunchers.size())
            +" held "+std::to_string(st.warHeld)+" doubled "+std::to_string(st.warDoubled)+" holding "+std::to_string(st.warHeldNow.size())+" heard "+std::to_string(st.warHeard.rows().size())
            +" | not ours "+std::to_string(st.warNotAuthority)+" unknown "+std::to_string(st.warNoAuthority)+" far "+std::to_string(st.warTooFar)+" full "+std::to_string(st.warFull)
            +" queue full "+std::to_string(st.warQueueFull)+" tracked "+std::to_string(st.warTracker.live())+" lost "+std::to_string(ws::firesLost())+ref+"\n").c_str());}
}
}
