// Sound and voice from other players' bodies: the pure rules (soundrules.h).
// The event lists, the joint slots and the footstep rule are from Stranded Together (TrollTaylor/stranded-together@937adbe,
// native/mod/partner_sound.cpp, partner_voice.cpp and self_voice.hpp), used with the author's permission.
#include "soundrules.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace mod::soundrules {
const uint8_t SlotJoint[Slots]={31,68,63,9,38,4,1};
const double SlotFallbackZ[Slots]={1.55,0.05,0.05,1.0,1.0,1.3,1.0};
const char* const SlotName[Slots]={"head","left foot","right foot","right hand","left hand","back","hips"};
const char* const CatName[CatCount]={"foley","steps","weapon","cargo","gear","bb"};
namespace {
constexpr double CoordMax=2.0e6;
void put16(uint8_t* p,uint16_t v){p[0]=uint8_t(v);p[1]=uint8_t(v>>8);}
void put32(uint8_t* p,uint32_t v){for(int i=0;i<4;++i)p[i]=uint8_t(v>>(8*i));}
uint16_t get16(const uint8_t* p){return uint16_t(p[0]|p[1]<<8);}
uint32_t get32(const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
void putF(uint8_t* p,float f){uint32_t u;std::memcpy(&u,&f,4);put32(p,u);}
float getF(const uint8_t* p){uint32_t u=get32(p);float f;std::memcpy(&f,&u,4);return f;}
bool validItem(const Item& it){
    if(it.kind==Kind::voice){
        for(int i=0;i<16;++i)if(it.guid[i])return true;
        return false;}   // an all-zero GUID names nothing
    if(it.kind!=Kind::event||!it.event||it.slot>=Slots||it.cat>=CatCount||it.nrtpc>MaxRtpc)return false;
    for(unsigned i=0;i<it.nrtpc;++i)if(!std::isfinite(it.rtpc[i].value)||std::fabs(it.rtpc[i].value)>1e9f)return false;
    return true;}
}
// ---- Payload ---------------------------------------------------------------------------------------------------------------------
std::vector<uint8_t> encode(const Item* items,size_t n){
    if(!items||n<1||n>MaxItems)return {};
    size_t bytes=HeaderBytes;
    for(size_t i=0;i<n;++i){
        if(!validItem(items[i]))return {};
        bytes+=items[i].kind==Kind::voice?VoiceBytes:EventBytes+RtpcBytes*items[i].nrtpc;}
    std::vector<uint8_t> out(bytes,0);
    out[0]='S';out[1]='D';out[2]=Version;out[3]=uint8_t(n);
    size_t at=HeaderBytes;
    for(size_t i=0;i<n;++i){
        const Item& it=items[i];uint8_t* p=out.data()+at;
        if(it.kind==Kind::voice){
            p[0]=uint8_t(Kind::voice);put16(p+2,it.ageMs);std::memcpy(p+4,it.guid,16);at+=VoiceBytes;continue;}
        p[0]=uint8_t(Kind::event);p[1]=it.slot;p[2]=it.cat;p[3]=it.nrtpc;put32(p+4,it.event);put16(p+8,it.ageMs);
        for(int k=0;k<3;++k)put16(p+10+2*k,uint16_t(it.offCm[k]));
        for(unsigned k=0;k<it.nrtpc;++k){put32(p+EventBytes+RtpcBytes*k,it.rtpc[k].id);putF(p+EventBytes+RtpcBytes*k+4,it.rtpc[k].value);}
        at+=EventBytes+RtpcBytes*it.nrtpc;}
    return out;}
bool decode(const uint8_t* b,size_t n,std::vector<Item>& out){
#ifdef MUTANT_SOUNDRULES_DECODE_BARE_EVENT
    if(!b||n<HeaderBytes+VoiceBytes)return false;
#else
    if(!b||n<HeaderBytes+EventBytes)return false;
#endif
    if(b[0]!='S'||b[1]!='D')return false;
#ifndef MUTANT_SOUNDRULES_DECODE_VERSION
    if(b[2]!=Version)return false;
#endif
    const unsigned count=b[3];
    if(count<1||count>MaxItems)return false;
    std::vector<Item> got;size_t at=HeaderBytes;
    for(unsigned i=0;i<count;++i){
        if(at>=n)return false;
        Item it;const uint8_t* p=b+at;
        if(p[0]==uint8_t(Kind::voice)){
            if(n-at<VoiceBytes)return false;
#ifndef MUTANT_SOUNDRULES_DECODE_RESERVED
            if(p[1]!=0)return false;
#endif
            it.kind=Kind::voice;it.ageMs=get16(p+2);std::memcpy(it.guid,p+4,16);at+=VoiceBytes;}
        else if(p[0]==uint8_t(Kind::event)){
            if(n-at<EventBytes)return false;
            it.kind=Kind::event;it.slot=p[1];it.cat=p[2];it.nrtpc=p[3];it.event=get32(p+4);it.ageMs=get16(p+8);
            for(int k=0;k<3;++k)it.offCm[k]=int16_t(get16(p+10+2*k));
            if(it.nrtpc>MaxRtpc||n-at<EventBytes+RtpcBytes*it.nrtpc)return false;
            for(unsigned k=0;k<it.nrtpc;++k){it.rtpc[k].id=get32(p+EventBytes+RtpcBytes*k);it.rtpc[k].value=getF(p+EventBytes+RtpcBytes*k+4);}
            at+=EventBytes+RtpcBytes*it.nrtpc;}
        else return false;
#ifndef MUTANT_SOUNDRULES_DECODE_VALID
        if(!validItem(it))return false;
#endif
        got.push_back(it);}
#ifndef MUTANT_SOUNDRULES_DECODE_LENGTH
    if(at!=n)return false;
#endif
    out=std::move(got);return true;}
// ---- Event lists (Stranded Together's partner_sound.cpp kSeedEvents / kDenyEvents, partner_voice's Sam voice bus) ----------------
const uint32_t SeedEvents[]={
    SeedFoley1,SeedFoley2,0x15DFDF91,0x15F91DB6,0x194419B8,0x1B272460,0x22174D4D,0x24F32DF8,0x296A7387,0x2975C1FF,0x38BA98A1,0x40DA79C3,
    0x4766394C,0x49E1E759,0x4B4AD6BB,0x4C41C292,0x5BB081B1,0x64E5ECB2,0x7E17A383,0x9CA13B94,0xA232AEF1,0xAD954B69,0xADEF2A60,0xBDB90313,
    0xC5DEF120,0xC62A4A71,0xCEA73187,0xDFB9648A,0xEBC2378E,0xFCF94B42,                                                  // foley
    SeedSteps1,SeedSteps2,SeedSteps3,0x334593AE,0x3BA60DF6,0x3C13FF22,0x3CA60F68,0x3CA60F6F,0x3D40C67B,0x5BE9FB68,
    0x822D6D84,0x8AF12B8F,0x8BF12D61,0xEAD938AE,0xEBD93A00,                                                              // footsteps, movement
    0x6D69D583,0xC1CFA276,0xEE160B69};                                                                                   // weapon
const size_t SeedCount=sizeof SeedEvents/sizeof SeedEvents[0];
const uint32_t DenyEvents[]={
    0x3D4BF9E2,0x1C5DF301,0x3E51AF82,0xA4D58CE8,0x7B540EFF,0xB4FECB5F,0x537EDC0A,0x83FBDDAA,                              // Sam's voice presets, the menu figure's
    0x8118407C,0xD44C68CF,0xE5BEA679,0x374FF1A2,0x518FE01D,                                                              // BB, the cuff device, children, radio-like voices
    0xE9C1B3E7,0xE9C1B3E4,0x39FE036A,0x43582143,0xCB8293CB,DenyCameraLast,                                            // the camera's SoundComponent
    0x7913AFCB,DenyFixedPost,0xFD842642,                                                                                // fixed posts on game objects 0 / ~0
    // every event of Sam's voice bus (grunts, efforts, breathing, lines): the voice goes as a sentence, never as an event
    0x1D6D9E55,0x2572469A,0x2F459828,0x32839529,0x35904449,0x36A86F1B,0x39DEAD87,0x3A4084EC,0x3A420518,0x47A674A9,0x735DB9D1,
    0x7616B19E,0x8DE56BC0,0x98796136,0xA9835F3C,0xB25F980F,0xB458AA34,0xD4435CEC,0xDDFABAE6,0xE4C59BEB,0xF308691B,0xFF918A85};
const size_t DenyCount=sizeof DenyEvents/sizeof DenyEvents[0];
bool denied(uint32_t ev){
#ifdef MUTANT_SOUNDRULES_DENY
    return false;
#else
    for(size_t i=0;i<DenyCount;++i)if(DenyEvents[i]==ev)return true;
    return false;
#endif
}
bool seeded(uint32_t ev){for(size_t i=0;i<SeedCount;++i)if(SeedEvents[i]==ev)return true;return false;}
bool Allow::learn(uint32_t ev){
    if(!ev||denied(ev)||learned_.size()>=Max)return false;
    return learned_.insert(ev).second;}
// ---- Whose object ----------------------------------------------------------------------------------------------------------------
Class classify(const OwnerFacts& f,const Policy& p){
    Class c;
    if(f.emitter){
        if(!p.steps){c.own=Own::denied;c.why="footsteps are off";return c;}
        c.own=Own::emitter;c.cat=Steps;c.why="a material emitter (the position rule)";return c;}
    if(f.depth<0){c.why="not our Sam's";return c;}
    const char* deny=nullptr;
    if(f.talk)deny="voice";
    if(f.camera)deny="camera";
    if(f.odradek)deny="Odradek";
#ifndef MUTANT_SOUNDRULES_BB
    if(f.bb&&!p.bb)deny="BB";
#endif
    if(f.gear&&!p.gear)deny="gear";
    const bool foley=f.depth==0&&f.customSound;
    if(!deny&&!foley&&!f.weapon&&!f.cargo&&!f.bb&&!f.gear)deny="not on the allow-list";
    if(deny){c.own=Own::denied;c.why=deny;return c;}
    c.own=Own::component;
    c.cat=f.weapon?Weapon:f.cargo?Cargo:f.bb?Bb:f.gear?Gear:Foley;
    c.why="a component of our Sam";return c;}
bool emitterOwned(double rootM,double footM){
#ifdef MUTANT_SOUNDRULES_EMITTER
    return true;
#else
    return rootM<=OwnRootM||footM<=OwnFootM;
#endif
}
// ---- Places ----------------------------------------------------------------------------------------------------------------------
unsigned nearestSlot(const double (&j)[Slots][3],const double (&p)[3],double& metres){
    unsigned best=6;double bd=1e18;
    for(unsigned s=0;s<Slots;++s){
        const double d=std::sqrt((j[s][0]-p[0])*(j[s][0]-p[0])+(j[s][1]-p[1])*(j[s][1]-p[1])+(j[s][2]-p[2])*(j[s][2]-p[2]));
        if(d<bd){bd=d;best=s;}}
    metres=bd;return best;}
bool offsetCm(const double (&joint)[3],const double (&p)[3],int16_t (&off)[3]){
    double d[3];double l2=0;
    for(int k=0;k<3;++k){
        if(!std::isfinite(p[k])||!std::isfinite(joint[k])||std::fabs(p[k])>CoordMax)return false;
        d[k]=p[k]-joint[k];l2+=d[k]*d[k];}
    if(l2>MaxOffsetM*MaxOffsetM)return false;
    for(int k=0;k<3;++k)off[k]=int16_t(std::lround(std::max(-32000.0,std::min(32000.0,d[k]*100.0))));
    return true;}
bool placeOf(const double (&joint)[3],const int16_t (&off)[3],double (&out)[3]){
    double d[3];double l2=0;
    for(int k=0;k<3;++k){d[k]=double(off[k])/100.0;l2+=d[k]*d[k];}
#ifndef MUTANT_SOUNDRULES_PLACE_CLAMP
    if(l2>MaxPlaceOffsetM*MaxPlaceOffsetM){const double s=MaxPlaceOffsetM/std::sqrt(l2);for(int k=0;k<3;++k)d[k]*=s;}
#endif
    for(int k=0;k<3;++k){if(!std::isfinite(joint[k]))return false;out[k]=joint[k]+d[k];}
    return true;}
void fallbackJoint(unsigned slot,const double (&root)[3],double (&out)[3]){
    out[0]=root[0];out[1]=root[1];out[2]=root[2]+SlotFallbackZ[slot<Slots?slot:6];}
// ---- Send ------------------------------------------------------------------------------------------------------------------------
bool Bucket::take(double nowMs){
    if(!started_){started_=true;at_=nowMs;}
    const double dt=std::max(0.0,nowMs-at_)/1000.0;at_=nowMs;
    tokens_=std::min(burst_,tokens_+dt*rate_);
#ifndef MUTANT_SOUNDRULES_RATE
    if(tokens_<1.0)return false;
    tokens_-=1.0;
#endif
    return true;}
bool Repeat::fresh(uint32_t ev,uint8_t slot,double nowMs){
    const uint64_t k=uint64_t(ev)<<8|slot;
    auto it=last_.find(k);
#ifndef MUTANT_SOUNDRULES_REPEAT
    if(it!=last_.end()&&nowMs-it->second<RepeatMs)return false;
#endif
    if(last_.size()>512){for(auto i=last_.begin();i!=last_.end();){if(nowMs-i->second>1000)i=last_.erase(i);else ++i;}}
    last_[k]=nowMs;return true;}
const char* name(Send s){
    switch(s){case Send::yes:return "yes";case Send::off:return "off";case Send::offline:return "offline";case Send::gated:return "not in play";
    case Send::denied:return "denied event";case Send::notOwned:return "not ours";case Send::rate:return "rate";case Send::repeat:return "repeat";case Send::unplaced:return "no place";}
    return "?";}
// ---- Receive ---------------------------------------------------------------------------------------------------------------------
Admit admit(const AdmitIn& a){
    if(!a.on)return Admit::off;
#ifndef MUTANT_SOUNDRULES_GATE
    if(a.gated)return Admit::gated;
#endif
    if(!a.haveBody)return Admit::noBody;
#ifndef MUTANT_SOUNDRULES_FAR
    if(!(a.bodyM<=MaxM))return Admit::tooFar;
#endif
#ifndef MUTANT_SOUNDRULES_LATE
    if(!(a.ageMs<=MaxLateMs))return Admit::late;
#endif
#ifndef MUTANT_SOUNDRULES_ALLOW
    if(!a.allowed)return Admit::notAllowed;
#endif
    if(!a.slotOk)return Admit::slot;
    return Admit::yes;}
const char* name(Admit a){
    switch(a){case Admit::yes:return "yes";case Admit::off:return "off";case Admit::gated:return "paused, a menu, a cutscene or loading";case Admit::noBody:return "no drawn body";
    case Admit::tooFar:return "too far";case Admit::late:return "too late";case Admit::notAllowed:return "event not on the allow-list";case Admit::slot:return "unknown joint";}
    return "?";}
AdmitVoice admitVoice(const VoiceIn& v){
    if(!v.on)return AdmitVoice::off;
#ifndef MUTANT_SOUNDRULES_VOICE_GATE
    if(v.gated)return AdmitVoice::gated;
#endif
    if(!v.haveBody)return AdmitVoice::noBody;
    if(!(v.bodyM<=MaxM))return AdmitVoice::tooFar;
    if(!(v.ageMs<=MaxLateMs))return AdmitVoice::late;
    if(!v.resolved)return AdmitVoice::unresolved;
    if(!v.haveTalker)return AdmitVoice::noTalker;
    return AdmitVoice::yes;}
const char* name(AdmitVoice a){
    switch(a){case AdmitVoice::yes:return "yes";case AdmitVoice::off:return "off";case AdmitVoice::gated:return "paused, a menu, a cutscene or loading";case AdmitVoice::noBody:return "no drawn body";
    case AdmitVoice::tooFar:return "too far";case AdmitVoice::late:return "too late";case AdmitVoice::unresolved:return "sentence not in our resident group";case AdmitVoice::noTalker:return "no talk component on the body";}
    return "?";}
bool talkOk(bool ownerIsLocal,uint8_t stopByte,int sentences){
#ifdef MUTANT_SOUNDRULES_TALK_OWNER
    (void)ownerIsLocal;
    return stopByte==0&&sentences>=1&&sentences<=4;
#else
    return ownerIsLocal&&stopByte==0&&sentences>=1&&sentences<=4;
#endif
}
bool Pending::push(uint64_t source,const Item& it,double nowMs){
    auto f=q_.find(source);
    if(f==q_.end()){
#ifndef MUTANT_SOUNDRULES_SOURCES
        if(q_.size()>=SourcesKept)return false;
#endif
        f=q_.emplace(source,std::deque<Queued>{}).first;}
#ifndef MUTANT_SOUNDRULES_QUEUE_CAP
    if(f->second.size()>=PerSourceQueue)return false;
#endif
    Queued q;q.source=source;q.item=it;q.recvMs=nowMs;f->second.push_back(q);return true;}
size_t Pending::size() const{size_t n=0;for(const auto& kv:q_)n+=kv.second.size();return n;}
std::vector<Queued> Pending::take(double nowMs,unsigned maxEvents,unsigned maxVoices,unsigned& late){
    std::vector<Queued> out;unsigned ev=0,vo=0;
    // expire first: what waited longer than MaxLateMs here is gone whatever its age was
    for(auto& kv:q_)
        for(auto it=kv.second.begin();it!=kv.second.end();){
            if(nowMs-it->recvMs>MaxLateMs){it=kv.second.erase(it);++late;}else ++it;}
    for(bool any=true;any&&(ev<maxEvents||vo<maxVoices);){
        any=false;
        // one item per source in turn, starting after the source served last
        std::vector<uint64_t> ids;
        for(auto& kv:q_)if(!kv.second.empty())ids.push_back(kv.first);
#ifndef MUTANT_SOUNDRULES_FAIR
        std::sort(ids.begin(),ids.end());
        auto start=std::upper_bound(ids.begin(),ids.end(),next_);
        std::rotate(ids.begin(),start,ids.end());
#endif
        for(uint64_t id:ids){
            auto& d=q_[id];
            if(d.empty())continue;
            const bool voice=d.front().item.kind==Kind::voice;
            if(voice?vo>=maxVoices:ev>=maxEvents)continue;
            out.push_back(d.front());d.pop_front();(voice?vo:ev)++;any=true;next_=id;
            if(ev>=maxEvents&&vo>=maxVoices)break;}}
    for(auto it=q_.begin();it!=q_.end();)if(it->second.empty())it=q_.erase(it);else ++it;
    return out;}
std::vector<uint32_t> Tracker::add(uint32_t pid,uint64_t source,double nowMs){
    std::vector<uint32_t> stop;
    if(!pid)return stop;
#ifndef MUTANT_SOUNDRULES_PLAYING_CAP
    size_t mine=0;for(const auto& p:p_)if(p.source==source)++mine;
    while(mine>=PerSourcePlaying){
        for(auto it=p_.begin();it!=p_.end();++it)if(it->source==source){stop.push_back(it->pid);p_.erase(it);--mine;break;}}
    while(p_.size()>=PlayingMax){stop.push_back(p_.front().pid);p_.pop_front();}
#endif
    p_.push_back({pid,source,nowMs});return stop;}
std::vector<uint32_t> Tracker::expired(double nowMs){
    std::vector<uint32_t> out;
    for(auto it=p_.begin();it!=p_.end();){
#ifndef MUTANT_SOUNDRULES_STOP_AFTER
        if(nowMs-it->startMs>=StopAfterMs)
#else
        if(false)
#endif
        {out.push_back(it->pid);it=p_.erase(it);}else ++it;}
    return out;}
std::vector<uint32_t> Tracker::dropSource(uint64_t source){
    std::vector<uint32_t> out;
    for(auto it=p_.begin();it!=p_.end();){if(it->source==source){out.push_back(it->pid);it=p_.erase(it);}else ++it;}
    return out;}
std::vector<uint32_t> Tracker::dropAll(){std::vector<uint32_t> out;for(const auto& p:p_)out.push_back(p.pid);p_.clear();return out;}
unsigned Pool::acquire(uint64_t source,uint8_t slot,double nowMs,bool& fresh){
    fresh=false;
    for(unsigned i=0;i<PoolSize;++i)if(o_[i].used&&o_[i].source==source&&o_[i].slot==slot){o_[i].lastMs=nowMs;return i;}
    unsigned best=0;
    for(unsigned i=1;i<PoolSize;++i){
        const bool a=!o_[i].used,b=!o_[best].used;
        if(a!=b){if(a)best=i;continue;}
        if(o_[i].lastMs<o_[best].lastMs)best=i;}
    o_[best].used=true;o_[best].source=source;o_[best].slot=slot;o_[best].lastMs=nowMs;fresh=true;return best;}
bool Pool::bound(unsigned i,uint64_t& source,uint8_t& slot) const{
    if(i>=PoolSize||!o_[i].used)return false;
    source=o_[i].source;slot=o_[i].slot;return true;}
void Pool::release(uint64_t source){for(auto& o:o_)if(o.used&&o.source==source)o.used=false;}
void Pool::touch(unsigned i,double nowMs){if(i<PoolSize)o_[i].lastMs=nowMs;}
bool VoiceDedupe::fresh(uint64_t source,const uint8_t (&guid)[16],double nowMs){
    auto it=last_.find(source);
    std::array<uint8_t,16> g;std::memcpy(g.data(),guid,16);
#ifndef MUTANT_SOUNDRULES_VOICE_DEDUPE
    if(it!=last_.end()&&it->second.first==g&&nowMs-it->second.second<VoiceDedupeMs)return false;
#endif
    if(last_.size()>256&&it==last_.end())last_.clear();
    last_[source]={g,nowMs};return true;}
}
