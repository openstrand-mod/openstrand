// Retargeting maths for character bodies (charfit.h): the latch, the fit, the pose write.
//
// Fixtures: the rest hips and leg (thigh + shin) ratios against Sam that Stranded Together recorded for each body in its
// own runs (TrollTaylor/stranded-together@781ee2a, docs/real-partner-body.md "Latch, rest pelvis / leg ratio against Sam":
// Fragile 0.957 / 0.990, Fragile suit 0.975 / 0.990, Die-Hardman 1.060 / 1.073, Higgs 1.060 / 1.049, Deadman 0.986 / 0.964,
// Mama 0.995 / 1.022, Amelie 0.975 / 0.991, Heartman 0.619 / 1.049 (seated first frames), and the child body that latches at
// the clamp 0.750 with legs 0.710). Used with permission.
#include "charfit.h"
#include <cmath>
#include <cstdio>
#include "../common/test_support.h"
using namespace mod::charfit;
namespace {
constexpr unsigned J=77;
std::vector<std::string> names(unsigned n=J){std::vector<std::string> v;for(unsigned i=0;i<n;++i)v.push_back("JNT_"+std::to_string(i));return v;}
bool near(float a,float b,float e=1e-4f){return std::fabs(a-b)<=e;}
bool qnear(const Quat& a,const Quat& b){for(size_t i=0;i<4;++i)if(!near(a[i],b[i],1e-5f))return false;return true;}
// A frame whose hips length is `pelvis` and whose four leg joints give each leg `legRatio` of Sam's 0.829 m.
Frame frame(float pelvis,float legRatio,unsigned n=J){
    Frame f(n);
    for(unsigned i=1;i<n;++i)f[i].t={0.f,0.f,0.1f};
    f[1].t={0.f,0.f,pelvis};
    for(unsigned k:{62u,63u,67u,68u})if(k<n)f[k].t={0.f,0.f,legRatio*0.829f/2};
    return f;
}
Latch latched(const Rig& r,const Frame& f,const Params& p=Params{}){Latch l(unsigned(f.size()),r,p);for(unsigned i=0;i<p.latchFrames;++i)l.feed(f);return l;}
struct Body {const char* name;float pelvis,leg;};
const Body bodies[]={{"fragile",.957f,.990f},{"fragile_suit",.975f,.990f},{"diehardman",1.060f,1.073f},{"higgs",1.060f,1.049f},
    {"deadman",.986f,.964f},{"mama",.995f,1.022f},{"amelie",.975f,.991f}};
mod::skeleton::Pose pose(){
    mod::skeleton::Pose p;p.layout=1;p.joints=J;p.hipsJoint=1;p.hips={0.f,0.f,1.f};
    p.set.assign(J,true);p.q.assign(J,Quat{0,0,0,1});
    return p;
}
Quat rot(float deg,int axis=2){double h=deg*3.14159265358979/360;Quat q{0,0,0,float(std::cos(h))};q[size_t(axis)]=float(std::sin(h));return q;}

void rig(){
    auto s=names(),b=names();
    Rig r=makeRig(s,b);
    CHECK(r.map.size()==J&&r.map[5]==5&&r.hips==1&&r.legsMapped()&&r.legs[0]==62&&r.legs[3]==68);
    // a body whose joints come in another order and with extras: matched by name
    std::vector<std::string> o;o.push_back("extra");for(unsigned i=J;i-->0;)o.push_back(s[i]);
    Rig q=makeRig(s,o);
    CHECK(q.map[0]==int(J)&&q.map[1]==int(J)-1&&q.hips==int(J)-1&&q.legs[0]==int(J)-62);
    // a name the body lacks: unmapped; a repeated body name: the first
    auto m=b;m[10]="other";Rig u=makeRig(s,m);CHECK(u.map[10]==-1&&u.map[11]==11);
    auto d=b;d[20]=d[19];Rig e=makeRig(s,d);CHECK(e.map[19]==19);
    // a missing leg joint: no leg check at all
    auto l=b;l[63]="gone";Rig w=makeRig(s,l);CHECK(!w.legsMapped());
    CHECK(makeRig({},{}).map.empty());
}
void latch(){
    Rig r=makeRig(names(),names());
    Params p;
    // ten frames wanted; the last plausible one is kept
    Latch l(J,r,p);
    for(unsigned i=0;i<9;++i){CHECK(l.feed(frame(0.9f,1.f)));CHECK(!l.done());}
    CHECK(!l.feed(frame(0.957f,1.f)));CHECK(l.done()&&l.ok()&&l.good()==10);
    CHECK(near(l.frame()[1].t[2],0.957f));
    CHECK(!l.feed(frame(0.5f,1.f))&&l.good()==10);   // done: no more
    {   // the first frame is not the one used: a seated first frames, then standing
        Frame seat=frame(0.62f,1.049f);Latch k(J,r,p);for(int i=0;i<9;++i)k.feed(seat);k.feed(frame(1.0f,1.049f));
        CHECK(near(computeFit(k.frame(),r,p).pelvisRatio,1.0f));
    }
    // implausible frames are seen and not kept
    Latch bad(J,r,p);
    Frame nan=frame(1,1);nan[5].t[0]=std::nanf("");Frame big=frame(1,1);big[5].t[1]=3.f;Frame q0=frame(1,1);q0[7].q={0,0,0,0};
    Frame sc=frame(1,1);sc[3].s={0,1,1};Frame hl=frame(1.4f,1);Frame hs=frame(0.4f,1);Frame sz=frame(1,1,J-1);
    for(const Frame* f:{&nan,&big,&q0,&sc,&hl,&hs,&sz})bad.feed(*f);
    CHECK(bad.seen()==7&&bad.good()==0&&!bad.ok()&&!bad.done());
    // never plausible: done after latchMaxSeen with nothing
    Params few;few.latchMaxSeen=5;Latch w(J,r,few);for(int i=0;i<5;++i)w.feed(nan);CHECK(w.done()&&!w.ok());
    // character_latch_frames is a parameter
    Params three;three.latchFrames=3;Latch t(J,r,three);t.feed(frame(1,1));t.feed(frame(1,1));CHECK(!t.done());t.feed(frame(1,1));CHECK(t.done());
    Params big2;big2.latchFrames=25;Latch g(J,r,big2);for(int i=0;i<24;++i)g.feed(frame(1,1));CHECK(!g.done());
}
void fit(){
    Rig r=makeRig(names(),names());
    for(const Body& b:bodies){
        Fit f=computeFit(latched(r,frame(b.pelvis,b.leg)).frame(),r);
        CHECK(f.ok&&!f.legUsed&&!f.clamped);
        CHECK(near(f.ratio,b.pelvis,2e-3f));CHECK(near(f.legRatio,b.leg,2e-3f));
    }
    {   // Heartman: seated first frames, hips 0.619; the legs win
        Fit f=computeFit(latched(r,frame(0.619f,1.049f)).frame(),r);
        CHECK(f.ok&&f.legUsed&&near(f.ratio,1.049f,2e-3f)&&near(f.pelvisRatio,0.619f,2e-3f)&&!f.clamped);
    }
    {   // the child body sits at the lower clamp, legs 0.710
        Fit f=computeFit(latched(r,frame(0.70f,0.710f)).frame(),r);
        CHECK(f.clamped&&!f.legUsed&&near(f.ratio,0.75f));
    }
    {   // above the upper clamp
        Fit f=computeFit(latched(r,frame(1.29f,1.30f)).frame(),r);
        CHECK(f.clamped&&near(f.ratio,1.25f));
        Params wide;wide.ratioMax=1.4f;wide.ratioMin=0.5f;
        Fit g=computeFit(latched(r,frame(1.29f,1.30f),wide).frame(),r,wide);CHECK(!g.clamped&&near(g.ratio,1.29f,2e-3f));
    }
    {   // a gap just under the tolerance keeps the hips ratio, just over uses the legs
        Fit under=computeFit(frame(1.0f,1.0f/1.07f),r);CHECK(!under.legUsed&&near(under.ratio,1.0f));
        Fit over=computeFit(frame(1.0f,1.0f/1.09f),r);CHECK(over.legUsed&&near(over.ratio,1.0f/1.09f,2e-3f));
        Params loose;loose.legTolerance=0.2f;CHECK(!computeFit(frame(1.0f,1.0f/1.09f),r,loose).legUsed);
    }
    {   // same skeleton as Sam: no fit; no leg joints: the hips ratio alone
        Fit s=computeFit(frame(0.8f,1),r,Params{},true);CHECK(!s.ok&&near(s.ratio,1.f));
        auto b=names();b[63]="gone";Rig nl=makeRig(names(),b);
        Fit f=computeFit(frame(0.619f,1.049f),nl);CHECK(f.ok&&!f.legUsed&&near(f.ratio,0.75f)&&f.clamped);
        Fit none=computeFit(Frame{},r);CHECK(!none.ok&&near(none.ratio,1.f));
        Params z;z.samPelvisLen=0;CHECK(!computeFit(frame(1,1),r,z).ok);
    }
}
void write(){
    Rig r=makeRig(names(),names());Fit fit;fit.ok=true;fit.ratio=0.9f;Params p;
    Stats st;
    Frame body(J);for(unsigned i=0;i<J;++i){body[i].t={float(i),0.5f,0.25f};body[i].s={1.1f,1.2f,1.3f};body[i].q=rot(10.f*float(i%7),0);}
    const Frame before=body;
    auto ps=pose();for(unsigned i=0;i<J;++i)ps.q[i]=rot(5.f+float(i),2);
    CHECK(apply(ps,r,fit,body.data(),body.size(),st));
    CHECK(st.applied==1&&st.refusedBad==0);
    // the root is not written, nor any scale
    CHECK(body[0].q==before[0].q&&body[0].t==before[0].t);
    bool scales=true;for(unsigned i=0;i<J;++i)scales=scales&&body[i].s==before[i].s;CHECK(scales);
    // rotations are the pose's, other translations are the body's own, the hips translation scaled
    bool rots=true,trans=true;
    for(unsigned i=2;i<J;++i){rots=rots&&qnear(body[i].q,ps.q[i]);trans=trans&&body[i].t==before[i].t;}
    CHECK(rots&&trans&&st.jointsWritten==J-1);
    CHECK(near(body[1].t[0],0.f)&&near(body[1].t[2],0.9f)&&near(body[1].q[2],ps.q[1][2]));
    // a joint the pose does not set keeps the body's value
    {Frame b2=before;auto q=ps;q.set[10]=false;q.set[20]=false;Stats s2;CHECK(apply(q,r,fit,b2.data(),J,s2));
     CHECK(b2[10].q==before[10].q&&b2[20].q==before[20].q&&qnear(b2[11].q,ps.q[11]));}
    // the root set in the pose is still not written; the pose's root mapped onto a body root named otherwise: not written
    {Frame b2=before;auto q=ps;q.set[0]=true;q.q[0]=rot(90,1);Stats s2;apply(q,r,fit,b2.data(),J,s2);CHECK(b2[0].q==before[0].q);}
    {auto b=names();std::swap(b[0],b[5]);Rig sw=makeRig(names(),b);Frame b2=before;Stats s2;apply(ps,sw,fit,b2.data(),J,s2);CHECK(b2[0].q==before[0].q);}
    // hips ratio 1.0 and the hips joint unset still gets its translation
    {Frame b2=before;auto q=ps;q.set[1]=false;Fit one;Stats s2;apply(q,r,one,b2.data(),J,s2);CHECK(near(b2[1].t[2],1.f)&&b2[1].q==before[1].q);}
    // hemisphere: the negated quaternion is the same rotation and lands near the body's value
    {Frame b2=before;auto q=ps;for(unsigned i=0;i<J;++i)for(float& c:q.q[i])c=-c;q.q[3]=rot(5.f+3,2);
     b2[3].q=Quat{0,0,-float(std::sin(0.05)),-float(std::cos(0.05))};   // the other hemisphere
     Stats s2;apply(q,r,fit,b2.data(),J,s2);
     float d=0;for(size_t i=0;i<4;++i)d+=b2[3].q[i]*q.q[3][i];CHECK(near(std::fabs(d),1.f,1e-4f));
     Frame b3=before;b3[4].q=rot(7,2);auto q2=ps;q2.q[4]=rot(7,2);for(float& c:q2.q[4])c=-c;Stats s3;apply(q2,r,fit,b3.data(),J,s3);
     CHECK(near(b3[4].q[3],std::cos(7*3.14159265f/360),1e-4f));}   // not flipped to the far side
    // a pose and a body of other layouts: only the names that match
    {auto b=names();std::reverse(b.begin(),b.end());Rig rev=makeRig(names(),b);Frame b2(J);Stats s2;auto q=ps;q.hips={0,0,2};
     CHECK(apply(q,rev,fit,b2.data(),J,s2));CHECK(qnear(b2[J-1-9].q,ps.q[9])&&near(b2[J-2].t[2],1.8f));}
    // a body shorter than the rig maps: joints past it are skipped
    {Frame b2(10);Stats s2;CHECK(apply(ps,r,fit,b2.data(),10,s2)&&s2.jointsWritten==9);}
    // 8 unmapped joints
    {auto m=names();for(unsigned i=30;i<40;++i)m[i]="x"+std::to_string(i);Rig u=makeRig(names(),m);Frame b2=before;Stats s2;apply(ps,u,fit,b2.data(),J,s2);CHECK(s2.jointsWritten==J-1-10&&b2[35].q==before[35].q);}
}
// The arm spread (a wide body: Deadman's hands inside his chest): each upper arm, and only they, turned out about its own z
// after the pose's rotation, by the same -spread on either side; nothing without a spread or with arms not mapped.
void arms(){
    Rig r=makeRig(names(),names());CHECK(r.arms[0]==7&&r.arms[1]==36);
    {auto b=names();b[36]="gone";Rig one=makeRig(names(),b);CHECK(one.arms[0]==7&&one.arms[1]==-1);}
    auto ps=pose();for(unsigned i=0;i<J;++i)ps.q[i]=rot(5.f+float(i),0);
    Fit plain;Frame a(J);Stats st;CHECK(apply(ps,r,plain,a.data(),J,st));
    Fit wide;wide.armSpreadDeg=14.f;Frame b(J);CHECK(apply(ps,r,wide,b.data(),J,st));
    // q * (turn about z by -14 degrees): the turn happens in the arm's own frame
    auto mulq=[](const Quat& x,const Quat& y){return Quat{x[3]*y[0]+x[0]*y[3]+x[1]*y[2]-x[2]*y[1],x[3]*y[1]-x[0]*y[2]+x[1]*y[3]+x[2]*y[0],
        x[3]*y[2]+x[0]*y[1]-x[1]*y[0]+x[2]*y[3],x[3]*y[3]-x[0]*y[0]-x[1]*y[1]-x[2]*y[2]};};
    CHECK(qnear(b[7].q,mulq(a[7].q,rot(-14.f,2)))&&qnear(b[36].q,mulq(a[36].q,rot(-14.f,2))));
    bool rest=true;for(unsigned i=1;i<J;++i)if(i!=7&&i!=36)rest=rest&&qnear(a[i].q,b[i].q);CHECK(rest);
    // a bone along +y (the right arm's) leans to +x, one along -y (the left arm's) to -x: outward either way
    {const Quat t=rot(-14.f,2);auto turn=[&](float y){Quat v{0,y,0,0},c{-t[0],-t[1],-t[2],t[3]};return mulq(mulq(t,v),c);};
     auto rgt=turn(1.f),lft=turn(-1.f);CHECK(rgt[0]>0.2f&&lft[0]<-0.2f&&near(rgt[0],-lft[0]));}
    {Fit bad;bad.armSpreadDeg=NAN;Frame c(J);CHECK(apply(ps,r,bad,c.data(),J,st)&&qnear(c[7].q,a[7].q));}
}
void refuse(){
    Rig r=makeRig(names(),names());Fit fit;fit.ratio=0.9f;
    Frame body(J);for(auto& j:body)j.t={1,2,3};const Frame before=body;Stats st;
    const float inf=INFINITY,nan=std::nanf("");
    auto base=pose();for(auto& q:base.q)q=rot(30);
    auto bad=[&](auto mutate){auto p=base;mutate(p);return apply(p,r,fit,body.data(),J,st);};
    CHECK(!bad([&](auto& p){p.q[40][1]=nan;}));
    CHECK(!bad([&](auto& p){p.q[40][3]=inf;}));
    CHECK(!bad([&](auto& p){p.hips[2]=nan;}));
    CHECK(!bad([&](auto& p){p.hips[0]=-inf;}));
    CHECK(!bad([&](auto& p){p.q[3]=Quat{0,0,0,0};}));
    CHECK(!bad([&](auto& p){p.q[3]=Quat{0,0,2,2};}));
    CHECK(!bad([&](auto& p){p.q.pop_back();}));
    CHECK(!bad([&](auto& p){p.hipsJoint=200;}));
    CHECK(!bad([&](auto& p){p.joints=200;p.set.assign(200,true);p.q.assign(200,Quat{0,0,0,1});}));
    CHECK(st.refusedBad==9&&st.applied==0&&st.jointsWritten==0);
    bool same=true;for(unsigned i=0;i<J;++i)same=same&&body[i].q==before[i].q&&body[i].t==before[i].t;CHECK(same);   // nothing written at all
    // a NaN in a joint the pose does not set is not looked at
    {auto p=base;p.set[40]=false;p.q[40][1]=nan;CHECK(apply(p,r,fit,body.data(),J,st));}
    {Fit nf;nf.ratio=nan;CHECK(!apply(base,r,nf,body.data(),J,st));}
    CHECK(!apply(base,r,fit,nullptr,J,st));
}
void whole(){
    // end to end: a Sam pose over a Heartman-like body
    Rig r=makeRig(names(),names());
    Latch l=latched(r,frame(0.619f,1.049f));Fit fit=computeFit(l.frame(),r);
    Frame body=l.frame();auto ps=pose();ps.hips={0.f,0.f,0.98f};for(unsigned i=0;i<J;++i)ps.q[i]=rot(float(i));
    Stats st;CHECK(apply(ps,r,fit,body.data(),J,st));
    CHECK(near(body[1].t[2],0.98f*1.049f,1e-3f));CHECK(body[30].t==l.frame()[30].t);
    std::printf("charfit: heartman ratio %.3f, %llu joints written\n",double(fit.ratio),(unsigned long long)st.jointsWritten);
}
}
int main(){
    rig();latch();fit();write();arms();refuse();whole();
    std::printf("charfit failures=%u\n",failures);return failures?1:0;
}
