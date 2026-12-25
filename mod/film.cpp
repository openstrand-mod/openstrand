#include "film.h"
#include <algorithm>
#include <cmath>
namespace mod::film {
namespace {
constexpr double Pi=3.14159265358979;
enum { Nearer,Still,Back,Left,Right,Up,Round };
flycam::Vec3 along(const flycam::Vec3& p,const flycam::Vec3& d,double m){return {p[0]+d[0]*m,p[1]+d[1]*m,p[2]+d[2]*m};}
void lookAt(flycam::View& v,const flycam::Vec3& q){const double x=q[0]-v.at[0],y=q[1]-v.at[1],z=q[2]-v.at[2];v.yaw=std::atan2(x,y);v.pitch=std::atan2(-z,std::hypot(x,y));}
}
Shot shotOf(const flycam::Vec3& at,double yaw,double tilt,const shotkinds::Shot& s){
    Shot o;o.at.at=at;o.at.yaw=std::remainder(yaw*Pi/180,2*Pi);o.at.pitch=-tilt*Pi/180;o.seconds=double(std::clamp(s.seconds,shotkinds::SecondsMin,shotkinds::SecondsMax));
    o.move=std::max(0,shotkinds::move(s.move));o.across=shotkinds::Lenses[std::max(0,shotkinds::lens(s.lens))].across;o.text=s.text;return o;}
flycam::Vec3 heads(const Shot& s){
    const auto f=flycam::forward(s.at);const double c=std::cos(s.at.yaw),n=std::sin(s.at.yaw);
    switch(s.move){case Nearer:return f;case Back:return {-f[0],-f[1],-f[2]};case Left:case Round:return {-c,n,0};case Right:return {c,-n,0};case Up:return {0,0,1};default:return {0,0,0};}}
double far(const Shot& s){
    const double focus=std::clamp(s.focus,FocusMin,FocusMax);double m=0;
    switch(s.move){case Nearer:case Back:m=std::min(focus*.22,14.);break;case Left:case Right:m=std::min(focus*.28,14.);break;case Up:m=std::min(focus*.35,18.);break;case Round:m=std::min(focus*.75,45.);break;default:break;}
    m*=std::clamp(s.seconds/5,.6,2.);                       // longer: further, not slower
#ifndef MUTANT_FILM_THROUGH_WALLS
    return std::clamp(s.room-.6,0.,m);
#else
    return m;
#endif
}
flycam::View view(const Shot& s,double u){
    u=std::clamp(u,0.,1.);const double e=.6*u+.4*u*u*(3-2*u),m=far(s)*e,focus=std::clamp(s.focus,FocusMin,FocusMax);
    flycam::View v=s.at;const auto what=along(s.at.at,flycam::forward(s.at),focus);
    if(s.move==Round){
        const double flat=std::hypot(s.at.at[0]-what[0],s.at.at[1]-what[1]);if(flat<.5)return v;
        const double a=m/flat,x=s.at.at[0]-what[0],y=s.at.at[1]-what[1];v.at={what[0]+x*std::cos(a)+y*std::sin(a),what[1]-x*std::sin(a)+y*std::cos(a),s.at.at[2]};lookAt(v,what);return v;}
    v.at=along(s.at.at,heads(s),m);if(s.move==Up)lookAt(v,what);
    return v;}
std::optional<Shot> hero(const flycam::Vec3& feet,double yaw,const Free& free,bool low){
    const flycam::Vec3 chest{feet[0],feet[1],feet[2]+(low?.8:1.35)};
    for(double metres:{3.7,2.8,2.})for(double side:{28.,-28.,55.,-55.,85.,-85.,125.,-125.}){
        const double a=yaw+side*Pi/180;Shot s;s.at.at={chest[0]+std::sin(a)*metres,chest[1]+std::cos(a)*metres,chest[2]-.25};
#ifndef MUTANT_FILM_HERO_IN_A_WALL
        if(free&&(!free(chest,s.at.at)||!free(chest,{s.at.at[0],s.at.at[1],s.at.at[2]-.3})))continue;
#endif
        lookAt(s.at,chest);s.move=Round;s.seconds=6;s.across=39;s.focus=metres;return s;}
    return std::nullopt;}
Reel::Reel(std::vector<Shot> shots,uint64_t now):shots_(std::move(shots)),from_(now){double all=0;for(auto& s:shots_)all+=s.seconds;end_=cut()+uint64_t(all*1000);}
Reel::Now Reel::at(uint64_t now) const {
    if(shots_.empty()||now>=end_+DarkMs)return {};
    if(now<cut())return {Is::Leaving,0,0};
    if(now>=end_)return {Is::Coming,shots_.size()-1,1};
    double t=double(now-cut())/1000;for(size_t i=0;i<shots_.size();++i){if(t<shots_[i].seconds||i+1==shots_.size())return {Is::Shows,i,std::min(1.,t/shots_[i].seconds)};t-=shots_[i].seconds;}
    return {};}
void Reel::skip(uint64_t now){
#ifndef MUTANT_FILM_SKIP_LATER
    end_=std::min(end_,std::max(now,cut())+DarkMs);
#else
    (void)now;
#endif
}
}
