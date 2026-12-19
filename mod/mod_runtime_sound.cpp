#include "runtime.h"
#include "runtime_sound.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
namespace mod_runtime {
namespace {
template<class K> void bumpMap(std::map<K,uint64_t>& m,const K& k,size_t limit){
    auto it=m.find(k);if(it!=m.end()){++it->second;return;}
    if(m.size()<limit)m.emplace(k,1);}
std::string hex32(uint32_t v){char b[16];std::snprintf(b,sizeof b,"0x%08x",v);return b;}
}
void Runtime::tickSound(uint64_t now){
    namespace ss=mod::soundsync;namespace sr=mod::soundrules;
    if((!config.othersSound&&!config.othersVoice)||!sampler||!config.gameThread)return;
    auto& st=*soundState;
    const bool wantSound=config.othersSound&&config.othersSoundApply;
    const bool wantVoice=config.othersVoice&&config.othersVoiceApply;
    const bool wantNative=wantSound||wantVoice;
    if(!st.tried){
        st.tried=true;
        if(wantNative){
            st.on=ss::install(*sampler,wantSound,wantVoice,st.why);
            st.soundInstalled=st.on&&wantSound;st.voiceInstalled=st.on&&wantVoice;
            note((st.on?std::string("SOUND installed: sound=")+(st.soundInstalled?"on":"off")+" voice="+(st.voiceInstalled?"on":"census-only")+"\n":"SOUND off: "+st.why+"\n").c_str());}
        else note("SOUND counting only: others_sound_apply and others_voice_apply are off\n");}
    const bool online=crowd&&crowd->client().online();
    const auto anchor=anchorNow();
    const bool haveMe=anchor.entity&&anchor.pose.available;
    const bool inPlay=online&&haveMe&&!inEvent;
    st.online=online;st.inPlay=inPlay;
    const double tms=ss::clockMs();
    if(st.on){ss::setLocal(haveMe?anchor.entity:0);ss::setCapture(online&&haveMe);}
    const auto rd=ss::liveReader();
    // ---- Read-only voice census: runs even when others_voice_apply is off (no detour, no PlaySentence call) ----
    if(config.othersVoice&&haveMe&&double(now)>=st.sentencesAt+5000.0){
        st.sentencesAt=double(now);++st.censusReads;
        uint64_t imgEnd=ss::imageEnd();
        if(!imgEnd)for(const auto& sec:sampler->sections)imgEnd=std::max(imgEnd,sampler->base.offset(sec.address+sec.size));
        ss::Reader censusRd=st.on?rd:ss::Reader([this](uint64_t a,void* p,size_t n){return sampler&&sampler->readOnce(a,p,n);});
        st.sentences=ss::sentencesOf(censusRd,sampler->base,imgEnd,anchor.entity);
        st.localTalker=ss::talkOf(censusRd,sampler->base,anchor.entity)!=0;
        unsigned bodies=0,talkers=0;
        for(const auto& s:othersShown){
            if(!s.connected||!s.visible||!s.render.visible)continue;
            const uint64_t e=otherBodies?otherBodies->entity(s.id):0;
            if(!e)continue;
            ++bodies;
            if(ss::talkOf(censusRd,sampler->base,e)!=0)++talkers;}
        st.remoteBodies=bodies;st.remoteTalkers=talkers;}
    // ---- Ours: what our Sam sounded and said, as items, in at most one payload a tick ----
    if(st.on&&online){
        ss::CaptureEnv env;env.read=rd;env.base=sampler->base;env.imageEnd=ss::imageEnd();env.local=anchor.entity;env.nowMs=tms;env.qpcPerMs=ss::qpcPerMs();env.inPlay=inPlay;
        if(haveMe)ss::readJoints(rd,sampler->base,anchor.entity,env.joints);
        std::vector<sr::Item> got;ss::HotRec rec;
        for(size_t i=0;i<sr::MaxItems*4&&i<mod_runtime::Runtime::SoundState::DrainMax&&ss::popHot(rec);++i)st.capture.feed(rec,env,got);
        ss::TalkRec t;
        while(ss::popTalk(t)){if(!inPlay||!st.voiceInstalled)continue;const double age=std::max(0.0,tms-double(t.qpc)/ss::qpcPerMs());st.capture.line(t.t,age,tms,got);}
        for(auto& it:got){if(st.out.size()>=SoundState::OutMax)st.out.erase(st.out.begin());st.out.push_back(it);}
    }else{st.out.clear();if(!online)st.capture.forgetAll();}
    if(online&&!st.out.empty()){
        const size_t n=std::min<size_t>(st.out.size(),sr::MaxItems);
        const auto payload=sr::encode(st.out.data(),n);
        if(payload.empty())st.out.erase(st.out.begin(),st.out.begin()+long(n));   // an item that does not encode never will
        else if(crowd->client().sound(payload.data(),payload.size(),now)){
            st.sent++;st.sentItems+=n;
            for(size_t i=0;i<n;++i){
                const auto& it=st.out[i];
                if(it.kind!=sr::Kind::event)continue;
                if(it.cat<sr::CatCount)++st.sentByCat[it.cat];
                if(it.slot<sr::Slots)++st.sentBySlot[it.slot];
                ++(sr::seeded(it.event)?st.sentSeeded:st.sentUnseeded);
                bumpMap(st.sentEvents,it.event,SoundState::MapMax);}
            st.out.erase(st.out.begin(),st.out.begin()+long(n));}}
    // ---- Theirs: heard, decoded and queued per source (counted even when nothing can be played) ----
    if(online)for(auto& n:crowd->client().takeSounds()){
        if(n.player==config.playerId){++st.heardSelf;continue;}
        ++st.heard;st.receive.take(n.player,n.payload.data(),n.payload.size(),tms);}
    if(!online||!st.on){st.gated=!inPlay;ss::Plan none;st.receive.stopAll(none);for(auto pid:none.stops)ss::stop(pid);return;}
    // ---- Replayed here: a few a tick, in turn, at the joints of the sender's drawn body ----
    ss::Joints mine;const bool haveJoints=haveMe&&ss::readJoints(rd,sampler->base,anchor.entity,mine);
    const bool gated=!inPlay||!haveJoints;
    st.gated=gated;
    auto view=[&](uint64_t source){
        ss::SourceView v;
        const uint64_t e=otherBodies?otherBodies->entity(source):0;
        if(!e||!haveJoints||!ss::readJoints(rd,sampler->base,e,v.joints))return v;
        v.haveBody=true;v.entity=e;v.haveTalker=ss::talkOf(rd,sampler->base,e)!=0;
        const double dx=v.joints.root[0]-mine.root[0],dy=v.joints.root[1]-mine.root[1],dz=v.joints.root[2]-mine.root[2];
        v.bodyM=std::sqrt(dx*dx+dy*dy+dz*dz);return v;};
    ss::Plan plan=st.receive.plan(tms,gated,st.soundInstalled,st.voiceInstalled,view,&st.sentences);
    for(const auto& p:plan.posts){
        uint32_t pid=0;std::string why;
        if(ss::post(p,pid,why)){
            ++st.played;
            if(p.cat<sr::CatCount)++st.playedByCat[p.cat];
            if(p.slot<sr::Slots)++st.playedBySlot[p.slot];
            ++(sr::seeded(p.event)?st.playedSeeded:st.playedUnseeded);
            bumpMap(st.playedEvents,p.event,SoundState::MapMax);
            bumpMap(st.playedBySource,p.source,SoundState::MapMax);
            st.receive.posted(pid,p.source,p.event,tms,plan);}
        else{++st.refused;st.lastPostError=why;}}
    for(const auto& v:plan.voices){
        std::string why;const uint64_t talk=ss::talkOf(rd,sampler->base,v.entity);
        if(talk&&ss::playSentence(talk,v.sentence,why))++st.voices;else ++st.refused;}
    for(auto pid:plan.stops)ss::stop(pid);
    if(now>=st.notedAt+30000&&(st.sentItems||st.heard)){
        st.notedAt=now;const auto c=st.capture.stats();const auto& r=st.receive.stats();
        std::string lab;for(const auto& [k,v]:c.labels)lab+=" ["+k+" "+std::to_string(v)+"]";
        note(("SOUND sent "+std::to_string(st.sentItems)+" items in "+std::to_string(st.sent)+" datagrams; posts seen "+std::to_string(c.posts)+" unowned "+std::to_string(c.unowned)+" denied "+std::to_string(c.denied)
            +" far-off "+std::to_string(c.farOff)+" gated "+std::to_string(c.gated)+" repeat "+std::to_string(c.repeat)+" rate "+std::to_string(c.rate)+" learned "+std::to_string(c.learned)+" recaptured "+std::to_string(c.recaptured)+lab
            +"; heard "+std::to_string(st.heard)+" payloads ("+std::to_string(r.bad)+" bad), played "+std::to_string(st.played)+" voices "+std::to_string(st.voices)+" refused "+std::to_string(st.refused)+"\n").c_str());}
}
std::string Runtime::soundStatusJson() const{
    namespace ss=mod::soundsync;namespace sr=mod::soundrules;
    const auto& st=*soundState;
    const auto& c=st.capture.stats();
    const auto& r=st.receive.stats();
    const auto n=ss::stats();
    const auto wire=crowd?crowd->client().counters():ds::broadcast::Counters{};
    auto b=[](bool v){return v?"true":"false";};
    auto str=[](const std::string& s){return json::Value(s).dump();};
    std::ostringstream o;
    auto cats=[&](const std::array<uint64_t,sr::CatCount>& a){
        o<<"{";for(unsigned i=0;i<sr::CatCount;++i)o<<(i?",":"")<<str(sr::CatName[i])<<":"<<a[i];o<<"}";};
    auto slots=[&](const std::array<uint64_t,sr::Slots>& a){
        o<<"{";for(unsigned i=0;i<sr::Slots;++i)o<<(i?",":"")<<str(sr::SlotName[i])<<":"<<a[i];o<<"}";};
    auto evMap=[&](const std::map<uint32_t,uint64_t>& m){
        o<<"{";size_t k=0;for(const auto& [id,v]:m){if(k>=32)break;o<<(k++?",":"")<<str(hex32(id))<<":"<<v;}o<<"}";};
    auto srcMap=[&](const std::map<uint64_t,uint64_t>& m){
        o<<"{";size_t k=0;for(const auto& [id,v]:m){if(k>=32)break;o<<(k++?",":"")<<str(std::to_string(id))<<":"<<v;}o<<"}";};
    auto strMap=[&](const std::map<std::string,uint64_t>& m,size_t lim){
        o<<"{";size_t k=0;for(const auto& [id,v]:m){if(k>=lim)break;o<<(k++?",":"")<<str(id)<<":"<<v;}o<<"}";};
    o<<"{\"on\":"<<b(st.on)<<",\"tried\":"<<b(st.tried)
     <<",\"sound_enabled\":"<<b(config.othersSound)<<",\"sound_apply\":"<<b(config.othersSoundApply)<<",\"sound_installed\":"<<b(st.soundInstalled)
     <<",\"voice_enabled\":"<<b(config.othersVoice)<<",\"voice_apply\":"<<b(config.othersVoiceApply)<<",\"voice_installed\":"<<b(st.voiceInstalled)
     <<",\"online\":"<<b(st.online)<<",\"in_play\":"<<b(st.inPlay)<<",\"gated\":"<<b(st.gated)
     <<",\"why\":"<<str(st.why)<<",\"last_post_error\":"<<str(st.lastPostError)
     <<",\"sent_datagrams\":"<<st.sent<<",\"sent_items\":"<<st.sentItems
     <<",\"sent_seeded\":"<<st.sentSeeded<<",\"sent_unseeded\":"<<st.sentUnseeded
     <<",\"sent_by_cat\":";cats(st.sentByCat);
    o<<",\"sent_by_slot\":";slots(st.sentBySlot);
    o<<",\"sent_events\":";evMap(st.sentEvents);
    o<<",\"heard_payloads\":"<<st.heard<<",\"heard_self\":"<<st.heardSelf<<",\"heard_by_source\":";srcMap(r.heardBySource);
    o<<",\"played\":"<<st.played<<",\"played_seeded\":"<<st.playedSeeded<<",\"played_unseeded\":"<<st.playedUnseeded
     <<",\"played_by_cat\":";cats(st.playedByCat);
    o<<",\"played_by_slot\":";slots(st.playedBySlot);
    o<<",\"played_events\":";evMap(st.playedEvents);
    o<<",\"played_by_source\":";srcMap(st.playedBySource);
    o<<",\"voices\":"<<st.voices<<",\"refused\":"<<st.refused<<",\"playing\":"<<st.receive.playing()
     <<",\"capture\":{\"posts\":"<<c.posts<<",\"regs\":"<<c.regs<<",\"rtpcs\":"<<c.rtpcs
     <<",\"unowned\":"<<c.unowned<<",\"denied\":"<<c.denied<<",\"far_off\":"<<c.farOff
     <<",\"gated\":"<<c.gated<<",\"no_pid\":"<<c.noPid<<",\"repeat\":"<<c.repeat<<",\"rate\":"<<c.rate
     <<",\"no_joints\":"<<c.noJoints<<",\"sent\":"<<c.sent<<",\"sent_seeded\":"<<c.sentSeeded
     <<",\"sent_unseeded\":"<<c.sentUnseeded<<",\"learned\":"<<c.learned
     <<",\"recaptured\":"<<c.recaptured<<",\"recaptured_events\":";evMap(c.recapturedEvents);
    o<<",\"voices\":"<<c.voices<<",\"voice_dropped\":"<<c.voiceDropped
     <<",\"ring_dropped\":"<<ss::ringDropped()<<",\"labels\":";strMap(c.labels,24);
    o<<"},\"receive\":{\"payloads\":"<<r.payloads<<",\"bad\":"<<r.bad<<",\"items\":"<<r.items
     <<",\"voice_items\":"<<r.voiceItems<<",\"queued\":"<<r.queued<<",\"queue_full\":"<<r.queueFull
     <<",\"rate\":"<<r.rate<<",\"late\":"<<r.late<<",\"planned\":"<<r.planned
     <<",\"planned_seeded\":"<<r.plannedSeeded<<",\"planned_unseeded\":"<<r.plannedUnseeded
     <<",\"voice_planned\":"<<r.voicePlanned<<",\"dupes\":"<<r.dupes
     <<",\"played_events_by_source\":{";size_t sp=0;
    for(const auto& [src,evs]:r.playedEventsBySource){if(sp>=32)break;o<<(sp++?",":"")<<str(std::to_string(src))<<":";evMap(evs);}
    o<<"},\"refused\":";strMap(r.refused,24);
    o<<"},\"native\":{\"posted\":"<<n.posted<<",\"post_failed\":"<<n.postFailed
     <<",\"positioned\":"<<n.positioned<<",\"stopped\":"<<n.stopped
     <<",\"voices_played\":"<<n.voicesPlayed<<",\"voice_refused\":"<<n.voiceRefused
     <<",\"faults\":"<<n.faults<<",\"pool_ignored\":"<<n.poolIgnored
     <<",\"ext_ignored\":"<<n.extIgnored<<",\"global_ignored\":"<<n.globalIgnored
     <<"},\"wire\":{\"sounds\":"<<wire.sounds<<",\"sounded\":"<<wire.sounded
     <<",\"sounds_held\":"<<wire.soundsHeld<<",\"sound_refused\":"<<wire.soundRefused
     <<"},\"voice_census\":{\"reads\":"<<st.censusReads
     <<",\"situations\":"<<st.sentences.situations<<",\"sentences\":"<<st.sentences.sentences
     <<",\"bad\":"<<st.sentences.bad<<",\"local_talker\":"<<b(st.localTalker)
     <<",\"remote_bodies\":"<<st.remoteBodies<<",\"remote_talkers\":"<<st.remoteTalkers
     <<",\"why\":"<<str(st.sentences.why)<<"}}";
    return o.str();
}
}
