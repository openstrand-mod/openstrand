// Building from the air (flyedit.h): the buttons drive the real draft (jobeditor.h) through its edit lines.
#include "flyedit.h"
#include "jobeditor.h"
#include "scene.h"
#include "../common/test_support.h"
using namespace mod;using flyedit::Aim;using flyedit::Buttons;
struct Bench {
    jobeditor::Editor e;flyedit::Hand hand{{{"checkpoint","Checkpoint","Job"},{"area","Area","Job"},{"mule","MULE","Enemies"}}};uint64_t now=1000;size_t refused=0;std::string said;flyedit::Leave left=flyedit::Leave::No;
    Bench(){jobeditor::Here h;h.known=true;h.at={0,10,0};e.apply("new",h,1);step({},aim(0,900));}
    Aim aim(double x,double z){Aim a;a.found=true;a.at={x,10,z};a.from={x,60,z-30};scene::Scene s;s.load(e.things());a.thing=s.pick(a.from,a.at,2);return a;}
    flyedit::Seen seen(){flyedit::Seen s;s.chosen=e.selected().size();for(auto& o:e.things())if(s.chosen&&o.id==e.selected()[0]){s.area=o.kind==scene::Kind::Area;s.size=o.radius;s.count=o.kind==scene::Kind::Enemy?o.count:0;}return s;}
    void step(const Buttons& b,const Aim& a,uint64_t ms=50){now+=ms;auto o=hand.step(b,a,seen(),now);said=o.say;left=o.leave;for(auto& l:o.lines)if(!e.apply(l,{},now).ok)++refused;}
    void press(bool Buttons::*b,const Aim& a){Buttons x;x.*b=true;step(x,a);step({},a);}
};
int main(){
    {Bench t;CHECK(t.hand.item().empty());t.press(&Buttons::act,t.aim(50,0));CHECK(t.e.draft().checkpoints.empty());   // an empty hand places nothing
     t.press(&Buttons::next,t.aim(50,0));CHECK(t.hand.item()=="checkpoint");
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
    {Bench t;t.hand.hold("mule");t.press(&Buttons::act,t.aim(50,0));CHECK(t.e.draft().objects.size()==1&&t.seen().chosen==1);
     t.press(&Buttons::more,t.aim(50,20));t.press(&Buttons::more,t.aim(50,20));t.press(&Buttons::fewer,t.aim(50,20));CHECK(t.e.draft().objects[0].spawn.count==2);
     Buttons more;more.more=true;for(int i=0;i<40;++i)t.step(more,t.aim(50,20));CHECK(t.e.draft().objects[0].spawn.count>8&&t.e.draft().objects[0].spawn.count<25);   // held: quicker
     t.step({},t.aim(50,20));t.press(&Buttons::copy,t.aim(90,0));CHECK(t.e.draft().objects.size()==2&&t.e.draft().objects[1].spawn.at.x==90);
     t.press(&Buttons::remove,t.aim(50,0));CHECK(t.e.draft().objects.size()==1&&t.e.draft().objects[0].spawn.at.x==90);   // what is pointed at, not what was chosen
     t.press(&Buttons::remove,t.aim(200,0));CHECK(t.e.draft().objects.size()==1);
     t.press(&Buttons::category,t.aim(0,50));CHECK(t.hand.item()=="checkpoint");t.press(&Buttons::next,t.aim(0,50));CHECK(t.hand.item()=="area");t.press(&Buttons::category,t.aim(0,50));CHECK(t.hand.item()=="mule");t.press(&Buttons::category,t.aim(0,50));CHECK(t.hand.item()=="area");t.press(&Buttons::act,t.aim(0,60));t.press(&Buttons::more,t.aim(0,90));CHECK(t.e.draft().areas.size()==1&&t.e.draft().areas[0].radius==35&&t.refused==0);}
    // The key that began the flight is still down (live 2026-12-22: F6 landed again in the tick it took off): it counts once let go.
    {Bench t;t.hand.stop();Buttons key;key.leave=true;for(int i=0;i<5;++i){t.step(key,t.aim(0,900));CHECK(t.left==flyedit::Leave::No);}
     t.step({},t.aim(0,900));t.step(key,t.aim(0,900));CHECK(t.left==flyedit::Leave::ToSam);t.step(key,t.aim(0,900));CHECK(t.left==flyedit::Leave::No);
     Buttons turn;turn.right=true;t.hand.stop();t.hand.hold("checkpoint");t.step(turn,t.aim(0,900),1000);t.step(turn,t.aim(0,900),1000);CHECK(t.refused==0&&t.hand.item()=="checkpoint");}
    // No ground under the aim (sky, or not loaded): said, nothing placed. Leaving in a drag ends it; play and leave are told apart.
    {Bench t;t.hand.hold("checkpoint");Aim sky;t.step(Buttons{true},sky);CHECK(!t.said.empty()&&t.e.draft().checkpoints.empty());t.step({},sky);
     t.press(&Buttons::act,t.aim(50,0));Buttons hold;hold.act=true;t.step(hold,t.aim(50,0));t.step(hold,t.aim(60,0));CHECK(t.e.draft().checkpoints[0].at.x==60);
     hold.leave=true;t.step(hold,t.aim(70,0));CHECK(t.left==flyedit::Leave::ToSam&&t.refused==0);t.step({},t.aim(70,0));CHECK(t.left==flyedit::Leave::No);
     t.press(&Buttons::act,t.aim(200,0));t.press(&Buttons::undo,t.aim(300,0));CHECK(t.e.draft().checkpoints.size()==1&&t.e.draft().checkpoints[0].at.x==60);
     Buttons play;play.play=true;t.step(play,t.aim(0,0));CHECK(t.left==flyedit::Leave::Play);
     CHECK(t.hand.text(t.aim(0,200),t.seen(),true).find("A: place it here")!=std::string::npos&&t.hand.text(t.aim(0,200),t.seen(),false).find("Click: place it here")!=std::string::npos&&t.hand.text(sky,t.seen(),true).find("Point at the ground")!=std::string::npos);}
    // Y on a thing that can be linked links it instead of copying onto it.
    {flyedit::Hand h({{"area","Area","The job"}});Buttons none,y;y.copy=true;Aim a;a.found=true;a.thing="o1";flyedit::Seen s;s.chosen=1;h.step(none,a,s,0);
     a.link=flyedit::Link::On;auto o=h.step(y,a,s,10);CHECK(o.lines.size()==1&&o.lines[0]=="link o1");h.step(none,a,s,20);
     a.link=flyedit::Link::No;o=h.step(y,a,s,30);CHECK(o.lines.size()==1&&o.lines[0].rfind("dup ",0)==0);}
    if(!failures)std::puts("flyedit: place, choose, drag as one undo, copy, turn, count, size, delete what is pointed at, play and leave");
    return failures?1:0;
}
