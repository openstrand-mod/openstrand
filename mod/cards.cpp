#include "cards.h"
#include "icons.h"
#include "jobs.h"
#include <algorithm>
namespace mod::cards {
namespace {
constexpr uint32_t Mine=0xffcbc35c,Other=0xffc6baa9,Coral=0xff6b78ff;constexpr const auto& Sides=mod::jobs::SideColors;   // 0xAABBGGRR
constexpr size_t RowsMost=4;
constexpr const char* Begins="The story starts from the beginning. You meet the others in the world. Your ordinary saves stay as they are.";   // (the game asks whether his save may be overwritten: it means this story's)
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
        if(f.noSave)row("New Game","Starts your co-op story. Your ordinary saves stay as they are.","itm_new_game");else row("Continue","Your newest co-op save.","itm_continue");}
    else if(!f.shared){
        g.title="You are on a group server";
        if(f.noSave)row("New Game",Begins,"itm_new_game");else row("Continue","The save you chose in the launcher. You meet the others in the world.","itm_continue");}
    else if(f.host){
        g.title="You host this story";
        if(f.noSave)row("New Game",f.here.empty()?"Starts your co-op story. Friends can join you at any time. Your ordinary saves stay as they are.":"Starts your co-op story. Your friends start it with you. Your ordinary saves stay as they are.","itm_new_game");
        else{
            row("Continue",f.here.empty()?"Your newest save. Friends can join you at any time.":"Your newest save. Your friends load in with you.","itm_continue");
            row("New Game","Starts the story again. Your friends start it with you.","itm_new_game");}}
    else if(f.newGame){
        g.title=(f.hostName.empty()?std::string("The host"):f.hostName)+" starts a new game";
        row("New Game","Choose it now to start together.","itm_new_game");}
    else if(f.noSave){   // nobody has a save of this story yet: there is no Continue to wait with
        g.title="You joined "+(f.hostName.empty()?std::string("a friend"):f.hostName);
        row("New Game",Begins,"itm_new_game");}
    else if(f.hostWaits){
        g.title="You joined "+(f.hostName.empty()?std::string("a friend"):f.hostName);g.waits=true;
        row("Wait here","When "+host+" chooses Continue, your game loads too. Continue does nothing until then.","itm_continue");}
    else{
        g.title="You joined "+(f.hostName.empty()?std::string("a friend"):f.hostName);
        row("Continue",f.hostSeen?(f.hostName.empty()?std::string("The host"):f.hostName)+" has gone in already. Go in now, you meet in the world.":std::string("Go in now. You meet the others in the world."),"itm_continue");}
    std::string keys;const auto say=[&](const std::string& key,const char* before,const char* what){if(!key.empty())keys+=(keys.empty()?"":", ")+(before+key)+what;};
    say(f.playKey,""," to find something to play");say(f.buildKey,""," to build your own jobs");say(f.groupKey,f.groupMenu?"":"hold "," for your group");say(f.statusKey,""," for what works");
    if(!keys.empty())g.tip="In the game: "+keys+".";
    return g;}
overlay::Score match(const MatchFacts& f){
    overlay::Score s;s.on=true;s.job=f.job;s.to=f.to;
    if(f.together){unsigned all=0;for(auto& r:f.rows)all+=r.points;s.sides.push_back({"Together",all,Mine,true});}
    else{   // his own first, then the others, the most first
        auto add=[&](const MatchFacts::Row& r){s.sides.push_back({r.name,r.points,f.sides?Sides[r.side%4]:r.catches?Coral:r.mine?Mine:Other,r.mine,r.crate});};
        for(auto& r:f.rows)if(r.mine)add(r);
        for(auto& r:f.rows)if(!r.mine&&s.sides.size()<RowsMost)add(r);}
    if(f.timed){const auto t=(f.leftMs+999)/1000;const auto two=std::to_string(t%60);s.clock=std::to_string(t/60)+":"+(two.size()<2?"0":"")+two;s.hurry=t<=30;}
    if(f.over){s.big=f.outcome;s.bigColor=f.won?s.sides.empty()?Mine:s.sides[0].color:Other;return s;}
    if(f.out){s.big="Knocked out";s.count=f.out;s.part=f.outOf?std::clamp(float(f.out)/float(f.outOf),0.f,1.f):0;s.bigColor=Coral;s.small=(f.by.empty()?std::string():f.by+" knocked you out. ")+(f.base?"You play on in your base":"You play on from the start");return s;}
    if(!f.chase.empty()){s.zone=f.chase;if(const auto at=s.zone.rfind(", ");at!=std::string::npos&&s.zone.size()>5&&s.zone.compare(s.zone.size()-5,5," left")==0)s.zone.resize(at);s.zoneColor=f.hunts?Coral:Mine;s.beat=true;return s;}   // (the clock says what is left)
    using Z=MatchFacts::Zone;
    if(f.has){s.zone="Bring the crate home  "+std::to_string(int(f.metres+.5))+" m";s.zoneColor=s.sides.empty()?Mine:s.sides[0].color;s.beat=true;}
    else if(f.zone==Z::Contested){s.zone="Contested";s.zoneColor=Coral;s.beat=true;}
    else if(f.zone==Z::Holding){s.zone="You hold it: 1 point a second";s.zoneColor=s.sides.empty()?Mine:s.sides[0].color;}
    else if(!f.next.empty()){s.zone=f.next+"  "+std::to_string(int(f.metres+.5))+" m";s.zoneColor=f.robbed?Coral:Other;s.beat=f.robbed;}
    return s;}
namespace {
std::string tenths(uint64_t ms){const auto t=(ms+50)/100;const auto s=t/10%60;return std::to_string(t/600)+":"+(s<10?"0":"")+std::to_string(s)+"."+std::to_string(t%10);}
std::string apart(uint64_t ms){const auto t=(ms+50)/100;return t>=600?tenths(ms):std::to_string(t/10)+"."+std::to_string(t%10)+" s";}
std::string whole(uint64_t ms){const auto t=ms/1000;return std::to_string(t/60)+":"+(t%60<10?"0":"")+std::to_string(t%60);}
std::string nth(unsigned n){const unsigned t=n%100;return std::to_string(n)+(t>=11&&t<=13?"th":n%10==1?"st":n%10==2?"nd":n%10==3?"rd":"th");}
}
uint32_t bestColor(){return 0xff5cc8f5;}
namespace {
void field(const RunFacts& f,overlay::Run& r){
    if(f.rows.size()<2)return;
    uint64_t longest=0;if(f.outlast)for(auto& x:f.rows)if(x.out)longest=std::max(longest,x.ms);   // who is still standing was in it for longer, whatever his own clock says
    const uint64_t first=f.rows[0].finished?std::max(f.rows[0].ms,longest):0;unsigned n=0;const size_t most=8;size_t mine=0;for(size_t i=0;i<f.rows.size();++i)if(f.rows[i].mine)mine=i;
    for(size_t i=0;i<f.rows.size();++i){const auto& x=f.rows[i];++n;if(r.field.size()==most-1&&mine>i&&i+1<f.rows.size())continue;if(r.field.size()>=most)break;   // his own row is always there
        overlay::Run::Row o;o.mine=x.mine;o.quiet=x.out;o.name=x.name;o.place=x.out&&!f.outlast?"":std::to_string(n);
        o.text=x.out?f.outlast&&x.ms?"out at "+tenths(x.ms):"did not finish":f.outlast&&!x.finished?"still in it":!x.finished?f.all?std::to_string(std::min(x.done,f.all))+" of "+std::to_string(f.all):"on the way":x.ms<=first?tenths(f.outlast?first:x.ms):"+"+apart(x.ms-first);r.field.push_back(o);}}
}
overlay::Run run(const RunFacts& f){
    using N=RunFacts::Now;overlay::Run r;r.on=true;r.done=f.done;r.all=f.all;const std::string who=f.bestMine?"your best":f.bestName.empty()?std::string("the best"):f.bestName;
    if(f.monster&&(f.now==N::Done||f.now==N::Failed)){   // the others' end is not his
        const bool down=f.now==N::Done;r.on=false;r.big=down?"Brought down":"You win";r.bigColor=down?Coral:Mine;r.small=down?"You lasted "+tenths(f.ms):std::string("They did not bring you down");return r;}
    if(f.outlast&&(f.now==N::Done||f.now==N::Failed)){
        const bool stands=f.now==N::Done;r.on=false;r.big=tenths(f.ms);r.bigColor=stands?Mine:Coral;r.small=stands?f.rows.size()>1?"The last one standing":"Done":f.reason;
        if(!r.small.empty()&&r.small[0]>='a'&&r.small[0]<='z')r.small[0]=char(r.small[0]-32);
        if(!stands)for(size_t i=0;i<f.rows.size()&&f.rows.size()>1;++i)if(f.rows[i].mine)r.small+=(r.small.empty()?"":". ")+nth(unsigned(i+1))+" of "+std::to_string(f.rows.size());
        field(f,r);return r;}
    if(f.now==N::Done){r.on=false;r.big=tenths(f.ms);r.bigColor=Mine;std::string& t=r.small;
        if(f.best&&f.ms<f.best){r.bigColor=0xff5cc8f5;t="The best run so far, "+apart(f.best-f.ms)+" faster than "+who;}
        else if(f.best)t=apart(f.ms-f.best)+" behind "+who;
        if(f.field>1&&f.place)t+=(t.empty()?"":". ")+nth(f.place)+" of "+std::to_string(f.field);
        if(f.hunt)t="You brought it down"+(t.empty()?"":". "+t);
        if(t.empty())t=f.verdict.empty()?"Done":f.verdict;
        field(f,r);return r;}
    if(f.now==N::Failed){r.on=false;r.big="Failed";r.bigColor=Coral;r.small=f.reason;if(!r.small.empty()&&r.small[0]>='a'&&r.small[0]<='z')r.small[0]=char(r.small[0]-32);field(f,r);return r;}
    // What to do now: its last ": 120 m" is the distance, ": 3 of 8, the nearest 12 m away" how much of it is done.
    std::string s=f.objective;const auto at=s.rfind(": ");
    if(at!=std::string::npos&&at+2<s.size()&&s[at+2]>='0'&&s[at+2]<='9'&&(s.back()=='m'||s.find(" of ",at)!=std::string::npos||s.find(" to go",at)!=std::string::npos)){r.sub=s.substr(at+2);s=s.substr(0,at);}
    if(f.life>=0){r.life=std::clamp(f.life/100,0.f,1.f);if(f.lone&&!f.monster)s="Bring it down";}
    r.step=s;r.icon=f.cargo?icons::Crate:f.enemies?icons::Target:icons::Flag;r.stepColor=f.cargo?0xff66c9ff:f.enemies?Coral:0xffffe08b;
    if(f.now==N::Before){r.clock=f.best?tenths(f.best):std::string("0:00.0");r.under=f.best?"to beat: "+who:"";r.done=0;return r;}
    const uint64_t left=f.limitMs>f.ms?f.limitMs-f.ms:0;
    if(f.limitMs&&left<=60000){r.clock=whole(left+999);r.under="left";r.hurry=true;}
    else{r.clock=tenths(f.ms);r.under=f.best?"best "+tenths(f.best):f.limitMs?"of "+whole(f.limitMs):std::string();}
    if(f.penaltyMs)r.under="+"+whole(f.penaltyMs)+" penalty";
    if(f.place&&f.field>1&&!f.outlast){r.place=nth(f.place);r.of="of "+std::to_string(f.field);}
    else if(f.together>1){r.place=std::to_string(f.together);r.of="together";}
    r.peril=f.peril;if(!r.peril.empty()&&r.peril[0]>='a'&&r.peril[0]<='z')r.peril[0]=char(r.peril[0]-32);r.near=f.near;
    r.gap=f.gap;r.gapColor=f.ahead?0xff7ee08a:Coral;return r;}
}
