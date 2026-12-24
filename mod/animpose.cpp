// The SkinnedModel animate hook (animpose.h). Ported with permission from Stranded Together
// (TrollTaylor/stranded-together@781ee2a): native/mod/real_body.cpp (Detour, ApplyBody, CheckHdr, CallPoseFns,
// CheckHookSites), docs/real-partner-body.md section 3.
#include "animpose.h"
#include "codepins.h"
#include "image.h"
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <stdexcept>
#include <thread>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
namespace mod::animpose {
namespace {
// One joint record of the game's pose (layout::JointBytes): rotation xyzw, translation xyz w, scale xyz w.
struct Rec {float q[4];float t[4];float s[4];};
static_assert(sizeof(Rec)==layout::JointBytes,"joint record");
template<class T> bool rd(const Env& e,uint64_t at,T& v){return e.read(e.ctx,at,&v,sizeof v);}
bool finite3(const float* v){return std::isfinite(v[0])&&std::isfinite(v[1])&&std::isfinite(v[2]);}
bool unitQ(const float* q,float tol){
    for(int i=0;i<4;++i)if(!std::isfinite(q[i]))return false;
    return std::fabs(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3]-1.f)<=tol;}
// The rotation `cur` moved towards `b` by w (0..1) on the short way round, unit again.
void nlerp(float* cur,const enemypose::Quat& b,float w){
    const float d=cur[0]*b[0]+cur[1]*b[1]+cur[2]*b[2]+cur[3]*b[3],sgn=d<0?-1.f:1.f;
    float r[4],m=0;
    for(int i=0;i<4;++i){r[i]=cur[i]*(1.f-w)+sgn*b[size_t(i)]*w;m+=r[i]*r[i];}
    m=std::sqrt(m);
    if(!(m>1e-6f)){for(int i=0;i<4;++i)cur[i]=sgn*b[size_t(i)];return;}
    for(int i=0;i<4;++i)cur[i]=r[i]/m;}
}

// The Xbox app's compile (docs/design/xbox.md) has its own bytes for each: other saved registers and frame sizes; in the
// tail the pose's finish (Steam's call that copies the pose and sets state 2) is inlined before the same matrices call
// (the map's hand site puts the tail at its `mov rcx,rdi`), and the [rbx+0x338] test compares with a zero register;
// the getter computes the same +0x250 index * 0x70 + 0x170 in other instructions.
const codepins::Table& pins(){
    static const codepins::Table table={
        {"SkinnedModel animate",Animate,{0x40,0x55,0x48,0x81,0xec,0xf0,0x00,0x00,0x00,0x48,0x8d,0x6c,0x24,0x20,0x48,0x89,0x9d,0xe8,0x00,0x00,0x00,0x48,0x89,0xb5},
            {{"xbox",{0x40,0x55,0x57,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x81,0xec,0xd0,0x01,0x00,0x00,0x48,0x8d,0x6c,0x24,0x40,0x48,0x89,0x9d}}}},
        {"animate tail (model matrices, bounds)",AnimateTail,{0x48,0x8b,0xcf,0xe8,-1,-1,-1,-1,0x83,0xbb,0x38,0x03,0x00,0x00,0x00,0x74,0x16,0x4c,0x8d,0x83,0xe0,0x02,0x00,0x00,
            0x48,0x8b,0xcf,0x48,0x8d,0x93,0x08,0x03,0x00,0x00,0xe8},
            {{"xbox",{0x48,0x8b,0xcf,0x44,0x89,0x65,0x30,0xe8,-1,-1,-1,-1,0x44,0x39,0xa3,0x38,0x03,0x00,0x00,0x74,0x16,0x4c,0x8d,0x83,0xe0,0x02,0x00,0x00,
                0x48,0x8b,0xcf,0x48,0x8d,0x93,0x08,0x03,0x00,0x00,0xe8}}}},
        {"pose model matrices",ModelMatrices,{0x4c,0x8b,0xdc,0x57,0x41,0x57,0x48,0x81,0xec,0x58,0x01,0x00,0x00,0x48,0x8b,0x05},
            {{"xbox",{0x4c,0x8b,0xdc,0x53,0x56,0x48,0x81,0xec,0xb8,0x00,0x00,0x00,0x48,0x8b,0x05}}}},
        {"pose bounds",Bounds,{0x40,0x53,0x48,0x81,0xec,0x90,0x00,0x00,0x00,0x48,0x8b,0x05},
            {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x70,0x48,0x8b,0x41,0x20,0x4d,0x8b,0xd8,0x4c,0x8b,0xd2}}}},
        {"forced model update",ForcedUpdate,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x30,0xc5,0xf8,0x29,0x74,0x24,0x20,0x48,0x8b,0xf9,0xe8},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0xe8,-1,-1,-1,-1,0x48,0x8d,0x9f,0xa8,0x03,0x00,0x00}}}},
        {"current pose getter",PoseGetter,{0x48,0x63,0x81,0x50,0x02,0x00,0x00,0x48,0x6b,0xd0,0x70,0x48,0x8d,0x81,0x70,0x01,0x00,0x00,0x48,0x03,0xc2,0xc3},
            {{"xbox",{0x48,0x63,0x81,0x50,0x02,0x00,0x00,0x48,0x6b,0xc0,0x70,0x48,0x05,0x70,0x01,0x00,0x00,0x48,0x03,0xc1,0xc3}}}}};
    return table;
}
size_t entryBytes(const discovery::Sampler& s){
#ifndef MUTANT_ANIMPOSE_ENTRY_PINNED_LENGTH
    if(const auto* m=s.base.map();m&&m->name&&std::string(m->name)=="xbox")return EntryBytesXbox;
#else
    (void)s;
#endif
    return EntryBytes;
}
const codepins::Table& setterPins(){
    static const codepins::Table t{
        {"animation setter (bool)",0x23971e0,{0x48,0x85,0xc9,0x74,0x2b,0x48,0x63,0xc2,0x48,0x8d,0x14,0x40,0x48,0xc1,0xe2,0x04}},
        {"animation setter (float)",0x2397220,{0x48,0x85,0xc9,0x74,0x33,0x48,0x63,0xc2,0x48,0x8d,0x14,0x40,0x48,0xc1,0xe2,0x04}},
        {"animation setter (vec3)",0x2397260,{0x48,0x85,0xc9,0x74,0x46,0x48,0x63,0xc2,0x48,0x8d,0x14,0x40,0x48,0xc1,0xe2,0x04}},
        {"animation setter (vec4)",0x23972c0,{0x48,0x85,0xc9,0x74,0x41,0x48,0x63,0xc2,0x48,0x8d,0x14,0x40,0x48,0xc1,0xe2,0x04}}};
    return t;
}
bool settersOk(const discovery::Sampler& s){
#ifndef MUTANT_ANIMPOSE_SETTERS_UNCHECKED
    return codepins::check(s,setterPins()).empty();
#else
    (void)s;return true;
#endif
}
std::string verifyPins(discovery::Sampler& s){
#ifdef MUTANT_ANIMPOSE_NO_PIN
    (void)s;return {};   // the mutant: any build is taken for the pinned one
#else
    if(auto why=codepins::check(s,pins());!why.empty())return why;
    auto target=[&](uint64_t call,uint64_t want,const char* what)->std::string{   // the e8 at `call`, its target must be `want`
        const auto why=codepins::reaches(s,what,call,1,5,want);
        if(why.find("not readable")!=std::string::npos)return std::string(what)+" call is not readable";
        if(!why.empty())return std::string(what)+" call does not lead to the pinned function";
        return {};};
    if(auto why=target(AnimateTail+3,ModelMatrices,"animate tail model matrices");!why.empty())return why;
    if(auto why=target(AnimateTail+AnimateTailBoundsCall,Bounds,"animate tail bounds");!why.empty())return why;
    uint64_t slot0=0,getter=0;
    if(!s.read(s.base+SkinnedModelVtable,&slot0,8)||!s.read(s.base+SkinnedModelVtable+PoseGetterSlot,&getter,8))return "the SkinnedModel vtable is not readable";
    if(slot0!=s.base+SkinnedModelSlot0||getter!=s.base+PoseGetter)return "the SkinnedModel vtable differs from the pinned build";
    return {};
#endif
}

charfit::Rig identityRig(unsigned joints){
    charfit::Rig r;r.map.resize(joints);for(unsigned i=0;i<joints;++i)r.map[i]=int(i);
    r.hips=1;return r;}

struct Hook::Slot {
    std::atomic<uint64_t> model{0};     // 0: free or closing; published last by add(), cleared first by remove()
    std::atomic<uint32_t> inside{0};    // detours reading this slot's data now
    std::atomic<uint64_t> animated{0};  // animate calls the game made for the model
    std::atomic<uint64_t> wrote{0},refused{0};   // this body's poses written and refused (a snapshot of the global counters, per body)
    // the registration: written only while model is 0 and nobody is inside
    uint64_t entity=0,skeleton=0;uint16_t joints=0;float ratio=1.f,spread=0.f;bool latched=false;
    std::array<int16_t,JointsMax> map{};std::array<int,2> arms{-1,-1};
    std::array<float,JointsMax*3> latchT{},latchS{};
    // the game thread's own
    uint64_t seenAnimated=0,lastGameMs=0;
};

Hook::Hook(size_t slots,const Env& env,const enemypose::Board& board):env_(env),board_(board),size_(slots<1?1:slots>SlotsMax?SlotsMax:slots),slots_(new Slot[size_]){}
Hook::~Hook()=default;

int Hook::find(uint64_t model) const {
    if(!model)return -1;
    const size_t n=high_.load(std::memory_order_acquire);
    for(size_t i=0;i<n;++i)if(slots_[i].model.load(std::memory_order_acquire)==model)return int(i);
    return -1;}
bool Hook::has(uint64_t model) const {return find(model)>=0;}
size_t Hook::busy() const {
    size_t n=0;const size_t high=high_.load(std::memory_order_acquire);
    for(size_t i=0;i<high;++i)if(slots_[i].model.load(std::memory_order_acquire)==0&&slots_[i].inside.load(std::memory_order_acquire)!=0)++n;
    return n;}

bool Hook::add(const Registration& r){
    if(!r.entity||!r.model||r.joints<2||r.joints>JointsMax||r.rig.map.size()<r.joints)return false;
    if(r.latch&&r.latch->size()!=r.joints)return false;
    if(!std::isfinite(r.fit.ratio)||!(r.fit.ratio>0))return false;
    if(find(r.model)>=0&&!remove(r.model))return false;   // the same body again: its data may have changed
    const size_t n=high_.load(std::memory_order_acquire);
    int at=-1;
    for(size_t i=0;i<n&&at<0;++i)if(slots_[i].model.load(std::memory_order_acquire)==0&&slots_[i].inside.load(std::memory_order_acquire)==0)at=int(i);
    const bool grow=at<0;
    if(grow){if(n>=size_){overflow_.fetch_add(1,std::memory_order_relaxed);return false;}at=int(n);}
    Slot& s=slots_[size_t(at)];
    s.entity=r.entity;s.skeleton=r.skeleton;s.joints=r.joints;s.ratio=r.fit.ratio;
    s.spread=std::isfinite(r.fit.armSpreadDeg)?r.fit.armSpreadDeg:0.f;s.arms=r.rig.arms;
#ifdef MUTANT_ANIMPOSE_ARM_SPREAD_DROPPED
    s.spread=0.f;   // the mutant: the hook writes Sam's arm angles on a wide body
#endif
    for(size_t j=0;j<JointsMax;++j){const int t=j<r.joints?r.rig.map[j]:-1;s.map[j]=int16_t(t>=0&&t<int(r.joints)?t:-1);}
    s.latched=r.latch!=nullptr;
    if(r.latch)for(size_t j=0;j<r.joints;++j){const auto& f=(*r.latch)[j];
        for(size_t k=0;k<3;++k){s.latchT[j*3+k]=f.t[k];s.latchS[j*3+k]=f.s[k];}}
    s.seenAnimated=s.animated.load(std::memory_order_relaxed);s.lastGameMs=0;
    used_.fetch_add(1,std::memory_order_acq_rel);
    s.model.store(r.model,std::memory_order_seq_cst);   // last: a detour that finds it reads the data above
    if(grow)high_.store(n+1,std::memory_order_release);
    return true;}

bool Hook::remove(uint64_t model,uint32_t waitMs){
    const int at=find(model);
    if(at<0)return true;
    Slot& s=slots_[size_t(at)];
    s.model.store(0,std::memory_order_seq_cst);
    used_.fetch_sub(1,std::memory_order_acq_rel);
#ifndef MUTANT_ANIMPOSE_REMOVE_NO_DRAIN
    const auto until=std::chrono::steady_clock::now()+std::chrono::milliseconds(waitMs);
    while(s.inside.load(std::memory_order_seq_cst)!=0){
        if(std::chrono::steady_clock::now()>=until){drainTimeouts_.fetch_add(1,std::memory_order_relaxed);return false;}
        std::this_thread::yield();}
#endif
    return true;}

void Hook::afterAnimate(uint64_t model){
    if(!model)return;
    if(used_.load(std::memory_order_relaxed)!=0)posed(model);   // every other model: two loads
    if(sizedN_.load(std::memory_order_relaxed)!=0)resize(model);}
bool Hook::size(uint64_t model,uint64_t entity,float k){
    if(!model||!entity||!std::isfinite(k)||k<.05f||k>20.f)return false;
    Sized* free=nullptr;
    for(auto& s:sizes_){const uint64_t m=s.model.load(std::memory_order_acquire);if(!m&&!free)free=&s;
        if(m!=model)continue;
        if(k==1.f){s.model.store(0,std::memory_order_seq_cst);sizedN_.fetch_sub(1,std::memory_order_acq_rel);return true;}
        s.entity.store(entity,std::memory_order_relaxed);s.k.store(k,std::memory_order_release);return true;}
    if(k==1.f)return true;
    if(!free)return false;
    free->entity.store(entity,std::memory_order_relaxed);free->k.store(k,std::memory_order_relaxed);free->model.store(model,std::memory_order_seq_cst);sizedN_.fetch_add(1,std::memory_order_acq_rel);return true;}
void Hook::sweep(const std::function<bool(uint64_t,uint64_t)>& there){
    for(auto& s:sizes_){const uint64_t m=s.model.load(std::memory_order_acquire);if(!m||there(m,s.entity.load(std::memory_order_relaxed)))continue;
        s.model.store(0,std::memory_order_seq_cst);sizedN_.fetch_sub(1,std::memory_order_acq_rel);}}
// After the pose is there: the root's scale, and the matrices and bounds again. Everything below the root takes it from there.
void Hook::resize(uint64_t model){
    for(auto& s:sizes_){if(s.model.load(std::memory_order_acquire)!=model)continue;
        const float k=s.k.load(std::memory_order_acquire);const uint64_t entity=s.entity.load(std::memory_order_relaxed);const Env& e=env_;
        uint64_t vt=0,owner=0;int32_t idx=-1;if(!rd(e,model,vt)||!rd(e,model+layout::Entity,owner)||!rd(e,model+layout::PoseIndex,idx))return;
#ifndef MUTANT_ANIMPOSE_SIZE_UNCHECKED
        if(vt!=e.vtable||owner!=entity||(idx!=0&&idx!=1))return;   // freed, and something else in its place
#endif
        const uint64_t pose=model+layout::Poses+uint64_t(idx)*layout::PoseBytes;int32_t state=0,boundsOn=0;uint64_t lb=0,le=0;
        if(!rd(e,pose+layout::State,state)||!rd(e,pose+layout::Local,lb)||!rd(e,pose+layout::LocalEnd,le)||state!=layout::StateModel||!lb||le<lb+layout::JointBytes)return;
        Rec root;if(!e.read(e.ctx,lb,&root,sizeof root))return;
        for(size_t i=0;i<3;++i)root.s[i]=k;
        if(!e.write(e.ctx,lb,&root,sizeof root))return;
        rd(e,model+layout::BoundsOn,boundsOn);e.matrices(e.ctx,pose);if(boundsOn!=0)e.bounds(e.ctx,pose,model+layout::BoneBoxes,model+layout::Aabb);
        return;}}
void Hook::posed(uint64_t model){
    int at=find(model);
#ifdef MUTANT_ANIMPOSE_WRITES_UNREGISTERED
    if(at<0&&high_.load(std::memory_order_acquire)>0)at=0;   // the mutant: a model of the table's first slot, whichever it is
#endif
    if(at<0)return;
    Slot& s=slots_[size_t(at)];
    s.inside.fetch_add(1,std::memory_order_seq_cst);
#ifndef MUTANT_ANIMPOSE_WRITES_UNREGISTERED
    if(s.model.load(std::memory_order_seq_cst)!=model){s.inside.fetch_sub(1,std::memory_order_seq_cst);return;}   // removed (or another body) since the scan
#endif
    const int done=run(s,model);
    if(done>0)s.wrote.fetch_add(1,std::memory_order_relaxed);else if(done<0)s.refused.fetch_add(1,std::memory_order_relaxed);
    s.inside.fetch_sub(1,std::memory_order_seq_cst);}

int Hook::run(Slot& s,uint64_t model){
    const Env& e=env_;
    uint64_t vt=0,owner=0;
    if(!rd(e,model,vt)||!rd(e,model+layout::Entity,owner)){unreadable_.fetch_add(1,std::memory_order_relaxed);return -1;}
#ifndef MUTANT_ANIMPOSE_NO_VTABLE_CHECK
    if(vt!=e.vtable){refusedCheck_.fetch_add(1,std::memory_order_relaxed);return -1;}   // the game freed the model and reused the memory
#endif
#ifndef MUTANT_ANIMPOSE_NO_ENTITY_CHECK
    if(owner!=s.entity){refusedCheck_.fetch_add(1,std::memory_order_relaxed);return -1;}
#endif
    if(forcing_.load(std::memory_order_relaxed)!=model){s.animated.fetch_add(1,std::memory_order_relaxed);gameUpdates_.fetch_add(1,std::memory_order_relaxed);}
    int32_t idx=-1;
    if(!rd(e,model+layout::PoseIndex,idx)){unreadable_.fetch_add(1,std::memory_order_relaxed);return -1;}
    if(idx!=0&&idx!=1){refusedCheck_.fetch_add(1,std::memory_order_relaxed);return -1;}
    const uint64_t pose=model+layout::Poses+uint64_t(idx)*layout::PoseBytes;
    uint8_t hdr[layout::PoseBytes];
    if(!e.read(e.ctx,pose,hdr,sizeof hdr)){unreadable_.fetch_add(1,std::memory_order_relaxed);return -1;}
    auto field=[&](size_t off,auto& v){std::memcpy(&v,hdr+off,sizeof v);};
    uint64_t skeleton=0,lb=0,le=0,mb=0,me=0;int32_t state=0;
    field(layout::Skeleton,skeleton);field(layout::State,state);field(layout::Local,lb);field(layout::LocalEnd,le);field(layout::Matrices,mb);field(layout::MatricesEnd,me);
    const size_t n=s.joints;
    if(!skeleton||skeleton!=s.skeleton||state!=layout::StateModel||!lb||le-lb!=n*layout::JointBytes||!mb||me-mb!=n*layout::MatrixBytes){
        refusedCheck_.fetch_add(1,std::memory_order_relaxed);return -1;}
    enemypose::Snapshot snap;
    if(board_.lookup(s.entity,snap)!=enemypose::Board::Find::Yes||snap.joints==0){refusedPose_.fetch_add(1,std::memory_order_relaxed);return -1;}
    if(snap.joints!=n||snap.hipsJoint>=snap.joints||!(snap.weight>=0.f&&snap.weight<=1.f)||!finite3(snap.hips.data())
       ||std::fabs(snap.hips[0])>enemypose::HipsMax||std::fabs(snap.hips[1])>enemypose::HipsMax||std::fabs(snap.hips[2])>enemypose::HipsMax){
        refusedCheck_.fetch_add(1,std::memory_order_relaxed);return -1;}
    if(snap.weight==0.f)return 0;
    for(size_t j=1;j<n;++j)if(snap.has(unsigned(j))&&!unitQ(snap.q[j].data(),0.02f)){refusedPose_.fetch_add(1,std::memory_order_relaxed);return -1;}
    Rec cur[JointsMax];
    if(!e.read(e.ctx,lb,cur,n*sizeof(Rec))){unreadable_.fetch_add(1,std::memory_order_relaxed);return -1;}
    const float w=snap.weight;
    if(s.latched)for(size_t j=1;j<n;++j){   // the body's own bind translations and scales (the root is the game's)
        for(size_t k=0;k<3;++k){cur[j].t[k]=s.latchT[j*3+k];cur[j].s[k]=s.latchS[j*3+k];}}
    for(size_t j=1;j<n;++j){
        if(!snap.has(unsigned(j)))continue;
        const int t=s.map[j];
        if(t<1)continue;   // not on this body, or its root
        if(!unitQ(cur[t].q,0.1f)){refusedPose_.fetch_add(1,std::memory_order_relaxed);return -1;}
        if(s.spread!=0.f&&(t==s.arms[0]||t==s.arms[1]))nlerp(cur[t].q,charfit::spreadArm(snap.q[j],s.spread),w);   // a wide body's arms out
        else nlerp(cur[t].q,snap.q[j],w);}
    const int h=s.map[snap.hipsJoint];
    if(h>=1){
#ifdef MUTANT_ANIMPOSE_HIPS_UNSCALED
        const float k=1.f;
#else
        const float k=s.ratio;
#endif
        for(size_t i=0;i<3;++i)cur[h].t[i]=cur[h].t[i]*(1.f-w)+snap.hips[i]*k*w;}
    if(!e.write(e.ctx,lb,cur,n*sizeof(Rec))){unreadable_.fetch_add(1,std::memory_order_relaxed);return -1;}
    int32_t boundsOn=0;rd(e,model+layout::BoundsOn,boundsOn);
    e.matrices(e.ctx,pose);
    if(boundsOn!=0)e.bounds(e.ctx,pose,model+layout::BoneBoxes,model+layout::Aabb);
    writes_.fetch_add(1,std::memory_order_relaxed);return 1;}

size_t Hook::tick(uint64_t now,bool awake,uint32_t forceMs){
    size_t made=0;
    const size_t n=high_.load(std::memory_order_acquire);
    for(size_t i=0;i<n;++i){
        Slot& s=slots_[i];
        const uint64_t model=s.model.load(std::memory_order_acquire);
        if(!model)continue;
        const uint64_t a=s.animated.load(std::memory_order_relaxed);
        if(a!=s.seenAnimated||!s.lastGameMs){s.seenAnimated=a;s.lastGameMs=now?now:1;continue;}
#ifndef MUTANT_ANIMPOSE_FORCE_WHILE_ASLEEP
        if(!awake)continue;
#endif
        if(!forceMs||now<s.lastGameMs+forceMs||!env_.forced)continue;   // 0: never forced
        uint64_t vt=0,owner=0;   // the model is still the one registered, or nothing is called
        if(!rd(env_,model,vt)||!rd(env_,model+layout::Entity,owner)||vt!=env_.vtable||owner!=s.entity){refusedCheck_.fetch_add(1,std::memory_order_relaxed);continue;}
        forcing_.store(model,std::memory_order_seq_cst);
        env_.forced(env_.ctx,model);
        forcing_.store(0,std::memory_order_seq_cst);
        forced_.fetch_add(1,std::memory_order_relaxed);++made;}
    return made;}

bool Hook::bodyCounters(uint64_t model,uint64_t& written,uint64_t& refused) const {
    const int at=find(model);if(at<0)return false;
    written=slots_[size_t(at)].wrote.load(std::memory_order_relaxed);refused=slots_[size_t(at)].refused.load(std::memory_order_relaxed);return true;}

Counters Hook::counters() const {
    Counters c;
    c.writes=writes_.load(std::memory_order_relaxed);c.refusedCheck=refusedCheck_.load(std::memory_order_relaxed);
    c.refusedPose=refusedPose_.load(std::memory_order_relaxed);c.unreadable=unreadable_.load(std::memory_order_relaxed);
    c.gameUpdates=gameUpdates_.load(std::memory_order_relaxed);c.forced=forced_.load(std::memory_order_relaxed);
    c.overflow=overflow_.load(std::memory_order_relaxed);c.drainTimeouts=drainTimeouts_.load(std::memory_order_relaxed);
    c.registered=used_.load(std::memory_order_relaxed);return c;}

std::string plan(discovery::Sampler& s,codepatch::Memory& memory,codepatch::Arena& arena,codepatch::Group& group,uint64_t detour,uint8_t*& trampoline){
    if(auto why=verifyPins(s);!why.empty())return why;
    const size_t n=entryBytes(s);
    uint8_t entry[EntryBytesMax];
    const uint64_t at=s.base+Animate;
    if(!codepins::read(s,at,entry,n))return "the animate entry is not readable";
    if(!trampoline)trampoline=arena.take(48);
    if(!trampoline)return "the animate trampoline could not be allocated";
    std::memcpy(trampoline,entry,n);
    const auto back=codepatch::jump(codepatch::Jump::Ind14,reinterpret_cast<uint64_t>(trampoline)+n,at+n);
    std::memcpy(trampoline+n,back.data(),back.size());
    memory.flush(trampoline,n+back.size());
    std::string why;
    if(!group.apply({codepatch::code("animate entry",at,codepatch::jump(codepatch::Jump::Rax12,at,detour,n),std::vector<uint8_t>(entry,entry+n))},why))return why.empty()?"the animate entry could not be patched":why;
    return {};}

namespace {
size_t wantedSlots=SlotsDefault;const enemypose::Board* wantedBoard=nullptr;
std::atomic<Hook*> theHook{nullptr};
}
void configure(size_t slots,const enemypose::Board* board){wantedSlots=slots<1?SlotsDefault:slots;wantedBoard=board;}
Hook* hook(){return theHook.load(std::memory_order_acquire);}

#ifdef _WIN32
namespace {
uint8_t* trampolinePiece=nullptr;
codepatch::Group group("animpose");
std::atomic<bool> up{false};
mod::ImageBase image={};
bool winRead(void*,uint64_t at,void* out,size_t n){SIZE_T got=0;return at>=0x10000&&at<0x800000000000ULL&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(at),out,n,&got)&&got==n;}
bool winWrite(void*,uint64_t at,const void* in,size_t n){SIZE_T got=0;return at>=0x10000&&at<0x800000000000ULL&&WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(at),in,n,&got)&&got==n;}
void winMatrices(void*,uint64_t pose){reinterpret_cast<void(*)(void*)>(image+ModelMatrices)(reinterpret_cast<void*>(pose));}
void winBounds(void*,uint64_t pose,uint64_t boxes,uint64_t aabb){
    reinterpret_cast<void(*)(void*,void*,void*)>(image+Bounds)(reinterpret_cast<void*>(pose),reinterpret_cast<void*>(boxes),reinterpret_cast<void*>(aabb));}
void winForced(void*,uint64_t model){reinterpret_cast<void(*)(void*)>(image+ForcedUpdate)(reinterpret_cast<void*>(model));}
// The game's animate(model, dt): the original through the trampoline, then the table.
void detour(void* model,float dt){
    reinterpret_cast<void(*)(void*,float)>(trampolinePiece)(model,dt);
    if(Hook* h=theHook.load(std::memory_order_acquire))h->afterAnimate(reinterpret_cast<uint64_t>(model));}
}
std::string install(discovery::Sampler& s){
    if(up.load())return {};
    if(!wantedBoard)return "no pose board";
    image=s.base;
    if(auto why=plan(s,codepatch::process(),codepatch::arena(),group,reinterpret_cast<uint64_t>(&detour),trampolinePiece);!why.empty())return why;
    if(!theHook.load()){
        Env env;env.read=winRead;env.write=winWrite;env.matrices=winMatrices;env.bounds=winBounds;env.forced=winForced;env.vtable=s.base+SkinnedModelVtable;
        theHook.store(new Hook(wantedSlots,env,*wantedBoard),std::memory_order_release);   // never freed: a worker may still be inside after shutdown
    }
    up=true;return {};}
void uninstall(){
    if(!up.exchange(false))return;
    group.restore();}
bool installed(){return up.load();}
#else
std::string install(discovery::Sampler&){return "Windows only";}
void uninstall(){}
bool installed(){return false;}
#endif
}
