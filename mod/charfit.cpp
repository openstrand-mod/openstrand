// Retargeting maths for character bodies (charfit.h). Ported with permission from Stranded Together
// (TrollTaylor/stranded-together@781ee2a, native/mod/real_body.cpp: Plausible, FinishLatch, LegLength).
#include "charfit.h"
#include <cmath>
#include <unordered_map>
namespace mod::charfit {
namespace {
bool finite3(const Vec3f& v){return std::isfinite(v[0])&&std::isfinite(v[1])&&std::isfinite(v[2]);}
float len3(const Vec3f& v){return std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);}
float legLength(const Frame& f,const std::array<int,4>& idx){
    float sum=0;for(int i:idx)sum+=len3(f[size_t(i)].t);
    return sum/2;
}
}
Rig makeRig(const std::vector<std::string>& poseNames,const std::vector<std::string>& bodyNames,const Params& p){
    Rig r;std::unordered_map<std::string,int> byName;
    for(size_t i=0;i<bodyNames.size();++i)byName.emplace(bodyNames[i],int(i));   // the first of a repeated name stays
    auto find=[&](size_t samIdx)->int{
        if(samIdx>=poseNames.size())return -1;
        auto it=byName.find(poseNames[samIdx]);return it==byName.end()?-1:it->second;};
    r.map.assign(poseNames.size(),-1);
    for(size_t j=0;j<poseNames.size();++j)r.map[j]=find(j);
    r.hips=find(p.samPelvis);
    for(size_t k=0;k<4;++k)r.legs[k]=find(p.samLegs[k]);
    for(size_t k=0;k<2;++k)r.arms[k]=find(p.samArms[k]);
    if(!r.legsMapped())r.legs={-1,-1,-1,-1};
    return r;
}
bool plausible(const Frame& f,const Rig& rig,const Params& p,float* hipsLen){
    for(const Joint& j:f){
        const Quat& q=j.q;float n=q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3];
        if(!(n>p.normLow&&n<p.normHigh))return false;
        for(int k=0;k<3;++k){
            if(!std::isfinite(j.t[size_t(k)])||std::fabs(j.t[size_t(k)])>p.transMax)return false;
            if(!(j.s[size_t(k)]>p.scaleMin&&j.s[size_t(k)]<p.scaleMax))return false;
        }
    }
    if(rig.hips<0||size_t(rig.hips)>=f.size())return false;
    float l=len3(f[size_t(rig.hips)].t);
    if(hipsLen)*hipsLen=l;
    return l>p.pelvisMin&&l<p.pelvisMax;
}
bool Latch::feed(const Frame& f){
    if(done())return false;
    ++seen_;
    bool good=f.size()==joints_&&plausible(f,rig_,p_);
    if(good){last_=f;++good_;}
    return !done();
}
bool Latch::done() const {
#ifdef MUTANT_CHARFIT_LATCH_ONE_FRAME
    return good_>=1||seen_>=p_.latchMaxSeen;
#else
    return good_>=p_.latchFrames||seen_>=p_.latchMaxSeen;
#endif
}
Fit computeFit(const Frame& latched,const Rig& rig,const Params& p,bool sameSkeleton){
    Fit fit;
    if(sameSkeleton||rig.hips<0||size_t(rig.hips)>=latched.size())return fit;
    float hl=len3(latched[size_t(rig.hips)].t);
    if(!std::isfinite(hl)||!(p.samPelvisLen>0))return fit;
    fit.ok=true;
    float r=hl/p.samPelvisLen;fit.pelvisRatio=r;
    if(rig.legsMapped()&&p.samLegLen>0){
        bool inside=true;for(int i:rig.legs)inside=inside&&size_t(i)<latched.size();
        if(inside){
            float legBody=legLength(latched,rig.legs);
            if(legBody>p.legMin&&p.samLegLen>p.legMin){
                fit.legRatio=legBody/p.samLegLen;
#ifndef MUTANT_CHARFIT_LEG_CHECK_OFF
                if(std::fabs(r/fit.legRatio-1.0f)>p.legTolerance){r=fit.legRatio;fit.legUsed=true;}
#endif
            }
        }
    }
#ifndef MUTANT_CHARFIT_NO_CLAMP
    if(r<p.ratioMin){r=p.ratioMin;fit.clamped=true;}
    if(r>p.ratioMax){r=p.ratioMax;fit.clamped=true;}
#endif
    fit.ratio=r;
    return fit;
}
bool apply(const skeleton::Pose& pose,const Rig& rig,const Fit& fit,Joint* body,size_t n,Stats& st,const Params& p){
    bool bad=!body||pose.joints==0||pose.set.size()!=pose.joints||pose.q.size()!=pose.joints||pose.joints>rig.map.size()
        ||pose.hipsJoint>=pose.joints||!finite3(pose.hips)||!std::isfinite(fit.ratio);
    for(size_t j=0;!bad&&j<pose.joints;++j){
        if(!pose.set[j])continue;
        const Quat& q=pose.q[j];
        for(float c:q)if(!std::isfinite(c))bad=true;
        if(!bad){float m=q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3];if(!(std::fabs(m-1.f)<=p.unitTolerance))bad=true;}
    }
    if(bad){++st.refusedBad;return false;}
    for(size_t j=0;j<pose.joints;++j){
        if(!pose.set[j])continue;
#ifndef MUTANT_CHARFIT_ROOT_WRITTEN
        if(j==0)continue;
#endif
        int t=rig.map[j];
        if(t<0||size_t(t)>=n)continue;
#ifndef MUTANT_CHARFIT_ROOT_WRITTEN
        if(t==0)continue;
#endif
        Joint& b=body[t];Quat q=pose.q[j];
        float d=q[0]*b.q[0]+q[1]*b.q[1]+q[2]*b.q[2]+q[3]*b.q[3];
        float sgn=d<0?-1.f:1.f;
        float m=std::sqrt(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3]);
        for(size_t i=0;i<4;++i)b.q[i]=sgn*q[i]/m;
#ifndef MUTANT_CHARFIT_ARM_SPREAD_ANY
        if(t==rig.arms[0]||t==rig.arms[1])b.q=spreadArm(b.q,fit.armSpreadDeg);
#else
        b.q=spreadArm(b.q,fit.armSpreadDeg);
#endif
#ifdef MUTANT_CHARFIT_SCALE_WRITTEN
        b.s={1,1,1};
#endif
        ++st.jointsWritten;
    }
    int h=rig.map[pose.hipsJoint];
    if(h>0&&size_t(h)<n){
#ifdef MUTANT_CHARFIT_HIPS_UNSCALED
        const float k=1.f;
#else
        const float k=fit.ratio;
#endif
        for(size_t i=0;i<3;++i)body[h].t[i]=pose.hips[i]*k;
    }
    ++st.applied;
    return true;
}
Quat spreadArm(const Quat& q,float spreadDeg){
#ifdef MUTANT_CHARFIT_ARM_SPREAD_OFF
    return q;
#endif
    if(spreadDeg==0.f||!std::isfinite(spreadDeg))return q;
    // q * (a turn about local z by -spread, Hamilton xyzw): outward for either arm (charfit.h Fit::armSpreadDeg)
#ifndef MUTANT_CHARFIT_ARM_SPREAD_SIDE
    const float h=-spreadDeg*3.14159265f/360.f,z=std::sin(h),w=std::cos(h);
#else
    const float h=spreadDeg*3.14159265f/360.f,z=std::sin(h),w=std::cos(h);
#endif
    return {q[0]*w+q[1]*z,q[1]*w-q[0]*z,q[3]*z+q[2]*w,q[3]*w-q[2]*z};}
}
