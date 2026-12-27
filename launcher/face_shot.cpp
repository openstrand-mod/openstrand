// The launcher's face as pictures, without Windows: build/face-shot SCREEN OUT.ppm FONTS/ [WIDTH HEIGHT SCALE] (make build/face-shot). LANGUAGE_CODE=de: in that language.
#include "face.h"
#include "startwatch.h"
#include "../mod/overlay_shot.h"
#include "../common/tongue.h"
#include <cstdio>
#include <cstdlib>
using namespace launcher::face;
int main(int n,char** a){
    if(n<4){std::puts("face-shot home|wrong|playing|host|settings|over|box OUT.ppm FONTS/ [WIDTH HEIGHT SCALE]");return 2;}
    if(const char* l=std::getenv("LANGUAGE_CODE"))if(!common::tongue::use(l)){std::puts("no such language");return 2;}
    std::string what=a[1];const bool wrong=what=="wrong",plays=what=="playing";if(wrong)what="home";   // wrong, playing: the game runs without OpenStrand (startwatch.h)
    const int W=n>5?std::atoi(a[4]):1240,H=n>5?std::atoi(a[5]):800;const float k=n>6?float(std::atof(a[6])):1.f;
    Scene s;s.tabs={{"Play",0xE768},{"Saves",0xE74E},{"Settings",0xE713},{"More",0xE712}};s.version="Free and open source";for(auto& l:common::tongue::languages())if(l.code==common::tongue::code())s.tongue=l.own;
    auto add=[&](View& v,Is is,int id,float x,float y,float w,float h,std::string t,std::string sub="",bool on=false)->Node&{Node m;m.id=id;m.is=is;m.at={x,y,w,h};m.text=t;m.sub=sub;m.checked=on;v.nodes.push_back(m);return v.nodes.back();};
    if(what=="home"||what=="box"){
        s.page.title="What do you want to do?";s.home.on=true;s.home.answers=true;s.home.players=5;s.home.online="5 playing now, 24 ms";s.home.name="Porter";s.home.day="Hold the hill: teams";s.home.dayBest=common::tongue::say("Job of the day. Best: Bea, 31 points");s.home.dayId=2104;s.home.nameId=1;s.home.story="My co-op story: Order 12, Lake Knot City, 12:05:09";
        s.home.modes={{10,"Play online","Matches, deliveries and fights with everyone on the main server. No invite needed.","",0xE774},{11,"Host a game","Play your story with friends. You get an invite to send.","Last time",0xE716},{12,"Join a friend","Paste the invite your friend sent you.","",0xE8FA},{13,"Play solo","Your co-op story on your own. Press F6 in the game to build jobs.","",0xE77B},{14,"The normal game","Your own saves, online as usual, plus the comfort switches you like.","",0xE7FC}};
        if(wrong){launcher::startwatch::Watch t;t.begin(0,"Steam");(void)t.step({10,true,false});(void)t.step({60,true,false});s.home.news=common::tongue::say(t.says());s.home.answersTo={{2105,"Dismiss"}};}
        if(what=="box"){s.box.on=true;s.box.title="Copy your saves into co-op?";s.box.text="Your current co-op saves move to a backups folder. Your ordinary saves are only read, never changed.\n\nThis takes a few seconds.";s.box.yes="Yes";s.box.no="No";}}
    else{
        s.tab=what=="settings"?2:0;s.page.title=what=="settings"?"Settings":"Host a game";if(what=="settings")s.parts={{1,"Game and launcher",true},{2,"Group settings",false}};auto& v=s.page;const float w=content(float(W)/k,float(H)/k,false).w;
        add(v,Is::Back,99,0,0,100,26,"Back");add(v,Is::Title,98,0,32,w,32,v.title);
        add(v,Is::Card,20,0,80,w/2-8,100,"Shared story","Everyone plays your story. A friend starts from your save the first time.",true);add(v,Is::Card,21,w/2+8,80,w/2-8,100,"Each our own story","Everyone keeps their own story and saves. You meet in the same world.");
        add(v,Is::Label,22,0,208,w-150,24,"Playing: My co-op story, Order 12");add(v,Is::Button,23,w-130,200,130,38,"Change...");
        add(v,Is::Heading,24,0,262,w,26,"Invite your friends");add(v,Is::Caption,25,0,296,w,22,"Send this to your friends. They choose Join a friend and paste it, once your game is running.");
        add(v,Is::Text,26,0,324,w-150,46,"DSG-XXXXX-XXXXX-XXXXX");add(v,Is::Button,27,w-130,324,130,46,"Copy invite");
        add(v,Is::Check,28,0,388,w,28,"My friends are not at my home: open my router's port while I host  (In development - not ready for testing)","",true);add(v,Is::Check,29,0,424,w,28,"Show other players as their characters  (New - please test)");
        auto& c=add(v,Is::Combo,30,0,466,300,38,"");c.items={"Off","Push to talk","Voice activation"};c.selected=1;auto& l=add(v,Is::List,31,320,466,w-320,90,"");l.items={"Anna's game | 1/8 | 4 ms","Tailscale host | 2/4 | 23 ms"};l.selected=0;
        add(v,Is::Primary,32,0,574,w,48,"Start the shared story");
        if(what=="over"){View o;o.title="Before you join: this server's rules";o.w=760;o.h=420;add(o,Is::Text,40,0,0,760,300,"Everyone may join.\nWhat you build is shared.\nNobody can hurt you outside a hostile match.").lines=true;add(o,Is::Primary,41,560,340,200,44,"Join with these choices");add(o,Is::Button,42,420,340,128,44,"Cancel");s.over.push_back(o);}}
    if(plays){launcher::startwatch::Watch t;t.begin(0,"Steam");(void)t.step({130,true,false});auto& p=s.playing;s.page=View();p.on=true;p.title="You are playing";p.text="Leave this window open while you play. Your friends join with your invite.";p.link=common::tongue::say(t.says());p.does={{1,"Back to the game"},{2,"Copy invite"},{3,"Details"}};}
    Setup u;u.version="0.5.0";u.title="Add co-op to DEATH STRANDING";u.text="Setup found your game. Press Install: it takes a few seconds.";u.games={{"Steam","C:\\Program Files (x86)\\Steam\\steamapps\\common\\DEATH STRANDING DIRECTORS CUT","Ready to install",true},{"Epic Games Store","D:\\Epic\\DeathStranding","Another version",false}};u.selected=0;u.ready=true;u.stage=Setup::Ready;
    if(what=="setup-work"){u.stage=Setup::Working;u.title="Installing...";u.text="Adding OpenStrand to the game";}if(what=="setup-done"){u.stage=Setup::Done;u.title="OpenStrand is ready";u.text="You find it on your desktop. Start the game from there, not from Steam.";u.primary="Open OpenStrand";}
    ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.LogFilename=nullptr;io.BackendFlags|=ImGuiBackendFlags_RendererHasTextures;io.DisplaySize={float(W),float(H)};io.DeltaTime=.05f;
    const auto f=fonts(a[3]);style(k);shot::Picture out;out.w=W;out.h=H;out.rgb.assign(size_t(W*H*3),8);
    speak(s);speak(u);
    for(int i=0;i<40;++i){ImGui::NewFrame();if(what.rfind("setup",0)==0)drawSetup(u,f,float(W),float(H),k,20+i*.05);else draw(s,f,float(W),float(H),k,20+i*.05);ImGui::Render();shot::textures(ImGui::GetDrawData());}
    shot::draw(ImGui::GetDrawData(),out);return out.writePpm(a[2])?0:1;
}
