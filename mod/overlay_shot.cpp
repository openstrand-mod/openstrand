// The editor's screens as pictures, without the game: overlay-shot SCREEN BACKGROUND.ppm OUT.ppm FONTS/ (make overlay-shot).
// The draft, the hand and the picture are the real ones; only the ground is made up.
#include "help.h"
#include "creator.h"
#include "cards.h"
#include "arena.h"
#include "finder.h"
#include "chatfeed.h"
#include "groupmenu.h"
#include "hudcards.h"
#include "rowwords.h"
#include "welcome.h"
#include "../common/quicklines.h"
#include "overlay_shot.h"
#include "pickart.h"
#include "signart.h"
#include "overlay_ui.h"
#include "../common/tongue.h"
#include <cstring>
#include <fstream>
using namespace mod;
namespace {
struct Stage {
    jobeditor::Editor e;flyedit::Hand hand{creator::items(),creator::bar()};creator::Painter painter{[](double x,double y,double){return 100+1.2*std::sin(x/11)+.9*std::cos(y/9);}};
    creator::View v;overlay::Camera cam;uint64_t now=1000;double yaw=0;
    Stage(){jobeditor::Here h;h.known=true;h.at={0,100,-40};e.apply("new",h,1);look(0,-75,140,0,.42);}
    void look(double x,double y,double z,double heading,double pitch){const double h=heading*3.14159265358979/180;const float sh=float(std::sin(h)),ch=float(std::cos(h)),sp=float(std::sin(pitch)),cp=float(std::cos(pitch));
        cam.at={x,y,z};cam.rotation={ch,-sh,0,sh*cp,ch*cp,-sp,sh*sp,ch*sp,cp};cam.fov=75;yaw=heading;v.eye=cam.at;v.heading=heading;}
    void go(const std::string& l){const auto r=e.apply(l,{},now+=5000);if(!r.ok)std::fprintf(stderr,"%s: %s\n",l.c_str(),r.line.c_str());}
    void begin(const std::string& id,double x,double z){std::vector<std::string> made;const double h=yaw*3.14159265358979/180;
        for(auto& p:creator::parts(id)){if(!p.what.empty()){char b[160];std::snprintf(b,sizeof b,"put %s %.2f 100 %.2f",p.what.c_str(),x+p.ahead*std::sin(h)+p.aside*std::cos(h),z+p.ahead*std::cos(h)-p.aside*std::sin(h));go(b);made.push_back(e.selected().empty()?"":e.selected().front());}
            for(auto l:p.then){if(const auto at=l.find('@');at!=std::string::npos)l=l.substr(0,at)+made[size_t(std::atoi(l.c_str()+at+1))];go(l);}}}
    overlay::Scene scene(){v.editor=&e;v.hand=&hand;v.seen={};v.seen.chosen=e.selected().size();v.seen.row=e.canRow();if(v.seen.chosen)v.seen.first=e.selected().front();if(v.seen.chosen>1){v.seen.grouped=true;for(auto& o:e.things())if(std::find(e.selected().begin(),e.selected().end(),o.id)!=e.selected().end()&&o.group.empty())v.seen.grouped=false;}for(auto& s:creator::settings(e))v.seen.settings.push_back({s.less,s.more});v.seen.words=e.writing().most==jobs::MessageMax?"message":v.seen.chosen?"name":"name the job";return painter.paint(v);}
    void press(bool flyedit::Buttons::* b,int times=1){for(int i=0;i<times;++i){scene();flyedit::Buttons k;hand.step({},v.aim,v.seen,now+=1000);k.*b=true;for(auto& l:hand.step(k,v.aim,v.seen,now+=1000).lines)go(l);}hand.step({},v.aim,v.seen,now+=1000);}
};
}
int main(int n,char** a){
    if(n<5){std::puts("overlay-shot empty|build|mine|several|enemy|rules|catalogue|bosses|search|begin|write|wait|songs|song|host|guest|match|out|won|find|ask BACKGROUND.ppm OUT.ppm FONTS/ [WIDTH HEIGHT]");return 2;}
    if(const char* l=std::getenv("LARGER"))overlay::larger()=float(std::atof(l));
    const std::string what=a[1];
    // Some of the songs a game has, for the pictures.
    if(what=="songs"||what=="song"||what=="catalogue")creator::songs({{41,"Ghost","Alan Walker & Au/Ra",176},{106,"Path","Apocalyptica",186},{101,"Alone","Biting Elbows",180},{44,"Ludens","Bring Me The Horizon",276},{42,"Trigger","Khalid & Major Lazer",170},{22,"Bones","LOW ROAR",169},{21,"Don't Be So Serious","LOW ROAR",373},{15,"Anything You Need","LOW ROAR",195},{60,"Car Go Fast","Ludvig Forssell",325},{100,"Fragile","Midge Ure",379},{31,"Asylums For The Feeling feat. Leila Adu","SILENT POETS",428},{43,"Meanwhile... In Genova","The S.L.P.",205},{104,"Pale Yellow","Woodkid",250}});
    Stage s;s.v.pad=what=="enemy"||what=="bosses"||what=="name";using B=flyedit::Buttons;
    s.v.aim.found=true;s.v.aim.at={6,100,-8};
    if(what=="steps"||what=="build"||what=="enemy"||what=="write"||what=="name"||what=="wait"||what=="rules"||what=="keys"||what=="talk"){
        s.begin("start:capture",0,10);s.go("put mule 25 100 5");s.go("set count 3");s.go("put patrol 45 100 25");s.go("put patrol 15 100 45");s.go("put message -30 100 -20");s.go("write Hold the hill. They are coming.");s.go("put truck -20 100 -5");s.go("set yaw 45");s.go("sel none");
        if(what=="keys"){s.go("sel none");s.press(&B::help);}
        if(what=="steps"){s.v.steps={"First steps",{{"Tab","Take something from the catalogue",true},{"Click","Put it on the ground",true},{"W A S D","Fly around, up and down with E Q",false},{"Arrows","Choose it and change a setting",false},{"Enter","Play it",false}}};}
        if(what=="build"){s.v.say="placed Truck";s.v.good=true;s.v.saidAt=1;s.hand.hold("shelter");}
        if(what=="enemy"){for(auto& o:s.e.things())if(o.asset=="mule")s.go("sel "+o.id);s.go("set opt.life 250");s.press(&B::fewer,3);}
        if(what=="rules"){s.press(&B::fewer);s.press(&B::fewer,1);}
        if(what=="write"){s.v.asks="Message for whoever enters here";s.v.typed="Leave the cargo. Run";}
        if(what=="name"){s.go("sel none");s.v.asks="Name of the job";s.v.typed=creator::ideas(s.e,creator::Words::Job)[0];}
        if(what=="wait")s.v.waiting="Going to the start of the job";}
    if(what=="catalogue"||what=="bosses"||what=="search"){s.begin("start:delivery",0,-30);s.go("sel none");s.hand.hold(what=="bosses"?"octopus":"watchtower");s.hand.open(true);if(what=="search"){for(char c:std::string("tar"))s.hand.type(c);s.v.cursor=true;s.v.cx=900;s.v.cy=420;}}
    if(what=="songs"){s.begin("start:delivery",0,-30);s.go("sel none");s.hand.hold("song:21");s.hand.open(true);}
    if(what=="share"||what=="injob"){   // P: save and share; everything in the job, with what brings it
        s.begin("start:delivery",0,-30);s.go("put area 30 100 20");s.go("sel none");const auto area=s.e.draft().areas.back().id;
        s.go("put quad 20 100 6");s.go("set comes caught");s.go("set opt.near 30");s.go("put mule 60 100 40");s.go("set count 3");s.go("set after 300");s.go("put soldier 50 100 60");s.go("set opt.wait 10");const auto last=s.e.selected().front();s.go("sel "+area);s.go("link "+last);s.go("sel none");
        s.v.deeds=creator::deeds(s.e,{"draft-old-road"},"");{const auto all=creator::placed(s.e,{0,100,-30});s.v.deeds.insert(s.v.deeds.begin(),all.begin(),all.end());}
        s.hand.share(creator::deedItems(s.v.deeds));s.press(&B::share);if(what=="injob"){s.press(&B::left);s.press(&B::fewer,2);}}
    if(what=="ambush"){s.begin("start:delivery",0,-30);s.go("sel none");s.go("put quad 20 100 6");s.go("set comes caught");s.go("set opt.near 30");}
    if(what=="song"){s.begin("start:delivery",0,-30);s.go("put song:21 10 100 20");s.go("sel none");s.go("set song 22");s.go("sel "+s.e.draft().areas.back().id);s.v.say="placed Don't Be So Serious";s.v.good=true;s.v.saidAt=1;}
    // The game's own scenery: a shelf of it, a card, one that stands there with its settings, and one in the hand.
    if(what=="ruins"||what=="nature"||what=="camps"||what=="buildings"||what=="things"){s.begin("start:delivery",0,-30);s.go("sel none");s.hand.hold(what=="ruins"?"look:ruined_mall":what=="nature"?"look:rock":what=="camps"?"look:camp_tent":what=="buildings"?"look:hospital":"look:wreck");s.hand.open(true);}
    if(what=="lights"){s.begin("start:delivery",0,-30);s.go("sel none");s.hand.open(true);const auto& l=s.hand.shelves();s.hand.point(size_t(std::find(l.begin(),l.end(),"Light")-l.begin()),1);}
    if(what=="lit"){s.begin("start:delivery",0,-30);s.go("sel none");s.go("set light night");}
    if(what=="arms"||what=="gear"){s.begin("start:delivery",0,-30);s.go("sel none");s.hand.hold(what=="arms"?"rifle":"speed_skeleton");s.hand.open(true);}
    if(what=="armschosen"){s.begin("start:delivery",0,-30);s.go("sel none");s.go("put quad_launcher 10 100 20");s.go("set count 3");s.go("set refill 60");}
    if(what=="forces"||what=="pad"||what=="machine"||what=="powers"){s.begin("start:race",0,-30);s.go("sel none");
        for(auto l:{"put launch_pad -10 100 -26","set yaw 40","set strength 60","put well 22 100 14","put slipstream -34 100 6","set yaw 60","put updraft 2 100 22","put truck 6 100 -30","set yaw 20","set jets 26","set wings 1","set wheels 30","sel none"})s.go(l);
        if(what=="pad")s.go("sel o1");if(what=="machine")s.go("sel o5");if(what=="powers"){s.go("set leap 80");s.go("set glide 1");}}
    if(what=="gates"||what=="gatechosen"){s.go("put start 0 100 -30");   // a sky race under way: some stand, one is in the hand before him, or one is chosen
        for(auto l:{"put gate 4 100 10 10 0 14","set size 9","put gate 26 100 60 35 0 26","set size 12","put gate 70 100 120 50 15 44","set size 14","put gate -40 100 90 330 0 60","set size 12","sel none"})s.go(l);
        if(what=="gatechosen")s.go("sel c1");else{s.hand.hold("gate");s.v.aim.found=false;s.v.aim.air={true,{-16,100,2},350,0,20};}}
    if(what=="cannon"){s.go("put start 0 100 -30");for(auto l:{"put cannon 8 100 4 30","set yaw 30","set strength 120"})s.go(l);}
    if(what=="piece"){s.begin("start:delivery",0,-30);s.go("sel none");s.go("put look:camp_tent 10 100 20");s.go("set lift 15");}
    if(what=="inhand"){s.begin("start:delivery",0,-30);s.go("sel none");s.hand.hold("look:ruined_building");}
    if(what=="begin"){s.hand.hold("start:delivery");s.hand.open(true);}
    if(what=="mine"||what=="several"){
        for(auto l:{"put mule 20 100 0","set count 3","put mule 40 100 14","put watchtower 30 100 -12","sel none","selnear 30 100 0 30"})s.go(l);if(what=="several")s.go("group");
        if(what=="mine"){s.go("keep MULE camp");s.go("sel none");s.go("put shelter -20 100 5");s.go("put generator -30 100 5");s.go("selnear -25 100 5 9");s.go("keep Rest stop");s.go("sel none");s.hand.mine(creator::mine(s.e));s.hand.open(true);s.hand.point(1,1);}}
    if(what=="stand"){int x=-24;for(const char* f:{"ring","line","grid","scatter"}){s.go("put mule "+std::to_string(x)+" 100 "+std::to_string(8+(x&15)));s.go("set count 7");s.go(*f=='r'||*f=='s'?"set size 6":"set size 3");if(*f!='r')s.go(std::string("set opt.formation ")+f);if(*f=='l')s.go("set yaw 30");x+=17;}s.press(&B::more);}
    if(what=="ghost")s.hand.hold("start:race");
    overlay::Scene card;bool carded=true;
    if(what=="host"||what=="guest"||what=="hostnew"||what=="guestnew"){cards::TitleFacts t;t.group=t.shared=t.groupMenu=true;t.noSave=what=="hostnew"||what=="guestnew";t.focus=t.noSave?"itm_new_game":"itm_continue";t.groupKey="F4";t.statusKey="F5";if(what=="hostnew")t.host=true;else if(what=="host"){t.host=true;t.here={"Visiting Sam"};}else{t.hostSeen=t.hostWaits=true;t.hostName="Host Sam";t.here={"Host Sam"};}card.greeting=cards::title(t);}
    else if(what=="match"||what=="out"||what=="won"||what=="fire"){cards::MatchFacts m;m.job="Hold the hill";m.sides=true;m.rows={{"Orange",1,64,false},{"Blue",0,41,true}};m.to=100;m.timed=true;m.leftMs=252000;m.zone=cards::MatchFacts::Zone::Holding;
        if(what=="fire"){card.fire={11.93,11.8,1.9f,.12f};card.play=true;}
        if(what=="out"){m.out=5;m.outOf=8;m.by="Host Sam";m.base=true;}if(what=="won"){m.over=m.won=true;m.timed=false;m.rows={{"Blue",0,100,true},{"Orange",1,64,false}};m.outcome="Your side wins, 100 points to 64.";}card.score=cards::match(m);card.play=true;
        // Its places on the ground (arena.h): the zone he holds, one the others have, one nobody has.
        static jobs::Job j;j.start.at={0,100,-40};auto zone=[&](double x,double z,unsigned r){jobs::Area z_;z_.id="z"+std::to_string(j.areas.size());z_.at={x,100,z};z_.radius=r;z_.capture=true;j.areas.push_back(z_);};zone(0,-48,16);zone(-48,14,14);zone(52,30,14);
        using Who=jobs::ZoneNow::Who;arena::Facts f;f.job=&j;f.zones={{Who::Mine,true,0},{Who::Rival,true,1},{Who::Free,true,0}};f.eye=s.cam.at;arena::Painter p([](double x,double y,double){return 100+1.2*std::sin(x/11)+.9*std::cos(y/9);});for(int i=0;i<4;++i){card.rings.clear();card.labels.clear();card.lines.clear();p.paint(f,card);}}
    else if(what.rfind("run",0)==0){   // a race with the best run beside him, before it, under way, at its end
        cards::RunFacts r;r.objective="Reach Halfway: 140 m";r.best=201300;r.bestName="Host Sam";r.all=7;r.done=3;r.place=2;r.field=3;r.ms=94200;r.limitMs=600000;r.now=cards::RunFacts::Now::Running;
        if(what=="runcargo"){r.objective="Pick up the cargo (1 of 3 with you): 24 m";r.cargo=true;r.all=1;r.done=0;r.place=r.field=0;r.best=0;r.together=2;}
        if(what=="runbefore"){r.now=cards::RunFacts::Now::Before;r.objective="Go to the start: 36 m";}if(what=="rungap"){r.gap="1.2 s ahead of Host Sam";r.ahead=true;}if(what=="runlate"){r.ms=573000;r.gap="4.7 s behind Host Sam";}
        if(what=="rundone"){r.now=cards::RunFacts::Now::Done;r.ms=199800;r.place=1;r.rows={{"Porter 7",7,199800,true,false,true},{"Host Sam",7,201900,true,false,false},{"Visiting Sam",5,0,false,false,false},{"Bea",2,0,false,true,false}};}if(what=="runfailed"){r.now=cards::RunFacts::Now::Failed;r.reason="the time is over";}
        if(what=="runlast"||what=="runout"){r.outlast=true;r.best=0;r.limitMs=0;r.now=what=="runlast"?cards::RunFacts::Now::Done:cards::RunFacts::Now::Failed;r.ms=what=="runlast"?81400:52300;r.reason="trampled by the giant";const bool mine=what=="runlast";
            r.rows={{mine?"Porter 7":"Host Sam",0,mine?81400u:0u,mine,false,mine},{mine?"Host Sam":"Porter 7",0,mine?81300u:52300u,false,true,!mine},{"Visiting Sam",0,20100,false,true,false},{"Bea",0,0,false,true,false}};}
        if(what=="runhunt"||what=="runhunted"){r.best=0;r.limitMs=600000;r.ms=192400;r.place=r.field=0;r.together=3;r.all=0;r.done=0;r.enemies=true;r.life=64;r.lone=true;r.monster=what=="runhunted";r.objective=r.monster?"Do not let them bring you down":"Beat the enemies: 38 m";}
        if(what=="rundown"){r.monster=true;r.now=cards::RunFacts::Now::Done;r.ms=192400;}
        // Out of the picture: to the right, behind him on the left, right behind him, high over him.
        if(what.rfind("runlost",0)==0){const double a=what=="runlost"?1.1:what=="runlost2"?-2.4:what=="runlost3"?3.14:0,x=s.cam.rotation[3],y=s.cam.rotation[4],c_=std::cos(a),s_=std::sin(a);
            card.goal=overlay::Goal{{s.cam.at[0]+(x*c_+y*s_)*90,s.cam.at[1]+(y*c_-x*s_)*90,s.cam.at[2]+(what=="runlost4"?160:0)},what=="runlost2"?"Delivery point":"CP 2","131 m",0xffffe08b,what=="runlost2"?icons::Flag:icons::Hoop};}
        card.run=cards::run(r);card.play=true;if(what=="runthree")card.go=11.95+2.72;if(what=="rungo")card.go=11.95-.25;
        overlay::Racer g;g.color=cards::bestColor();g.name="Host Sam";g.sub="3:21.3";const double t=(what=="rundone"||what=="runfailed"||what=="runbefore")?1e9:11.95;for(int i=-30;i<=12;++i){const double u=i*.1,x=8+u*5.2,y=-12+u*2.4;g.path.push_back({t+u,{x,y,100+1.2*std::sin(x/11)+.9*std::cos(y/9)}});}card.racers.push_back(g);
        overlay::Ring n;n.at={14,-22,100};n.radius=8;n.color=0xffffe08b;n.wall=3;n.strong=true;card.rings.push_back(n);}
    else if(what=="gaterace"){card.play=true;   // and played: the next gate, and the way on to the one after
        static jobs::Job j;j.start.at={0,100,-40};auto gate=[&](double x,double z,unsigned yaw,unsigned up,unsigned r,const char* n){jobs::Checkpoint c;c.id="c"+std::to_string(j.checkpoints.size()+1);c.at={x,100,z};c.radius=r;c.name=n;c.gate={true,yaw,0,up};j.checkpoints.push_back(c);};
        gate(6,14,12,15,9,"Gate 3");gate(44,70,45,34,12,"Gate 4");arena::Facts f;f.job=&j;f.next=std::make_pair(std::string("Gate 3"),jobs::middle(j.checkpoints[0]));f.nextRadius=9;f.then=std::make_pair(jobs::middle(j.checkpoints[1]),12u);f.eye=s.cam.at;arena::Painter p;p.paint(f,card);
        card.gauge.on=true;card.gauge.kmh=286;card.gauge.metres=18;card.gauge.heat=.6f;card.gauge.wings=true;}
    else if(what=="gauge"||what=="leap"){card.play=true;   // a machine in the air, its jets burning; a leap he gathers himself for
        if(what=="gauge"){card.gauge.on=true;card.gauge.kmh=412;card.gauge.metres=86;card.gauge.heat=.9f;card.gauge.wings=true;card.keys={{"Booster","Jets"},{"Stick back","Take off, once the wings are out"}};
            for(double x:{-1.3,1.3})for(int i=0;i<3;++i){overlay::Flame f;f.at={s.cam.at[0]+double(s.cam.rotation[3])*9+double(s.cam.rotation[0])*x,s.cam.at[1]+double(s.cam.rotation[4])*9+double(s.cam.rotation[1])*x,s.cam.at[2]-1.2+i*.36};f.back={-double(s.cam.rotation[3])*.8+double(s.cam.rotation[0])*.6,-double(s.cam.rotation[4])*.8+double(s.cam.rotation[1])*.6,0};f.wide=.19f;f.length=4.5f;s.cam.flames.push_back(f);}}
        else{overlay::Line l;for(int i=0;i<=20;++i){const double u=i/20.;l.points.push_back({4+u*30,-26+u*46,100+u*(1-u)*52});}l.color=0xffffe08b;l.width=3;l.flows=true;card.lines.push_back(l);overlay::Ring r;r.at={34,20,100.1};r.radius=2.2f;r.color=0xffffe08b;r.width=3;r.wall=1.4f;r.strong=true;card.rings.push_back(r);
            overlay::Label t;t.at={34,20,102};t.text="80 m";t.color=0xffffe08b;t.icon=0;card.labels.push_back(t);card.keys={{"Space","Hold, look where you want to go, let go"},{"Space","Again in the air"},{"Space","Hold on the way down to glide"}};}}
    else if(what.rfind("film",0)==0){   // a camera of the job shows something; the opening of a job
        card.play=true;auto& t=card.film;t.on=true;t.from=11.95-3;t.cut=t.from+.26;t.end=t.cut+6;t.textAt=t.cut;t.textTo=t.end;t.text="Their camp. Six of them, at least.";t.keys={{"Esc","Skip"}};if(what=="filmopen"){t.title="A favour";t.sub="Convoy, cargo to deliver";t.text="Nobody has heard from the porter since the rain began.";}}
    else if(what=="story"){   // the order he is on, the card at a terminal and the vote on a scene
        card.play=true;const auto say=[](const std::string& t){return common::tongue::say(t,common::tongue::Said::Name);};const auto made=[&](std::vector<std::u16string> r){return mod::hudcards::note(mod::rowwords::rows(std::move(r),say));};
        card.story=made({u"[Order No. 24] Prototype Bot Delivery: Distribution Center South of Lake Knot City",u"[Y][Y][B][C][g][+][ ]   You 2, Bea 1, Cid 1, on the ground 1, delivered 1",u"<color name=yellow>Still to pick up: 2 cases</color>, 1 on the ground"});
        card.handIn=made({u"HAND-IN: [Order No. 24] Prototype Bot Delivery: Distribution Center South of Lake Knot City",u"On your back: 2 (1, 2)",u"Friends delivered: 1",u"<color name=yellow>Missing: 4</color> (Bea 1, Cid 1, on the ground 1)",u"Confirm <ds-ficon name=actc_Decide> asks Bea & Cid (60 s)."});
        card.vote=made({u"<color name=yellow>SKIP?</color>  1 of 3 voted . 2 needed . <color name=yellow>12 s</color>",u"Voted: Bea . 2 waiting",u"Skip button = vote . Hold F10 3 s = skip just for you"});}
    else if(what=="helpkeys"){   // F1 held in play: every key that does something
        card.play=true;mod::help::Facts f;f.group=0x73;f.status=0x74;f.handover=f.carry=f.load='H';f.rescue='N';f.ride='J';f.roster=f.like=f.pingAim=f.gestures=f.pullFree=true;f.ping='B';f.chat='Y';f.quickChat='X';f.play=0x7a;f.build=0x75;f.server='P';f.route='K';
        for(auto& g:mod::help::groups(f,[](unsigned k){constexpr unsigned F1=0x70;return k>=F1&&k<=0x7b?"F"+std::to_string(k-F1+1):std::string(1,char(k));}))card.sheets.push_back({g.title,g.rows});card.sheetsEnd={"F1","Let go to close"};}
    else if(what.rfind("question",0)==0){   // a question to him: a line with its time, and one with more to read
        auto in=[](const char* t){return common::tongue::say(t);};
        card.play=true;auto& q=card.question;q.on=true;q.keys={{"Enter","Choose"},{"Esc","Not now"}};
        if(what=="question2"){q.head=in("Bea wants to finish Order No. 27 early: 2 cases not delivered (Mountain Knot City). Agree?");q.text=in("Whoever agrees gets the order finished too.");q.left="45 s";q.rows={in("Agree"),in("Decline"),in("Later")};q.row=2;}
        else{q.text=in("You joined with a copy of another player's cargo (12 items). Keep it, or put it aside? What is put aside is kept safe.");q.left="58 s";q.rows={in("Put it aside (12)"),in("Only what they carry (3)"),in("Keep it")};q.row=2;}}
    else if(what.rfind("speech",0)==0){   // somebody of a job speaks to him: under way, asking, and with nothing asked
        card.play=true;auto& t=card.speech;t.on=true;t.who="Porter";t.color=0xffc09bf4;t.at=11.95-(what=="speech"?1.1:9);t.text=what=="speechask"?"Will you get them back?":"My truck gave up, right here. MULEs came and took the chemicals I was carrying, and nobody has come this way since the rain began.";
        if(what=="speechask")t.answers={"I'll go in right now","I'll wait until it is dark","Tell me more"};t.chosen=1;for(size_t i=0;i<t.text.size();++i)t.when.push_back(float(i)/46);t.keys={{"Enter",what=="speechask"?"Answer":"Go on"},{"Esc","Walk away"}};}
    else if(what=="signs"){   // words in the world: each look, turned and not, large and far, and one from behind
        card.play=true;s.look(0,-9,102.4,0,.1);using signkinds::Look;auto put=[&](const char* text,double x,double y,double up,Look l,unsigned tint,unsigned size,bool turns,double yaw){signkinds::Sign q;q.text=text;q.look=l;q.tint=tint;q.size=size;q.turns=turns;card.signs.push_back(signart::of(q,{x,y,100+up},yaw));};
        put("Down here|and mind the tar",0,6,2.2,Look::Light,0,5,true,0);put("PORTERS ONLY",-8,8,1.5,Look::Board,2,5,false,135);put("This way",7,7,1.2,Look::Arrow,3,4,true,90);put("THE PIT",0,90,16,Look::Light,4,60,false,180);
        put("Read me from behind",8,20,4,Look::Board,1,6,false,20);put("small print",-3,1,.6,Look::Light,5,1,true,0);put("To the south",-9,24,4,Look::Arrow,5,8,true,180);}
    else if(what=="picks"){   // things to pick up: crystals the game draws and those it does not, and what one has of the others
        card.play=true;s.look(0,-9,102.4,0,.12);const double at=11.95;size_t n=0;
        for(auto& k:pickkinds::Kinds){const double x=-6+double(n)*2.1;card.gems.push_back(pickart::gem(k.id,unsigned(n),{x,2+double(n%3)*1.5,101.1},false));if(k.id!=pickkinds::Id::Crystal)card.gems.push_back(pickart::gem(k.id,0,{x*2.2,34,101.1},false));++n;}
        for(unsigned i=0;i<14;++i)card.gems.push_back(pickart::gem(pickkinds::Id::Crystal,i%6,{-15.+i*2.3,12+double(i%4)*(i>6?16:5),101.1+i*.12},false));
        overlay::Pop q;q.at={3,-1,101.6};q.color=0xff4fc8ff;q.text="+5";q.when=at-.25;card.pops.push_back(q);
        card.boons={{icons::Crystal,0xff4fc8ff,"12 of 20",.6f,false},{icons::Launch,0xffe8d24a,"14 s",.93f,false},{icons::Shield,0xffffb35a,"3 s",.3f,true}};}
    else if(what=="wheel"||what=="wheelnone"){card.play=true;card.wheel.on=true;card.wheel.key="X";card.wheel.chosen=what=="wheel"?3:-1;for(auto l:quicklines::Lines)card.wheel.words.push_back(l);}
    else if(what=="welcome"||what=="welcomed"||what=="welcomegroup"){   // the first visits to a server (welcome.h)
        card.play=true;welcome::Guide g;g.inWorld(1);g.inWorld(1+welcome::SettleMs);g.saw(welcome::Find,2+welcome::SettleMs);if(what=="welcomed")for(auto x:{welcome::Say,welcome::Play,welcome::Build})g.saw(x,3+welcome::SettleMs);
        card.steps.title=g.title();card.steps.right=what=="welcomegroup";for(auto& r:what=="welcomegroup"?g.rows({"F1","X","F4","B"},true,true):g.rows({"F11","X","F11","F6"}))card.steps.rows.push_back({r.key,r.text,r.done});}
    else if(what=="find"||what=="ask"||what=="porters"||what=="people"||what=="report"||what=="reportjob"||what=="busy"){
        finder::Finder f(1,"F11");finder::Run r;std::vector<jobclient::Listed> v;
        auto add=[&](const char* id,const char* name,const char* text,const char* by,const char* digest,std::vector<std::string> modes,bool match,const char* tier,int64_t runs,int64_t likes,double length,const char* best){
            jobclient::Listed l;l.id=id;l.name=name;l.text=text;l.author=by;l.digest=digest;l.modes=modes;l.match=match;l.tier=tier;l.runs=runs;l.likes=likes;l.lengthM=length;l.best=best;l.region=2;v.push_back(l);};
        add("a1","Hold the hill","One hill, two sides, five minutes. Bring a friend or two.","Host Sam","0000000a",{"hostile","race"},true,"weather",64,21,0,"Visiting Sam, 9 wins");
        add("a2","Timefall express","Two crates over the ridge before the storm catches you.","Porter 7","0000000b",{"coop","race"},false,"weather",38,17,2400,"Host Sam, 6:41.2");
        add("a3","Titan at the crossing","Bring rockets. Bring more rockets.","Bea","0000000c",{"coop"},false,"boss",22,19,0,"");
        add("a4","Three hills","Hold more of them than the others.","Bea","0000000d",{"race"},true,"message",20,6,0,"Bea, 4 wins");
        add("a5","Down the river","A race to Lake Knot, on foot.","Porter 7","0000000e",{"race"},false,"message",12,3,5200,"Bea, 14:02.9");
        add("a6","MULE country","Get your cargo through their camp.","Host Sam","0000000f",{"coop"},false,"enemies",9,4,1300,"");
        f.jobs(v);f.asking({{9,"Visiting Sam","hostile",0xa,3}},100000);card.play=true;
        if(what!="ask"){f.open(100000);f.key(finder::Key::PageUp,r,100000);f.key(finder::Key::PageUp,r,100000);
            Stage t;t.begin(what=="find"?"start:heist":"start:teams",0,10);for(const char* id:{"a1","a2","a3","a4","a5","a6"})f.plan(id,t.e.document());if(what=="porters"){jobclient::Week w;w.left=3*86400;w.players=14;const char* n[]={"Visiting Sam","Host Sam","Porter 7","Bea","Mountain goat","Lou","Heartman's nap"};int64_t pts[]={186,151,97,64,60,35,20};for(int i=0;i<7;++i){jobclient::Porter p;p.place=unsigned(i+1);p.name=n[i];p.points=pts[i];p.jobs=9-i;p.wins=i<4?4-i:0;p.best=i<2?2-i:0;p.made=i==1?12:0;p.mine=i==2;w.rows.push_back(p);}f.week(w);while(f.catalogue(r,2,100000).shelf!=5)f.key(finder::Key::PageDown,r,100000);}
            if(what=="people"||what=="busy"||what=="report"||what=="reportjob"){f.here({{9,"Visiting Sam",40,"",1204318,2410000,9120},{11,"Bea",2400,"",40217,119600,237},{12,"Porter 7",-1,"region"},{13,"Host Sam",310,"busy"}});f.open(100000);f.key(finder::Key::PageDown,r,100000);if(what=="report")f.key(finder::Key::More,r,100000);if(what=="reportjob"){for(int i=0;i<4;++i)f.key(finder::Key::PageDown,r,100000);}if(what=="busy"){f.key(finder::Key::Right,r,100000);f.key(finder::Key::Enter,r,100000);}}
            card.catalogue=f.catalogue(r,2,100000);}else card.hint=f.hint(r,100000);}
    else if(what.rfind("menu",0)==0||what=="tidings"){   // the group's menu (groupmenu.h): menuaway, menucargo, menuask, menumine, menustory, menustoryask, menuorder, menuhistory, menuset, and the card after a start
        card.play=true;groupmenu::Menu m("F4",true);const uint64_t now=500000000;using K=groupmenu::Key;
        static const std::map<uint32_t,std::pair<const char*,double>> things={{1,{"Ceramics",12}},{2,{"Chiral crystals",3.2}},{3,{"Lost cargo: medical supplies",20.5}},{4,{"PCC Level 2",10}},{5,{"Bridge boots Lv. 2",2}},{6,{"Hematic grenades",1.4}},{7,{"Order cargo: thermal pads",30}}};
        m.names({[](uint32_t h,double){const auto i=things.find(h);return i==things.end()?std::string():std::string(i->second.first);},[](int64_t n){return "Order No. "+std::to_string(n);},[](uint32_t h,double){const auto i=things.find(h);return i==things.end()?-1.:i->second.second;}});
        const char* body=R"({"format":1,"version":"a","seen":10,"lines":[
         {"id":31,"ago":420,"kind":"story","by":"Bea","everybody":true,"count":1,"orders":[20,21,22,24]},
         {"id":30,"ago":900,"kind":"stolen","by":"","hash":1,"count":2},
         {"id":29,"ago":4000,"kind":"delivered","by":"Visiting Sam","hash":7,"count":3,"order":38},
         {"id":27,"ago":9000,"kind":"taken","by":"Bea","hash":3,"count":1},
         {"id":25,"ago":90000,"kind":"gear","by":"Host Sam","mine":true,"count":1,"kept":5,"made":11,"waiting":2},
         {"id":24,"ago":91000,"kind":"split","by":"Porter 7","everybody":true,"count":1,"orders":[20]},
         {"id":9,"ago":200000,"kind":"gone","by":"Host Sam","mine":true,"hash":6,"count":2,"undo":2},
         {"id":8,"ago":210000,"kind":"lost","by":"Host Sam","mine":true,"hash":2,"count":1,"undone":true},
         {"id":7,"ago":900000,"kind":"delivered","by":"Host Sam","mine":true,"whom":"Bea","hash":1,"count":4}],
         "waiting":[{"batch":"s1","how":"own-waits","ago":90000,"ready":true,"items":[{"n":1,"hash":5,"where":"porter","slot":15},{"n":2,"hash":1,"where":"porter"},{"n":3,"hash":1,"where":"porter"}]},{"batch":"s2","how":"back","ago":600,"ready":true,"items":[{"n":1,"hash":6,"where":"shelf","carrier":"term-201-19"}]}],"fetched":["c4","c5"]})";
        m.read(*groupmenu::journalOf(body,int64_t(now/1000)),now);using T=groupmenu::Thing;
        m.things({{T::Is::With,1,0,"c1"},{T::Is::With,1,0,"c4"},{T::Is::With,7,0,"c2","","",38},{T::Is::Locker,4,0,"c5","","Lake Knot City"},{T::Is::Other,3,0,"c6","Bea","",0,1840,overlay::Vec3{1,2,3}},{T::Is::Ground,2,0,"c7","","",0,310,overlay::Vec3{1,2,3}}});
        {const world::menusettings::Wishes began={{"story_early_finish","ask"},{"quick_chat","1"}};std::vector<world::menusettings::Choice> all;
          if(const char* f=std::getenv("SETTINGS")){std::ifstream in(f,std::ios::binary);all=world::menusettings::choices(json::parse(std::string(std::istreambuf_iterator<char>(in),{})));}   // the launcher's own list (launcher/advice_test.cpp SETTINGS=FILE writes it)
          else all={{"hide_tips","No tip cards","Comfort","0",false,{{"0","Off","Cards with tips come up on the right of the picture."},{"1","On","The big cards with tips on the right of the picture stay away."}}},{"story_early_finish","Finishing early","For the whole group","ask",false,{{"allow","As the game allows","Anyone can finish with cases missing."},{"ask","Only when everyone with the order agrees","Each friend with the order agrees."}}}};
          auto w=began;w["story_early_finish"]="all";w["hide_tips"]="1";w["quick_chat"]="0";m.settings(groupmenu::settingsOf(std::move(all),w,began));}
        {using S=groupmenu::Story;S st;S::Order o;o.mission=38;o.number=38;o.name="Recovery: Thermonuclear Bomb";o.here=true;o.total=9;o.delivered=4;o.mine=2;o.lying=1;o.mules=1;o.with={{"Bea",1}};o.who={{"",true,false},{"Bea",false,true},{"Visiting Sam",false,false}};o.why="waiting_for_players";o.at=overlay::Vec3{1,2,3};o.metres=2340;st.orders.push_back(o);
         o={};o.mission=39;o.number=39;o.name="Order";o.here=true;o.total=1;o.mine=1;o.who={{"",true,false}};o.why="not_shared:single_case";o.metres=410;o.at=overlay::Vec3{1,2,3};st.orders.push_back(o);
         o={};o.mission=40;o.number=40;o.total=3;o.who={{"Porter 7",false,false}};o.with={{"Porter 7",3}};st.orders.push_back(o);
         if(what=="menustory"||what=="menustoryask")st.asks.push_back({38,2,7,3,1,3,74,"Bea","can_answer"});m.story(st,now);}
        {groupmenu::Turn t;t.of="p";t.epoch=1;t.generation=2;if(what.rfind("menunext",0)==0){t.kind="ahead";t.name="Bea";t.title="Order No. 27";t.gear="own";t.gained={170,180,185,210,220};t.lost={270};t.sure=false;}
         if(what=="menuback"||what=="menubackask")t.back=groupmenu::Turn::Back{"f","Bea","Order No. 20",1000000-90000,{170,180}};m.next(t,what=="menunextyes"?std::optional<groupmenu::Wish>({"p","yes",{},1,2}):std::nullopt,1000000,now);}
        if(what.rfind("menuplayers",0)==0||what.rfind("menustatus",0)==0){using P=groupmenu::Person;std::vector<P> v(4);v[0].id="@7";v[0].name="Bea";v[0].go="7";v[0].nearby=v[0].watch=true;v[0].metres=320;v[0].heading="north-east";v[0].state="riding";v[0].at=overlay::Vec3{1,2,3};
            v[1].id="@8";v[1].name="Visiting Sam";v[1].metres=2400;v[1].heading="south";v[1].at=overlay::Vec3{1,2,3};v[2].id="@9";v[2].name="Porter 7";v[2].otherArea=true;v[3].name="Dan";
            groupmenu::Server s;s.is=groupmenu::Server::Is::Read;s.name="Bea's group";s.preset="friends";s.online=5;s.known=9;s.limit=64;s.rules={"Everybody sees what everybody builds.","Orders are done together.","Lost cargo goes back to its owner after a day."};s.deliveries={{38,38,9,true,false,{"Visiting Sam","Bea"}},{211,211,3,false,true,{"Porter 7"}}};s.boards={"Players 1 of 1\nDeliveries\n1. Bea: 41\n2. Porter 7: 12\nYou: 9 (rank 3)"};m.people(v,s,now);
            groupmenu::Status t;t.version="OpenStrand (build 5a0c11d2)";t.mode="One story together";t.kind="local network";t.server=t.online=true;t.ping=34;t.players=4;t.nearby=1;using Q=groupmenu::Part::Is;
            t.parts={{Q::Broken,"d","Marks on the map","Seeing each other","the game's map code differs here","","You see where your friends are."},{Q::Waiting,"b","Orders together","Story","no order is under way","",""},{Q::On,"a","Text chat","Talking","","12 lines today","You write to each other."},{Q::On,"c","Quick chat","Talking","","","A wheel of short lines."},{Q::On,"e","Footpaths","World","","","Where many walk a path appears."}};m.status(t);}
        m.room(overlay::MenuLayout::of(1920,1080).room());
        if(what=="tidings"){m.calm(now);card.tidings=m.tidings(now+1);}
        else if(what.rfind("menuplayers",0)==0){m.open(groupmenu::Menu::Page::Players);if(what=="menuplayersgo")m.key(K::More,now);if(what=="menuplayersrule")for(int i=0;i<6;++i)m.key(K::Down,now);card.menu=m.picture(now+1);}
        else if(what=="menustatus"){m.open(groupmenu::Menu::Page::Status);card.menu=m.picture(now+1);}
        else{m.open();m.step();const int turns=what=="menuaway"?0:what=="menuhistory"?3:what.rfind("menuset",0)==0||what=="menusuit"?4:what.rfind("menustory",0)==0?0:what=="menuorder"||what.rfind("menunext",0)==0?2:what.rfind("menuback",0)==0?3:1;for(int i=0;i<turns;++i)m.key(K::Right,now);
            if(what=="menustoryask"||what=="menunextask"||what=="menubackask")m.key(K::Enter,now);
            if(what=="menuask")m.key(K::More,now);if(what=="menuhistory")for(int i=0;i<6;++i)m.key(K::Down,now);if(what=="menuset")m.key(K::Down,now);if(what=="menusuit")for(int i=0;i<10;++i)m.key(K::Down,now);if(what=="menuset2")for(int i=0;i<36;++i)m.key(K::Down,now);
            if(what=="menumine"){for(int i=0;i<3;++i)m.key(K::Down,now);groupmenu::Act a;a.is=groupmenu::Act::Is::Fetch;m.answered(a,200,"",3,now);}
            card.menu=m.picture(now+1);}}
    else if(what.rfind("chat",0)==0){card.play=true;chat::Feed f;f.add("Bea","Meet me at the bridge",0xff8ce99a);f.add("Visiting Sam","I have two of your packages. They lay in the river below the old ruins, I bring them to Lake Knot City now.",0xffffd75f);f.add("Bea","nice",0xff8ce99a);f.look(true,10.5);
        card.chat=f.picture(what!="chat",what=="chatlong"?"Wait for me at the distribution center, I have to get the truck out of the ditch first and that can take a moment, maybe two, there are MULEs near by":"On my way",what=="chatlong"?16:151,10.6);}
    else carded=false;
    shot::Picture back;if(!back.readPpm(a[2])){std::puts("no background");return 1;}
    const int W=n>6?std::atoi(a[5]):1920,H=n>6?std::atoi(a[6]):1080;auto out=back.scaled(W,H);
    ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.LogFilename=nullptr;io.BackendFlags|=ImGuiBackendFlags_RendererHasTextures;io.DisplaySize={float(W),float(H)};io.DeltaTime=.05f;

    const char* tongue=std::getenv("LANGUAGE_CODE");if(tongue&&!common::tongue::use(tongue)){std::puts("no such language");return 1;}
    const auto f=overlay::ui::fonts(a[4]);unsigned wide=0;
    for(int i=0;i<40;++i){ImGui::NewFrame();auto picture=carded?card:s.scene();if(what=="song")picture.song={true,"Don't Be So Serious","LOW ROAR"};if(what=="talk")picture.news={{"Visiting Sam: put the camp on the other side of the river, then the truck can get there",0xffffd75fu,9},{"Bea is here.",0xffffe08bu,9.5},{"Bea: nice",0xff8ce99au,10}};if(tongue){overlay::speak(picture);overlay::ui::widen(f,a[4],overlay::scriptsOf(picture)|common::tongue::scriptsOf(tongue),wide,tongue);}overlay::ui::draw(picture,s.cam,float(W),float(H),f,10+i*.05);ImGui::Render();shot::textures(ImGui::GetDrawData());}   // until everything that moves is at rest
    if(tongue&&std::getenv("MISSES"))for(auto& m:common::tongue::misses())std::printf("MISS\t%s\n",m.c_str());
    shot::draw(ImGui::GetDrawData(),out);return out.writePpm(a[3])?0:1;
}
