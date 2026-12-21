#pragma once
// Another player's character between the mod's ticks (docs/design/character-choice.md 3.8 "Between the ticks"). The tick knows where
// that player stands about 16 to 20 times a second; a body moved only there is drawn in steps. So each tick's place and pose go on a
// line, and every game frame shows the line a little in the past (Delay), between two points the ticks really gave: nothing is guessed.
// Pure: no game, no clock (milliseconds come from the caller).
#include "puppet.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
namespace mod::glide {
constexpr double MinDelayMs=55,MaxDelayMs=120;   // the line must reach past the next tick: 50 ms apart at best, two frames at 20 a second at worst
constexpr double GapMs=500;                      // ticks further apart than this (a load, a pause) start a new line
constexpr double JumpMetres=5;                   // a place further from the last tick's is a teleport: shown at once, never flown to
constexpr size_t Keep=8;
// How far in the past the bodies are shown: a little more than the longest of the last ticks' distances, so a point to go to is always
// there. It changes slowly, so the time shown never stops or runs back.
class Delay {
public:
    void tick(double t){
        if(last_>0&&t-last_<GapMs){spans_[next_++%spans_.size()]=t-last_;
            want_=std::clamp(1.1**std::max_element(spans_.begin(),spans_.end()),MinDelayMs,MaxDelayMs);}
        last_=t;}
    double shown(double t){
        const double room=at_>0?std::max(0.,t-at_)*0.1:MaxDelayMs;at_=t;
#ifndef MUTANT_GLIDE_DELAY_LEAPS
        value_+=std::clamp(want_-value_,-room,room);
#else
        value_=want_;(void)room;
#endif
        return t-value_;}
    double ms() const {return value_;}
private:
    std::array<double,8> spans_{};size_t next_=0;double last_=0,at_=0,want_=70,value_=70;
};
template<class T> class Line {
public:
    struct At {const T* a=nullptr;const T* b=nullptr;float fraction=0;};   // none: an empty line; b none: exactly a
    void push(double t,T v){
        if(!points_.empty()&&(t<=points_.back().t||t-points_.back().t>GapMs))points_.clear();
        points_.push_back({t,std::move(v)});
        if(points_.size()>Keep)points_.pop_front();}
    At at(double t) const {
        if(points_.empty())return {};
        if(t<=points_.front().t)return {&points_.front().v};
        for(size_t i=1;i<points_.size();++i)if(t<points_[i].t){const auto& a=points_[i-1];const auto& b=points_[i];
#ifndef MUTANT_GLIDE_STEPS
            return {&a.v,&b.v,float((t-a.t)/(b.t-a.t))};}
#else
            return {&a.v};(void)b;}
#endif
        return {&points_.back().v};}   // past the newest: held there, never guessed
    const T* newest() const {return points_.empty()?nullptr:&points_.back().v;}
    void clear(){points_.clear();}
    size_t size() const {return points_.size();}
private:
    struct Point {double t;T v;};
    std::deque<Point> points_;
};
inline double apart(const puppet::Transform& a,const puppet::Transform& b){
    return std::hypot(a.position[0]-b.position[0],a.position[1]-b.position[1],a.position[2]-b.position[2]);}
// Between two places: the position straight, the rotation (rows right, forward, up) the short way and still a rotation.
inline puppet::Transform mix(const puppet::Transform& a,const puppet::Transform& b,float f){
    puppet::Transform o=b;
    for(size_t i=0;i<3;++i)o.position[i]=a.position[i]+(b.position[i]-a.position[i])*double(f);
    std::array<double,3> w{},u{};
    for(size_t i=0;i<3;++i){w[i]=a.rotation[3+i]+(double(b.rotation[3+i])-a.rotation[3+i])*f;u[i]=a.rotation[6+i]+(double(b.rotation[6+i])-a.rotation[6+i])*f;}
    const double wl=std::hypot(w[0],w[1],w[2]);
    if(wl<0.1)return o;   // turned right round within one tick: the new facing
    for(auto& v:w)v/=wl;
    const double d=u[0]*w[0]+u[1]*w[1]+u[2]*w[2];
    for(size_t i=0;i<3;++i)u[i]-=d*w[i];
    const double ul=std::hypot(u[0],u[1],u[2]);
    if(ul<0.1)return o;
    for(auto& v:u)v/=ul;
    const std::array<double,3> r{w[1]*u[2]-w[2]*u[1],w[2]*u[0]-w[0]*u[2],w[0]*u[1]-w[1]*u[0]};
    for(size_t i=0;i<3;++i){o.rotation[i]=float(r[i]);o.rotation[3+i]=float(w[i]);o.rotation[6+i]=float(u[i]);}
    return o;}
class Places {
public:
    void push(double t,const puppet::Transform& at){
#ifndef MUTANT_GLIDE_FLIES
        if(line_.newest()&&apart(*line_.newest(),at)>JumpMetres)line_.clear();
#endif
        line_.push(t,at);}
    // Where the body is shown at that time; only after a push.
    puppet::Transform at(double t) const {const auto p=line_.at(t);return !p.a?puppet::Transform{}:p.b?mix(*p.a,*p.b,p.fraction):*p.a;}
    bool empty() const {return line_.size()==0;}
private:
    Line<puppet::Transform> line_;
};
}  // namespace mod::glide
