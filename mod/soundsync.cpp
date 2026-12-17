// Sound and voice from other players' bodies, the game side (soundsync.h; the rules are soundrules.h).
// From Stranded Together (TrollTaylor/stranded-together@937adbe): native/mod/partner_sound.cpp, partner_voice.cpp, self_voice.cpp, real_body.cpp
// (the pose's model matrices), used with the author's permission. Their MinHook hooks become capture-only detours of the mod's own layer.
#include "soundsync.h"
#include "image.h"
#include "gamelayout.h"
#include "wrapguard.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#ifdef _WIN32
#include "codepatch.h"
#include "safecopy.h"
#endif
namespace mod::soundsync {
using namespace soundrules;
const detour::Spec PostEventSite{"Wwise PostEvent",RvaPostEvent,codepatch::Jump::Ind14,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18}};
const detour::Spec RegisterSite{"Wwise RegisterGameObj",RvaRegister,codepatch::Jump::R11_13,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x83,0xf9,0xe0}};
const detour::Spec UnregisterSite{"Wwise UnregisterGameObj",RvaUnregister,codepatch::Jump::R11_13,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x83,0xf9,0xe0}};
const detour::Spec SetRtpcSite{"Wwise SetRTPCValue",RvaSetRtpc,codepatch::Jump::Ind14,{0x48,0x83,0xec,0x48,0x0f,0xb6,0x44,0x24,0x78,0x88,0x44,0x24,0x30,0x8b,0x44,0x24,0x70}};
const detour::Spec Play1Site{"SoundComponent play",RvaPlay1,codepatch::Jump::Ind14,{0x40,0x55,0x56,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x81,0xec,0xf0,0x00,0x00,0x00},
    // Xbox app build (0x23a3130): seven pushes and an rbp frame (lea rbp,[rsp-0x17]); the same six arguments
    {{"xbox",{0x40,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0x6c,0x24,0xe9}}}};
const detour::Spec Play2Site{"SoundComponent play 2",RvaPlay2,codepatch::Jump::Ind14,{0x40,0x53,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x81,0xec,0xc8,0x00,0x00,0x00},
    // Xbox (0x23a2c30): rbp/r12/r14/r15 pushed, a 0xa8 frame; the same six arguments
    {{"xbox",{0x40,0x55,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x81,0xec,0xa8,0x00,0x00,0x00}}}};
const detour::Spec Play3Site{"SoundComponent play 3",RvaPlay3,codepatch::Jump::Ind14,{0x40,0x53,0x55,0x41,0x54,0x41,0x55,0x41,0x57,0x48,0x81,0xec,0xa0,0x00,0x00,0x00},
    // Xbox (0x23a2360): rbp/rsi/r12/r13/r15 pushed, the same 0xa0 frame; the same seven arguments
    {{"xbox",{0x40,0x55,0x56,0x41,0x54,0x41,0x55,0x41,0x57,0x48,0x81,0xec,0xa0,0x00,0x00,0x00}}}};
const detour::Spec TalkSite{"DSTalkComponent MsgDSStartTalk handler",RvaTalk,codepatch::Jump::Ind14,{0x40,0x55,0x53,0x41,0x55,0x48,0x8d,0x6c,0x24,0xb9,0x48,0x81,0xec,0xf0,0x00,0x00,0x00},
    // Xbox (0x233cd60, the MsgDSStartTalk table thunk 0x233e1c0 jumps to it): rbp/r12/r14 pushed, the same frame; (component, message)
    {{"xbox",{0x40,0x55,0x41,0x54,0x41,0x56,0x48,0x8d,0x6c,0x24,0xb9,0x48,0x81,0xec,0xf0,0x00,0x00,0x00}}}};
const codepins::Table Pins={
    {"play path 1's instance create",0x235a943,{0xe8,0x58,0xb8,0xa5,0xff}},
    {"play path 1's instance setup",0x235a7cd,{0xe8,0x5e,0x14,0xa7,0xff}},
    {"play path 2's instance setup",0x235ac9e,{0xe8,0x8d,0x0f,0xa7,0xff}},
    {"play path 3's instance create",0x234966f,{0xe8,0x2c,0xcb,0xa6,0xff}},
    {"the talk handler's table thunk",0x22d6aa0,{0xe9,0xcb,0xe4,0xff,0xff}},
    {"Wwise SetPosition",RvaSetPosition,{0x48,0x83,0xf9,0xe0,0x72,0x06,0xb8,0x02,0x00,0x00,0x00,0xc3}},
    {"Wwise StopPlayingID",RvaStopPlaying,{0x85,0xc9,0x74,0x5c,0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x41,0x8b,0xf8,0x8b,0xf2}},
    {"DSTalkComponent::PlaySentence",RvaPlaySentence,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x48,0x81,0xec,0xb0,0x00,0x00,0x00,0x48,0x8b,0x05},
        // Xbox (0x233d840, DSTalkComponent vtable 0x440e400 slot 13 as on Steam): rbx/rdi in shadow slots, an rbp frame; the same
        // (this, sentence, r8d, r9) call. Two neighbours (0x233d730, 0x233d960) share its first 48 bytes: the pin runs to the
        // first instructions after the null check, where they differ.
        {{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x7c,0x24,0x18,0x55,0x48,0x8d,0x6c,0x24,0xa9,0x48,0x81,0xec,0xb0,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x45,0x47,0x41,0x8b,0xf8,0x48,0x8b,0xd9,0x48,0x85,0xd2,0x0f,0x84,-1,-1,-1,-1,0xc5,0xf9,0xef,0xc0,0x33,0xc9}}}},};
namespace {
template<class T> bool rd(const Reader& r,uint64_t at,T& v){return r&&r(at,&v,sizeof v);}
uint64_t q(const Reader& r,uint64_t at){uint64_t v=0;return rd(r,at,v)?v:0;}
bool inImage(uint64_t a,mod::ImageBase base,uint64_t end){return a>=base&&a<base.address()+end;}
bool finite3(const double (&p)[3]){return std::isfinite(p[0])&&std::isfinite(p[1])&&std::isfinite(p[2])&&std::fabs(p[0])<1e7&&std::fabs(p[1])<1e7&&std::fabs(p[2])<1e7;}
double dist3(const double (&a)[3],const double (&b)[3]){return std::sqrt((a[0]-b[0])*(a[0]-b[0])+(a[1]-b[1])*(a[1]-b[1])+(a[2]-b[2])*(a[2]-b[2]));}
bool has(const std::string& s,const char* part){return s.find(part)!=std::string::npos;}
bool endsWith(const std::string& s,const char* suffix){const size_t n=std::strlen(suffix);return s.size()>=n&&s.compare(s.size()-n,n,suffix)==0;}
template<class K> void bumpBounded(std::map<K,uint64_t>& m,const K& k,size_t limit=64){
    auto it=m.find(k);if(it!=m.end()){++it->second;return;}
    if(m.size()<limit)m.emplace(k,1);}
}
bool isPoolAddr(uint64_t obj,uint64_t poolStart,size_t poolBytes){
#ifdef MUTANT_SOUNDSYNC_POOL_ECHO
    (void)obj;(void)poolStart;(void)poolBytes;return false;
#else
    return poolBytes>0&&obj>=poolStart&&obj<poolStart+poolBytes;
#endif
}
PostOrigin postOrigin(bool inReplay,uint64_t obj,uint64_t poolStart,size_t poolBytes){
#ifdef MUTANT_SOUNDSYNC_REPLAY_GUARD
    (void)inReplay;
#else
    if(inReplay)return PostOrigin::replay;
#endif
    return isPoolAddr(obj,poolStart,poolBytes)?PostOrigin::replay:PostOrigin::native;
}
// ---- The ring ---------------------------------------------------------------------------------------------------------------------------
void HotRing::push(const HotRec& r){
    const uint32_t i=head_.fetch_add(1,std::memory_order_relaxed);
    Slot& s=slots_[i&Mask];
    s.seq.store(0,std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    s.w[0].store(uint64_t(r.kind)|uint64_t(r.a)<<32,std::memory_order_relaxed);
    s.w[1].store(uint64_t(r.b),std::memory_order_relaxed);
    s.w[2].store(r.obj,std::memory_order_relaxed);s.w[3].store(r.w3,std::memory_order_relaxed);s.w[4].store(r.w4,std::memory_order_relaxed);s.w[5].store(r.qpc,std::memory_order_relaxed);
    s.seq.store(i+1,std::memory_order_release);}
bool HotRing::pop(HotRec& r){
    const uint32_t h=head_.load(std::memory_order_acquire);
#ifndef MUTANT_SOUNDSYNC_RING_LAP
    if(h-tail_>Cap){dropped_+=h-tail_-Cap;tail_=h-Cap;}   // lapped: the oldest are gone
#endif
    if(tail_==h)return false;
    Slot& s=slots_[tail_&Mask];
    if(s.seq.load(std::memory_order_acquire)!=tail_+1)return false;   // a writer is in the middle of it: the next call
    uint64_t w[6];for(int k=0;k<6;++k)w[k]=s.w[k].load(std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_acquire);
    if(s.seq.load(std::memory_order_relaxed)!=tail_+1){++dropped_;++tail_;return false;}   // overwritten while read
    ++tail_;
    r.kind=Hot(w[0]&0xFF);r.a=uint32_t(w[0]>>32);r.b=uint32_t(w[1]);r.obj=w[2];r.w3=w[3];r.w4=w[4];r.qpc=w[5];return true;}
// ---- Reading the game ------------------------------------------------------------------------------------------------------------------
uint64_t rttiOf(const Reader& r,mod::ImageBase base,uint64_t end,uint64_t obj){
    if(!obj)return 0;
    const uint64_t vt=q(r,obj);if(!inImage(vt,base,end))return 0;
    const uint64_t fn=q(r,vt);if(!inImage(fn,base,end))return 0;
    uint8_t b[8];
    #ifndef MUTANT_SOUNDSYNC_RTTI_SHAPE
    if(!r(fn,b,8)||b[0]!=0x48||b[2]!=0x05||b[7]!=0xC3)return 0;
#else
    if(!r(fn,b,8))return 0;
#endif
    int32_t rel=0;std::memcpy(&rel,b+3,4);
    const uint64_t x=fn+7+int64_t(rel);
    if(b[1]==0x8D)return inImage(x,base,end)?x:0;
    if(b[1]==0x8B){const uint64_t v=q(r,x);return inImage(v,base,end)?v:0;}
    return 0;}
bool rttiName(const Reader& r,mod::ImageBase base,uint64_t end,uint64_t rtti,std::string& name){
    name.clear();
    if(!inImage(rtti,base,end))return false;
    const uint64_t p=q(r,rtti+game::RTTI::TypeName);if(!inImage(p,base,end))return false;
    for(unsigned i=0;i<80;++i){char c=0;if(!rd(r,p+i,c))return false;if(!c)return i>0;name.push_back(c);}
    return false;}
bool readJoints(const Reader& r,mod::ImageBase base,uint64_t entity,Joints& out){
    out=Joints{};
    if(!entity)return false;
    uint8_t a[0x3C],b[0x3C];
    #ifndef MUTANT_SOUNDSYNC_ROOT_TORN
    if(!r(entity+EntRoot,a,sizeof a)||!r(entity+EntRoot,b,sizeof b)||std::memcmp(a,b,sizeof a)!=0)return false;
#else
    if(!r(entity+EntRoot,a,sizeof a))return false;
#endif
    float rot[9];std::memcpy(out.root,a,24);std::memcpy(rot,a+24,36);
    if(!finite3(out.root))return false;
    for(float f:rot)if(!std::isfinite(f))return false;
    for(unsigned s=0;s<Slots;++s)fallbackJoint(s,out.root,out.p[s]);
    out.ok=true;
    const uint64_t sm=q(r,entity+EntModel);
    if(!sm||q(r,sm)!=base+RvaSkinnedVtable||q(r,sm+SmEntity)!=entity)return true;
    int32_t idx=-1;if(!rd(r,sm+SmPoseIdx,idx)||(idx!=0&&idx!=1))return true;
    uint8_t hdr[PoseSize];if(!r(sm+SmPoses+uint64_t(idx)*PoseSize,hdr,sizeof hdr))return true;
    int32_t state=0;std::memcpy(&state,hdr+PoseState,4);
    uint64_t mb=0,me=0;std::memcpy(&mb,hdr+PoseModel,8);std::memcpy(&me,hdr+PoseModelEnd,8);
    if(state!=PoseStateModel||!mb||me-mb!=JointCount*JointMatrixSize)return true;
    for(unsigned s=0;s<Slots;++s){
        float m[4];
        if(!r(mb+uint64_t(JointMatrixSize)*SlotJoint[s]+JointTranslation,m,sizeof m))continue;
        double jp[3]={m[0],m[1],m[2]};bool ok=true;
        for(int k=0;k<3;++k)if(!std::isfinite(m[k])||std::fabs(m[k])>10.0f)ok=false;
        if(!ok)continue;
        double w[3];
        for(int k=0;k<3;++k)w[k]=out.root[k]+jp[0]*rot[k]+jp[1]*rot[3+k]+jp[2]*rot[6+k];
        #ifndef MUTANT_SOUNDSYNC_JOINT_FAR
        if(!finite3(w)||dist3(w,out.root)>3.0)continue;
#endif
        std::memcpy(out.p[s],w,sizeof w);++out.fromModel;}
    return true;}
uint64_t talkOf(const Reader& r,mod::ImageBase base,uint64_t entity){
    int32_t n=0;if(!entity||!rd(r,entity+EntComponents,n)||n<1||n>96)return 0;
    const uint64_t arr=q(r,entity+EntComponents+8);if(!arr)return 0;
    for(int32_t i=0;i<n;++i){const uint64_t c=q(r,arr+8ull*unsigned(i));if(c&&q(r,c)==base+RvaTalkVtable)return c;}
    return 0;}
OwnerFacts ownerFacts(const Reader& r,mod::ImageBase base,uint64_t end,uint64_t ctx,uint64_t local,std::string* label){
    OwnerFacts f;if(label)label->clear();
    if(!ctx||!local)return f;
    std::string tn,cn;rttiName(r,base,end,rttiOf(r,base,end,ctx),tn);
    const uint64_t comp=endsWith(tn,"Rep")?q(r,ctx+RepComponent):ctx;
    rttiName(r,base,end,rttiOf(r,base,end,comp),cn);
    uint64_t e=comp?q(r,comp+CompOwner):0;
    std::string chain[6];int depth=-1;
    for(int k=0;k<6&&e;++k){
#ifndef MUTANT_SOUNDSYNC_OWNER_CHAIN
        if(e==local){depth=k;break;}
#else
        if(true){depth=k;break;}
#endif
        rttiName(r,base,end,rttiOf(r,base,end,e),chain[k]);e=q(r,e+EntParent);}
    f.depth=depth;
    if(label)*label=(cn.empty()?"?":cn)+(depth<0?" (not ours)":depth==0?" of the player":" of "+(chain[0].empty()?"?":chain[0])+" (depth "+std::to_string(depth)+")");
    if(depth<0)return f;
    f.customSound=has(cn,"DSCustomSoundComponent");
    f.talk=has(cn,"Talk")||has(cn,"Voice")||has(cn,"Echo");
    for(int k=0;k<depth;++k){
        const std::string& n=chain[k];
        if(has(n,"Camera"))f.camera=true;
        if(has(n,"Odradek"))f.odradek=true;
        if(has(n,"Weapon"))f.weapon=true;
        if(has(n,"Baggage")||has(n,"Cargo"))f.cargo=true;
        if(has(n,"Baby")||has(n,"BB")||has(n,"Pod"))f.bb=true;}
    return f;}
Talk readTalk(const Reader& r,mod::ImageBase base,uint64_t end,uint64_t comp,uint64_t msg,uint64_t local){
    Talk t;
    if(!comp||!msg)return t;
    const uint64_t owner=q(r,comp+CompOwner);
    t.ours=local&&owner==local;
    uint8_t stop=1;int32_t n=0;
    if(!rd(r,msg+MsgStop,stop)||!rd(r,msg+MsgCount,n)||n<1||n>64)return t;
    const uint64_t arr=q(r,msg+MsgEntries);if(!arr)return t;
    const unsigned take=unsigned(std::min(n,4));
    if(!talkOk(t.ours,stop,int(take)))return t;
    for(unsigned i=0;i<take;++i){
        const uint64_t s=q(r,arr+i*EntrySize);
        if(!s||rttiOf(r,base,end,s)!=base+RvaRttiSentence||!r(s+ObjectGuid,t.guid[t.n],16))continue;
        bool zero=true;for(int k=0;k<16;++k)zero=zero&&t.guid[t.n][k]==0;
        if(!zero)++t.n;}
    t.ok=t.n>0;return t;}
SentenceMap sentencesOf(const Reader& r,mod::ImageBase base,uint64_t end,uint64_t local){
    SentenceMap m;
    const uint64_t group=local?q(r,local+VoiceManager+ManagerGroup):0;
    if(!group){m.why="the local player has no resident sentence group";return m;}
    if(rttiOf(r,base,end,group)!=base+RvaRttiGroup){m.why="the player's voice manager group is not a DSSituationSentenceGroupResource";return m;}
    int32_t n=0;
    if(!rd(r,group+GroupSituations,n)||n<1||n>4096){m.why="the group's situation count is unreadable";return m;}
    std::vector<uint64_t> sits(static_cast<size_t>(n),0);
    if(!r(q(r,group+GroupSituations+8),sits.data(),sits.size()*8)){m.why="the group's situation array is unreadable";return m;}
    for(uint64_t s:sits){
        int32_t c=0;
        if(!s||!rd(r,s+SituationSentences,c)||c<1||c>4096)continue;
        std::vector<uint64_t> refs(static_cast<size_t>(c),0);
        if(!r(q(r,s+SituationSentences+8),refs.data(),refs.size()*8))continue;
        ++m.situations;
        for(uint64_t ps:refs){
            const uint64_t sent=ps?q(r,ps+PlayerSentenceRef):0;
            std::array<uint8_t,16> g{};
            if(!sent||!r(sent+ObjectGuid,g.data(),16))continue;
#ifndef MUTANT_SOUNDSYNC_SENTENCE_TYPE
            if(rttiOf(r,base,end,sent)!=base+RvaRttiSentence){++m.bad;continue;}
#endif
            m.by[g]=sent;}}
    m.sentences=unsigned(m.by.size());
    if(m.by.empty())m.why="the group has no readable sentence";
    return m;}
// ---- Capture ---------------------------------------------------------------------------------------------------------------------------
namespace {
void unpackPos(const HotRec& rec,double (&p)[3],bool& have){
    float f[3];uint32_t x=uint32_t(rec.w3),y=uint32_t(rec.w3>>32),z=uint32_t(rec.w4);
    std::memcpy(&f[0],&x,4);std::memcpy(&f[1],&y,4);std::memcpy(&f[2],&z,4);
    have=(rec.w4>>32)&1;for(int k=0;k<3;++k)p[k]=f[k];
    have=have&&finite3(p)&&!(p[0]==0&&p[1]==0&&p[2]==0);}
}
void Capture::feed(const HotRec& rec,const CaptureEnv& env,std::vector<Item>& out){
    switch(rec.kind){
    case Hot::reg:{
        ++s_.regs;
        if(objs_.size()>8192)objs_.clear();
        Obj o;o.ctx=rec.w3;
        OwnerFacts f;
        if(!rec.w3){f.emitter=true;o.label="registered outside a play path (footsteps by position)";}
        else f=ownerFacts(env.read,env.base,env.imageEnd,rec.w3,env.local,&o.label);
        const Class c=classify(f,env.policy);
        o.own=c.own;o.cat=c.cat;
        if(c.own==Own::denied)o.label="denied ("+std::string(c.why)+"): "+o.label;
        objs_[rec.obj]=o;return;}
    case Hot::unreg:objs_.erase(rec.obj);return;
    case Hot::rtpc:{
        auto it=objs_.find(rec.obj);if(it==objs_.end()||it->second.own==Own::none||it->second.own==Own::denied)return;
        Obj& o=it->second;float v;uint32_t bits=rec.b;std::memcpy(&v,&bits,4);
        if(!std::isfinite(v))return;
        ++s_.rtpcs;
        for(unsigned k=0;k<o.nr;++k)if(o.rt[k].id==rec.a){for(unsigned j=k;j+1<o.nr;++j)o.rt[j]=o.rt[j+1];o.nr--;break;}
        if(o.nr==MaxRtpc){for(unsigned j=0;j+1<o.nr;++j)o.rt[j]=o.rt[j+1];o.nr--;}   // newest last, the most recent kept
        o.rt[o.nr++]={rec.a,v};return;}
    case Hot::post:{
        ++s_.posts;
        auto it=objs_.find(rec.obj);
        if(it==objs_.end()||it->second.own==Own::none){++s_.unowned;return;}
        Obj& o=it->second;++s_.labels[o.label];
        if(o.own==Own::denied){++s_.denied;return;}
        if(!env.joints.ok){++s_.noJoints;return;}
        double p[3]={};bool have=false;unpackPos(rec,p,have);
        if(o.own==Own::emitter){
            const double dr=have?dist3(p,env.joints.root):1e9,df=have?std::min(dist3(p,env.joints.p[1]),dist3(p,env.joints.p[2])):1e9;
#ifndef MUTANT_SOUNDSYNC_FAR_OFF
            if(!emitterOwned(dr,df)){++s_.farOff;return;}
#endif
        }
#ifndef MUTANT_SOUNDSYNC_NO_PID
        if(rec.b==0){++s_.noPid;return;}
#endif
#ifndef MUTANT_SOUNDSYNC_LEARN
        if(allow_.learn(rec.a))++s_.learned;
#endif
        if(!allow_.sendOk(rec.a)){++s_.denied;return;}
#ifndef MUTANT_SOUNDSYNC_SEND_GATE
        if(!env.inPlay){++s_.gated;return;}
#endif
        Item it2;it2.kind=Kind::event;it2.event=rec.a;it2.cat=o.cat;it2.slot=6;
        if(have){double m=0;const unsigned s=nearestSlot(env.joints.p,p,m);int16_t off[3];
            if(offsetCm(env.joints.p[s],p,off)){it2.slot=uint8_t(s);for(int k=0;k<3;++k)it2.offCm[k]=off[k];}}
        const double tMs=env.qpcPerMs>0?double(rec.qpc)/env.qpcPerMs:env.nowMs;
        if(!repeat_.fresh(rec.a,it2.slot,tMs)){++s_.repeat;return;}
        if(!items_.take(env.nowMs)){++s_.rate;return;}
        const double age=std::max(0.0,std::min(65535.0,env.nowMs-tMs));it2.ageMs=uint16_t(age);
        it2.nrtpc=o.nr;for(unsigned k=0;k<o.nr;++k)it2.rtpc[k]=o.rt[k];
        out.push_back(it2);++s_.sent;
        if(it2.cat<CatCount)++s_.sentByCat[it2.cat];
        if(it2.slot<Slots)++s_.sentBySlot[it2.slot];
        ++(seeded(rec.a)?s_.sentSeeded:s_.sentUnseeded);
        bumpBounded(s_.sentEvents,rec.a);return;}
    case Hot::recapture:++s_.recaptured;bumpBounded(s_.recapturedEvents,rec.a);return;
    case Hot::voice:return;}
}
void Capture::line(const Talk& t,double ageMs,double nowMs,std::vector<Item>& out){
    for(unsigned i=0;i<t.n;++i){
        ++s_.voices;
#ifndef MUTANT_SOUNDSYNC_VOICE_RATE
        if(!voices_.take(nowMs)){++s_.voiceDropped;continue;}
#endif
        Item it;it.kind=Kind::voice;it.ageMs=uint16_t(std::max(0.0,std::min(65535.0,ageMs)));std::memcpy(it.guid,t.guid[i],16);out.push_back(it);}}
// ---- Receive ---------------------------------------------------------------------------------------------------------------------------
bool Receive::take(uint64_t source,const uint8_t* payload,size_t n,double nowMs){
    ++s_.payloads;
    std::vector<Item> items;
    if(!decode(payload,n,items)){++s_.bad;return false;}
    bumpBounded(s_.heardBySource,source);
    if(!sources_.count(source)&&sources_.size()>=SourcesKept){s_.refused["too many sources"]+=items.size();return true;}
    Source& src=sources_[source];
    for(const Item& it:items){
        const bool voice=it.kind==Kind::voice;++(voice?s_.voiceItems:s_.items);
#ifndef MUTANT_SOUNDSYNC_SOURCE_RATE
        if(!(voice?src.voices:src.items).take(nowMs)){++s_.rate;++s_.refused["rate"];continue;}
#endif
        if(pending_.push(source,it,nowMs))++s_.queued;else{++s_.queueFull;++s_.refused["queue full"];}}
    return true;}
Plan Receive::plan(double nowMs,bool gated,bool soundOn,bool voiceOn,const std::function<SourceView(uint64_t)>& view,const SentenceMap* sentences){
    Plan p;unsigned late=0;
    for(uint32_t pid:track_.expired(nowMs))p.stops.push_back(pid);
#ifndef MUTANT_SOUNDSYNC_RECV_GATE_STOP
    if(gated)for(uint32_t pid:track_.dropAll())p.stops.push_back(pid);
#endif   // a pause, a menu, a cutscene or a load: what plays here stops
    auto due=pending_.take(nowMs,PlaysPerTick,VoicesPerTick,late);
    s_.late+=late;
    for(const Queued& qd:due){
        const SourceView v=view?view(qd.source):SourceView{};
        const double age=double(qd.item.ageMs)+(nowMs-qd.recvMs);
        if(qd.item.kind==Kind::event){
            AdmitIn a;a.on=soundOn;a.gated=gated;a.haveBody=v.haveBody;a.bodyM=v.bodyM;a.ageMs=age;a.allowed=allow_.playOk(qd.item.event);a.slotOk=qd.item.slot<Slots;
            const Admit ad=admit(a);
            if(ad!=Admit::yes){++s_.refused[name(ad)];continue;}
            double at[3];
            if(!placeOf(v.joints.p[qd.item.slot],qd.item.offCm,at)){++s_.refused["no place"];continue;}
            PostPlan pp;pp.source=qd.source;pp.slot=qd.item.slot;pp.event=qd.item.event;pp.cat=qd.item.cat;pp.nrtpc=qd.item.nrtpc;
            for(int k=0;k<3;++k)pp.at[k]=at[k];
            for(unsigned k=0;k<qd.item.nrtpc;++k)pp.rtpc[k]=qd.item.rtpc[k];
            pp.pool=pool_.acquire(qd.source,qd.item.slot,nowMs,pp.fresh);
            p.posts.push_back(pp);++s_.planned;
            if(pp.cat<CatCount)++s_.plannedByCat[pp.cat];
            if(pp.slot<Slots)++s_.plannedBySlot[pp.slot];
            ++(seeded(pp.event)?s_.plannedSeeded:s_.plannedUnseeded);
            bumpBounded(s_.plannedEvents,pp.event);
            bumpBounded(s_.plannedBySource,pp.source);continue;}
        std::array<uint8_t,16> g;std::memcpy(g.data(),qd.item.guid,16);
        uint64_t sent=0;if(sentences){auto f=sentences->by.find(g);if(f!=sentences->by.end())sent=f->second;}
        VoiceIn vi;vi.on=voiceOn;vi.gated=gated;vi.haveBody=v.haveBody;vi.bodyM=v.bodyM;vi.ageMs=age;vi.resolved=sent!=0;vi.haveTalker=v.haveTalker;
        const AdmitVoice av=admitVoice(vi);
        if(av!=AdmitVoice::yes){++s_.refused[name(av)];continue;}
#ifndef MUTANT_SOUNDSYNC_VOICE_DEDUPE
        if(!dedupe_.fresh(qd.source,qd.item.guid,nowMs)){++s_.dupes;continue;}
#endif
        VoicePlan vp;vp.source=qd.source;std::memcpy(vp.guid,qd.item.guid,16);vp.sentence=sent;vp.entity=v.entity;p.voices.push_back(vp);++s_.voicePlanned;}
    return p;}
void Receive::posted(uint32_t pid,uint64_t source,uint32_t event,double nowMs,Plan& out){
    auto it=s_.playedEventsBySource.find(source);
    if(it==s_.playedEventsBySource.end()&&s_.playedEventsBySource.size()<64)it=s_.playedEventsBySource.emplace(source,std::map<uint32_t,uint64_t>{}).first;
    if(it!=s_.playedEventsBySource.end()){
        auto& m=it->second;auto e=m.find(event);
        if(e!=m.end())++e->second;else if(m.size()<64)m.emplace(event,1);}
    for(uint32_t s:track_.add(pid,source,nowMs))out.stops.push_back(s);}
void Receive::gone(uint64_t source,Plan& out){
    for(uint32_t s:track_.dropSource(source))out.stops.push_back(s);
#ifndef MUTANT_SOUNDSYNC_GONE_POOL
    pool_.release(source);
#endif
    pending_.forget(source);sources_.erase(source);}
void Receive::stopAll(Plan& out){for(uint32_t s:track_.dropAll())out.stops.push_back(s);pending_.clear();}
double clockMs(){return double(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count())/1e6;}
// ---- Windows -----------------------------------------------------------------------------------------------------------------------------
#ifdef _WIN32
namespace {
using FnPost=uint32_t(*)(uint32_t,uint64_t,uint32_t,void*,void*,uint32_t,void*,uint32_t);
using FnReg=int(*)(uint64_t);
using FnRtpc=int(*)(uint32_t,float,uint64_t,int32_t,int,bool);
using FnPlay6=uint64_t(*)(void*,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t);
using FnPlay7=uint64_t(*)(void*,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t);
using FnTalk=void(*)(void*,void*);
using FnSetPos=int(*)(uint64_t,const float*);
using FnStop=void(*)(uint32_t,int32_t,int);
using FnSay=bool(*)(void*,void*,int,void*);   // returns al only (both builds: mov al,1 / xor al,al)
FnPost oPost=nullptr;FnReg oReg=nullptr,oUnreg=nullptr;FnRtpc oRtpc=nullptr;FnPlay6 oPlay1=nullptr,oPlay2=nullptr;FnPlay7 oPlay3=nullptr;FnTalk oTalk=nullptr;
codepatch::Group group("soundsync");
bool gIn=false,gSound=false,gVoice=false;mod::ImageBase gBase{};uint64_t gEnd=0;
HotRing gRing;std::atomic<uint64_t> gLocal{0};std::atomic<bool> gCapture{false};
std::mutex talkLock;std::vector<TalkRec> gTalks;constexpr size_t TalkMax=16;
thread_local uint64_t tCtx=0;
thread_local unsigned tReplay=0;   // the replay call on this thread: a PostEvent detour that sees it is our own, not Sam's
struct ReplayScope{ReplayScope(){++tReplay;}~ReplayScope(){--tReplay;}};
alignas(16) uint8_t gPoolIds[PoolSize][16];bool gRegistered[PoolSize]={};
uint64_t poolId(unsigned i){return reinterpret_cast<uint64_t>(&gPoolIds[i][0]);}
bool isPool(uint64_t o){return isPoolAddr(o,poolId(0),sizeof gPoolIds);}
std::atomic<uint64_t> nPosted{0},nFailed{0},nPositioned{0},nStopped{0},nVoice{0},nVoiceRefused{0},nFaults{0},nPoolIgnored{0},nExtIgnored{0},nGlobalIgnored{0};
double qpf=1.0;
uint64_t qpc(){return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
void push(Hot kind,uint32_t a,uint32_t b,uint64_t obj,uint64_t w3,uint64_t w4){HotRec r;r.kind=kind;r.a=a;r.b=b;r.obj=obj;r.w3=w3;r.w4=w4;r.qpc=qpc();gRing.push(r);}
bool globalObj(uint64_t o){return o==0||o>=0xFFFFFFFFFFFFFFE0ull;}
uint32_t hookPost(uint32_t ev,uint64_t obj,uint32_t flags,void* cb,void* cookie,uint32_t nExt,void* ext,uint32_t pid){
    wrapguard::Scope scope;
    const uint32_t r=oPost(ev,obj,flags,cb,cookie,nExt,ext,pid);
    if(!gCapture.load(std::memory_order_relaxed))return r;
    // Our own replay (scope or pool address): record the event as provenance only, never as one of Sam's posts. The healthy replay
    // path calls the original through the trampoline and never reaches here; this closes the fallback and any foreign post.
    if(postOrigin(tReplay!=0,obj,poolId(0),sizeof gPoolIds)==PostOrigin::replay){
        if(isPool(obj))++nPoolIgnored;
        push(Hot::recapture,ev,0,obj,0,0);return r;}
    if(nExt){++nExtIgnored;return r;}   // a post with external sources is a voice: never mirrored as a sound
    if(globalObj(obj)){++nGlobalIgnored;return r;}
    double p[3]={};uint64_t w3=0,w4=0;
    if(readSafe(obj+ObjPos,p,sizeof p)){
        float f[3]={float(p[0]),float(p[1]),float(p[2])};uint32_t x,y,z;std::memcpy(&x,&f[0],4);std::memcpy(&y,&f[1],4);std::memcpy(&z,&f[2],4);
        w3=uint64_t(x)|uint64_t(y)<<32;w4=uint64_t(z)|(1ull<<32);}
    push(Hot::post,ev,r,obj,w3,w4);return r;}
int hookReg(uint64_t obj){
    wrapguard::Scope scope;
    const int r=oReg(obj);
    if(gCapture.load(std::memory_order_relaxed)){
        if(isPool(obj))++nPoolIgnored;
        else if(!globalObj(obj))push(Hot::reg,0,0,obj,tCtx,0);}
    return r;}
int hookUnreg(uint64_t obj){
    wrapguard::Scope scope;
    if(gCapture.load(std::memory_order_relaxed)){
        if(isPool(obj))++nPoolIgnored;
        else if(!globalObj(obj))push(Hot::unreg,0,0,obj,0,0);}   // before the original: the ring keeps the order of a reused id
    return oUnreg(obj);}
int hookRtpc(uint32_t id,float v,uint64_t obj,int32_t ms,int curve,bool bypass){
    wrapguard::Scope scope;
    const int r=oRtpc(id,v,obj,ms,curve,bypass);
    if(gCapture.load(std::memory_order_relaxed)){
        if(isPool(obj))++nPoolIgnored;
        else if(!globalObj(obj)){uint32_t bits;std::memcpy(&bits,&v,4);push(Hot::rtpc,id,bits,obj,0,0);}}
    return r;}
uint64_t hookPlay1(void* c,uint64_t a2,uint64_t a3,uint64_t a4,uint64_t a5,uint64_t a6){wrapguard::Scope s;const uint64_t prev=tCtx;tCtx=reinterpret_cast<uint64_t>(c);const uint64_t r=oPlay1(c,a2,a3,a4,a5,a6);tCtx=prev;return r;}
uint64_t hookPlay2(void* c,uint64_t a2,uint64_t a3,uint64_t a4,uint64_t a5,uint64_t a6){wrapguard::Scope s;const uint64_t prev=tCtx;tCtx=reinterpret_cast<uint64_t>(c);const uint64_t r=oPlay2(c,a2,a3,a4,a5,a6);tCtx=prev;return r;}
uint64_t hookPlay3(void* c,uint64_t a2,uint64_t a3,uint64_t a4,uint64_t a5,uint64_t a6,uint64_t a7){wrapguard::Scope s;const uint64_t prev=tCtx;tCtx=reinterpret_cast<uint64_t>(c);const uint64_t r=oPlay3(c,a2,a3,a4,a5,a6,a7);tCtx=prev;return r;}
void hookTalk(void* comp,void* msg){
    wrapguard::Scope scope;
    const uint64_t local=gLocal.load(std::memory_order_relaxed);
    if(gCapture.load(std::memory_order_relaxed)&&local){
        TalkRec t;t.t=readTalk(readSafe,gBase,gEnd,reinterpret_cast<uint64_t>(comp),reinterpret_cast<uint64_t>(msg),local);
        if(t.t.ok){t.qpc=qpc();std::lock_guard<std::mutex> l(talkLock);if(gTalks.size()<TalkMax)gTalks.push_back(t);}}
    oTalk(comp,msg);}
}
bool readSafe(uint64_t a,void* p,size_t n){return safecopy::copy(p,reinterpret_cast<const void*>(a),n);}
Reader liveReader(){return readSafe;}
uint64_t imageEnd(){return gEnd;}
bool install(discovery::Sampler& s,bool sound,bool voice,std::string& why){
    if(gIn)return true;
    if(!sound&&!voice)return true;
    if(!safecopy::install()){why="no fault-safe reads";return false;}
    if(auto bad=codepins::check(s,Pins);!bad.empty()){why=bad;return false;}
    gBase=s.base;gEnd=0;for(const auto& sec:s.sections)gEnd=std::max(gEnd,sec.address+sec.size-s.base.address());
    if(gEnd==0){why="the image's sections are unknown";return false;}
    qpf=1e6;   // the ring's clock is steady_clock nanoseconds
    codepatch::Memory& m=codepatch::process();codepatch::Arena& a=codepatch::arena();
    uint64_t e[8]={};bool ok=true;
    if(sound)ok=detour::install(group,m,a,s.base,PostEventSite,reinterpret_cast<uint64_t>(&hookPost),e[0],why)&&
        detour::install(group,m,a,s.base,RegisterSite,reinterpret_cast<uint64_t>(&hookReg),e[1],why)&&
        detour::install(group,m,a,s.base,UnregisterSite,reinterpret_cast<uint64_t>(&hookUnreg),e[2],why)&&
        detour::install(group,m,a,s.base,SetRtpcSite,reinterpret_cast<uint64_t>(&hookRtpc),e[3],why)&&
        detour::install(group,m,a,s.base,Play1Site,reinterpret_cast<uint64_t>(&hookPlay1),e[4],why)&&
        detour::install(group,m,a,s.base,Play2Site,reinterpret_cast<uint64_t>(&hookPlay2),e[5],why)&&
        detour::install(group,m,a,s.base,Play3Site,reinterpret_cast<uint64_t>(&hookPlay3),e[6],why);
    if(ok&&voice)ok=detour::install(group,m,a,s.base,TalkSite,reinterpret_cast<uint64_t>(&hookTalk),e[7],why);
    if(!ok){std::string ignore;group.restore(ignore);return false;}
    if(sound){oPost=reinterpret_cast<FnPost>(e[0]);oReg=reinterpret_cast<FnReg>(e[1]);oUnreg=reinterpret_cast<FnReg>(e[2]);oRtpc=reinterpret_cast<FnRtpc>(e[3]);
        oPlay1=reinterpret_cast<FnPlay6>(e[4]);oPlay2=reinterpret_cast<FnPlay6>(e[5]);oPlay3=reinterpret_cast<FnPlay7>(e[6]);}
    if(voice)oTalk=reinterpret_cast<FnTalk>(e[7]);
    gSound=sound;gVoice=voice;gIn=true;return true;}
bool installed(){return gIn;}
bool uninstall(std::string& why){
    if(!gIn)return true;
    gCapture.store(false);
    if(!group.restore(why))return false;
    gIn=false;return true;}
void setCapture(bool on){gCapture.store(on&&gIn,std::memory_order_relaxed);}
void setLocal(uint64_t e){gLocal.store(e,std::memory_order_relaxed);}
bool popHot(HotRec& r){return gRing.pop(r);}
uint64_t ringDropped(){return gRing.dropped();}
double qpcPerMs(){return qpf;}
bool popTalk(TalkRec& r){std::lock_guard<std::mutex> l(talkLock);if(gTalks.empty())return false;r=gTalks.front();gTalks.erase(gTalks.begin());return true;}
bool post(const PostPlan& p,uint32_t& pid,std::string& why){
    pid=0;
    if(!gIn||!gSound||p.pool>=PoolSize){why="sound replay is not installed";return false;}
    const uint64_t id=poolId(p.pool);
    if(!gRegistered[p.pool]){
        FnReg regFn=oReg?oReg:reinterpret_cast<FnReg>(gBase+RvaRegister);
        if(regFn(id)!=1){why="RegisterGameObj refused the object";++nFailed;return false;}
        gRegistered[p.pool]=true;}
    // AkTransform in this build: front, top, position as floats; Decima is Z up and Wwise Y up, so (x, z, y)
    const float t[9]={0,0,1,0,1,0,float(p.at[0]),float(p.at[2]),float(p.at[1])};
    if(reinterpret_cast<FnSetPos>(gBase+RvaSetPosition)(id,t)!=1){why="SetPosition refused the object";++nFailed;return false;}
    ++nPositioned;
    // the original SetRTPCValue (its detour copy): our own object is never captured, and the replay must not look like the game's
    FnRtpc setRtpc=oRtpc?oRtpc:reinterpret_cast<FnRtpc>(gBase+RvaSetRtpc);
    for(unsigned k=0;k<p.nrtpc;++k)setRtpc(p.rtpc[k].id,p.rtpc[k].value,id,0,4,false);
    FnPost postFn=oPost?oPost:reinterpret_cast<FnPost>(gBase+RvaPostEvent);
    {
        ReplayScope replay;   // if the detour sees this call, it must attribute it to the replay, never to Sam
        pid=postFn(p.event,id,0,nullptr,nullptr,0,nullptr,0);
    }
    if(!pid){why="the game did not start the event";++nFailed;return false;}
    ++nPosted;return true;}
void stop(uint32_t pid){if(!gIn||!pid)return;reinterpret_cast<FnStop>(gBase+RvaStopPlaying)(pid,0,4);++nStopped;}
bool playSentence(uint64_t comp,uint64_t sentence,std::string& why){
    if(!gIn||!gVoice){why="voice replay is not installed";++nVoiceRefused;return false;}
    if(!comp||q(readSafe,comp)!=gBase+RvaTalkVtable||q(readSafe,gBase+RvaTalkVtable+TalkVtableSlot)!=gBase+RvaPlaySentence){why="not a DSTalkComponent";++nVoiceRefused;return false;}
    if(rttiOf(readSafe,gBase,gEnd,sentence)!=gBase+RvaRttiSentence){why="not a SentenceResource";++nVoiceRefused;return false;}
    const bool r=reinterpret_cast<FnSay>(gBase+RvaPlaySentence)(reinterpret_cast<void*>(comp),reinterpret_cast<void*>(sentence),0,nullptr);
    if(!r){why="PlaySentence did not take the line";++nVoiceRefused;return false;}
    ++nVoice;return true;}
Stats stats(){Stats s;s.posted=nPosted;s.postFailed=nFailed;s.positioned=nPositioned;s.stopped=nStopped;s.voicesPlayed=nVoice;s.voiceRefused=nVoiceRefused;s.faults=nFaults;s.poolIgnored=nPoolIgnored;s.extIgnored=nExtIgnored;s.globalIgnored=nGlobalIgnored;return s;}
#else
bool readSafe(uint64_t,void*,size_t){return false;}
Reader liveReader(){return {};}
uint64_t imageEnd(){return 0;}
bool install(discovery::Sampler&,bool,bool,std::string& why){why="sound sync needs the game";return false;}
bool installed(){return false;}
bool uninstall(std::string&){return true;}
void setCapture(bool){}
void setLocal(uint64_t){}
bool popHot(HotRec&){return false;}
uint64_t ringDropped(){return 0;}
double qpcPerMs(){return 1e6;}
bool popTalk(TalkRec&){return false;}
bool post(const PostPlan&,uint32_t& pid,std::string& why){pid=0;why="sound sync needs the game";return false;}
void stop(uint32_t){}
bool playSentence(uint64_t,uint64_t,std::string& why){why="sound sync needs the game";return false;}
Stats stats(){return {};}
#endif
}
