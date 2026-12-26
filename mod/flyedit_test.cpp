// Building from the air (flyedit.h): the buttons drive the real draft (jobeditor.h) through its edit lines.
#include "lampkinds.h"
#include "lightkinds.h"
#include "flyedit.h"
#include "creator.h"
#include "jobeditor.h"
#include "kits.h"
#include "scene.h"
#include "scenejob.h"
#include "gate.h"
#include "strandbot.h"
#include "../common/test_support.h"
#include "icons.h"
#include <cmath>
#include <set>
using namespace mod;using flyedit::Aim;using flyedit::Buttons;
struct Bench {
    jobeditor::Editor e;flyedit::Hand hand{creator::items(),creator::bar()};uint64_t now=1000;size_t refused=0;std::string said;bool keep=false;flyedit::Out::Look look=flyedit::Out::Look::No;flyedit::Leave left=flyedit::Leave::No;
    Bench(){jobeditor::Here h;h.known=true;h.at={0,10,0};e.apply("new",h,1);step({},aim(0,900));}
    Aim aim(double x,double z){Aim a;a.found=true;a.at={x,10,z};a.from={x,60,z-30};scene::Scene s;s.load(e.things());a.thing=s.pick(a.from,a.at,2);return a;}
    flyedit::Seen seen(){flyedit::Seen s;s.chosen=e.selected().size();if(s.chosen)s.first=e.selected()[0];for(auto& r:creator::settings(e))s.settings.push_back({r.less,r.more,r.write});
        s.row=e.canRow();s.grouped=s.chosen>1;for(auto& o:e.things())for(auto& id:e.selected())if(o.id==id&&o.group.empty())s.grouped=false;return s;}
    void step(const Buttons& b,const Aim& a,uint64_t ms=50){now+=ms;auto o=hand.step(b,a,seen(),now);said=o.say;left=o.leave;keep=o.keep;look=o.look;for(auto& l:o.lines)if(!e.apply(l,{},now).ok)++refused;}
    void press(bool Buttons::*b,const Aim& a){Buttons x;x.*b=true;step(x,a);step({},a);}
};
int main(){
    {Bench t;CHECK(t.hand.item()=="checkpoint"&&t.hand.bar().size()==flyedit::BarSlots);
     for(int i=1;i<=3;++i)t.press(&Buttons::act,t.aim(50*i,0));
     CHECK(t.e.draft().checkpoints.size()==3&&t.e.valid()&&t.e.draft().checkpoints[1].at.x==100&&t.refused==0);
     // A click on a thing chooses it and does not move it, though the aim is not its middle.
     t.press(&Buttons::act,t.aim(101,0.5));CHECK(t.e.draft().checkpoints.size()==3&&t.e.selected()==std::vector<std::string>{"c2"}&&t.e.draft().checkpoints[1].at.x==100);
     // ... nor does a hand that shakes a little during the click.
     {Buttons h;h.act=true;t.step(h,t.aim(101,0.5));t.step(h,t.aim(101.3,0.5),200);t.step({},t.aim(101.3,0.5));CHECK(t.e.draft().checkpoints[1].at.x==100);}
     // Held and moved: it follows; one undo takes the whole way back.
     Buttons hold;hold.act=true;t.step(hold,t.aim(100,0));for(int i=1;i<=30;++i)t.step(hold,t.aim(100+i,0));t.step({},t.aim(130,0));
     CHECK(t.e.draft().checkpoints[1].at.x>=129&&t.refused==0);t.press(&Buttons::undo,t.aim(300,0));CHECK(t.e.draft().checkpoints[1].at.x==100);
     // After the drag a new edit is a step of its own.
     t.press(&Buttons::act,t.aim(400,0));t.press(&Buttons::act,t.aim(450,0));t.press(&Buttons::undo,t.aim(500,0));CHECK(t.e.draft().checkpoints.size()==4);}
    // Ctrl and click on the ground: a row from what is chosen to there. Checkpoints evenly apart and numbered on, one step of undo; the number of them is a setting.
    {Bench t;Buttons ctrl;ctrl.act=ctrl.add=true;auto to=[&](double x,double z){t.step(ctrl,t.aim(x,z));t.step({},t.aim(x,z));};
     to(50,0);CHECK(t.said.empty()&&t.refused==0&&t.e.draft().checkpoints.empty());   // nothing chosen: said, nothing done
     t.press(&Buttons::act,t.aim(50,0));to(250,0);const auto& c=t.e.draft().checkpoints;
     CHECK(c.size()==6&&c[0].at.x==50&&c[1].at.x==90&&c[5].at.x==250&&c[5].name=="CP 6"&&t.e.selected().size()==6&&t.e.inRow()==6&&t.refused==0);
     CHECK(t.e.apply("set row 3",{},t.now+5000).ok&&c.size()==3&&c[1].at.x==150&&c[2].at.x==250&&c[2].name=="CP 3");
     to(50,120);CHECK(c.size()==4&&c[3].at.x==50&&c[3].at.z==120);                       // the same row to another end
     t.press(&Buttons::undo,t.aim(300,0));t.press(&Buttons::undo,t.aim(300,0));CHECK(c.size()==6);t.press(&Buttons::undo,t.aim(300,0));CHECK(c.size()==1&&c[0].at.x==50);
     // An undo leaves nothing chosen that is not there; set out in a circle it is no row any more, and its number is the first setting while it is one.
     t.press(&Buttons::redo,t.aim(300,0));t.press(&Buttons::redo,t.aim(300,0));CHECK(c.size()==3);t.e.apply("sel "+c[2].id,{},t.now);t.press(&Buttons::undo,t.aim(300,0));t.press(&Buttons::undo,t.aim(300,0));CHECK(c.size()==1&&t.e.selected().empty());
     t.e.apply("sel "+c[0].id,{},t.now);to(250,0);CHECK(t.e.inRow()==6&&t.seen().settings.front().more=="set row 7");t.e.apply("set arrange ring",{},t.now);CHECK(!t.e.inRow()&&t.e.selected().size()==6);
     t.press(&Buttons::undo,t.aim(300,0));t.press(&Buttons::undo,t.aim(300,0));t.e.apply("sel "+c[0].id,{},t.now);
     CHECK(!t.e.apply("row 50 10 0.5",{},t.now).ok&&t.e.apply("sel start",{},t.now).ok&&!t.e.canRow()&&!t.e.apply("row 90 10 0",{},t.now).ok);}
    // A controller has no Ctrl: its copy button held makes the row, once; let go early it is a copy, as ever, and so it is where no row can be.
    {Bench t;Buttons y;y.copy=y.slow=true;const auto& c=t.e.draft().checkpoints;t.press(&Buttons::act,t.aim(50,0));
     auto hold=[&](double x,double z,uint64_t ms){const uint64_t until=t.now+ms;while(t.now<until)t.step(y,t.aim(x,z));t.step({},t.aim(x,z));};
     hold(120,0,200);CHECK(c.size()==2&&c[1].at.x==120&&!t.e.inRow()&&t.refused==0);
     hold(280,0,2000);CHECK(c.size()==6&&t.e.inRow()==5&&c[5].at.x==280&&t.refused==0);}
    // Scenery is turned the way of the row and stands end to end; enemies come in groups with a way between them, as many as there is room for.
    {Bench t;t.hand.hold("look:camp_tent");t.press(&Buttons::act,t.aim(50,0));const auto was=t.e.draft().objects[0].yaw;Buttons ctrl;ctrl.act=ctrl.add=true;t.step(ctrl,t.aim(50,60));t.step({},t.aim(50,60));
     const auto& o=t.e.draft().objects;const double wide=scenerykinds::find(o[0].structure)->w*.099;CHECK(o.size()==size_t(std::lround(60/wide)+1)&&t.refused==0&&o[0].yaw==270);
     for(size_t i=0;i<o.size();++i)CHECK(std::abs(o[i].spawn.at.x-50)<.5&&std::abs(o[i].spawn.at.z-double(i)*wide)<.6);
     t.press(&Buttons::undo,t.aim(300,0));CHECK(o.size()==1&&o[0].yaw==was);}
    {Bench t;t.hand.hold("mule");t.press(&Buttons::act,t.aim(50,0));CHECK(t.e.apply("row 450 10 0 60",{},t.now).ok&&t.e.draft().objects.size()==60);
     t.press(&Buttons::undo,t.aim(300,0));CHECK(t.e.draft().objects.size()==1);t.hand.hold("truck");t.press(&Buttons::act,t.aim(0,50));CHECK(t.e.apply("row 200 10 50",{},t.now).ok&&jobs::vehiclesOf(t.e.draft())==vehiclekinds::Most);}
    // A gate floats before him and needs no ground: press, fly on, press. Taken by its ring it is carried through the air, up and down too, as one step of undo.
    {Bench t;const auto& c=t.e.draft().checkpoints;t.hand.hold("gate");CHECK(t.hand.item()==scene::Gate);auto air=[&](double x,double z,unsigned yaw,unsigned tilt,unsigned up,const std::string& thing=""){Aim a;a.at={x,10,z};a.thing=thing;a.air={true,{x,10,z},yaw,tilt,up};return a;};
     CHECK(t.hand.hints(air(0,0,0,0,40),t.seen(),false).able);for(int i=1;i<=3;++i)t.press(&Buttons::act,air(0,100*i,0,i==2?20:0,unsigned(40*i)));
     CHECK(c.size()==3&&t.refused==0&&t.e.valid()&&c[1].gate.on&&c[1].gate.tilt==20&&c[1].gate.up==80&&c[2].gate.up==120&&c[2].at.z==300&&c[2].radius==gate::RadiusDefault&&jobs::wild(t.e.draft()));
     Buttons hold;hold.act=true;t.step(hold,air(0,200,0,20,80,"c2"));t.step(hold,air(.2,200,0,20,80,"c2"));CHECK(t.e.selected()==std::vector<std::string>{"c2"}&&c[1].at.x==0);
     for(int i=1;i<=20;++i)t.step(hold,air(2*i,200,90,0,unsigned(80+2*i)),100);t.step({},air(40,200,90,0,120));
     CHECK(c[1].at.x>=38&&c[1].gate.up>=116&&c[1].gate.up<=120&&c[1].gate.yaw==0&&t.refused==0);t.press(&Buttons::undo,air(0,900,0,0,40));CHECK(c[1].at.x==0&&c[1].gate.up==80);
     // Its settings: on the ground and back, higher, steeper; an ordinary checkpoint has one of them.
     t.e.apply("sel c2",{},t.now);auto has=[&](const std::string& l){for(auto& r:creator::settings(t.e))if(r.less==l||r.more==l)return true;return false;};
     CHECK(has("set air 0")&&has("set lift 900")&&has("set tilt 25")&&has("set yaw 15"));CHECK(t.e.apply("set air 0",{},t.now+9000).ok&&!c[1].gate.on&&t.e.apply("sel c2",{},t.now).ok&&has("set air 1")&&!has("set tilt 5"));
     // What is drawn: the ring of each stands at its height, the one in the hand before him.
     creator::Painter p;creator::View v;v.editor=&t.e;v.hand=&t.hand;v.aim=air(0,500,0,0,60);const auto s=p.paint(v);double high=0;for(auto& l:s.lines)for(auto& q:l.points)high=std::max(high,q[2]);CHECK(high>=10+120+gate::RadiusDefault&&high<10+120+gate::RadiusDefault*1.3);
     bool named=false;for(auto& l:s.labels)named|=l.text=="Checkpoint 3"&&l.at[2]==130;CHECK(named);}
    // Where it floats: 45 m before him, nearer and standing on the ground where that is in the way; gone through the way he looks, up or down.
    {auto level=[](double,double,double){return 10.;};const double k=std::sqrt(.5);auto p=gate::ahead({0,60,0},{0,0,1},gate::Ahead,std::nullopt,12,level);CHECK(p.at.z==45&&p.at.y==10&&p.up==50&&p.yaw==0&&p.tilt==0);
     p=gate::ahead({0,60,0},{k,k,0},gate::Ahead,std::nullopt,12,level);CHECK(p.yaw==90&&p.tilt==45&&p.up==82&&std::fabs(p.at.x-31.8)<.1);p=gate::ahead({0,60,0},{0,-k,k},gate::Ahead,std::nullopt,12,level);CHECK(p.yaw==180&&p.tilt==45);
     p=gate::ahead({0,15,0},{0,-.1,.995},gate::Ahead,20.,12,level);CHECK(p.up==12&&std::fabs(p.at.z-19.9)<.1&&p.tilt==0);}
    // A sky race, whole: eight of them, a truck that flies, and it can be played.
    {Bench t;for(auto& p:creator::parts("start:sky")){if(!p.what.empty())for(auto& l:creator::lines(p,creator::spot(p,{0,10,0},90),90))CHECK(t.e.apply(l,{},6).ok);for(auto& l:p.then)CHECK(t.e.apply(l,{},6).ok);}
     const auto& d=t.e.draft();CHECK(t.e.valid()&&d.checkpoints.size()==8&&d.checkpoints[0].gate.yaw==90&&d.checkpoints[2].gate.yaw==180&&d.checkpoints[2].gate.up==70&&d.checkpoints[0].at.x>250&&d.modes.front()==jobs::Mode::Race&&jobs::vehiclesOf(d)==1&&d.objects[0].machine.jets==30&&d.objects[0].machine.wings&&d.objects[0].yaw==90);}
    // The floor is tar, whole: slabs in the sky a leap apart, each higher than the one before.
    {Bench t;for(auto& p:creator::parts("start:tar")){if(!p.what.empty())for(auto& l:creator::lines(p,creator::spot(p,{0,10,0},0),0))CHECK(t.e.apply(l,{},6).ok);for(auto& l:p.then)CHECK(t.e.apply(l,{},6).ok);}
     const auto& d=t.e.draft();CHECK(t.e.valid()&&d.tar.on&&jobs::outlastOf(d)&&d.powers.leap==80&&d.objects.size()==13&&jobs::signsOf(d)==1&&d.objects[12].sign.text=="Do not touch|the ground"&&d.objects[12].lift==30);for(size_t i=1;i<12;++i){const auto &a=d.objects[i-1],&b=d.objects[i];const double far=route::ground(a.spawn.at,b.spawn.at);CHECK(far>30&&far<60&&b.lift-a.lift==120);}
     bool tar=false,last=false;for(auto& r:creator::settings((t.e.apply("sel none",{},7),t.e))){tar|=r.look.label=="It rises"&&r.look.value=="12 m/min";last|=r.look.label=="Last one standing"&&r.look.on;}CHECK(tar&&last);}
    // The other wild ones, whole: each can be played as it is placed.
    for(const char* id:{"start:ride","start:monster","start:cannon","start:train","start:flood"}){Bench t;for(auto& p:creator::parts(id)){if(!p.what.empty())for(auto& l:creator::lines(p,creator::spot(p,{0,10,0},0),0))CHECK(t.e.apply(l,{},6).ok);for(auto& l:p.then)CHECK(t.e.apply(l,{},6).ok);}
     const auto& d=t.e.draft();CHECK(t.e.valid()&&jobs::wild(d));unsigned led=0,cannons=0,wagons=0;for(auto& o:d.objects){led+=o.spawn.options.has("lead");cannons+=o.force=="cannon";wagons+=o.machine.train;}
     const std::string is=id;CHECK(led==(is=="start:ride"||is=="start:monster"?1u:0u)&&cannons==(is=="start:cannon"?3u:0u)&&wagons==(is=="start:train"?10u:0u));if(is=="start:monster")CHECK(d.objects.size()==12&&jobs::gearOf(d)==6&&t.e.valid());if(is=="start:ride")CHECK(d.checkpoints.size()==6-1);if(is=="start:flood")CHECK(d.tar.spread==400&&d.checkpoints.size()==4&&jobs::vehiclesOf(d)==4);}
    // The sides of the server against each other, whole: the same way and the same things for each of the three.
    {Bench t;for(auto& p:creator::parts("start:sides")){if(!p.what.empty())for(auto& l:creator::lines(p,creator::spot(p,{0,10,0},0),0))CHECK(t.e.apply(l,{},6).ok);for(auto& l:p.then)CHECK(t.e.apply(l,{},6).ok);}
     const auto& d=t.e.draft();const auto* p=jobs::pointsOf(d);CHECK(t.e.valid()&&p&&p->factions&&p->sides==3&&p->cases==400&&p->seconds==720&&d.modes.front()==jobs::Mode::Race&&jobs::formatOf(d)==8);
     unsigned zones=0,own=0;std::array<double,3> far{};for(auto& a:d.areas){zones+=a.capture;own+=a.side!=0;if(a.side)for(auto& z:d.areas)if(z.capture)far[a.side-1]+=route::ground(a.at,z.at);}
     CHECK(zones==4&&own==3&&std::fabs(far[0]-far[1])<1&&std::fabs(far[0]-far[2])<1&&jobs::vehiclesOf(d)==3);
     bool own2=false;for(auto& r:creator::settings((t.e.apply("sel none",{},7),t.e)))own2|=r.look.label=="Teams"&&r.look.value=="The sides of the server";CHECK(own2&&t.e.apply("set teams 2",{},7).ok&&!jobs::pointsOf(t.e.draft())->factions);}
    // A shoot-out, whole: a base for each side and the same weapons in both; bases by hand make sides of a match.
    {Bench t;for(auto& p:creator::parts("start:shootout")){if(!p.what.empty())for(auto& l:creator::lines(p,creator::spot(p,{0,10,0},0),0))CHECK(t.e.apply(l,{},6).ok);for(auto& l:p.then)CHECK(t.e.apply(l,{},6).ok);}
     const auto& d=t.e.draft();const auto* p=jobs::pointsOf(d);CHECK(t.e.valid()&&jobs::shoots(d)&&d.modes==std::vector<jobs::Mode>{jobs::Mode::Hostile}&&p&&p->sides==2&&p->cases==200&&p->back==5&&d.areas.size()==2&&d.areas[0].side==1&&d.areas[1].side==2&&jobs::formatOf(d)==6);
     std::map<std::string,int> near;for(auto& o:d.objects)if(cargokinds::own(o.cargo)&&std::abs(o.spawn.at.z)>30)near[o.cargo]+=o.spawn.at.z<0?1:-1;CHECK(near.size()==4);for(auto& n:near)CHECK(n.second==0);
     auto shown=[&](const std::string& label){for(auto& r:creator::settings((t.e.apply("sel none",{},7),t.e)))if(r.look.label==label)return r.look.value;return std::string();};CHECK(shown("Played as")=="A shoot-out"&&shown("Teams")=="Two");
     CHECK(!t.e.apply("set points 0",{},8).ok);CHECK(t.e.apply("set mode race",{},9).ok);CHECK(!jobs::shoots(d)&&jobs::formatOf(d)==6);CHECK(!t.e.valid()&&!t.e.errors().empty()&&t.e.errors()[0].find("nothing gives points")!=std::string::npos);}   // where nobody is shot, bases and arms alone are no match
    // A favour, whole: somebody asks, and what waits in the camp is another thing with every answer. Their words are written row by row, as he would.
    {Bench t;std::vector<std::string> made;for(auto& p:creator::parts("start:favour")){if(!p.what.empty()){for(auto& l:creator::lines(p,creator::spot(p,{0,10,0},0),0))CHECK(t.e.apply(l,{},6).ok);made.push_back(t.e.selected().empty()?std::string():t.e.selected()[0]);}
        for(auto l:p.then){if(const auto n=l.find('@');n!=std::string::npos)l=l.substr(0,n)+made[size_t(std::atoi(l.c_str()+n+1))];CHECK(t.e.apply(l,{},6).ok);}}
     const auto& d=t.e.draft();CHECK(t.e.valid()&&jobs::peopleOf(d)==2&&jobs::formatOf(d)==6&&std::count_if(d.objects.begin(),d.objects.end(),[](auto& o){return o.cargo=="chemicals";})==2);std::string who;for(auto& o:d.objects)if(!o.person.empty()&&!o.talk.answers.empty())who=o.id;CHECK(!who.empty()&&scenejob::mustTalk(d,who));
     size_t first=0,second=0;for(auto& g:d.triggers)if(g.when.kind==jobs::WhenKind::Talk&&g.when.ref==who)for(auto& a:g.actions)if(a.kind==jobs::ActionKind::Spawn)(g.when.answer==1?first:second)+=a.count;CHECK(first==6&&second==2&&scenejob::lightAt(d,who+"#2")=="night"&&scenejob::lightAt(d,who+"#1").empty()&&!scenejob::messageOf(d,who+"#1").empty()&&!scenejob::messageOf(d,who+"#2").empty());}
    // Somebody who leads the way, whole: along seven points between three places where BTs are, never into one of them, with a light, waiting for whoever sent them.
    {Bench t;std::vector<std::string> made;for(auto& p:creator::parts("start:guide")){if(!p.what.empty()){for(auto& l:creator::lines(p,creator::spot(p,{0,10,0},0),0)){const auto r=t.e.apply(l,{},6);CHECK(r.ok);if(!r.ok)std::printf("%s: %s\n",l.c_str(),r.text.c_str());}made.push_back(t.e.selected().empty()?std::string():t.e.selected()[0]);}
        for(auto l:p.then){if(const auto n=l.find('@');n!=std::string::npos)l=l.substr(0,n)+made[size_t(std::atoi(l.c_str()+n+1))];const auto r=t.e.apply(l,{},6);CHECK(r.ok);if(!r.ok)std::printf("%s: %s\n",l.c_str(),r.text.c_str());}}
     const auto& d=t.e.draft();CHECK(t.e.valid());if(!t.e.valid()&&!t.e.errors().empty())std::puts(t.e.errors()[0].c_str());const jobs::Object* g=nullptr;for(auto& o:d.objects)if(!o.person.empty())g=&o;CHECK(g&&g->walks.guides&&g->walks.told&&g->walks.answer==1&&g->shine=="warm"&&scenejob::mustGet(d,g->id)=="finish"&&d.paths.size()==1&&d.paths[0].decoded.size()==8&&d.paths[0].mode==jobs::PathMode::Once&&scenejob::lightAt(d,g->id+"#1")=="dark");
     double least=1e9;int places=0;for(auto& o:d.objects)if(!o.fixed()&&o.spawn.spawn=="btarea"){++places;for(size_t i=1;i<d.paths[0].decoded.size();++i)for(double k=0;k<=1;k+=.05){const auto &a=d.paths[0].decoded[i-1],&b=d.paths[0].decoded[i];least=std::min(least,std::hypot(a.x+(b.x-a.x)*k-o.spawn.at.x,a.z+(b.z-a.z)*k-o.spawn.at.z)-double(o.spawn.spread));}}
     if(places!=3||least<6)std::printf("places %d least %.1f\n",places,least);CHECK(places==3&&least>=6);}
    // Somebody to bring home, whole: they come along with the first answer, the camp hears it, and the job is done once they are there; a guard goes round the house.
    {Bench t;std::vector<std::string> made;for(auto& p:creator::parts("start:home")){if(!p.what.empty()){for(auto& l:creator::lines(p,creator::spot(p,{0,10,0},0),0)){const auto r=t.e.apply(l,{},6);CHECK(r.ok);if(!r.ok)std::printf("%s: %s\n",l.c_str(),r.text.c_str());}made.push_back(t.e.selected().empty()?std::string():t.e.selected()[0]);}
        for(auto l:p.then){if(const auto n=l.find('@');n!=std::string::npos)l=l.substr(0,n)+made[size_t(std::atoi(l.c_str()+n+1))];const auto r=t.e.apply(l,{},6);CHECK(r.ok);if(!r.ok)std::printf("%s: %s\n",l.c_str(),r.text.c_str());}}
     const auto& d=t.e.draft();CHECK(t.e.valid()&&jobs::peopleOf(d)==3&&jobs::signsOf(d)==1&&d.paths.size()==1&&d.paths[0].decoded.size()==4);if(!t.e.valid()&&!t.e.errors().empty())std::puts(t.e.errors()[0].c_str());
     std::string lost,guard;for(auto& o:d.objects){if(o.walks.as=="along")lost=o.id;if(o.walks.as=="route")guard=o.id;}CHECK(!lost.empty()&&!guard.empty()&&scenejob::mustGet(d,lost)=="finish"&&scenejob::messageOf(d,lost+"#4")=="Home. Both of you."&&scenejob::lightAt(d,lost+"#1")=="evening");
     size_t come=0;for(auto& g:d.triggers)if(g.when.kind==jobs::WhenKind::Talk&&g.when.ref==lost)for(auto& a:g.actions)if(a.kind==jobs::ActionKind::Spawn)come+=a.count;CHECK(come==5&&jobs::opening(d).size()==2);}
    {Bench t;t.e.apply("put checkpoint 300 10 0",{},1);CHECK(t.e.apply("put folk:doctor 20 10 0",{},2).ok);uint64_t now=1000;
     auto at=[&](const std::string& label){const auto l=creator::settings(t.e);for(size_t i=0;i<l.size();++i)if(l[i].look.label==label)return i;return size_t(99);};
     auto say=[&](const std::string& label,const std::string& text){const size_t i=at(label);CHECK(i<99);const auto l=creator::settings(t.e);CHECK(!l[i].write.empty()&&l[i].less.empty()&&l[i].more.empty());CHECK(t.e.apply("set field "+l[i].write,{},now+=1000).ok&&t.e.writing().text==(l[i].look.changed?l[i].help:std::string()));CHECK(t.e.apply("write "+text,{},now+=1000).ok);};
     CHECK(at("Asks for an answer")==99&&at("Has to be talked to")==99);say("Says","Hold still.");CHECK(at("And then")<99&&at("Asks for an answer")<99&&at("Has to be talked to")<99&&at("When")==99);say("And then","Does it hurt?");CHECK(at("Then")<99);
     say("Asks for an answer","Yes");say("Another answer","No");CHECK(at("When")<99&&at("Answer 2")<99);say("Calls out","Next!");const auto& p=*jobs::personOf(t.e.draft(),t.e.selected()[0]);CHECK(p.talk.lines.size()==2&&p.talk.answers==(std::vector<std::string>{"Yes","No"})&&p.talk.call=="Next!");
     // Right or N on a row of words asks for them.
     {const size_t row=at("Says");for(int i=0;i<30&&t.hand.row()!=row;++i){Buttons n;n.fewer=true;t.hand.step(n,t.aim(20,0),t.seen(),now+=1000);t.hand.step({},t.aim(20,0),t.seen(),now+=1000);}CHECK(t.hand.row()==row);Buttons b;b.write=true;const auto o=t.hand.step(b,t.aim(20,0),t.seen(),now+=1000);CHECK(o.write&&o.lines.size()==1&&o.lines[0]=="set field say1");t.hand.step({},t.aim(20,0),t.seen(),now+=1000);Buttons r;r.next=true;const auto q=t.hand.step(r,t.aim(20,0),t.seen(),now+=1000);CHECK(q.write&&q.lines.size()==1&&q.lines[0]=="set field say1");}
     say("Says","");CHECK(jobs::personOf(t.e.draft(),t.e.selected()[0])->talk.lines.size()==1&&t.e.valid());}
    // Somebody who walks: what is asked of them changes with how they do it, and every row says what it does; where they have to get is one of the places there are.
    {Bench t;CHECK(t.e.apply("put person:guard 20 10 0",{},2).ok);uint64_t now=1000;const std::string who=t.e.selected()[0];const auto go=[&](const std::string& l){return t.e.apply(l,{},now+=2000).ok;};
     const auto row=[&](const std::string& label)->std::optional<creator::Setting>{for(auto& r:creator::settings(t.e))if(r.look.label==label)return r;return std::nullopt;};const auto has=[&](std::initializer_list<const char*> l){for(auto* s:l)if(!row(s))return false;return true;};const auto none=[&](std::initializer_list<const char*> l){for(auto* s:l)if(row(s))return false;return true;};
     const auto more=[&](const std::string& label){const auto r=row(label);CHECK(r&&!r->more.empty()&&!r->help.empty());CHECK(go(r->more));};const auto g=[&]()->const walkkinds::Walks&{return jobs::personOf(t.e.draft(),who)->walks;};
     CHECK(has({"Walks"})&&none({"How far","How quick","At the end of it","Rests there","Sets out","Has to get to","When","The job"})&&row("Walks")->look.value=="Stays here");
     more("Walks");CHECK(g().as=="about"&&has({"How far","How quick","The job","When"})&&none({"Rests there","Sets out","Has to get to"}));more("How far");CHECK(g().within==10);more("How quick");CHECK(g().pace=="hurry");
     more("Walks");CHECK(g().as=="route"&&has({"How quick","At the end of it","Rests there"})&&none({"How far"})&&row("At the end of it")->look.value=="Round again");more("At the end of it");more("At the end of it");CHECK(t.e.draft().paths[0].mode==jobs::PathMode::Once);more("Rests there");CHECK(g().wait==5);
     CHECK(none({"Waits for you"})&&has({"Carries a light"}));more("Carries a light");CHECK(jobs::personOf(t.e.draft(),who)->shine=="warm");
     more("Walks");CHECK(!g().any());                                            // nothing to say: nobody can take them along
     CHECK(go("put finish 500 10 0")&&go("put checkpoint 300 10 0")&&go("sel "+who)&&go("set field say1")&&go("write Take me with you.")&&go("set field answer1")&&go("write Come along"));for(int i=0;i<3;++i)more("Walks");
     CHECK(g().as=="along"&&has({"Sets out","Has to get to","When"})&&none({"How quick","How far"})&&row("Has to get to")->look.value=="The delivery point"&&row("Sets out")->look.value=="Once they were heard out"&&t.e.valid());more("Sets out");CHECK(g().answer==1);more("Has to get to");CHECK(scenejob::mustGet(t.e.draft(),who)==t.e.draft().checkpoints[0].id);
     more("When");more("When");CHECK(t.e.heed()==personkinds::There&&row("When")->look.value=="They are there");more("The job");CHECK(scenejob::ending(t.e.draft(),who+"#4")==1&&t.e.valid());
     for(auto& r:creator::settings(t.e))CHECK(!r.help.empty());
     CHECK(go("set walks route")&&go("set heed 0")&&has({"Waits for you"})&&row("Waits for you")->look.on);}   // sent off with an answer they lead the way
    // A camera is placed where he looks from, whatever he points at, once; it is linked like everything else, and it can be taken again from here.
    {Bench t;t.e.apply("put checkpoint 300 10 0",{},1);CHECK(t.e.apply("put mule 60 10 0",{},1).ok&&t.e.apply("sel none",{},1).ok);const std::string had=t.hand.item();t.hand.hold("camera");CHECK(t.hand.item()=="camera");
     auto aim=t.aim(60,0);aim.from={10,40,-20};aim.at={10,30,80};aim.thing=t.e.draft().objects[0].id;Buttons b;b.act=true;const auto o=t.hand.step(b,aim,t.seen(),1000);CHECK(o.lines.size()==1&&o.lines[0]=="put camera 10.00 40.00 -20.00 0 -6"&&t.hand.item()==had);t.hand.step({},aim,t.seen(),1100);
     CHECK(t.e.apply(o.lines[0],{},1200).ok);const auto& d=t.e.draft();const auto cam=t.e.selected()[0];const auto* c=&d.objects.back();CHECK(c->camera&&c->id==cam&&c->yaw==0&&c->tilt==-6&&c->spawn.at.y==40&&jobs::formatOf(d)==6&&jobs::opening(d).size()==1&&t.e.valid());
     auto h=t.hand.hints(aim,t.seen(),false);aim.stays=true;aim.thing=cam;t.e.apply("sel none",{},1300);h=t.hand.hints(aim,t.seen(),false);CHECK(h.action=="Choose");Buttons a;a.act=true;t.hand.step(a,aim,t.seen(),2000);aim.at.x=60;const auto drag=t.hand.step(a,aim,t.seen(),2200);CHECK(drag.lines.empty());t.hand.step({},aim,t.seen(),2300);
     // Its picture, told by an area for each who gets there, once; by a person for whoever was told; and part of the opening again.
     t.e.apply("put area 100 10 0",{},3000);const auto area=t.e.selected()[0];CHECK(t.e.apply("link "+cam,{},3100).ok&&jobs::opening(d).empty()&&d.triggers.back().who==jobs::Who::Each&&d.triggers.back().once&&d.triggers.back().actions[0].kind==jobs::ActionKind::Show&&scenejob::brings(d,area,cam));
     CHECK(t.e.apply("link "+cam,{},3200).ok&&jobs::opening(d).size()==1&&!scenejob::brings(d,area,cam));t.e.apply("put folk:doctor 20 10 0",{},3300);const auto who=t.e.selected()[0];t.e.apply("set field say1",{},3400);t.e.apply("write Look over there.",{},3500);
     CHECK(t.e.apply("link "+cam,{},3600).ok&&d.triggers.back().who==jobs::Who::First&&scenejob::brings(d,who,cam)&&t.e.valid());
     auto row=[&](const std::string& n){for(auto& r:creator::settings(t.e))if(r.look.label==n)return r;return creator::Setting{};};t.e.apply("sel "+cam,{},3700);CHECK(row("When").look.value=="When it is told"&&row("Show it").more=="film"&&t.e.apply("film",{},3800).effect==jobeditor::Effect::Film&&t.e.apply("film",{},3800).file==cam);
     CHECK(row("Words").write=="words"&&t.e.apply("set field words",{},3900).ok&&t.e.writing().most==shotkinds::TextMax&&t.e.apply("write Their camp.",{},4000).ok&&row("Words").look.value=="Their camp."&&d.objects[1].shot.text=="Their camp.");
     CHECK(t.e.apply("view 1 50 2 190 12",{},4100).ok);for(auto& x:d.objects)if(x.id==cam)CHECK(x.yaw==190&&x.tilt==12&&x.spawn.at.y==50&&x.shot.text=="Their camp.");
     t.e.apply("sel "+cam,{},4200);t.e.apply("del",{},4300);CHECK(!scenejob::brings(d,who,cam)&&t.e.valid()&&!t.e.apply("film",{},4400).ok);t.e.apply("undo",{},4500);CHECK(jobs::camerasOf(d)==1);
     for(int i=0;i<60;++i)t.e.apply("put camera "+std::to_string(i)+" 40 0 10 -5",{},5000+i);CHECK(jobs::camerasOf(d)==shotkinds::Most&&t.e.valid());}
    // A sign: words where he points, their front towards him; its rows; the next one is like the last but for what it says; an arrow points away from him.
    {Bench t;auto row=[&](const std::string& n){for(auto& r:creator::settings(t.e))if(r.look.label==n)return r;return creator::Setting{};};const auto& d=t.e.draft();uint64_t now=1000;auto go=[&](const std::string& l){return t.e.apply(l,{},now+=2000).ok;};
     go("put checkpoint 300 10 0");go("sel none");t.hand.hold("sign");creator::Painter p;creator::View v;v.editor=&t.e;v.hand=&t.hand;v.aim=t.aim(20,0);{const auto s=p.paint(v);CHECK(s.signs.size()==1&&s.signs[0].text==signkinds::Fresh&&s.signs[0].open<1&&s.signs[0].at[2]==12.5);}   // in the hand it is seen as it will be
     t.press(&Buttons::act,t.aim(20,0));CHECK(t.refused==0&&jobs::signsOf(d)==1&&d.objects[0].sign.text==signkinds::Fresh&&d.objects[0].sign.turns&&d.objects[0].yaw==180&&d.objects[0].lift==25&&jobs::formatOf(d)==6&&t.e.valid());
     CHECK(t.e.writing().what=="What the sign says"&&t.e.writing().text.empty()&&t.e.writing().most==signkinds::TextMax&&!go("write ")&&!go("write | |")&&go("write Down here|and mind the tar")&&t.e.writing().text=="Down here|and mind the tar"&&d.objects[0].name.empty());
     CHECK(row("It says").write=="words"&&row("It says").look.value=="Down here|and mind the tar"&&row("Looks like").look.value=="Letters of light"&&row("Colour").look.value=="Blue"&&row("Letters").look.value=="0.5 m"&&row("Height").look.value=="2.5 m"&&row("Stands still").look.toggle&&!row("Stands still").look.on&&row("Facing").look.label.empty());
     CHECK(go("set look board")&&go("set tint red")&&go("set letters 30")&&go("set lift 100")&&go("set stands 1")&&d.objects[0].sign==(signkinds::Sign{"Down here|and mind the tar",signkinds::Look::Board,4,30,false})&&d.objects[0].lift==100&&row("Facing").look.value=="180\xc2\xb0"&&row("Letters").look.value=="3.0 m");
     CHECK(!go("set look neon")&&!go("set tint pink")&&!go("set letters 0")&&!go("set letters 101")&&!go("set lift 2001")&&!go("set stands 2")&&go("size 30")&&t.e.valid());
     CHECK(go("set look arrow")&&d.objects[0].yaw==0&&d.objects[0].sign.turns&&row("Stands still").look.label.empty()&&row("Facing").help=="Which way it points."&&go("set yaw 90")&&d.objects[0].yaw==90);
     go("sel none");t.press(&Buttons::act,t.aim(60,0));CHECK(jobs::signsOf(d)==2&&d.objects[1].sign.look==signkinds::Look::Arrow&&d.objects[1].sign.tint==4&&d.objects[1].sign.size==30&&d.objects[1].lift==100&&d.objects[1].sign.text==signkinds::Fresh&&d.objects[1].yaw==0);
     {v.aim=t.aim(200,0);const auto s=p.paint(v);CHECK(s.signs.size()==3&&s.signs[0].text=="Down here|and mind the tar"&&s.signs[0].at[2]==20&&s.signs[0].yaw==90&&s.signs[1].look==2);}
     CHECK(go("dup 100 10 0")&&jobs::signsOf(d)==3&&go("set look light")&&d.objects[2].yaw==180);scene::Scene s;s.load(t.e.things());CHECK(s.pick({100,60,-30},{100,20,0},2)==d.objects[2].id);   // up there, where the words are
     for(int i=0;i<130;++i)go("put sign "+std::to_string(i)+" 10 60 0");CHECK(jobs::signsOf(d)==signkinds::Most&&t.e.valid()&&!go("put sign 1 10 1"));}
    // Things to pick up: placed, their rows, what follows once a colour is collected, how many of them the job needs; and the two ready jobs of them.
    {Bench t;auto row=[&](const std::string& n){for(auto& r:creator::settings(t.e))if(r.look.label==n)return r;return creator::Setting{};};const auto& d=t.e.draft();uint64_t now=1000;auto go=[&](const std::string& l){return t.e.apply(l,{},now+=2000).ok;};
     t.hand.hold("pick:crystal");t.press(&Buttons::act,t.aim(20,0));CHECK(t.refused==0&&jobs::picksOf(d)==1&&t.e.valid()&&d.objects[0].lift==11&&d.objects[0].tint=="gold"&&d.objects[0].worth==5&&!d.objects[0].back&&scenejob::toCollect(d)==0u);   // one crystal, and there is a job
     CHECK(row("What it is").look.value=="Crystal"&&row("Colour").look.value=="Gold"&&row("Comes back after").look.value=="Never"&&row("Height").look.value=="1.1 m"&&row("Worth").look.label.empty()&&row("Then the job").look.value=="Goes on"&&row("Shows a message").write=="then");
     CHECK(go("set tint red")&&go("set lift 30")&&go("set returns 20")&&d.objects[0].tint=="red"&&d.objects[0].lift==30&&d.objects[0].back==20&&!go("set tint pink")&&!go("set lift -1")&&!go("set returns 700"));
     CHECK(go("put pick:crystal 30 10 0")&&d.objects[1].tint=="red"&&d.objects[1].lift==30&&d.objects[1].back==20&&go("set returns 0")&&!d.objects[1].back&&go("put pick:crystal 40 10 0")&&go("set tint blue")&&go("set returns 0")&&jobs::crystalsOf(d,"red")==2&&jobs::crystalsOf(d)==3);
     // The rules: all of them, some, none, and of one colour. Where one comes back there can be more than there are.
     CHECK(go("sel none")&&row("Crystals to collect").look.value=="All 3"&&go("set collect 2")&&row("Crystals to collect").look.value=="2 of 3"&&scenejob::toCollect(d)==2u&&go("set collect 9")&&scenejob::toCollect(d)==9u&&go("set collectof red")&&row("Of which colour").look.value=="Red"&&t.e.valid());
     CHECK(go("set collect 0")&&!scenejob::toCollect(d)&&row("Crystals to collect").look.value=="None"&&go("put checkpoint 200 10 0")&&!scenejob::toCollect(d)&&go("sel none")&&go("set collect 3")&&scenejob::toCollect(d)==0u&&d.stages[0].objectives.size()==2&&!go("set collectof green"));
     CHECK(go("set points 100")&&jobs::pointsOf(d)&&d.stages[0].objectives.size()==1&&go("sel "+d.objects[1].id)&&row("Worth").look.value=="5 points"&&go("set worth 25")&&d.objects[1].worth==25&&go("sel none")&&!go("set collect 1")&&go("set points 0")&&scenejob::toCollect(d)==0u&&t.e.valid());
     // Any of the red ones stands for all of them.
     const auto red1=d.objects[0].id,red2=d.objects[1].id,blue=d.objects[2].id;CHECK(go("put mule 90 10 0")&&go("sel "+red2)&&row("Collected").look.label.empty());const auto mule=d.objects[3].id;CHECK(go("link "+mule)&&d.triggers.back().when.kind==jobs::WhenKind::Crystals&&d.triggers.back().when.ref=="red"&&scenejob::brings(d,red1,mule)&&!scenejob::brings(d,blue,mule)&&row("Collected").look.value=="All 2");
     CHECK(go("set enough 1")&&d.triggers.back().when.cases==1&&row("Collected").look.value=="1 of them"&&go("sel "+red1)&&go("link "+mule)&&!scenejob::brings(d,red1,mule)&&go("link "+mule)&&t.e.valid());
     CHECK(go("set field then")&&t.e.writing().most==jobs::MessageMax&&go("write They heard that.")&&scenejob::messageOf(d,red2)=="They heard that."&&row("Shows a message").look.value=="They heard that."&&go("set ending 1")&&scenejob::ending(d,red2)==1&&go("set ending 0")&&go("set light night")&&scenejob::lightAt(d,red2)=="night"&&t.e.valid());
     CHECK(go("put scenery:mnmd_wall_p005 120 10 0")&&go("set moves slide")&&go("sel "+blue)&&go("link "+d.objects[4].id)&&d.triggers.back().once&&scenejob::brings(d,blue,d.objects[4].id));
     // All of a colour gone: what followed goes with them, and who came then comes by himself again.
     CHECK(go("sel "+blue)&&go("del")&&!jobs::crystalsOf(d,"blue")&&t.e.valid());for(auto& g:d.triggers)CHECK(g.when.ref!="blue");CHECK(go("sel "+red1)&&go("set look pick:leap")&&d.objects[0].pick=="pick:leap"&&d.objects[0].tint.empty()&&row("What it is").look.value=="Big leaps"&&row("Comes back after").look.value=="20 s"&&row("Colour").look.label.empty());
     CHECK(row("Only for whoever is first").look.label.empty()&&go("sel none")&&go("set mode race")&&go("sel "+red1)&&row("Only for whoever is first").look.toggle&&!row("Only for whoever is first").look.on&&go("set first 1")&&d.objects[0].first&&go("link "+mule)&&d.triggers.back().when.kind==jobs::WhenKind::Picked&&t.e.valid());
     CHECK(go("sel "+red2)&&go("row 70 10 0 6")&&jobs::crystalsOf(d,"red")==6&&t.e.valid());for(int i=0;i<310;++i)t.e.apply("put pick:crystal "+std::to_string(i)+" 10 60",{},now+=10);CHECK(jobs::picksOf(d)==pickkinds::Most&&t.e.valid());}
    for(const char* id:{"start:rush","start:hunt"}){Bench t;std::vector<std::string> made;for(auto& p:creator::parts(id)){if(!p.what.empty()){for(auto& l:creator::lines(p,creator::spot(p,{0,10,0},0),0))CHECK(t.e.apply(l,{},6).ok);made.push_back(t.e.selected().empty()?std::string():t.e.selected()[0]);}
        for(auto l:p.then){if(const auto n=l.find('@');n!=std::string::npos)l=l.substr(0,n)+made[size_t(std::atoi(l.c_str()+n+1))];CHECK(t.e.apply(l,{},6).ok);}}
     const auto& d=t.e.draft();CHECK(t.e.valid()&&jobs::formatOf(d)==6);if(std::string(id)=="start:rush"){unsigned all=0;for(auto& o:d.objects)all+=o.worth;CHECK(jobs::crystalsOf(d)==25&&jobs::crystalsOf(d,"violet")==3&&jobs::picksOf(d)==36&&all==12*5+10*10+3*25&&jobs::pointsOf(d)->cases==250);continue;}
     CHECK(jobs::crystalsOf(d,"blue")==5&&jobs::crystalsOf(d)==8&&scenejob::toCollect(d)==0u&&jobs::moving(d)&&jobs::camerasOf(d)==2&&jobs::opening(d).size()==1);unsigned blue=0;for(auto& g:d.triggers)blue+=g.when.kind==jobs::WhenKind::Crystals&&g.when.ref=="blue"&&!g.when.cases;CHECK(blue==2);}
    // Steal the crate, whole, and the rule for it: it makes sides, it says what is missing, and it goes with them.
    {Bench t;for(auto& p:creator::parts("start:raid")){if(!p.what.empty())for(auto& l:creator::lines(p,creator::spot(p,{0,10,0},0),0))CHECK(t.e.apply(l,{},6).ok);for(auto& l:p.then)CHECK(t.e.apply(l,{},6).ok);}
     const auto& d=t.e.draft();const auto* p=jobs::pointsOf(d);CHECK(t.e.valid()&&jobs::shoots(d)&&p&&p->sides==2&&p->crate==50&&p->back==8&&d.areas.size()==2&&jobs::formatOf(d)==6);
     std::map<std::string,int> near;for(auto& o:d.objects)if(cargokinds::own(o.cargo)&&std::abs(o.spawn.at.z)>30)near[o.cargo]+=o.spawn.at.z<0?1:-1;CHECK(near.size()==4);for(auto& n:near)CHECK(n.second==0);
     auto shown=[&]{for(auto& r:creator::settings((t.e.apply("sel none",{},7),t.e)))if(r.look.label=="Crates to steal")return r.look.value;return std::string("no such row");};CHECK(shown()=="50 points"&&t.e.apply("set crate 0",{},8).ok&&shown()=="None"&&t.e.apply("set crate 5",{},8).ok&&shown()=="10 points"&&!t.e.apply("set crate 501",{},8).ok);
     CHECK(t.e.apply("set mode race",{},9).ok&&t.e.valid()&&t.e.apply("set teams 3",{},9).ok&&!t.e.valid());CHECK(creator::deeds(t.e,{},"")[0].card.text=="Crates to steal need a base for every side: they are under Compete");CHECK(t.e.apply("set teams 0",{},9).ok&&!jobs::pointsOf(d)->crate);
     CHECK(t.e.apply("set crate 100",{},9).ok&&jobs::pointsOf(d)->sides==2&&t.e.valid()&&t.e.apply("set points 300",{},9).ok&&jobs::pointsOf(d)->crate==100);
     Bench n;CHECK(!n.e.apply("set crate 50",{},1).ok);}
    // Somebody with two answers and something behind each: the first answer goes, and what hung on the second stays with it. The last line cannot go while something hangs on it.
    {Bench t;auto go=[&](const std::string& l){return t.e.apply(l,{},9).ok;};const auto& d=t.e.draft();CHECK(go("put person:prepper 20 10 0")&&go("set field say1")&&go("write Hello there")&&go("set field answer1")&&go("write One")&&go("set field answer2")&&go("write Two"));
     const std::string who=d.objects[0].id;CHECK(go("set heed 1")&&go("set field then")&&go("write first")&&go("set heed 2")&&go("set field then")&&go("write second")&&d.triggers.size()==2);
     CHECK(go("set field answer1")&&go("write ")&&d.objects[0].talk.answers==std::vector<std::string>{"Two"}&&d.triggers.size()==1&&d.triggers[0].when.answer==1&&d.triggers[0].actions[0].text=="second");
     CHECK(go("set field say1")&&!go("write ")&&d.objects[0].talk.lines.size()==1&&!go("set field say0")&&!go("set field zzz")&&!go("set heed 2")&&go("set heed 1"));
     CHECK(go("put person:porter 40 10 0")&&go("set field say1")&&go("write Hi")&&go("set field answer1")&&go("write Yes")&&t.e.heed()==0&&go("sel "+who)&&t.e.heed()==1);}   // which answer is meant is his alone
    // A figure is as large as he likes, a ruin as large as it is.
    {Bench t;const auto shows=[&]{for(auto& r:creator::settings(t.e))if(r.look.label=="Size")return r.look.value;return std::string("no such row");};const auto& o=t.e.draft().objects;
     CHECK(t.e.apply("put look:figure 20 10 0",{},1).ok&&shows()=="2.5 m high"&&t.e.apply("set scale 1000",{},2).ok&&shows()=="25 m high"&&o[0].size==1000&&t.e.apply("set look scenery:figure_higgs",{},3).ok&&o[0].size==1000);
     CHECK(t.e.apply("set scale 100",{},4).ok&&o[0].size==100&&!t.e.apply("set scale 4",{},5).ok&&t.e.apply("put look:aircraft 90 10 0",{},6).ok&&t.e.apply("set scale 3000",{},7).ok&&o[1].size<700&&jobs::formatOf(t.e.draft())==jobs::FormatStory);
     CHECK(t.e.apply("put scenery:ruin_buld_p005 60 10 0",{},8).ok&&shows()=="no such row"&&!creator::find("look:figure")->name.empty());}
    // A lamp shines by itself, a ruin when it is told to.
    {Bench t;const auto shows=[&]{for(auto& r:creator::settings(t.e))if(r.look.label=="Shines")return r.look.value;return std::string("no such row");};
     CHECK(t.e.apply("put scenery:mnmd_lght_p005 20 10 0",{},1).ok&&shows()=="Warm light"&&t.e.apply("set shine red",{},2).ok&&shows()=="Red light"&&t.e.apply("set shine off",{},3).ok&&shows()=="Off");
     CHECK(t.e.apply("put scenery:ruin_buld_p005 60 10 0",{},4).ok&&shows()=="Off"&&t.e.apply("set shine blue",{},5).ok&&shows()=="Blue light"&&t.e.apply("put shelter 90 10 0",{},6).ok&&shows()=="no such row");}
    {Bench t;t.hand.hold("base1");t.press(&Buttons::act,t.aim(-60,0));t.hand.hold("base2");t.press(&Buttons::act,t.aim(60,0));const auto& d=t.e.draft();const auto* p=jobs::pointsOf(d);CHECK(t.refused==0&&d.areas.size()==2&&d.modes.front()==jobs::Mode::Race&&p&&p->sides==2);
     CHECK(t.e.apply("set side 4",{},7).ok&&d.areas[1].side==4&&!t.e.apply("set side 5",{},8).ok&&t.e.apply("set capture 1",{},9).ok&&!d.areas[1].capture);bool row=false;for(auto& r:creator::settings(t.e))row|=r.look.label=="Whose it is"&&r.look.value=="Purple";CHECK(row);}
    // Arms and gear: how many lie there, and when there is another; no cargo to deliver, so a job of nothing else has no goal yet.
    {Bench t;for(auto l:{"put rifle 10 100 20","set count 3","set refill 30"})CHECK(t.e.apply(l,{},6).ok);const auto o=t.e.draft().objects.at(0);CHECK(o.cargo=="rifle"&&o.spawn.count==3&&o.back==30&&jobs::gearOf(t.e.draft())==1&&!jobs::ownCargo(t.e.draft())&&!t.e.valid());
     unsigned rows=0;for(auto& r:creator::settings(t.e))rows+=(r.look.label=="How many"&&r.look.value=="3")||(r.look.label=="Comes back after"&&r.look.value.rfind("30",0)==0);CHECK(rows==2);
     CHECK(t.e.apply("set count 40",{},7).ok&&t.e.draft().objects.at(0).spawn.count==8&&t.e.apply("set refill 0",{},8).ok&&!t.e.draft().objects.at(0).back&&!t.e.apply("set refill 700",{},9).ok);
     CHECK(t.e.apply("put resins 14 100 20",{},10).ok);CHECK(!t.e.apply("set count 3",{},11).ok||t.e.draft().objects.at(1).spawn.count<=1);}
    // A card with several looks: right and left change the one in the hand, it is placed with its front to him, and then its own first setting is which one it is.
    {Bench t;t.hand.hold("look:camp_tent");const auto* i=t.hand.itemOf("look:camp_tent");CHECK(i&&i->looks.size()==22&&t.hand.look()==i->shown);const auto first=t.hand.held();
     t.press(&Buttons::next,t.aim(50,0));CHECK(t.hand.held()==i->looks[(i->shown+1)%22]&&t.hand.item()=="look:camp_tent");t.press(&Buttons::prev,t.aim(50,0));CHECK(t.hand.held()==first);
     t.press(&Buttons::act,t.aim(50,0));CHECK(t.e.draft().objects.size()==1&&t.e.draft().objects[0].structure==first&&t.refused==0&&t.seen().chosen==1&&t.hand.row()==0);
     t.press(&Buttons::next,t.aim(50,20));CHECK(t.e.draft().objects[0].structure==i->looks[(i->shown+1)%22]);
     {Aim a;a.at={0,0,0};a.from={0,20,30};CHECK(flyedit::Hand::facing(a)==0);a.from={30,20,0};CHECK(flyedit::Hand::facing(a)==90);a.from={0,20,-30};CHECK(flyedit::Hand::facing(a)==180);a.from={0,30,0};CHECK(flyedit::Hand::facing(a)==0);}
     for(auto& k:creator::kinds())if(k.id.rfind("look:",0)==0){CHECK(!k.text.empty()&&k.icon&&t.hand.itemOf(k.id)&&!t.hand.itemOf(k.id)->looks.empty());for(auto& l:t.hand.itemOf(k.id)->looks)CHECK(creator::find(l)&&creator::find(l)->id==k.id);}}
    // What is chosen has its settings: up and down go through them, right and left change the one looked at; held: again and again.
    {Bench t;t.hand.hold("mule");t.press(&Buttons::act,t.aim(50,0));CHECK(t.e.draft().objects.size()==1&&t.seen().chosen==1&&t.hand.row()==0);
     t.press(&Buttons::next,t.aim(50,20));t.press(&Buttons::next,t.aim(50,20));t.press(&Buttons::prev,t.aim(50,20));CHECK(t.e.draft().objects[0].spawn.count==2);
     t.press(&Buttons::undo,t.aim(300,0));CHECK(t.e.draft().objects[0].spawn.count==1);   // three presses in a row are one step back
     Buttons more;more.next=true;for(int i=0;i<40;++i)t.step(more,t.aim(50,20));CHECK(t.e.draft().objects[0].spawn.count>8&&t.e.draft().objects[0].spawn.count<30);t.step({},t.aim(50,20));
     t.press(&Buttons::fewer,t.aim(50,20));CHECK(t.hand.row()==1);t.press(&Buttons::more,t.aim(50,20));t.press(&Buttons::more,t.aim(50,20));CHECK(t.hand.row()==t.seen().settings.size()-1);
     t.press(&Buttons::copy,t.aim(90,0));CHECK(t.e.draft().objects.size()==2&&t.e.draft().objects[1].spawn.at.x==90);
     t.press(&Buttons::remove,t.aim(50,0));CHECK(t.e.draft().objects.size()==1&&t.e.draft().objects[0].spawn.at.x==90);   // what is pointed at, not what was chosen
     t.press(&Buttons::remove,t.aim(200,0));CHECK(t.e.draft().objects.size()==1);
     t.press(&Buttons::undo,t.aim(300,0));CHECK(t.e.draft().objects.size()==2);t.press(&Buttons::redo,t.aim(300,0));CHECK(t.e.draft().objects.size()==1&&t.refused==0);}
    // One press back is one step back: the choice, then the job's rules, then Sam.
    {Bench t;t.press(&Buttons::act,t.aim(50,0));t.press(&Buttons::leave,t.aim(50,30));CHECK(t.left==flyedit::Leave::No&&t.e.selected().empty());
     t.press(&Buttons::right,t.aim(50,30));CHECK(t.hand.slot()==1&&t.e.draft().checkpoints.size()==1);t.press(&Buttons::prev,t.aim(50,30));CHECK(t.hand.slot()==0);   // nothing chosen: along the bar
     t.press(&Buttons::fewer,t.aim(50,30));CHECK(t.hand.jobOpen());t.press(&Buttons::next,t.aim(50,30));CHECK(t.e.draft().modes.front()==jobs::Mode::Race);
     t.press(&Buttons::leave,t.aim(50,30));CHECK(!t.hand.jobOpen()&&t.left==flyedit::Leave::No);Buttons b;b.leave=true;t.step(b,t.aim(50,30));CHECK(t.left==flyedit::Leave::ToSam);
     t.step({},t.aim(50,30));t.press(&Buttons::act,t.aim(50,0));Buttons h;h.home=true;t.step(h,t.aim(50,30));CHECK(t.left==flyedit::Leave::ToSam);}
    // The catalogue: by shelf, by the pointer and by its search; what is taken is in the hand, and nothing is placed by the same press.
    {Bench t;using K=flyedit::Key;t.press(&Buttons::open,t.aim(50,0));CHECK(t.hand.open()&&t.hand.shelves()[t.hand.shelf()]=="The job");
     t.press(&Buttons::right,t.aim(50,0));CHECK(t.hand.shelves()[t.hand.shelf()]=="Compete"&&t.hand.card()==0);for(char c:std::string("titan"))t.hand.type(c);
     CHECK(!t.hand.cards().empty()&&t.hand.cards()[0]->id=="titan");Buttons a;a.act=true;t.step(a,t.aim(50,0));t.step(a,t.aim(50,0));CHECK(!t.hand.open()&&t.hand.item()=="titan"&&t.e.draft().objects.empty()&&t.hand.slot()==8);
     t.step({},t.aim(50,0));t.press(&Buttons::act,t.aim(50,0));CHECK(t.e.draft().objects.size()==1);
     t.hand.slot(2);t.hand.open(true);for(char c:std::string("zip"))t.hand.type(c);t.hand.key(K::Take);CHECK(t.hand.item()=="zipline"&&t.hand.bar()[2]=="zipline");
     t.hand.open(true);for(char c:std::string("qqqq"))t.hand.type(c);CHECK(t.hand.cards().empty());t.hand.key(K::Take);t.hand.key(K::Down);CHECK(t.hand.open());t.hand.key(K::Close);CHECK(t.hand.open()&&t.hand.search().empty());
     for(size_t s=0;s<t.hand.shelves().size();++s){t.hand.point(s,flyedit::Hand::npos);const size_t n=t.hand.cards().size();CHECK(n>0&&n==creator::shelves()[s].count);for(int i=0;i<40;++i)t.hand.key(K::Down);CHECK(t.hand.card()/flyedit::CatalogueColumns==(n-1)/flyedit::CatalogueColumns);for(int i=0;i<40;++i)t.hand.key(K::Right);CHECK(t.hand.card()==n-1);for(int i=0;i<99;++i)t.hand.key(K::Left);CHECK(t.hand.card()==0);}
     t.hand.key(K::Close);CHECK(!t.hand.open());}
    // In the player's language he searches in that and in English; the last letter goes whole.
    {flyedit::Hand h(creator::items(),creator::bar());h.speaks([](const std::string& s){return s=="Watchtower"?std::string("\u041d\u0430\u0431\u043b\u044e\u0434\u0430\u0442\u0435\u043b\u044c\u043d\u0430\u044f \u0431\u0430\u0448\u043d\u044f"):s;});
     h.open(true);for(char32_t c:std::u32string(U"\u043d\u0410\u0411\u043b\n\u200b"))h.type(c);CHECK(h.cards().size()==1&&h.cards()[0]->id=="watchtower"&&h.search()=="\u043d\u0410\u0411\u043b");
     h.key(flyedit::Key::Erase);CHECK(h.search()=="\u043d\u0410\u0411");h.key(flyedit::Key::Close);for(char c:std::string("watcht"))h.type(char32_t(c));CHECK(!h.cards().empty()&&h.cards()[0]->id=="watchtower");}
    // Every thing of the catalogue can be placed, and every setting it offers can be turned both ways.
    {size_t turned=0;for(auto& k:creator::kinds()){if(creator::whole(k.id)||creator::together(k.id))continue;
        CHECK(!k.name.empty()&&!k.text.empty()&&k.icon!=0&&k.icon!=icons::Blank);
        // A light is not placed: taken from its shelf it is there at once, for the whole job.
        if(k.id.rfind("do:",0)==0){Bench t;t.e.apply("put checkpoint 300 10 0",{},1);t.e.apply("sel none",{},1);CHECK(k.shelf=="Light"&&t.e.apply("set light night",{},1).ok);const auto r=t.e.apply("set "+k.id.substr(3),{},2);const std::string to=k.id.substr(9);
            CHECK(r.ok&&t.e.valid()&&scenejob::lightAt(t.e.draft(),"")==(to=="none"?"":to)&&t.e.selected().empty());t.hand.open(true);t.hand.point(size_t(std::find(t.hand.shelves().begin(),t.hand.shelves().end(),"Light")-t.hand.shelves().begin()),flyedit::Hand::npos);
            const std::string held=t.hand.item();t.hand.key(flyedit::Key::Take);CHECK(t.hand.taken()=="do:light none"&&t.hand.item()==held&&!t.hand.open());
            // And it is there to be seen: every light a card, the one of the job marked.
            t.hand.open(true);t.hand.point(size_t(std::find(t.hand.shelves().begin(),t.hand.shelves().end(),"Light")-t.hand.shelves().begin()),flyedit::Hand::npos);creator::View v;v.editor=&t.e;v.hand=&t.hand;const auto s=creator::Painter().paint(v);
            size_t marked=0;for(auto& c:s.catalogue.cards)marked+=c.tag=="In this job"&&c.name==k.name;CHECK(s.catalogue.cards.size()==std::size(lightkinds::Kinds)+1&&marked==1);t.hand.key(flyedit::Key::Close);
            bool chip=false;for(auto& c:creator::Painter().paint(v).chips)chip|=c.text==k.name;CHECK(chip==(to!="none"));continue;}
        Bench t;if(k.id=="patrol")t.e.apply("put mule 20 10 0",{},1);
        const auto r=t.e.apply("put "+k.id+" 60 10 0",{},2);if(!r.ok)std::printf("%s: %s\n",k.id.c_str(),r.line.c_str());CHECK(r.ok&&t.e.selected().size()==1);uint64_t now=10000;
        const size_t rows=creator::settings(t.e).size();
        for(size_t i=0;i<rows;++i)for(int way=0;way<2;++way){const auto l=creator::settings(t.e);if(i>=l.size())break;const auto& line=way?l[i].less:l[i].more;if(line.empty()||line=="view")continue;   // (view: the flight puts his own view in)
            const auto x=t.e.apply(line,{},now+=5000);++turned;if(!x.ok)std::printf("%s: %s: %s\n",k.id.c_str(),line.c_str(),x.line.c_str());CHECK(x.ok&&!l[i].help.empty());}
        if(t.e.draft().objects.size()&&k.id!="patrol"){t.e.apply("put checkpoint 300 10 0",{},now+=9000);if(!t.e.valid())std::printf("%s: %s\n",k.id.c_str(),t.e.errors().empty()?"":t.e.errors()[0].c_str());CHECK(t.e.valid());}}
     CHECK(turned>250);}
    // "Surprise me": another whole job for every number, each one playable as it comes and small enough for the game, and none only about the same thing.
    {creator::songs({{101,"One","A"},{202,"Two","B"}});std::set<std::string> all,about;size_t with=0;
     unsigned lit=0;for(uint32_t n=1;n<=400;++n){Bench t;std::string made;auto run=[&](const std::string& l){const auto r=t.e.apply(l,{},6);if(!r.ok)std::printf("surprise %u: %s: %s\n",n,l.c_str(),r.line.c_str());CHECK(r.ok);};
        t.e.apply("batch begin",{},5);creator::deal(n);const auto parts=creator::parts("start:surprise");
        for(auto& p:parts){if(!p.what.empty()){CHECK(creator::find(p.what)!=nullptr);char b[120];std::snprintf(b,sizeof b,"put %s %.1f 10 %.1f",p.what.c_str(),p.aside,p.ahead);run(b);made+=std::string(b)+";";}for(auto& l:p.then)run(l);}
        run("write "+creator::ideas(t.e,creator::Words::Job).front());t.e.apply("batch end",{},8);
        if(!t.e.valid())std::printf("surprise %u: %s\n",n,t.e.errors().empty()?"":t.e.errors()[0].c_str());CHECK(t.e.valid()&&t.e.things().size()>=4);all.insert(made);const auto& name=t.e.draft().name;about.insert(name.substr(name.find(' ')));with+=scenejob::songAt(t.e.draft(),"")>0;{const auto l=scenejob::lightAt(t.e.draft(),"");lit+=!l.empty();size_t lamps=0;for(auto& o:t.e.draft().objects)if(const auto* k=scenerykinds::find(o.structure))lamps+=lampkinds::lamp(*k);CHECK((l=="night"||l=="dark")==(lamps>0));}
        t.e.apply("undo",{},9);CHECK(t.e.things().size()==1);}
     if(all.size()<390)std::printf("%zu different, %zu subjects, %zu with a song\n",all.size(),about.size(),with);CHECK(all.size()>=390&&about.size()>=5&&with>200&&with<400&&lit>110&&lit<210);creator::songs({});}
    // Who comes in waves gets there: by itself where its kind can, else on a route that ends at the players.
    {Bench t;std::vector<std::string> made;for(auto& p:creator::parts("start:waves")){if(!p.what.empty())for(auto& l:creator::lines(p,creator::spot(p,{0,10,0},0),0))CHECK(t.e.apply(l,{},6).ok);for(auto& l:p.then){const auto r=t.e.apply(l,{},7);CHECK(r.ok);}}
     const auto& j=t.e.draft();size_t waves=0;for(auto& o:j.objects)if(o.spawn.options.has("wave.count")){++waves;const auto* k=spawnkinds::find(o.spawn.spawn);bool there=o.spawn.behaviour==spawnkinds::Behaviour::Toward&&spawnkinds::allows(*k,o.spawn.behaviour);
        for(auto& r:j.paths)if(r.id==o.spawn.options.get("move.route"))there|=r.mode==jobs::PathMode::Once&&std::hypot(r.decoded.back().x-j.start.at.x,r.decoded.back().z-j.start.at.z)<15;CHECK(there);}
     CHECK(waves==2);}
    // Every whole job can be played as it comes, and is one step of undo.
    for(auto& k:creator::kinds())if(creator::whole(k.id)){Bench t;t.hand.hold(k.id);const auto was=t.e.draft().checkpoints.size();std::vector<std::string> made;t.e.apply("batch begin",{},5);
        for(auto& p:creator::parts(k.id)){if(!p.what.empty()){char b[120];std::snprintf(b,sizeof b,"put %s %.1f 10 %.1f",p.what.c_str(),p.aside,p.ahead);CHECK(t.e.apply(b,{},6).ok);made.push_back(t.e.selected()[0]);}
            for(auto l:p.then){if(const auto n=l.find('@');n!=std::string::npos)l=l.substr(0,n)+made[size_t(std::atoi(l.c_str()+n+1))];const auto r=t.e.apply(l,{},7);if(!r.ok)std::printf("%s: %s: %s\n",k.id.c_str(),l.c_str(),r.line.c_str());CHECK(r.ok);}}
        t.e.apply("batch end",{},8);if(!t.e.valid())std::printf("%s: %s\n",k.id.c_str(),t.e.errors().empty()?"":t.e.errors()[0].c_str());CHECK(t.e.valid()&&t.e.things().size()>=4);t.e.apply("undo",{},9);CHECK(t.e.things().size()==1&&t.e.draft().checkpoints.size()==was);
        // Placed once: what was at hand before is back.
        Buttons a;a.act=true;const auto o=t.hand.step(a,t.aim(0,90),t.seen(),99999);CHECK(o.lines.size()==1&&o.lines[0].rfind("put start:",0)==0&&t.hand.item()=="checkpoint");}
    // A scene is several things at once, joined, turned with the view, and there as often as he likes; every piece of it is one this build has.
    {size_t scenes=0;for(auto& k:creator::kinds())if(creator::together(k.id)){++scenes;Bench t;t.hand.hold(k.id);CHECK(k.shelf==std::string("Scenes")||k.shelf==std::string("Moving"));t.e.apply("put checkpoint 300 10 0",{},4);
        for(double heading:{0.,90.}){std::vector<std::string> made;t.e.apply("batch begin",{},5);
            for(auto& p:creator::parts(k.id)){if(scenerykinds::is(p.what))CHECK(scenerykinds::find(p.what));const auto on=creator::spot(p,{heading*3,10,0},heading);
                for(auto& l:creator::lines(p,on,heading)){const auto r=t.e.apply(l,{},6);if(!r.ok)std::printf("%s: %s: %s\n",k.id.c_str(),l.c_str(),r.line.c_str());CHECK(r.ok);}made.push_back(t.e.selected()[0]);for(auto l:p.then){if(const auto n=l.find('@');n!=std::string::npos)l=l.substr(0,n)+made[size_t(std::atoi(l.c_str()+n+1))];const auto r=t.e.apply(l,{},7);if(!r.ok)std::printf("%s: %s: %s\n",k.id.c_str(),l.c_str(),r.line.c_str());CHECK(r.ok);}}
            t.e.apply("sel none",{},8);for(auto& m:made)CHECK(t.e.apply("seladd "+m,{},8).ok);if(made.size()>1){CHECK(t.e.apply("group",{},8).ok);}t.e.apply("batch end",{},9);CHECK(t.e.valid()&&(made.size()>=8||k.shelf==std::string("Moving"))&&t.e.selected().size()==made.size()&&jobs::moving(t.e.draft())==(k.shelf==std::string("Moving")));}
        Buttons a;a.act=true;const auto o=t.hand.step(a,t.aim(0,90),t.seen(),99999);CHECK(o.lines.size()==1&&o.lines[0].rfind("put scene:",0)==0&&t.hand.item()==k.id);}
     CHECK(scenes>=15);const creator::Part p{"scenery:ruin_buld_p005",10,0,{},90};CHECK(std::fabs(creator::spot(p,{0,5,0},90).x-10)<1e-6&&creator::facing(p,300)==30);}
    // Several things set out in a circle, a line or rows around their middle, closer and wider, and by hand again.
    {Bench t;for(int i=0;i<5;++i)t.e.apply("put checkpoint "+std::to_string(40+17*i)+" 10 "+std::to_string(i%2?30:-5),{},100+i);
     auto rows=[&]{return creator::settings(t.e);};auto row=[&](const char* n){for(auto& r:rows())if(r.look.label==n)return r;return creator::Setting{};};auto far=[&](size_t a,size_t b){const auto& c=t.e.draft().checkpoints;return std::hypot(c[a].at.x-c[b].at.x,c[a].at.z-c[b].at.z);};
     t.e.apply("sel c1",{},200);CHECK(row("Set them out").look.label.empty());for(int i=2;i<=5;++i)CHECK(t.e.apply("seladd c"+std::to_string(i),{},202).ok);
     CHECK(row("Set them out").look.value=="As placed"&&row("How far apart").look.label.empty()&&!t.e.apply("set apart 5",{},203).ok);jobs::Point was{};for(auto& c:t.e.draft().checkpoints){was.x+=c.at.x/5;was.z+=c.at.z/5;}
     CHECK(t.e.apply(row("Set them out").more,{},9000).ok&&row("Set them out").look.value=="In a circle"&&t.e.valid());
     const double side=far(0,1);for(size_t i=1;i<5;++i)CHECK(std::abs(far(i,(i+1)%5)-side)<.2);jobs::Point is{};for(auto& c:t.e.draft().checkpoints){is.x+=c.at.x/5;is.z+=c.at.z/5;}CHECK(std::abs(is.x-was.x)<.1&&std::abs(is.z-was.z)<.1);
     CHECK(t.e.apply(row("How far apart").more,{},9100).ok&&far(0,1)>side);CHECK(t.e.apply(row("Set them out").more,{},20000).ok&&row("Set them out").look.value=="In a line");for(auto& c:t.e.draft().checkpoints)CHECK(std::abs(c.at.z-t.e.draft().checkpoints[0].at.z)<.1);
     CHECK(t.e.apply(row("Set them out").more,{},20100).ok&&row("Set them out").look.value=="In rows");t.e.apply("undo",{},20200);CHECK(row("Set them out").look.value!="In rows"||t.e.draft().checkpoints[1].at.z!=t.e.draft().checkpoints[0].at.z);t.e.apply("undo",{},20300);t.e.apply("undo",{},20400);CHECK(t.e.draft().checkpoints[0].at.x==40);}
    // Everything the job has, on a shelf of its own before the last one: what brings it, how far it is; the shelf looked at stays when the list changes.
    // Who stands at a post can be turned, and so can a gun; who wanders cannot. The way goes into the job and comes back.
    {Bench t;uint64_t now=1000;auto go=[&](const std::string& l){return t.e.apply(l,{},now+=2000).ok;};auto row=[&](const std::string& n){for(auto& r:creator::settings(t.e))if(r.look.label==n)return r;return creator::Setting{};};const auto& d=t.e.draft();
     CHECK(go("put mule 60 10 0")&&row("Facing").look.label.empty()&&go("set behaviour hold")&&row("Facing").look.value=="0\xc2\xb0"&&go("set yaw 90")&&row("Facing").look.value=="90\xc2\xb0"&&d.objects[0].spawn.options.number("yaw",-1)==90);
     CHECK(go("set behaviour roam")&&row("Facing").look.label.empty()&&go("put gun_ww1 90 10 0")&&go("set yaw 180")&&row("Facing").look.value=="180\xc2\xb0"&&d.objects[1].spawn.options.number("yaw",-1)==180&&go("put titan 200 10 0")&&row("Facing").look.label.empty());}
    {Bench t;CHECK(creator::placed(t.e,{0,0,0}).empty());for(auto l:{"put checkpoint 50 10 0","write Bridge","put area 90 10 0","put mule 120 10 10 3"})t.e.apply(l,{},1);
     std::string area,mule;for(auto& o:t.e.things())if(o.kind==scene::Kind::Area)area=o.id;else if(o.kind==scene::Kind::Enemy)mule=o.id;t.e.apply("sel "+area,{},2);CHECK(t.e.apply("link "+mule,{},2).ok);
     const auto all=creator::placed(t.e,{0,10,0});CHECK(all.size()==4);bool bridge=false,comes=false,brings=false;for(auto& d:all){bridge|=d.card.name=="Bridge"&&d.card.tag=="50 m";comes|=d.id=="do:see "+mule&&d.card.name=="MULE x3"&&d.card.text.rfind("Comes with ",0)==0;brings|=d.id=="do:see "+area&&d.card.text.rfind("It brings MULE",0)==0;}
     if(!(bridge&&comes&&brings))for(auto& d:all)std::printf("%s|%s|%s|%s\n",d.id.c_str(),d.card.name.c_str(),d.card.text.c_str(),d.card.tag.c_str());CHECK(bridge&&comes&&brings);
     auto deeds=creator::deeds(t.e,{},"");auto list=all;list.insert(list.end(),deeds.begin(),deeds.end());t.hand.share(creator::deedItems(list));const auto& sh=t.hand.shelves();CHECK(sh.back()==flyedit::Hand::Share&&sh[sh.size()-2]==flyedit::Hand::Placed);
     t.hand.open(true);t.hand.point(sh.size()-2,flyedit::Hand::npos);CHECK(t.hand.cards().size()==4);t.hand.share(creator::deedItems(list));CHECK(t.hand.shelves()[t.hand.shelf()]==flyedit::Hand::Placed);
     t.hand.key(flyedit::Key::Take);CHECK(t.hand.taken().rfind("do:see ",0)==0&&!t.hand.open());t.hand.share(creator::deedItems(deeds));CHECK(t.hand.shelves().back()==flyedit::Hand::Share&&t.hand.shelves()[t.hand.shelves().size()-2]!=flyedit::Hand::Placed);}
    // The picture of a draft: each thing has its ring and label, the chosen one its settings, a long route no flood of looks at the ground.
    {Bench t;for(auto l:{"put checkpoint 50 10 0","put capture 90 10 0","put mule 90 10 30"})t.e.apply(l,{},1);size_t looks=0;creator::Painter p{[&](double,double,double z){++looks;return z+1;}};creator::View v;v.editor=&t.e;v.hand=&t.hand;v.seen=t.seen();
     auto s=p.paint(v);CHECK(looks<=160&&s.labels.size()==4&&s.rings.size()==4&&s.panel.open&&s.panel.title=="MULE"&&s.panel.rows.size()==t.seen().settings.size()&&s.bar.size()==9&&s.ready);
     for(int i=0;i<4;++i)s=p.paint(v);const size_t full=looks;for(auto& r:s.rings)CHECK(!r.rim.empty());s=p.paint(v);CHECK(looks==full);t.e.apply("moveto 95 10 30",{},2);s=p.paint(v);CHECK(looks>full&&looks<full+80);}
    for(float w:{1280.f,1920.f,2560.f,3440.f,3840.f}){const float h=w>3400&&w<3500?1440.f:w*9/16;const auto l=overlay::Layout::of(w,h);CHECK(l.window.x>=0&&l.window.x+l.window.w<=w&&l.window.y>=0&&l.window.y+l.window.h<=h&&l.rows>=3&&l.cardW>100*l.k);
        for(size_t n:{size_t(1),size_t(11),size_t(40)})for(size_t i=0;i<n;++i){const auto c=l.card(i,l.firstRow(i,n));CHECK(c.w>0&&c.y+c.h<=l.window.y+l.window.h);}}
    // The key that began the flight is still down (live 2026-12-22: F6 landed again in the tick it took off): it counts once let go.
    {Bench t;t.hand.stop();Buttons key;key.home=true;for(int i=0;i<5;++i){t.step(key,t.aim(0,900));CHECK(t.left==flyedit::Leave::No);}
     t.step({},t.aim(0,900));t.step(key,t.aim(0,900));CHECK(t.left==flyedit::Leave::ToSam);t.step(key,t.aim(0,900));CHECK(t.left==flyedit::Leave::No);
     Buttons turn;turn.right=true;t.hand.stop();t.hand.hold("checkpoint");t.step(turn,t.aim(0,900),1000);t.step(turn,t.aim(0,900),1000);CHECK(t.refused==0&&t.hand.slot()==0);}
    // No ground under the aim (sky, or not loaded): said, nothing placed. Leaving in a drag ends it; play and leave are told apart.
    {Bench t;t.hand.hold("checkpoint");Aim sky;t.step(Buttons{true},sky);CHECK(!t.said.empty()&&t.e.draft().checkpoints.empty());t.step({},sky);
     t.press(&Buttons::act,t.aim(50,0));Buttons hold;hold.act=true;t.step(hold,t.aim(50,0));t.step(hold,t.aim(60,0));CHECK(t.e.draft().checkpoints[0].at.x==60);
     hold.home=true;t.step(hold,t.aim(70,0));CHECK(t.left==flyedit::Leave::ToSam&&t.refused==0);t.step({},t.aim(70,0));CHECK(t.left==flyedit::Leave::No);
     t.press(&Buttons::act,t.aim(200,0));t.press(&Buttons::undo,t.aim(300,0));CHECK(t.e.draft().checkpoints.size()==1&&t.e.draft().checkpoints[0].at.x==60);
     Buttons play;play.play=true;t.step(play,t.aim(0,0));CHECK(t.left==flyedit::Leave::Play);t.step({},t.aim(0,0));play.add=true;t.step(play,t.aim(0,0));CHECK(t.left==flyedit::Leave::PlayHere);t.step({},t.aim(0,0));t.step(play,sky);CHECK(t.left==flyedit::Leave::No&&!t.said.empty());
     // From the point aimed at: he starts there, what lies behind him is done, and the draft itself stays as it is.
     {Bench d;for(auto l:{"put checkpoint 100 10 0","put checkpoint 200 10 0","put checkpoint 300 10 0"})d.e.apply(l,{},1);const auto whole=d.e.document();d.e.dryFrom(jobs::Point{190,10,5});const auto j=jobs::parse(d.e.dryRunDocument());
      CHECK(j&&j->start.at.x==190&&d.e.dryStart().x==190&&j->stages[0].objectives[0].checkpoints==std::vector<std::string>({"c2","c3"})&&d.e.document()==whole);d.e.dryFrom({});const auto k=jobs::parse(d.e.dryRunDocument());CHECK(k&&k->start.at.x==0&&k->stages[0].objectives[0].checkpoints.size()==3);}
     // Only what is chosen: these enemies come at once, no rule and nothing else with them, he stands on the side he looked from, and the draft stays as it is.
     {Bench d;for(auto l:{"put checkpoint 400 10 0","put area 90 10 0","put mule 100 10 0 4","put truck 120 10 0","put titan 200 10 0","sel none"})CHECK(d.e.apply(l,{},1).ok);
      std::string mule,titan;for(auto& o:d.e.draft().objects){if(o.spawn.spawn=="mule")mule=o.id;if(o.spawn.spawn=="titan")titan=o.id;}d.e.apply("link "+mule,{},1);
      CHECK(!mule.empty()&&!titan.empty()&&!d.e.dryChosen({0,10,0}));d.e.apply("sel "+mule,{},1);const auto whole=d.e.document();
      CHECK(d.e.chosenEnemies()==1&&d.e.dryChosen({0,10,0}));auto j=jobs::parse(d.e.dryRunDocument());
      CHECK(j&&j->objects.size()==2&&j->triggers.size()==1&&j->triggers[0].when.kind==jobs::WhenKind::StageStart&&j->stages[0].objectives.size()==1&&j->stages[0].objectives[0].kind==jobs::ObjectiveKind::Defeat);
      CHECK(j&&j->start.at.x<80&&j->start.at.x>50&&j->checkpoints.empty()&&d.e.document()==whole);
      d.e.apply("seladd "+titan,{},1);CHECK(d.e.dryChosen({1000,10,0}));j=jobs::parse(d.e.dryRunDocument());CHECK(j&&j->objects.size()==3&&j->triggers.size()==1&&j->triggers[0].actions.size()==2&&!j->triggers[0].pick&&j->start.at.x>200);
      CHECK(d.e.apply("dry",{},1).ok&&d.e.apply("back",{},1).ok);j=jobs::parse(d.e.dryRunDocument());CHECK(j&&j->objects.size()==3&&j->checkpoints.size()==1);   // for one run
      Bench n;n.e.apply("put mule 100 10 0",{},1);n.e.dryChosen({0,10,0});CHECK(n.e.apply("dry",{},1).ok);}   // a draft that is not ready to play
     {Bench d;for(auto l:{"put mule 100 10 0","sel none"})d.e.apply(l,{},1);d.e.apply("sel "+d.e.draft().objects[0].id,{},1);Buttons go;go.play=go.add=true;auto s=d.seen();s.enemies=1;const auto o=d.hand.step(go,d.aim(0,0),s,1);CHECK(o.leave==flyedit::Leave::PlayChosen);
      CHECK(d.hand.text(d.aim(0,0),s,false).find("try only this")!=std::string::npos);}
     // A ready job is played at once: off its card or out of the hand, where he looks. With something made already, plain Enter is still for that; pointing at the sky, nothing.
     {Bench d;Buttons enter,both,none;enter.play=both.play=both.add=true;auto blank=d.seen();blank.blank=true;const auto on=d.aim(80,0);uint64_t t0=5000;
      auto press=[&](const Buttons& b,const Aim& a,const flyedit::Seen& s){const auto o=d.hand.step(b,a,s,t0+=50);d.hand.step(none,a,s,t0+=50);return o;};
      d.hand.hold("start:tar");CHECK(d.hand.whole()&&press(both,on,d.seen()).leave==flyedit::Leave::PlayWhole&&press(enter,on,blank).leave==flyedit::Leave::PlayWhole&&press(enter,on,d.seen()).leave==flyedit::Leave::Play);
      {Aim sky;const auto o=press(both,sky,blank);CHECK(o.leave==flyedit::Leave::No&&!o.say.empty()&&d.hand.whole());}
      CHECK(d.hand.text(on,blank,false).find("play it")!=std::string::npos);d.hand.placed();CHECK(!d.hand.whole()&&press(both,on,blank).leave==flyedit::Leave::PlayHere);
      d.hand.open(true);d.hand.point(0,0);CHECK(d.hand.cards()[0]->id.rfind("start:",0)==0&&d.hand.text(on,blank,true).find("play it")!=std::string::npos);
      CHECK(press(enter,on,blank).leave==flyedit::Leave::PlayWhole&&!d.hand.open()&&d.hand.whole());
      d.hand.placed();d.hand.open(true);d.hand.point(1,0);CHECK(press(enter,on,blank).leave==flyedit::Leave::No&&d.hand.open());}   // another card: only the taking button takes it
     // Every key is on the card H opens; Esc closes that first, and the few that are always seen name it.
     {Bench d;Buttons h;h.help=true;d.step(h,d.aim(0,0));CHECK(d.hand.help());d.step({},d.aim(0,0));Buttons e;e.leave=true;d.step(e,d.aim(0,0));CHECK(!d.hand.help()&&d.left==flyedit::Leave::No);d.step({},d.aim(0,0));d.step(e,d.aim(0,0));CHECK(d.left==flyedit::Leave::ToSam);
      const auto few=d.hand.hints(d.aim(0,0),d.seen(),false).keys;bool all=false;for(auto& k:few)all|=k.first=="H";CHECK(all&&few.size()<=8);
      size_t rows=0;for(auto& s:flyedit::Hand::sheets())rows+=s.rows.size();CHECK(flyedit::Hand::sheets().size()==4&&rows>=20);
      creator::Painter p{[](double,double,double z){return z;}};creator::View v;v.editor=&d.e;v.hand=&d.hand;CHECK(p.paint(v).sheets.empty());d.step({},d.aim(0,0));d.step(h,d.aim(0,0));CHECK(p.paint(v).sheets.size()==4);v.pad=true;CHECK(p.paint(v).sheets.empty());
      Buttons plus;plus.larger=true;d.step({},d.aim(0,0));CHECK(d.hand.step(plus,d.aim(0,0),d.seen(),9e6).size==1&&d.hand.step(plus,d.aim(0,0),d.seen(),9e6).size==0);
      CHECK(overlay::sizeAfter(100,1)==125&&overlay::sizeAfter(125,1)==150&&overlay::sizeAfter(150,1)==150&&overlay::sizeAfter(150,-1)==125&&overlay::sizeAfter(100,-1)==100&&overlay::sizeAfter(117,0)==125&&overlay::sizeAfter(9000,0)==150&&overlay::sizeAfter(-4,0)==100);}
     CHECK(t.hand.text(t.aim(0,200),t.seen(),true).find("A: Place")!=std::string::npos&&t.hand.text(t.aim(0,200),t.seen(),false).find("Click: Place")!=std::string::npos&&t.hand.text(sky,t.seen(),true).find("No ground here")!=std::string::npos);}
    // M looks from above; PgDn and PgUp go through all that is placed, one after another and round, and look at it.
    {Bench t;for(auto l:{"put checkpoint 50 10 0","put mule 90 10 0","sel none"})t.e.apply(l,{},1);using L=flyedit::Out::Look;Buttons b;b.map=true;t.step(b,t.aim(0,300));CHECK(t.look==L::Map&&t.e.selected().empty());t.step(b,t.aim(0,300));CHECK(t.look==L::No);t.step({},t.aim(0,300));
     std::set<std::string> seen;Buttons d;d.after=true;for(int i=0;i<3;++i){t.step(d,t.aim(0,300));CHECK(t.look==L::Chosen&&t.e.selected().size()==1);if(!t.e.selected().empty())seen.insert(t.e.selected()[0]);t.step({},t.aim(0,300));}CHECK(seen.size()==3);
     const auto on=t.e.selected();Buttons u;u.before=true;t.step(u,t.aim(0,300));t.step({},t.aim(0,300));t.step(d,t.aim(0,300));CHECK(t.e.selected()==on&&t.refused==0);}
    // Unhurt is the player's, not the job's: the document does not change.
    {Bench t;const auto was=t.e.document();CHECK(!t.e.dryUnhurt()&&t.e.apply("set unhurt 1",{},1).ok&&t.e.dryUnhurt()&&t.e.document()==was&&!t.e.apply("set unhurt 2",{},1).ok);}
    // Save and share: P opens its shelf, the last; what is taken there is asked of the caller and is not in the hand. Publishing says why not.
    {Bench t;auto d=creator::deeds(t.e,{"draft-old-road","notes"},"");CHECK(d.size()==8&&d[2].id=="do:together"&&d[1].id=="do:trial"&&d[0].id=="do:publish"&&d[0].card.tag=="Not yet"&&d[0].card.text.find("begin with a whole job")!=std::string::npos&&d[6].id=="do:open paste"&&d[7].id=="do:open draft-old-road"&&d[7].card.name=="Old road");
     t.e.apply("put checkpoint 50 10 0",{},1);t.e.apply("sel none",{},1);d=creator::deeds(t.e,{"draft-old-road"},"");CHECK(d[0].card.tag.empty()&&d[0].card.text.find("name it first")!=std::string::npos&&d[1].card.tag.empty()&&d[3].card.tag.empty()&&creator::deeds(t.e,{},"","Not here")[1].card.text=="Not here");
     // Published before: the version before is a card too, from the second version on, and only where the server is.
     {auto has=[&](const char* why){for(auto& x:creator::deeds(t.e,{},why))if(x.id=="do:earlier")return x.card.name;return std::string();};t.e.apply("name Ridge",{},1);
      t.e.published("abcdefabcdef",1,t.e.draftSerial());CHECK(has("").empty());t.e.published("abcdefabcdef",3,t.e.draftSerial());CHECK(has("")=="Version 2 again"&&has("No server").empty());}
     CHECK(creator::deeds(t.e,{},"No server")[0].card.text=="No server"&&creator::deeds(t.e,{},"No server")[1].card.text=="No server"&&creator::deeds(t.e,{},"No server")[3].card.tag.empty());
     t.hand.share(creator::deedItems(d));const auto held=t.hand.item();t.press(&Buttons::share,t.aim(0,300));CHECK(t.hand.open()&&t.hand.shelves()[t.hand.shelf()]=="Save and share"&&t.hand.cards().size()==8);
     {creator::Painter p;creator::View v;v.editor=&t.e;v.hand=&t.hand;v.deeds=d;const auto s=p.paint(v);CHECK(s.catalogue.shelves.back().name=="Save and share"&&s.catalogue.cards.size()==8&&s.catalogue.cards[0].verb=="Publish"&&s.catalogue.shelves.size()==t.hand.shelves().size());}
     // A saved job goes with the delete button pressed twice on it; one press, or another card in between, deletes nothing.
      {Buttons x;x.remove=true;auto go=[&](size_t card){t.hand.point(flyedit::Hand::npos,card);t.hand.step({},t.aim(0,300),t.seen(),2000000);const auto o=t.hand.step(x,t.aim(0,300),t.seen(),2000010);t.hand.step({},t.aim(0,300),t.seen(),2000020);return o.lines;};
       CHECK(go(0).empty()&&go(0).empty()&&go(7).empty()&&go(6).empty()&&go(7).empty()&&go(7)==std::vector<std::string>{"forget do:open draft-old-road"});t.hand.point(flyedit::Hand::npos,0);}
      t.press(&Buttons::act,t.aim(0,300));CHECK(!t.hand.open()&&t.hand.item()==held&&t.hand.taken()=="do:publish"&&t.hand.taken().empty()&&t.e.draft().checkpoints.size()==1);
     t.press(&Buttons::open,t.aim(0,300));t.press(&Buttons::left,t.aim(0,300));t.press(&Buttons::left,t.aim(0,300));CHECK(t.hand.shelves()[t.hand.shelf()]=="Save and share");}                               // on a controller: Back, LB twice
    // With others: open to them, those who came, what others build now; only whoever opened it publishes. Who builds along is seen, and what he has chosen.
    {Bench t;t.e.apply("put checkpoint 50 10 0",{},1);t.e.apply("put mule 80 10 0",{},1);creator::Along a;a.open={{"b7","Ridge run","Ann",2}};auto of=[&](const char* id)->const overlay::Card*{static std::vector<creator::Deed> d;d=creator::deeds(t.e,{},"","",a);for(auto& x:d)if(x.id==id)return &x.card;return nullptr;};
     CHECK(of("do:together")&&of("do:along b7")&&of("do:along b7")->name=="Build with Ann"&&of("do:along b7")->text.find("Ridge run")!=std::string::npos&&!of("do:alone"));
     a.on=true;a.mine=false;a.by="Ann";a.with={"Ann","Bea"};CHECK(!of("do:together")&&!of("do:along b7")&&of("do:alone")->text.find("Ann and Bea build this job with you")==0&&of("do:publish")->tag=="Not yet"&&of("do:publish")->text.find("only Ann")!=std::string::npos);a.mine=true;CHECK(of("do:publish")->tag.empty());
     creator::Painter p;creator::View v;v.editor=&t.e;v.hand=&t.hand;t.e.apply("sel none",{},1);v.builders={{"Bea",{10,20,30},90,{t.e.draft().objects[0].id}}};const auto s=p.paint(v);bool eye=false,held=false;for(auto& l:s.labels){eye|=l.text=="Bea"&&l.at[0]==10;held|=l.sub.find("Bea")!=std::string::npos;}CHECK(eye&&held&&s.chips.back().text=="With Bea");
     v.builders[0].at={20,20,30};double x=0;for(int i=0;i<3;++i)for(auto& l:p.paint(v).labels)if(l.text=="Bea")x=l.at[0];CHECK(x>10&&x<20);}
    // A home: what of the draft may stay for good, in the place of which one, and why not.
    {Bench t;creator::Stay y;auto of=[&]()->std::optional<overlay::Card>{for(auto& x:creator::deeds(t.e,{},"","",{},y))if(x.id=="do:stay")return x.card;return std::nullopt;};
     CHECK(!of());y.why="";CHECK(of()&&of()->tag=="Not yet");t.e.apply("put mule 60 10 0",{},1);CHECK(of()->tag=="Not yet");t.e.apply("put sign 30 10 0",{},1);CHECK(of()->tag.empty()&&of()->name=="Let it stay here");
     y.id="p1";y.name="Shed";CHECK(of()->text.find("In the place of \"Shed\"")==0);y.open=true;CHECK(of()->name=="Put your home back");y.why="No server";CHECK(of()->text=="No server"&&of()->tag=="Not yet");
     const auto hub=[&]()->std::optional<overlay::Card>{for(auto& x:creator::deeds(t.e,{},"","",{},y))if(x.id=="do:hub")return x.card;return std::nullopt;};CHECK(!hub());y.owner=true;CHECK(hub()&&hub()->tag.empty()&&hub()->name=="Make it the hub");y.hub="Square";CHECK(hub()->text.find("\"Square\"")!=std::string::npos);
     // Somebody there who shows what there is to play, once they were heard out.
     t.e.apply("put person:porter 10 10 0",{},1);CHECK(t.e.apply("set opens matches",{},2).ok&&!t.e.apply("set opens nothing",{},2).ok);t.e.apply("set field say1",{},3);t.e.apply("write Come and play.",{},3);
     const auto text=jobs::canonical(t.e.draft());const auto back=jobs::parse(text,nullptr,true);CHECK(text.find("\"opens\":\"matches\"")!=std::string::npos&&back&&jobs::formatOf(*back)==jobs::Format&&back->objects.back().talk.opens=="matches");
     CHECK(t.e.apply("set opens none",{},4).ok&&jobs::canonical(t.e.draft()).find("opens")==std::string::npos);}
    // What was set off and why, for whoever tries it.
    {Bench t;for(auto l:{"put area 100 10 0","put mule 120 10 0","set count 3","set opt.wait 10"})t.e.apply(l,{},1);const auto area=t.e.draft().areas[0].id,m=t.e.draft().objects[0].id;auto say=[&]{return creator::because(t.e.draft(),t.e.draft().triggers.back().id);};
     CHECK(say()=="MULE x3, in 10 s: you are near");t.e.apply("sel "+area,{},1);t.e.apply("link "+m,{},1);CHECK(say()=="MULE x3, in 10 s: someone is in the area"&&creator::because(t.e.draft(),"none").empty());
     t.e.apply("put soldier 130 10 0",{},1);const auto k=t.e.draft().objects[1].id;t.e.apply("sel "+m,{},1);t.e.apply("seladd "+k,{},1);CHECK(t.e.apply("set pick 1",{},1).ok);const auto id=t.e.draft().triggers.back().id;CHECK(creator::because(t.e.draft(),id,2)=="This time "+std::string(creator::find("soldier")->name)+": someone is in the area"&&creator::because(t.e.draft(),id,1)=="This time MULE x3, in 10 s: someone is in the area");}
    // The game's songs, once they are known: a shelf of their own, found by the search, placed as a zone that says which; before that no shelf and no row.
    {Bench t;t.e.apply("put area 100 10 0",{},1);auto row=[&](const char* l)->const creator::Setting*{static std::vector<creator::Setting> v;v=creator::settings(t.e);for(auto& r:v)if(r.look.label==l)return &r;return nullptr;};
     const size_t before=creator::kinds().size(),shelves=creator::shelves().size();CHECK(!row("Song")&&!creator::find("song:22"));
     CHECK(creator::songs({{22,"Bones","LOW ROAR",169},{60,"Car Go Fast","Ludvig Forssell",325}})&&!creator::songs({{22,"Bones","LOW ROAR",169},{60,"Car Go Fast","Ludvig Forssell",325}})&&creator::kinds().size()==before+2&&creator::shelves().size()==shelves+1);
     const auto* k=creator::find("song:22");CHECK(k&&k->name=="Bones"&&k->text=="LOW ROAR, 2:49"&&k->shelf=="Songs");
     {flyedit::Hand all(creator::items(),creator::bar());std::vector<std::string> drawn;for(auto& s:creator::shelves())drawn.push_back(s.name);CHECK(all.shelves()==drawn);}   // the row that is lit is the one that lies open
     // Lent for as long as somebody with a route is chosen: then what he had in his hand is there again, unless he took something else.
     {using K=flyedit::Key;flyedit::Hand h(creator::items(),creator::bar());const auto bar=h.bar();h.hold("mule");h.lend("patrol");CHECK(h.item()=="patrol");h.lend("patrol");h.back();CHECK(h.item()=="mule"&&h.bar()==bar);
      h.lend("patrol");h.hold("truck");h.back();CHECK(h.item()=="truck"&&h.bar()==bar);h.lend("patrol");h.open(true);for(char c:std::string("zip"))h.type(c);h.key(K::Take);const auto took=h.item();CHECK(took=="zipline");h.back();CHECK(h.item()==took);h.lend("nothing like it");CHECK(h.item()==took);}
     flyedit::Hand h(creator::items(),creator::bar());h.open(true);for(char c:std::string("car go"))h.type(c);CHECK(h.cards().size()==1&&h.cards()[0]->id=="song:60");
     CHECK(row("Song")&&row("Song")->look.value=="None"&&row("Song")->more=="set song 22"&&t.e.apply("set song 22",{},1).ok&&row("Song")->look.value=="Bones"&&row("Song")->help.find("LOW ROAR")!=std::string::npos&&row("Song")->more=="set song 60"&&row("Song")->less=="set song 0");
     CHECK(creator::because(t.e.draft(),t.e.draft().triggers.back().id)=="Bones, LOW ROAR: someone is in the area");creator::Painter p;creator::View v;v.editor=&t.e;v.hand=&t.hand;bool said=false;for(auto& l:p.paint(v).labels)said|=l.text=="Bones, LOW ROAR";CHECK(said);
     t.e.apply("sel none",{},1);CHECK(row("Song at the start")&&t.e.apply("set song 60",{},1).ok&&creator::because(t.e.draft(),t.e.draft().triggers.back().id)=="Car Go Fast, Ludvig Forssell: the job begins");
     CHECK(creator::songs({})&&creator::kinds().size()==before&&creator::shelves().size()==shelves&&creator::songName(22)=="Song 22");}
    // What everybody begins with: a number, then of which kind; without a delivery point the row says what is missing. In a match for points only where it is set already.
    {Bench t;auto row=[&](const char* l){for(auto& r:creator::settings(t.e))if(r.look.label==l)return r;return creator::Setting{};};auto go=[&](const std::string& l){return t.e.apply(l,{},1).ok;};auto chip=[&](const char* w){creator::View v;v.editor=&t.e;v.hand=&t.hand;for(auto& c:creator::Painter().paint(v).chips)if(c.text==w)return true;return false;};
     auto g=row("Everyone begins with");CHECK(g.look.value=="Nothing"&&!g.look.changed&&g.less.empty()&&row("Which crates").look.label.empty()&&go(g.more));g=row("Everyone begins with");
     CHECK(g.look.value=="1 crate"&&g.look.changed&&g.help.find("no delivery point")!=std::string::npos&&chip("1 crate each")&&go(g.more)&&row("Everyone begins with").look.value=="2 crates"&&chip("2 crates each")&&!t.e.valid());
     CHECK(go("put finish 90 10 0")&&go("sel none")&&t.e.valid()&&row("Everyone begins with").help.find("On their backs")==0&&row("Which crates").look.value==creator::find("resins_small")->name&&go(row("Which crates").more)&&row("Which crates").look.value==creator::find("resins")->name&&creator::ideas(t.e,creator::Words::Job)[0].find(" delivery")!=std::string::npos);
     CHECK(go("set give 20")&&row("Everyone begins with").more.empty()&&go("set give 1")&&go(row("Everyone begins with").less)&&row("Everyone begins with").look.value=="Nothing"&&!chip("1 crate each"));
     CHECK(go("set points 50")&&row("Everyone begins with").look.label.empty()&&go("set give 2")&&row("Everyone begins with").look.value=="2 crates");}
    // Words to choose from: they fit the job, are all different, and the editor takes each of them.
    {using W=creator::Words;Bench t;t.e.apply("put capture 50 10 0",{},1);t.e.apply("sel none",{},1);auto v=creator::ideas(t.e,W::Job);CHECK(v.size()>=8&&v[0].find(" match")!=std::string::npos);
     t.e.apply("set teams 2",{},1);CHECK(creator::ideas(t.e,W::Job)[0].find(" battle")!=std::string::npos);Bench c;c.e.apply("put resins 9 10 0",{},1);c.e.apply("sel none",{},1);CHECK(creator::ideas(c.e,W::Job)[0].find(" delivery")!=std::string::npos);
     for(auto w:{W::Job,W::Thing,W::Own,W::Message}){auto all=creator::ideas(t.e,w);CHECK(std::set<std::string>(all.begin(),all.end()).size()==all.size()&&all.size()>=8);for(auto& x:all)CHECK(x.size()<=(w==W::Own?kits::NameMax:w==W::Message?jobs::MessageMax:jobs::NameMax));}
     for(auto& x:creator::ideas(t.e,W::Job))CHECK(t.e.apply("write "+x,{},1).ok&&t.e.draft().name==x);}
    // "On a strand" can be done: whoever leaps, holds on to what hangs over the way and lets go at the right moment gets through every gate without touching the ground.
    {using V=leap::Vec3;std::vector<std::array<V,2>> slabs;std::vector<std::pair<V,double>> gates;V end{};double wide=0;leap::Tune can;can.metres=0;
     for(auto& part:creator::parts("start:strands")){const auto on=creator::spot(part,{0,0,0},0);const auto size=[&](const char* k){for(auto& l:part.then)if(l.rfind(k,0)==0)return std::atof(l.c_str()+std::strlen(k));return 0.;};
        if(const auto* k=scenerykinds::find(part.what))slabs.push_back({V{on.x-k->w*.05,on.z-k->d*.05,part.lift*.1},V{on.x+k->w*.05,on.z+k->d*.05,part.lift*.1+k->h*.1}});
        else if(part.what==scene::Gate)gates.push_back({V{on.x,on.z,part.lift*.1},size("set size ")});else if(part.what=="finish"){end={on.x,on.z,0};wide=size("set size ");}else if(part.what.empty()){can.strand+=size("set strand ");can.metres+=size("set leap ");}}
     CHECK(slabs.size()==4&&gates.size()==4&&wide>0&&can.strand>0&&can.metres>0);leap::World w;
     w.hit=[&](const V& a,const V& b)->std::optional<V>{double best=b[2]<0&&a[2]>=0?a[2]/(a[2]-b[2]):2;for(auto& s:slabs){double in=0,out=1;for(size_t k=0;k<3;++k){const double d=b[k]-a[k]+1e-12;double u=(s[0][k]-a[k])/d,v=(s[1][k]-a[k])/d;if(u>v)std::swap(u,v);in=std::max(in,u);out=std::min(out,v);}if(in<=out)best=std::min(best,in);}
        if(best>1)return std::nullopt;return V{a[0]+(b[0]-a[0])*best,a[1]+(b[1]-a[1])*best,a[2]+(b[2]-a[2])*best};};
     w.ground=[&](double x,double y,double z)->std::optional<double>{double g=0;for(auto& s:slabs)if(x>s[0][0]&&x<s[1][0]&&y>s[0][1]&&y<s[1][1]&&s[1][2]<=z)g=std::max(g,s[1][2]);return g;};
     for(double letGo:{20.,27.,34.})for(double fps:{40.,60.,120.}){leap::Leaper l;strandbot::Bot he;he.letGo=letGo;V at{};size_t next=0,missed=0;int lands=0;double secs=0,low=99;bool home=false;
        for(;secs<60&&!home;secs+=1/fps){const V was=at,to=next<gates.size()?gates[next].first:end;const auto in=he.step(l,at,to,can,w,1/fps);const auto r=l.step(1/fps,at,in,can,w);at=l.at();lands+=r.landed;if(l.strand()&&l.swings())low=std::min(low,at[2]);
            if(next<gates.size()){gate::Gate g;g.on=true;g.yaw=0;g.up=unsigned(to[2]);if(gate::through({to[0],0,to[1]},gates[next].second,g,{was[0],was[2],was[1]},{at[0],at[2],at[1]},uint64_t(1000/fps)+1))++next;else missed+=was[1]<to[1]&&at[1]>=to[1];}
            else home=std::hypot(at[0]-end[0],at[1]-end[1])<wide;}
        if(!home||missed>1||lands)std::printf("strands let go %.0f at %.0f fps: %s in %.1f s, %zu missed, %d landings\n",letGo,fps,home?"home":"lost",secs,missed,lands);
        CHECK(home&&missed<=1&&lands==0&&secs<45&&low>1.5);}}
    // Y on a thing that can be linked links it instead of copying onto it.
    {flyedit::Hand h({{"area","Area","The job"}});Buttons none,y;y.copy=true;Aim a;a.found=true;a.thing="o1";flyedit::Seen s;s.chosen=1;h.step(none,a,s,0);
     a.link=flyedit::Link::On;auto o=h.step(y,a,s,10);CHECK(o.lines.size()==1&&o.lines[0]=="link o1");h.step(none,a,s,20);
     a.link=flyedit::Link::No;o=h.step(y,a,s,30);CHECK(o.lines.size()==1&&o.lines[0].rfind("dup ",0)==0);}
    // Several at once: Ctrl and a click adds, V chooses what is around (again: further out), J joins them, and they move as one, each on its ground.
    {Bench t;t.e.ground([](double x,double,double)->std::optional<double>{return x>=300?std::optional<double>(20+x/100):std::nullopt;});
     for(auto l:{"put mule 40 10 0","set count 3","put mule 60 10 0","put shelter 50 10 30","put checkpoint 200 10 0","sel none"})t.e.apply(l,{},1);
     t.press(&Buttons::act,t.aim(40,0));Buttons c;c.act=c.add=true;t.step(c,t.aim(60,0));t.step({},t.aim(60,0));CHECK(t.seen().chosen==2&&t.said.empty());
     t.step(c,t.aim(60,0));t.step({},t.aim(60,0));CHECK(t.seen().chosen==1);t.press(&Buttons::join,t.aim(60,90));CHECK(!t.seen().grouped);              // one alone is not joined
     t.press(&Buttons::around,t.aim(50,1));CHECK(t.seen().chosen==2);t.press(&Buttons::around,t.aim(50,1));CHECK(t.seen().chosen==3);               // 20 m, then 40 m
     t.press(&Buttons::join,t.aim(50,10));CHECK(t.seen().grouped);t.press(&Buttons::leave,t.aim(50,90));t.press(&Buttons::act,t.aim(50,30));CHECK(t.seen().chosen==3);   // one of them is all of them
     const auto was=t.e.draft();t.e.apply("moveto 340 20 0",{},t.now+=5000);CHECK(t.e.draft().objects[0].spawn.at.x-was.objects[0].spawn.at.x==t.e.draft().objects[1].spawn.at.x-was.objects[1].spawn.at.x);
     std::vector<double> hs;for(auto& o:t.e.things())if(o.id!="start"&&o.kind!=scene::Kind::Checkpoint)hs.push_back(o.at.y-20-o.at.x/100);int own=0;for(double h:hs)own+=std::fabs(h)<1e-6;CHECK(hs.size()==3&&own>=2);
     // Kept as a thing of his own, taken from the catalogue in another job, put down whole and undone whole; then forgotten.
     {Buttons k;k.keep=true;t.step(k,t.aim(50,90));CHECK(t.keep);t.step({},t.aim(50,90));}const auto kept=t.e.apply("keep MULE camp",{},1);CHECK(kept.ok&&kept.effect==jobeditor::Effect::Keep&&kept.file=="mule-camp");
     Bench u;std::string why;auto k=kits::decode(kept.text,&why);CHECK(k&&k->things.size()==3&&k->name=="MULE camp"&&kits::encode(*k)==kept.text);if(k){u.e.kits({*k});u.hand.mine(creator::mine(u.e));}
     CHECK(u.hand.shelves().size()==creator::shelves().size()+1&&u.hand.shelves()[1]=="My things");u.hand.open(true);u.hand.point(1,flyedit::Hand::npos);CHECK(u.hand.cards().size()==1&&u.hand.cards()[0]->text=="4 MULE, Timefall shelter");
     {creator::Painter p;creator::View v;v.editor=&u.e;v.hand=&u.hand;const auto s=p.paint(v);CHECK(s.catalogue.shelves.size()==u.hand.shelves().size()&&s.catalogue.cards.size()==1&&s.catalogue.cards[0].facts=="4 MULE|Timefall shelter");}
     u.hand.key(flyedit::Key::Take);u.press(&Buttons::act,u.aim(100,0));CHECK(u.e.draft().objects.size()==3&&u.seen().chosen==3&&u.seen().grouped&&u.refused==0);
     {creator::Painter p;creator::View v;v.editor=&u.e;v.hand=&u.hand;v.aim=u.aim(300,0);const auto s=p.paint(v);if(s.rings.size()!=10)std::printf("rings %zu labels %zu\n",s.rings.size(),s.labels.size());CHECK(s.rings.size()==4+3+3);}          // the three, each of the 3 MULEs, the start, and where the next three would stand
     u.press(&Buttons::undo,u.aim(300,0));CHECK(u.e.draft().objects.empty());
     u.hand.open(true);u.hand.point(1,0);Buttons x;x.remove=true;auto o=u.hand.step(x,u.aim(0,300),u.seen(),999999);CHECK(o.lines.empty());u.hand.step({},u.aim(0,300),u.seen(),1000010);o=u.hand.step(x,u.aim(0,300),u.seen(),1000020);CHECK(o.lines==std::vector<std::string>{"forget kit:mule-camp"});
     u.e.kits({});u.hand.mine({});CHECK(u.hand.shelves().size()==creator::shelves().size()&&u.hand.itemOf(u.hand.item()));
     // What is not a file of ours, or names something this build has not, is refused with a reason.
     CHECK(!kits::decode("{}",&why)&&!kits::decode("no",&why)&&!kits::decode(R"({"format":1,"name":"x","things":[{"kind":"enemy","asset":"mule","at":[0,0,99999]}]})",&why)&&!kits::decode(R"({"format":1,"name":"x","things":[{"kind":"start","at":[0,0,0]}]})",&why));
     auto odd=kits::decode(R"({"format":1,"name":"x","things":[{"kind":"enemy","asset":"dragon","at":[0,0,0]}]})",&why);CHECK(odd.has_value());if(odd){u.e.kits({*odd});CHECK(!u.e.apply("put kit:x 5 10 5",{},1).ok&&u.e.draft().objects.empty());}
     CHECK(!t.e.apply("keep ",{},1).ok&&!Bench().e.apply("keep Gate",{},1).ok&&kits::idOf("  A b!!c ")=="a-b-c"&&kits::idOf("!!")=="thing");}
    {   // a ring that lies flat hangs over the highest land under it: never lower than it was, never far up, and as it was where the land is not known
     using L=std::optional<double>;const auto on=[](double height,auto land){return creator::overLand(0,0,height,10,[&](double x,double z)->L{return land(x,z);});};
     CHECK(on(1,[](double,double){return L(0);})==0&&on(1,[](double,double){return L();})==0&&on(0,[](double,double){return L(500);})==12);
     const double up=on(1,[](double x,double){return L(x*.5);});CHECK(up>3.9&&up<4.1);}
    {   // a ready job turns to where it has room for what is level in it: not at all on flat ground, along a slope and not up it, away from a wall; and it says when there is none
     using L=std::optional<double>;const jobs::Point at{100,50,200};unsigned jobs_=0,level=0;creator::deal(7);
     for(auto& k:creator::items())if(creator::whole(k.id)){const auto v=creator::parts(k.id);++jobs_;for(auto& p:v)if(p.level){++level;break;}
         const auto l=creator::room(v,at,33,[](double,double){return L(50);});if(l.steep()>0||l.heading!=33)std::printf("%s: turned to %.0f, steep %.2f\n",k.id.c_str(),l.heading,l.steep());CHECK(l.steep()==0&&l.heading==33&&l.up==0);
         const auto none=creator::room(v,at,33,[](double,double){return L();});CHECK(none.heading==33&&none.steep()==0);}
     CHECK(jobs_>=30&&level>=5);
     const auto slope=[&](double x,double){return L(50+(x-at.x)*.3);};const auto wall=[&](double,double z){return L(z>at.z+30?120:50);};const auto bowl=[&](double x,double z){return L(50+std::max(0.,std::hypot(x-at.x,z-at.z)-8)*.9);};
     for(const char* id:{"start:sumo","start:strands","start:portals","start:course","start:rope"}){const auto v=creator::parts(id);
         const auto up=creator::lie(v,at,90,slope);CHECK(up.steep()>0);const auto a=creator::room(v,at,90,slope);if(a.steep()>0)std::printf("%s on a slope: %.0f, steep %.2f\n",id,a.heading,a.steep());CHECK(a.steep()==0&&a.heading!=90&&std::fabs(a.heading-90)<=180);
         {creator::Room r;r.begin(v,at,90);unsigned waits=0;while(!r.step(slope,[]{return false;}))++waits;CHECK(waits>0&&r.done()&&r.found().heading==a.heading);r.begin(v,at,90,false);CHECK(r.step(slope,[]{return false;})&&r.found().heading==90&&r.found().up==up.up);}   // a try at a time; and a scene is not turned
         const auto b=creator::room(v,at,0,wall);CHECK(b.steep()==0&&b.heading!=0);
         for(int by=15;by<std::fabs(b.heading);by+=15)for(int s:{-1,1})CHECK(creator::lie(v,at,s*by,wall).steep()>0);                              // no more than it takes
         const auto c=creator::room(v,at,0,bowl);CHECK(c.steep()>0);for(int h=0;h<360;h+=15)CHECK(creator::lie(v,at,h,bowl).steep()>=c.steep()-.02);}      // the best there is
     // What is built there: none of it in a house beside him or up on its roof, and the first goal not behind it; what is under the roof he stands under himself is let be.
     const auto flat=[](double,double){return L(50);};const auto box=[&](double x0,double x1,double z,double high,double y=0){return creator::Built{[=](double x,double w){return std::optional<creator::Built::Reach>({50,x>at.x+x0&&x<at.x+x1&&std::fabs(w-at.z)<z?high:50});},
         [=](const jobs::Point& a,const jobs::Point& b){for(int i=0;i<=400;++i){const double t=i/400.,x=a.x+(b.x-a.x)*t,w=a.z+(b.z-a.z)*t,h=a.y+(b.y-a.y)*t;if(x>at.x+x0&&x<at.x+x1&&std::fabs(w-at.z)<z&&h>y&&h<high)return false;}return true;}};};
     const auto house=box(25,85,28,78),fence=box(5,7,4,58),hall=box(-18,18,18,60,56);
     for(const char* id:{"start:course","start:strands","start:escort","start:sumo","start:race","start:delivery","start:hunt"}){const auto v=creator::parts(id);
         const auto in=creator::lie(v,at,90,flat,house);CHECK(in.shut>0&&in.tight()>=2);const auto a=creator::room(v,at,90,flat,house);if(a.steep()>0)std::printf("%s beside a house: %.0f, steep %.2f\n",id,a.heading,a.steep());CHECK(a.steep()==0&&!a.shut&&!a.unseen&&a.heading!=90);
         for(int by=15;by<std::fabs(a.heading-90);by+=15)for(int s:{-1,1})CHECK(creator::lie(v,at,90+s*by,flat,house).steep()>0);
         const auto roof=[&](double x,double z){return L(house.reach(x,z)->top);};CHECK(creator::lie(v,at,90,flat,{}).shut==0);if(std::string(id)=="start:race"||std::string(id)=="start:delivery")CHECK(creator::lie(v,at,90,roof,house).shut>0);}   // the floor there is its roof: not up there either
     for(const char* id:{"start:course","start:race"}){const auto v=creator::parts(id);const auto f=creator::lie(v,at,90,flat,fence);CHECK(!f.shut&&f.unseen&&f.steep()==1&&f.tight()==0);const auto a=creator::room(v,at,90,flat,fence);CHECK(a.steep()==0&&a.heading!=90);
         CHECK(!creator::lie(v,at,90,flat,box(70,72,4,58)).unseen&&creator::lie(v,at,90,flat,hall).shut==0&&!creator::lie(v,at,90,flat,hall).unseen);}
     const auto deep=box(-14,200,14,62,57);for(const char* id:{"start:course","start:strands","start:race"}){const auto v=creator::parts(id);const auto in=creator::lie(v,at,90,flat,deep),out=creator::room(v,at,90,flat,deep);   // in a hall that is open behind him: out of it the short way
         CHECK(in.under>.6&&out.under<.34&&out.steep()<in.steep()&&!out.unseen&&!out.shut&&std::fabs(out.heading-90)>=30);for(int h=0;h<360;h+=15)CHECK(creator::lie(v,at,h,flat,deep).steep()>=out.steep()-.02);CHECK(creator::lie(v,{at.x-60,at.y,at.z},90,flat,deep).under==0);}
     const creator::Built tube{deep.reach,[&](const jobs::Point& a,const jobs::Point& b){for(int i=0;i<=400;++i){const double t=i/400.,x=a.x+(b.x-a.x)*t,w=a.z+(b.z-a.z)*t;if(x>at.x-14&&std::fabs(w-at.z)>13&&std::fabs(w-at.z)<15)return false;}return deep.free(a,b);}};
     for(const char* id:{"start:course","start:strands","start:race","start:escort","start:sumo"}){const auto out=creator::room(creator::parts(id),at,90,flat,tube);if(out.under>.4||std::fabs(out.heading-270)>60)std::printf("%s out of a hall with walls: %.0f, %.2f\n",id,out.heading,out.under);CHECK(out.under<.4&&!out.shut&&std::fabs(out.heading-270)<=60);}   // not through its walls
     const auto hunt=creator::parts("start:hunt");unsigned walls=0;double low=1e9;for(auto& p:hunt)if(p.apart){++walls;const auto on=creator::spot(p,at,90);low=std::min(low,*slope(on.x,on.z));}
     const auto h=creator::room(hunt,at,90,slope);CHECK(walls==5&&h.heading==90&&h.apart&&std::fabs(*h.apart-low)<1e-9&&low>75&&h.up==0&&h.rise>1&&h.rise<=2);
     const auto cliff=[&](double x,double z){const double d=x-at.x;return L(50+(std::fabs(z-at.z)<30&&d>95?(d-95)*2:0));};const auto k=creator::room(hunt,at,90,cliff);CHECK(creator::lie(hunt,at,90,cliff).steep()>0&&k.steep()==0&&k.heading!=90);   // where one would step over its walls it does not stand
     const auto ship=creator::parts("start:ship");const auto hills=[&](double x,double z){return L(x<at.x-60&&std::fabs(z-at.z)<150?95:50);};CHECK(creator::lie(ship,at,0,hills).in>5&&creator::room(ship,at,0,hills).steep()==0);}   // nor does it begin with its hull in the mountain
    // From Sam into the air: at once, or as soon as nothing keeps him any more (he sits on a trike), and not hours later.
    {using flyedit::Wish;using S=Wish::Step;Wish w;CHECK(w.step(false,5000)==S::Open&&!w.waits());
     CHECK(w.step(true,5000)==S::Wait&&w.waits()&&w.step(true,20000)==S::Wait);
     CHECK(w.step(false,20500)==S::Wait&&w.step(false,20000+Wish::SettleMs)==S::Open&&!w.waits());                      // he has climbed down
     CHECK(w.step(true,30000)==S::Wait&&w.step(false,30100)==S::Wait&&w.step(true,30900)==S::Wait&&w.step(false,31500)==S::Wait);   // on it again
     CHECK(w.step(true,30000+Wish::AskMs-1)==S::Wait&&w.step(true,30000+Wish::AskMs)==S::Over&&!w.waits());
     CHECK(w.step(true,200000)==S::Wait);w.again(220000);CHECK(w.step(true,200000+Wish::AskMs)==S::Wait&&w.step(true,220000+Wish::AskMs)==S::Over);   // asked once more
     CHECK(w.step(true,300000,Wish::BackMs)==S::Wait&&w.step(true,300000+Wish::AskMs,Wish::BackMs)==S::Wait&&w.step(true,300000+Wish::BackMs,Wish::BackMs)==S::Over);
     w.again(700000);CHECK(!w.waits());Wish z;CHECK(z.step(true,0)==S::Wait&&z.waits());}
    if(!failures)std::puts("flyedit: place, choose, drag as one undo, settings, the bar, the catalogue and its search, every thing and every setting of it, whole jobs, the picture, play and leave");
    return failures?1:0;
}
