#include "rig.h"
#include <algorithm>
#include <cmath>
namespace mod::rig {
namespace {
using R=std::array<float,9>;
double soft(double x,double lo,double hi){const double u=std::clamp((x-lo)/(hi-lo),0.,1.);return u*u*(3-2*u);}
R rows(const Vec3& x,const Vec3& y){const Vec3 z=machine::cross(x,y);R r;for(size_t i=0;i<3;++i){r[i]=float(x[i]);r[3+i]=float(y[i]);r[6+i]=float(z[i]);}return r;}
// Between two ways to lie: the short turn (quaternions; rows are the images of the axes).
std::array<double,4> quat(const R& m){
    const double t=double(m[0])+double(m[4])+double(m[8]);std::array<double,4> q;   // x y z w
    if(t>0){const double s=std::sqrt(t+1)*2;q={(double(m[5])-double(m[7]))/s,(double(m[6])-double(m[2]))/s,(double(m[1])-double(m[3]))/s,s/4};}
    else{int i=m[4]>m[0]?1:0;if(m[8]>m[i*4])i=2;const int j=(i+1)%3,k=(i+2)%3;const double s=std::sqrt(std::max(1e-9,double(m[size_t(i*4)])-double(m[size_t(j*4)])-double(m[size_t(k*4)])+1))*2;
        q[size_t(i)]=s/4;q[3]=(double(m[size_t(j*3+k)])-double(m[size_t(k*3+j)]))/s;q[size_t(j)]=(double(m[size_t(i*3+j)])+double(m[size_t(j*3+i)]))/s;q[size_t(k)]=(double(m[size_t(i*3+k)])+double(m[size_t(k*3+i)]))/s;}
    return q;}
R turned(const std::array<double,4>& q){const double x=q[0],y=q[1],z=q[2],w=q[3];
    return {float(1-2*(y*y+z*z)),float(2*(x*y+z*w)),float(2*(x*z-y*w)),float(2*(x*y-z*w)),float(1-2*(x*x+z*z)),float(2*(y*z+x*w)),float(2*(x*z+y*w)),float(2*(y*z-x*w)),float(1-2*(x*x+y*y))};}
R between(const R& a,const R& b,double u){auto p=quat(a),q=quat(b);double d=0;for(size_t i=0;i<4;++i)d+=p[i]*q[i];
    if(d<0){for(auto& v:q)v=-v;d=-d;}
    const double t=std::acos(std::min(1.,d));std::array<double,4> o;double l=0;const double ka=t<1e-4?1-u:std::sin((1-u)*t)/std::sin(t),kb=t<1e-4?u:std::sin(u*t)/std::sin(t);
    for(size_t i=0;i<4;++i){o[i]=p[i]*ka+q[i]*kb;l+=o[i]*o[i];}
    for(auto& v:o)v/=std::sqrt(l);
    return turned(o);}
Vec3 row(const R& r,size_t i){return {double(r[i*3]),double(r[i*3+1]),double(r[i*3+2])};}
struct Frame { double side,ahead,up,span,outer;const char* inner;const char* tip;double finBack,finUp,finSide,jetSide,jetBack,jetUp;unsigned jets; };
// The truck and the trike: where the wings' hinges are, how long their halves, and where fins and jets sit.
constexpr Frame Truck{1.38,.1,2.45,5.0,4.1,"mnmd_glir_b001_c003","assh_mtpl_b102_c001",-3.0,3.0,1.15,1.32,-3.05,1.15,3},Trike{.5,-.15,1.12,4.1,0,"assh_mtpl_b102_c001","",-1.05,1.25,.34,.42,-1.0,.78,1};
}
Transform on(const Transform& v,const Transform& l){
    Transform o;o.position=v.position;for(size_t i=0;i<3;++i)for(size_t k=0;k<3;++k)o.position[i]+=l.position[k]*double(v.rotation[3*k+i]);
    for(size_t a=0;a<3;++a)for(size_t i=0;i<3;++i){double s=0;for(size_t k=0;k<3;++k)s+=double(l.rotation[a*3+k])*double(v.rotation[3*k+i]);o.rotation[a*3+i]=float(s);}
    return o;}
Transform origin(const Transform& m,double x,double y,double up,double height,float scale){
    const Vec3 c{x*.1*double(scale),y*.1*double(scale),(up+height/2)*.1*double(scale)};Transform o=m;for(size_t i=0;i<3;++i)for(size_t k=0;k<3;++k)o.position[i]-=c[k]*double(m.rotation[3*k+i]);
    if(scale!=1)for(auto& v:o.rotation)v*=scale;
    return o;}
std::vector<Piece> wagon(unsigned n,const Vec3& floor,const Vec3& ahead){
    const Vec3 up0{0,0,1};Vec3 right=machine::cross(ahead,up0);const double l=machine::length(right);right=l>1e-3?Vec3{right[0]/l,right[1]/l,right[2]/l}:Vec3{1,0,0};
    Transform t;t.position=floor;t.rotation=rows(right,ahead);
    struct Load { const char* kind;double along,high,turn; };   // its middle along the floor and over it; quarter turned or not
    static constexpr Load loads[][2]={{{"mnmd_boxx_p001",.8,1.1,0},{"assh_boxx_b108_c001",-1.1,.65,0}},{{"assh_boxx_b108_c002",.9,1.15,0},{"assh_boxx_b108_c006",-1.05,1.15,0}},{{"assh_boxx_b108_c005",1.2,.65,0},{"mnmd_boxx_p001",-.6,1.1,0}}};
    std::vector<Piece> v;const std::string id="w"+std::to_string(n)+"/";Piece f;f.id=id+"floor";f.kind="mnmd_pllt_b001_c001";f.at=t;v.push_back(f);
    unsigned k=0;for(auto& q:loads[n%std::size(loads)]){Piece p;p.id=id+std::to_string(k++);p.kind=q.kind;p.at=t;const auto z=row(t.rotation,2);for(size_t i=0;i<3;++i)p.at.position[i]+=ahead[i]*q.along+z[i]*q.high;v.push_back(p);}
    return v;}
bool inTheWay(const Vec3& eye,const Vec3& look,const Vec3& floor,const Vec3& ahead,double margin){
    // The way from the eye to what he looks at against the wagon's box, along it, across it and up, each grown by the margin.
    const double flat=std::hypot(ahead[0],ahead[1]);const Vec3 on=flat>1e-3?Vec3{ahead[0]/flat,ahead[1]/flat,0}:Vec3{0,1,0};
    const auto in=[&](const Vec3& p){const double x=p[0]-floor[0],y=p[1]-floor[1];return Vec3{x*on[0]+y*on[1],x*on[1]-y*on[0],p[2]-floor[2]-1.1};};
    const Vec3 a=in(eye),b=in(look),half{2+margin,.65+margin,1.1+margin};double from=0,to=1;
    for(size_t k=0;k<3;++k){const double d=b[k]-a[k];if(std::fabs(d)<1e-9){if(std::fabs(a[k])>half[k])return false;continue;}
        const double s=(-half[k]-a[k])/d,t=(half[k]-a[k])/d;from=std::max(from,std::min(s,t));to=std::min(to,std::max(s,t));}
    return from<=to;}
std::vector<Piece> cannon(const Vec3& at,double yaw,double tilt){
    const auto h=field::heading(yaw,tilt);const double a=yaw*3.14159265358979/180;const Vec3 right{std::cos(a),-std::sin(a),0},ahead{std::sin(a),std::cos(a),0};
    std::vector<Piece> v(2);v[0].id="barrel";v[0].kind="assh_pipe_b108_c002";v[0].at.position={at[0],at[1],at[2]+field::barrelLift(tilt)};v[0].at.rotation=rows(right,h);
    v[1].id="base";v[1].kind="mnmd_base_b002_c001";v[1].at.position={at[0],at[1],at[2]+.05};v[1].at.rotation=rows(right,ahead);return v;}
Rig of(uint8_t vehicle,unsigned parts,double wings){
    Rig out;const Frame& f=vehicle==2?Truck:Trike;wings=std::clamp(wings,0.,1.);
    if(parts&machine::Wings){
        const double swing=soft(wings,0,.75),slide=soft(wings,.5,1),lean=.08;
        for(double s:{1.,-1.}){const std::string end=s>0?"-r":"-l";
            // Folded it lies along the side, on its edge, the tip to the back; out it lies flat and a little up at the tip.
            const R in=rows({0,0,-s},{0,-1,0}),flat=rows({0,-s,0},{s*std::cos(lean),0,std::sin(lean)}),now=between(in,flat,swing);const Vec3 along=row(now,1),face=row(now,2);
            const Vec3 hinge{s*(f.side+.08),f.ahead,f.up};Piece p;p.id="wing"+end;p.kind=f.inner;p.at.rotation=now;for(size_t i=0;i<3;++i)p.at.position[i]=hinge[i]+along[i]*(f.span/2+.05);out.pieces.push_back(p);
            if(f.outer>0){Piece q;q.id="tip"+end;q.kind=f.tip;q.at.rotation=now;for(size_t i=0;i<3;++i)q.at.position[i]=hinge[i]+along[i]*(f.outer/2+.3+slide*(f.span-.5))-face[i]*.07;out.pieces.push_back(q);}
            // A fin at each corner of the back, up with the wings.
            Piece fin;fin.id="fin"+end;fin.kind="ruin_beam_roru_b001_c004";const double rake=.25+.35*(1-swing);fin.at.rotation=rows({0,std::cos(rake),std::sin(rake)},{0,-std::sin(rake),std::cos(rake)});fin.at.position={s*f.finSide,f.finBack,f.finUp-1.9*(1-swing)};out.pieces.push_back(fin);}}
    if(parts&machine::Jets)
        for(double s:{1.,-1.})for(unsigned i=0;i<f.jets;++i){Piece p;p.id="jet"+std::to_string(i)+(s>0?"-r":"-l");p.kind="assh_tank_b103_c001";p.at.rotation=rows({1,0,0},{0,0,1});   // it stands as it is made: laid down, its head forward
            p.at.position={s*(f.jetSide+(i==2?.0:0)),f.jetBack,f.jetUp+.36*i};out.pieces.push_back(p);
            Flame a;a.at={p.at.position[0],f.jetBack-.72,p.at.position[2]};a.back={0,-1,0};a.wide=vehicle==2?.19:.15;a.longest=vehicle==2?4.2:2.8;out.flames.push_back(a);}
    return out;}
}
