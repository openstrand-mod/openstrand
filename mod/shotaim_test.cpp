// The aim at other players' bodies (shotaim.h): the nearest body the camera ray passes, the game's own nearer hit left alone, a round
// that does not follow the camera left alone, the turn bounded, and the gate that keeps ordinary play unbent. Mutants: SHOTAIM_*.
#include "shotaim.h"
#include <cmath>
#include <cstdio>
#include <vector>
#include "../common/test_support.h"
using namespace mod::shotaim;
namespace {
Camera cam(){Camera c;c.at[0]=0;c.at[1]=0;c.at[2]=1.7;c.fwd[0]=0;c.fwd[1]=1;c.fwd[2]=0;return c;}   // looking along +y
Body body(uint64_t id,double x,double y){Body b;b.id=id;b.base[0]=b.top[0]=x;b.base[1]=b.top[1]=y;b.base[2]=0.1;b.top[2]=1.75;return b;}
// A round from the muzzle `o` toward `at`.
Round toward(const double (&o)[3],const double (&at)[3]){
    Round r;double n=0;for(int k=0;k<3;++k){r.o[k]=o[k];n+=(at[k]-o[k])*(at[k]-o[k]);}
    n=std::sqrt(n);for(int k=0;k<3;++k)r.d[k]=float((at[k]-o[k])/n);return r;}
double dot(const float (&a)[3],const double (&b)[3]){return double(a[0])*b[0]+double(a[1])*b[1]+double(a[2])*b[2];}
void rule(){
    const double muzzle[3]={-0.4,-0.5,1.3};
    const double behind[3]={0,30,1.7};                  // where the camera ray goes past a body 10 m away: the round goes there
    {   // the round passes 0.7 m off the chest: turned onto the body
        auto r=toward(muzzle,behind);auto o=aim(r,cam(),{body(7,0,10)});
        double want[3]={0,10,1.7},n=0;for(int k=0;k<3;++k){want[k]-=muzzle[k];n+=want[k]*want[k];}n=std::sqrt(n);for(double& v:want)v/=n;
        CHECK(o.verdict==Verdict::fixed&&o.target==7&&o.hits==7&&std::fabs(o.along-10)<1e-6&&dot(o.dir,want)>0.9999);
        CHECK(o.meet>29&&o.gap<1e-3);}
    {   // the game's round met the camera ray in front of the body (a rock 5 m away): left to the game
        const double rock[3]={0,5,1.7};auto o=aim(toward(muzzle,rock),cam(),{body(7,0,10)});CHECK(o.verdict==Verdict::nearer&&o.hits==0);}
    {   // met just at the body (within BeyondM): the body is what it hit
        const double at[3]={0,10.5,1.7};const auto o=aim(toward(muzzle,at),cam(),{body(7,0,10)});CHECK(o.verdict==Verdict::nearer&&o.hits==7);}
    {   // the reticle at his feet, where the game's own ray meets the ground: every round goes through him as it is, and counts for him (live lb1)
        Camera c;c.at[0]=0;c.at[1]=-1;c.at[2]=1.7;const double feet[3]={0,10,.2};double n=0;for(int k=0;k<3;++k){c.fwd[k]=feet[k]-c.at[k];n+=c.fwd[k]*c.fwd[k];}for(double& v:c.fwd)v/=std::sqrt(n);
        for(double beyond:{-.3,0.,.4,.7}){double at[3];for(int k=0;k<3;++k)at[k]=feet[k]+c.fwd[k]*beyond;const auto o=aim(toward(muzzle,at),c,{body(7,0,10)});CHECK(o.verdict==Verdict::nearer&&o.hits==7);}}
    {   // fired beside where the camera looks: whoever is on its way, and of two the first
        const double at[3]={3,10,1};const auto r2=toward(muzzle,at);CHECK(aim(r2,cam(),{body(4,3,10)}).hits==4&&aim(r2,cam(),{body(4,3,10)}).verdict==Verdict::none);
        const Body near=body(5,-.4+3.4*.5,-.5+10.5*.5);CHECK(aim(r2,cam(),{body(4,3,10),near}).hits==5&&aim(r2,cam(),{near,body(4,3,10)}).hits==5&&aim(r2,cam(),{body(4,3.8,10)}).hits==0);
        CHECK(aim(r2,cam(),{body(4,-3.8,-11)}).hits==0);}                                                       // behind the muzzle
    {   // a round that does not follow the camera: left alone
        Round r;r.o[0]=5;r.o[1]=0;r.o[2]=3.2;r.d[0]=0.1f;r.d[1]=0.995f;r.d[2]=0;auto o=aim(r,cam(),{body(7,0,10)});CHECK(o.verdict==Verdict::notRay&&o.gap>GapM);}
    {   // a turn of more than 20 degrees: left alone
        const double o2[3]={-8,5,1.7};auto o=aim(toward(o2,behind),cam(),{body(7,0,10)},RadiusM,20);CHECK(o.verdict==Verdict::tooBig&&o.degrees>20);
        CHECK(aim(toward(o2,behind),cam(),{body(7,0,10)},RadiusM,60).verdict==Verdict::fixed);}
    {   // a body 4 m along the camera ray, the muzzle 1.5 m short of it and 0.9 m beside: the turn is ~31 degrees. The default (45) turns it, Stranded Together's 20 would not
        const double mz[3]={-0.9,2.5,1.3};auto r2=toward(mz,behind);
        auto o=aim(r2,cam(),{body(7,0,4)});CHECK(o.verdict==Verdict::fixed&&o.degrees>29&&o.degrees<33&&o.limit==MaxDegrees);
        auto s=aim(r2,cam(),{body(7,0,4)},RadiusM,20);CHECK(s.verdict==Verdict::tooBig&&s.degrees>29&&s.limit==20);   // the measured turn and the limit are reported
        CHECK(aim(r2,cam(),{body(7,0,4)},RadiusM,90).verdict==Verdict::fixed&&aim(r2,cam(),{body(7,0,4)},RadiusM,1).verdict==Verdict::tooBig);
        CHECK(MaxDegrees==45&&MaxDegrees<=MaxDegreesLimit);}
    {   // the muzzle at the body: nothing to turn toward
        const double o2[3]={0,9.8,1.7};Round r=toward(o2,behind);auto o=aim(r,cam(),{body(7,0,10)});CHECK(o.verdict==Verdict::tooBig&&o.degrees<0&&o.hits==7);}
    {   // parallel to the camera ray: it meets it nowhere near the body, so it is turned
        Round r;r.o[0]=0.3;r.o[1]=0;r.o[2]=1.7;r.d[0]=0;r.d[1]=1;r.d[2]=0;auto o=aim(r,cam(),{body(7,0,10)});CHECK(o.verdict==Verdict::fixed&&o.meet>1e8);}
    // Which bodies count: on the ray within 0.3 m of the axis, ahead of the camera by 1 m or more, within 120 m.
    auto r=toward(muzzle,behind);
    CHECK(aim(r,cam(),{body(1,1.0,10)}).verdict==Verdict::none);                       // 1 m to the side
    {auto o=aim(r,cam(),{body(3,1.0,10),body(4,0.6,20)});   // nothing on the ray: the nearest miss is reported (body 4, 0.6 m off, 20 m along)
     CHECK(o.verdict==Verdict::none&&o.missId==4&&std::fabs(o.miss-0.6)<1e-6&&std::fabs(o.missAlong-20)<1e-6);
     CHECK(aim(r,cam(),{}).missId==0&&aim(r,cam(),{body(1,0,-5)}).missId==0);}   // no body in view: no miss
    CHECK(aim(r,cam(),{body(1,0.25,10)}).verdict==Verdict::fixed&&aim(r,cam(),{body(1,0.35,10)}).verdict==Verdict::none);   // the 0.3 m edge
    CHECK(aim(r,cam(),{body(1,0,-5)}).verdict==Verdict::none&&aim(r,cam(),{body(1,0,0.5)}).verdict==Verdict::none);        // behind the camera, nearer than 1 m
    CHECK(aim(r,cam(),{body(1,0,130)}).verdict==Verdict::none&&aim(r,cam(),{}).verdict==Verdict::none);
    {Body hi=body(1,0,10);hi.base[2]=3;hi.top[2]=4.5;CHECK(aim(r,cam(),{hi}).verdict==Verdict::none);}   // a body above the ray (height counts)
    // Many bodies: the nearest along the ray wins, whatever the order listed; one off the ray is no obstacle.
    {auto o=aim(r,cam(),{body(9,0,20),body(5,0.1,10),body(3,1.5,6)});CHECK(o.verdict==Verdict::fixed&&o.target==5);
     o=aim(r,cam(),{body(5,0.1,10),body(9,0,20)});CHECK(o.target==5);
     o=aim(r,cam(),{body(9,0,10),body(4,0,10)});CHECK(o.target==4);}                  // same distance: the lower id, so the choice is stable
    {   // the game's round met the camera ray at the NEAR body's place: a body behind it is not aimed at; the nearest decides
        const double at[3]={0,10.2,1.7};CHECK(aim(toward(muzzle,at),cam(),{body(9,0,20),body(5,0,10)}).verdict==Verdict::nearer);}
    // A bad input is no aim.
    {Round bad=r;bad.d[0]=NAN;CHECK(aim(bad,cam(),{body(1,0,10)}).verdict==Verdict::none&&aim(bad,cam(),{body(1,0,10)}).hits==0);Camera c=cam();c.fwd[1]=NAN;CHECK(aim(r,c,{body(1,0,10)}).verdict==Verdict::none);
     Body nb=body(1,0,10);nb.top[2]=NAN;CHECK(aim(r,cam(),{nb}).verdict==Verdict::none);}
    CHECK(std::string(name(Verdict::fixed))=="re-aimed"&&std::string(name(Verdict::nearer)).find("nearer")!=std::string::npos);
}
void gate(){
    Gate g;g.optedIn=g.hostileRun=g.running=g.inWorld=true;g.level=mod::hostiledmg::Level::Full;
    CHECK(active(g));
    auto off=[&](auto f){Gate x=g;f(x);return active(x);};
    CHECK(!off([](Gate& x){x.optedIn=false;})&&!off([](Gate& x){x.hostileRun=false;})&&!off([](Gate& x){x.running=false;})&&!off([](Gate& x){x.inWorld=false;}));
    CHECK(!off([](Gate& x){x.down=true;})&&!off([](Gate& x){x.safeZone=true;}));
    CHECK(!off([](Gate& x){x.level=mod::hostiledmg::Level::Stamina;}));               // stamina only: gunfire costs nothing, so nothing is bent
    {Gate x=g;CHECK(std::string(why(x)).empty());
     x.level=mod::hostiledmg::Level::Stamina;CHECK(std::string(why(x)).find("stamina")!=std::string::npos);
     x=g;x.optedIn=false;CHECK(std::string(why(x)).find("off for this player")!=std::string::npos);
     x=g;x.hostileRun=false;CHECK(std::string(why(x)).find("not a hostile race")!=std::string::npos);
     x=g;x.running=false;CHECK(std::string(why(x)).find("not under way")!=std::string::npos);
     x=g;x.inWorld=false;CHECK(std::string(why(x)).find("not in the world")!=std::string::npos);
     x=g;x.down=true;CHECK(std::string(why(x)).find("down")!=std::string::npos);
     x=g;x.safeZone=true;CHECK(std::string(why(x)).find("zone")!=std::string::npos);
     CHECK(!std::string(why(Gate{})).empty());}
    CHECK(!active(Gate{}));                                                            // ordinary play
}
void camera(){
    double f[3];
    CHECK(forward({1,0,0, 0,1,0, 0,0,1},f)&&f[0]==0&&f[1]==1&&f[2]==0);
    CHECK(forward({1,0,0, 0.6f,0.8f,0, 0,0,1},f)&&std::fabs(f[0]-0.6)<1e-6&&std::fabs(f[1]-0.8)<1e-6);
    CHECK(!forward({1,0,0, NAN,1,0, 0,0,1},f)&&!forward({1,0,0, 0,0,0, 0,0,1},f)&&!forward({1,0,0, 0,3,0, 0,0,1},f));
}
}
int main(){
    rule();gate();camera();
    if(failures){std::fprintf(stderr,"shotaim test: %u failure(s)\n",failures);return 1;}
    std::puts("shotaim: all checks passed");return 0;
}
