// Game-free tests of the lab dev actions (devact.h) in fake memory laid out as build 13300582: the player entity, its life
// component and boots, the game state, the flow manager, the construction point manager and the pinned code, with a fake game
// that takes the faint, Game Over and boots calls and places Sam where a command file line says.
#include "devact.h"
#include "fakexbox.h"
#include <cmath>
#include <cstring>
#include <iostream>
#include <map>
#include <sstream>
#include <vector>
#include "../common/test_support.h"
using namespace mod::devact;
namespace ac=mod::areachange;
namespace game=mod::game;
struct Fake : testsup::Memory {
    static constexpr uint64_t B=0x140000000,G=0x200000,P=0x210000,ST=0x220000,FLOW=0x230000,SYS=0x240000,MGR=0x250000,LIST=0x260000,CP=0x270000,CFG=0x280000;
    // the game's side
    unsigned faintReqs=0,faintSpots=0,gameOvers=0,shoeCalls=0;int lastReason=-1;float lastRate=-1;Xf lastAt,lastWake;
    int spotResult=1;bool faintOk=true,gameOverOk=true,shoesOk=true,postOk=true;
    std::vector<std::string> posts;
    World world;
    mod::discovery::Sampler sampler(){mod::discovery::Sampler s([this](uint64_t a,void* p,size_t n){return read(a,p,n);},B);s.sections.push_back({B,0x8000000,true});return s;}
    void laySig(Group g){for(const auto& pin:pinTable(g))for(size_t i=0;i<pin.bytes.size();++i)put(B+pin.rva+i,uint8_t(pin.bytes[i]<0?0:pin.bytes[i]));}
    void rel(uint64_t at,uint8_t op0,uint8_t op1,uint8_t op2,uint64_t target,unsigned len,unsigned dispAt){
        // a rip-relative instruction: the opcode bytes then the displacement to `target` (RVAs)
        const uint8_t ops[3]={op0,op1,op2};for(unsigned i=0;i<dispAt;++i)put(B+at+i,ops[i]);
        put<int32_t>(B+at+dispAt,int32_t(int64_t(target)-int64_t(at+len)));}
    void operands(){
        rel(GameOverCmd+0x2e,0x48,0x8b,0x0d,FlowMgrSlot,7,3);rel(GameOverCmd+0x35,0xe8,0,0,GameOverReq,5,1);
        rel(FaintStatePlayer,0x48,0x8b,0x0d,PlayerSystemSlot,7,3);rel(FaintStateSpot,0xe8,0,0,FaintSpot,5,1);
        rel(FaintStateFlow,0x48,0x8b,0x0d,FlowMgrSlot,7,3);rel(FaintStateReq,0xe8,0,0,FaintReq,5,1);
    }
    void setSam(double x,double y,double z){double p[3]={x,y,z};for(int i=0;i<3;++i)put(P+game::Entity::Position+8*i,p[i]);}
    std::array<double,3> sam(){return {get<double>(P+game::Entity::Position),get<double>(P+game::Entity::Position+8),get<double>(P+game::Entity::Position+16)};}
    Fake(){
        for(Group g:{Group::Boots,Group::GameOver,Group::Faint,Group::Structure})laySig(g);
        operands();
        zero(G,0x20);zero(P,0x2000);zero(ST,0x500);zero(FLOW,0x10);zero(SYS,0x10);zero(CFG,0x300);
        // Sparse memory: only the manager's live list is read.
        zero(MGR+game::DSConstructionPointManager::ObjectCount,16);
        put(B+ac::GameStateSlot,G);put(B+FlowMgrSlot,FLOW);put(B+PlayerSystemSlot,SYS);put(B+CpMgrSlot,MGR);
        put<uint64_t>(P+EntityFlags,0);put(P+PlayerLife,ST);setSam(100,200,30);
        for(int i=0;i<9;++i)put<float>(P+game::Entity::Rotation+4*i,i%4==0?1.f:0.f);
        // boots: worn, life 100 of max 300 + spare 100
        put<uint64_t>(ST+BootsItem,0x1234);put<float>(ST+BootsLife,100);put<float>(ST+BootsMax,300);put<float>(ST+BootsSpare,100);
        world.lab=world.thread=world.settled=world.porterKnown=true;world.porter=P;
    }
    // One structure: id 590, type 0, at (500,600,40), rows identity, config box -2..2 x -2..2 x 0..3, front offset (0,3,0).
    void structure(bool config=true,float frontY=3){
        put<int32_t>(MGR+game::DSConstructionPointManager::ObjectCount,1);put(MGR+game::DSConstructionPointManager::Objects,LIST);put(LIST,CP);
        zero(CP,0x500);put<int32_t>(CP+CpId,590);put<uint8_t>(CP+CpType,0);
        double pos[3]={500,600,40};for(int i=0;i<3;++i)put(CP+CpXf+8*i,pos[i]);
        for(int i=0;i<9;++i)put<float>(CP+CpXf+0x18+4*i,i%4==0?1.f:0.f);
        if(!config)return;
        put(CP+CpConfig,CFG);float mn[3]={-2,-2,0},mx[3]={2,2,3},fr[3]={0,frontY,0};
        for(int i=0;i<3;++i){put(CFG+CfgBoxMin+4*i,mn[i]);put(CFG+CfgBoxMax+4*i,mx[i]);put(CFG+CfgFront+4*i,fr[i]);}
    }
    Api api(){Api a;
        a.faintSpot=[this](uint64_t,Xf* out){++faintSpots;if(spotResult==1){Xf x;x.pos[0]=-300;x.pos[1]=-400;x.pos[2]=10;*out=x;}return spotResult;};
        a.faintReq=[this](uint64_t,const Xf& at,const Xf& wake){++faintReqs;lastAt=at;lastWake=wake;return faintOk;};
        a.gameOver=[this](int r){++gameOvers;lastReason=r;return gameOverOk;};
        a.shoes=[this](uint64_t st,float rate){++shoeCalls;lastRate=rate;if(shoesOk)put<float>(st+BootsLife,rate*(get<float>(st+BootsMax)+get<float>(st+BootsSpare)));return shoesOk;};
        a.post=[this](const std::string& f,const std::string& l){posts.push_back(f+" "+l);return postOk;};
        return a;}
};
struct Lines{std::vector<std::string> v;Driver::Log log(){return [this](const std::string& l){v.push_back(l);};}
    bool has(const std::string& s)const{for(const auto& l:v)if(l.find(s)!=std::string::npos)return true;return false;}
    size_t count(const std::string& s)const{size_t n=0;for(const auto& l:v)if(l.find(s)!=std::string::npos)++n;return n;}};
Command C(const std::string& line){auto c=parse(line);if(!c)throw std::runtime_error("did not parse: "+line);return *c;}
void commands(){
    REQUIRE(parse("devact")&&parse("devact")->kind==Command::State&&parse("devact state"));
    auto c=parse("devact faint");REQUIRE(c&&c->kind==Command::Faint&&c->n==0);
    c=parse("devact faint 10 20");REQUIRE(c&&c->n==2&&c->v[0]==10&&c->v[1]==20);
    c=parse("devact faint -10.5 20 30");REQUIRE(c&&c->n==3&&c->v[0]==-10.5&&c->v[2]==30);
    c=parse("devact gameover");REQUIRE(c&&c->kind==Command::GameOver&&gameOverReason(*c)==13);
    c=parse("devact gameover 4");REQUIRE(c&&gameOverReason(*c)==4);
    c=parse("devact gameover 255");REQUIRE(c&&gameOverReason(*c)==255);
    c=parse("devact boots 50");REQUIRE(c&&c->kind==Command::Boots&&c->v[0]==50);
    c=parse("devact boots 0");REQUIRE(c);c=parse("devact boots 100");REQUIRE(c);
    c=parse("devact boots log");REQUIRE(c&&c->kind==Command::BootsLog);
    c=parse("devact goto 100 200");REQUIRE(c&&c->kind==Command::Goto&&c->n==2);
    c=parse("devact goto 100 200 50");REQUIRE(c&&c->n==3&&c->v[2]==50);
    c=parse("devact place 590");REQUIRE(c&&c->kind==Command::Place&&c->id==590);
    c=parse("devact stop");REQUIRE(c&&c->kind==Command::Stop);
    for(auto t:{"unitcensus","devactx state","devact fly","devact state now","devact faint 10","devact faint 1 2 3 4","devact faint a b","devact faint nan 1",
                "devact faint inf 1","devact gameover 0","devact gameover 256","devact gameover 1.5","devact gameover -1","devact gameover 1 2","devact boots","devact boots -1",
                "devact boots 101","devact boots nan","devact boots 1 2","devact goto 1","devact goto 1 2 3 4","devact goto 99999 0","devact goto 0 -60000","devact goto 0 0 20000",
                "devact goto x y","devact place","devact place -1","devact place x","devact place 1 2","devact place 1234567890","devact stop now"})REQUIRE(!parse(t));
}
void rules(){
    REQUIRE(bootsRate(0)&&*bootsRate(0)==0&&*bootsRate(100)==1.0f&&std::fabs(*bootsRate(50)-0.5f)<1e-6);
    REQUIRE(!bootsRate(-0.1)&&!bootsRate(100.1)&&!bootsRate(500)&&!bootsRate(std::nan("")));
    REQUIRE(gotoTargetOk(0,0,0)&&gotoTargetOk(49999,-49999,9999)&&!gotoTargetOk(50000,0,0)&&!gotoTargetOk(0,-50000,0)&&!gotoTargetOk(0,0,10000)&&!gotoTargetOk(std::nan(""),0,0));
    // goto: settles after standing still 1.5 s near the target at its height
    {GotoTrack t;t.x=100;t.y=200;t.z=50;t.t0=0;t.lastPlace=0;double p[3]={100,200,50};
     REQUIRE(gotoAdvance(t,true,p,0)==GotoStep::Wait&&gotoAdvance(t,true,p,1499)==GotoStep::Wait&&gotoAdvance(t,true,p,1500)==GotoStep::Settled);}
    {GotoTrack t;t.x=100;t.y=200;t.z=50;double p[3]={100,200,50};gotoAdvance(t,true,p,0);p[0]=101;
     REQUIRE(gotoAdvance(t,true,p,1000)==GotoStep::Wait&&gotoAdvance(t,true,p,2000)==GotoStep::Wait&&gotoAdvance(t,true,p,2500)==GotoStep::Settled);}      // moving restarts the window
    {GotoTrack t;t.x=100;t.y=200;t.z=50;double p[3]={100,200,50};gotoAdvance(t,false,p,0);REQUIRE(gotoAdvance(t,false,p,5000)==GotoStep::Wait);}             // not playable: never still
    {GotoTrack t;t.x=100;t.y=200;t.z=0;double p[3]={100,200,873};gotoAdvance(t,true,p,0);REQUIRE(gotoAdvance(t,true,p,1500)==GotoStep::Settled);}            // z 0: any height
    {GotoTrack t;t.x=100;t.y=200;t.z=50;double p[3]={100,200,60};gotoAdvance(t,true,p,0);REQUIRE(gotoAdvance(t,true,p,2000)==GotoStep::Wait);}               // 10 m too high
    {GotoTrack t;t.x=100;t.y=200;t.z=50;double p[3]={140,200,50};gotoAdvance(t,true,p,0);REQUIRE(gotoAdvance(t,true,p,2000)==GotoStep::Wait);}               // 40 m off
    // a fall through unloaded ground: placed again, at most 4 placements, one second apart
    {GotoTrack t;t.x=100;t.y=200;t.z=50;t.t0=0;t.lastPlace=0;double p[3]={100,200,40};
     REQUIRE(gotoFell(t,p)&&gotoAdvance(t,true,p,500)==GotoStep::Wait&&gotoAdvance(t,true,p,1000)==GotoStep::PlaceAgain&&t.placements==2);
     REQUIRE(gotoAdvance(t,true,p,1500)==GotoStep::Wait&&gotoAdvance(t,true,p,2000)==GotoStep::PlaceAgain&&gotoAdvance(t,true,p,3000)==GotoStep::PlaceAgain&&t.placements==4);
     REQUIRE(gotoAdvance(t,true,p,4000)==GotoStep::Wait&&gotoAdvance(t,true,p,25000)==GotoStep::Timeout);}
    {GotoTrack t;t.x=100;t.y=200;t.z=0;double p[3]={100,200,-500};REQUIRE(!gotoFell(t,p));}                                                                       // no height known
    {GotoTrack t;t.x=100;t.y=200;t.z=50;t.snap=true;double p[3]={100,200,25};REQUIRE(!gotoFell(t,p));p[2]=19;REQUIRE(gotoFell(t,p));}                       // a snap's slack
    // the fall watch: z samples falling faster than 6 m/s, a step of 50 m is a teleport
    {FallTrack f;REQUIRE(fallStep(f,100,0)==0&&fallStep(f,99,1000)==0&&fallStep(f,90,2000)>0&&fallDrop(f)>=9);
     const double ms=fallStep(f,80,3000);REQUIRE(ms>=1000&&watchStep(0,ms,fallDrop(f),3000)==Watch::Falling);}
    {FallTrack f;fallStep(f,100,0);REQUIRE(fallStep(f,20,1000)==0&&fallDrop(f)==0);}                                                                           // a teleport
    {FallTrack f;fallStep(f,100,0);fallStep(f,92,1000);REQUIRE(fallStep(f,92,1100)>0);REQUIRE(fallStep(f,92,1400)==0);}                                    // a hitch is kept, a stop ends it
    REQUIRE(!std::isnan(fallDrop(FallTrack{})));
    REQUIRE(watchStep(0,0,0,9999)==Watch::Watching&&watchStep(0,0,0,10000)==Watch::Done&&watchStep(0,500,0,20000)==Watch::Watching&&watchStep(0,1000,7.9,1000)==Watch::Watching&&
            watchStep(0,1000,8,1000)==Watch::Falling);
    // the landing plan
    {const double centre[3]={500,600,40},stand[3]={500,603,40};const float rows[9]={1,0,0,0,1,0,0,0,1};
     auto p=planLanding(centre,rows,true,stand,3.2);
     REQUIRE(p.n==6&&std::string(p.c[0].rule)=="front access"&&p.c[0].pos[1]==603&&!p.c[0].snap);
     REQUIRE(p.c[1].pos[0]==500&&std::fabs(p.c[1].pos[1]-603.2)<1e-9&&p.c[1].pos[2]==40);                  // +forward
     REQUIRE(std::fabs(p.c[2].pos[1]-596.8)<1e-9);                                                         // -forward
     REQUIRE(std::fabs(p.c[3].pos[0]-503.2)<1e-9&&std::fabs(p.c[4].pos[0]-496.8)<1e-9);                    // +/-right
     REQUIRE(p.c[5].snap&&std::fabs(p.c[5].pos[1]-606.4)<1e-9);                                            // twice the radius
     p=planLanding(centre,rows,false,stand,3.2);REQUIRE(p.n==5&&std::string(p.c[0].rule)=="ring +forward"&&p.c[4].snap);
     const float tilt[9]={0,0,0,0,0,1,0,0,1};p=planLanding(centre,rows,false,stand,1);                       // sane
     const float bad[9]={0,0,0,0,0,0,0,0,0};p=planLanding(centre,bad,false,stand,2);REQUIRE(p.n==5&&std::fabs(p.c[0].pos[1]-602)<1e-9);(void)tilt;}     // flat rows: north
    {const double p[3]={0,0,0};const float r[9]={1,0,0,0,1,0,0,0,1},o[3]={1,2,3};double out[3];frontAccess(p,r,o,out);REQUIRE(out[0]==1&&out[1]==2&&out[2]==3);
     const float r2[9]={0,1,0,-1,0,0,0,0,1};frontAccess(p,r2,o,out);REQUIRE(out[0]==-2&&out[1]==1&&out[2]==3);}
    {const double pl[3]={0,0,0};double s[3]={0,3,0};REQUIRE(standPointOk(pl,s));s[1]=0.5;REQUIRE(!standPointOk(pl,s));s[1]=12.5;REQUIRE(!standPointOk(pl,s));
     s[1]=3;s[2]=4.5;REQUIRE(!standPointOk(pl,s));s[2]=-4.5;REQUIRE(!standPointOk(pl,s));s[2]=std::nan("");REQUIRE(!standPointOk(pl,s));}
    {float mn[3]={-2,-2,0},mx[3]={2,2,3};REQUIRE(boxUsable(mn,mx)&&std::fabs(ringRadius(0,true,mn,mx)-3.2)<1e-6);
     mx[2]=0.01f;REQUIRE(!boxUsable(mn,mx));mx[2]=60;REQUIRE(!boxUsable(mn,mx));mx[2]=3;mn[0]=float(std::nan(""));REQUIRE(!boxUsable(mn,mx));
     REQUIRE(std::fabs(ringRadius(5,false,mn,mx)-2.7)<1e-9&&std::fabs(ringRadius(20,false,mn,mx)-2.7)<1e-9&&std::fabs(ringRadius(0,false,mn,mx)-5.2)<1e-9);
     const float big[3]={-30,-30,0},bigx[3]={30,30,3};REQUIRE(std::fabs(ringRadius(0,true,big,bigx)-5.2)<1e-9);}                                       // a half-size over 15 m is not believed
    {const double pos[3]={500,600,40};const float r[9]={1,0,0,0,1,0,0,0,1},mn[3]={-2,-2,0},mx[3]={2,2,3};double local[3];
     double sam[3]={500,600,40};REQUIRE(insideBox(sam,pos,r,mn,mx,local)&&std::fabs(local[2]-0.9)<1e-9);
     sam[0]=502.5;REQUIRE(!insideBox(sam,pos,r,mn,mx,local));sam[0]=501.95;REQUIRE(!insideBox(sam,pos,r,mn,mx,local));sam[0]=501.85;REQUIRE(insideBox(sam,pos,r,mn,mx,local));   // shrunk by 0.1
     sam[0]=500;sam[2]=45;REQUIRE(!insideBox(sam,pos,r,mn,mx,local));}
    REQUIRE(landAfterSettle(false,1,6)==LandStep::Stay&&landAfterSettle(true,1,6)==LandStep::Next&&landAfterSettle(true,6,6)==LandStep::GiveUp);
    REQUIRE(landAfterFall(2,false,1,6)==LandStep::Stay&&landAfterFall(3,false,1,6)==LandStep::Next&&landAfterFall(3,false,6,6)==LandStep::Stay&&
            landAfterFall(2,true,1,6)==LandStep::Next&&landAfterFall(2,true,6,6)==LandStep::GiveUp);
}
void reading(){
    {Fake f;auto s=f.sampler();auto v=read(s,f.world);
     REQUIRE(v.flowThere&&v.systemThere&&v.gsRead&&v.flagsRead&&v.xfRead&&v.status==Fake::ST&&v.boots.read&&v.boots.worn&&v.boots.life==100&&v.boots.max==300&&v.boots.spare==100);
     REQUIRE(v.xf.pos[0]==100&&v.xf.pos[1]==200&&v.xf.pos[2]==30&&v.xf.rot[0]==1&&refusal(v).empty());
     const auto t=stateLine(v,"x=1");REQUIRE(t.find("gate=ok")!=std::string::npos&&t.find("at=100.0,200.0,30.0")!=std::string::npos&&t.find("worn life=100.0 max=300.0 spare=100.0")!=std::string::npos&&t.find("x=1")!=std::string::npos);}
    {Fake f;f.put<uint64_t>(Fake::ST+BootsItem,0);auto s=f.sampler();auto v=read(s,f.world);REQUIRE(v.boots.read&&!v.boots.worn&&stateLine(v,"").find("boots=none")!=std::string::npos);}
    {Fake f;f.world.porterKnown=false;auto s=f.sampler();auto v=read(s,f.world);REQUIRE(!v.xfRead&&!refusal(v).empty()&&stateLine(v,"").find("porter=0x")!=std::string::npos);}
    // the gate
    auto refused=[](const std::function<void(Fake&)>& set){Fake f;set(f);auto s=f.sampler();return !refusal(read(s,f.world)).empty();};
    REQUIRE(refused([](Fake& f){f.world.lab=false;}));REQUIRE(refused([](Fake& f){f.world.thread=false;}));REQUIRE(refused([](Fake& f){f.world.settled=false;}));
    REQUIRE(refused([](Fake& f){f.world.porter=0;}));REQUIRE(refused([](Fake& f){f.put<uint64_t>(Fake::P+EntityFlags,Asleep);}));
    for(uint64_t bit:{ac::GsCutscene,ac::GsMovie,ac::GsLoading,ac::GsAreaChanging,ac::GsSetup,ac::GsSystemPause,ac::GsWaitCloseLoadingScreen})
        REQUIRE(refused([bit](Fake& f){f.put<uint64_t>(Fake::G+ac::GsCurrent,bit);}));
    REQUIRE(refused([](Fake& f){f.put<uint64_t>(Fake::G+ac::GsRequested,ac::GsLoading);}));                    // the requested word counts too
    REQUIRE(refused([](Fake& f){f.put(f.B+ac::GameStateSlot,uint64_t(0));}));
    // a structure by id
    {Fake f;f.structure();auto s=f.sampler();auto c=findStructure(s,590);
     REQUIRE(c.found&&c.id==590&&c.type==0&&c.pos[0]==500&&c.pos[1]==600&&c.cfg&&c.front[1]==3&&c.mn[0]==-2&&c.mx[2]==3&&c.rot[4]==1);
     REQUIRE(!findStructure(s,591).found);}
    {Fake f;f.structure(false);auto s=f.sampler();auto c=findStructure(s,590);REQUIRE(c.found&&!c.cfg);}
    {Fake f;auto s=f.sampler();REQUIRE(!findStructure(s,590).found);}                                          // an empty list
    {Fake f;f.structure();f.put<int32_t>(Fake::MGR+game::DSConstructionPointManager::ObjectCount,100000);auto s=f.sampler();REQUIRE(!findStructure(s,590).found);}
}
void pinning(){
    for(Group g:{Group::Boots,Group::GameOver,Group::Faint,Group::Structure}){
        {Fake f;auto s=f.sampler();REQUIRE(pins(s,g).empty());}
        for(const auto& pin:pinTable(g)){
            size_t k=0;while(k<pin.bytes.size()&&pin.bytes[k]<0)++k;
            Fake f;f.put(f.B+pin.rva+k,uint8_t(pin.bytes[k]^0x55));auto s=f.sampler();REQUIRE(!pins(s,g).empty());
        }
        {Fake f;auto s=f.sampler();s.sections.clear();REQUIRE(!pins(s,g).empty());}
    }
    for(uint64_t at:{GameOverCmd+0x2e,GameOverCmd+0x35}){Fake f;f.put<int32_t>(f.B+at+(at==GameOverCmd+0x2e?3:1),0x1234);auto s=f.sampler();REQUIRE(!pins(s,Group::GameOver).empty()&&pins(s,Group::Faint).empty());}
    for(uint64_t at:{FaintStatePlayer,FaintStateSpot,FaintStateFlow,FaintStateReq}){Fake f;f.put<int32_t>(f.B+at+((at==FaintStateSpot||at==FaintStateReq)?1:3),0x1234);auto s=f.sampler();REQUIRE(!pins(s,Group::Faint).empty()&&pins(s,Group::GameOver).empty());}
}
void xboxPins(){
    // The GameOver call moved up by seven bytes. Both manager loads moved into the requests.
    mod::fakexbox::Image x({{GameOverCmd+GameOverFlowLoad,0x39dcadb,7},
                            {GameOverCmd+GameOverCall,GameOverCmd+mod::fakexbox::Shift+0x2e,5},
                            {FaintStateFlow,FaintReq+mod::fakexbox::Shift+0x34,7}});
    for(Group g:{Group::Boots,Group::GameOver,Group::Faint,Group::Structure})x.put(pinTable(g));
    x.rip(ShoesExport,1,5,ShoesByRate);
    x.rip(ShoesByRate,3,7,game::PlayerManager::Slot);
    x.ripAt(0x27418eb,0x1b,1,5,0x2741720);
    x.rip(GameOverCmd+GameOverFlowLoad,3,7,FlowMgrSlot);
    x.rip(GameOverCmd+GameOverCall,1,5,GameOverReq);
    x.rip(FaintStatePlayer,3,7,PlayerSystemSlot,{0x48,0x8b,0x0d});
    x.rip(FaintStateSpot,1,5,FaintSpot);
    x.rip(FaintStateFlow,3,7,FlowMgrSlot);
    x.rip(FaintStateReq,1,5,FaintReq);
    for(Group g:{Group::Boots,Group::GameOver,Group::Faint,Group::Structure}){
        REQUIRE(pins(x.sampler,g).empty());
        for(const auto& p:pinTable(g)){
            auto& b=x.mem[x.build(p.rva)];b^=1;REQUIRE(!pins(x.sampler,g).empty());b^=1;
        }
    }
    auto corrupt=[&](Group g,uint64_t site,unsigned offset){
        auto& b=x.mem[x.build(site)+offset];b^=1;REQUIRE(!pins(x.sampler,g).empty());b^=1;};
    corrupt(Group::Boots,ShoesExport,1);corrupt(Group::Boots,ShoesByRate,3);corrupt(Group::Boots,0x27418eb,0x1c);
    corrupt(Group::GameOver,GameOverCmd+GameOverFlowLoad,3);corrupt(Group::GameOver,GameOverCmd+GameOverCall,1);
    corrupt(Group::Faint,FaintStateFlow,3);corrupt(Group::Faint,FaintStateReq,1);
#ifndef _WIN32
    Fake f;Lines l;Driver d;auto api=f.api();uint64_t target=0;float amount=0;
    api.shoes=[&](uint64_t component,float life){target=component;amount=life;return true;};
    x.value(ac::GameStateSlot,Fake::G);
    mod::discovery::Sampler s([&](uint64_t at,void* out,size_t n){
        return at<x.at_?f.read(at,out,n):x.sampler.read(at,out,n);},x.sampler.base);
    s.sections=x.sampler.sections;
    REQUIRE(d.command(C("devact boots 75"),s,f.world,api,1000,l.log())==1);
    REQUIRE(target==Fake::ST+0x320&&amount==300.f);
#endif
}
void actions(){
    // faint: the game's wake point, the call arguments, once per 30 s
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();
     REQUIRE(d.command(C("devact faint"),s,f.world,api,1000,l.log())==1&&f.faintReqs==1&&f.lastAt.pos[0]==100&&f.lastWake.pos[0]==-300&&f.lastWake.pos[1]==-400&&l.has("the game's wake point"));
     REQUIRE(d.command(C("devact faint"),s,f.world,api,30999,l.log())==-1&&f.faintReqs==1&&l.has("once per 30 s"));
     REQUIRE(d.command(C("devact faint 5 6"),s,f.world,api,31000,l.log())==1&&f.faintReqs==2&&f.lastWake.pos[0]==5&&f.lastWake.pos[1]==6&&f.lastWake.pos[2]==30&&l.has("explicit point"));
     REQUIRE(d.command(C("devact faint 5 6 77"),s,f.world,api,62000,l.log())==1&&f.lastWake.pos[2]==77&&d.faints==3);}
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();f.spotResult=0;                                // no wake point here and none given
     REQUIRE(d.command(C("devact faint"),s,f.world,api,1000,l.log())==-1&&f.faintReqs==0&&l.has("no valid wake point"));
     REQUIRE(d.command(C("devact faint 5 6"),s,f.world,api,2000,l.log())==1&&f.faintReqs==1);}
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();f.spotResult=-1;REQUIRE(d.command(C("devact faint"),s,f.world,api,1000,l.log())==-1&&f.faintReqs==0&&l.has("faint is off"));
     f.spotResult=1;REQUIRE(d.command(C("devact faint"),s,f.world,api,99000,l.log())==-1&&f.faintReqs==0&&l.has("off for this run"));}                  // off stays off
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();f.faintOk=false;REQUIRE(d.command(C("devact faint"),s,f.world,api,1000,l.log())==-1&&l.has("Faint request faulted"));
     f.faintOk=true;REQUIRE(d.command(C("devact faint"),s,f.world,api,99000,l.log())==-1&&f.faintReqs==1);}
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();f.put(f.B+FaintReq+3,uint8_t(0x77));                                                       // another build: no call
     REQUIRE(d.command(C("devact faint"),s,f.world,api,1000,l.log())==-1&&f.faintSpots==0&&f.faintReqs==0&&l.has("differs from the pinned build"));}
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();f.put(f.B+Fake::FLOW,uint8_t(0));f.put(f.B+FlowMgrSlot,uint64_t(0));
     REQUIRE(d.command(C("devact faint"),s,f.world,api,1000,l.log())==-1&&f.faintReqs==0&&l.has("flow manager"));
     REQUIRE(d.command(C("devact gameover"),s,f.world,api,1000,l.log())==-1&&f.gameOvers==0&&l.has("flow manager"));}
    // every action refuses when the gate does, and calls nothing
    for(const char* verb:{"devact faint","devact gameover","devact boots 50","devact goto 1 2","devact place 590"}){
        Fake f;f.structure();Lines l;Driver d;auto s=f.sampler();auto api=f.api();f.world.settled=false;
        REQUIRE(d.command(C(verb),s,f.world,api,1000,l.log())==-1&&f.faintReqs==0&&f.gameOvers==0&&f.shoeCalls==0&&f.posts.empty()&&!d.running()&&l.has("refused: the world is not settled"));
    }
    // game over: reason, once per 20 s
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();
     REQUIRE(d.command(C("devact gameover"),s,f.world,api,1000,l.log())==1&&f.gameOvers==1&&f.lastReason==13&&l.has("reason 13"));
     REQUIRE(d.command(C("devact gameover 4"),s,f.world,api,20999,l.log())==-1&&f.gameOvers==1&&l.has("once per 20 s"));
     REQUIRE(d.command(C("devact gameover 4"),s,f.world,api,21000,l.log())==1&&f.lastReason==4);}
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();f.gameOverOk=false;REQUIRE(d.command(C("devact gameover"),s,f.world,api,1000,l.log())==-1&&l.has("game over is off"));
     f.gameOverOk=true;REQUIRE(d.command(C("devact gameover"),s,f.world,api,99000,l.log())==-1&&f.gameOvers==1);}
    // boots: the game's setter with the rate; none worn refuses; a fault switches it off
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();
     REQUIRE(d.command(C("devact boots 50"),s,f.world,api,1000,l.log())==1&&f.shoeCalls==1&&f.lastRate==0.5f&&l.has("life 100.0 -> 200.0 of 300.0"));
     REQUIRE(d.command(C("devact boots 0"),s,f.world,api,1100,l.log())==1&&f.lastRate==0.0f&&f.get<float>(Fake::ST+BootsLife)==0);
     REQUIRE(d.command(C("devact boots log"),s,f.world,api,1200,l.log())==1&&l.has("worn life=0.0 max=300.0")&&f.shoeCalls==2);}
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();f.put<uint64_t>(Fake::ST+BootsItem,0);
     REQUIRE(d.command(C("devact boots 50"),s,f.world,api,1000,l.log())==-1&&f.shoeCalls==0&&l.has("no boots worn"));
     REQUIRE(d.command(C("devact boots log"),s,f.world,api,1000,l.log())==1&&l.has("none worn"));}
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();f.shoesOk=false;REQUIRE(d.command(C("devact boots 50"),s,f.world,api,1000,l.log())==-1&&l.has("boots are off"));
     f.shoesOk=true;REQUIRE(d.command(C("devact boots 50"),s,f.world,api,2000,l.log())==-1&&f.shoeCalls==1);}
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();f.put(f.B+ShoesByRate+4,uint8_t(0x11));REQUIRE(d.command(C("devact boots 50"),s,f.world,api,1000,l.log())==-1&&f.shoeCalls==0);}
    // state names every count
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();d.command(C("devact gameover"),s,f.world,api,1000,l.log());
     REQUIRE(d.command(C("devact"),s,f.world,api,1100,l.log())==1&&l.has("gameovers=1")&&l.has("running=none")&&l.has("boots=worn"));}
}
// A fake Sam for the goto and place runs: a command file line puts him down; `ground` is the height the ground has, `loadedAt` the
// time its streaming is done (before that he falls to `fallTo`).
struct Walker {
    Fake& f;double ground=40,fallTo=-100;uint64_t loadedAt=0,now=0;bool fallForever=false;
    explicit Walker(Fake& f):f(f){}
    void sync(uint64_t from){
        for(size_t i=from;i<f.posts.size();++i){
            std::istringstream in(f.posts[i]);std::string file,verb;double x=0,y=0,z=0,h=0;in>>file>>verb>>x>>y>>z>>h;
            const bool streamed=now>=loadedAt;
            f.setSam(x,y,verb=="goto"&&z==0?(streamed?ground:fallTo):verb=="goto"?(streamed?ground:fallTo):z);
        }
    }
};
void gotos(){
    // a goto that lands, then the quiet watch: Sam stands 10 s and it is done
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();Walker w(f);f.setSam(0,0,10);
     REQUIRE(d.command(C("devact goto 100 200 40"),s,f.world,api,1000,l.log())==1&&d.running()&&f.posts.size()==1&&f.posts[0]=="puppet.ride goto 100.00 200.00 40.00");
     REQUIRE(d.command(C("devact goto 1 2"),s,f.world,api,1100,l.log())==-1&&f.posts.size()==1&&l.has("a goto or place is running"));
     w.sync(0);
     {for(uint64_t t=1100;t<=2500;t+=100)d.tick(s,f.world,api,t,l.log());}REQUIRE(d.running()&&!l.has("settled"));
     d.tick(s,f.world,api,2600,l.log());REQUIRE(l.has("goto settled at 100.0,200.0,40.0"));
     {for(uint64_t t=2700;t<12600;t+=100)d.tick(s,f.world,api,t,l.log());}REQUIRE(d.running());
     d.tick(s,f.world,api,12600,l.log());REQUIRE(!d.running()&&l.has("goto settled: Sam stood at"));REQUIRE(f.posts.size()==1);}
    // a ground goto (no z): the game's snap, any height
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();Walker w(f);w.ground=273;
     d.command(C("devact goto 100 200"),s,f.world,api,1000,l.log());REQUIRE(f.posts[0]=="puppet.ride goto 100.00 200.00 0.00");w.sync(0);
     {for(uint64_t t=1100;t<=2700;t+=100)d.tick(s,f.world,api,t,l.log());}REQUIRE(l.has("goto settled at 100.0,200.0,273.0"));}
    // the ground is not streamed in: Sam falls through, is placed again once the ground is there
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();Walker w(f);w.loadedAt=2600;
     d.command(C("devact goto 100 200 40"),s,f.world,api,1000,l.log());w.now=1000;w.sync(0);
     size_t seen=1;
     for(uint64_t t=1100;t<9000;t+=100){w.now=t;d.tick(s,f.world,api,t,l.log());w.sync(seen);seen=f.posts.size();}
     REQUIRE(l.has("fell through unloaded ground")&&f.posts.size()>=2&&l.has("goto settled at 100.0,200.0,40.0"));}
    // the ground never comes: four placements, then it times out and Sam is put back where he started
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();Walker w(f);w.loadedAt=1u<<30;f.setSam(7,8,9);
     d.command(C("devact goto 100 200 40"),s,f.world,api,1000,l.log());w.now=1000;w.sync(0);size_t seen=1;
     for(uint64_t t=1100;t<=26100&&d.running();t+=100){w.now=t;d.tick(s,f.world,api,t,l.log());w.sync(seen);seen=f.posts.size();}
     REQUIRE(!d.running()&&l.has("goto FAILED: not settled within 25 s")&&l.has("put back where he started")&&f.posts.back()=="puppet.ride place 7.00 8.00 9.00 0"&&d.refusals==1);}
    // Sam falls after it settled: put back at his start
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();Walker w(f);f.setSam(7,8,9);
     d.command(C("devact goto 100 200 40"),s,f.world,api,1000,l.log());w.sync(0);
     uint64_t t=1100;for(;t<2700;t+=100)d.tick(s,f.world,api,t,l.log());REQUIRE(l.has("settled at"));
     double z=40;for(;t<6000&&d.running();t+=100){z-=1.5;f.setSam(100,200,z);d.tick(s,f.world,api,t,l.log());}                     // 15 m/s
     REQUIRE(!d.running()&&l.has("goto FAILED: Sam is falling")&&f.posts.back()=="puppet.ride place 7.00 8.00 9.00 0");}
    // stop forgets the run
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();d.command(C("devact goto 100 200 40"),s,f.world,api,1000,l.log());
     REQUIRE(d.command(C("devact stop"),s,f.world,api,1100,l.log())==1&&!d.running()&&l.has("forgotten")&&d.command(C("devact stop"),s,f.world,api,1200,l.log())==1&&l.has("nothing running"));
     const size_t n=f.posts.size();d.tick(s,f.world,api,5000,l.log());REQUIRE(f.posts.size()==n);}
    // a refused command file (queue full) is said
    {Fake f;Lines l;Driver d;auto s=f.sampler();auto api=f.api();f.postOk=false;d.command(C("devact goto 100 200 40"),s,f.world,api,1000,l.log());REQUIRE(l.has("command file refused"));}
}
void places(){
    // the structure's stand point is clear of its box: the first candidate stays, then the quiet watch
    {Fake f;f.structure();Lines l;Driver d;auto s=f.sampler();auto api=f.api();Walker w(f);w.ground=40;
     REQUIRE(d.command(C("devact place 590"),s,f.world,api,1000,l.log())==1&&l.has("front access stand point")&&l.has("box usable")&&l.has("6 candidates")&&f.posts[0]=="puppet.ride goto 500.00 603.00 40.00");
     w.sync(0);for(uint64_t t=1100;t<2700;t+=100)d.tick(s,f.world,api,t,l.log());
     REQUIRE(l.has("place settled at 500.0,603.0,40.0")&&!l.has("collision box")&&f.posts.size()==1);}
    // a missing structure
    {Fake f;f.structure();Lines l;Driver d;auto s=f.sampler();auto api=f.api();REQUIRE(d.command(C("devact place 7"),s,f.world,api,1000,l.log())==-1&&f.posts.empty()&&l.has("no structure"));}
    // a landing inside the box (a stand point offset of 0 puts Sam in the box): the next candidate, the ring beside it
    {Fake f;f.structure(true,0);Lines l;Driver d;auto s=f.sampler();auto api=f.api();Walker w(f);w.ground=40;
     REQUIRE(d.command(C("devact place 590"),s,f.world,api,1000,l.log())==1&&l.has("no usable stand point")&&l.has("5 candidates")&&f.posts[0]=="puppet.ride goto 500.00 603.20 40.00");}
    {Fake f;f.structure();Lines l;Driver d;auto s=f.sampler();auto api=f.api();Walker w(f);w.ground=40;f.put(Fake::CFG+CfgFront+4,float(0.9));   // a stand point 0.9 m off: inside the box
     d.command(C("devact place 590"),s,f.world,api,1000,l.log());w.sync(0);size_t seen=1;
     for(uint64_t t=1100;t<2700;t+=100){d.tick(s,f.world,api,t,l.log());w.sync(seen);seen=f.posts.size();}
     REQUIRE(l.has("settled inside the structure's collision box")&&f.posts.size()==2&&f.posts[1]=="puppet.ride goto 500.00 603.20 40.00"&&l.has("candidate 2/6: ring +forward"));}
    // every candidate lands in a box: given up, Sam back at his start
    {Fake f;f.structure();Lines l;Driver d;auto s=f.sampler();auto api=f.api();Walker w(f);f.setSam(7,8,9);
     for(int i=0;i<3;++i)f.put(Fake::CFG+CfgBoxMin+4*i,float(-1000));
     for(int i=0;i<3;++i)f.put(Fake::CFG+CfgBoxMax+4*i,float(1000));                                                                      // an unusable box (100 m): ignored, settles
     d.command(C("devact place 590"),s,f.world,api,1000,l.log());REQUIRE(l.has("box unusable"));}
    {Fake f;f.structure();for(int i=0;i<3;++i){f.put(Fake::CFG+CfgBoxMin+4*i,float(-20));f.put(Fake::CFG+CfgBoxMax+4*i,float(20));}f.put(Fake::CP+CpXf+16,double(0));
     Lines l;Driver d;auto s=f.sampler();auto api=f.api();Walker w(f);w.ground=0;f.setSam(7,8,9);
     // a 40 m box around the origin, the structure's z 0: every candidate (ground 0, Sam's middle 0.9 up) is inside it
     f.put(Fake::CP+CpXf,double(500));
     d.command(C("devact place 590"),s,f.world,api,1000,l.log());size_t seen=0;uint64_t t=1000;
     for(;t<20000&&d.running();t+=100){w.sync(seen);seen=f.posts.size();d.tick(s,f.world,api,t,l.log());}
     REQUIRE(!d.running()&&l.has("every candidate landed inside the structure's collision box")&&l.has("put back where he started")&&f.posts.back()=="puppet.ride place 7.00 8.00 9.00 0");}
    // the pins of the structure group
    {Fake f;f.structure();Lines l;Driver d;auto s=f.sampler();auto api=f.api();f.put(f.B+pinTable(Group::Structure)[0].rva+2,uint8_t(0x77));
     REQUIRE(d.command(C("devact place 590"),s,f.world,api,1000,l.log())==-1&&f.posts.empty()&&l.has("differs from the pinned build"));}
}
int main(){
    try{commands();rules();reading();pinning();xboxPins();actions();gotos();places();}
    catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}
    std::cout<<"devact tests passed\n";return failures?1:0;
}
