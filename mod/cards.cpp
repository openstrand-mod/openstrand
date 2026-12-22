#include "cards.h"
#include <algorithm>
namespace mod::cards {
namespace {
constexpr uint32_t Mine=0xffcbc35c,Other=0xffc6baa9,Sides[]={0xffffb85a,0xff439fff,0xff8dd35f,0xffff8cb4},Coral=0xff6b78ff;   // 0xAABBGGRR; the sides as jobs::SideNames
constexpr size_t RowsMost=4;
}
uint32_t sideColor(unsigned side){return Sides[side%4];}
uint32_t mineColor(){return Mine;}
uint32_t rivalColor(){return Sides[1];}
overlay::Greeting title(const TitleFacts& f){
    overlay::Greeting g;g.on=true;g.here=f.here;
    const std::string host=f.hostName.empty()?"the host":f.hostName;
    auto row=[&](const char* name,std::string text,const char* focus){g.rows.push_back({name,std::move(text),f.focus==focus});};
    if(!f.group){
        g.title="You play on your own";
        row("Continue","Your newest co-op save.","itm_continue");}
    else if(!f.shared){
        g.title="You are on a group server";
        row("Continue","Your own story and your own save. You meet the others in the world.","itm_continue");}
    else if(f.host){
        g.title="You host this story";
        row("Continue",f.here.empty()?"Your newest save. Friends can join you at any time.":"Your newest save. Your friends load in with you.","itm_continue");
        row("New Game","Starts the story again. Your friends start it with you.","itm_new_game");}
    else if(f.newGame){
        g.title=(f.hostName.empty()?std::string("The host"):f.hostName)+" starts a new game";
        row("New Game","Choose it now to start together.","itm_new_game");}
    else if(f.hostWaits){
        g.title="You joined "+(f.hostName.empty()?std::string("a friend"):f.hostName);g.waits=true;
        row("Wait here","When "+host+" chooses Continue, your game loads too. Continue does nothing until then.","itm_continue");}
    else{
        g.title="You joined "+(f.hostName.empty()?std::string("a friend"):f.hostName);
        row("Continue",f.hostSeen?"Go in now. "+(f.hostName.empty()?std::string("The host"):f.hostName)+" is not on this screen any more.":std::string("Go in now. You meet the others in the world."),"itm_continue");}
    if(!f.groupKey.empty()||!f.statusKey.empty())
        g.tip="In the game: "+(f.groupKey.empty()?std::string():"hold "+f.groupKey+" for your group")+(f.groupKey.empty()||f.statusKey.empty()?"":", ")+(f.statusKey.empty()?std::string():f.statusKey+" for what works")+".";
    return g;}
overlay::Score match(const MatchFacts& f){
    overlay::Score s;s.on=true;s.job=f.job;s.to=f.to;
    if(f.together){unsigned all=0;for(auto& r:f.rows)all+=r.points;s.sides.push_back({"Together",all,Mine,true});}
    else{   // his own first, then the others, the most first
        auto add=[&](const MatchFacts::Row& r){s.sides.push_back({r.name,r.points,f.sides?Sides[r.side%4]:r.mine?Mine:Other,r.mine});};
        for(auto& r:f.rows)if(r.mine)add(r);
        for(auto& r:f.rows)if(!r.mine&&s.sides.size()<RowsMost)add(r);}
    if(f.timed){const auto t=(f.leftMs+999)/1000;const auto two=std::to_string(t%60);s.clock=std::to_string(t/60)+":"+(two.size()<2?"0":"")+two;s.hurry=t<=30;}
    if(f.over){s.big=f.outcome;s.bigColor=f.won?s.sides.empty()?Mine:s.sides[0].color:Other;return s;}
    if(f.out){s.big="Knocked out";s.count=f.out;s.part=f.outOf?std::clamp(float(f.out)/float(f.outOf),0.f,1.f):0;s.bigColor=Coral;s.small="You play on from the start";return s;}
    using Z=MatchFacts::Zone;
    if(f.zone==Z::Contested){s.zone="Contested";s.zoneColor=Coral;s.beat=true;}
    else if(f.zone==Z::Holding){s.zone="You hold it: 1 point a second";s.zoneColor=s.sides.empty()?Mine:s.sides[0].color;}
    else if(!f.next.empty()){s.zone=f.next+"  "+std::to_string(int(f.metres+.5))+" m";s.zoneColor=Other;}
    return s;}
}
