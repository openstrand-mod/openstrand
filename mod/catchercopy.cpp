#include "catchercopy.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace mod::catchercopy {
namespace {
constexpr double Pi=3.14159265358979323846;
double dist3(const std::array<double,3>& a,const std::array<double,3>& b){
    const double x=a[0]-b[0],y=a[1]-b[1],z=a[2]-b[2];return std::sqrt(x*x+y*y+z*z);}
double yawErrDeg(float a,float b){
    double d=std::fmod(double(a)-double(b),2*Pi);if(d>Pi)d-=2*Pi;if(d<-Pi)d+=2*Pi;return std::fabs(d)*180.0/Pi;}
}
Copy::Copy(Ops o,std::function<void(const std::string&)> log):ops_(std::move(o)),log_(log?std::move(log):[](const std::string&){}){}

void Copy::wake(const char* why){
    if(!slept_)return;
    slept_=false;
    const View v=ops_.view?ops_.view():View{};
    // Only a catcher still asleep is woken (the game may have woken it itself); one that is gone is only forgotten.
    if(v.realized&&v.aiKnown&&v.aiState!=0&&ops_.wake&&ops_.wake()){++counters_.wakes;log_(std::string("CATCHERCOPY woken: ")+why+"\n");}
    else log_(std::string("CATCHERCOPY let go: ")+why+"\n");
}

void Copy::leave(const char* why){wake(why);}

void Copy::step(const Frame& f,double now,bool following){
    const View v=ops_.view?ops_.view():View{};
    if(!v.realized){
        if(slept_){slept_=false;log_("CATCHERCOPY the catcher is gone: forgotten\n");}
        return;
    }
    if(!seen_){seen_=true;seenAt_=now;seenPos_=v.pos;}
#ifndef MUTANT_CATCHERCOPY_KEEP_LOST
    const bool lost=!f.have||f.ageMs<0||f.ageMs>LostMs;
#else
    const bool lost=!f.have;
#endif
    if(!following||lost){
        if(slept_){if(lost&&following)++counters_.lost;wake(following?"the owner's frames stopped":"the visit ended");}
        return;
    }
    if(!slept_){
        // The start: a fresh frame, the same catcher (near), and an AI this copy finds running (someone else's sleep is not taken).
        if(f.ageMs>FreshMs)return;
#ifndef MUTANT_CATCHERCOPY_ANY_DISTANCE
        if(dist3(v.pos,f.pos)>EntryMaxDistM){
            ++counters_.tooFar;
            if(!toldFar_){toldFar_=true;log_("CATCHERCOPY not followed: the owner's catcher is more than 250 m from this game's\n");}
            return;}
#endif
        if(!v.aiKnown)return;
#ifndef MUTANT_CATCHERCOPY_TAKE_ASLEEP
        if(v.aiState!=0){
            ++counters_.notOurs;
            if(!toldNotOurs_){toldNotOurs_=true;log_("CATCHERCOPY not followed: this game's catcher is asleep already (not this copy's)\n");}
            return;}
#endif
        // Not before this game's catcher rose (RiseMs): asleep earlier it is never drawn.
#ifndef MUTANT_CATCHERCOPY_NO_RISE
        if(!risen_){
            if(now-seenAt_<RiseMs&&dist3(v.pos,seenPos_)<RiseMovedM)return;
            risen_=true;}
#endif
        if(!ops_.sleep||!ops_.sleep())return;
        slept_=true;++counters_.sleeps;toldFar_=toldNotOurs_=false;
        log_("CATCHERCOPY asleep: this game's catcher follows the owner's\n");
    }else if(v.aiKnown&&v.aiState==0){
        // Woken by the game itself (a hit, a script): asleep again, or it would hunt this game's Sam.
#ifndef MUTANT_CATCHERCOPY_NO_RESLEEP
        if(ops_.sleep&&ops_.sleep())++counters_.resleeps;
#endif
    }
    // The owner's place, led by its velocity for the frame's age.
    const double lead=std::clamp(f.ageMs,0.0,LeadMaxMs)/1000.0;
    std::array<double,3> at=f.pos;
    for(size_t i=0;i<3;++i)at[i]+=double(f.vel[i])*lead;
    if(dist3(v.pos,at)<StillM&&yawErrDeg(v.yaw,f.yaw)<StillDeg)return;
    if(ops_.place&&ops_.place(at,f.yaw))++counters_.places;
}
}
