// arena.h: what a match shows in the world, from two games' runners.
#include "arena.h"
#include "cards.h"
#include "icons.h"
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
    f.eye={5000,0,20};{overlay::Scene t;const bool on=p.paint(f,t);CHECK(on==f.next.has_value()&&t.labels.empty()&&t.rings.empty()&&t.goal.has_value()==on);}
    f.eye={0,-30,20};f.ready=true;{overlay::Scene t;CHECK(p.paint(f,t)&&t.rings.size()==3&&t.rings.back().radius==10&&t.labels[0].text=="Zone A");}

    // The words that stand in it, as far as they can be read.
    {const auto w=job(R"({"format":6,"name":"Words","start":{"at":[0,10,0],"countdown":false},"modes":["coop"],"objects":[{"id":"w1","asset":"sign","at":[5,10,30],"text":"One|two","lift":40},{"id":"w2","asset":"sign","at":[5,10,30],"text":"Far","size":1,"look":"arrow","yaw":90}],"checkpoints":[{"id":"c1","at":[60,10,0]}],"stages":[{"id":"s1","objectives":[{"reach":["c1"]}]}]})");
     overlay::Scene u;CHECK(arena::signs(w,{0,0,12},u)&&u.signs.size()==2&&u.signs[0].at==overlay::Vec3({5,30,14})&&u.signs[0].text=="One|two"&&u.signs[0].turns&&u.signs[1].look==2&&u.signs[1].yaw==90);
     overlay::Scene v;CHECK(arena::signs(w,{0,-120,12},v)&&v.signs.size()==1);overlay::Scene n;CHECK(!arena::signs(w,{0,-900,12},n)&&!arena::signs(j,{0,0,0},n)&&n.signs.empty());}

    // A race: the next checkpoint with a light over it.
    const auto r=job(R"({"format":4,"name":"Run","start":{"at":[0,10,0],"countdown":false},"modes":["race"],"checkpoints":[{"id":"c1","at":[100,10,0],"radius":12}],"finish":{"at":[200,10,0]},"stages":[{"id":"s1","objectives":[{"reach":["c1"]}]}]})");
    arena::Facts g;g.job=&r;g.next=std::make_pair(std::string("c1"),Point{100,10,0});g.nextRadius=12;arena::Painter q;overlay::Scene t;
    CHECK(q.paint(g,t)&&t.rings.size()==1&&t.rings[0].radius==12&&t.lines.size()==1&&t.lines[0].points[1][2]>18);
    // Gates: the next one stands in the air with an arrow through it, away from him, and one on to the one after; no ring on the ground.
    {const auto w=job(R"({"format":5,"name":"Up","start":{"at":[0,10,0],"countdown":false},"modes":["race"],"checkpoints":[{"id":"c1","at":[60,10,0],"radius":8,"name":"One","gate":{"yaw":90,"up":40}},{"id":"c2","at":[60,10,0],"radius":9,"gate":{"yaw":90,"up":200}}],"stages":[{"id":"s1","objectives":[{"reach":["c1","c2"]}]}]})");
     Runner n(w,1,Mode::Race);n.hold(100,9);for(uint64_t m=200;m<900;m+=100){Out o;Sample v;v.ms=m;v.vitals=Vitals::Ok;v.flagsKnown=true;v.at={0,10,0};n.feed(v,o);}
     arena::Facts h;h.job=&w;h.next=n.target();h.then=n.afterNext();h.nextRadius=8;h.eye={0,0,20};CHECK(h.next&&h.next->second.y==50&&h.then&&h.then->first.y==210);
     arena::Painter e;overlay::Scene u;CHECK(e.paint(h,u)&&u.rings.empty()&&u.labels.size()==1&&u.labels[0].text=="One"&&u.labels[0].at[2]==50);unsigned arrows=0;double high=0;for(auto& l:u.lines){for(auto& q:l.points)high=std::max(high,q[2]);if(l.arrow){++arrows;CHECK(l.points[1][0]>l.points[0][0]||l.points[1][2]>l.points[0][2]);}}
     CHECK(arrows==2&&high>=219&&high<221);h.eye={120,0,20};overlay::Scene back;e.paint(h,back);bool turned=false;for(auto& l:back.lines)turned|=l.arrow&&l.points[1][0]<l.points[0][0];CHECK(turned);
     h.tour=true;h.next.reset();h.then.reset();overlay::Scene all;CHECK(e.paint(h,all)&&all.labels.size()==2&&all.rings.empty());}
    // The way out of it: where the race goes on, faint, and an arrow towards it from the one to reach.
    {const auto w=job(R"({"format":4,"name":"Bend","start":{"at":[0,10,0],"countdown":false},"modes":["race"],"checkpoints":[{"id":"c1","at":[60,10,0],"radius":8},{"id":"c2","at":[60,10,80],"radius":9}],"stages":[{"id":"s1","objectives":[{"reach":["c1","c2"],"order":true,"by":"any"}]}]})");
     Runner n(w,1,Mode::Race);CHECK(!n.afterNext());n.hold(100,9);for(uint64_t m=200;m<900;m+=100){Out o;Sample v;v.ms=m;v.vitals=Vitals::Ok;v.flagsKnown=true;v.at={0,10,0};n.feed(v,o);}
     const auto then=n.afterNext();CHECK(then&&then->first.z==80&&then->second==9&&n.target()->first=="Checkpoint 1");
     arena::Facts h;h.job=&w;h.next=n.target();h.nextRadius=8;h.then=then;arena::Painter e;overlay::Scene u;CHECK(e.paint(h,u)&&u.rings.size()==2&&u.rings[1].radius==9&&u.lines.size()==2&&u.lines[1].arrow&&u.lines[1].points[1][1]>u.lines[1].points[0][1]&&std::fabs(u.lines[1].points[1][0]-60)<.01);}
    // Crates to steal: where each is and who has it, a light over what there is something to do about; not the one he carries, and then his base has the light.
    {const auto w=job(R"({"format":6,"name":"Steal","start":{"at":[0,10,0]},"modes":["race"],"areas":[{"id":"b1","circle":{"at":[-60,10,0],"radius":9},"side":1},{"id":"b2","circle":{"at":[60,12,0],"radius":9},"side":2}],"stages":[{"id":"s1","objectives":[{"points":{"to":100,"teams":2,"crate":50}}]}]})");
     arena::Facts h;h.job=&w;h.eye={0,0,12};h.base=&w.areas[0];h.crates={{0,{-60,0,11},mod::raid::Is::Home,"",true,false,0},{1,{60,0,13},mod::raid::Is::Home,"",false,false,0}};h.next=std::make_pair(std::string("Orange crate"),Point{60,12,0});
     auto say=[&](const std::string& t){arena::Painter e;overlay::Scene u;e.paint(h,u);for(auto& l:u.labels)if(l.text==t)return l.sub.empty()?std::string("there"):l.sub;return std::string("none");};auto lights=[&]{arena::Painter e;overlay::Scene u;e.paint(h,u);CHECK(u.rings.size()==2);return u.lines;};
     CHECK(say("Your crate")=="60 m"&&say("Orange crate")=="60 m"&&lights().size()==1&&lights()[0].points[0][0]==60);
     h.crates[0].is=mod::raid::Is::Carried;h.crates[0].by="Ann";h.crates[0].at={20,0,14};CHECK(say("Your crate")=="Ann has it, 20 m"&&lights().size()==2);h.crates[0].is=mod::raid::Is::Lies;h.crates[0].left=12;CHECK(say("Your crate")=="goes home in 12 s, 20 m");
     h.crates[0].is=mod::raid::Is::Home;h.crates[1].is=mod::raid::Is::Carried;h.crates[1].his=true;h.crates[1].at={5,0,14};h.next=std::make_pair(std::string("Your base"),Point{-60,10,0});CHECK(say("Orange crate")=="none"&&lights().size()==1&&lights()[0].points[0][0]==-60);}
    // An arrow at the edge of the picture to what comes next, while it is out of it: the way he has to turn, and down for what is behind him.
    {overlay::Camera c;c.at={0,0,2};c.fov=70;const auto to=[&](double x,double y,double z){return overlay::pointer(c,{x,y,z},1920,1080);};
     CHECK(!to(0,60,2)&&!to(25,60,2)&&!to(0,60,20)&&to(60,60,2)&&to(0,20,40));
     const auto high=to(0,60,21);CHECK(high&&high->dy<-.99&&!to(25,60,21)&&!to(-20,60,21));   // in the picture, but behind the card with the time; beside the card it is seen
     const auto right=to(80,20,2),left=to(-80,20,2),up=to(0,10,60),behind=to(6,-50,2),back=to(-6,-50,2);CHECK(right&&left&&up&&behind&&back);if(right&&left&&up&&behind&&back){
         CHECK(right->dx>.99&&right->x>1700&&right->x<1800&&std::fabs(right->y-572)<2&&left->dx<-.99&&std::fabs(left->x+right->x-1920)<1);
         CHECK(up->dy<-.99&&up->y>280&&up->y<320&&behind->dy>.9&&behind->dx>0&&back->dx<0&&behind->y>820&&behind->y<860&&std::fabs(std::hypot(behind->dx,behind->dy)-1)<1e-9);}
     overlay::Camera down=c;down.rotation={1,0,0,0,.5f,-.8660254f,0,.8660254f,.5f};CHECK(!overlay::pointer(down,{0,20,-30},1920,1080)&&overlay::pointer(down,{0,20,60},1920,1080)->dy<-.9);}   // looking down at it, and at one that is above him
    // Where it goes: the next one with its name and how far it is, until he is in it; not before the start.
    {arena::Facts h=g;h.eye={0,0,12};overlay::Scene u;arena::Painter e;e.paint(h,u);CHECK(u.goal&&u.goal->text=="c1"&&u.goal->sub=="100 m"&&u.goal->at==overlay::Vec3({100,0,11.5})&&u.goal->icon==icons::Flag);
     h.eye={95,0,12};overlay::Scene in;e.paint(h,in);CHECK(!in.goal);h.eye={0,0,12};h.ready=true;overlay::Scene before;e.paint(h,before);CHECK(!before.goal);h.ready=false;h.next.reset();overlay::Scene none;e.paint(h,none);CHECK(!none.goal);}
    // The portals of a home, while no job is played: both of a pair in one colour, and over one that has no other where it leads.
    {const auto w=job(R"({"format":7,"name":"Home","start":{"at":[0,10,0]},"checkpoints":[{"id":"c1","at":[50,10,0],"radius":5}],"stages":[{"id":"s1","objectives":[{"reach":["c1"],"order":true,"by":"any"}]}],"objects":[{"id":"in","asset":"portal","at":[5,10,5],"to":"out"},{"id":"out","asset":"portal","at":[20,10,5],"to":"in"},{"id":"on","asset":"portal","at":[30,10,5]}]})");
     overlay::Scene u;const auto to=[](const std::string& id){return id=="on"?std::string("Leads to The hub"):std::string("wrong");};CHECK(arena::doors(w,{0,0,12},u,to)&&u.labels.size()==1&&u.labels[0].text=="Leads to The hub"&&u.labels[0].at[0]==30&&!u.lines.empty());
     overlay::Scene far;CHECK(!arena::doors(w,{5000,0,12},far,to)&&far.lines.empty()&&far.labels.empty());}
    // A camera nobody follows any more keeps its place, but no flame and no strand of its moment.
    {overlay::Camera c;c.at={1,2,3};c.flames.resize(2);c.cords.resize(1);overlay::aged(c,overlay::CameraFreshMs);CHECK(c.flames.size()==2&&c.cords.size()==1);overlay::aged(c,overlay::CameraFreshMs+1);CHECK(c.flames.empty()&&c.cords.empty()&&c.at==overlay::Vec3({1,2,3}));}
    if(failures)return 1;
    std::puts("arena tests passed");return 0;
}
