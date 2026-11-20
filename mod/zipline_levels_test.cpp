#include "zipline_levels.h"
#include "own_strand.h"
#include <cstdio>
using namespace mod::ziplines;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"zipline levels oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static Zip zip(unsigned n){Zip z;z.record=100*n;z.object=z.record-0x18;z.online="z"+std::to_string(n);z.owner=mod::own_strand::Net;z.state=2;z.level=1;return z;}
static mod::groupevents::Answer notice(const Zip& z,int64_t level,const char* kind="level"){
    mod::groupevents::Answer a;a.read=true;a.events.push_back({kind,mod::groupevents::levelKey(z.online),level});return a;}
int main(){
    auto z=zip(1);
    {Levels l;l.hear({notice(z,2)});CHECK(l.step({}).empty());auto r=l.step({z});CHECK(r.size()==1&&r[0].object==z.object&&r[0].level==2);
     CHECK(l.step({z}).size()==1&&l.step({z}).size()==1&&l.step({z}).empty()); // three failed native asks, then stop
     l.hear({notice(z,3)});CHECK(l.step({z}).size()==1);z.level=3;CHECK(l.step({z}).empty());
     l.hear({notice(z,2)});CHECK(l.step({z}).empty());z.level=1;}
    {Levels l;l.hear({notice(z,3)});auto mine=z;mine.owner=mod::own_strand::Player;CHECK(l.step({mine}).empty());
     mine.owner=mod::own_strand::Game;CHECK(l.step({mine}).empty());mine=z;mine.state=0;CHECK(l.step({mine}).empty());
     mine=z;mine.removing=true;CHECK(l.step({mine}).empty());CHECK(l.step({z}).size()==1);}
    for(auto level:{-1,0,1,4,1000}){Levels l;l.hear({notice(z,level)});CHECK(l.step({z}).empty());}
    {Levels l;l.hear({notice(z,3,"camp")});CHECK(l.step({z}).empty());}
    {Levels l;auto a=notice(z,3);a.read=false;l.hear({a});CHECK(l.step({z}).empty());}
    {Levels l;l.hear({notice(z,3)});auto a=notice(zip(2),2);a.full=true;l.hear({a});CHECK(l.step({z}).empty());}
    {Levels l;std::vector<Zip> all;for(unsigned i=1;i<=LevelsPerStep+2;++i){all.push_back(zip(i));l.hear({notice(all.back(),2)});}
     CHECK(l.step(all).size()==LevelsPerStep);}
    {Levels l;for(unsigned i=1;i<=MaxLevelNotices+1;++i)l.hear({notice(zip(i),2)});
     CHECK(l.step({zip(MaxLevelNotices+1)}).empty());l.hear({notice(z,3)});auto r=l.step({z});CHECK(r.size()==1&&r[0].level==3);}
    if(failures)return 1;
    std::puts("zipline levels: late arrivals, owners, values, monotonic levels and bounded retries pass");return 0;
}
