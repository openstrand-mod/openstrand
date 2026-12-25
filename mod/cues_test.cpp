// The short sounds of a job: asked for with it, played once here, given back when they are over (cues.h). Every MUTANT_CUES_* build must fail.
#include "cues.h"
#include "../common/test_support.h"
#include <map>
#include <set>
using namespace mod::cues;
int main(){
    std::map<uint64_t,std::string> files;std::set<uint64_t> live,over;uint64_t next=100,begun=0;unsigned destroyed=0,stopped=0;bool ready=false;std::string broken;
    Api a;a.files.open=[&](const std::string& f,const mod::gamefile::Uuid&,std::string&){files[++next]=f;return next;};
    a.files.object=[&](uint64_t f,std::string& why)->uint64_t{if(!broken.empty()&&files[f]==broken){why="gone";return 0;}return ready?f+1000:0;};a.files.close=[&](uint64_t f){files.erase(f);};
    a.play=[&](uint64_t,const std::array<double,3>&){live.insert(++next);++begun;return next;};a.playing=[&](uint64_t i){return live.count(i)&&!over.count(i);};
    a.stop=[&](uint64_t i,unsigned){++stopped;over.insert(i);};a.destroy=[&](uint64_t i){live.erase(i);++destroyed;};
    Box b(a);const std::array<double,3> at{1,2,3};uint64_t t=1000;
    CHECK(!b.play(Cue::Crystal,at,t)&&files.empty());b.want(true,t);b.want(true,t);CHECK(files.size()==Count&&!b.here());b.step(t);CHECK(!b.play(Cue::Crystal,at,t));   // on their way
    ready=true;b.step(t+=100);CHECK(b.here()==Count&&b.play(Cue::Crystal,at,t)&&!b.play(Cue::Crystal,at,t+10)&&b.play(Cue::Like,at,t+10)&&b.play(Cue::Crystal,at,t+80)&&b.sounding()==3);
    b.step(t+=100);CHECK(b.sounding()==3);over=live;b.step(t+=100);CHECK(!b.sounding()&&destroyed==3&&!stopped);                               // over by itself
    {over.clear();const uint64_t first=next+1;CHECK(b.play(Cue::Boon,at,t+=100));over.insert(first);b.step(t+=100);CHECK(b.sounding()==1);over.erase(first);b.step(t+=100);CHECK(b.sounding()==1);over.insert(first);b.step(t+=100);CHECK(!b.sounding());}   // one that begins a moment later
    CHECK(b.play(Cue::Crystal,at,t+=100));b.step(t+=3900);CHECK(b.sounding()==1);b.step(t+=200);CHECK(!b.sounding()&&stopped==1);              // one that never says it is over
    for(unsigned i=0;i<20;++i){b.play(Cue::Crystal,at,t+=70);}
    b.step(t);CHECK(b.sounding()==Together);b.stop(Cue::Crystal,200);b.step(t+=10);CHECK(!b.sounding());
    b.want(false,t);b.step(t+=LetGoMs-10);CHECK(files.size()==Count);b.want(true,t);b.step(t+=LetGoMs);CHECK(files.size()==Count);b.want(false,t);b.step(t+=LetGoMs);CHECK(files.empty()&&!b.here());
    b.want(true,t);b.step(t);CHECK(b.here()==Count);broken=Race;b.step(t+=100);CHECK(b.here()==Count-3&&b.why().find("gone")!=std::string::npos&&!b.play(Cue::Go,at,t)&&b.play(Cue::Like,at,t));    // a file that went
    if(failures)return 1;
    std::puts("PASS: the sounds of a job come with it, play once and are given back");return 0;}
