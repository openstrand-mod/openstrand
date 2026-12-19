// Footpaths walked together (groupfootpaths.h): the game's code is checked byte for byte before anything is written; the
// road manager is read through the road system and refused when its state or byte is not one the game uses; the
// ask-again byte is set only while the manager is idle and the byte clear; the server's answer is parsed and bounded;
// a new walk of another player makes the game ask again, but not a first read (the game asks by itself then), not
// while the manager is busy, and at most once a minute; the poller reads with the last version.
#include "groupfootpaths.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <map>
#include <thread>
#include "../common/test_support.h"
#include "fakexbox.h"
#include <memory>
using namespace mod::groupfootpaths;
constexpr uint64_t Base=0x140000000,System=0x200000000,Mgr=0x300000000;
struct Game {
    std::map<uint64_t,uint8_t> m;unsigned writes=0;bool refuse=false;
    void put(uint64_t at,uint64_t v,size_t n){for(size_t i=0;i<n;++i)m[at+i]=uint8_t(v>>(8*i));}
    Game(){
        for(auto& c:Checked)for(size_t i=0;i<c.size;++i)m[Base+c.rva+i]=c.bytes[i];
        put(Base+RoadSystemSlot,System,8);put(System+ManagerAt,Mgr,8);put(Mgr+StateAt,0,4);m[Mgr+AskAgainAt]=0;}
    Read reader(){return [this](uint64_t a,uint8_t* o,size_t n){for(size_t i=0;i<n;++i){auto it=m.find(a+i);if(it==m.end())return false;o[i]=it->second;}return true;};}
    Write writer(){return [this](uint64_t a,uint8_t v){if(refuse)return false;++writes;m[a]=v;return true;};}
};
static void code(){
    Game g;CHECK(checkCode(Base,g.reader()).empty());
    // Any byte of any checked place differs (another build), or is missing: refused, with what it is.
    for(auto& c:Checked)for(size_t i=0;i<c.size;++i){Game h;h.m[Base+c.rva+i]^=0x41;auto why=checkCode(Base,h.reader());CHECK(why.find(c.what)!=std::string::npos);}
    Game h;h.m.erase(Base+Checked[2].rva+3);CHECK(checkCode(Base,h.reader()).find("unreadable")==0);
}
// The Xbox build: its own bytes at the places the map gives (the reset site is one of the map's hand-placed sites).
static void xboxCode(){
    auto img=std::make_unique<mod::fakexbox::Image>(std::vector<mod::fakexbox::Site>{{0x34a174a,0x3a9d582,9}});
    const Read rd=[&](uint64_t a,uint8_t* o,size_t n){return img->sampler.read(a,o,n);};
    for(auto& c:Checked)img->bytes(img->build(c.rva),std::vector<int16_t>(c.xbox.begin(),c.xbox.begin()+long(c.size)));
    CHECK(checkCode(img->sampler.base,rd).empty());
    // The pinned build's bytes there are another register (the state read): refused.
    for(auto& c:Checked)for(size_t i=0;i<c.size;++i){
        if(c.xbox[i]<0)continue;
        auto keep=img->mem[img->build(c.rva)+i];img->mem[img->build(c.rva)+i]^=0x41;
        CHECK(checkCode(img->sampler.base,rd).find(c.what)!=std::string::npos);
        img->mem[img->build(c.rva)+i]=keep;}
    // A displacement that moved is not a difference; the Steam bytes are not this build's.
    img->mem[img->build(Checked[1].rva)+2]=0x86^0x01;CHECK(!checkCode(img->sampler.base,rd).empty());
    img->mem[img->build(Checked[1].rva)+2]=0x86;
    for(unsigned i=8;i<12;++i){img->mem[img->build(Checked[0].rva)+i]^=0x55;}
    CHECK(checkCode(img->sampler.base,rd).empty());
}
static void manager(){
    {Game g;std::string why;auto m=readManager(Base,g.reader(),why);CHECK(m&&m->address==Mgr&&m->state==0&&m->askAgain==0);}
    // No world loaded: no system or no manager.
    {Game g;g.put(Base+RoadSystemSlot,0,8);std::string why;CHECK(!readManager(Base,g.reader(),why)&&why=="no road system");}
    {Game g;g.put(System+ManagerAt,0,8);std::string why;CHECK(!readManager(Base,g.reader(),why)&&why=="no road manager");}
    // A state or byte the game never has: not its road manager.
    {Game g;g.put(Mgr+StateAt,13,4);std::string why;CHECK(!readManager(Base,g.reader(),why));}
    {Game g;g.m[Mgr+AskAgainAt]=7;std::string why;CHECK(!readManager(Base,g.reader(),why));}
    {Game g;g.put(Mgr+StateAt,12,4);std::string why;auto m=readManager(Base,g.reader(),why);CHECK(m&&m->state==12);}
}
static void writes(){
    {Game g;CHECK(askAgain(Base,g.reader(),g.writer()).empty()&&g.m[Mgr+AskAgainAt]==1&&g.writes==1);
     // Set already: the game will ask; nothing written again.
     CHECK(askAgain(Base,g.reader(),g.writer())=="the game asks already"&&g.writes==1);}
    // Busy (uploading, asking, fetching): never written, whatever state.
    for(uint32_t s=1;s<States;++s){Game g;g.put(Mgr+StateAt,s,4);CHECK(askAgain(Base,g.reader(),g.writer()).find("busy")!=std::string::npos&&!g.writes&&g.m[Mgr+AskAgainAt]==0);}
    {Game g;g.put(Mgr+StateAt,40,4);CHECK(!askAgain(Base,g.reader(),g.writer()).empty()&&!g.writes);}
    {Game g;g.refuse=true;CHECK(askAgain(Base,g.reader(),g.writer())=="write refused"&&g.m[Mgr+AskAgainAt]==0);}
}
static void answers(){
    auto a=parse(R"({"format":1,"on":true,"version":"e-7","full":false,"wait_ms":10000,"count":2,"areas":[226,227]})");
    CHECK(a.read&&a.on&&!a.full&&a.version=="e-7"&&a.waitMs==10000&&a.count==2&&a.areas.size()==2&&a.areas[1]==227);
    CHECK(parse(R"({"format":1,"version":"e-7","count":1,"wait_ms":5})").waitMs==WaitMinMs&&parse(R"({"format":1,"version":"e-7","count":1,"wait_ms":99999999})").waitMs==WaitMaxMs);
    CHECK(parse(R"({"format":1,"version":"e-7","count":-4})").count==0);
    for(const char* bad:{"","nope","{}",R"({"format":2,"version":"e","count":1})",R"({"format":1,"count":1})",R"({"format":1,"version":"e"})"})CHECK(!parse(bad).read);
    unsigned f=0;CHECK(delayAfter(a,f)==10000&&f==0);Answer none;CHECK(delayAfter(none,f)==FailWaitMs&&f==1&&delayAfter(none,f)==2*FailWaitMs);
    for(int i=0;i<10;++i){delayAfter(none,f);}
    CHECK(delayAfter(none,f)==WaitMaxMs);
}
static void refresh(){
    auto read=[](bool full,int64_t count,bool on=true){Answer a;a.read=true;a.full=full;a.count=count;a.on=on;return a;};
    Refresh r;
    // The first read lists every walk: the game asks by itself after signing in.
    r.heard(read(true,5));CHECK(!r.pending()&&!r.due(1000,true));
    r.heard(read(false,0));CHECK(!r.pending());
    r.heard(read(false,0,false));r.heard(read(false,3,false));CHECK(!r.pending());   // the server keeps walks each player's own
    r.heard(read(false,2));CHECK(r.pending()&&r.heardWalks()==2);
    CHECK(!r.due(2000,false)&&r.due(2000,true));   // only while the road manager is idle
    r.done(2000);CHECK(!r.pending());
    r.heard(read(false,1));CHECK(r.pending()&&!r.due(2000+CooldownMs-1,true)&&r.due(2000+CooldownMs,true));
}
static void poller(){
    std::atomic<int> calls{0};std::vector<std::string> sinces;std::mutex m;
    Poller p([&](const std::string& since){std::lock_guard<std::mutex> g(m);sinces.push_back(since);int n=++calls;
        return Result{200,std::string(R"({"format":1,"on":true,"version":"e-)")+std::to_string(n)+R"(","full":)"+(n==1?"true":"false")+R"(,"wait_ms":1,"count":)"+std::to_string(n)+"}"};},
        [](const std::string&){});
    std::vector<Answer> got;
    for(int i=0;i<200&&got.size()<3;++i){for(auto& a:p.reads())got.push_back(a);std::this_thread::sleep_for(std::chrono::milliseconds(10));}
    // wait_ms is raised to WaitMinMs (2 s): at most two reads in time.
    CHECK(!got.empty()&&got[0].full&&got[0].version=="e-1");
    std::lock_guard<std::mutex> g(m);CHECK(!sinces.empty()&&sinces[0].empty());
    if(sinces.size()>1)CHECK(sinces[1]=="e-1");
}
int main(){
    code();xboxCode();manager();writes();answers();refresh();poller();
    if(failures){std::fprintf(stderr,"%u footpath oracle failures\n",failures);return 1;}
    std::puts("group footpaths: code checks, the road manager, the ask-again byte, answers and the refresh rule hold");
    return 0;
}
