// Another player who rides, in the seat of the vehicle drawn here (rideseat.h).
#include "rideseat.h"
#include <algorithm>
#include <limits>
namespace mod::rideseat {
bool placedUsable(const std::optional<Transform>& placed){
#ifndef MUTANT_RIDESEAT_ENTITY_POSE
    return placed&&placed->position!=Vec{};
#else
    (void)placed;return false;
#endif
}
Transform place(const Transform& v,const Vec& l){
    Transform t=v;
    for(size_t k=0;k<3;++k)t.position[k]=v.position[k]+l[0]*double(v.rotation[k])+l[1]*double(v.rotation[3+k])+l[2]*double(v.rotation[6+k]);
    return t;}
Vec local(const Transform& v,const Vec& p){
    Vec d{p[0]-v.position[0],p[1]-v.position[1],p[2]-v.position[2]},out{};
    for(size_t r=0;r<3;++r)out[r]=d[0]*double(v.rotation[3*r])+d[1]*double(v.rotation[3*r+1])+d[2]*double(v.rotation[3*r+2]);
    return out;}
Vec driverSeat(const Transform& vehicleThere,const Vec& riderThere){return local(vehicleThere,riderThere);}
Transform ahead(const Transform& now,const Vec& velocity,double ms){
    Transform t=now;
#ifndef MUTANT_RIDESEAT_NO_AHEAD
    ms=std::clamp(ms,0.,LeadMaxMs);
    for(size_t k=0;k<3;++k)t.position[k]+=velocity[k]*ms;
#else
    (void)velocity;(void)ms;
#endif
    return t;}
std::optional<Vec> Track::velocity() const {
    if(points_.size()<2)return std::nullopt;
    const auto& b=points_.back();size_t i=points_.size()-2;
#ifndef MUTANT_RIDESEAT_LAST_STEP
    while(i>0&&points_[i].t>b.t-VelocityMs)--i;
#endif
    const auto& a=points_[i];const double dt=b.t-a.t;
    if(!(dt>0))return std::nullopt;
    return Vec{(b.at.position[0]-a.at.position[0])/dt,(b.at.position[1]-a.at.position[1])/dt,(b.at.position[2]-a.at.position[2])/dt};}
void Track::push(double t,const Transform& at){
    if(!points_.empty()&&t<=points_.back().t)return;
#ifndef MUTANT_RIDESEAT_NO_JUMP
    if(!points_.empty()){const auto& b=points_.back();const auto& q=b.at.position;
        const double d=std::sqrt((at.position[0]-q[0])*(at.position[0]-q[0])+(at.position[1]-q[1])*(at.position[1]-q[1])+(at.position[2]-q[2])*(at.position[2]-q[2]));
        if(t-b.t>KeepMs||d>JumpMetresPerMs*(t-b.t)+0.5)points_.clear();}
#endif
    points_.push_back({t,at});
    while(points_.size()>2&&points_.front().t<t-KeepMs)points_.pop_front();}
std::vector<std::optional<double>> Track::matches(const std::vector<Vec>& seats,const Vec& p) const {
    std::vector<std::optional<double>> best(seats.size());
    auto consider=[&](const Transform& at){
        for(size_t s=0;s<seats.size();++s){
#ifndef MUTANT_RIDESEAT_ANY_HEIGHT
            if(std::abs(local(at,p)[2]-seats[s][2])>UpMetres)continue;
#endif
            const auto q=place(at,seats[s]).position;
            const double m=std::sqrt((q[0]-p[0])*(q[0]-p[0])+(q[1]-p[1])*(q[1]-p[1])+(q[2]-p[2])*(q[2]-p[2]));
            if(!best[s]||m<*best[s])best[s]=m;}};
    for(size_t i=0;i<points_.size();++i){
        consider(points_[i].at);
#ifndef MUTANT_RIDESEAT_FRAMES_ONLY
        if(i+1<points_.size()){   // between two drawn frames: a fast vehicle moves 0.3 m or more in one
            const auto& a=points_[i].at;const auto& b=points_[i+1].at;
            for(int k=1;k<4;++k){const double f=k/4.0;Transform m=f<0.5?a:b;for(size_t j=0;j<3;++j)m.position[j]=a.position[j]+(b.position[j]-a.position[j])*f;consider(m);}}
#endif
    }
#ifndef MUTANT_RIDESEAT_ANY_DISTANCE
    for(auto& b:best)if(b&&*b>MatchMetres)b.reset();
#endif
    return best;}
std::optional<Track::Match> Track::seatOf(const std::vector<Vec>& seats,const Vec& p) const {
    std::optional<Match> best;const auto m=matches(seats,p);
    for(size_t s=0;s<m.size();++s)if(m[s]&&(!best||*m[s]<best->metres))best=Match{s,*m[s]};
    return best;}
Meter::Report Meter::take(){
    Report r;r.frames=misses_.size();
    if(!misses_.empty()){
        std::sort(misses_.begin(),misses_.end());
        const auto at=[&](double q){return misses_[size_t(q*double(misses_.size()-1)+0.5)];};
        r.median=at(.5);r.p90=at(.9);r.most=misses_.back();}
    misses_.clear();return r;}
std::optional<Found> Seating::pick(const std::vector<Found>& found,bool heldDrawn){
#ifndef MUTANT_RIDESEAT_NO_LOCK
    if(locked_&&held_&&heldDrawn)return held_;
#endif
    std::optional<Found> best;double score=0;
    for(const auto& f:found){
        const double s=f.metres-(held_&&held_->vehicle==f.vehicle&&held_->seat==f.seat?KeepBonus:0);
        if(!best||s<score){best=f;score=s;}}
    if(!best){if(held_&&heldDrawn)return held_;held_.reset();locked_=false;return std::nullopt;}
    if(!held_||held_->vehicle!=best->vehicle||held_->seat!=best->seat)locked_=false;
    held_=best;if(best->metres<=LockMetres)locked_=true;
    return held_;}
}
