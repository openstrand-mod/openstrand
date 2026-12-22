// Building from the air (flyedit.h): the buttons drive the real draft (jobeditor.h) through its edit lines.
#include "flyedit.h"
#include "creator.h"
#include "jobeditor.h"
#include "scene.h"
#include "../common/test_support.h"
#include "icons.h"
using namespace mod;using flyedit::Aim;using flyedit::Buttons;
struct Bench {
    jobeditor::Editor e;flyedit::Hand hand{creator::items(),creator::bar()};uint64_t now=1000;size_t refused=0;std::string said;flyedit::Leave left=flyedit::Leave::No;
    Bench(){jobeditor::Here h;h.known=true;h.at={0,10,0};e.apply("new",h,1);step({},aim(0,900));}
    Aim aim(double x,double z){Aim a;a.found=true;a.at={x,10,z};a.from={x,60,z-30};scene::Scene s;s.load(e.things());a.thing=s.pick(a.from,a.at,2);return a;}
    flyedit::Seen seen(){flyedit::Seen s;s.chosen=e.selected().size();if(s.chosen)s.first=e.selected()[0];for(auto& r:creator::settings(e))s.settings.push_back({r.less,r.more});return s;}
    void step(const Buttons& b,const Aim& a,uint64_t ms=50){now+=ms;auto o=hand.step(b,a,seen(),now);said=o.say;left=o.leave;for(auto& l:o.lines)if(!e.apply(l,{},now).ok)++refused;}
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
    // Every thing of the catalogue can be placed, and every setting it offers can be turned both ways.
    {size_t turned=0;for(auto& k:creator::kinds()){if(creator::whole(k.id))continue;
        CHECK(!k.name.empty()&&!k.text.empty()&&k.icon!=0&&k.icon!=icons::Blank);
        Bench t;if(k.id=="patrol")t.e.apply("put mule 20 10 0",{},1);
        const auto r=t.e.apply("put "+k.id+" 60 10 0",{},2);if(!r.ok)std::printf("%s: %s\n",k.id.c_str(),r.line.c_str());CHECK(r.ok&&t.e.selected().size()==1);uint64_t now=10000;
        const size_t rows=creator::settings(t.e).size();
        for(size_t i=0;i<rows;++i)for(int way=0;way<2;++way){const auto l=creator::settings(t.e);if(i>=l.size())break;const auto& line=way?l[i].less:l[i].more;if(line.empty())continue;
            const auto x=t.e.apply(line,{},now+=5000);++turned;if(!x.ok)std::printf("%s: %s: %s\n",k.id.c_str(),line.c_str(),x.line.c_str());CHECK(x.ok&&!l[i].help.empty());}
        if(t.e.draft().objects.size()&&k.id!="patrol"){t.e.apply("put checkpoint 300 10 0",{},now+=9000);if(!t.e.valid())std::printf("%s: %s\n",k.id.c_str(),t.e.errors().empty()?"":t.e.errors()[0].c_str());CHECK(t.e.valid());}}
     CHECK(turned>250);}
    // Every whole job can be played as it comes, and is one step of undo.
    for(auto& k:creator::kinds())if(creator::whole(k.id)){Bench t;t.hand.hold(k.id);const auto was=t.e.draft().checkpoints.size();std::vector<std::string> made;t.e.apply("batch begin",{},5);
        for(auto& p:creator::parts(k.id)){if(!p.what.empty()){char b[120];std::snprintf(b,sizeof b,"put %s %.1f 10 %.1f",p.what.c_str(),p.aside,p.ahead);CHECK(t.e.apply(b,{},6).ok);made.push_back(t.e.selected()[0]);}
            for(auto l:p.then){if(const auto n=l.find('@');n!=std::string::npos)l=l.substr(0,n)+made[size_t(std::atoi(l.c_str()+n+1))];const auto r=t.e.apply(l,{},7);if(!r.ok)std::printf("%s: %s: %s\n",k.id.c_str(),l.c_str(),r.line.c_str());CHECK(r.ok);}}
        t.e.apply("batch end",{},8);if(!t.e.valid())std::printf("%s: %s\n",k.id.c_str(),t.e.errors().empty()?"":t.e.errors()[0].c_str());CHECK(t.e.valid()&&t.e.things().size()>=4);t.e.apply("undo",{},9);CHECK(t.e.things().size()==1&&t.e.draft().checkpoints.size()==was);
        // Placed once: what was at hand before is back.
        Buttons a;a.act=true;const auto o=t.hand.step(a,t.aim(0,90),t.seen(),99999);CHECK(o.lines.size()==1&&o.lines[0].rfind("put start:",0)==0&&t.hand.item()=="checkpoint");}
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
     Buttons play;play.play=true;t.step(play,t.aim(0,0));CHECK(t.left==flyedit::Leave::Play);
     CHECK(t.hand.text(t.aim(0,200),t.seen(),true).find("A: Place")!=std::string::npos&&t.hand.text(t.aim(0,200),t.seen(),false).find("Click: Place")!=std::string::npos&&t.hand.text(sky,t.seen(),true).find("No ground here")!=std::string::npos);}
    // Save and share: P opens its shelf, the last; what is taken there is asked of the caller and is not in the hand. Publishing says why not.
    {Bench t;auto d=creator::deeds(t.e,{"draft-old-road","notes"},"");CHECK(d.size()==6&&d[0].id=="do:publish"&&d[0].card.tag=="Not yet"&&d[0].card.text.find("begin with a whole job")!=std::string::npos&&d[4].id=="do:open paste"&&d[5].id=="do:open draft-old-road"&&d[5].card.name=="Old road");
     t.e.apply("put checkpoint 50 10 0",{},1);t.e.apply("sel none",{},1);d=creator::deeds(t.e,{"draft-old-road"},"");CHECK(d[0].card.tag.empty()&&d[0].card.text.find("name it first")!=std::string::npos&&d[1].card.tag.empty());
     CHECK(creator::deeds(t.e,{},"No server")[0].card.text=="No server"&&creator::deeds(t.e,{},"No server")[1].card.tag.empty());
     t.hand.share(creator::deedItems(d));const auto held=t.hand.item();t.press(&Buttons::share,t.aim(0,300));CHECK(t.hand.open()&&t.hand.shelves()[t.hand.shelf()]=="Save and share"&&t.hand.cards().size()==6);
     {creator::Painter p;creator::View v;v.editor=&t.e;v.hand=&t.hand;v.deeds=d;const auto s=p.paint(v);CHECK(s.catalogue.shelves.back().name=="Save and share"&&s.catalogue.cards.size()==6&&s.catalogue.cards[0].verb=="Publish"&&s.catalogue.shelves.size()==t.hand.shelves().size());}
     t.press(&Buttons::act,t.aim(0,300));CHECK(!t.hand.open()&&t.hand.item()==held&&t.hand.taken()=="do:publish"&&t.hand.taken().empty()&&t.e.draft().checkpoints.size()==1);
     t.press(&Buttons::open,t.aim(0,300));t.press(&Buttons::left,t.aim(0,300));t.press(&Buttons::left,t.aim(0,300));CHECK(t.hand.shelves()[t.hand.shelf()]=="Save and share");}                               // on a controller: Back, LB twice
    // Y on a thing that can be linked links it instead of copying onto it.
    {flyedit::Hand h({{"area","Area","The job"}});Buttons none,y;y.copy=true;Aim a;a.found=true;a.thing="o1";flyedit::Seen s;s.chosen=1;h.step(none,a,s,0);
     a.link=flyedit::Link::On;auto o=h.step(y,a,s,10);CHECK(o.lines.size()==1&&o.lines[0]=="link o1");h.step(none,a,s,20);
     a.link=flyedit::Link::No;o=h.step(y,a,s,30);CHECK(o.lines.size()==1&&o.lines[0].rfind("dup ",0)==0);}
    if(!failures)std::puts("flyedit: place, choose, drag as one undo, settings, the bar, the catalogue and its search, every thing and every setting of it, whole jobs, the picture, play and leave");
    return failures?1:0;
}
