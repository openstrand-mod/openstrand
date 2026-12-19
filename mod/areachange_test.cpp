// Game-free tests of the lab area change (areachange.h) in fake memory laid out as build 13300582: the session, the area
// manager, the game state, the loading screen and the pinned code, with a fake game that takes a request and runs a load.
#include "areachange.h"
#include "fakexbox.h"
#include <memory>
#include <cstring>
#include <iostream>
#include <map>
#include <vector>
#include "../common/test_support.h"
using namespace mod::areachange;
struct World {
    static constexpr uint64_t B=0x140000000,S=0x200000,M=0x210000,G=0x220000,U=0x230000,LS=0x240000;
    std::map<uint64_t,unsigned char> bytes;
    unsigned requested=0,accepted=0,busyCalls=0;int lastArea=-1;int busyValue=0,loadBusyValue=0,requestResult=1;bool acceptOk=true;
    template<class T> void put(uint64_t at,T v){auto p=reinterpret_cast<const unsigned char*>(&v);for(size_t i=0;i<sizeof v;++i)bytes[at+i]=p[i];}
    template<class T> T get(uint64_t at){T v{};read(at,&v,sizeof v);return v;}
    void zero(uint64_t at,size_t n){for(size_t i=0;i<n;++i)bytes[at+i]=0;}
    bool read(uint64_t at,void* p,size_t n){for(size_t i=0;i<n;++i){auto b=bytes.find(at+i);if(b==bytes.end())return false;static_cast<unsigned char*>(p)[i]=b->second;}return true;}
    mod::discovery::Sampler sampler(){mod::discovery::Sampler s([this](uint64_t a,void* p,size_t n){return read(a,p,n);},B);s.sections.push_back({B,0x8000000,true});return s;}
    // The first bytes of each pinned function as the executable has them (the rip-relative loads then point at the real globals).
    void code(uint64_t rva,const std::vector<int>& b){for(size_t i=0;i<b.size();++i)put(B+rva+i,uint8_t(b[i]));}
    World(){
        zero(S,0x500);zero(M,0xb0);zero(G,0x20);zero(U,0x2d0);zero(LS,0x80);
        put(B+SessionSlot,S);put(B+AreaMgrSlot,M);put(B+GameStateSlot,G);put(B+UiRootSlot,U);put(U+UiLoadingScreen,LS);
        put<uint16_t>(M+MgrArea,200);put<uint16_t>(M+MgrPending,NoArea);put<uint8_t>(M+MgrValid,1);
        code(BusyPredicate,{0x48,0x83,0xec,0x28,0x48,0x81,0xc1,0xa0,0x02,0x00,0x00,0xe8,0x10,0xd1,0xff,0x00,0x84,0xc0,0x75,0x1c,0x48,0x8b,0x0d,0x1d,0x8d,0x4b,0x05,0x48,0x85,0xc9,0x74,0x09});
        code(RequestArea,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x05,0x2d,0x28,0x4b,0x05,0x41,0x8b,0xf1,0x41,0x8b});
        code(PressAccept,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0xe8,0xde,0x96,0xdb,0xff,0x48,0x8b,0x98,0xc8,0x02,0x00,0x00,0x48,0x8b,0xcb,0xe8,0x6f,0x5f,0xff});
        code(PressAccept+0x25,{0x48,0x8b,0x0d,0xac,0xdf,0x99,0x04});
        code(LoadBusy,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0x0d,0xc8,0x74,0x99,0x04,0x48,0x85,0xc9,0x74,0x44,0x83,0xb9,0x4c,0x04,0x00,0x00,0x00,0x75,0x33,0xe8,0x4d});
        code(0x30125b9,{0x48,0x8b,0x05,0x68,0xdb,0xbe,0x04});
    }
    void gs(uint64_t cur,uint64_t req=0){put(G+GsCurrent,cur);put(G+GsRequested,req);}
    // The game's side: a request starts a change; Accept clears the wait.
    Api api(){Api a;
        a.request=[this](uint64_t,int area){++requested;lastArea=area;if(requestResult==1){put<uint16_t>(M+MgrPending,uint16_t(area));gs(get<uint64_t>(G+GsCurrent)|GsAreaChanging);}return requestResult;};
        a.busy=[this](uint64_t){++busyCalls;return busyValue;};
        a.loadBusy=[this](uint64_t){return loadBusyValue;};
        a.accept=[this]{++accepted;if(acceptOk){gs(0);put<uint8_t>(LS+LoadingShown,0);}return acceptOk;};
        return a;}
    // The switch is done and the loading screen waits for the player.
    void arriveWaiting(int area){put<uint16_t>(M+MgrArea,uint16_t(area));put<uint16_t>(M+MgrPending,NoArea);gs(GsSetup|GsSystemPause|GsWaitCloseLoadingScreen);put<uint8_t>(LS+LoadingShown,1);}
};
struct Lines{std::vector<std::string> v;Driver::Log log(){return [this](const std::string& l){v.push_back(l);};}
    bool has(const std::string& s)const{for(const auto& l:v)if(l.find(s)!=std::string::npos)return true;return false;}
    size_t count(const std::string& s)const{size_t n=0;for(const auto& l:v)if(l.find(s)!=std::string::npos)++n;return n;}};
Command go(int area,bool noAccept=false){Command c;c.kind=Command::Go;c.area=area;c.noAccept=noAccept;return c;}
Command accept(){Command c;c.kind=Command::Accept;return c;}
void commands(){
    auto c=parse("areachange state");REQUIRE(c&&c->kind==Command::State);
    c=parse("areachange");REQUIRE(c&&c->kind==Command::State);
    c=parse("areachange go 100");REQUIRE(c&&c->kind==Command::Go&&c->area==100&&!c->noAccept);
    c=parse("areachange go 0 noaccept");REQUIRE(c&&c->area==0&&c->noAccept);
    c=parse("areachange go 510");REQUIRE(c&&c->area==510);
    c=parse("areachange accept");REQUIRE(c&&c->kind==Command::Accept);
    c=parse("areachange stop");REQUIRE(c&&c->kind==Command::Stop);
    for(auto t:{"areachange go","areachange go -1","areachange go x","areachange go 40000","areachange go 99999","areachange go 100 now","areachange go 100 noaccept x",
                "areachange accept now","areachange state x","areachangex state","unitcensus","areachange fly 3","areachange go 100000"})REQUIRE(!parse(t));
}
void reading(){
    {World w;auto s=w.sampler();REQUIRE(pins(s).empty());}
    // Every pinned function and every global load must match: a byte off in each is refused.
    for(uint64_t rva:{BusyPredicate,RequestArea,PressAccept,LoadBusy}){World w;w.put(w.B+rva+3,uint8_t(0x77));auto s=w.sampler();REQUIRE(!pins(s).empty());}
    for(uint64_t at:{RequestArea+0x14,PressAccept+0x25,LoadBusy+0x9,uint64_t(0x30125b9)}){World w;w.put(w.B+at+3,int32_t(0x1234));auto s=w.sampler();REQUIRE(!pins(s).empty());}
    {World w;auto s=w.sampler();s.sections.clear();REQUIRE(!pins(s).empty());}   // not in the game's code
    {World w;w.gs(GsSetup|GsSystemPause|GsWaitCloseLoadingScreen);w.put<uint16_t>(w.M+MgrPending,100);w.put<int32_t>(w.M+MgrArgA,-1);w.put<int32_t>(w.M+MgrArgB,-1);
     w.put<uint8_t>(w.M+MgrArrival,1);w.put<uint32_t>(w.S+SessionLoadPending,3);w.put<uint8_t>(w.LS+LoadingShown,1);
     auto s=w.sampler();auto v=read(s);
     REQUIRE(v.session&&v.mgrThere&&v.mgr.read&&v.mgr.area==200&&v.mgr.pending==100&&v.mgr.valid==1&&v.mgr.arrival==1&&v.mgr.argA==-1&&v.mgr.argB==-1);
     REQUIRE(v.gsRead&&v.gs()==(GsSetup|GsSystemPause|GsWaitCloseLoadingScreen)&&v.sessionPending==3&&v.lsThere&&v.lsShown==1);
     const auto t=stateLine(v);
     REQUIRE(t.find("area=200")!=std::string::npos&&t.find("pending=100")!=std::string::npos&&t.find("Setup|SystemPause|WaitCloseLoadingScreen")!=std::string::npos);
     REQUIRE(t.find("session44c=3")!=std::string::npos&&t.find("arg=-1,-1")!=std::string::npos);}
    {World w;w.put(w.B+SessionSlot,uint64_t(0));auto s=w.sampler();auto v=read(s);REQUIRE(!v.session&&stateLine(v).find("no session")!=std::string::npos);}
    {World w;w.put(w.B+AreaMgrSlot,uint64_t(0));auto s=w.sampler();auto v=read(s);REQUIRE(!v.mgrThere&&!v.mgr.read);}
}
void sections(){
    World w;auto s=w.sampler();REQUIRE(imageSections(s).empty());          // no PE header there
    // a header with two sections: .text (executable) and .data
    const uint64_t pe=0x80;w.put<uint32_t>(w.B+0x3c,uint32_t(pe));w.put<uint32_t>(w.B+pe,0x4550);w.put<uint16_t>(w.B+pe+6,2);w.put<uint16_t>(w.B+pe+20,0xf0);
    const uint64_t h=pe+24+0xf0;w.zero(w.B+h,80);
    w.put<uint32_t>(w.B+h+8,0x1000);w.put<uint32_t>(w.B+h+12,0x1000);w.put<uint32_t>(w.B+h+36,0x60000020u);
    w.put<uint32_t>(w.B+h+40+8,0x2000);w.put<uint32_t>(w.B+h+40+12,0x5000);w.put<uint32_t>(w.B+h+40+36,0xc0000040u);
    const auto v=imageSections(s);
    REQUIRE(v.size()==2&&v[0].address==w.B+0x1000&&v[0].size==0x1000&&v[0].executable&&v[1].address==w.B+0x5000&&!v[1].executable);
    w.put<uint16_t>(w.B+pe+6,200);REQUIRE(imageSections(s).empty());      // an absurd count
}
Snapshot free(World& w){auto s=w.sampler();auto v=read(s);v.busy=0;v.settled=true;return v;}
void gate(){
    {World w;auto v=free(w);REQUIRE(requestRefusal(v,100).empty());REQUIRE(requestRefusal(v,0).empty());}
    {World w;auto v=free(w);REQUIRE(!requestRefusal(v,-1).empty());REQUIRE(!requestRefusal(v,MaxArea+1).empty());REQUIRE(requestRefusal(v,MaxArea).empty());}
    {World w;auto v=free(w);REQUIRE(!requestRefusal(v,200).empty());}                                   // the area it is in
    {World w;auto v=free(w);v.session=false;REQUIRE(!requestRefusal(v,100).empty());}
    {World w;w.put<uint8_t>(w.M+MgrValid,0);auto v=free(w);REQUIRE(!requestRefusal(v,100).empty());}
    {World w;w.put<uint16_t>(w.M+MgrPending,300);auto v=free(w);REQUIRE(!requestRefusal(v,100).empty());}  // mid-change
    for(uint64_t bit:{GsAreaChanging,GsLoading,GsCutscene,GsMovie}){World w;w.gs(bit);auto v=free(w);REQUIRE(!requestRefusal(v,100).empty());}
    {World w;w.gs(0,GsAreaChanging);auto v=free(w);REQUIRE(!requestRefusal(v,100).empty());}             // the requested word counts too
    {World w;auto v=free(w);v.busy=1;REQUIRE(!requestRefusal(v,100).empty());v.busy=-1;REQUIRE(!requestRefusal(v,100).empty());}
    {World w;auto v=free(w);v.settled=false;REQUIRE(!requestRefusal(v,100).empty());}
    {World w;auto v=free(w);v.gsRead=false;REQUIRE(!requestRefusal(v,100).empty());}
}
void acceptRule(){
    {World w;w.arriveWaiting(100);auto v=free(w);REQUIRE(acceptWaiting(v)&&acceptWhyNot(v).empty());}
    {World w;w.arriveWaiting(100);w.gs(GsSetup|GsSystemPause);auto v=free(w);REQUIRE(!acceptWaiting(v)&&!acceptWhyNot(v).empty());}                  // bit 41 clear
    {World w;w.arriveWaiting(100);w.gs(GsWaitCloseLoadingScreen|GsAreaChanging);auto v=free(w);REQUIRE(!acceptWaiting(v));}
    {World w;w.arriveWaiting(100);w.gs(GsWaitCloseLoadingScreen|GsLoading);auto v=free(w);REQUIRE(!acceptWaiting(v));}
    {World w;w.arriveWaiting(100);w.put<uint16_t>(w.M+MgrPending,100);auto v=free(w);REQUIRE(!acceptWaiting(v));}
    {World w;w.arriveWaiting(100);w.put<uint8_t>(w.LS+LoadingShown,0);auto v=free(w);REQUIRE(!acceptWaiting(v));}
    {World w;w.arriveWaiting(100);w.put<uint32_t>(w.S+SessionLoadPending,1);auto v=free(w);REQUIRE(!acceptWaiting(v));}
    {World w;w.arriveWaiting(100);w.put(w.U+UiLoadingScreen,uint64_t(0));auto v=free(w);REQUIRE(!acceptWaiting(v));}
    Accept a;
    REQUIRE(!a.tick(1000,true)&&!a.tick(3499,true)&&a.tick(3500,true)&&a.tick(9000,true));      // held 2.5 s without a break
    REQUIRE(!a.tick(9500,false)&&!a.tick(9501,true)&&!a.tick(11000,true)&&a.tick(12001,true));    // a break starts the hold again
    REQUIRE(a.heldMs(12001)==2500);a.reset();REQUIRE(a.heldMs(12001)==0);
}
void goes(){
    // A refused go never calls the game.
    for(int which=0;which<4;++which){
        World w;Lines l;Driver d;auto s=w.sampler();auto api=w.api();
        if(which==0)w.put<uint16_t>(w.M+MgrPending,300);
        if(which==1)w.gs(GsCutscene);
        if(which==2)w.busyValue=1;
        const bool unsettled=which==3;
        REQUIRE(d.command(go(100),s,api,!unsettled,1000,l.log())==-1&&w.requested==0&&!d.running()&&l.has("refused"));
    }
    {World w;Lines l;Driver d;auto s=w.sampler();auto api=w.api();w.put(w.B+RequestArea+3,uint8_t(0x77));   // another build: no call at all
     REQUIRE(d.command(go(100),s,api,true,1000,l.log())==-1&&w.requested==0&&l.has("differs from the pinned build"));}
    {World w;Lines l;Driver d;auto s=w.sampler();auto api=w.api();w.requestResult=0;
     REQUIRE(d.command(go(100),s,api,true,1000,l.log())==-1&&w.requested==1&&!d.running()&&l.has("returned 0"));}
    {World w;Lines l;Driver d;auto s=w.sampler();auto api=w.api();w.requestResult=-1;
     REQUIRE(d.command(go(100),s,api,true,1000,l.log())==-1&&!d.running()&&l.has("FAILED"));}
    // The whole run: request, loading, the screen waits, the Accept at 2.5 s, arrival.
    {World w;Lines l;Driver d;auto s=w.sampler();auto api=w.api();
     REQUIRE(d.command(go(100),s,api,true,1000,l.log())==1&&w.requested==1&&w.lastArea==100&&d.running());
     REQUIRE(l.has("go 200 -> 100 requested"));
     REQUIRE(d.command(go(101),s,api,true,1100,l.log())==-1&&w.requested==1);                       // one at a time
     d.tick(s,api,true,1200,l.log());REQUIRE(l.count("AREACHANGE step")==1);d.tick(s,api,true,1250,l.log());REQUIRE(l.count("AREACHANGE step")==1);   // no change, no line
     w.arriveWaiting(100);
     d.tick(s,api,false,2000,l.log());REQUIRE(l.count("AREACHANGE step")==2&&w.accepted==0);          // the screen starts to wait
     d.tick(s,api,false,4499,l.log());REQUIRE(w.accepted==0);                                          // not yet 2.5 s
     d.tick(s,api,false,4500,l.log());REQUIRE(w.accepted==1&&l.has("accept pressed")&&d.running());
     d.tick(s,api,false,6000,l.log());REQUIRE(w.accepted==1);                                          // once
     w.put<uint32_t>(w.S+SessionLoadPending,0);
     d.tick(s,api,true,7000,l.log());REQUIRE(d.running());                                              // standing starts
     d.tick(s,api,true,9999,l.log());REQUIRE(d.running());
     d.tick(s,api,true,10000,l.log());REQUIRE(!d.running()&&l.has("arrived")&&l.has("accept pressed"));}
    // The live case: the area is the target, Setup and SystemPause are up and the screen shows, but bit 41 is not set yet: not over.
    {World w;Lines l;Driver d;auto s=w.sampler();auto api=w.api();d.command(go(100,true),s,api,true,1000,l.log());
     w.put<uint16_t>(w.M+MgrArea,100);w.put<uint16_t>(w.M+MgrPending,NoArea);w.gs(GsSetup|GsSystemPause);w.put<uint8_t>(w.LS+LoadingShown,1);
     for(uint64_t t=2000;t<9000;t+=500)d.tick(s,api,true,t,l.log());
     REQUIRE(d.running()&&!l.has("arrived")&&w.accepted==0);
     w.gs(0);d.tick(s,api,true,9500,l.log());REQUIRE(d.running());                                       // the screen is still shown
     w.put<uint8_t>(w.LS+LoadingShown,0);d.tick(s,api,true,10000,l.log());d.tick(s,api,true,12999,l.log());REQUIRE(d.running());
     w.gs(GsSetup);d.tick(s,api,true,13000,l.log());d.tick(s,api,true,15999,l.log());REQUIRE(d.running());   // a break restarts the stand
     w.gs(0);d.tick(s,api,true,16000,l.log());d.tick(s,api,true,19000,l.log());REQUIRE(!d.running()&&l.has("arrived"));}
    // noaccept never presses; loading busy never presses; a break resets the wait.
    {World w;Lines l;Driver d;auto s=w.sampler();auto api=w.api();d.command(go(100,true),s,api,true,1000,l.log());w.arriveWaiting(100);
     {for(uint64_t t=2000;t<9000;t+=500)d.tick(s,api,false,t,l.log());}REQUIRE(w.accepted==0&&d.running());}
    {World w;Lines l;Driver d;auto s=w.sampler();auto api=w.api();d.command(go(100),s,api,true,1000,l.log());w.arriveWaiting(100);w.loadBusyValue=1;
     {for(uint64_t t=2000;t<9000;t+=500)d.tick(s,api,false,t,l.log());}REQUIRE(w.accepted==0);
     w.loadBusyValue=0;d.tick(s,api,false,9500,l.log());REQUIRE(w.accepted==1);}
    {World w;Lines l;Driver d;auto s=w.sampler();auto api=w.api();d.command(go(100),s,api,true,1000,l.log());w.arriveWaiting(100);
     d.tick(s,api,false,2000,l.log());w.put<uint8_t>(w.LS+LoadingShown,0);d.tick(s,api,false,3000,l.log());w.put<uint8_t>(w.LS+LoadingShown,1);
     d.tick(s,api,false,3100,l.log());d.tick(s,api,false,5000,l.log());REQUIRE(w.accepted==0);d.tick(s,api,false,5600,l.log());REQUIRE(w.accepted==1);}
    // The screen waits in another area than asked: no press.
    {World w;Lines l;Driver d;auto s=w.sampler();auto api=w.api();d.command(go(100),s,api,true,1000,l.log());w.arriveWaiting(300);
     {for(uint64_t t=2000;t<9000;t+=500)d.tick(s,api,false,t,l.log());}REQUIRE(w.accepted==0);}
    // A failing Accept is not repeated; the run times out and says so.
    {World w;Lines l;Driver d;auto s=w.sampler();auto api=w.api();w.acceptOk=false;d.command(go(100),s,api,true,1000,l.log());w.arriveWaiting(100);
     {for(uint64_t t=2000;t<9000;t+=500)d.tick(s,api,false,t,l.log());}REQUIRE(w.accepted==1&&l.has("accept FAILED")&&d.running());
     d.tick(s,api,false,1000+TimeoutMs+1,l.log());REQUIRE(!d.running()&&l.has("timed out"));}
    // stop forgets a run.
    {World w;Lines l;Driver d;auto s=w.sampler();auto api=w.api();d.command(go(100),s,api,true,1000,l.log());Command st;st.kind=Command::Stop;
     REQUIRE(d.command(st,s,api,true,1100,l.log())==1&&!d.running());w.arriveWaiting(100);{for(uint64_t t=2000;t<9000;t+=500)d.tick(s,api,false,t,l.log());}REQUIRE(w.accepted==0);}
}
void manual(){
    // `accept` by hand: only while the screen waits, and only after the hold.
    {World w;Lines l;Driver d;auto s=w.sampler();auto api=w.api();
     REQUIRE(d.command(accept(),s,api,false,1000,l.log())==-1&&w.accepted==0);                       // nothing waits
     w.arriveWaiting(100);
     d.tick(s,api,false,2000,l.log());d.tick(s,api,false,3000,l.log());
     REQUIRE(d.command(accept(),s,api,false,3000,l.log())==-1&&w.accepted==0&&l.has("waited 1000 ms"));
     d.tick(s,api,false,4500,l.log());
     w.loadBusyValue=1;REQUIRE(d.command(accept(),s,api,false,4500,l.log())==-1&&w.accepted==0);
     w.loadBusyValue=0;REQUIRE(d.command(accept(),s,api,false,4500,l.log())==1&&w.accepted==1&&l.has("accept pressed"));}
    {World w;Lines l;Driver d;auto s=w.sampler();auto api=w.api();w.arriveWaiting(100);w.put(w.B+PressAccept+3,uint8_t(0x77));d.tick(s,api,false,2000,l.log());d.tick(s,api,false,5000,l.log());
     REQUIRE(d.command(accept(),s,api,false,5000,l.log())==-1&&w.accepted==0);}                      // another build
    // state answers one line, with the busy predicate.
    {World w;Lines l;Driver d;auto s=w.sampler();auto api=w.api();w.busyValue=1;Command st;
     REQUIRE(d.command(st,s,api,true,1000,l.log())==1&&l.v.size()==1&&l.has("busy=1")&&l.has("area=200"));}
}
// The Xbox app's build: its own table (no RequestAreaChange; the switch and the state set its steps call) and the area change
// event's load of the area manager (another register: any ModRM 00 reg 101 is a rip load, a ModRM with another mode is not).
void xboxBuild(){
    auto lay=[](mod::fakexbox::Image& img,int16_t modrm){
        img.put(pinTable("xbox"));
        for(const auto& g:globalLoads("xbox"))img.rip(g.at,3,7,g.global,{0x48,0x8b,modrm});
    };
    {auto img=std::make_unique<mod::fakexbox::Image>();lay(*img,0x1d);REQUIRE(pins(img->sampler).empty());}
    {auto img=std::make_unique<mod::fakexbox::Image>();lay(*img,0x9d);REQUIRE(!pins(img->sampler).empty());}   // [rbp+disp32]: no global
    {auto img=std::make_unique<mod::fakexbox::Image>();for(auto p:pinTable("")){p.builds.clear();img->put(p);}   // the pinned build's bytes
     for(const auto& g:globalLoads(""))img->rip(g.at,3,7,g.global,{0x48,0x8b,0x05});
     REQUIRE(!pins(img->sampler).empty());}
    REQUIRE(pinTable("xbox").size()==5&&pinTable("").size()==4&&pinTable("epic").size()==4);
    bool hasRequest=false;for(const auto& p:pinTable("xbox"))hasRequest=hasRequest||p.rva==RequestArea;REQUIRE(!hasRequest);
    {bool absent=false;for(const auto& p:pinTable(""))if(p.rva==RequestArea)absent=p.builds.size()==1&&p.builds[0].bytes.empty();REQUIRE(absent);}   // the pin says so itself
    REQUIRE(globalLoads("xbox")[0].at==RequestCallerLoad&&globalLoads("")[0].at==RequestArea+RequestAreaLoad);
}
// RequestAreaChange's steps (the Xbox app's build): the gate, the switch's arguments, the state set after a granted switch.
void steps(){
    struct Fake {World w;unsigned busyCalls=0,switches=0,sets=0;uint8_t grant=1;bool busy=false;uint64_t mgr=0,gs=0,bits=0;int a=0,b=0;uint16_t area=0;
        RequestOps ops(){RequestOps o;
            o.read=[this](uint64_t at,void* p,size_t n){return w.read(at,p,n);};
            o.busy=[this](uint64_t){++busyCalls;return busy;};
            o.switchArea=[this](uint64_t m,uint16_t ar,int32_t x,int32_t y){++switches;mgr=m;area=ar;a=x;b=y;return grant;};
            o.stateSet=[this](uint64_t g,uint64_t bt){++sets;gs=g;bits=bt;};
            return o;}
        int go(int area){return requestSteps(ops(),World::B+AreaMgrSlot,World::B+GameStateSlot,World::S,area);}};
    {Fake f;REQUIRE(f.go(100)==1&&f.switches==1&&f.mgr==World::M&&f.area==100&&f.a==-1&&f.b==-1&&f.sets==1&&f.gs==World::G&&f.bits==GsAreaChanging);}
    {Fake f;f.grant=0;REQUIRE(f.go(100)==0&&f.switches==1&&f.sets==0);}
    {Fake f;f.busy=true;REQUIRE(f.go(100)==0&&f.busyCalls==1&&f.switches==0);}
    {Fake f;REQUIRE(f.go(200)==0&&f.switches==0);}                                       // already there
    {Fake f;f.w.put<uint8_t>(World::M+MgrValid,0);REQUIRE(f.go(100)==0&&f.switches==0);}
    {Fake f;f.w.put<uint64_t>(World::B+AreaMgrSlot,0);REQUIRE(f.go(100)==0&&f.switches==0);}
    {Fake f;f.w.bytes.erase(World::B+AreaMgrSlot);REQUIRE(f.go(100)==-1);}
    {Fake f;f.w.put<uint64_t>(World::B+GameStateSlot,0);REQUIRE(f.go(100)==1&&f.sets==0);}
    {Fake f;REQUIRE(f.go(-1)==0&&f.go(MaxArea+1)==0&&f.switches==0);}
}
int main(){
    try{commands();reading();sections();gate();acceptRule();goes();manual();xboxBuild();steps();}
    catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}
    std::cout<<"areachange tests passed\n";return 0;
}
