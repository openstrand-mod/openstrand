#pragma once
// Somebody who swings from strand to strand to a place and knows when to let go: for the lab (`puppet.wild swing`), and for the test that the
// ready job "On a strand" can be done (flyedit_test.cpp). Pure.
#include "leap.h"
#include <algorithm>
#include <cmath>
namespace mod::strandbot {
struct Bot {
    double letGo=27;                                       // on the way up, once his way points so many degrees up
    double charge=0,air=0;bool hold=false,hung=false;
    // What he presses now: on the ground a whole leap, in the air the next strand as soon as he falls and there is something to hold on to.
    leap::In step(const leap::Leaper& l,const leap::Vec3& at,const leap::Vec3& to,const leap::Tune& t,const leap::World& w,double dt){
        constexpr double Deg=57.29577951308232;leap::In in;in.yaw=std::atan2(to[0]-at[0],to[1]-at[1])*Deg;in.forward=1;
        const auto h=field::heading(in.yaw,0);in.eye=leap::Vec3{at[0]-h[0]*4,at[1]-h[1]*4,at[2]+2.2};
        if(!l.flying()){air=0;hold=hung=false;charge+=dt;in.pitch=20;in.jump=charge>.3&&charge<1.3;if(charge>1.4)charge=0;return in;}
        charge=0;air=l.strand()==hung?air+dt:0;hung=l.strand();const auto& s=l.speed();
        if(!hung)hold=!hold&&air>.35&&s[2]<3&&leap::Leaper::aim(at,in,t,w);
        else hold=std::atan2(s[2],std::hypot(s[0],s[1]))*Deg<=letGo-std::max(0.,air-4)*6||s[0]*h[0]+s[1]*h[1]<=0;   // (swung out, he lets go sooner)
        in.strand=hold;return in;}
};
}
