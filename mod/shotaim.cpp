#include "shotaim.h"
#include <cmath>
namespace mod::shotaim {
const char* name(Verdict v){
    switch(v){
        case Verdict::fixed:return "re-aimed";
        case Verdict::none:return "not at a body";
        case Verdict::nearer:return "the game aimed nearer";
        case Verdict::notRay:return "not along the camera";
        case Verdict::tooBig:return "too big a change";}
    return "?";}
bool active(const Gate& g){
#ifdef MUTANT_SHOTAIM_ALWAYS
    (void)g;return true;
#else
    if(g.level!=hostiledmg::Level::Full)return false;
    return g.optedIn&&g.hostileRun&&g.running&&g.inWorld&&!g.down&&!g.safeZone;
#endif
}
const char* why(const Gate& g){
    if(g.level!=hostiledmg::Level::Full)return "the damage level here is stamina (the server's rule or this player's consent)";
    if(!g.optedIn)return "hostile mode is off for this player";
    if(!g.hostileRun)return "the loaded job is not a hostile race";
    if(!g.running)return "the race is not under way";
    if(!g.inWorld)return "not in the world (loading or an event)";
    if(g.down)return "this player is down";
    if(g.safeZone)return "inside the start or finish zone";
    return "";}
bool forward(const std::array<float,9>& r,double (&out)[3]){
    double n=0;
    for(int k=0;k<3;++k){const double v=r[size_t(3+k)];if(!std::isfinite(v))return false;out[k]=v;n+=v*v;}
    if(!(n>=0.81&&n<=1.21))return false;   // a rotation's row is a unit vector
    n=std::sqrt(n);for(double& v:out)v/=n;return true;}
namespace {
bool finite(const double (&a)[3]){return std::isfinite(a[0])&&std::isfinite(a[1])&&std::isfinite(a[2]);}
// The camera ray (cam + a fwd, a >= 0) against a body's axis segment: the distance along the ray of the nearest points, and how far
// apart they are. Returns false when the body is not on the ray (behind, nearer than MinM, farther than MaxM, off its axis by radius).
bool onRay(const Camera& c,const Body& b,double radius,double& a,double (&aim)[3],double* miss=nullptr,double least=MinM){
    double u[3],w0[3];
    for(int k=0;k<3;++k){u[k]=b.top[k]-b.base[k];w0[k]=c.at[k]-b.base[k];}
    double fu=0,uu=0,fw=0,uw=0;
    for(int k=0;k<3;++k){fu+=c.fwd[k]*u[k];uu+=u[k]*u[k];fw+=c.fwd[k]*w0[k];uw+=u[k]*w0[k];}
    double t=0;
    const double den=uu-fu*fu;   // |fwd| = 1
    if(uu<1e-6){a=-fw;t=0;}
    else if(den>1e-9){t=(uw-fu*fw)/den;t=t<0?0:t>1?1:t;a=t*fu-fw;}
    else{a=-fw;t=0;}   // parallel: any place on the axis
    if(!std::isfinite(a)||!(a>=least)||a>MaxM)return false;
    double d2=0;
    for(int k=0;k<3;++k){aim[k]=c.at[k]+c.fwd[k]*a;const double e=aim[k]-(b.base[k]+u[k]*t);d2+=e*e;}
    if(miss)*miss=std::sqrt(d2);
    return d2<=radius*radius;}
}
static Out turned(const Round& in,const Camera& cam,const std::vector<Body>& bodies,double radius,double maxDegrees){
    Out out;
    if(!finite(in.o)||!finite(cam.at)||!finite(cam.fwd)||!std::isfinite(in.d[0])||!std::isfinite(in.d[1])||!std::isfinite(in.d[2]))return out;
    // The nearest body along the camera ray that the ray passes wins.
    const Body* best=nullptr;double bestA=0,aim[3]={};
    for(const auto& b:bodies){
        if(!finite(b.base)||!finite(b.top))continue;
        double a=0,p[3]={},m=-1;
        const bool on=onRay(cam,b,radius,a,p,&m);
        if(m>=0&&(out.miss<0||m<out.miss)){out.miss=m;out.missAlong=a;out.missId=b.id;}
        if(!on)continue;
#ifdef MUTANT_SHOTAIM_FIRST
        if(best)continue;   // the mutant: the first listed body, not the nearest along the ray
#else
        if(best&&(a>bestA||(a==bestA&&b.id>=best->id)))continue;
#endif
        best=&b;bestA=a;for(int k=0;k<3;++k)aim[k]=p[k];}
    if(!best)return out;
    out.along=bestA;out.target=best->id;
    // Where the game's round meets the camera ray: the nearest points of the two lines.
    double fd=0,wf=0,wd=0,wq[3];
    for(int k=0;k<3;++k)wq[k]=cam.at[k]-in.o[k];
    for(int k=0;k<3;++k){fd+=cam.fwd[k]*double(in.d[k]);wf+=cam.fwd[k]*wq[k];wd+=double(in.d[k])*wq[k];}
    const double dl=1.0-fd*fd;
    if(dl>1e-6){   // under ~0.08 degrees apart: parallel
        const double ma=(fd*wd-wf)/dl,mb=(wd-fd*wf)/dl;
        double g2=0;
        for(int k=0;k<3;++k){const double e=cam.at[k]+cam.fwd[k]*ma-(in.o[k]+double(in.d[k])*mb);g2+=e*e;}
        out.meet=ma;out.gap=std::sqrt(g2);
#ifndef MUTANT_SHOTAIM_NOT_RAY
        if(out.gap>GapM){out.verdict=Verdict::notRay;return out;}
#endif
#ifndef MUTANT_SHOTAIM_NEARER
        if(ma<=bestA+BeyondM){out.verdict=Verdict::nearer;return out;}   // a rock, an enemy or a vehicle in front still wins
#endif
    }else{out.meet=1e9;out.gap=0;}   // parallel to the camera ray: it meets it nowhere near the body
    double nd[3],n=0;
    for(int k=0;k<3;++k){nd[k]=aim[k]-in.o[k];n+=nd[k]*nd[k];}
    n=std::sqrt(n);
    out.limit=maxDegrees;
#ifndef MUTANT_SHOTAIM_MUZZLE
    if(!(n>=0.5)){out.verdict=Verdict::tooBig;return out;}   // the muzzle is at the body: no direction to turn toward (degrees stays -1)
#endif
    double c=0;
    for(int k=0;k<3;++k){nd[k]/=n;c+=nd[k]*double(in.d[k]);}
    out.degrees=std::acos(c>1?1:c<-1?-1:c)*57.29577951308232;
#ifndef MUTANT_SHOTAIM_ANGLE
    if(out.degrees>maxDegrees){out.verdict=Verdict::tooBig;return out;}
#endif
    for(int k=0;k<3;++k)out.dir[k]=float(nd[k]);
    out.verdict=Verdict::fixed;return out;}
Out aim(const Round& in,const Camera& cam,const std::vector<Body>& bodies,double radius,double maxDegrees){
    Out out=turned(in,cam,bodies,radius,maxDegrees);
    if(out.verdict==Verdict::fixed){out.hits=out.target;return out;}
#ifndef MUTANT_SHOTAIM_ONLY_TURNED
    // As the game aimed it: the first one who stands on its way. What the world has between them is for the game of the one who is hit to see (shothit.h).
    Camera way;double n=0,first=0;for(int k=0;k<3;++k){way.at[k]=in.o[k];way.fwd[k]=double(in.d[k]);n+=way.fwd[k]*way.fwd[k];}
    if(!finite(way.at)||!(n>.98&&n<1.02))return out;
    for(const auto& b:bodies){double a=0,p[3]={};if(!finite(b.base)||!finite(b.top)||!onRay(way,b,radius,a,p,nullptr,-radius)||(out.hits&&a>=first))continue;out.hits=b.id;first=a;}
#endif
    return out;}
}
