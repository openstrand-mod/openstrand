// Structures in a boss trap's tar (tarstructs.h) without a game: which traps spare, the circles and their linger, the
// hook's answer through the published table, the option's table entry, and the structstate lines.
#include "tarstructs.h"
#include "discovery.h"
#include "image.h"
#include <cstring>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include "../common/test_support.h"
using namespace mod::tarstructs;
namespace sr=mod::spawnreg;namespace to=mod::trapopts;
static to::Options opts(const std::string& words){
    to::Options o;std::string w;
    for(size_t i=0;i<=words.size();++i){if(i==words.size()||words[i]==' '){if(!w.empty()){bool was=false;CHECK(to::word(o,w,was).empty()&&was);}w.clear();}else w+=words[i];}
    return o;}
static sr::Group group(uint32_t key,const std::string& kind,const std::string& o,sr::State st,double x=1145,double y=295){
    sr::Group g;g.key=key;g.p.kind=kind;g.p.at={x,y,0};g.p.options=opts(o);g.state=st;return g;}
static float fakeTar(const double*,uint64_t){return 0.7f;}
static float fakeSample(uint64_t,const double*){return 0.7f;}
// The Xbox build: the tick calls the tar pool's sample itself (the tar value function inlined), so the hook is hookSample
// on that call; install()'s checks accept the Xbox code where the map puts the pinned places, and refuse the pinned code.
static void xbox(){
    constexpr uint64_t B=0x140000000;
    static const mod::image::Run runs[]={{uint32_t(Stub),0x2dbf2b3,12},{uint32_t(Site-5),0x2dbee5d,10},{uint32_t(TarSample),0x2f967d0,0x10}};
    static const mod::image::Map xmap{"xbox","00",runs,3};
    const mod::image::Base xb(B,&xmap);
    testsup::RegionMemory m;
    auto image=[&](bool own){
        uint8_t call[10];std::memcpy(call,XboxSiteBytes.data(),10);
        if(!own)std::memcpy(call,SiteBytes.data()+5,10);
        m.place(xb+(Site-5),call,10);
        m.place(xb+TarSample,XboxSampleHead.data(),XboxSampleHead.size());};
    mod::discovery::Sampler s{[&](uint64_t a,void* p,size_t n){return m.read(a,p,n);},xb};
    image(true);
    CHECK(xb+Site==B+0x2dbee62&&xb+TarSample==B+0x2f967d0);
    CHECK(xboxBuild(s));
    CHECK(checkSite(s,true).empty());                                   // e8 at 0x2dbee62 reaches 0x2f967d0: the sample
    CHECK(!checkSite(s,false).empty());                                 // the pinned build's call is not there
    image(false);CHECK(!checkSite(s,true).empty());                     // the pinned code where the Xbox code is expected
    image(true);{uint8_t bad=0x6a;m.put(xb+(Site-5)+6,bad);CHECK(!checkSite(s,true).empty());}   // a call that goes elsewhere (the displacement is free in the pin, not in its target)
    image(true);{uint8_t bad=0x49;m.put(xb+TarSample+1,bad);CHECK(!checkSite(s,true).empty());}   // another sample function
    {const mod::image::Base pb(B,nullptr);mod::discovery::Sampler ps{[&](uint64_t a,void* p,size_t n){return m.read(a,p,n);},pb};
     CHECK(!xboxBuild(ps));}
    // The hook: the sample, 0 inside a published circle (the tick divides it by a constant and tests > 0).
    useTarSample(fakeSample);publish({});const double near[3]{1200,300,0},far[3]{5000,5000,0};
    CHECK(hookSample(0,near)==0.7f);
    publish({{1145,295,600}});const uint64_t before=sparedCount();
    CHECK(hookSample(0,near)==0.f&&sparedCount()==before+1&&hookSample(0,far)==0.7f);
    publish({});useTarSample(nullptr);
}
int main(){
    xbox();
    // The option: an enum of the catcher kinds, default spare (so a set option is only ever sink).
    {const auto* d=to::find("tar.structures");CHECK(d&&d->def&&std::string(d->def)=="spare"&&d->type==to::Type::Enum);
     to::Options o;CHECK(to::put(o,"tar.structures","spare").empty()&&o.empty());
     CHECK(to::put(o,"tar.structures","sink").empty()&&to::json(o)=="{\"tar\":{\"structures\":\"sink\"}}");
     CHECK(!to::put(o,"tar.structures","melt").empty());
     CHECK(to::check(o,"titan",mod::spawnkinds::Behaviour::Roam).empty());
     CHECK(!to::check(o,"mule",mod::spawnkinds::Behaviour::Roam).empty());   // not an option of a MULE
     for(auto k:{"titan","whale","octopus","quad","ghost"})CHECK(to::unbuilt(o,k,mod::spawnkinds::Behaviour::Roam).empty());}
    // Which traps spare: a catcher kind, spare by default; sink does not; another kind never.
    CHECK(spares("titan",opts("")));
    CHECK(spares("whale",opts("tar.structures=spare")));
    CHECK(!spares("titan",opts("tar.structures=sink")));
    CHECK(!spares("mule",opts("")));
    CHECK(!spares("gazer",opts("")));
    CHECK(radius(opts(""))==SpareRadiusM&&radius(opts("tar.encounter=900"))==900+EncounterMarginM&&radius(opts("tar.encounter=300"))==SpareRadiusM);
    // Inside: the ground distance against the radius.
    {std::vector<Circle> cs{{1145,295,600}};
     CHECK(inside(cs,1145+70,295));CHECK(inside(cs,1145,295+599));CHECK(!inside(cs,1145+601,295));CHECK(!inside({},1145,295));}
    // The tracker: live groups spare, a gone one lingers LingerMs, refused and queued ones never.
    {Tracker t;std::map<uint32_t,sr::Group> gs;
     gs[1]=group(1,"titan","",sr::State::Alive);
     gs[2]=group(2,"titan","tar.structures=sink",sr::State::Alive,0,0);
     gs[3]=group(3,"titan","",sr::State::Refused,5000,5000);
     gs[4]=group(4,"quad","",sr::State::Queued,-5000,0);
     auto c=t.step(gs,1000);CHECK(c.size()==1&&c[0].x==1145&&c[0].y==295&&c[0].r==SpareRadiusM);
     gs[1].state=sr::State::Gone;
     c=t.step(gs,2000);CHECK(c.size()==1);                       // its tar drains: kept
     c=t.step(gs,1000+LingerMs-1);CHECK(c.size()==1);
     c=t.step(gs,1000+LingerMs+1);CHECK(c.empty());              // then dropped
     gs.erase(1);gs[5]=group(5,"octopus","",sr::State::Releasing,10,20);
     c=t.step(gs,100000);CHECK(c.size()==1&&c[0].x==10);}
    // The hook through the published table: 0 inside, the game's value outside, counted.
    {useTarValue(fakeTar);publish({});const double far[3]{5000,5000,0},near[3]{1200,300,0};
     CHECK(hook(near,0)==0.7f);
     publish({{1145,295,600}});CHECK(published().size()==1);
     const uint64_t before=sparedCount();
     CHECK(hook(near,0)==0.f&&sparedCount()==before+1);
     CHECK(hook(far,0)==0.7f);
     CHECK(spared(1200,300)&&!spared(5000,5000));
     publish({});CHECK(hook(near,0)==0.7f&&published().empty());
     useTarValue(nullptr);}
    // structstate: the lab line.
    {CHECK(!parse("structstate 1 2 3","S")&&!parse("structstate 1 2 S","S")&&!parse("structstate 1 2 0 S","S")&&!parse("structstate a 2 3 S","S")
           &&!parse("structstate 1 2 3 keep S","S")&&!parse("mstate 1 2 3 S","S"));
     auto a=parse("structstate 1145 295 120 S","S");CHECK(a&&a->x==1145&&a->y==295&&a->r==120&&!a->mark);
     auto m=parse("structstate 1145 295 120 mark S","S");CHECK(m&&m->mark);}
    // Tilt: the up row's angle from vertical.
    {Rotation up{1,0,0, 0,1,0, 0,0,1};CHECK(std::fabs(tilt(up))<1e-6);
     const double a=30*3.14159265358979323846/180;Rotation t30{1,0,0, 0,float(std::cos(a)),float(std::sin(a)), 0,float(-std::sin(a)),float(std::cos(a))};
     CHECK(std::fabs(tilt(t30)-30)<0.01);
     Rotation flat{1,0,0, 0,0,1, 0,-1,0};CHECK(std::fabs(tilt(flat)-90)<0.01);
     Rotation zero{};CHECK(std::isnan(tilt(zero)));}
    // The rows: selection by ground distance, the line's keys, the mark and changed.
    {Row ramp;ramp.id=10021;ramp.type=24;ramp.owner=1;ramp.state=2;ramp.level=1;ramp.recordAt={1215,295,100};ramp.recordRot={1,0,0, 0,1,0, 0,0,1};
     ramp.shownAt=ramp.recordAt;ramp.shownRot=ramp.recordRot;ramp.inTar=false;ramp.durability=360000;
     Row far=ramp;far.id=7;far.recordAt={1145+500,295,0};far.shownAt=far.recordAt;
     Row unshown=ramp;unshown.id=8;unshown.recordAt={1150,295,0};unshown.shownAt.reset();unshown.shownRot.reset();unshown.inTar.reset();unshown.durability.reset();
     Ask a{1145,295,120,false};
     auto v=select({far,ramp,unshown},a);CHECK(v.size()==2&&v[0].id==8&&v[1].id==10021);
     std::map<uint32_t,Mark> marks;
     auto l=rowLine(ramp,a,marks);
     auto w=mod::mstate::parseLine(l,"STRUCTSTATE");CHECK(w.has_value());
     std::map<std::string,std::string> kv;if(w)for(auto& [k,x]:*w)kv[k]=x;
     CHECK(kv["row"]=="struct"&&kv["id"]=="10021"&&kv["x"]=="1215.0"&&kv["dist"]=="70.0"&&kv["tilt"]=="0.0"&&kv["sink_m"]=="0.00"&&kv["in_tar"]=="0"
           &&kv["durability"]=="360000"&&kv["up_z"]=="1.000"&&kv["changed"]=="-"&&kv["moved_m"]=="-");
     auto u=mod::mstate::parseLine(rowLine(unshown,a,marks),"STRUCTSTATE");std::map<std::string,std::string> uk;if(u)for(auto& [k,x]:*u)uk[k]=x;
     CHECK(uk["sink_m"]=="-"&&uk["in_tar"]=="-"&&uk["durability"]=="-");
     marks[ramp.id]=markOf(ramp);
     Row sunk=ramp;sunk.shownAt=std::array<double,3>{1215,295,98.5};const double t=25*3.14159265358979323846/180;
     sunk.shownRot=Rotation{1,0,0, 0,float(std::cos(t)),float(std::sin(t)), 0,float(-std::sin(t)),float(std::cos(t))};sunk.inTar=true;
     CHECK(changed(sunk,marks[ramp.id])&&!changed(ramp,marks[ramp.id]));
     Row nudged=ramp;nudged.shownAt=std::array<double,3>{1215.2,295,100};CHECK(!changed(nudged,marks[ramp.id]));
     auto s=mod::mstate::parseLine(rowLine(sunk,a,marks),"STRUCTSTATE");std::map<std::string,std::string> sk;if(s)for(auto& [k,x]:*s)sk[k]=x;
     CHECK(sk["sink_m"]=="1.50"&&sk["in_tar"]=="1"&&sk["changed"]=="1"&&sk["tilt"]=="25.0"&&sk["moved_m"]=="1.50");
     CHECK(endLine({sunk,unshown},marks)=="STRUCTSTATE row=end structures=2 in_tar=1 changed=1");
     CHECK(endLine({ramp},marks)=="STRUCTSTATE row=end structures=1 in_tar=0 changed=0");
     CHECK(askLine(a,"on",3,1,1)=="STRUCTSTATE row=ask x=1145.0 y=295.0 r=120.0 hook=on spared=3 circles=1 marked=1");}
    std::printf(failures?"tarstructs: %d failures\n":"tarstructs: all checks pass\n",failures);
    return failures?1:0;
}
