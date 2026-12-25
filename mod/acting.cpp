#include "acting.h"
#include <algorithm>
#include <cmath>
namespace mod::acting {
namespace {
constexpr double Pi=3.14159265358979323846,Deg=Pi/180;
// The joints this has an own idea about (the order every human body of the game shares, by the names JNT_C_B_001_Hips and so on).
enum J : unsigned { Root=0,Hips=1,Spine0=2,Chest=5,Neck0=29,Neck1=30,Head=31 };
struct Side { unsigned clavicle,arm,fore,hand,thigh,shin,foot,toe,thumb,index,middle,sub,ring,pinky;double out; };   // out: +1 on the right
constexpr Side Sides[2]={{6,7,8,9,61,62,63,64,10,13,16,19,20,23,1},{35,36,37,38,66,67,68,69,39,42,45,48,49,52,-1}};
constexpr int Parents[Joints]={-1,0,1,2,3,4,5,6,7,8,9,10,11,9,13,14,9,16,17,9,19,20,21,19,23,24,9,9,9,5,29,30,31,31,31,5,35,36,37,38,39,40,38,42,43,38,45,46,38,48,49,50,48,52,53,38,38,38,5,5,5,1,61,62,63,63,1,66,67,68,68,1,1,1,0,0,0};
V3 operator+(const V3& a,const V3& b){return {a[0]+b[0],a[1]+b[1],a[2]+b[2]};}
V3 operator-(const V3& a,const V3& b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
V3 operator*(const V3& a,double k){return {a[0]*k,a[1]*k,a[2]*k};}
double dot(const V3& a,const V3& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
V3 cross(const V3& a,const V3& b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
double len(const V3& a){return std::sqrt(dot(a,a));}
V3 unit(const V3& a,const V3& other={0,0,1}){const double l=len(a);return l>1e-9?a*(1/l):other;}
V3 across(const V3& a,const V3& n){return unit(a-n*dot(a,n),std::fabs(n[2])<.9?unit(cross(n,{0,0,1})):V3{1,0,0});}   // what of a is square to n
using Axes=std::array<V3,3>;                                                          // a joint's own x, y and z in the body's axes
V3 on(const Axes& r,const V3& v){return r[0]*v[0]+r[1]*v[1]+r[2]*v[2];}
Axes turned(const Axes& r,const V3& n,double a){const double c=std::cos(a),s=std::sin(a);Axes o;for(size_t i=0;i<3;++i)o[i]=r[i]*c+cross(n,r[i])*s+n*(dot(n,r[i])*(1-c));return o;}
// The frame of a bone that goes along b and folds towards f: on the right along its own y, folding to its z; on the left all of it the other way round.
Axes limb(const V3& b,const V3& fold,double out){const V3 y=unit(b),f=across(fold,y),x=cross(y,f);return {x,y*out,f*out};}
Axes handOf(const V3& fingers,const V3& palm,double out){
#ifdef MUTANT_ACTING_TWO_RIGHT_HANDS
    out=1;
#endif
    const V3 d=unit(fingers),p=across(palm,d),x=p*-out,y=d*out;return {x,y,cross(x,y)};}
constexpr Axes Upright{V3{-1,0,0},V3{0,0,1},V3{0,1,0}};                                // hips, spine, neck and head: x to the left, y up, z ahead
Quat quat(const Axes& r){
    // r[c][k]: the k-th part of axis c, so the matrix's column c.
    const double m00=r[0][0],m11=r[1][1],m22=r[2][2],t=m00+m11+m22;double x,y,z,w;
    if(t>0){const double s=std::sqrt(t+1)*2;w=s/4;x=(r[1][2]-r[2][1])/s;y=(r[2][0]-r[0][2])/s;z=(r[0][1]-r[1][0])/s;}
    else if(m00>m11&&m00>m22){const double s=std::sqrt(1+m00-m11-m22)*2;w=(r[1][2]-r[2][1])/s;x=s/4;y=(r[1][0]+r[0][1])/s;z=(r[2][0]+r[0][2])/s;}
    else if(m11>m22){const double s=std::sqrt(1+m11-m00-m22)*2;w=(r[2][0]-r[0][2])/s;x=(r[1][0]+r[0][1])/s;y=s/4;z=(r[2][1]+r[1][2])/s;}
    else{const double s=std::sqrt(1+m22-m00-m11)*2;w=(r[0][1]-r[1][0])/s;x=(r[2][0]+r[0][2])/s;y=(r[2][1]+r[1][2])/s;z=s/4;}
    const double n=std::sqrt(x*x+y*y+z*z+w*w);return {float(x/n),float(y/n),float(z/n),float(w/n)};}
Axes axes(const Quat& q){const double x=q[0],y=q[1],z=q[2],w=q[3];return {V3{1-2*(y*y+z*z),2*(x*y+w*z),2*(x*z-w*y)},V3{2*(x*y-w*z),1-2*(x*x+z*z),2*(y*z+w*x)},V3{2*(x*z+w*y),2*(y*z-w*x),1-2*(x*x+y*y)}};}
Axes within(const Axes& parent,const Axes& r){Axes o;for(size_t c=0;c<3;++c)o[c]={dot(parent[0],r[c]),dot(parent[1],r[c]),dot(parent[2],r[c])};return o;}
Axes both(const Axes& parent,const Axes& r){Axes o;for(size_t c=0;c<3;++c)o[c]=on(parent,r[c]);return o;}
// Two bones from a to where the end is wanted, the joint between them towards `pole`: the ways they go, and to which side the second folds.
struct Two { V3 first,second,fold; };
Two reach(const V3& a,const V3& end,double l1,double l2,const V3& pole){
    const V3 d=end-a,u=unit(d,{0,0,-1});const double far=std::clamp(len(d),std::fabs(l1-l2)+.01,(l1+l2)*.9995),along=(l1*l1-l2*l2+far*far)/(2*far),off=std::sqrt(std::max(0.,l1*l1-along*along));
    const V3 n=across(pole,u),mid=u*along+n*off;Two t;t.first=unit(mid);t.second=unit(u*far-mid);t.fold=across(n*-1,t.first);return t;}
// ---- What a pose asks for. To the side is outwards, the same for both arms and both legs.
struct ArmAt { V3 wrist{.09,.05,-.505},elbow{.45,-1,0},fingers{.02,.22,-1},palm{-1,.1,0};double curl=22,index=22,head=0;V3 headAt{},headFingers{0,0,-1},headPalm{0,-1,0}; };   // from the shoulder's joint, in the axes of the chest; curl: each joint of a finger, degrees; head: 1 it is at headAt instead, in the head's own axes (outwards, up, ahead), wherever that is
struct LegAt { V3 ankle{.105,0,.085};V3 knee{.18,1,0};double toe=9,heel=0;bool free=false;double loose=0; };                          // on the ground, in the body's axes; toe: turned outwards; heel: raised, degrees; free: it hangs in the air, sole down as it is; loose: the hips need not come down so far for it to be reached, metres
struct Ask { double hipsUp=0,hipsAhead=0,hipsSide=0;double lean=2,side=0,twist=0,back=0;double nod=0;double shrug=0;ArmAt arm[2];LegAt leg[2];bool lies=false;double soft=0,bounce=0,raised=0; };   // hipsUp: over the ground, 0 as the legs let them; lean: of the hips ahead; back: of the spine over the hips; degrees; raised: how far from there, where hipsUp has them, to standing; soft: so much lower than straight legs would let them; bounce: up and down with every step
double wave(double s,double period,double phase=0){return std::sin(2*Pi*(s/period+phase));}
double ease(double x){x=std::clamp(x,0.,1.);return x*x*(3-2*x);}
double now(double s,double every,double lasts,double phase){const double x=std::fmod(s/every+phase,1.)*every;return x<lasts?ease(std::min(x/.6,1.))*ease(std::min((lasts-x)/.6,1.)):0;}   // for a while, and then not for a while
Ask ask(personkinds::Pose p,double s,double seed,double talks){
    using P=personkinds::Pose;Ask a;auto arms=[&](const ArmAt& x){a.arm[0]=a.arm[1]=x;};const ArmAt hangs;
    // Whoever stands shifts their weight now and then and never stands like a post.
    const double shift=wave(s,11.3,seed)*.6+wave(s,17.9,seed*3)*.4;a.hipsSide=.018*shift;a.side=-1.2*shift;a.twist=1.5*wave(s,13.7,seed*5);
    a.leg[0].ankle[1]=.03;a.leg[1].ankle[1]=-.03;a.leg[1].toe=14;
    switch(p){
        case P::Stand:a.arm[1].wrist[1]+=.02;a.arm[1].curl=28;break;
        case P::Hips:{ArmAt h;h.wrist={.075,-.01,-.33};h.elbow={1,-.35,.05};h.fingers={-.55,.55,-.62};h.palm={-.6,-.2,-.75};h.curl=16;h.index=10;arms(h);a.back=-2;a.leg[0].ankle[0]=a.leg[1].ankle[0]=.15;break;}
        case P::Folded:{ArmAt r;r.wrist={-.20,.215,-.235};r.elbow={.75,.1,-.65};r.fingers={-1,.0,.18};r.palm={-.1,-1,-.1};r.curl=14;r.index=12;a.arm[0]=r;ArmAt l;l.wrist={-.215,.175,-.262};l.elbow={.75,.0,-.65};l.fingers={-1,-.18,.12};l.palm={.0,-1,-.3};l.curl=20;l.index=20;a.arm[1]=l;a.back=-3;break;}
        case P::Ease:{ArmAt h;h.wrist={-.13,-.17,-.40};h.elbow={.8,-.75,0};h.fingers={-.75,-.05,-.55};h.palm={-.1,-1,.1};h.curl=30;h.index=30;a.arm[0]=h;h.wrist={-.15,-.20,-.385};a.arm[1]=h;a.back=-3;a.leg[0].ankle[0]=a.leg[1].ankle[0]=.17;break;}
        case P::Wave:{const double w=wave(s,.95,seed);ArmAt h;h.wrist={.19+.055*w,.16,.27};h.elbow={.9,-.15,-.8};h.fingers={.22*w,.05,1};h.palm={0,1,.1};h.curl=6;h.index=4;a.arm[0]=h;a.side+=1.5;break;}
        case P::Point:{ArmAt h;h.wrist={-.03,.505,-.03+.008*wave(s,3.1,seed)};h.elbow={.5,-.1,-1};h.fingers={-.02,1,0};h.palm={-.8,0,-.6};h.curl=68;h.index=3;a.arm[0]=h;a.twist-=10;break;}
        case P::Think:{ArmAt h;h.wrist={-.125,.215,.005};h.elbow={.25,.35,-1};h.fingers={-.32,-.45,.80};h.palm={-.2,-.95,-.35};h.curl=48;h.index=18;a.arm[0]=h;ArmAt l;l.wrist={-.21,.205,-.285};l.elbow={.8,.0,-.6};l.fingers={-1,.05,.1};l.palm={0,-.9,.45};l.curl=24;a.arm[1]=l;a.nod=6;break;}
        case P::Salute:{ArmAt h;h.wrist={.075,.135,.165};h.elbow={1,.2,-.35};h.fingers={-.86,.02,.50};h.palm={-.25,.25,-.95};h.curl=4;h.index=3;a.arm[0]=h;a.hipsSide=a.side=0;a.back=-3;a.leg[0].ankle={.06,0,.085};a.leg[1].ankle={.06,0,.085};a.leg[1].toe=a.leg[0].toe=14;break;}
        case P::Lean:{ArmAt r;r.wrist={-.20,.215,-.245};r.elbow={.75,.1,-.65};r.fingers={-1,.0,.18};r.palm={-.1,-1,-.1};r.curl=14;r.index=12;a.arm[0]=r;ArmAt l;l.wrist={-.215,.175,-.272};l.elbow={.75,.0,-.65};l.fingers={-1,-.18,.12};l.palm={.0,-1,-.3};l.curl=20;l.index=20;a.arm[1]=l;
            a.hipsAhead=-.10;a.lean=-8;a.back=4;a.hipsSide=a.side=0;a.leg[0].ankle={.03,.30,.085};a.leg[1].ankle={.10,.19,.085};a.leg[0].toe=4;a.leg[0].heel=0;break;}
        case P::Sit:{a.hipsUp=.53;a.hipsAhead=-.05;a.lean=8;a.back=6;a.hipsSide=0;for(auto& l:a.leg){l.ankle={.13,.40,.085};l.knee={.12,1,.5};}a.leg[1].ankle[1]=.33;ArmAt h;h.wrist={-.015,.31,-.375};h.elbow={.9,-.6,0};h.fingers={-.15,.85,-.5};h.palm={-.15,-.4,-.9};h.curl=14;arms(h);break;}
        case P::Ground:{a.hipsUp=.13;a.hipsAhead=-.22;a.lean=-8;a.back=26;a.hipsSide=0;for(auto& l:a.leg){l.ankle={.16,.36,.085};l.knee={.55,.2,1};}ArmAt h;h.wrist={-.02,.455,-.175};h.elbow={1,-.2,-.35};h.fingers={-.2,.65,-.8};h.palm={-.25,-.65,-.7};h.curl=26;arms(h);a.arm[1].wrist={-.06,.45,-.19};break;}
        case P::Kneel:{a.hipsUp=.575;a.lean=4;a.back=5;a.hipsSide=0;a.leg[0].ankle={.10,-.40,.165};a.leg[0].knee={.05,1,-.6};a.leg[0].heel=60;a.leg[1].ankle={.12,.36,.085};a.leg[1].knee={.1,1,.6};ArmAt l;l.wrist={.0,.40,-.29};l.elbow={.8,-.6,0};l.fingers={-.2,.75,-.6};l.palm={-.2,-.5,-.85};a.arm[1]=l;break;}
        case P::Lie:{a.lies=true;a.hipsUp=.125;a.lean=0;a.back=0;a.hipsSide=a.side=a.twist=0;ArmAt h;h.wrist={.17,.06,-.47};h.elbow={1,.0,-.1};h.fingers={.08,.05,-1};h.palm={-.35,-.9,0};h.curl=26;a.arm[0]=h;ArmAt l;l.wrist={-.20,.20,-.33};l.elbow={1,.05,-.25};l.fingers={-.9,-.1,-.35};l.palm={0,-1,0};l.curl=16;a.arm[1]=l;break;}
        case P::Cheer:{const double b=std::fabs(wave(s,1.0,seed*.5));for(int i=0;i<2;++i){ArmAt h;h.wrist={.12+.05*wave(s,1.0,seed+i*.5),.10,.36+.07*b};h.elbow={1,.0,-.3};h.fingers={.12,0,1};h.palm={0,1,0};h.curl=62;h.index=62;a.arm[i]=h;}a.hipsUp=-.045*(1-b);a.back=-5;a.nod=-8;break;}
        case P::Dance:{const double b=wave(s,1.04,seed),d=wave(s,.52,seed*.5+.25);a.hipsSide=.05*b;a.side=-5*b;a.twist=9*b;a.hipsUp=-.035-.018*d;for(int i=0;i<2;++i){const double o=i?-1:1;ArmAt h;h.wrist={.05+.03*o*b,.27+.05*d,-.17+.10*o*b};h.elbow={.9,-.6,-.3};h.fingers={-.1,1,.25};h.palm={-1,0,.1};h.curl=58;h.index=58;a.arm[i]=h;}a.nod=5*d;break;}
        case P::Astride:{a.hipsUp=.86;a.hipsAhead=0;a.lean=10;a.back=8;a.hipsSide=0;for(auto& l:a.leg){l.ankle={.27,.10,.42};l.knee={.55,1,.35};l.toe=12;}ArmAt h;h.wrist={-.03,.40,-.36};h.elbow={1,-.5,-.2};h.fingers={-.25,1,-.15};h.palm={-.75,.1,-.5};h.curl=30;arms(h);break;}
    }
    // They speak with a hand, now and then with the other one too.
    if(talks>0&&(p==P::Stand||p==P::Sit||p==P::Hips||p==P::Ease))for(int i=0;i<2;++i){
        const double k=talks*now(s,i?6.7:4.3,i?2.6:3.0,seed+i*.37);if(k<=0)continue;auto& h=a.arm[i];ArmAt g;g.wrist={.03+.04*wave(s,1.7,i*.3),.30,-.27+.045*wave(s,1.25,i*.4)};g.elbow={.7,-.6,-.4};g.fingers={-.25,1,.12};g.palm={-.45,0,.9};g.curl=16;g.index=10;
        for(size_t c=0;c<3;++c){h.wrist[c]+=(g.wrist[c]-h.wrist[c])*k;h.elbow[c]+=(g.elbow[c]-h.elbow[c])*k;h.fingers[c]+=(g.fingers[c]-h.fingers[c])*k;h.palm[c]+=(g.palm[c]-h.palm[c])*k;}h.curl+=(g.curl-h.curl)*k;h.index+=(g.index-h.index)*k;}
#ifdef MUTANT_ACTING_STIFF
    a.hipsSide=a.side=a.twist=0;return a;
#endif
    if(p!=P::Lie){a.back+=.5*wave(s,4.1,seed*7);a.shrug=.45*wave(s,4.1,seed*7+.08);a.nod+=1.1*wave(s,8.9,seed*2);}else a.back+=.6*wave(s,5.2,seed);
    return a;}
}
// ---- On the way: the arms against the legs, the hips over the foot that stands, the back a little ahead.
namespace {
template<class T> T mix(const T& a,const T& b,double k){return a+(b-a)*k;}
void mixed(ArmAt& a,const ArmAt& b,double k){a.wrist=mix(a.wrist,b.wrist,k);a.elbow=mix(a.elbow,b.elbow,k);a.fingers=mix(a.fingers,b.fingers,k);a.palm=mix(a.palm,b.palm,k);a.curl=mix(a.curl,b.curl,k);a.index=mix(a.index,b.index,k);if(b.head>0){a.headAt=b.headAt;a.headFingers=b.headFingers;a.headPalm=b.headPalm;}a.head=mix(a.head,b.head,k);}
void onTheWay(Ask& a,const Gait& g,double tall,bool speaks){
    const double k=std::clamp(g.go,0.,1.),v=std::max(0.,g.speed),run=ease((v-1.7)/1.4),walk=std::min(1.,v/1.2),p=2*Pi*g.phase,feet=std::max(k,std::clamp(g.steps,0.,1.));
    if(feet>0)for(int i=0;i<2;++i){auto& l=a.leg[i];l.ankle=mix(l.ankle,g.foot[i].ankle*(1/tall),feet);l.toe=mix(l.toe,g.foot[i].toe,feet);l.heel=mix(l.heel,g.foot[i].heel,feet);l.knee=mix(l.knee,V3{.06,1,.15},feet);l.loose=g.foot[i].air>=0?.22*k*std::pow(std::sin(Pi*std::min(1.,g.foot[i].air)),2):0;}
    if(k<=0)return;
    const double fore=std::cos(p);                                                     // the right foot is ahead at 0
    a.lean=mix(a.lean,2+2.2*walk+7*run,k);a.back=mix(a.back,-1+3*run,k);a.nod=mix(a.nod,0.,k);a.side=mix(a.side,1.6*walk*std::sin(p),k);a.twist=mix(a.twist,(6*walk+5*run)*fore,k);
    a.hipsSide=mix(a.hipsSide,.020*walk*std::sin(p)*(1-.5*run),k);a.hipsAhead=mix(a.hipsAhead,0.,k);a.soft=k*((.044+.048*(.5+.5*std::cos(2*(p-2*Pi*.04))))*walk*(1-run)+.092*run);   // lowest as a foot comes down, highest over the one that stands
    if(a.hipsUp<=0)a.hipsUp*=1-k;
    a.bounce=k*run*(-.020+.032*std::cos(2*(p-2*Pi*.43)));
    for(int i=0;i<2;++i){const double s=(i?1:-1)*std::cos(p-.35),big=.17*walk+.05*std::min(v,2.2);    // s: 1 this arm is ahead
        ArmAt h;h.wrist={.085,.045+big*s,-.505+.040*std::fabs(s)+.025*walk*std::max(0.,s)};h.elbow={.4,-1,0};h.fingers={-.03,.25+.35*std::max(0.,s),-1};h.palm={-1,.05,0};h.curl=26;h.index=22;
        ArmAt q;q.wrist={.015-.05*std::max(0.,s),.235+.17*s,-.275+.115*s};q.elbow={.45,-1,-.45};q.fingers={-.15,1,.12+.35*s};q.palm={-1,.05,0};q.curl=62;q.index=55;
        mixed(h,q,run);if(!(speaks&&i==0))mixed(a.arm[i],h,k);}}
// ---- Enemies are near: low on bent knees, the arms over the head; with BTs around them a hand over the mouth. Whoever sits or kneels does it there. On the way their arms help them run.
void ducked(Ask& a,const Gait& g,bool stands){
    const double d=ease(g.duck),go=std::clamp(g.go,0.,1.),still=1-go;
#ifdef MUTANT_ACTING_STANDS_TALL
    return;
#endif
    if(stands){a.lean=mix(a.lean,26.,d);a.back=mix(a.back,g.quiet?16.:27.,d);a.side*=1-d;a.hipsSide*=1-.6*d;a.hipsAhead=mix(a.hipsAhead,-.10,d*still);a.soft+=(g.quiet?.24:.30)*d*(1-.35*go);
        for(auto& l:a.leg)l.ankle[0]=mix(l.ankle[0],.145,d*still);
        a.leg[1].ankle[1]=mix(a.leg[1].ankle[1],.13,d*still);a.leg[0].ankle[1]=mix(a.leg[0].ankle[1],-.12,d*still);a.leg[0].heel=mix(a.leg[0].heel,14.,d*still);}
    else a.back+=12*d;
    a.nod=mix(a.nod,g.quiet?0.:8.,d);
    if(g.quiet){ArmAt h;h.elbow={.35,.25,-1};h.curl=14;h.index=10;h.wrist={-.10,.21,.10};h.fingers={-.9,-.1,.35};h.palm={0,-1,0};h.head=1;h.headAt={.088,.0,.124};h.headFingers={-.93,.33,-.12};h.headPalm={0,.05,-1};mixed(a.arm[0],h,d);
        ArmAt l;l.wrist={.03,.27,-.36};l.elbow={.8,-.6,0};l.fingers={-.1,.7,-.6};l.palm={-.5,-.2,-.8};l.curl=24;mixed(a.arm[1],l,d*still);return;}
    for(int i=0;i<2;++i){ArmAt h;h.wrist={-.10,.04,.30};h.elbow={.75,.8,.1};h.fingers={-.5,-.7,.2};h.palm={-.2,-.3,-.9};h.curl=22;h.index=18;h.head=1;h.headAt={.115,.175+.02*i,.065};h.headFingers={-.55,.22,-.8};h.headPalm={-.25,-.95,-.1};mixed(a.arm[i],h,d*still);}}
// ---- From a seat, the ground or a knee to their feet: a little ahead first, as one gets up.
void gotUp(Ask& a,const Ask& b,double u){
    const double k=ease(u),over=std::sin(Pi*u);a.raised=k;
    a.lean=mix(a.lean,b.lean,k)+(a.hipsUp>0?30*over:0);a.back=mix(a.back,b.back,k);a.nod=mix(a.nod,b.nod,k)-(a.hipsUp>0?12*over:0);a.side=mix(a.side,b.side,k);a.twist=mix(a.twist,b.twist,k);a.shrug=mix(a.shrug,b.shrug,k);a.hipsSide=mix(a.hipsSide,b.hipsSide,k);a.hipsAhead=mix(a.hipsAhead,b.hipsAhead,k);
    for(int i=0;i<2;++i){mixed(a.arm[i],b.arm[i],k);auto& l=a.leg[i];const auto& m=b.leg[i];l.ankle=mix(l.ankle,m.ankle,k);l.knee=mix(l.knee,m.knee,k);l.toe=mix(l.toe,m.toe,k);l.heel=mix(l.heel,m.heel,k);}}
}
double rises(personkinds::Pose p){using P=personkinds::Pose;return p==P::Sit?1:p==P::Ground?1.5:p==P::Kneel?1:p==P::Lie?2.8:p==P::Lean?.6:0;}
int parentOf(unsigned j){return j<Joints?Parents[j]:-1;}
Bones standard(){
    Bones b;b.t.assign(Joints,{0,0,0});b.ok=true;auto& t=b.t;t[Hips]={0,0,1};t[2]={0,.03,0};t[3]=t[4]=t[5]={0,.07,0};t[Neck0]={0,.215,0};t[Neck1]={0,.06,0};t[Head]={0,.085,0};
    for(auto& s:Sides){const double o=s.out;t[s.clavicle]={-.02*o,.2,.06};t[s.arm]={-.04*o,.185*o,0};t[s.fore]={0,.28*o,0};t[s.hand]={0,.242*o,0};t[s.thigh]={-.089*o,-.08,0};t[s.shin]={0,.44*o,0};t[s.foot]={0,.39*o,0};t[s.toe]={0,.14*o,0};
        t[s.thumb]={-.007*o,.02*o,.0225*o};t[s.index]={.003*o,.086*o,.0225*o};t[s.middle]={.008*o,.093*o,-.0045*o};t[s.sub]={.0035*o,.012*o,-.004*o};t[s.ring]={.002*o,.075*o,-.017*o};t[s.pinky]={-.004*o,.062*o,-.0375*o};
        for(unsigned f:{s.thumb,s.index,s.middle,s.ring,s.pinky}){t[f+1]={0,.043*o,0};t[f+2]={0,.024*o,0};}}
    return b;}
Bones bones(const charfit::Frame& f){
    Bones b=standard();if(f.size()!=Joints){b.ok=false;return b;}
    for(unsigned j=2;j<Joints;++j){V3 v{f[j].t[0],f[j].t[1],f[j].t[2]};bool good=true;for(double c:v)good&=std::isfinite(c)&&std::fabs(c)<1.5;if(good&&(len(b.t[j])<.02||(len(v)>.4*len(b.t[j])&&len(v)<2.5*len(b.t[j]))))b.t[j]=v;}   // one that is nowhere near a grown body's is not believed
    b.height=(len(b.t[Sides[0].shin])+len(b.t[Sides[0].foot]))/.83;return b;}
Act act(const Bones& b,personkinds::Pose pose,double seconds,uint32_t seed,const Look& look,double talks,const Gait* gait){
    using P=personkinds::Pose;double risen=gait&&rises(pose)>0?std::clamp(gait->up,0.,1.):0;
    if(pose==P::Lie&&risen>0){   // first to sit up, then to their feet
        constexpr double Sat=.45;Gait g=*gait;g.up=std::max(0.,(risen-Sat)/(1-Sat));const auto sits=act(b,P::Ground,seconds,seed,look,talks,&g);if(risen>=Sat)return sits;
        auto lies=act(b,P::Lie,seconds,seed,look,talks);const double k=ease(risen/Sat);for(size_t i=0;i<3;++i)lies.hips[i]=float(lies.hips[i]+(sits.hips[i]-lies.hips[i])*k);
        for(unsigned j=1;j<Joints;++j){double d=0,n=0;for(size_t c=0;c<4;++c)d+=double(lies.q[j][c])*sits.q[j][c];for(size_t c=0;c<4;++c){lies.q[j][c]=float(lies.q[j][c]*(1-k)+(d<0?-1:1)*sits.q[j][c]*k);n+=double(lies.q[j][c])*lies.q[j][c];}for(float& c:lies.q[j])c=float(c/std::sqrt(std::max(n,1e-9)));}
        return lies;}
    const double own=double((seed*2654435761u)>>8&0xffff)/65536.;Ask a=ask(pose,std::isfinite(seconds)?std::fmod(seconds,36000.):0,own,std::clamp(talks,0.,1.));const double k=b.height;
    if(risen>0)gotUp(a,ask(P::Stand,std::isfinite(seconds)?std::fmod(seconds,36000.):0,own,std::clamp(talks,0.,1.)),risen);
    if(gait&&!a.lies)onTheWay(a,*gait,k,talks>.3);
    if(gait&&gait->duck>0&&!a.lies)ducked(a,*gait,rises(pose)<=0||pose==P::Lean||risen>=1);
    std::vector<Axes> r(Joints,Upright);std::vector<V3> at(Joints,V3{0,0,0});std::vector<char> has(Joints,0);std::vector<Quat> q(Joints,Quat{0,0,0,1});
    const auto put=[&](unsigned j,const Axes& x){r[j]=x;has[j]=1;const int p=Parents[j];at[j]=p==int(Root)&&j==Hips?at[j]:at[size_t(p)]+on(r[size_t(p)],b.t[j]);};
    r[Root]={V3{1,0,0},V3{0,1,0},V3{0,0,1}};has[Root]=1;
    // The hips: as high as the legs let them stand, or where the pose wants them.
    double low=1e9,most=0;for(int i=0;i<2;++i){const auto& s=Sides[i];const double leg=len(b.t[s.shin])+len(b.t[s.foot]);V3 foot=a.leg[i].ankle;for(double& c:foot)c*=k;foot[0]*=s.out;
        const double x=foot[0]-(-b.t[s.thigh][0]+a.hipsSide*k),y=foot[1]-a.hipsAhead*k,l=leg*.992;low=std::min(low,foot[2]+std::sqrt(std::max(.04,l*l-x*x-y*y))-b.t[s.thigh][1]+a.leg[i].loose*k);most=.085*k+l-b.t[s.thigh][1];}
    if(a.soft>0){const double top=most-a.soft*k,d=low-top,r0=std::min(.03,.6*a.soft)*k;low=top-.5*(std::sqrt(d*d+r0*r0)-d);}   // never on straight legs while they walk: what goes up and down is a hand's breadth less, and has no corners
    at[Hips]={a.hipsSide*k,a.hipsAhead*k,(a.hipsUp>0?a.hipsUp*k+(low-a.hipsUp*k)*a.raised:low+a.hipsUp*k)+a.bounce*k};
    const V3 right{1,0,0},ahead{0,1,0},up{0,0,1};
    Axes h=Upright;h=turned(h,right,-a.lean*Deg);h=turned(h,ahead,a.side*.5*Deg);h=turned(h,up,-a.twist*.4*Deg);if(a.lies)h=turned(h,right,90*Deg);
    put(Hips,h);
    // The back bends over four joints; whoever looks aside turns a little with it.
    const double turnBack=-look.yaw*.22-a.twist*.6*Deg;
    for(unsigned j=Spine0;j<=Chest;++j){Axes x=r[j-1];x=turned(x,x[0],(a.back-a.lean*(a.lies?0:.7))*Deg/4);x=turned(x,x[1],turnBack/4);x=turned(x,x[2],a.side*.6*Deg/4);put(j,x);}
    const Axes chest=r[Chest];const V3 out=chest[0]*-1,fore=chest[2],high=chest[1];
    // Neck and head: the neck goes ahead, the head sits level on it, both turn to where the eyes go.
    {Axes x=turned(chest,chest[0],(a.lies?-6:15)*Deg);x=turned(x,x[1],-look.yaw*.18);x=turned(x,x[0],-look.pitch*.15);put(Neck0,x);
     x=turned(x,x[0],(a.lies?2:7)*Deg);x=turned(x,x[1],-look.yaw*.2);x=turned(x,x[0],-look.pitch*.2);put(Neck1,x);
     // Wherever the back leans, the face looks where it should: from the body's own upright, not from the chest.
     Axes f=a.lies?both(turned({V3{1,0,0},V3{0,1,0},V3{0,0,1}},right,90*Deg),Upright):Upright;const V3 n=f[1];f=turned(f,n,-look.yaw-a.twist*.5*Deg);f=turned(f,f[0],-look.pitch+(12+a.nod)*Deg);put(Head,f);}
    for(int i=0;i<2;++i){
        const auto& s=Sides[i];const double o=s.out;const auto& m=a.arm[i];
        const auto in=[&](const V3& v){return out*(v[0]*o)+fore*v[1]+high*v[2];};                  // of the chest, outwards on both sides
        put(s.clavicle,limb(in({1,-.05,.02+a.shrug*Deg*2}),in({.05,1,0}),o));
        const double l1=len(b.t[s.fore]),l2=len(b.t[s.hand]);at[s.arm]=at[s.clavicle]+on(r[s.clavicle],b.t[s.arm]);
        V3 wrist=at[s.arm]+in(m.wrist*((l1+l2)/.522)),fingers=in(m.fingers),palm=in(m.palm);
        if(m.head>0){const auto& f=r[Head];const auto of=[&](const V3& v){return f[0]*(-v[0]*o)+f[1]*v[1]+f[2]*v[2];};
            wrist=mix(wrist,at[Head]+of(m.headAt),m.head);fingers=mix(fingers,of(m.headFingers),m.head);palm=mix(palm,of(m.headPalm),m.head);}
        const Two t=reach(at[s.arm],wrist,l1,l2,in(m.elbow));
        put(s.arm,limb(t.first,t.fold,o));const V3 hinge=cross(t.first,t.fold);Axes f=limb(t.second,cross(hinge,t.second),o);
        const Axes hand=handOf(fingers,palm,o);
        // A hand that is turned takes half of it from the forearm, as ours do.
        {const V3 n=t.second,from=across(f[0],n),to=across(hand[0],n);double w=std::atan2(dot(cross(from,to),n),dot(from,to));f=turned(f,n,std::clamp(w*.5,-80*Deg,80*Deg));}
        put(s.fore,f);put(s.hand,hand);
        // Fingers: each bends about the axis across the hand, towards the palm; the thumb lies beside them.
        const Axes flat{V3{0,0,1},V3{0,1,0},V3{-1,0,0}};auto curl=[&](unsigned j,double first,double rest,double fan){Axes x=turned(flat,{0,0,1},first*Deg);x=turned(x,x[2],fan*Deg);q[j]=quat(x);for(unsigned n=1;n<3;++n)q[j+n]=quat(turned({V3{1,0,0},V3{0,1,0},V3{0,0,1}},{1,0,0},rest*Deg));};
        curl(s.index,m.index*.8,m.index*1.1,-3);curl(s.middle,m.curl*.9,m.curl*1.1,0);curl(s.ring,m.curl,m.curl*1.15,3);curl(s.pinky,m.curl*1.05,m.curl*1.2,6);
        {const V3 y=unit({-.42,.86,.30}),x=across({-.9,-.4,-.17},y);q[s.thumb]=quat({x,y,cross(x,y)});for(unsigned n=1;n<3;++n)q[s.thumb+n]=quat(turned({V3{1,0,0},V3{0,1,0},V3{0,0,1}},{1,0,0},(8+m.curl*.25)*Deg));}
        // The legs, to feet that stay where they stand.
        const auto& g=a.leg[i];V3 foot=g.ankle;for(double& c:foot)c*=k;foot[0]*=o;
#ifdef MUTANT_ACTING_FEET_SLIDE
        foot[0]+=a.hipsSide;
#endif
        const double l3=len(b.t[s.shin]),l4=len(b.t[s.foot]);at[s.thigh]=at[Hips]+on(r[Hips],b.t[s.thigh]);
        if(a.lies){const V3 down=r[Hips][1]*-1;const Two w=reach(at[s.thigh],at[s.thigh]+down*((l3+l4)*.985)+V3{.05*o,0,-.035*k},l3,l4,V3{.25*o,0,1});put(s.thigh,limb(w.first,w.fold,o));const V3 hg=cross(w.first,w.fold);put(s.shin,limb(w.second,cross(hg,w.second),o));
            const V3 toes=unit(V3{.45*o,0,1}*.9+w.second*.5);put(s.foot,limb(toes,w.second,o));put(s.toe,limb(unit(toes+w.second*-.2),w.second,o));continue;}
        const Two w=reach(at[s.thigh],foot,l3,l4,V3{g.knee[0]*o,g.knee[1],g.knee[2]});put(s.thigh,limb(w.first,w.fold,o));const V3 hg=cross(w.first,w.fold);put(s.shin,limb(w.second,cross(hg,w.second),o));
        const V3 way{std::sin(g.toe*Deg)*o,std::cos(g.toe*Deg),0},down{0,0,-1};const double tip=(27+g.heel)*Deg;put(s.foot,limb(way*std::cos(tip)+down*std::sin(tip),down,o));put(s.toe,limb(way,down,o));
    }
    Act v;v.hips={float(at[Hips][0]),float(at[Hips][1]),float(at[Hips][2])};
    for(unsigned j=1;j<Joints;++j)if(has[j])q[j]=quat(within(r[size_t(Parents[j])],r[j]));
    v.q=std::move(q);return v;}
Placed place(const Bones& b,const Act& a){
    Placed p;p.at.assign(Joints,{0,0,0});p.axes.assign(Joints,Axes{V3{1,0,0},V3{0,1,0},V3{0,0,1}});if(a.q.size()!=Joints||b.t.size()!=Joints)return p;
    for(unsigned j=1;j<Joints;++j){const size_t up=size_t(Parents[j]);p.axes[j]=both(p.axes[up],axes(a.q[j]));p.at[j]=j==Hips?V3{a.hips[0],a.hips[1],a.hips[2]}:p.at[up]+on(p.axes[up],b.t[j]);}
    return p;}
Look towards(const V3& eyes,const V3& them){
    const V3 d=them-eyes;const double flat=std::hypot(d[0],d[1]);if(flat<.05)return {};
    Look l;l.yaw=std::atan2(d[0],d[1]);l.pitch=std::atan2(d[2],flat);
#ifndef MUTANT_ACTING_LOOKS_BEHIND
    if(std::fabs(l.yaw)>2.1)return {};                                                  // behind them: they do not turn their head off
#endif
    l.yaw=std::clamp(l.yaw,-YawMost,YawMost);l.pitch=std::clamp(l.pitch,-PitchMost,PitchMost);return l;}
Look follow(const Look& now,const Look& w,double dt){const double k=1-std::exp(-std::clamp(dt,0.,.25)*4.5);return {now.yaw+(w.yaw-now.yaw)*k,now.pitch+(w.pitch-now.pitch)*k};}
}
