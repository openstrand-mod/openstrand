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
    // From a seat, the ground, a knee or their back they come to their feet: it begins as the pose has them and ends as whoever stands, no part of them jumps, and nothing sinks into the ground.
    for(const auto pose:{personkinds::Pose::Sit,personkinds::Pose::Ground,personkinds::Pose::Kneel,personkinds::Pose::Lie,personkinds::Pose::Lean}){
        const double takes=rises(pose);CHECK(takes>.4&&takes<4);Gait g;g.foot[0].ankle={-.095,.02,.085};g.foot[1].ankle={.095,-.02,.085};std::vector<V3> was;double most=0,low=9;const int n=int(takes*60);
        const auto at=[&](double up){g.up=up;return place(b,act(b,pose,3,7,{},0,&g)).at;};const auto far=[](const std::vector<V3>& x,const std::vector<V3>& y){double d=0;for(unsigned j=1;j<Joints;++j)d=std::max(d,dist(x[j],y[j]));return d;};
        CHECK(far(at(0),place(b,act(b,pose,3,7)).at)<1e-6&&far(at(1),place(b,act(b,personkinds::Pose::Stand,3,7)).at)<.06);
        for(int i=0;i<=n;++i){const auto p=at(double(i)/n);if(!was.empty())most=std::max(most,far(p,was)*60);was=p;for(unsigned j=1;j<Joints;++j)low=std::min(low,p[j][2]);}
        if(most>=3.2||low<=-.06)std::printf("pose %d most %.2f low %.3f\n",int(pose),most,low);
        CHECK(most<3.2&&low>-.06);}
    CHECK(rises(personkinds::Pose::Stand)==0&&rises(personkinds::Pose::Folded)==0);
    // Feet that step while the rest of them stands: they are where the walker has them, and the arms stay as the pose has them.
    {Gait g;g.steps=1;g.foot[0].ankle={-.2,.15,.085};g.foot[1].ankle={.05,-.1,.12};const auto a=place(b,act(b,personkinds::Pose::Folded,3,7,{},0,&g)).at,s=place(b,act(b,personkinds::Pose::Folded,3,7)).at;double feet=0,hands=0;for(int i=0;i<2;++i){double least=9;const V3 want{g.foot[i].ankle[0]*(i?-1:1),g.foot[i].ankle[1],g.foot[i].ankle[2]};for(unsigned j=1;j<Joints;++j)least=std::min(least,dist(a[j],want));feet=std::max(feet,least);}for(unsigned j=1;j<Joints;++j)if(s[j][2]>1.1)hands=std::max(hands,std::hypot(a[j][0]-s[j][0],a[j][1]-s[j][1]));CHECK(feet<.03&&hands<.12);}
    // Enemies are near: lower by a good deal, the hands on top of the head, the face as it looked; with BTs a hand before the mouth, also of somebody who sits. The feet stay on the ground, and on the way they go on walking.
    for(const P pose:{P::Stand,P::Folded,P::Cheer,P::Sit,P::Kneel})for(const bool quiet:{false,true}){
        Gait g;g.up=0;const bool low=rises(pose)>0;const auto was=place(b,act(b,pose,3,7,{},0,&g));g.duck=1;g.quiet=quiet;const auto is=place(b,act(b,pose,3,7,{},0,&g));const V3 head=is.at[Head];
        CHECK(low?head[2]<was.at[Head][2]+.01:head[2]<was.at[Head][2]-.25&&head[2]>.95);CHECK(is.at[RToe][2]>-.02&&is.at[LToe][2]>-.02&&is.at[RFoot][2]<.25&&is.at[LFoot][2]<.25&&is.axes[Head][1][2]>.93);
        const V3 mouth{head[0],head[1]+.11,head[2]+.01};const auto middle=[&](unsigned wrist,unsigned finger){V3 m{};for(size_t i=0;i<3;++i)m[i]=(is.at[wrist][i]+is.at[finger][i])/2;return m;};
        if(quiet)CHECK(dist(middle(RHand,16),mouth)<.07&&is.at[LHand][2]<head[2]-.25);else for(const auto& m:{middle(RHand,16),middle(LHand,45)})CHECK(m[2]>head[2]+.1&&std::hypot(m[0]-head[0],m[1]-head[1])<.16);}
    {Gait g;g.go=1;g.speed=1.2;g.foot[0].ankle={-.1,.25,.085};g.foot[1].ankle={.1,-.3,.12};const auto was=place(b,act(b,P::Stand,3,7,{},0,&g)).at;g.duck=1;const auto is=place(b,act(b,P::Stand,3,7,{},0,&g)).at;
     CHECK(is[Head][2]<was[Head][2]-.2&&dist(is[RFoot],was[RFoot])<.03&&dist(is[LFoot],was[LFoot])<.03&&is[RHand][2]<1.1);
     const auto step=[&](double d){g.duck=d;return place(b,act(b,P::Stand,3,7,{},0,&g)).at;};double most=0;auto last=step(0);for(int i=1;i<=27;++i){const auto at=step(i/27.);for(unsigned j=1;j<Joints;++j)most=std::max(most,dist(at[j],last[j])*60);last=at;}CHECK(most<4);}
    CHECK(personkinds::brave("person:demens",true)&&personkinds::brave("person:guard",false)&&!personkinds::brave("person:guard",true)&&!personkinds::brave("person:porter",false)&&personkinds::brave("person:sam_mule",false)&&!personkinds::brave("person:sam_wear",false));
    if(failures)return 1;
    std::puts("PASS: how people of a job stand, sit and gesture");return 0;}
