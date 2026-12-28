#include "packlook.h"
#include "gear.h"
#include "gamelayout.h"
#include <cmath>
#include <cstring>
#include <string>
namespace mod::packlook {
namespace {
bool q(const discovery::Sampler& s,uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&s.read(at,&v,8);}
constexpr unsigned MaxSiblings=64;
Parts partsOf(const discovery::Sampler& s,uint64_t e,unsigned most){
    Parts p;uint64_t flags=0;const auto tree=charlooks::readTree(s,e);
    if(!tree||tree->shown.empty()||tree->shown.size()>most||!q(s,e+gear::Flags,flags))return p;
    p.n=uint8_t(tree->shown.size());p.shown=(flags&gear::FlagVisible)!=0;
    for(size_t i=0;i<tree->shown.size();++i)if(tree->shown[i])p.on|=1u<<i;
    return p;}
std::string helperName(const discovery::Sampler& s,uint64_t e){
    uint64_t mover=0,at=0;char text[24]{};
    if(!q(s,e+gear::Mover,mover)||!mover||!q(s,mover+gear::HelperName,at)||!at||!s.read(at,text,sizeof text-1))return {};
    return text;}
bool finite(const float* f,unsigned n){for(unsigned i=0;i<n;++i)if(!std::isfinite(f[i]))return false;return true;}
bool partsOk(const Parts& p,unsigned most){return p.n<=most&&(p.n>=32||!(p.on>>p.n))&&(p.n||!p.shown);}
}
const char* helperOf(Child c){
    static const char* const names[Children]={"","HLP_WeaponGpcs","HLP_RainCover","HLP_PodPouch","HLP_Cilinder","HLP_Item_a"};
    return c<Children?names[c]:"";}
std::array<uint64_t,Children> childrenOf(const discovery::Sampler& s,uint64_t pack){
    std::array<uint64_t,Children> out{};uint64_t c=0;
    if(!q(s,pack+gear::FirstChild,c))return out;
    for(unsigned n=0;c&&n<MaxSiblings;++n){
        uint64_t v=0,parent=0;
#ifndef MUTANT_PACKLOOK_WEAPON_COUNTS
        const bool plain=q(s,c,v)&&v==s.base+gear::EntityVtable;   // a stowed weapon hangs there, too, and is no part of the pack's look
#else
        const bool plain=q(s,c,v);
#endif
        if(plain&&q(s,c+gear::ParentOffset,parent)&&parent==pack){
            const auto at=helperName(s,c);
            for(unsigned k=0;k<Children;++k)if(!out[k]&&at==helperOf(Child(k))){out[k]=c;break;}}
        if(!q(s,c+gear::NextSibling,c))break;}
    return out;}
namespace {
// A model's skeleton, how many joints it has and where the local ones of the pose just made are.
struct Skin {Body body;int32_t n=0;uint64_t joints=0;};
std::optional<Skin> skinOf(const discovery::Sampler& s,uint64_t entity){
    Skin k;int32_t i=0;
    if(!q(s,entity+game::Entity::Model,k.body.model)||!k.body.model||!s.read(k.body.model+game::SkinnedModel::PoseIndex,&i,4)||i<0||i>1)return std::nullopt;
    if(!q(s,k.body.model+game::SkinnedModel::skeletonOf(i),k.body.skeleton)||!k.body.skeleton||!s.read(k.body.skeleton+game::Skeleton::JointCount,&k.n,4))return std::nullopt;
    if(!q(s,k.body.model+game::SkinnedModel::jointsOf(i),k.joints)||!k.joints)return std::nullopt;
    return k;}
constexpr size_t JointFloats=12;
charfit::Joint jointOf(const float* x){charfit::Joint j;j.q={x[0],x[1],x[2],x[3]};j.t={x[4],x[5],x[6]};j.s={x[8],x[9],x[10]};return j;}
std::optional<charfit::Frame> localJoints(const discovery::Sampler& s,const Skin& k){
    std::vector<float> rec(size_t(k.n)*JointFloats);
    if(!s.read(k.joints,rec.data(),rec.size()*sizeof(float))||!finite(rec.data(),unsigned(rec.size())))return std::nullopt;
    charfit::Frame f;for(int32_t j=0;j<k.n;++j)f.push_back(jointOf(&rec[JointFloats*size_t(j)]));
    return f;}
std::string jointName(const discovery::Sampler& s,uint64_t names,int32_t j){
    uint64_t at=0;char text[40]{};
    if(!q(s,names+game::Skeleton::JointBytes*uint64_t(j),at)||!at||!s.read(at,text,sizeof text-1))return {};
    return text;}
using Q=enemypose::Quat;using V=enemypose::Vec3f;
Q times(const Q& a,const Q& b){return {a[3]*b[0]+a[0]*b[3]+a[1]*b[2]-a[2]*b[1],a[3]*b[1]-a[0]*b[2]+a[1]*b[3]+a[2]*b[0],a[3]*b[2]+a[0]*b[1]-a[1]*b[0]+a[2]*b[3],a[3]*b[3]-a[0]*b[0]-a[1]*b[1]-a[2]*b[2]};}
V turned(const Q& r,const V& v){
    const V t{2*(r[1]*v[2]-r[2]*v[1]),2*(r[2]*v[0]-r[0]*v[2]),2*(r[0]*v[1]-r[1]*v[0])};
    return {v[0]+r[3]*t[0]+r[1]*t[2]-r[2]*t[1],v[1]+r[3]*t[1]+r[2]*t[0]-r[0]*t[2],v[2]+r[3]*t[2]+r[0]*t[1]-r[1]*t[0]};}
bool unit(const Q& r){return std::fabs(r[0]*r[0]+r[1]*r[1]+r[2]*r[2]+r[3]*r[3]-1.f)<0.02f;}
constexpr int32_t MaxBodyJoints=512;
}
std::optional<charfit::Frame> readJoints(const discovery::Sampler& s,uint64_t pack,Body& b){
    const auto k=skinOf(s,pack);if(!k||k->n!=int32_t(Joints))return std::nullopt;
    auto f=localJoints(s,*k);if(f)b=k->body;
    return f;}
std::optional<Harness> harnessOf(const discovery::Sampler& s,uint64_t belt,uint64_t wearer){
    Harness h;h.belt=belt;h.wearer=wearer;
    const auto piece=skinOf(s,belt),body=skinOf(s,wearer);uint64_t names=0;
    if(!piece||!body||piece->n!=int32_t(HarnessJoints)||body->n<=0||body->n>MaxBodyJoints||!q(s,piece->body.skeleton+game::Skeleton::Joints,names)||!names)return std::nullopt;
    for(unsigned j=0;j<HarnessJoints;++j)if(jointName(s,names,int32_t(j))!=HarnessNames[j])return std::nullopt;
    if(!q(s,body->body.skeleton+game::Skeleton::Joints,names)||!names)return std::nullopt;
    unsigned found=0;
    for(int32_t j=0;j<body->n&&found<WornJoints;++j){const auto name=jointName(s,names,j);
        for(unsigned k=0;k<WornJoints;++k)if(name==HarnessNames[WornFirst+k]){h.at[k]=uint16_t(j);++found;}}
    if(found!=WornJoints)return std::nullopt;
    const auto own=localJoints(s,*piece);if(!own)return std::nullopt;
    h.own=*own;h.model=piece->body;h.body=body->body;return h;}
std::optional<charfit::Frame> harnessPose(const discovery::Sampler& s,const Harness& h){
    const auto body=skinOf(s,h.wearer);
    if(!body||body->body.model!=h.body.model||body->body.skeleton!=h.body.skeleton||h.own.size()!=HarnessJoints)return std::nullopt;
    charfit::Frame f=h.own;
    for(unsigned k=0;k<WornJoints;++k){float x[JointFloats];
        if(h.at[k]>=body->n||!s.read(body->joints+sizeof x*h.at[k],x,sizeof x)||!finite(x,JointFloats))return std::nullopt;
        const auto j=jointOf(x);if(!unit(j.q))return std::nullopt;
        f[WornFirst+k].q=j.q;f[WornFirst+k].t=j.t;}
    // from the hips to the pack's joint, which hangs on the fourth of the spine; the hips are the way back
    Q turn{0,0,0,1};V at{0,0,0};
#ifndef MUTANT_PACKLOOK_HARNESS_FIFTH
    constexpr std::array<unsigned,4> way{2,3,4,HarnessPack};
#else
    constexpr std::array<unsigned,5> way{2,3,4,5,HarnessPack};
#endif
    for(const unsigned j:way){const V step=turned(turn,f[j].t);for(unsigned i=0;i<3;++i)at[i]+=step[i];turn=times(turn,f[j].q);}
    const Q back{-turn[0],-turn[1],-turn[2],turn[3]};const V away=turned(back,at);
#ifndef MUTANT_PACKLOOK_HARNESS_STANDS
    f[HarnessHips].q=back;f[HarnessHips].t={-away[0],-away[1],-away[2]};
#else
    (void)away;
#endif
    return f;}
Frame frameOf(const charfit::Frame& f){
    Frame w;if(f.size()!=Joints)return w;
    for(unsigned j=0;j<SentJoints;++j)for(unsigned i=0;i<4;++i)w.q[j][i]=f[FirstJoint+j].q[i];
    for(size_t m=0;m<Moving.size();++m)for(unsigned i=0;i<3;++i)w.t[m][i]=f[Moving[m]].t[i];
    return w;}
std::optional<Look> read(const discovery::Sampler& s,uint64_t pack){
    uint64_t v=0;if(!q(s,pack,v)||v!=s.base+gear::BackpackVtable)return std::nullopt;
    Look l;l.pack=partsOf(s,pack,MaxPackParts);if(!l.pack.n)return std::nullopt;
    l.pack.shown=true;                                              // the pack itself is hidden while a copy stands for it (chargear.h)
    const auto kids=childrenOf(s,pack);
    for(unsigned k=0;k<Children;++k)if(kids[k])l.child[k]=partsOf(s,kids[k],MaxChildParts);
    Body b;if(const auto f=readJoints(s,pack,b)){
        l.frame=frameOf(*f);}
    return l;}
bool close(const Look& a,const Look& b){
    if(!(a.pack==b.pack)||a.child!=b.child||a.frame.has_value()!=b.frame.has_value())return false;
    if(!a.frame)return true;
    for(unsigned j=0;j<SentJoints;++j){float dot=0;for(unsigned i=0;i<4;++i)dot+=a.frame->q[j][i]*b.frame->q[j][i];
        const float side=dot<0?-1.f:1.f;for(unsigned i=0;i<4;++i)if(std::fabs(a.frame->q[j][i]-side*b.frame->q[j][i])>TurnStep)return false;}
#ifndef MUTANT_PACKLOOK_STRETCH_UNSENT
    for(size_t m=0;m<Moving.size();++m)for(unsigned i=0;i<3;++i)if(std::fabs(a.frame->t[m][i]-b.frame->t[m][i])>PlaceStep)return false;
#endif
    return true;}
bool sane(const Look& l){
    if(!l.pack.n||!partsOk(l.pack,MaxPackParts))return false;
    for(const auto& c:l.child)if(!partsOk(c,MaxChildParts))return false;
    if(!l.frame)return true;
    for(const auto& r:l.frame->q){if(!finite(r.data(),4))return false;float n=0;for(float x:r)n+=x*x;if(std::fabs(n-1.f)>0.02f)return false;}
    for(const auto& t:l.frame->t)for(float x:t)if(!std::isfinite(x)||std::fabs(x)>1.5f)return false;
    return true;}
std::vector<Change> changes(const Look& have,const Look& want){
    std::vector<Change> out;
    const auto piece=[&](unsigned k,const Parts& h,const Parts& w){
#ifndef MUTANT_PACKLOOK_OTHER_MODEL
        if(!w.n||h.n!=w.n)return;
#else
        if(!w.n)return;
#endif
#ifndef MUTANT_PACKLOOK_HIDDEN_DRAWN
        const uint32_t on=k==Children||w.shown?w.on:0;
#else
        const uint32_t on=w.on;
#endif
        for(unsigned i=0;i<w.n;++i)if(((h.on^on)>>i)&1)out.push_back({k,int(i),((on>>i)&1)!=0});
        if(k!=Children&&w.shown&&!h.shown)out.push_back({k,-1,true});};
    piece(Children,have.pack,want.pack);
    for(unsigned k=0;k<Children;++k)piece(k,have.child[k],want.child[k]);
    return out;}
charfit::Frame over(const charfit::Frame& own,const Frame& w){
    charfit::Frame f=own;if(f.size()!=Joints)return f;
    for(unsigned j=0;j<SentJoints;++j)for(unsigned i=0;i<4;++i)f[FirstJoint+j].q[i]=w.q[j][i];
#ifndef MUTANT_PACKLOOK_FOLDED
    for(size_t m=0;m<Moving.size();++m)for(unsigned i=0;i<3;++i)f[Moving[m]].t[i]=w.t[m][i];
#endif
    return f;}
bool moved(const charfit::Frame& a,const charfit::Frame& b){
    if(a.size()!=b.size())return true;
    for(size_t j=0;j<a.size();++j)for(unsigned i=0;i<3;++i)if(std::fabs(a[j].t[i]-b[j].t[i])>0.002f)return true;
    return false;}
enemypose::Snapshot snapshot(uint64_t entity,const charfit::Frame& f){
    enemypose::Snapshot s;s.entity=entity;s.joints=uint16_t(f.size());s.hipsJoint=1;s.weight=1;
    for(unsigned i=0;i<3&&f.size()>1;++i)s.hips[i]=f[1].t[i];       // its place as the latch has it: the hook writes one joint's place from the pose
    for(size_t j=1;j<f.size();++j)s.set(unsigned(j),enemypose::Quat{f[j].q[0],f[j].q[1],f[j].q[2],f[j].q[3]});
    return s;}
}
