// arena.h: what a match shows in the world, from two games' runners.
#include "arena.h"
#include "cards.h"
#include "../common/test_support.h"
#include <algorithm>
#include <cstdio>
using namespace mod;using namespace mod::jobs;
static Job job(const char* text){std::string why;const auto j=parse(text,&why);if(!j){std::fprintf(stderr,"%s\n",why.c_str());++failures;return {};}return *j;}
int main(){
    using Who=ZoneNow::Who;
    const auto j=job(R"({"format":4,"name":"Hills","start":{"at":[0,10,0],"countdown":false},"modes":["race"],"areas":[{"id":"z1","circle":{"at":[50,10,0],"radius":20},"capture":true},{"id":"m1","circle":{"at":[90,10,0],"radius":9}},{"id":"z2","circle":{"at":[150,10,0],"radius":20},"capture":true}],"checkpoints":[{"id":"c1","at":[250,10,0]}],"stages":[{"id":"s1","objectives":[{"points":{"to":300,"teams":2}}]}]})");
    Runner a(j,1,Mode::Race),b(j,2,Mode::Race),c(j,3,Mode::Race);for(auto* r:{&a,&b,&c})r->hold(500,77);uint64_t ms=1000;double x[3]={0,0,0},to[3]={0,0,0};Runner* all[3]={&a,&b,&c};
    auto step=[&](int n){for(int i=0;i<n;++i){ms+=100;Out o[3];for(int k=0;k<3;++k){x[k]+=std::clamp(to[k]-x[k],-1.,1.);Sample s;s.ms=ms;s.vitals=Vitals::Ok;s.flagsKnown=true;s.at={x[k],10,0};all[k]->feed(s,o[k]);}
        for(int k=0;k<3;++k)for(auto& e:o[k].send)for(int m=0;m<3;++m)if(m!=k)all[m]->remote(e,o[m]);}};
    step(20);auto z=a.zones();CHECK(z.size()==3&&z[0].who==Who::Free&&z[2].who==Who::Free&&z[0].teams);
    to[0]=50;step(90);CHECK(a.zones()[0].who==Who::Mine&&b.zones()[0].who==Who::Rival&&c.zones()[0].who==Who::Mine);           // 1 and 3 are one side
    CHECK(b.zones()[0].side==0&&a.zones()[2].who==Who::Free);
    to[2]=50;step(90);CHECK(a.zones()[0].who==Who::Mine);                                                                           // two of one side hold it together
    to[1]=50;step(90);CHECK(a.zones()[0].who==Who::Fought&&b.zones()[0].who==Who::Fought);
    to[1]=150;step(120);CHECK(a.zones()[0].who==Who::Mine&&a.zones()[2].who==Who::Rival&&b.zones()[2].who==Who::Mine&&a.zones()[2].side==1);

    // The picture of it: a ring for each capture zone in its holder's colour, none for the area that is a trap.
    unsigned looks=0;arena::Painter p([&](double,double,double h){++looks;return h+1;});arena::Facts f;f.job=&a.job();f.zones=a.zones();f.next=a.target();f.eye={50,0,20};
    overlay::Scene s;CHECK(p.paint(f,s)&&s.rings.size()==2&&s.rings[0].color==cards::sideColor(0)&&s.rings[1].color==cards::sideColor(1));
    CHECK(s.labels.size()==1&&s.labels[0].text=="Zone B: Orange"&&s.labels[0].sub=="80 m");                                          // he stands in A: its name is not in his face
    CHECK(looks==96&&s.rings[0].rim.size()==48&&s.rings[0].rim[0][2]>11);
    {overlay::Scene t;p.paint(f,t);CHECK(looks==96&&t.rings[1].rim.size()==48);}                                                     // the ground is looked at once
    // Far away nothing is drawn; before the start only the start is shown, the zones have no holder.
    f.eye={5000,0,20};{overlay::Scene t;CHECK(!p.paint(f,t)&&t.labels.empty());}
    f.eye={0,-30,20};f.ready=true;{overlay::Scene t;CHECK(p.paint(f,t)&&t.rings.size()==3&&t.rings.back().radius==10&&t.labels[0].text=="Zone A");}

    // A race: the next checkpoint with a light over it.
    const auto r=job(R"({"format":4,"name":"Run","start":{"at":[0,10,0],"countdown":false},"modes":["race"],"checkpoints":[{"id":"c1","at":[100,10,0],"radius":12}],"finish":{"at":[200,10,0]},"stages":[{"id":"s1","objectives":[{"reach":["c1"]}]}]})");
    arena::Facts g;g.job=&r;g.next=std::make_pair(std::string("c1"),Point{100,10,0});g.nextRadius=12;arena::Painter q;overlay::Scene t;
    CHECK(q.paint(g,t)&&t.rings.size()==1&&t.rings[0].radius==12&&t.lines.size()==1&&t.lines[0].points[1][2]>18);
    // The way out of it: where the race goes on, faint, and an arrow towards it from the one to reach.
    {const auto w=job(R"({"format":4,"name":"Bend","start":{"at":[0,10,0],"countdown":false},"modes":["race"],"checkpoints":[{"id":"c1","at":[60,10,0],"radius":8},{"id":"c2","at":[60,10,80],"radius":9}],"stages":[{"id":"s1","objectives":[{"reach":["c1","c2"],"order":true,"by":"any"}]}]})");
     Runner n(w,1,Mode::Race);CHECK(!n.afterNext());n.hold(100,9);for(uint64_t m=200;m<900;m+=100){Out o;Sample v;v.ms=m;v.vitals=Vitals::Ok;v.flagsKnown=true;v.at={0,10,0};n.feed(v,o);}
     const auto then=n.afterNext();CHECK(then&&then->first.z==80&&then->second==9&&n.target()->first=="c1");
     arena::Facts h;h.job=&w;h.next=n.target();h.nextRadius=8;h.then=then;arena::Painter e;overlay::Scene u;CHECK(e.paint(h,u)&&u.rings.size()==2&&u.rings[1].radius==9&&u.lines.size()==2&&u.lines[1].arrow&&u.lines[1].points[1][1]>u.lines[1].points[0][1]&&std::fabs(u.lines[1].points[1][0]-60)<.01);}
    // Someone who stands in front of a place hides it; one behind it, beside the line of sight or behind the camera does not.
    {overlay::Camera cam;cam.at={0,-5,1.7};const std::vector<overlay::Vec3> me{{0,0,0}},back{{0,20,0}},aside{{3,0,0}},gone{{0,-9,0}};const overlay::Vec3 far{0,12,0.1};
     auto see=[&](const std::vector<overlay::Vec3>& b,const overlay::Vec3& p){return overlay::clear(cam,b,p,1920,1080);};
     CHECK(see(me,far)==0&&see(back,far)==1&&see(aside,far)==1&&see(gone,far)==1&&see(me,{0,-1,0})==1);float last=0;for(double x=0;x<4;x+=.1){const float v=see(me,{x,12,0.1});CHECK(v>=last);last=v;}CHECK(last==1);}
    if(failures)return 1;
    std::puts("arena tests passed");return 0;
}
