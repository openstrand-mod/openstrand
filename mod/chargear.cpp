#include "chargear.h"
#include "gamelayout.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace mod::chargear {
namespace {
bool q(const discovery::Sampler& s,uint64_t a,uint64_t& v){v=0;return a&&a<0x800000000000ULL&&s.read(a,&v,8);}
bool isA(const discovery::Sampler& s,uint64_t object,uint64_t vtable){
    uint64_t v=0;
#ifndef MUTANT_CHARGEAR_READ_UNCHECKED
    return object&&q(s,object,v)&&v==s.base+vtable;
#else
    (void)vtable;return object&&q(s,object,v);
#endif
}
// A Decima String: a pointer to its NUL-terminated text. Printable, 1..63 characters.
std::string text(const discovery::Sampler& s,uint64_t at){
    char t[64]{};if(!at||at>=0x800000000000ULL||!s.read(at,t,sizeof t))return {};
    std::string out;for(char c:t){if(!c)return out;if(c<32||c>126)return {};out+=c;}
    return {};
}
// An Array<T>: int count at +0, data pointer at +8.
bool array(const discovery::Sampler& s,uint64_t at,uint32_t most,int32_t& count,uint64_t& data){
    count=0;data=0;
    if(!s.read(at,&count,4)||count<0||uint32_t(count)>most||!q(s,at+8,data))return false;
    return count==0||data;
}
bool helpers(const discovery::Sampler& s,uint64_t set,std::vector<Helper>& out){
    if(!isA(s,set,SkeletonHelpersVtable))return false;
    int32_t n=0;uint64_t data=0;if(!array(s,set+HelpersArray,MaxHelpers,n,data))return false;
    for(int32_t i=0;i<n&&out.size()<MaxHelpers;++i){
        const uint64_t h=data+HelperStride*uint64_t(i);Helper x;uint64_t name=0;int32_t index=-1;
        if(!s.read(h,x.matrix.data(),sizeof x.matrix)||!q(s,h+HelperName,name)||!s.read(h+HelperIndex,&index,4))return false;
        x.name=text(s,name);x.joint=index;
        if(!x.name.empty())out.push_back(std::move(x));
    }
    return true;
}
}
std::optional<Model> readModel(const discovery::Sampler& s,uint64_t entity){
    uint64_t model=0,resource=0,art=0,component=0;
    if(!q(s,entity+game::Entity::Model,model)||!isA(s,model,SkinnedModelVtable))return std::nullopt;
    if(!q(s,model+ModelResource,resource)||!isA(s,resource,SkinnedModelResourceVtable))return std::nullopt;
    Model m;
    // The lookup's own order (0x1423900e0): the entity's ArtParts component's resource, else the model resource's.
    if(q(s,entity+EntityArtParts,component)&&component&&isA(s,component,ArtPartsDataVtable))q(s,component+game::EntityComponent::Resource,art);
    else q(s,resource+ResourceArtParts,art);
    if(art&&isA(s,art,ArtPartsDataResourceVtable)){
        int32_t n=0;uint64_t data=0;if(!array(s,art+ArtOrientationHelpers,MaxHelperSets,n,data))return std::nullopt;
        for(int32_t i=0;i<n;++i){uint64_t set=0;if(!q(s,data+8*uint64_t(i),set)||!helpers(s,set,m.helpers))return std::nullopt;}
    }else{
        int32_t n=0;uint64_t data=0;if(!array(s,resource+ResourceHelpers,MaxHelperSets,n,data))return std::nullopt;
        for(int32_t i=0;i<n;++i){uint64_t set=0;if(!q(s,data+8*uint64_t(i),set)||!helpers(s,set,m.helpers))return std::nullopt;}
    }
    // The joint names of the current pose's skeleton (Skeleton.Joints: count +0x20, data +0x28; Joint: Name +0, 0x10 each).
    int32_t k=0;uint64_t skeleton=0;
    if(!s.read(model+game::SkinnedModel::PoseIndex,&k,4)||k<0||k>1||!q(s,model+game::SkinnedModel::skeletonOf(k),skeleton)||!skeleton)return std::nullopt;
    int32_t joints=0;uint64_t list=0;
    if(!array(s,skeleton+game::Skeleton::JointCount,MaxJoints,joints,list)||!joints)return std::nullopt;
    for(int32_t j=0;j<joints;++j){uint64_t name=0;if(!q(s,list+game::Skeleton::JointBytes*uint64_t(j),name))return std::nullopt;m.joints.push_back(text(s,name));}
    return m;
}
const char* routeText(Route r){return r==Route::Own?"its own helper":r==Route::Joint?"the joint":r==Route::Measured?"the joint, measured on this porter":"nowhere";}
Mat44 identity(){Mat44 m{};m[0]=m[5]=m[10]=m[15]=1.f;return m;}
Mat44 multiply(const Mat44& a,const Mat44& b){
    Mat44 out{};
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j){double v=0;for(unsigned k=0;k<4;++k)v+=double(a[4*i+k])*b[4*k+j];out[4*i+j]=float(v);}
    return out;
}
Mat44 rigidInverse(const Mat44& m){
    Mat44 out=identity();
    for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j)out[4*i+j]=m[4*j+i];
    for(unsigned j=0;j<3;++j){double t=0;for(unsigned k=0;k<3;++k)t-=double(m[12+k])*out[4*k+j];out[12+j]=float(t);}
    return out;
}
Mat44 fitted(const Mat44& h,const characters::GearFit& fit){
    Mat44 m=h;
#ifndef MUTANT_CHARGEAR_FIT_IGNORED
    for(unsigned i=0;i<3;++i)m[12+i]=h[12+i]*fit.scale+fit.offset[i];
#else
    (void)fit;
#endif
    return m;
}
Anchor anchorFor(const std::string& name,const Model& sam,const Model& body,const characters::GearFit& fit){
    Anchor a;
    const Helper* mine=sam.helper(name);
    // Sam's own helper says where the piece belongs: on which joint (by name), at which matrix.
    if(!mine||mine->joint<0||size_t(mine->joint)>=sam.joints.size()||sam.joints[size_t(mine->joint)].empty())return a;
    const std::string& joint=sam.joints[size_t(mine->joint)];
    a.samJoint=mine->joint;
#ifndef MUTANT_CHARGEAR_SCALE_UNSET
    a.scale=fit.scale;
#endif
    if(const Helper* own=body.helper(name)){
        const bool sameJoint=own->joint>=0&&size_t(own->joint)<body.joints.size()&&body.joints[size_t(own->joint)]==joint;
#ifdef MUTANT_CHARGEAR_OWN_ANY
        (void)sameJoint;if(true){
#else
        if(sameJoint){
#endif
            a.route=Route::Own;a.at=name;a.joint=own->joint;return a;}
    }
    // The body's joint of the same name (offered bodies have Sam's names in Sam's order; the name is what the lookup uses).
    int found=-1;
#ifndef MUTANT_CHARGEAR_JOINT_INDEX
    for(size_t j=0;j<body.joints.size();++j)if(body.joints[j]==joint){found=int(j);break;}
#else
    if(size_t(mine->joint)<body.joints.size())found=mine->joint;
#endif
    if(found<0)return a;
    a.route=Route::Joint;a.at=joint;a.joint=found;
#ifndef MUTANT_CHARGEAR_NO_LOCAL
    a.local=fitted(mine->matrix,fit);
#else
    a.local=identity();
#endif
    return a;
}
int nearestJoint(const std::vector<std::optional<Mat44>>& locals){
    int best=-1;double bestD=0;
    for(size_t j=0;j<locals.size();++j){
        if(!locals[j])continue;
        const auto& m=*locals[j];const double d=double(m[12])*m[12]+double(m[13])*m[13]+double(m[14])*m[14];
#ifndef MUTANT_CHARGEAR_NEAREST_FIRST
        if(best<0||d<bestD){best=int(j);bestD=d;}
#else
        if(best<0){best=int(j);bestD=d;}
#endif
    }
    return best;
}
Anchor measuredAnchor(int samJoint,const Mat44& local,const Model& sam,const Model& body,const characters::GearFit& fit){
    Anchor a;
    if(samJoint<0||size_t(samJoint)>=sam.joints.size()||sam.joints[size_t(samJoint)].empty())return a;
    const std::string& joint=sam.joints[size_t(samJoint)];
    for(size_t j=0;j<body.joints.size();++j)if(body.joints[j]==joint){
        a.route=Route::Measured;a.at=joint;a.joint=int(j);a.samJoint=samJoint;a.local=fitted(local,fit);a.scale=fit.scale;return a;}
    return a;
}
uint64_t gearBody(uint64_t samBody,uint64_t characterBody,bool loading){
#ifndef MUTANT_CHARGEAR_SAM_WHILE_SHOWN
    if(characterBody)return characterBody;
#endif
#ifndef MUTANT_CHARGEAR_LOADING_SAM
    if(loading)return 0;
#else
    (void)loading;
#endif
    return samBody;
}
std::optional<Mat44> measured(const gear::Node& body,const Mat44& jm,const gear::Node& copy){
    if(!body.posed||!copy.posed)return std::nullopt;
    for(float x:jm)if(!std::isfinite(x))return std::nullopt;
    // The joint in the world: its model rows in the body's frame (rows: right, forward, up), its translation from the body's place.
    gear::Node joint;joint.posed=true;
    for(unsigned i=0;i<3;++i){
        double p=body.position[i];for(unsigned k=0;k<3;++k)p+=double(jm[12+k])*body.rotation[3*k+i];
        joint.position[i]=p;
        for(unsigned j=0;j<3;++j){double r=0;for(unsigned k=0;k<3;++k)r+=double(jm[4*i+k])*body.rotation[3*k+j];joint.rotation[3*i+j]=float(r);}
    }
    return gear::helperOffset(joint,copy);
}
double offMm(const Mat44& a,const Mat44& b){
    double d=0;for(unsigned i=12;i<15;++i)d+=(double(a[i])-b[i])*(double(a[i])-b[i]);
    return std::sqrt(d)*1000.0;
}
std::optional<Mat44> jointModel(const discovery::Sampler& s,uint64_t entity,int joint){
    uint64_t model=0,matrices=0;int32_t k=0;Mat44 m{};
    if(joint<0||joint>=int(MaxJoints)||!q(s,entity+game::Entity::Model,model)||!isA(s,model,SkinnedModelVtable))return std::nullopt;
    if(!s.read(model+game::SkinnedModel::PoseIndex,&k,4)||k<0||k>1)return std::nullopt;
    if(!q(s,model+game::SkinnedModel::Poses+game::SkinnedModel::PoseBytes*uint64_t(k)+PoseModelMatrices,matrices)||!matrices)return std::nullopt;
    if(!s.read(matrices+ModelMatrixStride*uint64_t(joint),m.data(),sizeof m))return std::nullopt;
    return m;
}

bool podFollowsMask(const std::string& helper){
#ifdef MUTANT_CHARGEAR_POD_HIDDEN
    return false;
#else
    return helper=="HLP_Bbp";
#endif
}
uint64_t selfGearBody(bool on,uint64_t live,uint64_t standing){
    if(!on)return 0;
#ifndef MUTANT_CHARGEAR_SELF_STANDING_ONLY
    return live?live:standing;
#else
    return standing;
#endif
}
bool SelfWait::ready(uint64_t body,bool could,bool wanted,bool made,uint64_t now){
#ifndef MUTANT_CHARGEAR_SELF_WAIT_SAME_BODY
    if(body!=body_){body_=body;stood_=false;waiting_=false;timing_=false;}
#else
    if(body!=body_){body_=body;waiting_=false;timing_=false;}
#endif
    if(!body||!could)return true;   // nothing stands in now: the gate decides as it did
#ifndef MUTANT_CHARGEAR_SELF_WAIT_AGAIN
    if(stood_)return true;
#endif
    if(!timing_){timing_=true;since_=now;}
    const bool over=now-since_>=WaitMs;
#ifndef MUTANT_CHARGEAR_SELF_WAIT_FOREVER
    bool go=!wanted||made||over;
#else
    bool go=!wanted||made;
#endif
#ifdef MUTANT_CHARGEAR_SELF_WAIT_UNWANTED
    go=made||over;
#endif
#ifdef MUTANT_CHARGEAR_SELF_NO_WAIT
    go=true;
#endif
    if(!go){if(!waiting_){waiting_=true;++waits_;}return false;}
    if(waiting_&&wanted&&!made)++timeouts_;
    waited_=waiting_?now-since_:0;
    stood_=true;waiting_=false;return true;
}
gear::WornSet selfWorn(const gear::WornSet& worn,bool casesDrawn){
#ifdef MUTANT_CHARGEAR_SELF_PACK_ALWAYS
    (void)casesDrawn;return worn;
#else
    if(casesDrawn)return worn;
    gear::WornSet out;const uint32_t pack=gear::helperHash("HLP_Backpack");
    for(auto& w:worn)if(w.helper!=pack)out.push_back(w);
    return out;
#endif
}
std::vector<uint64_t> ownPieces(const std::vector<gear::Piece>& plan,const std::set<std::string>& copied,uint64_t boots){
    std::vector<uint64_t> out;
    for(const auto& p:plan)if(p.parent<0&&p.source&&copied.count(p.helper))out.push_back(p.source);
#ifndef MUTANT_CHARGEAR_SAM_BOOTS
    if(boots)out.push_back(boots);
#endif
    return out;
}
void SourceHider::tick(const std::vector<uint64_t>& sources,bool hide,Api& api){
    // What we hid and no longer should: shown again when it still reads as a gear entity and is hidden.
    for(auto it=hidden_.begin();it!=hidden_.end();){
        const uint64_t e=*it;
        const auto st=api.state(e);
        if(!st){it=hidden_.erase(it);continue;}   // gone: nothing is written
#ifndef MUTANT_CHARGEAR_SELF_NO_RESTORE
        const bool keep=hide&&st->worn&&std::find(sources.begin(),sources.end(),e)!=sources.end();
#else
        const bool keep=true;
#endif
        if(keep){++it;continue;}
#ifndef MUTANT_CHARGEAR_SELF_RESTORE_ALL
        if(!st->shown){api.show(e,true);++restores_;}
#else
        api.show(e,true);++restores_;
#endif
        it=hidden_.erase(it);
    }
    if(!hide)return;
    for(uint64_t e:sources){
        const auto st=api.state(e);
#ifndef MUTANT_CHARGEAR_SELF_HIDE_UNWORN
        if(!st||!st->worn)continue;   // not this porter's worn gear (any more): never written
#else
        if(!st)continue;
#endif
#ifndef MUTANT_CHARGEAR_SELF_NO_REHIDE
        const bool again=st->shown;
#else
        const bool again=st->shown&&!hidden_.count(e);
#endif
        if(!again)continue;
        api.show(e,false);
        if(hidden_.insert(e).second)++hides_;else ++rehides_;
    }
}
unsigned SelfUnsolid::tick(const std::vector<uint64_t>& pieces,const Api& api){
    // A piece no longer worn is forgotten (gone with the body or taken off it): nothing is written to it.
    for(auto it=off_.begin();it!=off_.end();)it=std::find(pieces.begin(),pieces.end(),*it)==pieces.end()?off_.erase(it):std::next(it);
    if(!api.solid||!api.set)return 0;
    unsigned thrown=0;
    for(uint64_t e:pieces){
        if(!e)continue;
        const auto solid=api.solid(e);
        if(!solid){++unread_;continue;}   // not ours to switch: left as it is
#ifndef MUTANT_CHARGEAR_UNSOLID_ONCE
        if(!*solid)continue;
#else
        if(!*solid||off_.count(e))continue;   // a piece the game made solid again stays solid
#endif
#ifndef MUTANT_CHARGEAR_UNSOLID_SKIP
        api.set(e,false);
#endif
        off_.insert(e);++thrown;++switched_;
    }
    return thrown;
}
}
