#include "machine.h"
#include <algorithm>
#include <cmath>
namespace mod::machine {
Vec3 row(const Rows& r,int i){return {r[size_t(i*3)],r[size_t(i*3+1)],r[size_t(i*3+2)]};}
double dot(const Vec3& a,const Vec3& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
Vec3 cross(const Vec3& a,const Vec3& b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
double length(const Vec3& a){return std::sqrt(dot(a,a));}
namespace {
Vec3 mix(const Vec3& a,double ka,const Vec3& b,double kb){return {a[0]*ka+b[0]*kb,a[1]*ka+b[1]*kb,a[2]*ka+b[2]*kb};}
void add(Vec3& a,const Vec3& b,double k){for(size_t i=0;i<3;++i)a[i]+=b[i]*k;}
double soft(double x,double lo,double hi){const double u=std::clamp((x-lo)/(hi-lo),0.,1.);return u*u*(3-2*u);}
double toward(double a,double b,double most){return a+std::clamp(b-a,-most,most);}
}
Out Machine::step(double dt,const Body& b,const Hands& h,const Tune& t,const Under& g,const field::Pull& pull){
    Out o;dt=std::clamp(dt,0.,.05);o.v=b.v;o.w=b.w;const Vec3 right=row(b.rows,0),nose=row(b.rows,1),up=row(b.rows,2);const double fast=dot(b.v,nose),s=length(b.v);
    const bool jets=t.parts&Jets,wings=t.parts&Wings,hover=t.parts&Hover;
    air_=g.found&&g.gap<AirGap+(hover?t.height+1:0)?0:std::min(9.,air_+dt);o.air=air_>.12;
    wings_=toward(wings_,wings&&want_?1:0,dt/FoldS);o.wings=wings_;
    flame_=toward(flame_,jets&&h.boost?1:0,dt*(h.boost?6:3));o.flame=flame_;o.speed=s;
    Vec3 v=b.v,w=b.w;
    // ---- the jets: along the nose, for as long as he holds them. On the ground the push goes along the ground, and the faster it is the harder it is held down:
    // otherwise the first bump at 80 m/s would be the last.
    if(flame_>0){
        Vec3 along=nose;if(!o.air&&!(wings_>.5)){const double into=dot(nose,g.normal);along=mix(nose,1,g.normal,-into);const double l=length(along);if(l>.2)along=mix(along,1/l,along,0);else along=nose;}
        const double room=std::clamp((SpeedMax-s)/40,0.,1.);add(v,along,t.thrust*flame_*room*dt);
        if(!o.air&&wings_<.2)add(v,up,-std::min(field::G*1.6,s*s*.0035)*dt);}
    if(s>35&&!o.air&&wings_<.2){   // at such a speed it does not swing round nor roll over
        const double k=1-std::exp(-dt*std::min(6.,(s-35)*.12));const double spin=dot(w,up),most=std::max(.35,22/s);
        add(w,right,-dot(w,right)*k*.5);add(w,nose,-dot(w,nose)*k);if(std::fabs(spin)>most)add(w,up,(std::copysign(most,spin)-spin)*k);}
    // ---- wings: the faster it goes the more they carry, and it goes where the nose points.
    const double carry=wings_*soft(fast,t.lift*.45,t.lift);
    if(wings_>0&&(o.air||carry>0)){
        o.carried=carry;v[2]+=field::G*carry*dt;                                                          // held up: level flight stays level
        if(!o.air&&h.pitch<.1)v[2]-=field::G*carry*.75*dt;                                                // rolling along it stays down until he pulls it up
        const double keep=length(v),k=1-std::exp(-dt*2.6*carry);if(keep>1){const Vec3 to=mix(nose,keep*(fast>=0?1:-1),v,0);v=mix(v,1-k,to,k);const double l=length(v);if(l>.5)v=mix(v,keep/l,v,0);}
        const double engine=std::clamp((t.cruise-s)/12,0.,1.);add(v,nose,9.5*std::max(0.,h.throttle)*engine*wings_*dt);          // its own engine, too weak to climb straight up for ever; the jets come on top
        add(v,nose,(-field::G*nose[2])*carry*dt);                                                         // up costs speed, down gives it
        if(h.brake>0)v=mix(v,1-std::min(.5,h.brake*.9*dt),v,0);
        if(flame_<.05&&s>t.cruise)v=mix(v,1-.07*(1-t.cruise/s)*dt,v,0);                                   // without the jets it comes back to its own speed, slowly
        if(o.air||h.pitch>.1){
            const double bank=std::asin(std::clamp(-right[2],-1.,1.));   // to the right
            double pitch=h.pitch*1.25,roll=h.roll*2.1;
            // Hands off: the nose to the horizon the way it came (past the vertical too), then the wings level.
            const double climb=std::atan2(nose[2],std::copysign(std::hypot(nose[0],nose[1]),up[2])),steep=soft(std::fabs(nose[2]),.6,.9);
            if(h.level&&std::fabs(h.pitch)<.08)pitch=std::clamp(-climb*.9,-.75,.75);
            if(h.level&&std::fabs(h.roll)<.08)roll=std::clamp(-std::atan2(-right[2],up[2])*1.8,-2.2,2.2)*(1-steep);
            const double turn=std::sin(bank)*1.05*std::max(0.,up[2])+h.steer*.35;                            // a banked wing turns it
            Vec3 want=mix(right,pitch,nose,roll);add(want,{0,0,1},-turn);
            const double q=(1-std::exp(-dt*5.5))*std::max(wings_*.35,carry);w=mix(w,1-q,want,q);
            if(carry<.35&&o.air){const double sag=1-std::exp(-dt*.8);add(w,right,(-.45-dot(w,right))*sag*(1-carry));}}}  // too slow: the nose drops until it flies again
    // ---- the cushion: a spring to its height over the ground, flat to the ground, sliding rather than rolling.
    if(hover&&wings_<.5&&g.found&&g.gap<t.height+6){
        const double sink=dot(v,g.normal),lift=std::clamp((t.height-g.gap)*22-sink*6.5,-8.,34.),near=std::clamp((t.height+6-g.gap)/3,0.,1.);
        o.carried=std::max(o.carried,near);v[2]+=field::G*near*dt;add(v,g.normal,lift*near*dt);
        const Vec3 lean=cross(up,g.normal);const double k=(1-std::exp(-dt*7))*near;w=mix(w,1-k,mix(lean,5.5,Vec3{0,0,1},-h.steer*1.7),k);
        Vec3 along=mix(nose,1,g.normal,-dot(nose,g.normal));const double l=std::max(.2,length(along));along=mix(along,1/l,along,0);
        add(v,along,(16*h.throttle*std::clamp((48-fast)/10,0.,1.)-20*h.brake*(fast>-8?1:0))*near*dt);
        const Vec3 side=mix(right,1,g.normal,-dot(right,g.normal));add(v,side,-dot(v,side)*(1-std::exp(-dt*1.9))*near);}
    // ---- the place he drives through (field.h).
    if(pull.thrown){v=*pull.thrown;o.set=true;}
    if(pull.weight!=1)v[2]+=field::G*(1-pull.weight)*dt;
    if(pull.grip>0){const double k=1-std::exp(-dt*pull.grip);v=mix(v,1-k,pull.flow,k);}
    if(const double l=length(v);l>SpeedMax*1.2)v=mix(v,SpeedMax*1.2/l,v,0);
    o.set|=flame_>0||wings_>0||(hover&&g.found&&g.gap<t.height+6)||pull.any()||(s>35&&jets);
    if(o.set){o.v=v;o.w=w;}
    o.speed=length(o.v);return o;}
void Seen::step(double dt,const Vec3& at,const Vec3& nose,const Tune& t){
    if(dt<=0)return;
    const Vec3 d{at[0]-was_[0],at[1]-was_[1],at[2]-was_[2]};const double far=length(d);was_=at;
    if(!known_||far>1000*dt+30){known_=true;speed_=push_=0;return;}   // the first look, or it was put somewhere else
    const double s=far/dt*(dot(d,nose)<0?-1:1),k=1-std::exp(-dt*5),before=speed_;speed_+=(s-speed_)*k;push_+=((speed_-before)/dt-push_)*k;
    if(speed_>WingsOut)out_=true;else if(speed_<WingsIn)out_=false;
    wings_=toward(wings_,(t.parts&Wings)&&out_?1:0,dt/FoldS);
    const bool burns=(t.parts&Jets)&&(push_>7||(speed_>t.cruise+8&&push_>-2));   // no engine of the game's pushes like that, or keeps such a speed
    flame_=toward(flame_,burns?1:0,dt/.35);}
}
