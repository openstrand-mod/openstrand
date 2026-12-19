#include "devact.h"
#include "codepins.h"
#include "buildsel.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
namespace mod::devact {
namespace {
std::string num(long long n){return std::to_string(n);}
std::string fix(double v,int digits=1){char b[40];std::snprintf(b,sizeof b,"%.*f",digits,v);return b;}
std::string hex(uint64_t n){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(n));return b;}
bool finite(double v){return v==v&&v-v==0;}
bool q(const discovery::Sampler& s,uint64_t at,uint64_t& out){return at&&at<0x800000000000ULL&&s.read(at,&out,8);}
bool number(const std::string& t,double& v){
    if(t.empty())return false;
    char* end=nullptr;v=std::strtod(t.c_str(),&end);
    return end&&*end==0&&finite(v);
}

// A rip-relative instruction at rva: the target of its 32-bit displacement at +dispAt, the instruction `len` bytes long.
uint64_t ripTarget(const discovery::Sampler& s,uint64_t rva,unsigned dispAt,unsigned len){
    // decoded where the instruction is in the running build (codepins.h target): a mapped build moves the displacement
    const uint64_t t=codepins::target(s,rva,dispAt,len);return image::unmapped(t)?0:t;
}
}
std::optional<Command> parse(const std::string& line){
    std::istringstream in(line);std::string verb,sub;
    if(!(in>>verb)||verb!="devact")return std::nullopt;
    Command c;
    if(!(in>>sub)||sub=="state"){std::string x;if(in>>x)return std::nullopt;return c;}
    std::vector<std::string> a;for(std::string t;in>>t;)a.push_back(t);
    auto numbers=[&](size_t lo,size_t hi){
        if(a.size()<lo||a.size()>hi)return false;
        for(size_t i=0;i<a.size();++i)if(!number(a[i],c.v[i]))return false;
        c.n=int(a.size());return true;};
    if(sub=="stop"){if(!a.empty())return std::nullopt;c.kind=Command::Stop;return c;}
    if(sub=="faint"){c.kind=Command::Faint;if(a.size()==1)return std::nullopt;return numbers(0,3)?std::optional<Command>(c):std::nullopt;}
    if(sub=="gameover"){
        c.kind=Command::GameOver;if(!numbers(0,1))return std::nullopt;
#ifndef MUTANT_DEVACT_REASON
        if(c.n&&(c.v[0]<1||c.v[0]>255||c.v[0]!=std::floor(c.v[0])))return std::nullopt;
#endif
        return c;}
    if(sub=="boots"){
        if(a.size()==1&&a[0]=="log"){c.kind=Command::BootsLog;return c;}
        c.kind=Command::Boots;if(!numbers(1,1)||!bootsRate(c.v[0]))return std::nullopt;return c;}
    if(sub=="goto"){
        c.kind=Command::Goto;if(!numbers(2,3))return std::nullopt;
        if(!gotoTargetOk(c.v[0],c.v[1],c.n>2?c.v[2]:0))return std::nullopt;
        return c;}
    if(sub=="place"){
        if(a.size()!=1||a[0].size()>9||a[0].find_first_not_of("0123456789")!=std::string::npos)return std::nullopt;
        c.kind=Command::Place;c.id=std::stoi(a[0]);return c;}
    return std::nullopt;
}
std::optional<float> bootsRate(double percent){
#ifndef MUTANT_DEVACT_PERCENT
    if(!(percent>=0&&percent<=100))return std::nullopt;
#else
    if(!(percent>=0))return std::nullopt;
#endif
    return float(percent/100.0);
}
int gameOverReason(const Command& c){return c.n&&c.v[0]>=1&&c.v[0]<=255?int(c.v[0]):13;}
bool gotoTargetOk(double x,double y,double z){
#ifndef MUTANT_DEVACT_TARGET
    return finite(x)&&finite(y)&&finite(z)&&x>-50000&&x<50000&&y>-50000&&y<50000&&z>-10000&&z<10000;
#else
    return finite(x)&&finite(y)&&finite(z);
#endif
}
bool gotoFell(const GotoTrack& t,const double (&pos)[3]){
    return t.z!=0&&pos[2]<t.z-(t.snap?GotoSnapSlackM:GotoFallM);
}
GotoStep gotoAdvance(GotoTrack& t,bool playable,const double (&pos)[3],double nowMs){
    const double dx=pos[0]-t.x,dy=pos[1]-t.y;
    const bool closeXy=dx*dx+dy*dy<=GotoNearM*GotoNearM;
    const bool ground=t.z==0;
    const bool fell=gotoFell(t,pos);
#ifndef MUTANT_DEVACT_PLACE_AGAIN
    if(closeXy&&fell&&t.placements<GotoMaxPlacements&&nowMs-t.lastPlace>=GotoRetryMs){
        ++t.placements;t.lastPlace=nowMs;t.stillSince=-1;return GotoStep::PlaceAgain;}
#endif
    const double high=t.snap?GotoSnapSlackM:GotoHighM;
    const bool at=closeXy&&(ground||(pos[2]-t.z<=high&&t.z-pos[2]<=high));
    const double mx=pos[0]-t.ref[0],my=pos[1]-t.ref[1],mz=pos[2]-t.ref[2];
    const bool moved=mx*mx+my*my+mz*mz>GotoStillM*GotoStillM;
    if(!playable||!at)t.stillSince=-1;
    else if(t.stillSince<0||moved){t.stillSince=nowMs;t.ref[0]=pos[0];t.ref[1]=pos[1];t.ref[2]=pos[2];}
#ifndef MUTANT_DEVACT_STILL
    else if(nowMs-t.stillSince>=GotoStillMs)return GotoStep::Settled;
#else
    else return GotoStep::Settled;
#endif
    return nowMs-t.t0>=GotoTimeoutMs?GotoStep::Timeout:GotoStep::Wait;
}
double fallStep(FallTrack& t,double z,double nowMs){
    if(!finite(z)||!finite(nowMs)){t=FallTrack{};return 0;}
    if(!t.have){t.have=true;t.z=z;t.ms=nowMs;return 0;}
    if(nowMs<=t.ms)return t.since>=0?nowMs-t.since:0;
    const double dt=nowMs-t.ms,down=t.z-z;
    t.z=z;t.ms=nowMs;
#ifndef MUTANT_DEVACT_JUMP
    if(std::fabs(down)>FallJumpM){t.since=-1;t.lastDesc=-1;return 0;}
#endif
    if(down*1000.0/dt>=FallSpeedMps){
        if(t.since<0){t.since=nowMs-dt;t.z0=z+down;}
        t.lastDesc=nowMs;
    }else if(t.since>=0&&nowMs-t.lastDesc>FallGapMs){t.since=-1;t.lastDesc=-1;}
    return t.since>=0?nowMs-t.since:0;
}
double fallDrop(const FallTrack& t){return t.since>=0?t.z0-t.z:0;}
Watch watchStep(double settledMs,double fallMs,double dropM,double nowMs){
#ifndef MUTANT_DEVACT_WATCH_DROP
    if(fallMs>=WatchFallMs&&dropM>=WatchDropM)return Watch::Falling;
#else
    if(fallMs>=WatchFallMs)return Watch::Falling;
#endif
    return nowMs-settledMs>=WatchMs&&fallMs<=0?Watch::Done:Watch::Watching;
}
void frontAccess(const double (&p)[3],const float (&r)[9],const float (&o)[3],double (&out)[3]){
    for(int i=0;i<3;++i)out[i]=p[i]+double(o[0])*r[i]+double(o[1])*r[3+i]+double(o[2])*r[6+i];
}
bool standPointOk(const double (&place)[3],const double (&s)[3]){
    if(!finite(s[0])||!finite(s[1])||!finite(s[2]))return false;
    const double dx=s[0]-place[0],dy=s[1]-place[1],dz=s[2]-place[2],d=dx*dx+dy*dy;
#ifndef MUTANT_DEVACT_STAND
    return d>=StandMinM*StandMinM&&d<=StandMaxM*StandMaxM&&dz<=StandDzM&&-dz<=StandDzM;
#else
    return d<=StandMaxM*StandMaxM&&dz<=StandDzM&&-dz<=StandDzM;
#endif
}
bool boxUsable(const float (&mn)[3],const float (&mx)[3]){
    for(int i=0;i<3;++i){
        if(!finite(mn[i])||!finite(mx[i]))return false;
        const double e=double(mx[i])-mn[i];
        if(!(e>=0.05&&e<=50.0))return false;
    }
    return true;
}
double ringRadius(int type,bool boxOk,const float (&mn)[3],const float (&mx)[3]){
    double half=0;
    if(boxOk){
        const double v[4]={std::fabs(double(mn[0])),std::fabs(double(mx[0])),std::fabs(double(mn[1])),std::fabs(double(mx[1]))};
        for(double x:v)half=x>half?x:half;
        if(!(half>0.05&&half<15.0))half=0;
    }
    if(half==0)half=(type>=5&&type<=7)||type==20?1.5:4.0;   // a post box or MULE post, else any other structure
    return half+ClearM;
}
LandPlan planLanding(const double (&centre)[3],const float (&r)[9],bool standOk,const double (&stand)[3],double radius){
    LandPlan p;
    if(standOk){for(int i=0;i<3;++i)p.c[p.n].pos[i]=stand[i];p.c[p.n++].rule="front access";}
    double fx=r[3],fy=r[4],rx=r[0],ry=r[1];
    double fn=fx*fx+fy*fy,rn=rx*rx+ry*ry;
    if(!(fn>1e-6)||!finite(fn)){fx=0;fy=1;fn=1;}
    if(!(rn>1e-6)||!finite(rn)){rx=fy;ry=-fx;rn=fx*fx+fy*fy;}
    const double fl=1.0/std::sqrt(fn),rl=1.0/std::sqrt(rn);
    const double dirs[4][2]={{fx*fl,fy*fl},{-fx*fl,-fy*fl},{rx*rl,ry*rl},{-rx*rl,-ry*rl}};
    static const char* rules[4]={"ring +forward","ring -forward","ring +right","ring -right"};
    for(int k=0;k<4&&p.n<MaxLandings;++k){
        p.c[p.n].pos[0]=centre[0]+dirs[k][0]*radius;p.c[p.n].pos[1]=centre[1]+dirs[k][1]*radius;p.c[p.n].pos[2]=centre[2];
        p.c[p.n++].rule=rules[k];
    }
    if(p.n<MaxLandings){
        p.c[p.n].pos[0]=centre[0]+dirs[0][0]*radius*2;p.c[p.n].pos[1]=centre[1]+dirs[0][1]*radius*2;p.c[p.n].pos[2]=centre[2];
        p.c[p.n].snap=true;p.c[p.n++].rule="ring far +forward, topmost ground";
    }
    return p;
}
bool insideBox(const double (&sam)[3],const double (&p)[3],const float (&r)[9],const float (&mn)[3],const float (&mx)[3],double (&local)[3]){
    const double d[3]={sam[0]-p[0],sam[1]-p[1],sam[2]+BodyUpM-p[2]};
    for(int i=0;i<3;++i)local[i]=d[0]*r[3*i]+d[1]*r[3*i+1]+d[2]*r[3*i+2];
    for(int i=0;i<3;++i)
        if(!(local[i]>mn[i]+BoxShrinkM&&local[i]<mx[i]-BoxShrinkM))return false;
    return true;
}
LandStep landAfterSettle(bool inside,int next,int n){
#ifdef MUTANT_DEVACT_NEXT
    return LandStep::Stay;
#endif
    return !inside?LandStep::Stay:next<n?LandStep::Next:LandStep::GiveUp;
}
LandStep landAfterFall(int placements,bool timedOut,int next,int n){
    if(!timedOut&&placements<=2)return LandStep::Stay;
    if(next<n)return LandStep::Next;
    return timedOut?LandStep::GiveUp:LandStep::Stay;
}
Boots readBoots(const discovery::Sampler& s,uint64_t status){
    Boots b;uint64_t item=0;
    if(!status||!q(s,status+BootsItem,item))return b;
    b.read=s.read(status+BootsLife,&b.life,4)&&s.read(status+BootsMax,&b.max,4)&&s.read(status+BootsSpare,&b.spare,4);
    b.worn=item!=0;return b;
}
Snapshot read(const discovery::Sampler& s,const World& w){
    Snapshot v;v.world=w;uint64_t gs=0,req=0;
    v.flowThere=q(s,s.base+FlowMgrSlot,v.flow)&&v.flow;
    v.systemThere=q(s,s.base+PlayerSystemSlot,v.system)&&v.system;
    if(q(s,s.base+areachange::GameStateSlot,gs)&&gs)
        {v.gsRead=s.read(gs+areachange::GsCurrent,&v.gs,8)&&s.read(gs+areachange::GsRequested,&req,8);v.gs|=req;}
    if(w.porterKnown&&w.porter){
        v.flagsRead=s.read(w.porter+EntityFlags,&v.flags,8);
        v.xfRead=s.read(w.porter+game::Entity::Position,v.xf.pos,24)&&s.read(w.porter+game::Entity::Rotation,v.xf.rot,36);
        if(q(s,w.porter+PlayerLife,v.status)&&v.status)v.boots=readBoots(s,v.status);
    }
    return v;
}
std::string refusal(const Snapshot& v){
#ifndef MUTANT_DEVACT_LAB
    if(!v.world.lab)return "not a lab build";
#endif
#ifndef MUTANT_DEVACT_THREAD
    if(!v.world.thread)return "not on the game thread";
#endif
    if(!v.world.porterKnown||!v.world.porter)return "no local player (title screen or loading)";
    if(!v.flagsRead||!v.xfRead)return "Sam's entity is unreadable";
#ifndef MUTANT_DEVACT_ASLEEP
    if(v.flags&Asleep)return "Sam is asleep (loading, cutscene or menu)";
#endif
    if(!v.gsRead)return "the game state is unreadable";
#ifndef MUTANT_DEVACT_GS
    using namespace areachange;
    if(v.gs&(GsLoading|GsAreaChanging|GsSetup|GsSystemPause|GsWaitCloseLoadingScreen))return "the game is loading or paused";
    if(v.gs&(GsCutscene|GsMovie))return "a cutscene or movie is playing";
#endif
#ifndef MUTANT_DEVACT_SETTLED
    if(!v.world.settled)return "the world is not settled (a load, a page or a Game Over covers it)";
#endif
    return {};
}
std::string stateLine(const Snapshot& v,const std::string& extra){
    const std::string why=refusal(v);
    std::string t="DEVACT state: gate="+(why.empty()?std::string("ok"):"refused ("+why+")");
    t+=" porter="+(v.world.porter?hex(v.world.porter):std::string("none"));
    if(v.xfRead)t+=" at="+fix(v.xf.pos[0])+","+fix(v.xf.pos[1])+","+fix(v.xf.pos[2]);
    t+=" boots="+(!v.boots.read?std::string("?"):!v.boots.worn?std::string("none"):"worn life="+fix(v.boots.life)+" max="+fix(v.boots.max)+" spare="+fix(v.boots.spare));
    t+=" flow="+(v.flowThere?hex(v.flow):std::string("none"))+" system="+(v.systemThere?hex(v.system):std::string("none"))+" gs="+(v.gsRead?hex(v.gs):std::string("?"));
    return extra.empty()?t:t+" "+extra;
}
Structure findStructure(const discovery::Sampler& s,int id){
    Structure c;uint64_t mgr=0,list=0;int32_t n=0;
    if(!q(s,s.base+CpMgrSlot,mgr)||!mgr||!s.read(mgr+game::DSConstructionPointManager::ObjectCount,&n,4)||n<=0||n>MaxCps||
       !q(s,mgr+game::DSConstructionPointManager::Objects,list)||!list)return c;
    std::vector<uint64_t> objects(static_cast<size_t>(n));
    if(!s.read(list,objects.data(),objects.size()*8))return c;
    for(uint64_t o:objects){
        int32_t got=-1;
        if(!o||!s.read(o+CpId,&got,4)||got!=id)continue;
        c.object=o;c.id=got;
        uint8_t type=0;s.read(o+CpType,&type,1);c.type=type;
        if(!s.read(o+CpXf,c.pos,24)||!s.read(o+CpXf+CpRot,c.rot,36))return c;
        c.found=true;
        uint64_t cfg=0;
        if(q(s,o+CpConfig,cfg)&&cfg)c.cfg=s.read(cfg+CfgFront,c.front,12)&&s.read(cfg+CfgBoxMin,c.mn,12)&&s.read(cfg+CfgBoxMax,c.mx,12);
        return c;
    }
    return c;
}
const char* groupName(Group g){
    switch(g){case Group::Boots:return "boots";case Group::GameOver:return "game over";case Group::Faint:return "faint";case Group::Structure:return "structure";}
    return "?";
}
const codepins::Table& pinTable(Group g){
    static const codepins::Table boots={
        {"SetShoesLifeByRate export",0x26e7460,{0x48,0x83,0xec,0x38,0xc5,0xf8,0x29,0x74,0x24,0x20,0xc5,0xf8,0x28,0xf0,0xe8,0xbd,0x77,0x15,0x00,0x45,0x33,0xc0,0xc5,0xf8,0x28,0xce,0x48,0x8b,0x88,0xe0,0x54,0x00,0x00,0xc5,0xf8,0x28,0x74,0x24,0x20,0x48,0x83,0xc4,0x38,0xe9,0xd0,0xa3,0x05,0x00},
         {{"xbox",{0xe9,-1,-1,-1,-1}}}},
        {"SetShoesLifeByRate body",0x2741860,{0x48,0x89,0x6c,0x24,0x18,0x56,0x48,0x83,0xec,0x40,0x48,0x83,0xb9,0x68,0x03,0x00,0x00,0x00,0x48,0x8b,0xf1,0xc5,0xf8,0x29,0x74,0x24,0x30,0xc5,0xf8,0x28,0xf1,0x75,0x6a,0x45,0x84,0xc0,0x0f,0x84,0x84,0x00,0x00,0x00},
         {{"xbox",{0x48,0x8b,0x05,-1,-1,-1,-1,0xc5,0xf8,0x28,0xd0,0x48,0x85,0xc0,0x74,0x26,0x48,0x8b,0x48,0x40,0x48,0x63,0x40,0x38,0x48,0x8d,0x14,0xc1,0x48,0x3b,0xca,0x74,0x15,0x48,0x8b,0x01,0x83,0xb8,0x88,0x00,0x00,0x00,0x00,0x74,0x3d,0x48,0x83,0xc1,0x08,0x48,0x3b,0xca,0x75,0xeb,0x33,0xc0,0x48,0x8b,0x90,0xe0,0x54,0x00,0x00,0x48,0x83,0xba,0x68,0x03,0x00,0x00,0x00,0x74,0x20}}}},
        {"SetShoesLifeByRate (max + spare) x rate",0x27418eb,{0x48,0x8d,0xa9,0x20,0x03,0x00,0x00,0xc5,0xfa,0x10,0x86,0x34,0x03,0x00,0x00,0xc5,0xfa,0x58,0x8e,0x30,0x03,0x00,0x00,0xc5,0xf2,0x59,0xce,0x48,0x8b,0xcd,0xe8,0x12,0xfe,0xff,0xff},
         {{"xbox",{0xc5,0xfa,0x10,0x82,0x34,0x03,0x00,0x00,0xc5,0xfa,0x58,0x8a,0x30,0x03,0x00,0x00,0xc5,0xf2,0x59,0xca,0x48,0x8d,0x8a,0x20,0x03,0x00,0x00,0xe9,-1,-1,-1,-1}}}},
        {"shoes life setter",0x2741720,{0x40,0x53,0x48,0x83,0xec,0x30,0x0f,0xb6,0x81,0x90,0x00,0x00,0x00,0x48,0x8b,0xd9,0xa8,0x01,0x75,0x0e,0xc5,0xfa,0x11,0x89,0x8c,0x00,0x00,0x00,0x48,0x83,0xc4,0x30,0x5b,0xc3,0xc5,0xfa,0x10,0x41,0x14,0xc5,0xf8,0x2f,0xc1},
         {{"xbox",{0x48,0x83,0xec,0x38,0x0f,0xb6,0x81,0x90,0x00,0x00,0x00,0x4c,0x8b,0xc9,0xa8,0x01,0x75,0x0d,0xc5,0xfa,0x11,0x89,0x8c,0x00,0x00,0x00,0x48,0x83,0xc4,0x38,0xc3,0xc5,0xfa,0x10,0x51,0x14,0xc5,0xf8,0x2f,0xd1}}}},
        {"shoes life setter: life +0x1C, spare +0xC",0x2741757,{0xc5,0xfa,0x11,0x49,0x1c,0xc5,0xe8,0x57,0xd2,0xeb,0x16,0xc5,0xfa,0x11,0x41,0x1c,0xc5,0xf2,0x5c,0xc0,0xc5,0xfa,0x5d,0x51,0x10},
         {{"xbox",{0xc5,0xfa,0x11,0x49,0x1c,0xc5,0xf8,0x57,0xc0,0xeb,0x1a,0xc5,0xf2,0x5c,0xc2,0xc5,0xfa,0x5d,0x41,0x10,0x24,0xfd,0x88,0x81,0x90,0x00,0x00,0x00,0xc5,0xfa,0x11,0x51,0x1c,0xc5,0xf8,0x28,0xca,0xc5,0xfa,0x11,0x41,0x0c}}}},
    };
    // Xbox loads the manager inside each request. The map places the two load sites there,
    // independently of the calls in GameOver and the faint state.
    static const codepins::Table gameOver={
        {"GameOver flow manager",GameOverCmd+GameOverFlowLoad,{0x48,0x8b,0x0d,-1,-1,-1,-1},{{"xbox",{0x48,0x8b,0x3d,-1,-1,-1,-1}}}},
        {"DSMissionLogicCommand GameOver",0x33c9a60,{0x48,0x83,0xec,0x48,0x0f,0xb6,0x44,0x24,0x70,0xc7,0x44,0x24,0x38,0xff,0xff,0x1f,0x00,0xc5,0xf8,0x57,0xc0,0xc5,0xfa,0x11,0x44,0x24,0x30,0x88,0x44,0x24,0x28,0x44,0x88,0x4c,0x24,0x20,0x4d,0x8b,0xc8,0x44,0x0f,0xb6,0xc2,0x0f,0xb6,0xd1,0x48,0x8b,0x0d,-1,-1,-1,-1,0xe8,-1,-1,-1,-1,0x48,0x83,0xc4,0x48,0xc3},
         {{"xbox",{0x48,0x83,0xec,0x48,0x0f,0xb6,0x44,0x24,0x70,0xc7,0x44,0x24,0x38,0xff,0xff,0x1f,0x00,0xc5,0xf8,0x57,0xc0,0xc5,0xfa,0x11,0x44,0x24,0x30,0x88,0x44,0x24,0x28,0x44,0x88,0x4c,0x24,0x20,0x4d,0x8b,0xc8,0x44,0x0f,0xb6,0xc2,0x0f,0xb6,0xd1,0xe8,-1,-1,-1,-1,0x48,0x83,0xc4,0x48,0xc3}}}},
    };
    static const codepins::Table faint={
        {"Faint flow manager",FaintStateFlow,{0x48,0x8b,0x0d,-1,-1,-1,-1},{{"xbox",{0x48,0x8b,0x1d,-1,-1,-1,-1}}}},
        {"the flow manager's Faint request",0x341f3d0,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x48,0x8d,0x6c,0x24,0xb9,0x48,0x81,0xec,0xe0,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x45,0x17,0x48,0x8b,0xd9,0x49,0x8b,0xf8,0x48,0x8b,0x0d,-1,-1,-1,-1,0x48,0x8b,0xf2,0xe8},
         {{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x55,0x48,0x8d,0x6c,0x24,0xa9,0x48,0x81,0xec,0xe0,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x45,0x27,0x4c,0x8b,0x0d,-1,-1,-1,-1,0x49,0x8b,0xf8,0x48,0x8b,0x1d,-1,-1,-1,-1,0x48,0x8b,0xf2,0x48,0x8b,0x0d,-1,-1,-1,-1}}}},
        {"the Faint request's flow record (id 5)",0x341f6ef,{0x66,0xc7,0x45,0xc7,0x05,0x40,0xc6,0x40,0x40,0x05},
         {{"xbox",{0x66,0xc7,0x45,0xd7,0x05,0x40,0xc6,0x40,0x40,0x05}}}},
        {"the Faint flow's game state request (bit 14)",0x33e5c1f,{0x48,0xc1,0xe8,0x0e,0xa8,0x01,0x75,0x0a,0xba,0x00,0x40,0x00,0x00,0xe8}},
        {"the player system's faint wake point",0x269b150,{0x4c,0x8b,0xdc,0x53,0x57,0x48,0x81,0xec,0x88,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x60,0x49,0x89,0x6b,0x18,0x48,0x8d,0x99,0xc8,0x06,0x02,0x00},
         {{"xbox",{0x4c,0x8b,0xdc,0x53,0x57,0x48,0x83,0xec,0x78,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x60,0x49,0x89,0x6b,0x18,0x48,0x8d,0x99,0xc8,0x06,0x02,0x00}}}},
    };
    static const codepins::Table structure={
        {"GetConstructionPointFrontAccessTransform",0x2cd80e0,{0x40,0x53,0x48,0x81,0xec,0x50,0x01,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x84,0x24,0xa0,0x00,0x00,0x00,0x48,0x8b,0xda,0x8b,0xd1,0x48,0x8b,0x0d,-1,-1,-1,-1,0xe8,-1,-1,-1,-1}},
        {"front access: cp+0x4A0",0x2cd8115,{0x8b,0x88,0xa0,0x04,0x00,0x00}},
        {"front access: cp+0x468",0x2cd8168,{0xc5,0x78,0x10,0xa8,0x68,0x04,0x00,0x00}},
        {"front access: cp+0x478",0x2cd8179,{0xc5,0x7b,0x10,0xb0,0x78,0x04,0x00,0x00}},
        {"front access: cp+0x480",0x2cd818a,{0xc5,0x7c,0x10,0xb8,0x80,0x04,0x00,0x00}},
        {"front access: cp+0x90 config",0x2cd8192,{0x48,0x8b,0x80,0x90,0x00,0x00,0x00}},
        {"front access: config+0x2D0",0x2cd81ad,{0xc5,0xf8,0x10,0xb0,0xd0,0x02,0x00,0x00}},
        {"construction point live list (+0x56A260 / +0x56A258)",0x2cd8a5c,{0x48,0x8b,0xb0,0x60,0xa2,0x56,0x00,0x48,0x63,0x80,0x58,0xa2,0x56,0x00},
         {{"xbox",{0x41,0x80,0xf8,0x12,0x75,0x09,0x48,0x8d,0x81,0x58,0xa2,0x56,0x00,0xeb,0x11,0x41,0x0f,0xb6,0xc0,0x48,0xc1,0xe0,0x04,0x48,0x05,0x18,0xa1,0x56,0x00,0x48,0x03,0xc1,0x48,0x8b,0x78,0x08,0x48,0x63,0x00,0x48,0x8d,0x2c,0xc7}}}},
        {"nearest construction point's id (cp+0x30)",0x2cd8b3c,{0x4d,0x85,0xff,0x74,0x0e,0x4d,0x85,0xf6,0x74,0x15,0x41,0x8b,0x47,0x30,0x41,0x89,0x06},
         {{"xbox",{0x48,0x85,0xdb,0x74,0x16,0x48,0x85,0xc0,0x75,0x0c,0xc7,0x03,0xff,0xff,0xff,0xff,0x48,0x83,0xc4,0x20,0x5b,0xc3,0x8b,0x40,0x30,0x89,0x03}}}},
        {"construction point config's collision box (config+0x50 / +0x60)",0x2cd9377,{0x48,0x8b,0x83,0x90,0x00,0x00,0x00,0x80,0x8b,0xab,0x00,0x00,0x00,0x10,0x80,0x8b,0xaf,0x00,0x00,0x00,0x02,0x80,0x8b,0xaa,0x00,0x00,0x00,0x84,0xc5,0xf8,0x10,0x48,0x50,0xc5,0xf8,0x11,0x4c,0x24,0x40,0xc5,0xf8,0x10,0x40,0x60},
         {{"xbox",{0x48,0x8b,0x83,0x90,0x00,0x00,0x00,0x80,0x8b,0xab,0x00,0x00,0x00,0x10,0x80,0x8b,0xaf,0x00,0x00,0x00,0x02,0x80,0x8b,0xaa,0x00,0x00,0x00,0x84,0xc5,0xf8,0x10,0x40,0x60,0xc5,0xf8,0x10,0x48,0x50}}}},
    };
    switch(g){case Group::Boots:return boots;case Group::GameOver:return gameOver;case Group::Faint:return faint;default:return structure;}
}
std::string pins(const discovery::Sampler& s,Group g){
#ifndef MUTANT_DEVACT_PINS
    if(auto why=codepins::check(s,pinTable(g));!why.empty())return why;
#ifndef MUTANT_DEVACT_XBOX_TARGET
    if(g==Group::Boots&&buildsel::xbox(s)){
        if(ripTarget(s,ShoesExport,1,5)!=ShoesByRate)return "the boots export jumps to another body";
        if(ripTarget(s,ShoesByRate,3,7)!=game::PlayerManager::Slot)return "the boots export reads another player manager";
        if(ripTarget(s,ShoesRateCall,0x1c,0x20)!=ShoesSetter)return "the boots rate jumps to another setter";
    }
#endif
    // The globals and callees the game's own code names: the flow manager and the request of the GameOver command, the player
    // system, wake point, flow manager and request of Sam's faint state.
    if(g==Group::GameOver){
        if(ripTarget(s,GameOverCmd+GameOverFlowLoad,3,7)!=FlowMgrSlot)return "the GameOver command loads another flow manager global";
        if(ripTarget(s,GameOverCmd+GameOverCall,1,5)!=GameOverReq)return "the GameOver command calls another request";
    }
    if(g==Group::Faint){
        if(ripTarget(s,FaintStatePlayer,3,7)!=PlayerSystemSlot)return "Sam's faint state loads another player system global";
        if(ripTarget(s,FaintStateSpot,1,5)!=FaintSpot)return "Sam's faint state calls another wake point function";
        if(ripTarget(s,FaintStateFlow,3,7)!=FlowMgrSlot)return "Sam's faint state loads another flow manager global";
        if(ripTarget(s,FaintStateReq,1,5)!=FaintReq)return "Sam's faint state calls another Faint request";
    }
#else
    (void)s;(void)g;
#endif
    return {};
}
bool Driver::pinned(const discovery::Sampler& s,Group g,const Log& log,const char* verb){
    const uint32_t bit=1u<<unsigned(g);
    if(off_&bit){log(std::string("DEVACT ")+verb+" refused: "+groupName(g)+" is off for this run (a call faulted)");return false;}
    if(pinned_&bit)return true;
    const auto why=pins(s,g);
    if(!why.empty()){log(std::string("DEVACT ")+verb+" refused: "+why);return false;}
    pinned_|=bit;return true;
}
bool Driver::gate(const Snapshot& v,const Log& log,const char* verb){
    const std::string why=refusal(v);
    if(!why.empty()){log(std::string("DEVACT ")+verb+" refused: "+why);return false;}
#ifndef MUTANT_DEVACT_RUNNING
    if(running()){log(std::string("DEVACT ")+verb+" refused: a goto or place is running (devact stop forgets it)");return false;}
#endif
    return true;
}
bool Driver::post(const Api& api,double x,double y,double z,double heading,bool exact){
    if(!api.post)return false;
    std::string line=exact?"place ":"goto ";
    line+=fix(x,2)+" "+fix(y,2)+" "+fix(z,2);
    if(exact)line+=" "+fix(heading,0);
    return api.post("puppet.ride",line);
}
void Driver::finish(const std::string& how,const Log& log){
    log("DEVACT "+how);goto_=false;place_=false;watching_=false;
}
void Driver::giveUp(const Api& api,const std::string& why,const Log& log){
    ++refusals;
    // Back to where Sam started (the game's own placement, exact): a goto that failed leaves him over ground that is not there.
#ifndef MUTANT_DEVACT_BACK
    const bool back=post(api,start_[0],start_[1],start_[2],0,true);
#else
    const bool back=true;
#endif
    finish(std::string(place_?"place":"goto")+" FAILED: "+why+(back?"; Sam is put back where he started":"; Sam could not be put back (no command file)"),log);
}
void Driver::startCandidate(const Api& api,double x,double y,double z,bool snap,uint64_t nowMs,const Log& log){
    track_=GotoTrack{};track_.x=x;track_.y=y;track_.z=z;track_.t0=double(nowMs);track_.lastPlace=double(nowMs);track_.snap=snap;
    fall_=FallTrack{};watching_=false;
    // A snap candidate asks for the topmost ground at X Y (z 0 for the game); the others are placed at their height.
    const bool ok=post(api,x,y,snap?0.0:z,0,false);
    log(std::string("DEVACT ")+(place_?"place":"goto")+" placing at "+fix(x)+","+fix(y)+","+fix(snap?0.0:z)+(ok?"":" (the command file refused)"));
}
void Driver::startNext(const Api& api,uint64_t nowMs,const Log& log){
    const Landing& c=plan_.c[next_];
    log("DEVACT place candidate "+num(next_+1)+"/"+num(plan_.n)+": "+c.rule);
    ++next_;
    startCandidate(api,c.pos[0],c.pos[1],c.pos[2],c.snap,nowMs,log);
}
// The Xbox export takes only xmm0 and finds a player itself. Keep the gated porter's
// status instead and call its final setter with the same component and amount.
static Api callsFor(const discovery::Sampler& s,const Api& supplied,const Boots& boots){
    if(!buildsel::xbox(s))return supplied;
    Api a=supplied;
#ifdef _WIN32
    const auto b=s.base;
    a.faintSpot=[b](uint64_t system,Xf* out){
        return int(reinterpret_cast<uint8_t(*)(uint64_t,Xf*)>(b+FaintSpot)(system,out)!=0);};
    a.faintReq=[b](uint64_t flow,const Xf& at,const Xf& wake){
        Xf x=at,y=wake;reinterpret_cast<void(*)(uint64_t,Xf*,Xf*)>(b+FaintReq)(flow,&x,&y);return true;};
    a.gameOver=[b](int reason){
        reinterpret_cast<void(*)(uint8_t,uint8_t,uint64_t,uint8_t,uint8_t)>(b+GameOverCmd)(1,uint8_t(reason),0,1,0);return true;};
    a.shoes=[b](uint64_t component,float amount){
        reinterpret_cast<void(*)(uint64_t,float)>(b+ShoesSetter)(component,amount);return true;};
#endif
#ifndef MUTANT_DEVACT_XBOX_RATE
    if(a.shoes)a.shoes=[setter=a.shoes,boots](uint64_t status,float rate){
        return setter(status+BootsComponent,(boots.max+boots.spare)*rate);};
#else
    (void)boots;
#endif
    return a;
}
int Driver::command(const Command& c,const discovery::Sampler& s,const World& w,const Api& supplied,uint64_t nowMs,const Log& log){
    const Snapshot v=read(s,w);
    const auto api=callsFor(s,supplied,v.boots);
    if(c.kind==Command::State){
        log(stateLine(v,"faints="+num(faints)+" gameovers="+num(gameOvers)+" boots_set="+num(bootsSet)+" gotos="+num(gotos)+" places="+num(places)+
                        " running="+(goto_?"goto":place_?"place":"none")));
        return 1;}
    if(c.kind==Command::Stop){
        log(running()?std::string("DEVACT stopped: the ")+(place_?"place":"goto")+" is forgotten (Sam stays where he is)":"DEVACT stop: nothing running");
        goto_=false;place_=false;watching_=false;return 1;}
    if(c.kind==Command::BootsLog){
        log("DEVACT boots: "+(!v.boots.read?std::string("unreadable (no porter or no life component)"):!v.boots.worn?std::string("none worn"):
            "worn life="+fix(v.boots.life)+" max="+fix(v.boots.max)+" spare="+fix(v.boots.spare)));
        return 1;}
    if(c.kind==Command::Goto||c.kind==Command::Place){
        if(!gate(v,log,c.kind==Command::Goto?"goto":"place")){++refusals;return -1;}
        std::copy(v.xf.pos,v.xf.pos+3,start_);
        if(c.kind==Command::Goto){
            const double z=c.n>2?c.v[2]:0;
            ++gotos;goto_=true;place_=false;
            log("DEVACT goto "+fix(c.v[0])+","+fix(c.v[1])+","+fix(z)+" from "+fix(start_[0])+","+fix(start_[1])+","+fix(start_[2]));
            startCandidate(api,c.v[0],c.v[1],z,false,nowMs,log);
            return 1;}
        if(!pinned(s,Group::Structure,log,"place")){++refusals;return -1;}
        cp_=findStructure(s,c.id);
        if(!cp_.found){++refusals;log("DEVACT place refused: no structure with construction point id "+num(c.id)+" in the manager's live list");return -1;}
        double stand[3]={};const bool boxOk=cp_.cfg&&boxUsable(cp_.mn,cp_.mx);
        bool standOk=false;
        if(cp_.cfg){frontAccess(cp_.pos,cp_.rot,cp_.front,stand);standOk=standPointOk(cp_.pos,stand);}
        plan_=planLanding(cp_.pos,cp_.rot,standOk,stand,ringRadius(cp_.type,boxOk,cp_.mn,cp_.mx));
        ++places;place_=true;goto_=false;next_=0;
        log("DEVACT place structure "+num(cp_.id)+" (type "+num(cp_.type)+") at "+fix(cp_.pos[0])+","+fix(cp_.pos[1])+","+fix(cp_.pos[2])+": "+
            (standOk?"front access stand point":"no usable stand point")+", box "+(boxOk?"usable":"unusable")+", "+num(plan_.n)+" candidates");
        startNext(api,nowMs,log);
        return 1;}
    if(!gate(v,log,c.kind==Command::Faint?"faint":c.kind==Command::GameOver?"gameover":"boots")){++refusals;return -1;}
    if(c.kind==Command::GameOver){
        if(!pinned(s,Group::GameOver,log,"gameover")){++refusals;return -1;}
#ifndef MUTANT_DEVACT_FLOW
        if(!v.flowThere){++refusals;log("DEVACT gameover refused: the game's flow manager is not there");return -1;}
#endif
#ifndef MUTANT_DEVACT_GAP
        if(anyGameOver_&&nowMs-lastGameOver_<GameOverGapMs){++refusals;log("DEVACT gameover refused: one is on its way (once per 20 s)");return -1;}
#endif
        const int reason=gameOverReason(c);
        anyGameOver_=true;lastGameOver_=nowMs;++gameOvers;
        if(!api.gameOver||!api.gameOver(reason)){
#ifndef MUTANT_DEVACT_OFF
            off_|=1u<<unsigned(Group::GameOver);
#endif
            log("DEVACT gameover FAILED: the GameOver command faulted; game over is off for this run");return -1;}
        log("DEVACT gameover #"+num(gameOvers)+": the game's GameOver request posted (type 1, reason "+num(reason)+", no mission): the Game Over screen follows, its menu takes input about 90 s later");
        return 1;}
    if(c.kind==Command::Boots){
        if(!pinned(s,Group::Boots,log,"boots")){++refusals;return -1;}
#ifndef MUTANT_DEVACT_WORN
        if(!v.boots.read||!v.boots.worn){++refusals;log("DEVACT boots refused: no boots worn (the game's setter would do nothing)");return -1;}
#endif
        const auto rate=bootsRate(c.v[0]);
        if(!rate||!api.shoes){++refusals;return -1;}
        const Boots before=v.boots;
        if(!api.shoes(v.status,*rate)){off_|=1u<<unsigned(Group::Boots);log("DEVACT boots FAILED: SetShoesLifeByRate faulted; boots are off for this run");return -1;}
        ++bootsSet;
        const Boots after=readBoots(s,v.status);
        log("DEVACT boots set to "+fix(c.v[0],0)+"% (rate "+fix(*rate,3)+"): life "+fix(before.life)+" -> "+(after.read?fix(after.life):std::string("?"))+" of "+fix(before.max)+" (spare "+fix(before.spare)+")");
        return 1;}
    // faint
    if(!pinned(s,Group::Faint,log,"faint")){++refusals;return -1;}
#ifndef MUTANT_DEVACT_FLOW
    if(!v.flowThere||!v.systemThere){++refusals;log("DEVACT faint refused: the game's flow manager or player system is not there");return -1;}
#endif
#ifndef MUTANT_DEVACT_GAP
    if(anyFaint_&&nowMs-lastFaint_<FaintGapMs){++refusals;log("DEVACT faint refused: one is on its way (once per 30 s)");return -1;}
#endif
    Xf own=v.xf;
    const int found=api.faintSpot?api.faintSpot(v.system,&own):-1;
    if(found<0){off_|=1u<<unsigned(Group::Faint);log("DEVACT faint FAILED: the wake point lookup faulted; faint is off for this run");return -1;}
    Xf wake=v.xf;const char* src="the explicit point";
    if(c.n>=2){wake.pos[0]=c.v[0];wake.pos[1]=c.v[1];wake.pos[2]=c.n>2&&c.v[2]!=0?c.v[2]:v.xf.pos[2];}
#ifndef MUTANT_DEVACT_WAKE
    else if(!found){++refusals;log("DEVACT faint refused: the player system has no valid wake point here (give X Y [Z])");return -1;}
#endif
    else{wake=own;src="the game's wake point";}
    for(double p:wake.pos)if(!finite(p)){++refusals;log("DEVACT faint refused: the wake point is not finite");return -1;}
    anyFaint_=true;lastFaint_=nowMs;++faints;
    if(!api.faintReq||!api.faintReq(v.flow,v.xf,wake)){off_|=1u<<unsigned(Group::Faint);log("DEVACT faint FAILED: the Faint request faulted; faint is off for this run");return -1;}
    const double dx=wake.pos[0]-v.xf.pos[0],dy=wake.pos[1]-v.xf.pos[1];
    log("DEVACT faint #"+num(faints)+": the game's Faint request posted at "+fix(v.xf.pos[0])+","+fix(v.xf.pos[1])+","+fix(v.xf.pos[2])+", wake at "+src+" "+
        fix(wake.pos[0])+","+fix(wake.pos[1])+","+fix(wake.pos[2])+" ("+fix(std::sqrt(dx*dx+dy*dy),0)+" m away); a long move ends on the loading screen's Accept (areachange accept)");
    return 1;
}
void Driver::tick(const discovery::Sampler& s,const World& w,const Api& api,uint64_t nowMs,const Log& log){
    if(!running())return;
    const Snapshot v=read(s,w);
    if(!w.porterKnown||!v.xfRead)return;
    double pos[3]={v.xf.pos[0],v.xf.pos[1],v.xf.pos[2]};
    const double now=double(nowMs);
    if(watching_){
        const double ft=fallStep(fall_,pos[2],now);
        switch(watchStep(settledMs_,ft,fallDrop(fall_),now)){
        case Watch::Falling:
            giveUp(api,"Sam is falling "+fix(ft/1000.0)+" s after it settled ("+fix(fallDrop(fall_))+" m, now z "+fix(pos[2])+")",log);return;
        case Watch::Done:finish(std::string(place_?"place":"goto")+" settled: Sam stood at "+fix(pos[0])+","+fix(pos[1])+","+fix(pos[2])+" for "+fix(WatchMs/1000,0)+" s",log);return;
        default:return;}
    }
    const bool playable=refusal(v).empty();
    switch(gotoAdvance(track_,playable,pos,now)){
    case GotoStep::Wait:return;
    case GotoStep::PlaceAgain:{
        LandStep st=LandStep::Stay;
        if(place_)st=landAfterFall(track_.placements,false,next_,plan_.n);
        if(st==LandStep::Next){log("DEVACT place: Sam fell at this candidate (z "+fix(pos[2])+"): the next one");startNext(api,nowMs,log);return;}
        log("DEVACT "+std::string(place_?"place":"goto")+": Sam fell through unloaded ground (z "+fix(pos[2])+" under "+fix(track_.z)+"): placed again (#"+num(track_.placements)+")");
        post(api,track_.x,track_.y,track_.snap?0.0:track_.z,0,false);return;}
    case GotoStep::Timeout:{
        const bool fell=gotoFell(track_,pos);
        if(place_&&fell){
            const LandStep st=landAfterFall(track_.placements,true,next_,plan_.n);
            if(st==LandStep::Next){startNext(api,nowMs,log);return;}
        }
        giveUp(api,"not settled within "+fix(GotoTimeoutMs/1000,0)+" s (Sam at "+fix(pos[0])+","+fix(pos[1])+","+fix(pos[2])+")",log);return;}
    case GotoStep::Settled:
        if(place_&&cp_.cfg&&boxUsable(cp_.mn,cp_.mx)){
            double local[3]={};
            const bool inside=insideBox(pos,cp_.pos,cp_.rot,cp_.mn,cp_.mx,local);
            const LandStep st=landAfterSettle(inside,next_,plan_.n);
            if(st==LandStep::Next){log("DEVACT place: Sam settled inside the structure's collision box (local "+fix(local[0],2)+","+fix(local[1],2)+","+fix(local[2],2)+"): the next candidate");startNext(api,nowMs,log);return;}
            if(st==LandStep::GiveUp){giveUp(api,"every candidate landed inside the structure's collision box",log);return;}
        }
        log(std::string("DEVACT ")+(place_?"place":"goto")+" settled at "+fix(pos[0])+","+fix(pos[1])+","+fix(pos[2])+": watching for a fall "+fix(WatchMs/1000,0)+" s");
        watching_=true;settledMs_=now;fall_=FallTrack{};return;
    }
}
}
