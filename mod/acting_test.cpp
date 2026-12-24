// How a person of a job stands and gestures (acting.h): every pose is one a body can take, stands on the ground, reaches what it reaches for, and moves without a jerk. Each
// MUTANT_ACTING_* build must fail.
#include "acting.h"
#include "../common/test_support.h"
#include <algorithm>
#include <cmath>
using namespace mod;using namespace mod::acting;using P=personkinds::Pose;
static double dist(const V3& a,const V3& b){return std::sqrt((a[0]-b[0])*(a[0]-b[0])+(a[1]-b[1])*(a[1]-b[1])+(a[2]-b[2])*(a[2]-b[2]));}
static double turnOf(const Quat& a,const Quat& b){double d=0;for(size_t i=0;i<4;++i)d+=double(a[i])*double(b[i]);return 2*std::acos(std::min(1.,std::fabs(d)))*57.29577951308232;}
enum : unsigned { Head=31,RHand=9,LHand=38,RFoot=63,LFoot=68,RKnee=62,Hips=1,RToe=64,LToe=69,RArm=7,LArm=36,RFore=8,LFore=37 };
int main(){
    const auto b=standard();CHECK(b.ok&&b.t.size()==Joints&&parentOf(0)==-1&&parentOf(Head)==30&&parentOf(63)==62&&parentOf(200)==-1);
    CHECK(personkinds::pose("stand")==0&&personkinds::pose("dance")==int(P::Dance)&&personkinds::pose("fly")==-1&&personkinds::PoseCount==size_t(P::Dance)+1&&personkinds::key("person:fragile")=="fragile"&&!personkinds::is("fragile"));
    for(size_t n=0;n<personkinds::PoseCount;++n){
        const P p=P(n);Act was;double jerk=0,low=1e9,high=-1e9;const std::string name=personkinds::Poses[n].id;const V3 foot=place(b,act(b,p,0,3)).at[RFoot];double slide=0;
        for(int f=0;f<60*12;++f){const auto a=act(b,p,f/60.,3);CHECK(a.q.size()==Joints);const auto q=place(b,a);bool good=true;
            for(auto& x:a.q){double l=0;for(float c:x){good&=std::isfinite(c);l+=double(c)*double(c);}good&=std::fabs(l-1)<1e-4;}
            for(auto& x:q.at)for(double c:x)good&=std::isfinite(c)&&std::fabs(c)<2.6;
            if(!good){std::printf("%s at %d\n",name.c_str(),f);CHECK(good);break;}
            // The bones keep their length, and nothing is under the ground or up in the air.
            CHECK(std::fabs(dist(q.at[RArm],q.at[RFore])-.28)<1e-4&&std::fabs(dist(q.at[RKnee],q.at[RFoot])-.39)<1e-4);
            double least=1e9;for(auto& x:q.at)least=std::min(least,x[2]==0?1e9:x[2]);low=std::min(low,least);high=std::max(high,q.at[Head][2]);slide=std::max(slide,dist(q.at[RFoot],foot));
            if(f)for(unsigned j=1;j<Joints;++j)jerk=std::max(jerk,turnOf(a.q[j],was.q[j]));
            was=a;}
        const bool lively=p==P::Wave||p==P::Dance||p==P::Cheer;if(low<-.06||low>.12||jerk>(lively?9:2.5)||slide>.012)std::printf("%s: low %.3f jerk %.2f slide %.3f\n",name.c_str(),low,jerk,slide);
        CHECK(low>-.06&&low<.12&&jerk<(lively?9:2.5)&&slide<.012);
        const double tall=p==P::Lie?.4:p==P::Ground?1.05:p==P::Sit?1.35:p==P::Kneel?1.4:1.75;CHECK(high<tall&&(p==P::Lie||high>tall-.4));}
    // Where hands are: beside the thighs, over the head, ahead, at the hip, behind the back.
    const auto hand=[&](P p,unsigned j){return place(b,act(b,p,1,0)).at[j];};
    CHECK(hand(P::Stand,RHand)[0]>.15&&hand(P::Stand,LHand)[0]<-.15&&hand(P::Stand,RHand)[2]<1&&hand(P::Stand,RHand)[2]>.7);
    CHECK(hand(P::Wave,RHand)[2]>1.5&&hand(P::Wave,LHand)[2]<1&&hand(P::Cheer,LHand)[2]>1.6&&hand(P::Point,RHand)[1]>.45&&std::fabs(hand(P::Point,RHand)[2]-1.33)<.15&&hand(P::Ease,LHand)[1]<-.05&&hand(P::Folded,RHand)[0]<.1&&hand(P::Folded,LHand)[0]>-.1);
    {const auto q=place(b,act(b,P::Salute,1,0));const V3 tips=q.at[18];CHECK(dist(tips,{.10,.14,1.66})<.14);}                             // the fingers at the brow
    // The left is the right in a mirror: palms in, thumbs ahead, knees and elbows bent the way they bend.
    {const auto q=place(b,act(b,P::Stand,0,0));CHECK(q.axes[RHand][0][0]>.9&&q.axes[LHand][0][0]>.9&&q.at[10][1]>q.at[RHand][1]+.005&&q.at[39][1]>q.at[LHand][1]+.005);
     const auto s=place(b,act(b,P::Sit,0,0));for(unsigned k:{62u,67u})CHECK(s.at[k][1]>.3&&s.at[k][2]>.4&&s.at[k][2]<.62);CHECK(s.at[Hips][2]>.45&&s.at[Hips][2]<.6);
     const auto h=place(b,act(b,P::Hips,0,0));CHECK(h.at[RFore][0]>.35&&h.at[LFore][0]<-.35);}
    // Breathing never stops, and two of them do not breathe as one; the feet stay where they are.
    {const auto x=act(b,P::Stand,2,1),y=act(b,P::Stand,3.1,1),z=act(b,P::Stand,2,2);double most=0,other=0;for(unsigned j=1;j<Joints;++j){most=std::max(most,turnOf(x.q[j],y.q[j]));other=std::max(other,turnOf(x.q[j],z.q[j]));}CHECK(most>.15&&other>.05);}
    // The eyes go where somebody is, not further than a neck lets them, and not at who stands behind them.
    {const V3 eyes{0,.1,1.6};auto l=towards(eyes,{1,1.1,1.6});CHECK(std::fabs(l.yaw-.7854)<1e-3&&std::fabs(l.pitch)<1e-6);CHECK(towards(eyes,{3,.1,1.6}).yaw==YawMost&&towards(eyes,{.1,-3,1.6}).yaw==0&&towards(eyes,{0,.5,3}).pitch==PitchMost&&towards(eyes,{0,.1,2}).yaw==0);
     const auto ahead=place(b,act(b,P::Stand,0,0)),right=place(b,act(b,P::Stand,0,0,{.9,0})),up=place(b,act(b,P::Stand,0,0,{0,.5}));CHECK(right.axes[Head][2][0]>ahead.axes[Head][2][0]+.6&&up.axes[Head][2][2]>ahead.axes[Head][2][2]+.35&&dist(ahead.at[RFoot],right.at[RFoot])<1e-3);
     Look n;for(int i=0;i<200;++i)n=follow(n,{1,.3},1/60.);CHECK(std::fabs(n.yaw-1)<.01&&follow({}, {1,0},1/60.).yaw<.1);}
    // Who speaks uses their hands; who sits on the ground with them on the knees does not.
    {double most=0;for(int f=0;f<600;++f)most=std::max(most,dist(place(b,act(b,P::Stand,f/60.,0,{},1)).at[RHand],place(b,act(b,P::Stand,f/60.,0)).at[RHand]));CHECK(most>.25);CHECK(dist(place(b,act(b,P::Ground,2,0,{},1)).at[RHand],place(b,act(b,P::Ground,2,0)).at[RHand])<1e-6);}
    // A smaller body stands on the same ground with its own legs; bones that cannot be are not believed.
    {charfit::Frame f(Joints);for(unsigned j=1;j<Joints;++j)for(size_t i=0;i<3;++i)f[j].t[i]=float(b.t[j][i]*.85);auto s=bones(f);CHECK(s.ok&&std::fabs(s.height-.85)<.02);const auto q=place(s,act(s,P::Stand,1,0));CHECK(q.at[RFoot][2]>.05&&q.at[RFoot][2]<.1&&q.at[Hips][2]>.75&&q.at[Hips][2]<.88);
     f[8].t={0,5,0};f[62].t={0,.001f,0};s=bones(f);CHECK(std::fabs(s.t[8][1]-.28)<1e-6&&std::fabs(s.t[62][1]-.44)<1e-6);CHECK(!bones(charfit::Frame(12)).ok);}
    CHECK(act(b,P::Stand,std::nan(""),0).q.size()==Joints);
    if(failures)return 1;
    std::puts("PASS: how people of a job stand, sit and gesture");return 0;}
