// The interaction-prompt lab verb (promptlab.h) on fake memory: the parser, the 0x40-byte block's bytes, the pins, the
// register/move/clear/dump/follow state machine against a fake player system that copies a record as 0x26e9ae0 does, the
// refusals, and what a world change does. One mutant per protection (Makefile PROMPTLAB_MUTANTS).
#include "promptlab.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
using namespace mod::promptlab;
static int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"promptlab oracle line %d: %s\n",__LINE__,#x);++failures;}}while(0)
namespace {
constexpr uint64_t Image=0x140000000ULL,System=0x30000000ULL,ArrayAt=0x31000000ULL,Porter=0x32000000ULL,Controller=0x33000000ULL,State=0x34000000ULL,Action=0x35000000ULL;
struct World {
    std::map<uint64_t,std::vector<uint8_t>> pages;
    uint8_t* at(uint64_t a){auto& p=pages[a&~0xfffULL];if(p.empty())p.resize(0x1000);return p.data()+(a&0xfff);}
    template<class T> void put(uint64_t a,T v){for(size_t i=0;i<sizeof v;++i)*at(a+i)=reinterpret_cast<const uint8_t*>(&v)[i];}
    template<class T> T get(uint64_t a){T v{};read(a,&v,sizeof v);return v;}
    bool read(uint64_t a,void* out,size_t n) const {
        for(size_t i=0;i<n;++i){auto p=pages.find((a+i)&~0xfffULL);if(p==pages.end())return false;static_cast<uint8_t*>(out)[i]=p->second[(a+i)&0xfff];}
        return true;}
    mod::discovery::Sampler sampler(){return mod::discovery::Sampler([this](uint64_t a,void* out,size_t n){return read(a,out,n);},Image);}
    void bytes(uint64_t rva,const uint8_t* b,size_t n){for(size_t i=0;i<n;++i)put<uint8_t>(Image+rva+i,b[i]);}
    // The fake game: the thunks as pinned, the player system with an empty list, the player-action object chain.
    void game(){
        bytes(RegisterRva,RegisterBytes,sizeof RegisterBytes);bytes(UnregisterRva,UnregisterBytes,sizeof UnregisterBytes);
        put<uint64_t>(Image+PlayerSystemGlobal,System);put<int32_t>(System+ListCount,0);put<int32_t>(System+ListCapacity,64);put<uint64_t>(System+ListArray,ArrayAt);
        put<uint64_t>(ArrayAt,0);   // a page that reads
        put<uint64_t>(Porter+PorterController,Controller);put<uint64_t>(Controller,Image+ControllerVtable);put<uint64_t>(Controller+ControllerState,State);
        put<uint64_t>(State,Image+StateVtable);put<uint64_t>(State+StateAction,Action);put<uint64_t>(Action,Image+ActionVtable);}
    int32_t count(){return get<int32_t>(System+ListCount);}
    uint32_t idAt(int i){return get<uint32_t>(ArrayAt+uint64_t(i)*RecordSize);}
    // 0x26e9ae0: a second register of an id does nothing; the block's first 24 bytes go to +0x08, its +0x38 to +0x40.
    void add(const Block* b,uint32_t id,uint32_t label,uint32_t a4,uint32_t a5,bool flag){
        for(int i=0;i<count();++i)if(idAt(i)==id)return;
        const uint64_t r=ArrayAt+uint64_t(count())*RecordSize;
        for(size_t i=0;i<RecordSize;++i)put<uint8_t>(r+i,0);
        put<uint32_t>(r+RecId,id);for(size_t i=0;i<24;++i)put<uint8_t>(r+RecPlace+i,(*b)[i]);for(size_t i=0;i<4;++i)put<uint8_t>(r+RecAngle+i,(*b)[BlockAngle+i]);
        put<uint32_t>(r+RecLabel,label);put<uint32_t>(r+RecArg4,a4);put<uint8_t>(r+RecFlag,flag?1:0);put<uint32_t>(r+RecArg5,a5);
        put<int32_t>(System+ListCount,count()+1);}
    // 0x26ead80: the record found is replaced by the last one.
    void remove(uint32_t id){
        for(int i=0;i<count();++i)if(idAt(i)==id){
            const int last=count()-1;if(i!=last)for(size_t k=0;k<RecordSize;++k)put<uint8_t>(ArrayAt+uint64_t(i)*RecordSize+k,get<uint8_t>(ArrayAt+uint64_t(last)*RecordSize+k));
            put<int32_t>(System+ListCount,last);return;}}
};
struct Rig {
    World w;Lab lab;int regs=0,unregs=0;std::vector<const Block*> blocks;
    Rig(){w.game();Native n;
        n.registerInfo=[this](const Block* b,uint32_t id,uint32_t l,uint32_t a4,uint32_t a5,bool f){++regs;blocks.push_back(b);w.add(b,id,l,a4,a5,f);};
        n.unregisterInfo=[this](uint32_t id){++unregs;w.remove(id);};
        lab.bind(n);}
    mod::discovery::Sampler s=w.sampler();
    Frame frame(uint64_t world=7,bool inWorld=true){Frame f;f.s=&s;f.base=Image;f.world=world;f.porter=Porter;f.inWorld=inWorld;f.bodies={{10,20,30},{40,50,60}};return f;}
    std::vector<std::string> say(const std::string& line,const Frame& f){
        const auto c=parse(line+" S1","S1");if(!c){return {"PARSE FAILED: "+line};}
        return lab.run(*c,f);}
};
bool has(const std::vector<std::string>& v,const char* part){for(auto& l:v)if(l.find(part)!=std::string::npos)return true;return false;}
uint32_t bitsOf(float f){uint32_t b=0;std::memcpy(&b,&f,4);return b;}
}
int main(){
    // ---- the parser ----
    {const auto c=parse("prompt reg 1 9 0 0 0 S1","S1");
     CHECK(c&&c->verb==Verb::Reg&&c->id==1&&c->label==9&&c->arg4==0&&c->arg5==0&&!c->flag&&!c->place&&c->body==std::optional<uint32_t>(0)&&c->angleDeg==45);}
    {const auto c=parse("prompt reg 0x10 0x12 3 4 1 1.5 -2 3e1 angle 30 S1","S1");
     CHECK(c&&c->id==16&&c->label==0x12&&c->arg4==3&&c->arg5==4&&c->flag&&c->place&&(*c->place)[0]==1.5&&(*c->place)[1]==-2&&(*c->place)[2]==30&&!c->body&&c->angleDeg==30);}
    {const auto c=parse("prompt reg 2 9 0 0 1 body 3 angle 90 S1","S1");CHECK(c&&c->body==std::optional<uint32_t>(3)&&c->angleDeg==90&&!c->place);}
    {const auto c=parse("prompt reg 2 9 0 0 1 angle 20 S1","S1");CHECK(c&&c->body==std::optional<uint32_t>(0)&&c->angleDeg==20);}
    CHECK(!parse("prompt reg 1 9 0 0 0","S1"));                       // no stamp
    CHECK(!parse("prompt reg 1 9 0 0 0 S2","S1"));                    // another stamp
    CHECK(!parse("prompt reg 1 9 0 0 0 S1","")&&!parse("promptx reg 1 9 0 0 0 S1","S1"));
    CHECK(!parse("prompt reg 0 9 0 0 0 S1","S1"));                    // id 0
    CHECK(!parse("prompt reg 1 9 0 0 2 S1","S1"));                    // flag is 0 or 1
    CHECK(!parse("prompt reg 1 9 0 0 S1","S1")&&!parse("prompt reg 1 9 0 S1","S1"));
    CHECK(!parse("prompt reg 1 -9 0 0 0 S1","S1")&&!parse("prompt reg 1 4294967296 0 0 0 S1","S1")&&!parse("prompt reg 1 abc 0 0 0 S1","S1"));
    CHECK(parse("prompt reg 1 4294967295 0 0 0 S1","S1")&&parse("prompt reg 4294967295 0xffffffff 0 0 0 S1","S1")&&!parse("prompt reg 1 0x1ffffffff 0 0 0 S1","S1"));
    CHECK(!parse("prompt reg 1 9 0 0 0 1 2 S1","S1")&&!parse("prompt reg 1 9 0 0 0 1 2 x S1","S1")&&!parse("prompt reg 1 9 0 0 0 1 nan 3 S1","S1"));
    CHECK(!parse("prompt reg 1 9 0 0 0 1e400 2 3 S1","S1")&&!parse("prompt reg 1 9 0 0 0 2000000 2 3 S1","S1"));   // past the place bound
    CHECK(!parse("prompt reg 1 9 0 0 0 body S1","S1")&&!parse("prompt reg 1 9 0 0 0 body x S1","S1"));
    CHECK(!parse("prompt reg 1 9 0 0 0 angle 0 S1","S1")&&!parse("prompt reg 1 9 0 0 0 angle 181 S1","S1")&&!parse("prompt reg 1 9 0 0 0 angle S1","S1")&&parse("prompt reg 1 9 0 0 0 angle 180 S1","S1"));
    {const auto c=parse("prompt at 5 1 2 3 S1","S1");CHECK(c&&c->verb==Verb::At&&c->id==5&&c->place&&(*c->place)[2]==3);}
    {const auto c=parse("prompt at 5 body 1 S1","S1");CHECK(c&&c->verb==Verb::At&&c->body==std::optional<uint32_t>(1));}
    CHECK(!parse("prompt at 5 1 2 S1","S1")&&!parse("prompt at 5 S1","S1")&&!parse("prompt at 0 1 2 3 S1","S1"));
    {const auto c=parse("prompt clear 5 S1","S1");CHECK(c&&c->verb==Verb::Clear&&!c->all&&c->id==5);}
    {const auto c=parse("prompt clear all S1","S1");CHECK(c&&c->verb==Verb::Clear&&c->all);}
    CHECK(!parse("prompt clear S1","S1")&&!parse("prompt clear 0 S1","S1")&&!parse("prompt clear 1 2 S1","S1"));
    {const auto c=parse("prompt dump S1","S1");CHECK(c&&c->verb==Verb::Dump);CHECK(!parse("prompt dump 1 S1","S1"));}
    {const auto c=parse("prompt follow 5 1 S1","S1");CHECK(c&&c->verb==Verb::Follow&&!c->all&&c->id==5&&c->body==std::optional<uint32_t>(1));}
    {const auto c=parse("prompt follow off S1","S1");CHECK(c&&c->verb==Verb::Follow&&c->all);}
    CHECK(!parse("prompt follow 5 S1","S1")&&!parse("prompt follow S1","S1"));
    CHECK(!parse("prompt bogus S1","S1"));
    // ---- the gate ----
    {Gate g;CHECK(std::string(refusal(g)).find("puppet_probe")!=std::string::npos);g.lab=true;CHECK(!*refusal(g));g.release=true;CHECK(*refusal(g));}
    // ---- the block's bytes ----
    {const Block b=makeBlock({1.5,-2.25,30},45);
     double p[3];std::memcpy(p,b.data(),24);CHECK(p[0]==1.5&&p[1]==-2.25&&p[2]==30);
     for(size_t i=0x18;i<0x38;++i)CHECK(b[i]==0);
     uint32_t a=0;std::memcpy(&a,b.data()+0x38,4);CHECK(a==0x3f490fdb);
     for(size_t i=0x3c;i<0x40;++i)CHECK(b[i]==0);
     float f=0;std::memcpy(&f,b.data()+0x38,4);CHECK(std::fabs(f-0.7853982f)<1e-6f);
     const Block c=makeBlock({0,0,0},90);std::memcpy(&f,c.data()+0x38,4);CHECK(bitsOf(f)==bitsOf(1.5707964f));
     CHECK(b.size()==0x40);}
    // ---- the pins ----
    {Rig r;CHECK(check(r.s,Image).empty());
     r.w.put<uint8_t>(Image+RegisterRva+9,0xe8);CHECK(check(r.s,Image).find("register")!=std::string::npos);
     r.w.put<uint8_t>(Image+RegisterRva+9,0xe9);CHECK(check(r.s,Image).empty());
     r.w.put<uint8_t>(Image+UnregisterRva+1,0);CHECK(check(r.s,Image).find("unregister")!=std::string::npos);
     r.w.put<uint8_t>(Image+UnregisterRva+1,0xdb);
     r.w.put<uint64_t>(Image+PlayerSystemGlobal,0);CHECK(!check(r.s,Image).empty());
     const auto out=r.say("prompt reg 1 9 0 0 0",r.frame());CHECK(has(out,"refused")&&has(out,"function check failed")&&r.regs==0);}
    // ---- reg, the list and the block ----
    {Rig r;const auto f=r.frame();
     auto out=r.say("prompt reg 1 9 0 0 0",f);
     CHECK(out.size()==1&&has(out,"PROMPT reg ok id=1")&&r.regs==1&&r.w.count()==1&&r.w.idAt(0)==1&&r.lab.records()==1);
     const uint64_t rec=ArrayAt;
     CHECK(r.w.get<double>(rec+RecPlace)==10&&r.w.get<double>(rec+RecPlace+8)==20&&std::fabs(r.w.get<double>(rec+RecPlace+16)-31.2)<1e-9);   // body 0 at chest height
     CHECK(r.w.get<uint32_t>(rec+RecAngle)==0x3f490fdb&&r.w.get<uint32_t>(rec+RecLabel)==9&&r.w.get<uint8_t>(rec+RecFlag)==0);
     const Block* kept=r.lab.block(1);CHECK(kept&&kept==r.blocks[0]);   // the mod's block outlives the call
     double p[3];std::memcpy(p,kept->data(),24);CHECK(p[0]==10&&std::fabs(p[2]-31.2)<1e-9);
     out=r.say("prompt reg 2 0x12 7 8 1 5 6 7 angle 20",f);
     CHECK(has(out,"reg ok id=2")&&r.w.count()==2&&r.w.get<uint32_t>(ArrayAt+RecordSize+RecLabel)==0x12&&r.w.get<uint32_t>(ArrayAt+RecordSize+RecArg4)==7&&r.w.get<uint32_t>(ArrayAt+RecordSize+RecArg5)==8&&r.w.get<uint8_t>(ArrayAt+RecordSize+RecFlag)==1);
     CHECK(r.w.get<double>(ArrayAt+RecordSize+RecPlace+16)==7);        // an explicit place is taken as given
     CHECK(std::fabs(r.w.get<float>(ArrayAt+RecordSize+RecAngle)-0.34906584f)<1e-6f);
     out=r.say("prompt reg 1 9 0 0 0",f);CHECK(has(out,"refused")&&has(out,"already registered")&&r.w.count()==2);   // the same id twice
     out=r.say("prompt reg 3 9 0 0 0 body 5",f);CHECK(has(out,"refused")&&has(out,"no drawn other-player body 5")&&r.w.count()==2);
     r.w.add(r.lab.block(1),99,1,0,0,false);                           // a record of the game's own
     out=r.say("prompt reg 99 9 0 0 0",f);CHECK(has(out,"refused")&&has(out,"already in the game's list")&&r.lab.records()==2);
     out=r.say("prompt clear 99",f);CHECK(has(out,"refused")&&has(out,"never removed")&&r.w.count()==3&&r.unregs==0);   // the game's own is never removed
     out=r.say("prompt clear 1",f);CHECK(has(out,"clear ok id=1")&&r.w.count()==2&&r.lab.records()==1&&r.unregs==1);
     out=r.say("prompt clear all",f);CHECK(has(out,"clear all ok")&&r.lab.records()==0&&r.w.count()==1&&r.w.idAt(0)==99);}
    // ---- the limit ----
    {Rig r;const auto f=r.frame();
     for(unsigned i=1;i<=MaxMine;++i)CHECK(has(r.say("prompt reg "+std::to_string(i)+" 9 0 0 0",f),"reg ok"));
     CHECK(r.lab.records()==MaxMine);
     const auto out=r.say("prompt reg 100 9 0 0 0",f);CHECK(has(out,"refused")&&has(out,"more than 16")&&r.lab.records()==MaxMine&&r.w.count()==int(MaxMine));
     CHECK(has(r.say("prompt clear 3",f),"clear ok")&&has(r.say("prompt reg 100 9 0 0 0",f),"reg ok"));}
    // ---- at: unregister, then register again ----
    {Rig r;const auto f=r.frame();r.say("prompt reg 1 9 4 5 1 1 2 3 angle 60",f);r.say("prompt reg 2 9 0 0 0 7 8 9",f);
     const int regs=r.regs,unregs=r.unregs;
     auto out=r.say("prompt at 1 10 11 12",f);
     CHECK(has(out,"at ok id=1")&&has(out,"unregister then register again")&&r.regs==regs+1&&r.unregs==unregs+1&&r.w.count()==2);
     int at=-1;for(int i=0;i<2;++i)if(r.w.idAt(i)==1)at=i;CHECK(at>=0);
     const uint64_t rec=ArrayAt+uint64_t(at)*RecordSize;
     CHECK(r.w.get<double>(rec+RecPlace)==10&&r.w.get<double>(rec+RecPlace+16)==12&&r.w.get<uint32_t>(rec+RecLabel)==9&&r.w.get<uint32_t>(rec+RecArg4)==4&&r.w.get<uint32_t>(rec+RecArg5)==5&&r.w.get<uint8_t>(rec+RecFlag)==1);
     CHECK(std::fabs(r.w.get<float>(rec+RecAngle)-1.0471976f)<1e-6f);   // the cone it was registered with
     out=r.say("prompt at 1 body 1",f);CHECK(has(out,"at ok")&&std::fabs(r.w.get<double>(ArrayAt+uint64_t(r.w.idAt(0)==1?0:1)*RecordSize+RecPlace+16)-61.2)<1e-9);
     out=r.say("prompt at 5 1 2 3",f);CHECK(has(out,"refused")&&has(out,"not one this tool made"));
     out=r.say("prompt at 1 body 9",f);CHECK(has(out,"refused")&&has(out,"no drawn other-player body 9")&&r.w.count()==2);}
    // ---- follow ----
    {Rig r;auto f=r.frame();r.say("prompt reg 1 9 0 0 0 0 0 0",f);
     auto out=r.say("prompt follow 1 1",f);CHECK(has(out,"follow ok"));
     CHECK(r.say("prompt follow 7 1",f)[0].find("refused")!=std::string::npos&&r.say("prompt follow 1 8",f)[0].find("refused")!=std::string::npos);
     int regs=r.regs;out=r.lab.frame(f);CHECK(out.empty()&&r.regs==regs+1&&r.w.count()==1&&r.w.get<double>(ArrayAt+RecPlace)==40);   // moved to body 1
     regs=r.regs;out=r.lab.frame(f);CHECK(out.empty()&&r.regs==regs);   // a body that stands still costs nothing
     f.bodies[1][0]+=0.01;r.lab.frame(f);CHECK(r.regs==regs);           // under the move threshold
     f.bodies[1][0]+=3;out=r.lab.frame(f);CHECK(r.regs==regs+1&&std::fabs(r.w.get<double>(ArrayAt+RecordSize*0+RecPlace)-43.01)<1e-9);
     f.bodies.resize(1);out=r.lab.frame(f);CHECK(out.size()==1&&has(out,"not drawn")&&r.w.count()==1);   // the body is gone: the record stays, once
     out=r.lab.frame(f);CHECK(out.empty());
     f.bodies={{1,1,1},{2,2,2}};r.lab.frame(f);CHECK(r.w.get<double>(ArrayAt+RecPlace)==2);
     out=r.say("prompt follow off",f);CHECK(has(out,"follow off ok"));regs=r.regs;f.bodies[1][0]+=9;r.lab.frame(f);CHECK(r.regs==regs);}
    // ---- refusals ----
    {Rig r;
     auto out=r.say("prompt reg 1 9 0 0 0",r.frame(7,false));CHECK(has(out,"refused")&&has(out,"not in game")&&r.regs==0);
     out=r.say("prompt dump",r.frame(7,false));CHECK(has(out,"not in game"));
     out=r.say("prompt reg 1 9 0 0 0",r.frame(0,true));CHECK(has(out,"not in game")&&r.regs==0);
     Frame none=r.frame();none.s=nullptr;out=r.say("prompt reg 1 9 0 0 0",none);CHECK(has(out,"refused")&&r.regs==0);
     Lab unbound;out=unbound.run(*parse("prompt dump S1","S1"),r.frame());CHECK(has(out,"refused"));
     Frame empty=r.frame();empty.bodies.clear();out=r.say("prompt reg 1 9 0 0 0",empty);CHECK(has(out,"refused")&&has(out,"no drawn other-player body 0")&&r.regs==0);
     out=r.say("prompt reg 1 9 0 0 0 1 2 3",empty);CHECK(has(out,"reg ok"));   // an explicit place needs no body
     // the call returns but the game's list does not take it (a game that ignores the register)
     Rig dead;dead.lab.bind([&]{Native n;n.registerInfo=[](const Block*,uint32_t,uint32_t,uint32_t,uint32_t,bool){};n.unregisterInfo=[](uint32_t){};return n;}());
     out=dead.say("prompt reg 1 9 0 0 0",dead.frame());CHECK(has(out,"refused")&&has(out,"not in the game's list")&&dead.lab.records()==0);
     // a list that does not read as a list
     r.w.put<int32_t>(System+ListCount,-5);out=r.say("prompt reg 5 9 0 0 0",r.frame());CHECK(has(out,"refused"));
     r.w.put<int32_t>(System+ListCount,0);}
    // ---- dump ----
    {Rig r;auto f=r.frame();r.say("prompt reg 1 9 4 5 1 1 2 3",f);
     auto out=r.say("prompt dump",f);
     CHECK(has(out,"dump list count=1")&&has(out,"rec 0 id=1 (mine)")&&has(out,"label=9")&&has(out,"arg4=4")&&has(out,"arg5=5")&&has(out,"flag55=1")&&has(out,"angle=45.000deg")&&has(out,"at (1.000,2.000,3.000)"));
     CHECK(has(out,"selected record=0x0 (none)")&&has(out,"selections=0"));
     r.w.put<uint64_t>(Action+ActRecord,ArrayAt);r.w.put<uint32_t>(Action+ActLabel,9);r.w.put<uint32_t>(Action+ActArg4,4);r.w.put<uint32_t>(Action+ActSelectCount,17);
     out=r.say("prompt dump",f);CHECK(has(out,"list index 0 id=1")&&has(out,"label=9")&&has(out,"selections=17"));
     r.w.put<uint64_t>(Action+ActRecord,ArrayAt+0x1234);out=r.say("prompt dump",f);CHECK(has(out,"(not in the list)"));
     r.w.put<uint64_t>(Action,Image+0x1234);out=r.say("prompt dump",f);CHECK(has(out,"action object not reached")&&has(out,"list above is all")&&has(out,"rec 0 id=1"));   // the list alone
     r.w.put<uint64_t>(Action,Image+ActionVtable);r.w.put<uint64_t>(State,0);out=r.say("prompt dump",f);CHECK(has(out,"not reached")&&has(out,"DSPlayerState"));
     r.w.put<uint64_t>(State,Image+StateVtable);r.w.put<uint64_t>(Controller,1);out=r.say("prompt dump",f);CHECK(has(out,"not reached"));
     r.w.put<uint64_t>(Controller,Image+ControllerVtable);
     Frame noPorter=f;noPorter.porter=0;out=r.say("prompt dump",noPorter);CHECK(has(out,"not reached")&&has(out,"no porter entity"));
     // a long list shows its first MaxDump records
     Rig big;const Block blank{};for(uint32_t i=1;i<=40;++i)big.w.add(&blank,1000+i,1,0,0,false);
     out=big.say("prompt dump",big.frame());CHECK(has(out,"count=40")&&has(out,"first 32 shown")&&has(out,"rec 31 id=1032")&&!has(out,"rec 32 "));}
    // ---- a world change ----
    {Rig r;auto f=r.frame(7);r.say("prompt reg 1 9 0 0 0",f);r.say("prompt reg 2 9 0 0 0",f);
     auto out=r.lab.frame(f);CHECK(out.empty()&&r.lab.records()==2);
     out=r.lab.frame(r.frame(8));CHECK(has(out,"dropped 2")&&has(out,"2 unregistered")&&r.lab.records()==0&&r.w.count()==0&&r.unregs==2);   // the game is still there: unregistered
     r.say("prompt reg 1 9 0 0 0",r.frame(8));
     out=r.lab.frame(r.frame(8,false));CHECK(has(out,"dropped 1")&&has(out,"1 forgotten")&&r.lab.records()==0&&r.w.count()==1);   // the game is not in play: forgotten, not called
     r.w.remove(1);
     r.say("prompt reg 1 9 0 0 0",r.frame(8));r.say("prompt reg 2 9 0 0 0",r.frame(8));r.w.remove(1);   // one already gone with the world
     out=r.lab.frame(r.frame(9));CHECK(has(out,"dropped 2")&&has(out,"1 unregistered")&&has(out,"1 forgotten")&&r.w.count()==0);
     out=r.say("prompt reg 3 9 0 0 0",r.frame(9));CHECK(has(out,"reg ok"));
     out=r.say("prompt dump",r.frame(10));CHECK(has(out,"dropped 1"));   // a verb in the next world drops the old record first
     CHECK(r.lab.records()==0);
     // the game's check failing on the world change forgets and never calls
     Rig g;g.say("prompt reg 1 9 0 0 0",g.frame(1));const int u=g.unregs;g.w.put<uint8_t>(Image+RegisterRva,0);
     out=g.lab.frame(g.frame(2));CHECK(has(out,"1 forgotten")&&g.unregs==u&&g.lab.records()==0);}
    if(failures){std::fprintf(stderr,"promptlab: %d failure(s)\n",failures);return 1;}
    std::puts("promptlab tests ok");return 0;
}
