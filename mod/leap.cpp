#include "leap.h"
#include <algorithm>
#include <cmath>
namespace mod::leap {
namespace {
constexpr double Rad=3.14159265358979323846/180;
double len(const Vec3& v){return std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);}
double dot(const Vec3& a,const Vec3& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
Vec3 from(const Vec3& a,const Vec3& b){return {b[0]-a[0],b[1]-a[1],b[2]-a[2]};}
Vec3 on(const Vec3& a,const Vec3& v,double k){return {a[0]+v[0]*k,a[1]+v[1]*k,a[2]+v[2]*k};}
}
std::optional<Vec3> Leaper::aim(const Vec3& sam,const In& in,const Tune& t,const World& w){
    if(t.strand<=0||!w.hit)return std::nullopt;
    const Vec3 body{sam[0],sam[1],sam[2]+Body};
    // What stands between the camera and him is not meant.
    const auto holds=[&](double aside,double over)->std::optional<Vec3>{
        const auto h=field::heading(in.yaw+aside,std::clamp(in.pitch+over,-89.,89.));const Vec3 eye=in.eye?*in.eye:body,a=on(eye,h,std::max(0.,dot(from(eye,body),h)));
        const auto p=w.hit(a,on(a,h,t.strand));if(!p)return std::nullopt;
        const double far=len(from(body,*p));return far>=StrandLeast&&far<=t.strand+2?p:std::nullopt;};
    // Where he looks. A little beside it counts as well: a tower far off is thin.
    std::optional<Vec3> low;
    for(const auto& [aside,over]:{std::array<double,2>{0,0},{0,3},{0,-3},{3,0},{-3,0},{0,7},{5,5},{-5,5}})if(const auto p=holds(aside,over)){if((*p)[2]>=body[2]-1)return p;if(!low)low=p;}
#ifndef MUTANT_LEAP_LOOK_UP
    // Nothing there, or only ground: what hangs over his way, so that he can look where he goes and swings all the same.
    // (There has to be a way under it: on the face of a wall he would only swing against it.)
    for(const auto& round:{std::array<double,5>{0,12,-12,26,-26},{42,-42,60,-60,60}})for(double up:{24.,34.,44.,54.,64.,74.})for(double aside:round)if(const auto p=holds(aside,up-in.pitch)){
        const auto d=from(body,*p);if(d[2]<=len(d)*std::sin(Over*Rad))continue;
        const double r=std::hypot(d[0],d[1]);const auto h=field::heading(in.yaw,0);const Vec3 way=r>.5?Vec3{d[0]/r,d[1]/r,0}:h;const Vec3 over{body[0],body[1],body[2]+2.5};if(!w.hit(over,on(over,way,r+8)))return p;}   // (rocks and grass are no wall)
#endif
    return low;}
double pitchOf(const In& in){return std::clamp(42+in.pitch*.8,18.,82.);}
Vec3 Leaper::launch(const In& in,const Tune& t,double part) const {
    // From a tenth of the way with a short press to all of it; bounding on makes it longer.
    const double more=std::min(BoundMax,std::pow(BoundMore,double(bounds_))),metres=std::min(MetresMax,t.metres*(.12+.88*part)*more),tilt=pitchOf(in);
    // The way he steers, else the way he looks.
    double yaw=in.yaw;if(std::hypot(in.forward,in.right)>.3)yaw+=std::atan2(in.right,in.forward)/Rad;
    const auto h=field::heading(yaw,tilt);const double s=std::min(SpeedMax,field::throwSpeed(metres,tilt,t.weight));return {h[0]*s,h[1]*s,h[2]*s};}
Vec3 Leaper::hop(const In& in){
    const double on=std::min(1.,std::hypot(in.forward,in.right));const auto h=field::heading(in.yaw+(on>.3?std::atan2(in.right,in.forward)/Rad:0),0);return {h[0]*HopOn*on,h[1]*HopOn*on,HopUp};}
namespace {
Vec3 lies(const field::Barrel& b,double yaw,double tilt){   // his feet: his head looks out of the mouth
    const auto h=field::heading(yaw,tilt);return {b.middle[0]+h[0]*.35,b.middle[1]+h[1]*.35,b.middle[2]+field::barrelLift(tilt)+h[2]*.35};}
}
std::array<double,9> Leaper::rows() const {
    // How far he leans forward from standing: not at all (90), along the barrel, along his way up, and then upright again within a good second.
    if(!shot_&&phase_!=Phase::Barrel&&lean_[2]<.9999){   // on a strand he hangs along it
        const auto f=field::heading(yaw_,0);const auto& u=lean_;Vec3 a=on(f,u,-dot(f,u));const double l=len(a);if(l>.05){for(double& q:a)q/=l;return {a[1]*u[2]-a[2]*u[1],a[2]*u[0]-a[0]*u[2],a[0]*u[1]-a[1]*u[0],a[0],a[1],a[2],u[0],u[1],u[2]};}}
    double t=90;if(phase_==Phase::Barrel)t=aim_;else if(flying()&&shot_)t=down_>1e8?std::clamp(std::atan2(v_[2],std::hypot(v_[0],v_[1]))/Rad,0.,90.):std::min(90.,down_*75);
    const double y=yaw_*Rad,s=std::sin(y),c=std::cos(y),a=std::sin(t*Rad),b=std::cos(t*Rad);return {c,-s,0,s*a,c*a,-b,s*b,c*b,a};}
void Leaper::toss(const Vec3& from,const Vec3& speed){home_=0;roped_=false;at_=from;v_=speed;phase_=Phase::Air;air_=0;held_=0;bounds_=0;weight_=1;shot_=false;loose_=0;down_=1e9;lean_={0,0,1};if(std::hypot(speed[0],speed[1])>.5)yaw_=std::atan2(speed[0],speed[1])/Rad;}
void Leaper::stop(){roped_=false;was2_.reset();own_={};lean_={0,0,1};phase_=Phase::Ground;v_={};held_=0;bounds_=0;since_=1e9;shot_=false;}
std::vector<Vec3> Leaper::arc(const Vec3& sam,const In& in,const Tune& t,const World& w,unsigned most) const {
    std::vector<Vec3> out{sam};const bool gun=phase_==Phase::Barrel;if(t.metres<=0&&!gun)return out;
    Vec3 p=sam,v;double g=field::G*t.weight;
    if(gun){const auto h=field::heading(yaw_,aim_);const double s=std::min(SpeedMax,field::throwSpeed(in_.metres,aim_,1));v={h[0]*s,h[1]*s,h[2]*s};g=field::G;p=lies(in_,yaw_,aim_);for(size_t i=0;i<3;++i)p[i]+=h[i]*2;out[0]=p;}
    else v=launch(in,t,std::clamp((held_-TapS)/(ChargeS-TapS),0.,1.));
    const double all=std::max(.6,2*v[2]/g),dt=std::max(.05,all*1.5/double(most));
    for(unsigned i=0;i<most;++i){
        Vec3 q{p[0]+v[0]*dt,p[1]+v[1]*dt,p[2]+v[2]*dt-g*dt*dt/2};v[2]-=g*dt;
        if(w.hit)if(const auto h=w.hit({p[0],p[1],p[2]+.3},{q[0],q[1],q[2]+.1})){out.push_back(*h);return out;}
        out.push_back(q);p=q;}
    return out;}
// On the strand. To something ahead it pulls him in, quicker and quicker; from something over his head he hangs, and swings, and forward takes him up along it, back lets him down. The ground does not hold him
// meanwhile. He lets go, or it does: right before what it holds on to, with a hop over its edge.
// Forward pushes whoever has a strand on, less and less the quicker he is: from strand to strand he does not get quicker without end. Back brakes.
double Leaper::push(const In& in,const Vec3& ahead,const Tune&) const {const double way=in.forward>0?v_[0]*ahead[0]+v_[1]*ahead[1]:0;return in.forward>0||!swings_||phase_!=Phase::Strand?in.forward*std::clamp(1-way/SwingMost,0.,1.):0;}
void Leaper::hang(double dt,const In& in,const Tune& t,const World& w,const field::Pull& pull,Out& out){
    const auto loose=[&](const Vec3& v){phase_=Phase::Air;v_=v;air_=loose_=0;weight_=1;down_=1e9;out.loose=true;};
    since2_+=dt;const Vec3 body{at_[0],at_[1],at_[2]+Body},d=from(body,anchor_);const double far=std::max(len(d),1e-6);const Vec3 n{d[0]/far,d[1]/far,d[2]/far};
    if(roped_?!in.tie:!in.strand||t.strand<=0){auto v=v_;if(!roped_)v[2]+=2.2;loose(v);roped_=false;return;}
    const bool lies=roped_&&in.tie&&in.tie->onto;   // over an edge right above him: up on to it when he wants to, not by itself
    if((far<NearM&&(!lies||in.forward>.3))||(!roped_&&stuck_>StuckS)){const double l=std::max(.1,std::hypot(n[0],n[1]));Vec3 v{n[0]/l*3.2,n[1]/l*3.2,std::max(6.4,v_[2]*.3)};
        if(roped_&&in.tie->onto){   // back on to the edge the rope lies over: up, and down again right there
            const auto to=from(at_,*in.tie->onto);const double on_=std::hypot(to[0],to[1]),high=std::max(0.,to[2])+.7,up=std::sqrt(2*field::G*high),s=(up+std::sqrt(2*field::G*(high-std::max(0.,to[2]))))/field::G;v={to[0]/std::max(on_,.01)*(on_+.3)/s,to[1]/std::max(on_,.01)*(on_+.3)/s,up};yank_=0;edge_=*in.tie->onto;home_=s;}
        roped_=false;loose(v);return;}
    const auto ahead=field::heading(in.yaw,0),side=field::heading(in.yaw+90,0);
    // Whoever swings holds forward for the way. Pressed once he has hung about still for a moment it takes him up the strand; back always lets him down.
    calm_=(n[2]>.93&&len(on(v_,n,-dot(v_,n)))<2.5)||(roped_&&stuck_>0)?calm_+dt:0;const bool asks=in.forward>.3;if(asks&&(!asks_||roped_))climbs_|=calm_>CalmS;climbs_&=asks;asks_=asks;const double on_=!swings_?in.forward:climbs_?0:push(in,ahead,t)*.6;const Vec3 steer{ahead[0]*on_+side[0]*in.right,ahead[1]*on_+side[1]*in.right,0};   // (back only lets him down)
    if(roped_){const double most=in.tie->metres;reel_=rope_>most?std::min(3.,.5+(rope_-most)*2):climbs_?ClimbM*in.forward:in.forward<-.3?ClimbM*in.forward:0;   // a rope that ran out further than it is long takes him in again
        rope_=std::clamp(rope_-reel_*dt,NearM*.9,std::max(most,rope_));if(rope_>=most&&reel_<0)reel_=0;v_=on(v_,steer,t.steer*dt);v_[2]-=field::G*pull.weight*dt;v_=on(v_,v_,-std::min(1.,dt*.5));}
    else if(swings_){reel_=since2_<.35?std::max(reel_*std::exp(-dt*4),std::min(8.,rope_*.7)):climbs_||in.forward<0?ReelHand*in.forward:0;
#ifndef MUTANT_LEAP_DRAGS
        // It is never so long that he would be dragged along the ground: shorter by itself on the way down, unless he lets himself down.
        if(w.ground&&in.forward>-.2){double floor=-1e9;for(const Vec3& q:{at_,Vec3{anchor_[0],anchor_[1],at_[2]},on(at_,v_,.7)})if(const auto z=w.ground(q[0],q[1],std::max(at_[2],q[2])+.5))floor=std::max(floor,*z);
            if(const double most=std::max(LeastSwing,anchor_[2]-floor-Body-ClearSwing);floor>-1e8&&rope_>most)reel_=std::max(reel_,std::min(ReelMost*.6,2+(rope_-most)*2.5));}
#endif
        rope_=std::clamp(rope_-reel_*dt,NearM*.9,std::max(t.strand,far));v_=on(v_,steer,t.steer*dt);v_[2]-=field::G*1.1*pull.weight*dt;}
    else{reel_=std::min(ReelMost,reel_+ReelGain*dt);rope_=std::max(0.,std::min(rope_,far)-reel_*dt);const double along=dot(v_,n),k=std::exp(-dt*2.2);for(size_t i=0;i<3;++i)v_[i]=n[i]*along+(v_[i]-n[i]*along)*k;v_=on(v_,steer,t.steer*dt);v_[2]-=field::G*.35*pull.weight*dt;}
    Vec3 next=on(at_,v_,dt);
#ifndef MUTANT_LEAP_LONG_STRAND
    // No further from it than it is long; what he has away from it is gone, and he goes towards it as quickly as it gets shorter.
    {const Vec3 e=from({next[0],next[1],next[2]+Body},anchor_);const double l=len(e);if(l>rope_&&l>1e-6){const Vec3 m{e[0]/l,e[1]/l,e[2]/l};next=on(next,m,l-rope_);const double in2=dot(v_,m);if(in2<reel_)v_=on(v_,m,reel_-in2);}}
#endif
    if(const double s=len(v_);s>SpeedMax)for(auto& q:v_)q*=SpeedMax/s;
    // Something solid before him, and not what it holds on to: up along it, and it lets go if that does not help.
    if(w.hit){const Vec3 way=from(at_,next);const double s=len(way);const auto h=s>1e-6?w.hit(body,on(body,way,(s+.5)/s)):std::nullopt;
        if(h&&len(from(*h,anchor_))>1.2&&len(from({next[0],next[1],next[2]+Body},anchor_))>NearM){next={at_[0],at_[1],at_[2]+std::max(0.,v_[2])*dt};
            if(roped_&&v_[2]<0){const Vec3 low{at_[0],at_[1],at_[2]+v_[2]*dt};if(len(from({low[0],low[1],low[2]+Body},anchor_))<=rope_)next=low;}   // along the wall, down as far as the rope lets him
            v_[0]*=.2;v_[1]*=.2;stuck_=roped_?std::min(.4,stuck_+dt):stuck_+dt;}else stuck_=std::max(0.,stuck_-dt*.5);}
    if(w.ground)if(const auto z=w.ground(next[0],next[1],std::max(at_[2],next[2])+.5);z&&next[2]<*z+.05){
        if(roped_&&since2_>.12){out.landed=out.loose=true;out.fall=std::max(0.,-v_[2]);next[2]=*z;at_=next;v_={};roped_=false;lean_={0,0,1};phase_=Phase::Ground;since_=0;held_=0;return;}   // he stands again
        next[2]=*z+.05;v_[2]=std::max(0.,v_[2]);}
    at_=next;
    // He hangs along it, or leans into it; and looks where the camera does while he swings, else to where it takes him.
    {Vec3 up=swings_?n:Vec3{n[0]*.55,n[1]*.55,n[2]*.55+.85};if(up[2]<.25)up[2]=.25;const double k=1-std::exp(-dt*7);lean_=on(lean_,from(lean_,up),k);const double l=len(lean_);for(double& q:lean_)q/=l;}
    const double to=swings_?in.yaw:std::hypot(d[0],d[1])>.5?std::atan2(d[0],d[1])/Rad:yaw_;yaw_+=std::remainder(to-yaw_,360.)*(1-std::exp(-dt*8));}
Out Leaper::step(double dt,const Vec3& sam,const In& in,const Tune& t,const World& w,const field::Pull& pull){
    Out out;dt=std::clamp(dt,0.,.1);const bool pressed=in.jump&&!was_,released=!in.jump&&was_;was_=in.jump;since_+=dt;padAt_+=dt;const bool grab=in.strand&&!strandWas_;strandWas_=in.strand;
    home_=flying()?std::max(0.,home_-dt):0;
    auto leave=[&](const Vec3& v,double weight){home_=0;v_=v;at_=sam;phase_=Phase::Air;air_=loose_=0;left_=t.again;weight_=weight;shot_=false;down_=1e9;out.left=true;if(std::hypot(v[0],v[1])>.5)yaw_=std::atan2(v[0],v[1])/Rad;};
    // Tied to somebody: past the end of the rope he hangs from it as soon as nothing is under his feet, and else it pulls him back when he is the one who goes.
    yank_+=dt;if(!flying()){if(was2_&&dt>0){Vec3 v;for(size_t i=0;i<3;++i)v[i]=(sam[i]-(*was2_)[i])/dt;if(len(v)>70)own_={};else own_=on(own_,from(own_,v),1-std::exp(-dt*14));}was2_=sam;}else{was2_.reset();own_={};}
#ifndef MUTANT_LEAP_NO_ROPE
    if(roped_&&in.tie){
#ifndef MUTANT_LEAP_ROPE_SLACK
        if(len(from(anchor_,in.tie->to))>1.5)rope_=std::min(rope_,len(from({at_[0],at_[1],at_[2]+Body},in.tie->to)));   // it lies over an edge now: from there it is as long as he is away, and does not let him fall once more
#endif
        anchor_=in.tie->to;}
    if(in.tie&&!roped_&&phase_!=Phase::Barrel&&phase_!=Phase::Strand){
        const Vec3 me=flying()?at_:sam;const auto d=from({me[0],me[1],me[2]+Body},in.tie->to);const double far=len(d);
        if(far>in.tie->metres){
            const auto z=w.ground&&!flying()?w.ground(me[0],me[1],me[2]+.5):std::nullopt;const bool aloft=flying()||!z||me[2]-*z>1.2;const double off=-dot(flying()?v_:own_,d)/far;
            if(aloft&&(!flying()||yank_>YankS)){if(!flying()){held_=0;leave(own_,1);}roped_=swings_=true;phase_=Phase::Strand;anchor_=in.tie->to;rope_=far;reel_=stuck_=since2_=calm_=0;climbs_=false;asks_=true;shot_=false;out.held=true;}
            else if(!aloft&&far>in.tie->metres+Yank&&off>.25&&yank_>YankS){const double l=std::max(.1,std::hypot(d[0],d[1]));held_=0;yank_=0;leave({d[0]/l*YankOn,d[1]/l*YankOn,YankUp},1);out.pulled=true;}}}
#endif
    // In a cannon: it follows his look. The jump button fires, and he can climb out again.
    if(phase_==Phase::Barrel){
        yaw_+=std::remainder(in.yaw-yaw_,360.)*(1-std::exp(-dt*7));aim_+=(std::clamp(35+in.pitch*1.1,field::BarrelLow,field::BarrelHigh)-aim_)*(1-std::exp(-dt*7));at_=lies(in_,yaw_,aim_);
        if(pressed){const auto h=field::heading(yaw_,aim_);const double s=std::min(SpeedMax,field::throwSpeed(in_.metres,aim_,1));Vec3 mouth=at_;for(size_t i=0;i<3;++i)mouth[i]+=h[i]*2;
            leave({h[0]*s,h[1]*s,h[2]*s},1);at_=mouth;shot_=true;out.fired=true;padAt_=0;out.phase=phase_;return out;}
        if(in.out){const auto h=field::heading(yaw_,0);at_={in_.middle[0]-h[0]*(field::BarrelReach+.8),in_.middle[1]-h[1]*(field::BarrelReach+.8),in_.middle[2]+.1};v_={};phase_=Phase::Ground;padAt_=0;since_=1e9;out.landed=true;}
        out.phase=phase_;return out;}
    if(grab&&!roped_)if(const auto a=aim(flying()?at_:sam,in,t,w)){                                     // it has hold of something: off he goes, from the ground too
        if(!flying()){held_=0;leave({0,0,3.2},1);}
        const auto d=from({at_[0],at_[1],at_[2]+Body},*a);phase_=Phase::Strand;anchor_=*a;rope_=len(d);swings_=std::asin(std::clamp(d[2]/rope_,-1.,1.))/Rad>Over;reel_=std::clamp(dot(v_,d)/rope_,0.,ReelMost);stuck_=since2_=calm_=0;climbs_=false;asks_=true;shot_=false;left_=t.again;out.caught=true;}
    if(phase_==Phase::Strand)hang(dt,in,t,w,pull,out);
    if(phase_==Phase::Strand||out.landed){out.phase=phase_;return out;}
    if(!flying()){
        at_=sam;
        if(since_>BoundS&&phase_==Phase::Ground)bounds_=0;
        if(pull.thrown&&padAt_>1.2){padAt_=0;held_=0;leave(*pull.thrown,1);}                                   // on a pad: at once, whatever he does
        else if(pull.barrel&&padAt_>2.5){padAt_=0;held_=0;in_=*pull.barrel;yaw_=in_.yaw;aim_=in_.tilt;phase_=Phase::Barrel;at_=lies(in_,yaw_,aim_);out.loaded=true;out.phase=phase_;return out;}   // into it; not at once again after a shot
        else if(pull.grip>0&&(len(pull.flow)*pull.grip>field::G*1.5||pull.flow[2]>1.5)){leave({pull.flow[0]*.2,pull.flow[1]*.2,std::max(2.5,pull.flow[2]*.4)},1);}   // a well or a rising wind takes his feet off the ground
        else if(t.metres>0){
            if(pressed&&since_<=BoundS){++bounds_;held_=0;leave(launch(in,t,1),t.weight);}                              // as he lands: on, and further
            else if(in.jump){held_+=dt;if(held_>TapS)phase_=Phase::Charge;}
            else{const double held=held_;held_=0;phase_=Phase::Ground;if(released&&held>TapS)leave(launch(in,t,std::clamp((held-TapS)/(ChargeS-TapS),0.,1.)),t.weight);else if(released&&pull.weight<=Moon)leave(hop(in),1);}
        }else{held_=0;phase_=Phase::Ground;if(pressed&&pull.weight<=Moon)leave(hop(in),1);}
        out.charge=phase_==Phase::Charge?std::clamp((held_-TapS)/(ChargeS-TapS),0.,1.):0;out.phase=phase_;return out;}
    // In the air.
    air_+=dt;{const double k=std::exp(-dt*5);lean_={lean_[0]*k,lean_[1]*k,1-(1-lean_[2])*k};const double l=len(lean_);for(double& q:lean_)q/=l;}
    // In a well the jump throws him out of it, the way he looks, whatever else he can do here.
    loose_=pull.sling>0?std::max(0.,loose_-dt):0;
    if(pressed&&pull.sling>0&&loose_<=0&&air_>.25){const auto h=field::heading(in.yaw,std::clamp(in.pitch+15,-40.,85.));for(size_t i=0;i<3;++i)v_[i]=h[i]*std::min(SpeedMax,pull.sling);weight_=1;shot_=false;air_=0;loose_=SlingS;out.again=true;yaw_=in.yaw;}
    else if(pressed&&left_>0&&air_>.25){--left_;v_=launch(in,t,.8);weight_=t.weight;shot_=false;air_=0;out.again=true;yaw_=std::atan2(v_[0],v_[1])/Rad;}
    const auto ahead=field::heading(in.yaw,0),side=field::heading(in.yaw+90,0);if(pull.thrown&&padAt_>1.2){padAt_=0;v_=*pull.thrown;weight_=1;shot_=false;}
    const double g=field::G*weight_*(loose_>0?1:pull.weight);
    phase_=t.glide&&in.jump&&v_[2]<0&&air_>.4?Phase::Glide:Phase::Air;
#ifndef MUTANT_LEAP_EDGE_LOST
    // Up from the rope on to its edge: straight up until he is over it, then on to it. The keys that took him up do not steer him off again.
    if(home_>0){const double x=edge_[0]-at_[0],y=edge_[1]-at_[1],l=std::hypot(x,y),s=at_[2]>edge_[2]-.2&&l>.01?std::min(6.,(l+.3)/std::max(home_,.15))/l:0;v_[0]=x*s;v_[1]=y*s;}
    else
#endif
    {const double f=t.strand>0?push(in,ahead,t):in.forward;for(size_t i=0;i<2;++i)v_[i]+=(ahead[i]*f+side[i]*in.right)*t.steer*dt;}
    if(phase_!=Phase::Glide)v_[2]-=g*dt;
    else{const double k=1-std::exp(-dt*3);v_[2]+=(-GlideSink-v_[2])*k;const double s=std::hypot(v_[0],v_[1]);const auto h=field::heading(yaw_,0);
        if(s<GlideSpeed)for(size_t i=0;i<2;++i)v_[i]+=(h[i]*GlideSpeed-v_[i])*k*.6;}
    if(v_[2]<0)down_=down_>1e8?0:down_+dt;
    if(pull.grip>0&&loose_<=0){const double k=1-std::exp(-dt*pull.grip);for(size_t i=0;i<3;++i)v_[i]+=(pull.flow[i]-v_[i])*k;}
    if(const double s=len(v_);s>SpeedMax)for(auto& q:v_)q*=SpeedMax/s;
    if(const double s=std::hypot(v_[0],v_[1]);s>1.5){double d=std::remainder(std::atan2(v_[0],v_[1])/Rad-yaw_,360.);yaw_+=d*(1-std::exp(-dt*6));}
    Vec3 next{at_[0]+v_[0]*dt,at_[1]+v_[1]*dt,at_[2]+v_[2]*dt};
    // A wall at his middle: he loses what he has into it and falls along it.
    if(w.hit&&std::hypot(v_[0],v_[1])>.1){const Vec3 a{at_[0],at_[1],at_[2]+Body};const double s=std::hypot(next[0]-at_[0],next[1]-at_[1]),m=(s+.5)/std::max(s,1e-9);
        if(const auto h=w.hit(a,{at_[0]+(next[0]-at_[0])*m,at_[1]+(next[1]-at_[1])*m,next[2]+Body});h&&(*h)[2]>next[2]+.6){v_[0]*=-.12;v_[1]*=-.12;next[0]=at_[0];next[1]=at_[1];}}
    // The ground: reached on the way down, or on the way up against a slope.
    if(w.ground&&(v_[2]<=0||air_>.15))if(const auto z=w.ground(next[0],next[1],std::max(at_[2],next[2])+.5);z&&next[2]<=*z+(v_[2]<=0?.02:-.1)){
        out.landed=true;lean_={0,0,1};out.fall=std::max(0.,-v_[2]);next[2]=*z;at_=next;v_={};shot_=false;phase_=Phase::Ground;since_=0;held_=0;out.phase=Phase::Ground;return out;}
    at_=next;out.phase=phase_;return out;}
}
