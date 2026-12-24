#include "giant.h"
#include <algorithm>
#include <cmath>
namespace mod::giant {
namespace {
constexpr double Rad=3.14159265358979323846/180;
constexpr double Moves=.3;                             // slower than so many metres a second the game does not move him
double len(const Vec3& v){return std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);}
}
double Grow::to(double want,double dt){
    if(want!=want_){want_=want;from_=now_;t_=0;}
    if(t_<1){t_=std::min(1.,t_+std::max(0.,dt)/GrowS);const double e=1-std::pow(1-t_,3);now_=t_>=1?want_:from_*std::pow(want_/from_,e);}   // by the same part of itself in the same time
    return now_;}
Vec3 camera(const Vec3& feet,const Vec3& cam,double k,const std::function<double(const Vec3&,const Vec3&)>& free){
    Vec3 to;for(size_t i=0;i<3;++i)to[i]=feet[i]+(cam[i]-feet[i])*k;
    if(!free)return to;
    const Vec3 head{feet[0],feet[1],feet[2]+Tall*.9*k};Vec3 d{to[0]-head[0],to[1]-head[1],to[2]-head[2]};const double all=len(d);if(all<.1)return to;
    const double m=std::clamp(free(head,to)-.25*std::max(1.,k*.5),std::min(all,.4*k),all);for(size_t i=0;i<3;++i)to[i]=head[i]+d[i]/all*m;return to;}
std::optional<Vec3> Strider::step(double dt,const Vec3& at,double natural,double yaw,double k,const World& w){
    dt=std::clamp(dt,0.,.1);
    const Vec3 from=on_?path_:last_?*last_:at;const double moved=dt>0?std::min(4.,std::hypot(at[0]-from[0],at[1]-from[1])/dt):0;   // (4: somebody else put him somewhere)
    seen_+=(moved-seen_)*std::min(1.,dt*8);last_=at;
    if(!(natural>.35)||seen_<Moves||k<=1.05||!w.ground){on_=false;return std::nullopt;}
    // Its own way goes on from where it was put last. Far from there now, somebody else has put him: his way begins there.
    if(!on_||std::hypot(path_[0]-at[0],path_[1]-at[1])>1.5+natural*k*.25||std::fabs(path_[2]-at[2])>2+k){path_=at;on_=true;}
    const double knee=Tall*.28*k,m=std::min(natural,12.)*k*dt,x=std::sin(yaw*Rad),y=std::cos(yaw*Rad);
    const Vec3 a{path_[0],path_[1],path_[2]+knee},b{path_[0]+x*(m+.25*k),path_[1]+y*(m+.25*k),path_[2]+knee};
    if(w.hit&&w.hit(a,b))return path_;                                                 // a wall as high as his knee
    const auto z=w.ground(path_[0]+x*m,path_[1]+y*m,path_[2]+knee,knee+1.4*k+1);
    if(!z){on_=false;return std::nullopt;}                                            // over an edge: he falls as everybody
    // Up and down with the ground, no quicker than such legs would.
    const double most=(1.2+natural)*k*dt;path_={path_[0]+x*m,path_[1]+y*m,path_[2]+std::clamp(*z-path_[2],-most,most)};return path_;}
double foot(double k){return .28*Tall*k;}
std::optional<Under> under(const Vec3& giant,double k,double speed,double fell,const Vec3& who){
    if(k<1.5)return std::nullopt;
    const bool lands=fell>4;if(!lands&&speed<.6)return std::nullopt;
    const double wide=lands?foot(k)*std::clamp(1.5+fell*.08,1.8,3.5):foot(k),x=who[0]-giant[0],y=who[1]-giant[1],d=std::hypot(x,y);
    if(d>=wide||std::fabs(who[2]-giant[2])>Tall*.45*k)return std::nullopt;             // over its knees, or far below: not under its feet
    Under u;u.part=lands?std::clamp(1.15-d/wide,0.,1.):std::clamp(1.6-d/wide,.6,1.);   // (everyone meets a walking foot at its edge first, and is thrown there)
    const double out=(3+1.1*k)*(.5+.5*u.part),up=4+(lands?.9:.6)*k*u.part;
    if(d<.2)u.speed={0,out,up};else u.speed={x/d*out,y/d*out,up};
    return u;}
double Falls::look(double z,double dt){
    if(dt<=0)return 0;
    if(!z_){z_=z;return 0;}
    const double v=(*z_-z)/dt,was=v_;z_=z;v_=v_+(v-v_)*std::min(1.,dt*14);                // down is more than 0
    if(was>4&&v<1){v_=0;return was;}
    return 0;}
}
