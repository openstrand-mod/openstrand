#include "runtime.h"
#include "runtime_sound.h"
#include <cmath>
namespace mod_runtime {
void Runtime::tickSound(uint64_t now){
    namespace ss=mod::soundsync;namespace sr=mod::soundrules;
    if((!config.othersSound&&!config.othersVoice)||!sampler||!config.gameThread)return;
    auto& st=*soundState;
    const bool wantNative=(config.othersSound&&config.othersSoundApply)||(config.othersVoice&&config.othersVoiceApply);
    if(!st.tried){
        st.tried=true;
        if(wantNative){
            st.on=ss::install(*sampler,config.othersSound&&config.othersSoundApply,config.othersVoice&&config.othersVoiceApply,st.why);
            note((st.on?std::string("SOUND installed: capture and replay of other bodies' sounds and voice lines\n"):"SOUND off: "+st.why+"\n").c_str());}
        else note("SOUND counting only: others_sound_apply and others_voice_apply are off\n");}
    const bool online=crowd&&crowd->client().online();
    const auto anchor=anchorNow();
    const bool haveMe=anchor.entity&&anchor.pose.available;
    const bool inPlay=online&&haveMe&&!inEvent;
    const double tms=ss::clockMs();
    if(st.on){ss::setLocal(haveMe?anchor.entity:0);ss::setCapture(online&&haveMe);}
    const auto rd=ss::liveReader();
    // ---- Ours: what our Sam sounded and said, as items, in at most one payload a tick ----
    if(st.on&&online){
        ss::CaptureEnv env;env.read=rd;env.base=sampler->base;env.imageEnd=ss::imageEnd();env.local=anchor.entity;env.nowMs=tms;env.qpcPerMs=ss::qpcPerMs();env.inPlay=inPlay;
        if(haveMe)ss::readJoints(rd,sampler->base,anchor.entity,env.joints);
        std::vector<sr::Item> got;ss::HotRec rec;
        for(size_t i=0;i<sr::MaxItems*4&&i<mod_runtime::Runtime::SoundState::DrainMax&&ss::popHot(rec);++i)st.capture.feed(rec,env,got);
        ss::TalkRec t;
        while(ss::popTalk(t)){if(!inPlay||!config.othersVoice)continue;const double age=std::max(0.0,tms-double(t.qpc)/ss::qpcPerMs());st.capture.line(t.t,age,tms,got);}
        for(auto& it:got){if(st.out.size()>=SoundState::OutMax)st.out.erase(st.out.begin());st.out.push_back(it);}
    }else{st.out.clear();if(!online)st.capture.forgetAll();}
    if(online&&!st.out.empty()){
        const size_t n=std::min<size_t>(st.out.size(),sr::MaxItems);
        const auto payload=sr::encode(st.out.data(),n);
        if(payload.empty())st.out.erase(st.out.begin(),st.out.begin()+long(n));   // an item that does not encode never will
        else if(crowd->client().sound(payload.data(),payload.size(),now)){st.sent++;st.sentItems+=n;st.out.erase(st.out.begin(),st.out.begin()+long(n));}}
    // ---- Theirs: heard, decoded and queued per source (counted even when nothing can be played) ----
    if(online)for(auto& n:crowd->client().takeSounds()){++st.heard;st.receive.take(n.player,n.payload.data(),n.payload.size(),tms);}
    if(!online||!st.on){ss::Plan none;st.receive.stopAll(none);for(auto pid:none.stops)ss::stop(pid);return;}
    // ---- Replayed here: a few a tick, in turn, at the joints of the sender's drawn body ----
    if(now>=st.sentencesAt+5000&&config.othersVoice&&config.othersVoiceApply&&haveMe){
        st.sentencesAt=now;st.sentences=ss::sentencesOf(rd,sampler->base,ss::imageEnd(),anchor.entity);}
    ss::Joints mine;const bool haveJoints=haveMe&&ss::readJoints(rd,sampler->base,anchor.entity,mine);
    const bool gated=!inPlay||!haveJoints;
    auto view=[&](uint64_t source){
        ss::SourceView v;
        const uint64_t e=otherBodies?otherBodies->entity(source):0;
        if(!e||!haveJoints||!ss::readJoints(rd,sampler->base,e,v.joints))return v;
        v.haveBody=true;v.entity=e;v.haveTalker=ss::talkOf(rd,sampler->base,e)!=0;
        const double dx=v.joints.root[0]-mine.root[0],dy=v.joints.root[1]-mine.root[1],dz=v.joints.root[2]-mine.root[2];
        v.bodyM=std::sqrt(dx*dx+dy*dy+dz*dz);return v;};
    ss::Plan plan=st.receive.plan(tms,gated,config.othersSound&&config.othersSoundApply,config.othersVoice&&config.othersVoiceApply,view,&st.sentences);
    for(const auto& p:plan.posts){
        uint32_t pid=0;std::string why;
        if(ss::post(p,pid,why)){++st.played;st.receive.posted(pid,p.source,tms,plan);}else{++st.refused;}}
    for(const auto& v:plan.voices){
        std::string why;const uint64_t talk=ss::talkOf(rd,sampler->base,v.entity);
        if(talk&&ss::playSentence(talk,v.sentence,why))++st.voices;else ++st.refused;}
    for(auto pid:plan.stops)ss::stop(pid);
    if(now>=st.notedAt+30000&&(st.sentItems||st.heard)){
        st.notedAt=now;const auto c=st.capture.stats();const auto& r=st.receive.stats();
        std::string lab;for(const auto& [k,v]:c.labels)lab+=" ["+k+" "+std::to_string(v)+"]";
        note(("SOUND sent "+std::to_string(st.sentItems)+" items in "+std::to_string(st.sent)+" datagrams; posts seen "+std::to_string(c.posts)+" unowned "+std::to_string(c.unowned)+" denied "+std::to_string(c.denied)
            +" far-off "+std::to_string(c.farOff)+" gated "+std::to_string(c.gated)+" repeat "+std::to_string(c.repeat)+" rate "+std::to_string(c.rate)+" learned "+std::to_string(c.learned)+lab
            +"; heard "+std::to_string(st.heard)+" payloads ("+std::to_string(r.bad)+" bad), played "+std::to_string(st.played)+" voices "+std::to_string(st.voices)+" refused "+std::to_string(st.refused)+"\n").c_str());}
}
}
