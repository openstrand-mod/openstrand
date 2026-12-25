#include "motion.h"
#include <algorithm>
#include <cmath>
namespace mod::motion {
namespace {
constexpr double Pi=3.14159265358979323846,Rad=Pi/180;
double eased(double x){
#ifdef MUTANT_MOTION_JERK
    return std::clamp(x,0.,1.);
#endif
    return .5-.5*std::cos(Pi*std::clamp(x,0.,1.));}
double uneased(double y){return std::acos(std::clamp(1-2*y,-1.,1.))/Pi;}
struct Frame { Vec3 right,ahead,up; };
Frame frame(double yaw){const double c=std::cos(yaw*Rad),s=std::sin(yaw*Rad);return {{c,-s,0},{s,c,0},{0,0,1}};}
using Turn=std::array<double,9>;
Turn about(const Vec3& a,double angle){
    const double c=std::cos(angle),s=std::sin(angle),k=1-c;
    return {c+a[0]*a[0]*k,a[0]*a[1]*k-a[2]*s,a[0]*a[2]*k+a[1]*s,a[1]*a[0]*k+a[2]*s,c+a[1]*a[1]*k,a[1]*a[2]*k-a[0]*s,a[2]*a[0]*k-a[1]*s,a[2]*a[1]*k+a[0]*s,c+a[2]*a[2]*k};}
Vec3 times(const Turn& m,const Vec3& v){return {m[0]*v[0]+m[1]*v[1]+m[2]*v[2],m[3]*v[0]+m[4]*v[1]+m[5]*v[2],m[6]*v[0]+m[7]*v[1]+m[8]*v[2]};}
Vec3 shift(const Motion& m,const Frame& f){Vec3 v{};for(size_t i=0;i<3;++i)v[i]=(m.ahead*f.ahead[i]+m.side*f.right[i]+m.up*f.up[i])*.1;return v;}
// Where the line it turns about goes through.
Vec3 pivot(const Motion& m,const Piece& p,const Frame& f){
    double x=0,y=0,z=m.hinge==Hinge::Middle?p.size[2]*.5:0;
    if(m.hinge==Hinge::Left)x=-p.size[0]*.5;else if(m.hinge==Hinge::Right)x=p.size[0]*.5;else if(m.hinge==Hinge::Front)y=p.size[1]*.5;else if(m.hinge==Hinge::Back)y=-p.size[1]*.5;
    Vec3 v=p.foot;for(size_t i=0;i<3;++i)v[i]+=f.right[i]*x+f.ahead[i]*y+f.up[i]*z;
    if(m.how==How::Round){const auto by=shift(m,f);for(size_t i=0;i<3;++i)v[i]+=by[i];}
    return v;}
// Clockwise as one looks down on it, along the way it faces, or from its left: what is upright turns as its yaw counts.
double angle(const Motion& m,double along){return (m.axis==Axis::Up?-1:1)*m.turn*Rad*along;}
}
double along(const Motion& m,double t,const Told& told){
    const double s=std::max(1u,m.seconds),x=std::max(0.,t-told.since-m.after);   // x: how long it has done what it was told last
    if(m.how==How::Route)return !m.track||(m.told&&!told.there)?0:m.track->now(m.told?x:t-m.after,m.pace,m.wait).metres;
    if(m.how==How::Round){
        if(!m.told)return std::max(0.,t-m.after)/s;
        return told.part+(told.there?(m.wait?std::min(x,double(m.wait)):x)/s:0);}
    if(m.how!=How::Slide)return 0;
    if(!m.told){
        double u=t-m.after;if(u<=0)return 0;
#ifdef MUTANT_MOTION_NO_REST
        const double way=s;u=std::fmod(u,2*way);
#else
        const double way=s+m.wait;u=std::fmod(u,2*way);
#endif
        return u<way?eased(u/s):1-eased((u-way)/s);}
    // As far as it had come it goes on from there, and takes only as long as the rest of the way does.
#ifdef MUTANT_MOTION_TOLD_JUMPS
    const double from=0,back=0;
#else
    const double from=uneased(told.part),back=uneased(1-told.part);
#endif
    if(!told.there)return 1-eased(std::min(1.,back+x/s));
    const double rest=(1-from)*s;
    if(x<rest||!m.wait)return eased(std::min(1.,from+x/s));
    return x<rest+m.wait?1:1-eased(std::min(1.,(x-rest-m.wait)/s));}
Told tell(const Motion& m,double t,const Told& told){
    const double at=along(m,t,told),x=t-told.since-m.after,s=std::max(1u,m.seconds);
    if(m.how==How::Route)return told.there?told:Told{true,t,0};
    if(told.since>0&&t-told.since<OnceSeconds)return told;          // two who tell it in the same moment tell it once
    if(m.how==How::Round)return m.wait||!told.there?Told{true,t,at}:Told{false,t,at};
    if(told.there){
        const double rest=(1-uneased(told.part))*s;
#ifndef MUTANT_MOTION_TOLD_TWICE
        if(x<rest)return told;                                      // on its way there
#endif
        if(m.wait)return x<rest+m.wait?Told{true,t-m.after,1}:Told{true,t,at};
        return {false,t,at};}
#ifndef MUTANT_MOTION_TOLD_TWICE
    if(at>1e-6&&!m.wait)return told;                                // on its way back, for good
#endif
    return {true,t,at};}
namespace {
// Somebody who stands on the route there and looks along it, level or as it climbs.
puppet::Transform rides(const Motion& m,double metres){
    auto w=m.track->at(metres);
#ifndef MUTANT_MOTION_NO_LAND
    if(m.bed&&!m.level){   // on its wheels: each pair on the land where it is, itself between them
        const double h=std::clamp(m.wheels,1.,12.);auto a=m.track->at(metres+h).at,b=m.track->at(metres-h).at;a[2]+=m.bed->over(*m.track,metres+h);b[2]+=m.bed->over(*m.track,metres-h);
        const Vec3 d{a[0]-b[0],a[1]-b[1],a[2]-b[2]};const double n=std::sqrt(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]);w.at[2]=(a[2]+b[2])/2;if(n>.1)w.ahead={d[0]/n,d[1]/n,d[2]/n};}
#endif
    puppet::Transform t;t.position=w.at;const double flat=std::hypot(w.ahead[0],w.ahead[1]),yaw=flat>1e-6?std::atan2(w.ahead[0],w.ahead[1]):0,c=std::cos(yaw),s=std::sin(yaw),up=m.level?0:std::atan2(w.ahead[2],std::max(flat,1e-6)),q=std::sin(up),l=std::cos(up);
    t.rotation={float(c),float(-s),0,float(s*l),float(c*l),float(q),float(-s*q),float(-c*q),float(l)};return t;}
}
puppet::Transform place(const Motion& m,const Piece& p,double k){
    if(m.how==How::Still||k==0)return p.at;
    if(m.how==How::Route){if(!m.track||!m.track->any())return p.at;
        auto own=rides(m,0);double far=0;if(m.train){const auto way=m.track->at(0).ahead;for(size_t i=0;i<3;++i)far+=(p.foot[i]-own.position[i])*way[i];for(size_t i=0;i<3;++i)own.position[i]+=way[i]*far;}
        return from(rides(m,k+far),on(own,p.at));}                     // it stands to the route all the way as it does at its beginning
    const auto f=frame(p.yaw);auto t=p.at;
    if(m.turn){const auto& a=m.axis==Axis::Up?f.up:m.axis==Axis::Ahead?f.ahead:f.right;const auto r=about(a,angle(m,k));const auto c=pivot(m,p,f);
        Vec3 d{};for(size_t i=0;i<3;++i)d[i]=t.position[i]-c[i];
        d=times(r,d);for(size_t i=0;i<3;++i)t.position[i]=c[i]+d[i];
        for(size_t n=0;n<3;++n){const auto v=times(r,{t.rotation[3*n],t.rotation[3*n+1],t.rotation[3*n+2]});for(size_t i=0;i<3;++i)t.rotation[3*n+i]=float(v[i]);}}
    if(m.how==How::Slide){const auto by=shift(m,f);for(size_t i=0;i<3;++i)t.position[i]+=by[i]*k;}
    return t;}
namespace {
// Into the piece as it was, out of it as it is.
Vec3 with(const puppet::Transform& was,const puppet::Transform& is,const Vec3& v){
    Vec3 in{},out{};for(size_t r=0;r<3;++r)for(size_t i=0;i<3;++i)in[r]+=v[i]*double(was.rotation[3*r+i]);
    for(size_t r=0;r<3;++r)for(size_t i=0;i<3;++i)out[i]+=in[r]*double(is.rotation[3*r+i]);
    return out;}
}
Vec3 carried(const puppet::Transform& was,const puppet::Transform& is,const Vec3& place){
    Vec3 d{};for(size_t i=0;i<3;++i)d[i]=place[i]-was.position[i];
    d=with(was,is,d);for(size_t i=0;i<3;++i)d[i]+=is.position[i];
    return d;}
puppet::Transform carried(const puppet::Transform& was,const puppet::Transform& is,const puppet::Transform& who){
    auto t=who;t.position=carried(was,is,who.position);
    // He stays upright: only the way he faces turns with it.
    const Vec3 a=with(was,is,{who.rotation[3],who.rotation[4],who.rotation[5]});const double n=std::hypot(a[0],a[1]);
#ifdef MUTANT_MOTION_LEANS
    for(size_t r=0;r<3;++r){const Vec3 q=with(was,is,{who.rotation[3*r],who.rotation[3*r+1],who.rotation[3*r+2]});for(size_t i=0;i<3;++i)t.rotation[3*r+i]=float(q[i]);}
    return t;
#endif
    if(n>1e-6){const double s=a[0]/n,c=a[1]/n;t.rotation={float(c),float(-s),0,float(s),float(c),0,0,0,1};}
    return t;}
std::optional<Bump> bump(const puppet::Transform& was,const puppet::Transform& is,const Vec3& feet,double dt,const Ray& ray){
    if(!(dt>0)||!ray)return std::nullopt;
    std::optional<Bump> worst;double most=0;
    for(const double high:{1.5,.9,.35}){
        const Vec3 at{feet[0],feet[1],feet[2]+high},from=carried(was,is,at);
        const double x=at[0]-from[0],y=at[1]-from[1],flat=std::hypot(x,y),all=std::hypot(x,y,at[2]-from[2]);
#ifndef MUTANT_MOTION_LIFT_BUMPS
        if(flat<all*.35)continue;
#endif
        if(flat<1e-5)continue;                        // up and down it carries him, or goes over his head
        const Vec3 way{x/flat,y/flat,0};const Vec3 to{at[0]+way[0]*BodyMetres,at[1]+way[1]*BodyMetres,at[2]};
        const auto met=ray(from,to);if(!met)continue;
        const double push=flat+BodyMetres-*met;if(push<=most)continue;
        most=push;const double v=flat/dt;Bump b;b.thrown=v>=ThrowSpeed;
#ifdef MUTANT_MOTION_NEVER_THROWN
        b.thrown=false;
#endif
        if(b.thrown){const double on=std::min(ThrowMost,v*1.15);b.speed={-way[0]*on,-way[1]*on,2.2+on*.22};}
        for(size_t i=0;i<2;++i)b.by[i]=-way[i]*std::min(push,flat+BodyMetres);
        worst=b;}
    return worst;}
puppet::Transform on(const puppet::Transform& p,const puppet::Transform& t){
    puppet::Transform o;for(size_t r=0;r<3;++r){o.position[r]=0;for(size_t i=0;i<3;++i)o.position[r]+=(t.position[i]-p.position[i])*double(p.rotation[3*r+i]);
        for(size_t c=0;c<3;++c){double v=0;for(size_t i=0;i<3;++i)v+=double(t.rotation[3*r+i])*double(p.rotation[3*c+i]);o.rotation[3*r+c]=float(v);}}
    return o;}
puppet::Transform from(const puppet::Transform& p,const puppet::Transform& t){
    puppet::Transform o;for(size_t i=0;i<3;++i){o.position[i]=p.position[i];for(size_t r=0;r<3;++r)o.position[i]+=t.position[r]*double(p.rotation[3*r+i]);}
    for(size_t r=0;r<3;++r)for(size_t i=0;i<3;++i){double v=0;for(size_t c=0;c<3;++c)v+=double(t.rotation[3*r+c])*double(p.rotation[3*c+i]);o.rotation[3*r+i]=float(v);}
    return o;}
Vec3 ferried(const Vec3& now,const Vec3& last,const Vec3& floor,const Vec3& nose){
    Vec3 v=floor;
    const double on=(now[0]-last[0])*nose[0]+(now[1]-last[1])*nose[1]+(now[2]-last[2])*nose[2];
    for(size_t i=0;i<3;++i)v[i]+=nose[i]*on;
    return v;}
Held held(const puppet::Transform& is,const puppet::Transform& wanted,const Vec3& now,const Vec3& last,const Vec3& floor,double turning,double low,bool awake){
    Held h;const double x=wanted.position[0]-is.position[0],y=wanted.position[1]-is.position[1],off=std::hypot(x,y);
#ifndef MUTANT_MOTION_SLEEPS
    h.put=!awake||off>HeldMetres||low-is.position[2]>HeldMetres;
#endif
    const double pull=off>0?std::min(HeldPull,HeldMost/off):0;
#ifndef MUTANT_MOTION_LAGS
    h.v={floor[0]+x*pull,floor[1]+y*pull,0};
#else
    h.v={floor[0],floor[1],0};(void)pull;
#endif
    h.v[2]=floor[2]==0&&last[2]==0?now[2]:floor[2]+std::min(0.,now[2]-last[2]);
    const auto yaw=[](const puppet::Transform& t){return std::atan2(double(t.rotation[3]),double(t.rotation[4]));};
    h.turn=turning-std::remainder(yaw(wanted)-yaw(is),2*Pi)*HeldPull;return h;}
}
