// How the others' cutscenes are watched (cutwatch.h): the server's rule, the mode in force, the lengths of the story rows, the
// private-room passages, the move guard and the plan's guard on the wire.
#include "cutwatch.h"
#include "../common/test_support.h"
#include <cstring>
using namespace mod::cutwatch;
namespace sc=st::storycat;
namespace {
std::string body(const char* value){return std::string("{\"format\":1,\"settings\":[{\"key\":\"story_save\",\"value\":\"on\"},{\"key\":\"cutscene_watch\",\"value\":\"")+value+"\"}]}";}
void policy(){
    {Policy p;CHECK(p.rule(0)=="players");}                                         // before any answer
    {Policy p;p.read(body("off"),1000);CHECK(p.rule(2000)=="off");p.read(body("near"),3000);CHECK(p.rule(4000)=="near");p.read(body("anywhere"),5000);CHECK(p.rule(6000)=="anywhere");p.read(body("players"),7000);CHECK(p.rule(8000)=="players");}
    {Policy p;p.read(body("sideways"),1000);CHECK(p.rule(2000)=="players");}          // a value this mod does not know
    {Policy p;p.read("{\"format\":1,\"settings\":[{\"key\":\"story_save\",\"value\":\"on\"}]}",1000);CHECK(p.rule(2000)=="players");}   // an older server
    {Policy p;p.read(body("off"),1000);p.read("not json",2000);CHECK(p.rule(3000)=="off");            // a lost answer keeps the last good one
     p.read("{\"format\":2,\"settings\":[]}",2500);CHECK(p.rule(3000)=="off");
     CHECK(p.rule(1000+PolicyAgeMs)=="off"&&p.rule(1001+PolicyAgeMs)=="players");}                    // until it is stale
    {Policy p;p.read("{\"format\":1,\"settings\":[{\"key\":\"cutscene_watch\",\"value\":\"off\"},{\"key\":\"cutscene_watch\",\"value\":\"near\"}]}",1000);CHECK(p.rule(2000)=="players");}   // a duplicate is malformed
    // the server's rule beats the player's; players leaves it to him; an unknown own value is near
    CHECK(effective("off","anywhere")==Mode::Off&&effective("near","anywhere")==Mode::Near&&effective("anywhere","off")==Mode::Anywhere);
    CHECK(effective("players","off")==Mode::Off&&effective("players","anywhere")==Mode::Anywhere&&effective("players","near")==Mode::Near);
    CHECK(effective("players","nonsense")==Mode::Near&&effective("nonsense","off")==Mode::Off);
    Mode m;CHECK(parseMode("off",m)&&m==Mode::Off&&parseMode("anywhere",m)&&m==Mode::Anywhere&&!parseMode("Near",m)&&!parseMode("",m));
    CHECK(std::strcmp(modeName(Mode::Off),"off")==0&&std::strcmp(modeName(Mode::Near),"near")==0&&std::strcmp(modeName(Mode::Anywhere),"anywhere")==0);
}
int rowNamed(const char* n){for(int i=0;i<sc::kDemoCount;++i)if(std::strcmp(sc::Demo(i)->name,n)==0)return i;return -1;}
void lengths(){
    // the longest root of a row (60 frames a second), not the shortest; none: not known
    int withRoots=0,short15=0,unknown=0;
    for(int i=0;i<sc::kDemoCount;++i){
        int most=0;for(int k=0;k<sc::kRootCount;++k)if(sc::kRoots[k].row==i&&sc::kRoots[k].stop>most)most=sc::kRoots[k].stop;
        const double s=rowSeconds(i);
        if(most/StopFramesPerS>=LengthMinS){CHECK(s==most/StopFramesPerS);++withRoots;if(tooShort(s,15))++short15;}
        else{CHECK(s==-1);++unknown;}
    }
    CHECK(withRoots>100&&short15>10&&unknown>=0);
    CHECK(rowSeconds(-1)==-1&&rowSeconds(100000)==-1);
    // the opening cutscene's root runs 16576 frames: 276 s
    const int first=rowNamed("cs00_s00200");CHECK(first>=0&&rowSeconds(first)>200);
    // a short row and the rule
    int shortRow=-1;for(int i=0;i<sc::kDemoCount&&shortRow<0;++i){const double s=rowSeconds(i);if(s>=LengthMinS&&s<15)shortRow=i;}
    CHECK(shortRow>=0&&tooShort(rowSeconds(shortRow),15)&&!tooShort(rowSeconds(shortRow),0)&&!tooShort(rowSeconds(shortRow),1));
    CHECK(!tooShort(15,15)&&tooShort(14.99,15)&&!tooShort(1000,15));
    CHECK(!tooShort(-1,15));                               // an unknown length counts as long
    // a root's length: its row's, else its own
    for(int k=0;k<sc::kRootCount&&k<5000;++k){const auto& r=sc::kRoots[k];const double s=rootSeconds(r.guid);
        if(r.row>=0&&rowSeconds(r.row)>=0)CHECK(s==rowSeconds(r.row));
        else if(r.stop/StopFramesPerS>=LengthMinS)CHECK(s==r.stop/StopFramesPerS);else CHECK(s==-1);}
    const uint8_t zero[16]{};CHECK(rootSeconds(zero)==-1&&rootSeconds(nullptr)==-1);
}
void passages(){
    int room=0,lift=0,other=0;
    for(int k=0;k<sc::kRootCount;++k){const auto& r=sc::kRoots[k];const bool p=roomPassage(r.guid);
        const bool isRoom=sc::RootClassOf(r)==sc::kRootRoom;
        const bool isLift=std::strncmp(r.name,"sqCs50S0091",11)==0&&r.name[11]>='0'&&r.name[11]<='4'&&r.name[12]==0;
        CHECK(p==(isRoom||isLift));if(isLift)++lift;else if(isRoom)++room;else if(p)++other;}
    CHECK(room>0&&lift>0&&other==0);
    const uint8_t zero[16]{};CHECK(!roomPassage(zero)&&!roomPassage(nullptr));
}
void guard(){
    GuardIn g;CHECK(guardWhy(g)==nullptr);
    {GuardIn x;x.room=true;CHECK(guardWhy(x)&&std::strstr(guardWhy(x),"in its private room"));}
    {GuardIn x;x.leader=true;CHECK(guardWhy(x)&&std::strstr(guardWhy(x),"leader"));}
    {GuardIn x;x.passage=true;CHECK(guardWhy(x)&&std::strstr(guardWhy(x),"lift"));}
    {GuardIn x;x.leftAgoMs=9999;CHECK(guardWhy(x));x.leftAgoMs=AfterRoomMs;CHECK(!guardWhy(x));x.leftAgoMs=-1;CHECK(!guardWhy(x));}
    {GuardIn x;x.passageAgoMs=0;CHECK(guardWhy(x));x.passageAgoMs=AfterRoomMs+1;CHECK(!guardWhy(x));}
    // the tracker: in a room, out of it for 10 s, a passage and 10 s after it
    Tracker t;t.feed(1000,false,false);CHECK(!t.guarded(1000));
    t.feed(2000,true,false);CHECK(t.guarded(2000)&&t.in(2000).room);
    t.feed(5000,false,false);CHECK(t.guarded(5000)&&t.guarded(14999)&&!t.guarded(15000));
    t.feed(20000,false,true);CHECK(t.guarded(20000));
    t.feed(21000,false,false);CHECK(t.guarded(30999)&&!t.guarded(31000));
    Tracker never;never.feed(0,false,false);CHECK(!never.guarded(1e9)&&never.in(5).leftAgoMs==-1&&never.in(5).passageAgoMs==-1);
}
void wire(){
    bool g=false;
    CHECK(encodeArea(300,false)==300&&decodeArea(300,g)==300&&!g);
    CHECK(encodeArea(300,true)==300+GuardAreaOffset&&decodeArea(300+GuardAreaOffset,g)==300&&g);
    CHECK(encodeArea(1400,true)<=32000&&encodeArea(0,true)==GuardAreaOffset);
    CHECK(encodeArea(-1,true)==-1&&decodeArea(-1,g)==-1&&!g);          // an unknown area is never a guard
    CHECK(encodeArea(GuardAreaOffset+5,true)==GuardAreaOffset+5);      // an area that cannot carry the flag is left as it is
}
void told(){
    CHECK(toldText("Bea",false,424,300,300)=="Bea started a cutscene 424 m north-east. You keep playing.");
    CHECK(toldText("Bea",false,2400,0,-2400)=="Bea started a cutscene 2.4 km south. You keep playing.");
    CHECK(toldText("Bea",true,0,0,0)=="Bea started a cutscene in another area. You keep playing.");
    CHECK(toldText("",false,3,1,1)=="A friend started a cutscene 3 m. You keep playing.");
    CHECK(toldText("A\nVery Long Player Name Here",false,50,0,50)=="AVery Long Playe started a cutscene 50 m north. You keep playing.");
    CHECK(toldText("Bea",false,-1,0,0)=="Bea started a cutscene. You keep playing.");
}
}
int main(){
    policy();lengths();passages();guard();wire();told();
    if(failures)return 1;
    std::puts("cutwatch ok");return 0;
}
