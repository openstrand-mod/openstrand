#include "runtime.h"
#include "runtime_shots.h"
#include "throwsend.h"
#include <cmath>
namespace mod_runtime {
namespace {
double dist3(const std::array<double,3>& a,const double (&b)[3]){
    double d=0;for(int k=0;k<3;++k)d+=(a[k]-b[k])*(a[k]-b[k]);return std::sqrt(d);
}
}
// Player throwables (throwsend.h): the opt-in ejector observer's consumer. The detour queues a valid DSThrowable/DSJavelin
// eject; here the game thread decides whose throw it is (only this game's own Sam's), starts tracking the entity and queues
// its flight samples into the throw channel tickThrows already sends. The game's own throw is never changed or suppressed.
void Runtime::tickThrowsSend(uint64_t now){
    namespace ts=mod::throwsend;namespace tr=mod::throwrules;
    if(!config.throwSend||!config.shotSync||!config.gameThread||!crowd||!sampler)return;
    auto& st=*shotsState;
    if(!st.throwTried){
        st.throwTried=true;st.throwOn=ts::install(*sampler,st.throwWhy);
        note((st.throwOn?std::string("THROWSEND on: this game's own Sam's thrown grenades and multi-rods go out on the throw channel\n")
                      :"THROWSEND off: "+st.throwWhy+"\n").c_str());}
    if(!st.throwOn)return;
    const bool online=crowd->client().online();
    const auto anchor=anchorNow();
    if(anchor.entity!=st.throwWorld){st.throwWorld=anchor.entity;ts::clearEjects();st.throwTracker.clear();}
    const bool samKnown=anchor.entity!=0&&anchor.pose.available&&config.playerId!=0;
    const bool settled=online&&inWorldNow()&&samKnown&&!inEvent&&!photoGuard.paused();
    if(!settled){ts::clearEjects();st.throwTracker.clear();return;}
    // A valid eject: whose throw it is, then whether this game's own throw goes out.
    ts::EjectRead e;
    while(ts::take(e)){
        ++st.throwEjects;
        if(!ts::valid(e)){++st.throwRefused;continue;}
        const auto kind=ts::kindOf(e);
        const double selfDist=dist3(anchor.pose.position,e.spawn);
        switch(ts::verdict(true,online,true,anchor.entity,e.thrower,kind,selfDist,unsigned(st.throwTracker.live()))){
            case ts::Produce::Send:{tr::Sample s;if(!st.throwTracker.start(e,now,s)){++st.throwFull;break;}
                if(st.throws.queue(s))++st.throwSent;else ++st.throwQueueFull;break;}
            case ts::Produce::NotOurs:++st.throwNotOurs;break;
            case ts::Produce::NoSam:++st.throwNoSam;break;
            case ts::Produce::NoKind:++st.throwNoKind;break;
            case ts::Produce::Unsupported:++st.throwUnsupported;break;
            case ts::Produce::TooFar:++st.throwTooFar;break;
            case ts::Produce::Full:++st.throwFull;break;
            default:break;}}
    // The throws this game started: their flight, as samples; a removed throw ends.
    st.throwTracker.tick(now,[&](uint64_t at,void* p,size_t n){return sampler->read(at,p,n);},sampler->base,[&](const tr::Sample& s){
        if(!st.throws.queue(s)){++st.throwQueueFull;return;}
        if(s.type==tr::Type::End)++st.throwEnded;else ++st.throwSamples;});
    if(now>=st.throwNotedAt+30000&&(st.throwEjects||st.throwSent||st.throwSamples||st.throwEnded)){
        st.throwNotedAt=now;
        std::string ref;
        for(unsigned w=1;w<ts::ReadWhyMax;++w){const uint64_t n=ts::ejectsRefused(ts::ReadWhy(w));if(n){ref+=" [";ref+=ts::readWhyText(ts::ReadWhy(w));ref+=" ";ref+=std::to_string(n);ref+="]";}}
        note(("THROWSEND ejects "+std::to_string(st.throwEjects)+" sent "+std::to_string(st.throwSent)+" samples "+std::to_string(st.throwSamples)+" ended "+std::to_string(st.throwEnded)
            +" | not ours "+std::to_string(st.throwNotOurs)+" no sam "+std::to_string(st.throwNoSam)+" no kind "+std::to_string(st.throwNoKind)
            +" unsupported "+std::to_string(st.throwUnsupported)+" far "+std::to_string(st.throwTooFar)+" full "+std::to_string(st.throwFull)
            +" queue full "+std::to_string(st.throwQueueFull)+" refused "+std::to_string(st.throwRefused)+" tracked "+std::to_string(st.throwTracker.live())
            +" lost "+std::to_string(ts::ejectsLost())+ref+"\n").c_str());}
}
}
