// The interaction-prompt lab verb (promptlab.h) on fake memory: the parser, the 0x40-byte block's bytes, the pins, the
// register/move/clear/dump/follow state machine against a fake player system that copies a record as 0x26e9ae0 does, the
// refusals, and what a world change does. One mutant per protection (Makefile PROMPTLAB_MUTANTS).
#include "../common/ownkeys.h"
#include "promptlab.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <limits>
#include <vector>
#include "../common/test_support.h"
#include "xboxpins_test.h"
#include "fakexbox.h"
using namespace mod::promptlab;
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
        bytes(ProjectRva,ProjectBytes,sizeof ProjectBytes);bytes(RegisterRva,RegisterBytes,sizeof RegisterBytes);bytes(UnregisterRva,UnregisterBytes,sizeof UnregisterBytes);
        put<uint64_t>(Image+mod::game::DSPlayerSystem::Slot,System);put<int32_t>(System+ListCount,0);put<int32_t>(System+ListCapacity,64);put<uint64_t>(System+ListArray,ArrayAt);
        put<uint64_t>(ArrayAt,0);   // a page that reads
        put<uint64_t>(Porter+PorterController,Controller);put<uint64_t>(Controller,Image+mod::game::DSPlayerController::Vtable);put<uint64_t>(Controller+ControllerState,State);
        put<uint64_t>(State,Image+mod::game::DSPlayerState::Vtable);put<uint64_t>(State+StateAction,Action);put<uint64_t>(Action,Image+ActionVtable);}
    int32_t count(){return get<int32_t>(System+ListCount);}
    uint32_t idAt(int i){return get<uint32_t>(ArrayAt+uint64_t(i)*RecordSize);}
    // 0x26e9ae0: a second register of an id does nothing; the block's first 24 bytes go to +0x08, its +0x38 to +0x40, the limit +0x50 starts at 45 degrees.
    void add(const Block* b,uint32_t id,uint32_t slot,uint32_t label,uint32_t a5,bool flag){
        for(int i=0;i<count();++i)if(idAt(i)==id)return;
        const uint64_t r=ArrayAt+uint64_t(count())*RecordSize;
        for(size_t i=0;i<RecordSize;++i)put<uint8_t>(r+i,0);
        put<uint32_t>(r+RecId,id);for(size_t i=0;i<24;++i)put<uint8_t>(r+RecPlace+i,(*b)[i]);for(size_t i=0;i<4;++i)put<uint8_t>(r+RecAngle+i,(*b)[BlockAngle+i]);
        put<uint32_t>(r+RecSlot,slot);put<uint32_t>(r+RecLabel,label);put<uint32_t>(r+RecLimit,0x3f490fdb);put<uint8_t>(r+RecFlag,flag?1:0);put<uint32_t>(r+RecArg5,a5);
        put<int32_t>(System+ListCount,count()+1);}
    // 0x26ead80: the record found is replaced by the last one.
    void remove(uint32_t id){
        for(int i=0;i<count();++i)if(idAt(i)==id){
            const int last=count()-1;if(i!=last)for(size_t k=0;k<RecordSize;++k)put<uint8_t>(ArrayAt+uint64_t(i)*RecordSize+k,get<uint8_t>(ArrayAt+uint64_t(last)*RecordSize+k));
            put<int32_t>(System+ListCount,last);return;}}
};
struct Rig {
    World w;Lab lab;int regs=0,unregs=0,writes=0;bool writable=true;bool projectResult=true;float projectMax=0.5f;std::vector<const Block*> blocks;std::vector<std::array<double,3>> projected;
    Rig(){w.game();Native n;
        n.registerInfo=[this](const Block* b,uint32_t id,uint32_t sl,uint32_t l,uint32_t a5,bool f){++regs;blocks.push_back(b);w.add(b,id,sl,l,a5,f);};
        n.unregisterInfo=[this](uint32_t id){++unregs;w.remove(id);};
        n.writeF32=[this](uint64_t at,float v){++writes;if(!writable||!w.pages.count(at&~0xfffULL))return false;w.put<float>(at,v);return true;};
        n.project=[this](const Vec3& p,float limit,float* max){projected.push_back(p);if(limit!=0.8f)return false;*max=projectMax;return projectResult;};
        lab.bind(n);}
    mod::discovery::Sampler s=w.sampler();
    Frame frame(uint64_t world=7,bool inWorld=true){Frame f;f.s=&s;f.base=Image;f.world=world;f.porter=Porter;f.inWorld=inWorld;f.bodies={{10,20,30},{40,50,60}};return f;}
    std::vector<std::string> say(const std::string& line,const Frame& f){
        const auto c=parse(line+" S1","S1");if(!c){return {"PARSE FAILED: "+line};}
        return lab.run(*c,f);}
};
// ---- the direct HUD row's fake game ----
constexpr uint64_t HudU=0x36000000ULL,HudA=0x37000000ULL,PadOp=0x38000000ULL,InBlock=0x39000000ULL,Device=0x3a000000ULL;
// The label table at P+0x173f4 (research round 2): label of each internal action.
const uint32_t LabelTable[PadTableLen]={
    0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f, 0x10,0x11,0x1b,0x00,0x00,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1a,0x1c,0x1d,
    0x1e,0x1f,0x20,0x21,0x22,0x23,0x24,0x25,0x26,0x27,0x28,0x29,0x2a,0xb7,0x2b,0x2c, 0x2d,0x2e,0x2f,0x8e,0x30,0x31,0x32,0x33,0x34,0x35,0x36,0x37,0x60,0x38,0x39,0x3a,
    0x3b,0x3c,0x3d,0x3e,0x3f,0x40,0x41,0x42,0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4a, 0x4b,0x4c,0x4d,0x4e,0x4f,0x50,0x51,0x52,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,
    0x5b,0x6c,0x6d,0x5c,0x5d,0x5e,0x5f,0x61,0x62,0x63,0x64,0x65,0x66,0x67,0x68,0x69, 0x6a,0x6b,0x6f,0x70,0x71,0x72,0x73,0x6e,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x7b,
    0x7c,0x7d,0x7e,0x7f,0x80,0x81,0x82,0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8a,0xa0, 0xa1,0xa2,0x32,0xa3,0x8b,0x8c,0x8d,0x8f,0x90,0x91,0x92,0x93,0x94,0x95,0x96,0x97,
    0x98,0x99,0x9a,0x9b,0x9c,0x9d,0x9e,0x9f,0xa4,0xa5,0xa6,0xa7,0xa8,0xa9,0xaa,0xab, 0xac,0xad,0xae,0xaf,0xb0,0xb1,0xb2,0xb3,0xb4,0xb5,0xb6,0xb8,0xb9,0xba,0xbb,0xbd,
    0xbe,0xbf,0xc0,0xc1,0xc2,0xc3,0xc4,0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xcb,0xcc,0xcd, 0xce,0xcf,0xd0,0xd1,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,0xdb,0xdc,0xdd,
    0xde,0xdf,0xe0,0xe1,0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8};
struct RowRig {
    World w;RowBoard board;RowShow show;RowNative nat;int adds=0,removes=0,badIndex=0;uint32_t gen=1;
    mod::discovery::Sampler s=w.sampler();
    uint64_t row(int i){return HudA+RowsAt+RowStride*uint64_t(i);}
    void clearRow(int i){
        for(uint64_t k=0;k<RowStride;++k)w.put<uint8_t>(row(i)+k,0);
        for(uint64_t d:{RowDesc1,RowDesc2}){w.put<uint8_t>(row(i)+d,SourceNone);w.put<uint32_t>(row(i)+d+4,FunctionNone);}}
    // A native row the producer drew: token, action, label and the active byte.
    void native(int i,uint32_t token,uint32_t action=1,uint32_t label=2){clearRow(i);w.put<uint32_t>(row(i)+RowToken,token);w.put<uint32_t>(row(i)+RowAction,action);w.put<uint32_t>(row(i)+RowLabelAt,label);w.put<uint8_t>(row(i)+RowActive,1);}
    // The producer: it draws `n` native rows (tokens 100+i) and clears every other row.
    void producer(int n){for(int i=0;i<RowCount;++i){if(i<n)native(i,100u+uint32_t(i));else clearRow(i);}}
    void game(){
        w.bytes(RowSite-7,RowSiteBytes,sizeof RowSiteBytes);
        {const uint8_t pad[12]={0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc};w.bytes(RowStub,pad,12);}
        w.bytes(RowProducer,RowProducerBytes,sizeof RowProducerBytes);w.bytes(RowAdd,RowAddBytes,sizeof RowAddBytes);
        w.bytes(RowAvail,RowAvailBytes,sizeof RowAvailBytes);w.bytes(RowExec,RowExecBytes,sizeof RowExecBytes);w.bytes(RowFeedback,RowFeedbackBytes,sizeof RowFeedbackBytes);
        w.bytes(RowProgress,RowProgressBytes,sizeof RowProgressBytes);w.bytes(RowRemove,RowRemoveBytes,sizeof RowRemoveBytes);
        w.put<uint64_t>(Image+HudGlobal,HudU);w.put<uint64_t>(HudU+HudActionSource,HudA);w.put<int32_t>(HudA+ActSpecialMode,0);
        for(int i=0;i<RowCount;++i)clearRow(i);
        w.put<uint64_t>(PadOp+PadInput,InBlock);w.put<uint8_t>(InBlock+PlayByte,1);w.put<uint64_t>(InBlock+InputDevice,Device);w.put<uint8_t>(Device+InputSourceAt,3);
        for(size_t k=0;k<PadTableLen;++k)w.put<uint32_t>(PadOp+PadTable+4*k,LabelTable[k]);
        // The game's helpers as the bytes pinned in the header do them (the adder refuses special mode and an index outside 0..7).
        nat.add=[this](uint64_t A,int i,const Header& h){++adds;if(i<0||i>=RowCount){++badIndex;return;}if(w.get<int32_t>(A+ActSpecialMode)!=0)return;
            for(size_t k=0;k<HeaderSize;++k){w.put<uint8_t>(row(i)+k,h[k]);}
            w.put<uint8_t>(row(i)+RowActive,1);};
        nat.available=[this](uint64_t,int i,uint8_t v){if(i>=0&&i<RowCount)w.put<uint8_t>(row(i)+RowAvailable,v);};
        nat.executed=[this](uint64_t,int i,uint8_t v){if(i>=0&&i<RowCount)w.put<uint8_t>(row(i)+RowExecuted,v);};
        nat.feedback=[this](uint64_t,int i,uint8_t v){if(i>=0&&i<RowCount)w.put<uint8_t>(row(i)+RowFeedbackAt,v);};
        nat.progress=[this](uint64_t,int i,float v){if(i>=0&&i<RowCount)w.put<float>(row(i)+RowProgressAt,v);};
        nat.remove=[this](uint64_t,int i){++removes;if(i>=0&&i<RowCount)clearRow(i);};}
    RowRig(){game();}
    RowRequest request(bool gated=false){RowRequest q;q.on=true;q.label=9;q.function=0xf3;q.gen=gen;q.gated=gated;q.body=0;q.range=5;return q;}
    RowPicture picture(){RowPicture p;p.play=true;p.world=7;p.porterOk=true;p.pos={0,0,0};p.fwd[0]=1;p.fwd[1]=0;p.bodies=1;p.at[0]={3,0,0};return p;}
    // One frame: the producer's rows (unless it is told not to), then the mod's step; the events it raised.
    std::vector<RowEvent> step(const RowRequest& q,const RowPicture& p,int native=0,bool producerRuns=true){
        if(producerRuns)producer(native);
        show.step(s,Image,PadOp,q,p,nat,board);std::vector<RowEvent> ev;RowEvent e;while(board.pop(e))ev.push_back(e);return ev;}
    uint32_t tokenAt(int i){return w.get<uint32_t>(row(i)+RowToken);}
    uint8_t activeAt(int i){return w.get<uint8_t>(row(i)+RowActive);}
    int mine(){int n=0;for(int i=0;i<RowCount;++i)if(activeAt(i)&&tokenAt(i)==ModToken)++n;return n;}
};
bool evHas(const std::vector<RowEvent>& v,RowEvent::Kind k,const char* part){for(auto& e:v)if(e.kind==k&&std::string(e.why).find(part)!=std::string::npos)return true;return false;}
bool has(const std::vector<std::string>& v,const char* part){for(auto& l:v)if(l.find(part)!=std::string::npos)return true;return false;}
uint32_t bitsOf(float f){uint32_t b=0;std::memcpy(&b,&f,4);return b;}
}
int main(){
    // ---- the parser ----
    {const auto c=parse("prompt reg 1 3 9 0 0 S1","S1");
     CHECK(c&&c->verb==Verb::Reg&&c->id==1&&c->slot==3&&c->label==9&&c->arg5==0&&!c->flag&&!c->place&&c->body==std::optional<uint32_t>(0)&&c->angleDeg==45);}
    {const auto c=parse("prompt reg 0x10 0x12 3 4 1 1.5 -2 3e1 angle 30 S1","S1");
     CHECK(c&&c->id==16&&c->slot==0x12&&c->label==3&&c->arg5==4&&c->flag&&c->place&&(*c->place)[0]==1.5&&(*c->place)[1]==-2&&(*c->place)[2]==30&&!c->body&&c->angleDeg==30);}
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
    {CHECK(mod::xboxpins::problems({unregisterPin()}).empty());
     auto img=std::make_unique<mod::fakexbox::Image>();img->put(unregisterPin());
     CHECK(mod::codepins::differs(img->sampler,unregisterPin()).empty());
     img->mem[img->build(unregisterPin().rva)]=0xe9;   // the pinned build's first byte is not this build's
     CHECK(!mod::codepins::differs(img->sampler,unregisterPin()).empty());}
    // The Xbox build's player-action object has its own vtable (0x4484c98): taken there, refused with the pinned build's place.
    {auto img=std::make_unique<mod::fakexbox::Image>();const uint64_t at=img->at_;const auto& b=img->sampler.base;
     auto W=[&](uint64_t a,uint64_t v){for(unsigned i=0;i<8;++i)img->mem[a-at+i]=uint8_t(v>>(8*i));};
     constexpr uint64_t porter=0x6000000,ctl=0x6100000,st=0x6200000,act=0x6300000;
     W(at+porter+PorterController,at+ctl);W(at+ctl,b+mod::game::DSPlayerController::Vtable);W(at+ctl+ControllerState,at+st);
     W(at+st,b+mod::game::DSPlayerState::Vtable);W(at+st+StateAction,at+act);
     std::string why;W(at+act,at+0x4484c98);CHECK(actionObject(img->sampler,b,at+porter,why)==at+act);
     W(at+act,b+ActionVtable);CHECK(!actionObject(img->sampler,b,at+porter,why)&&!why.empty());}
    {Rig r;CHECK(check(r.s,Image).empty());
     r.w.put<uint8_t>(Image+RegisterRva+9,0xe8);CHECK(check(r.s,Image).find("register")!=std::string::npos);
     r.w.put<uint8_t>(Image+RegisterRva+9,0xe9);CHECK(check(r.s,Image).empty());
     r.w.put<uint8_t>(Image+UnregisterRva+1,0);CHECK(check(r.s,Image).find("unregister")!=std::string::npos);
     r.w.put<uint8_t>(Image+UnregisterRva+1,0xdb);
     r.w.put<uint64_t>(Image+mod::game::DSPlayerSystem::Slot,0);CHECK(!check(r.s,Image).empty());
     const auto out=r.say("prompt reg 1 9 0 0 0",r.frame());CHECK(has(out,"refused")&&has(out,"function check failed")&&r.regs==0);}
    // ---- reg, the list and the block ----
    {Rig r;const auto f=r.frame();
     auto out=r.say("prompt reg 1 9 0 0 0",f);
     CHECK(out.size()==1&&has(out,"PROMPT reg ok id=1")&&r.regs==1&&r.w.count()==1&&r.w.idAt(0)==1&&r.lab.records()==1);
     const uint64_t rec=ArrayAt;
     CHECK(r.w.get<double>(rec+RecPlace)==10&&r.w.get<double>(rec+RecPlace+8)==20&&std::fabs(r.w.get<double>(rec+RecPlace+16)-31.2)<1e-9);   // body 0 at chest height
     CHECK(r.w.get<uint32_t>(rec+RecAngle)==0x3f490fdb&&r.w.get<uint32_t>(rec+RecLimit)==0x3f490fdb&&r.w.get<uint32_t>(rec+RecSlot)==9&&r.w.get<uint32_t>(rec+RecLabel)==0&&r.w.get<uint8_t>(rec+RecFlag)==0&&r.writes==0);   // the default cone is the game's own: no write
     const Block* kept=r.lab.block(1);CHECK(kept&&kept==r.blocks[0]);   // the mod's block outlives the call
     double p[3];std::memcpy(p,kept->data(),24);CHECK(p[0]==10&&std::fabs(p[2]-31.2)<1e-9);
     out=r.say("prompt reg 2 0x12 7 8 1 5 6 7 angle 20",f);
     CHECK(has(out,"reg ok id=2")&&has(out,"slot=18 label=7 arg5=8 flag=1")&&has(out,"limit=20.000deg")&&r.w.count()==2&&r.w.get<uint32_t>(ArrayAt+RecordSize+RecSlot)==0x12&&r.w.get<uint32_t>(ArrayAt+RecordSize+RecLabel)==7&&r.w.get<uint32_t>(ArrayAt+RecordSize+RecArg5)==8&&r.w.get<uint8_t>(ArrayAt+RecordSize+RecFlag)==1);
     CHECK(r.w.get<double>(ArrayAt+RecordSize+RecPlace+16)==7);        // an explicit place is taken as given
     CHECK(std::fabs(r.w.get<float>(ArrayAt+RecordSize+RecLimit)-0.34906584f)<1e-6f&&r.writes==1);   // the selector's limit (+0x50) is the cone
     CHECK(r.w.get<uint32_t>(ArrayAt+RecordSize+RecAngle)==0x3f490fdb);                              // the copied input angle (+0x40) is not touched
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
     CHECK(r.w.get<double>(rec+RecPlace)==10&&r.w.get<double>(rec+RecPlace+16)==12&&r.w.get<uint32_t>(rec+RecSlot)==9&&r.w.get<uint32_t>(rec+RecLabel)==4&&r.w.get<uint32_t>(rec+RecArg5)==5&&r.w.get<uint8_t>(rec+RecFlag)==1);
     CHECK(std::fabs(r.w.get<float>(rec+RecLimit)-1.0471976f)<1e-6f&&r.w.get<uint32_t>(rec+RecAngle)==0x3f490fdb);   // the cone it was registered with, written again after the move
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
     CHECK(has(out,"dump list count=1")&&has(out,"rec 0 id=1 (mine)")&&has(out,"slot=9")&&has(out,"label=4")&&has(out,"arg5=5")&&has(out,"flag55=1")&&has(out,"limit=45.000deg")&&has(out,"copied-angle=45.000deg")&&has(out,"at (1.000,2.000,3.000)"));
     CHECK(has(out,"selected record=0x0 (none)")&&has(out,"selections=0"));
     r.w.put<uint64_t>(Action+ActRecord,ArrayAt);r.w.put<uint32_t>(Action+ActSlot,3);r.w.put<uint32_t>(Action+ActAction,9);r.w.put<uint32_t>(Action+ActSelectCount,17);
     out=r.say("prompt dump",f);CHECK(has(out,"list index 0 id=1")&&has(out,"slot=3 action=9")&&has(out,"selections=17"));
     r.w.put<uint64_t>(Action+ActRecord,ArrayAt+0x1234);out=r.say("prompt dump",f);CHECK(has(out,"(not in the list)"));
     r.w.put<uint64_t>(Action,Image+0x1234);out=r.say("prompt dump",f);CHECK(has(out,"action object not reached")&&has(out,"list above is all")&&has(out,"rec 0 id=1"));   // the list alone
     r.w.put<uint64_t>(Action,Image+ActionVtable);r.w.put<uint64_t>(State,0);out=r.say("prompt dump",f);CHECK(has(out,"not reached")&&has(out,"DSPlayerState"));
     r.w.put<uint64_t>(State,Image+mod::game::DSPlayerState::Vtable);r.w.put<uint64_t>(Controller,1);out=r.say("prompt dump",f);CHECK(has(out,"not reached"));
     r.w.put<uint64_t>(Controller,Image+mod::game::DSPlayerController::Vtable);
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
    // ---- reg's numbers: the special id, the slot and the label ----
    {Rig r;const auto f=r.frame();
     auto out=r.say("prompt reg 0x265fb434 3 9 0 1",f);CHECK(has(out,"refused")&&has(out,"cargo")&&r.regs==0&&r.w.count()==0&&r.lab.records()==0);
     out=r.say("prompt reg 643806260 3 9 0 1",f);CHECK(has(out,"refused")&&has(out,"cargo")&&r.regs==0);   // the same id in decimal
     out=r.say("prompt reg 0x265fb435 3 9 0 1",f);CHECK(has(out,"reg ok"));                            // its neighbour is an ordinary id
     out=r.say("prompt reg 2 0x4a 9 0 1",f);CHECK(has(out,"refused")&&has(out,"not a pad-action slot")&&r.w.count()==1);
     out=r.say("prompt reg 2 0xffffffff 9 0 1",f);CHECK(has(out,"refused")&&r.w.count()==1);
     out=r.say("prompt reg 2 0x49 9 0 1",f);CHECK(has(out,"reg ok id=2")&&r.w.get<uint32_t>(ArrayAt+RecordSize+RecSlot)==0x49);
     out=r.say("prompt reg 3 3 0xe9 0 1",f);CHECK(has(out,"refused")&&has(out,"label table")&&r.w.count()==2);
     out=r.say("prompt reg 3 3 0xbc 0 1",f);CHECK(has(out,"refused")&&has(out,"label table")&&r.w.count()==2);
     out=r.say("prompt reg 3 3 0xbb 0 1",f);CHECK(has(out,"reg ok id=3"));
     out=r.say("prompt reg 4 3 0xe8 0 1",f);CHECK(has(out,"reg ok id=4"));
     out=r.say("prompt reg 5 3 0 0 1",f);CHECK(has(out,"reg ok id=5"));                                // label 0 is accepted (it draws no row)
     // refused before the game is looked at: the special id stays refused outside the game too
     out=r.say("prompt reg 0x265fb434 3 9 0 1",r.frame(7,false));CHECK(has(out,"cargo")&&r.regs==5);
     CHECK(validate(*parse("prompt reg 1 3 9 0 1 S1","S1")).empty()&&!validate(*parse("prompt reg 0x265fb434 3 9 0 1 S1","S1")).empty()&&validate(*parse("prompt dump S1","S1")).empty());}
    // ---- the cone goes to the limit field ----
    {Rig r;const auto f=r.frame();
     auto out=r.say("prompt reg 1 3 9 0 1 1 2 3 angle 90",f);
     CHECK(has(out,"reg ok")&&std::fabs(r.w.get<float>(ArrayAt+RecLimit)-1.5707964f)<1e-6f&&r.w.get<uint32_t>(ArrayAt+RecAngle)==0x3f490fdb&&r.writes==1);
     out=r.say("prompt dump",f);CHECK(has(out,"limit=90.000deg")&&has(out,"copied-angle=45.000deg"));
     out=r.say("prompt at 1 4 5 6",f);CHECK(has(out,"at ok")&&r.writes==2&&std::fabs(r.w.get<float>(ArrayAt+RecLimit)-1.5707964f)<1e-6f);   // a moved record gets the cone again
     auto g=r.frame();g.bodies={{0,0,0}};out=r.say("prompt follow 1 0",g);CHECK(has(out,"follow ok"));
     g.bodies[0][0]+=5;out=r.lab.frame(g);CHECK(out.empty()&&r.writes==3&&std::fabs(r.w.get<float>(ArrayAt+RecLimit)-1.5707964f)<1e-6f);   // and a followed one
     // memory that cannot be written: the record is unregistered again
     Rig u;u.writable=false;out=u.say("prompt reg 1 3 9 0 1 1 2 3 angle 30",u.frame());
     CHECK(has(out,"refused")&&has(out,"cone could not be written")&&u.w.count()==0&&u.lab.records()==0&&u.unregs==1);
     u.writable=true;out=u.say("prompt reg 1 3 9 0 1 1 2 3 angle 30",u.frame());CHECK(has(out,"reg ok"));u.writable=false;
     out=u.say("prompt at 1 7 8 9",u.frame());CHECK(has(out,"refused")&&has(out,"cone")&&u.w.count()==0&&u.lab.records()==0);
     // a record the list does not hold after the call: no cone can be written
     Rig dead;dead.lab.bind([&]{Native n;n.registerInfo=[](const Block*,uint32_t,uint32_t,uint32_t,uint32_t,bool){};n.unregisterInfo=[](uint32_t){};n.writeF32=[](uint64_t,float){return true;};return n;}());
     out=dead.say("prompt reg 1 3 9 0 1 1 2 3 angle 30",dead.frame());CHECK(has(out,"refused")&&has(out,"cone could not be written")&&dead.lab.records()==0);}
    // ---- the selector's angle as the game computes it ----
    {const float deg=float(180.0/3.14159265358979323846);
     CHECK(std::fabs(selectorAngle(0,0,0,1,0,5)*deg)<1e-3f);                       // straight ahead
     CHECK(std::fabs(selectorAngle(0,0,0,1,5,0)*deg-90)<1e-3f);                    // a quarter turn to either side
     CHECK(std::fabs(selectorAngle(0,0,0,1,-5,0)*deg-90)<1e-3f);
     CHECK(std::fabs(selectorAngle(0,0,1,0,5,0)*deg)<1e-3f&&std::fabs(selectorAngle(0,0,1,0,0,5)*deg-90)<1e-3f);   // facing +x: +x is ahead
     CHECK(std::fabs(selectorAngle(0,0,0.001f,-1,-5,0)*deg-90)<0.1f);              // the difference past pi wraps: 270 -> 90
     CHECK(std::fabs(selectorAngle(0,0,0,1,0,-5)*deg-180)<1e-2f);                  // behind
     CHECK(std::fabs(selectorAngle(10,20,0,1,10,25)*deg)<1e-3f&&std::fabs(selectorAngle(10,20,0,1,11,21)*deg-45)<1e-3f);   // relative to the porter
     CHECK(selectorHeading(1,0)<0&&std::fabs(selectorHeading(1,0)*deg+90)<1e-3f);
     const uint32_t t[5]={7,8,9,9,10};CHECK(mapLabel(t,5,9)==2&&mapLabel(t,5,10)==4&&mapLabel(t,5,99)==0&&mapLabel(t,5,7)==0);}
    // ---- the arbitration gate (step 10) ----
    {std::vector<PadEntry> d(0x4a);
     CHECK(arbitrate(d,3,9).accept);                                               // an inactive slot entry accepts
     d[3].active=1;d[3].action=7;
     auto a=arbitrate(d,3,9);CHECK(!a.accept&&a.first<0&&a.why.find("no entry")!=std::string::npos);
     d[5].action=9;d[5].active=0;d[8].action=9;d[8].active=1;
     a=arbitrate(d,3,9);CHECK(!a.accept&&a.first==5&&a.why.find("inactive")!=std::string::npos);   // the FIRST match decides, even though a later one is active
     d[5].active=1;a=arbitrate(d,3,9);CHECK(a.accept&&a.first==5);
     d[3].action=0x24;d[5].active=0;a=arbitrate(d,3,9);CHECK(a.accept);            // action 0x24 on the slot accepts
     CHECK(!arbitrate(d,0x4a,9).accept&&arbitrate(d,0x4a,9).why.find("outside")!=std::string::npos);}
    // ---- gates ----
    {constexpr uint64_t B=0x36000000ULL,V=0x37000000ULL,CtxArr=0x38000000ULL,Ctx0=0x39000000ULL,Ctx1=0x39001000ULL,P=0x3a000000ULL;
     auto setup=[&](Rig& r){
        World& w=r.w;
        w.put<uint64_t>(Action+ActController,Controller);w.put<uint32_t>(Controller+CtlState,1);w.put<uint32_t>(Controller+CtlMode,3);
        w.put<uint64_t>(Action+ActContextHolder,B);w.put<uint64_t>(B+HolderContext,V);w.put<uint32_t>(V+CtxState,0);w.put<uint32_t>(V+CtxFlags,0);
        w.put<int32_t>(System+PlayerCtxCount,2);w.put<uint64_t>(System+PlayerCtxArray,CtxArr);w.put<uint64_t>(CtxArr,Ctx0);w.put<uint64_t>(CtxArr+8,Ctx1);
        w.put<uint8_t>(Ctx0+CtxEntryKind,5);w.put<uint8_t>(Ctx1+CtxEntryKind,0x1c);
        w.put<float>(Action+ActCooldown,0.0f);
        w.put<uint64_t>(Action+ActPorterEntity,Porter);
        w.put<double>(Porter+EntPos,100);w.put<double>(Porter+EntPos+8,200);w.put<double>(Porter+EntPos+16,50);
        w.put<float>(Porter+EntFwd,0);w.put<float>(Porter+EntFwd+4,1);w.put<float>(Porter+EntFwd+8,0);
        w.put<uint64_t>(Action+ActPad,P);
        for(size_t i=0;i<PadCount*PadEntrySize;++i)w.put<uint8_t>(P+PadEntries+i,0);
        for(size_t i=0;i<PadTableLen;++i)w.put<uint32_t>(P+PadTable+4*i,uint32_t(i));
        w.put<uint32_t>(P+PadTable+4*20,0x77);};
     auto D=[&](Rig& r,int k,int32_t action,uint8_t active){r.w.put<int32_t>(P+PadEntries+PadEntrySize*k,action);r.w.put<uint8_t>(P+PadEntries+PadEntrySize*k+5,active);};
     // the porter at (100,200,50) facing +y; a record 1.75 m ahead at the porter's height
     {Rig r;setup(r);const auto f=r.frame();
      r.say("prompt reg 1 3 9 0 1 100 201.75 50",f);const int regs=r.regs,unregs=r.unregs,writes=r.writes;
      auto out=r.say("prompt gates",f);
      CHECK(out.size()==8&&r.regs==regs&&r.unregs==unregs&&r.writes==writes);   // read only: one line per group
      for(const auto& l:out)CHECK(l.rfind("PROMPT gates ",0)==0);
      CHECK(has(out,"object S=0x35000000")&&has(out,"+54b8=1 (step 1 needs 1: pass)")&&has(out,"+54bc=3")&&has(out,"step 2 overall: pass"));
      CHECK(has(out,"ctx=*(B+428)=0x37000000")&&has(out,"+37c=0x0")&&has(out,"+5b8=0x0")&&has(out,"bit400000=clear"));
      CHECK(has(out,"contextlist count=2 +f0 bytes: 05 1c")&&has(out,"entry-0x1c=yes")&&has(out,"not needed"));
      CHECK(has(out,"cooldown +c24=0.000")&&!has(out,"returns without rescanning"));
      CHECK(has(out,"porter E=0x32000000")&&has(out,"pos=(100.000,200.000,50.000)")&&has(out,"fwd=(0.000,1.000,0.000)")&&has(out,"heading=0.000deg"));
      CHECK(has(out,"rec id=1 index=0 limit=45.000deg angle=0.000deg (pass) height=0.000 m (pass at 4.000) dist=1.750 m"));
      CHECK(has(out,"arb id=1 slot=3 label=9 D(slot)+0=0 +5=0 mapped=9")&&has(out,"step 10: pass"));
      // a wide cone is reported with the angle the selector would test
      r.say("prompt reg 2 3 9 0 1 100 150 56 angle 20",f);
      out=r.say("prompt gates",f);CHECK(has(out,"rec id=2 index=1 limit=20.000deg angle=180.000deg (FAIL) height=6.000 m (FAIL at 4.000)"));
      r.w.put<float>(Porter+EntFwd,1);r.w.put<float>(Porter+EntFwd+4,0);                       // now facing +x
      out=r.say("prompt gates",f);CHECK(has(out,"heading=-90.000deg")&&has(out,"rec id=1 index=0 limit=45.000deg angle=90.000deg (FAIL)"));
      r.w.put<float>(Porter+EntFwd,0.001f);r.w.put<float>(Porter+EntFwd+4,-1);                  // facing -y: a record at -x is a quarter turn off, past the wrap
      r.say("prompt clear all",f);r.say("prompt reg 3 3 9 0 1 99 200 50",f);
      out=r.say("prompt gates",f);CHECK(has(out,"rec id=3")&&has(out,"angle=90.0")&&!has(out,"angle=270"));
      // the controller and the cooldown
      r.w.put<uint32_t>(Controller+CtlState,0);r.w.put<uint32_t>(Controller+CtlMode,7);r.w.put<float>(Action+ActCooldown,2.5f);
      out=r.say("prompt gates",f);CHECK(has(out,"+54b8=0 (step 1 needs 1: FAIL)")&&has(out,"+54bc=7")&&has(out,"step 2 overall: FAIL")&&has(out,"cooldown +c24=2.500 (>0"));
      r.w.put<uint32_t>(V+CtxFlags,0x400000);out=r.say("prompt gates",f);CHECK(has(out,"bit400000=set")&&has(out,"step 2 overall: pass"));   // the context bit rescues it
      // step 9: a context state needs an entry with 0x1c
      r.w.put<uint32_t>(V+CtxState,2);out=r.say("prompt gates",f);CHECK(has(out,"entry-0x1c=yes")&&has(out,"needed)")&&!has(out,"MISSING"));
      r.w.put<uint8_t>(Ctx1+CtxEntryKind,0x1d);out=r.say("prompt gates",f);CHECK(has(out,"bytes: 05 1d")&&has(out,"entry-0x1c=no")&&has(out,"MISSING: rejects"));
      r.w.put<int32_t>(System+PlayerCtxCount,0);out=r.say("prompt gates",f);CHECK(has(out,"count=0")&&has(out,"entry-0x1c=no")&&has(out,"MISSING"));}
     // unknown pointers are reported as unknown, never as zero or a pass
     {Rig r;setup(r);const auto f=r.frame();r.say("prompt reg 1 3 9 0 1 100 201.75 50",f);
      r.w.put<uint64_t>(Action+ActController,0);
      auto out=r.say("prompt gates",f);CHECK(has(out,"controller C=unknown +54b8=unknown (step 1 needs 1: unknown) +54bc=unknown")&&has(out,"step 2 overall: unknown"));   // the mode is unreadable and the context bit is clear: not a pass
      r.w.put<uint32_t>(V+CtxFlags,0x400000);out=r.say("prompt gates",f);CHECK(has(out,"step 2 overall: pass"));   // the context bit rescues it whatever the mode
      r.w.put<uint32_t>(V+CtxFlags,0);
      r.w.put<uint64_t>(Action+ActContextHolder,0);
      out=r.say("prompt gates",f);CHECK(has(out,"context B=unknown ctx=*(B+428)=unknown +37c=unknown +5b8=unknown bit400000=unknown (step 2 overall: unknown)")&&has(out,"not needed")==false);
      r.w.put<uint64_t>(Action+ActPorterEntity,0);r.w.put<uint64_t>(Action+ActPad,0);
      out=r.say("prompt gates",f);CHECK(has(out,"porter E=unknown pos=unknown fwd=unknown heading=unknown")&&has(out,"angle=unknown height=unknown")&&has(out,"D=unknown (step 10 unknown)"));
      r.w.put<uint64_t>(Action+ActContextHolder,B);r.w.put<uint64_t>(B+HolderContext,0);     // a readable null context is not unknown
      out=r.say("prompt gates",f);CHECK(has(out,"ctx=*(B+428)=0x0")&&has(out,"bit400000=clear")&&has(out,"not needed"));
      r.w.put<uint64_t>(B+HolderContext,V);r.w.put<uint32_t>(V+CtxState,1);r.w.put<uint64_t>(System+PlayerCtxArray,0);   // the list cannot be read
      out=r.say("prompt gates",f);CHECK(has(out,"the list is not readable")&&has(out,"entry-0x1c=unknown"));
      r.w.put<uint64_t>(System+PlayerCtxArray,CtxArr);r.w.put<uint64_t>(CtxArr+8,0x10);       // an entry that is not a readable pointer
      out=r.say("prompt gates",f);CHECK(has(out,"bytes: 05 ??")&&has(out,"entry-0x1c=unknown"));
      r.w.put<uint64_t>(CtxArr,Ctx1);out=r.say("prompt gates",f);CHECK(has(out,"entry-0x1c=yes"));   // one found entry decides even with an unreadable one
      r.w.put<int32_t>(System+PlayerCtxCount,-1);out=r.say("prompt gates",f);CHECK(has(out,"count=-1")&&has(out,"the list is not readable"));
      r.w.put<uint64_t>(Action,Image+0x1234);out=r.say("prompt gates",f);CHECK(out.size()==1&&has(out,"gates refused: action object not reached"));
      out=r.say("prompt gates",r.frame(7,false));CHECK(has(out,"refused")&&has(out,"not in game"));}
     // step 10 with the first matching entry; unreadable pad memory is unknown; a record that is not in the list
     {Rig r;setup(r);const auto f=r.frame();r.say("prompt reg 1 3 0x77 0 1 100 201.75 50",f);
      D(r,3,7,1);D(r,5,20,0);D(r,8,20,1);
      auto out=r.say("prompt gates",f);CHECK(has(out,"arb id=1 slot=3 label=119 D(slot)+0=7 +5=1 mapped=20 first-match=5 +5=0 step 10: FAIL"));
      D(r,5,20,1);out=r.say("prompt gates",f);CHECK(has(out,"first-match=5 +5=1 step 10: pass"));
      D(r,3,0x24,1);D(r,5,20,0);out=r.say("prompt gates",f);CHECK(has(out,"step 10: pass")&&has(out,"action 0x24"));
      auto lines=gatesLines(r.s,Image,Porter,{1,999});CHECK(has(lines,"rec id=999 not read: id 999 is not in the game's list"));
      r.w.pages.erase((P+PadTable)&~0xfffULL);out=r.say("prompt gates",f);CHECK(has(out,"(step 10 unknown)"));}}
    // ---- project ----
    {Rig r;const auto f=r.frame();r.say("prompt reg 1 3 9 0 1 10 20 30",f);
     auto out=r.say("prompt project 1",f);
     CHECK(out.size()==1&&has(out,"PROMPT project id=1 point=(10.000,20.000,31.000)")&&has(out,"limit=0.800")&&has(out,"result=true max=0.500")&&r.projected.size()==1&&r.projected[0][2]==31);
     r.projectResult=false;r.projectMax=-1;out=r.say("prompt project 1",f);CHECK(has(out,"result=false")&&has(out,"max=-1.000")&&r.projected.size()==2);
     out=r.say("prompt project 77",f);CHECK(has(out,"refused")&&has(out,"not in the game's list")&&r.projected.size()==2);
     out=r.say("prompt project 1",r.frame(7,false));CHECK(has(out,"refused")&&r.projected.size()==2);
     r.w.put<uint8_t>(Image+ProjectRva+1,0x90);                                      // another build: no call
     out=r.say("prompt project 1",f);CHECK(has(out,"refused")&&has(out,"function check failed")&&has(out,"projection gate")&&r.projected.size()==2);
     r.w.put<uint8_t>(Image+ProjectRva+1,0x89);r.w.pages.erase((Image+ProjectRva)&~0xfffULL);
     out=r.say("prompt project 1",f);CHECK(has(out,"refused")&&r.projected.size()==2);   // unreadable
     CHECK(!parse("prompt project S1","S1")&&!parse("prompt project 0 S1","S1")&&!parse("prompt project 1 2 S1","S1")&&parse("prompt project 1 S1","S1")&&parse("prompt gates S1","S1")&&!parse("prompt gates 1 S1","S1"));
     Rig n;n.lab.bind([&]{Native k;k.registerInfo=[&](const Block* b,uint32_t id,uint32_t sl,uint32_t l,uint32_t a5,bool fl){n.w.add(b,id,sl,l,a5,fl);};k.unregisterInfo=[](uint32_t){};return k;}());
     n.say("prompt reg 1 3 9 0 1 1 2 3",n.frame());out=n.say("prompt project 1",n.frame());CHECK(has(out,"refused")&&has(out,"not bound"));}

    // ---- the direct HUD row ----
    {   // the parser
        const auto c=parse("prompt row 9 0xf3 S1","S1");CHECK(c&&c->verb==Verb::Row&&c->row==RowMode::Show&&c->label==9&&c->function==0xf3&&!c->body&&c->range==0);
        const auto g=parse("prompt row 0x12 0x105 body 2 3.5 S1","S1");CHECK(g&&g->label==0x12&&g->function==0x105&&g->body==std::optional<uint32_t>(2)&&g->range==3.5);
        const auto o=parse("prompt row off S1","S1");CHECK(o&&o->verb==Verb::Row&&o->row==RowMode::Off);
        const auto d=parse("prompt row dump S1","S1");CHECK(d&&d->verb==Verb::Row&&d->row==RowMode::Dump);
        CHECK(!parse("prompt row S1","S1")&&!parse("prompt row 9 S1","S1")&&!parse("prompt row off 1 S1","S1")&&!parse("prompt row 9 0xf3 body 1 S1","S1")&&!parse("prompt row 9 0xf3 3 4 5 S1","S1"));
        CHECK(!parse("prompt row 9 0xf3 body 1 0 S1","S1")&&!parse("prompt row 9 0xf3 body 1 -2 S1","S1")&&!parse("prompt row 9 0xf3 body 1 1001 S1","S1")&&parse("prompt row 9 0xf3 body 1 1000 S1","S1"));
        CHECK(!parse("prompt row 9 0xf3 near 1 5 S1","S1")&&!parse("prompt row x 0xf3 S1","S1")&&!parse("prompt row 9 -1 S1","S1")&&!parse("prompt row 9 0xf3","S1"));}
    {   // validation: the label table's accepted set and the function enum
        CHECK(validateRow(9,0xf3).empty()&&validateRow(0,0).empty()&&validateRow(MaxLabel,MaxFunction).empty());
        CHECK(!validateRow(SkipLabel,0xf3).empty()&&!validateRow(MaxLabel+1,0xf3).empty()&&!validateRow(0xffffffffu,0xf3).empty());
        CHECK(!validateRow(9,MaxFunction+1).empty()&&!validateRow(9,FunctionNone).empty());}
    {   // the header: 0x302b940's initial state, then the token, action, label and the first descriptor
        const Header h=makeHeader(ModToken,9,9,3,0xf3);uint32_t u=0;
        std::memcpy(&u,h.data(),4);CHECK(u==ModToken);std::memcpy(&u,h.data()+4,4);CHECK(u==9);std::memcpy(&u,h.data()+8,4);CHECK(u==9);
        CHECK(h[0xc]==3);std::memcpy(&u,h.data()+0x10,4);CHECK(u==0xf3);std::memcpy(&u,h.data()+0x14,4);CHECK(u==0);
        CHECK(h[0x18]==7);std::memcpy(&u,h.data()+0x1c,4);CHECK(u==0xffffffffu);std::memcpy(&u,h.data()+0x20,4);CHECK(u==0);
        CHECK(h.size()==0x24&&ModToken!=0);}
    {   // choosing the row
        uint8_t a[RowCount]{};uint32_t t[RowCount]{};
        CHECK(pickRow(a,t)==0);a[0]=a[1]=1;t[0]=t[1]=100;CHECK(pickRow(a,t)==2);
        a[3]=1;t[3]=ModToken;CHECK(pickRow(a,t)==3);                       // the mod's own row is reused
        a[3]=0;CHECK(pickRow(a,t)==2);                                     // an inactive row with the mod's token is not one
        for(int i=0;i<RowCount;++i){a[i]=1;t[i]=100;}CHECK(pickRow(a,t)==-1);}
    {   // the mod's selector: planar range and the 45 degree cone of the porter's heading (facing +x: heading -90 degrees)
        RowRig r;RowRequest q=r.request(true);RowPicture p=r.picture();
        CHECK(rowSelect(q,p).ok&&rowSelect(q,p).dist==3&&rowSelect(q,p).angleDeg<1e-3);
        p.at[0]={3,1,0};CHECK(rowSelect(q,p).ok&&std::fabs(rowSelect(q,p).angleDeg-18.43)<0.05);
        p.at[0]={3,0,50};CHECK(rowSelect(q,p).ok);                         // height is not part of the range (planar)
        p.at[0]={30,0,0};{const auto x=rowSelect(q,p);CHECK(!x.ok&&std::string(x.why).find("range")!=std::string::npos);}
        p.at[0]={0,3,0};{const auto x=rowSelect(q,p);CHECK(!x.ok&&std::string(x.why).find("facing")!=std::string::npos);}   // 90 degrees off
        p.at[0]={-3,0,0};CHECK(!rowSelect(q,p).ok);                        // behind
        p.at[0]={3,3.2,0};CHECK(!rowSelect(q,p).ok);                       // just outside the cone (46 degrees)
        p.at[0]={3,2.8,0};CHECK(rowSelect(q,p).ok);                        // just inside (43 degrees)
        p.at[0]={5,0,0};CHECK(rowSelect(q,p).ok);p.at[0]={5.01,0,0};CHECK(!rowSelect(q,p).ok);   // the range's edge
        p.at[0]={0,0,0};CHECK(rowSelect(q,p).ok);                          // on the porter: no direction to miss
        p=r.picture();q.body=1;CHECK(!rowSelect(q,p).ok);                  // body 1 is not drawn
        p=r.picture();p.porterOk=false;CHECK(!rowSelect(q,p).ok&&!rowSelect(r.request(true),p).ok);
        q=r.request(false);p.porterOk=false;CHECK(rowSelect(q,p).ok);}     // no body asked: always
    {   // showing: after the producer, into the first inactive row, logged once; every frame again
        RowRig r;auto ev=r.step(r.request(),r.picture(),2);
        CHECK(ev.size()==1&&ev[0].kind==RowEvent::Showing&&ev[0].row==2&&r.adds==1&&r.mine()==1&&r.tokenAt(2)==ModToken&&r.tokenAt(0)==100&&r.tokenAt(1)==101);
        CHECK(r.w.get<uint32_t>(r.row(2)+RowAction)==9&&r.w.get<uint32_t>(r.row(2)+RowLabelAt)==9);                          // internal action 9, label 9 (Transfer)
        CHECK(r.w.get<uint8_t>(r.row(2)+RowDesc1)==3&&r.w.get<uint32_t>(r.row(2)+RowDesc1+4)==0xf3&&r.w.get<uint32_t>(r.row(2)+RowDesc1+8)==0);   // the input source read as the producer does
        CHECK(r.w.get<uint8_t>(r.row(2)+RowDesc2)==7&&r.w.get<uint32_t>(r.row(2)+RowDesc2+4)==0xffffffffu);
        CHECK(r.w.get<uint8_t>(r.row(2)+RowAvailable)==0&&r.w.get<uint8_t>(r.row(2)+RowExecuted)==0&&r.w.get<uint8_t>(r.row(2)+RowFeedbackAt)==0&&r.w.get<float>(r.row(2)+RowProgressAt)==0.0f);
        for(int k=0;k<5;++k){ev=r.step(r.request(),r.picture(),2);CHECK(ev.empty()&&r.mine()==1&&r.show.row()==2);}           // the producer cleared it; it is back, silently
        CHECK(r.adds==6&&r.badIndex==0&&r.show.showing());
        // the producer's row count changes: the mod's row moves to the next free one, still one row
        ev=r.step(r.request(),r.picture(),4);CHECK(ev.empty()&&r.mine()==1&&r.tokenAt(4)==ModToken&&r.show.row()==4);
        ev=r.step(r.request(),r.picture(),0);CHECK(ev.empty()&&r.mine()==1&&r.tokenAt(0)==ModToken);
        // a producer that leaves the row alone: the mod's row is reused, not duplicated
        RowRig q;q.step(q.request(),q.picture(),1);for(int k=0;k<3;++k)q.step(q.request(),q.picture(),0,false);CHECK(q.mine()==1&&q.show.row()==1);}
    {   // the producer's rows are never touched and the label is looked up in the table
        RowRig r;r.step(r.request(),r.picture(),3);CHECK(r.tokenAt(0)==100&&r.tokenAt(1)==101&&r.tokenAt(2)==102&&r.tokenAt(3)==ModToken);
        RowRequest q=r.request();q.label=0x12;auto ev=r.step(q,r.picture(),3);   // Carry: internal action 0x15
        CHECK(r.w.get<uint32_t>(r.row(3)+RowAction)==0x15&&r.w.get<uint32_t>(r.row(3)+RowLabelAt)==0x12&&ev.empty());
        q.label=0x32;q.gen=2;r.step(q,r.picture(),3);CHECK(r.w.get<uint32_t>(r.row(3)+RowAction)==0x36);   // Catch (0x32) is at 0x36 and 0x92: the first
        q.label=0xbc;q.gen=3;ev=r.step(q,r.picture(),3);CHECK(evHas(ev,RowEvent::Stopped,"label table")&&r.mine()==0);}
    {   // the refusals, each logged once, none calling the adder
        {RowRig r;r.w.put<int32_t>(HudA+ActSpecialMode,1);auto ev=r.step(r.request(),r.picture(),1);
         CHECK(ev.size()==1&&evHas(ev,RowEvent::Refused,"special mode")&&r.adds==0&&r.mine()==0);
         ev=r.step(r.request(),r.picture(),1);CHECK(ev.empty()&&r.adds==0);                   // not again
         r.w.put<int32_t>(HudA+ActSpecialMode,0);ev=r.step(r.request(),r.picture(),1);CHECK(ev.size()==1&&ev[0].kind==RowEvent::Showing&&r.mine()==1);   // and it recovers
         r.w.put<int32_t>(HudA+ActSpecialMode,2);ev=r.step(r.request(),r.picture(),1);CHECK(evHas(ev,RowEvent::Stopped,"special mode")&&ev.size()==1);}
        {RowRig r;auto ev=r.step(r.request(),r.picture(),RowCount);CHECK(evHas(ev,RowEvent::Refused,"all eight")&&r.adds==0&&r.badIndex==0&&r.mine()==0);
         ev=r.step(r.request(),r.picture(),RowCount-1);CHECK(ev.size()==1&&ev[0].kind==RowEvent::Showing&&ev[0].row==7&&r.badIndex==0);}   // the last free row
        {RowRig r;r.w.put<uint64_t>(InBlock+InputDevice,0);auto ev=r.step(r.request(),r.picture(),1);CHECK(evHas(ev,RowEvent::Refused,"input device is null")&&r.adds==0);}
        {RowRig r;r.w.put<uint8_t>(Device+InputSourceAt,SourceNone);auto ev=r.step(r.request(),r.picture(),1);CHECK(evHas(ev,RowEvent::Refused,"input source is 7")&&r.adds==0);}
        {RowRig r;RowPicture p=r.picture();p.play=false;auto ev=r.step(r.request(),p,1);CHECK(evHas(ev,RowEvent::Refused,"not in play")&&r.adds==0);
         p=r.picture();p.world=0;ev=r.step(r.request(),p,1);CHECK(r.adds==0&&r.mine()==0);}
        {RowRig r;r.w.put<uint8_t>(InBlock+PlayByte,0);auto ev=r.step(r.request(),r.picture(),1);CHECK(evHas(ev,RowEvent::Refused,"not drawing")&&r.adds==0);}
        {RowRig r;r.w.put<uint64_t>(Image+HudGlobal,0);auto ev=r.step(r.request(),r.picture(),1);CHECK(evHas(ev,RowEvent::Refused,"not reachable")&&r.adds==0);}
        {RowRig r;r.w.put<uint64_t>(HudU+HudActionSource,0);auto ev=r.step(r.request(),r.picture(),1);CHECK(evHas(ev,RowEvent::Refused,"not reachable")&&r.adds==0);}
        {RowRig r;RowShow x;auto ev=r.step(RowRequest{},r.picture(),1);CHECK(ev.empty()&&r.adds==0);}   // not asked: silent
        {RowRig r;r.nat.add=[&](uint64_t,int,const Header&){++r.adds;};auto ev=r.step(r.request(),r.picture(),1);CHECK(evHas(ev,RowEvent::Refused,"did not take")&&!r.show.showing());}}   // the adder refused
    {   // off: stops, and removes only a row that still holds the mod's token
        RowRig r;r.step(r.request(),r.picture(),2,true);RowRequest off=r.request();off.on=false;
        auto ev=r.step(off,r.picture(),0,false);CHECK(ev.size()==1&&evHas(ev,RowEvent::Stopped,"asked off")&&r.removes==1&&r.mine()==0&&!r.show.showing());
        ev=r.step(off,r.picture(),0,false);CHECK(ev.empty()&&r.removes==1);
        RowRig q;q.step(q.request(),q.picture(),2);q.native(2,77);                       // the producer reused the index for a row of its own
        off=q.request();off.on=false;ev=q.step(off,q.picture(),0,false);CHECK(evHas(ev,RowEvent::Stopped,"asked off")&&q.removes==0&&q.tokenAt(2)==77&&q.activeAt(2)==1);
        RowRig z;z.step(z.request(),z.picture(),2);                                      // a row already cleared by the producer: nothing to remove
        off=z.request();off.on=false;ev=z.step(off,z.picture(),2);CHECK(evHas(ev,RowEvent::Stopped,"asked off")&&z.removes==0&&z.tokenAt(2)==0);}
    {   // the stop that is not off: leaving play removes the row the mod still holds and logs once
        RowRig r;r.step(r.request(),r.picture(),1);RowPicture p=r.picture();p.play=false;
        auto ev=r.step(r.request(),p,0,false);CHECK(ev.size()==1&&evHas(ev,RowEvent::Stopped,"not in play")&&r.removes==1&&r.mine()==0);
        ev=r.step(r.request(),p,0);CHECK(ev.empty());ev=r.step(r.request(),r.picture(),0);CHECK(ev.size()==1&&ev[0].kind==RowEvent::Showing);}
    {   // the selector gates the row: shown only in range and facing, one log per change
        RowRig r;RowRequest q=r.request(true);RowPicture p=r.picture();
        auto ev=r.step(q,p,1);CHECK(ev.size()==1&&ev[0].kind==RowEvent::Showing&&r.mine()==1);
        p.fwd[0]=0;p.fwd[1]=1;ev=r.step(q,p,1);CHECK(ev.size()==1&&evHas(ev,RowEvent::Stopped,"facing")&&r.mine()==0);
        ev=r.step(q,p,1);CHECK(ev.empty());                                              // still not facing: silent
        p=r.picture();p.at[0]={30,0,0};ev=r.step(q,p,1);CHECK(ev.size()==1&&evHas(ev,RowEvent::Refused,"range")&&r.mine()==0);
        p=r.picture();ev=r.step(q,p,1);CHECK(ev.size()==1&&ev[0].kind==RowEvent::Showing&&r.mine()==1);
        p.bodies=0;ev=r.step(q,p,1);CHECK(ev.size()==1&&evHas(ev,RowEvent::Stopped,"not drawn")&&r.mine()==0);}
    {   // the call site and the helpers
        RowRig r;CHECK(checkRowSite(r.s,Image).empty());
        {RowRig x;x.w.put<uint8_t>(Image+RowSite,0xe9);CHECK(!checkRowSite(x.s,Image).empty());}                    // not a call
        {RowRig x;x.w.put<uint8_t>(Image+RowSite+1,0xc1);CHECK(!checkRowSite(x.s,Image).empty());}                  // another target
        {RowRig x;x.w.put<uint8_t>(Image+RowSite-7,0x49);CHECK(!checkRowSite(x.s,Image).empty());}                  // another register load
        {RowRig x;x.w.put<uint8_t>(Image+RowStub+5,0x90);CHECK(!checkRowSite(x.s,Image).empty());}                  // padding in use
        {RowRig x;x.w.put<uint8_t>(Image+RowProducer,0x41);CHECK(!checkRowSite(x.s,Image).empty());}
        {RowRig x;x.w.put<uint8_t>(Image+RowAdd+7,0x88);CHECK(!checkRowSite(x.s,Image).empty());}
        {RowRig x;x.w.put<uint8_t>(Image+RowExec+16,0x49);CHECK(!checkRowSite(x.s,Image).empty());}                 // a setter for another field
        {RowRig x;x.w.put<uint8_t>(Image+RowProgress+4,0x24);CHECK(!checkRowSite(x.s,Image).empty());}
        {RowRig x;x.w.put<uint8_t>(Image+RowRemove+4,0x50);CHECK(!checkRowSite(x.s,Image).empty());}
        {RowRig x;x.w.pages.erase((Image+RowSite-7)&~0xfffULL);CHECK(!checkRowSite(x.s,Image).empty());}
        int32_t rel=0;std::memcpy(&rel,RowSiteBytes+8,4);CHECK(uint64_t(int64_t(RowSite+5)+rel)==RowProducer&&int64_t(RowStub)-int64_t(RowSite+5)>-0x80000000LL);}
    {   // the ring and the boards
        RowBoard b;RowEvent e;CHECK(!b.pop(e));
        b.report({"first"});b.report({"second"});auto reports=b.reports();CHECK(reports.size()==2&&reports[0]=="first"&&reports[1]=="second");
        for(int i=0;i<40;++i){RowEvent x;x.row=i;b.push(x);}
        int n=0;while(b.pop(e)){CHECK(e.row==n);++n;}CHECK(n==int(RowBoard::Ring));    // full: the rest is dropped, none torn
        RowRequest q;q.on=true;q.label=9;b.publish(q);CHECK(b.request().on&&b.request().label==9);
        RowPicture p;p.bodies=3;b.publish(p);CHECK(b.picture().bodies==3);}
    {   // the lab verb: install once, refusals, off, the tick's picture and events
        int installs=0;std::string fail;RowLab lab;RowRig r;
        RowHook h;h.install=[&](RowBoard&){++installs;return fail;};h.uninstall=[]{};lab.bind(h);
        Frame f;f.s=&r.s;f.base=Image;f.world=7;f.porter=Porter;f.inWorld=true;f.bodies={{3,0,0}};
        for(int k=0;k<3;++k){r.w.put<double>(Porter+EntPos+8*k,0);}
        r.w.put<float>(Porter+EntFwd,1);r.w.put<float>(Porter+EntFwd+4,0);r.w.put<float>(Porter+EntFwd+8,0);
        auto say=[&](const std::string& line,const Frame& fr){const auto c=parse(line+" S1","S1");return c?lab.run(*c,fr):std::vector<std::string>{"PARSE FAILED"};};
        auto out=say("prompt row 0xbc 0xf3",f);CHECK(has(out,"refused")&&has(out,"label")&&installs==0&&!lab.active());
        out=say("prompt row 9 0x200",f);CHECK(has(out,"refused")&&has(out,"function")&&installs==0);
        Frame away=f;away.inWorld=false;out=say("prompt row 9 0xf3",away);CHECK(has(out,"refused")&&has(out,"not in game")&&installs==0&&!lab.active());
        fail="the producer's call site differs";out=say("prompt row 9 0xf3",f);CHECK(has(out,"refused")&&has(out,"hook not installed")&&has(out,"call site differs")&&!lab.active());
        fail="";out=say("prompt row 9 0xf3 body 0 4",f);CHECK(out.size()==1&&has(out,"PROMPT row on label=0x9 function=0xf3 body 0 range 4.000 m")&&installs==2&&lab.active());
        out=say("prompt row 9 0xf3",f);CHECK(has(out,"row on")&&installs==2);                                  // installed once
        auto rq=lab.board().request();CHECK(rq.on&&rq.label==9&&rq.function==0xf3&&!rq.gated);
        out=say("prompt row 0x12 0x105 body 0 4",f);rq=lab.board().request();CHECK(rq.gated&&rq.body==0&&rq.range==4&&rq.label==0x12&&rq.function==0x105);
        const auto pic=lab.board().picture();CHECK(pic.play&&pic.porterOk&&pic.world==7&&pic.bodies==1&&pic.at[0][0]==3&&pic.fwd[0]==1);
        // the hook's side: the producer ran, the row is added, the tick reports it once
        r.show.step(r.s,Image,PadOp,lab.board().request(),lab.board().picture(),r.nat,lab.board());
        out=lab.frame(f);CHECK(out.size()==1&&has(out,"PROMPT row showing: row 0")&&has(out,"label 0x12"));CHECK(lab.frame(f).empty());
        out=say("prompt row dump",f);CHECK(out.size()==1+RowCount&&has(out,"special(+0x220)=0")&&has(out,"row 0 active=1 token=0x4f535201 (mine) action=21 label=18 desc1 source=3 function=0x105 style=0 desc2 source=7 function=0xffffffff style=0 +28=1 +29=0")&&has(out,"row 1 active=0 token=0x0"));
        r.w.put<int32_t>(HudA+ActSpecialMode,1);out=say("prompt row dump",f);CHECK(has(out,"special mode"));r.w.put<int32_t>(HudA+ActSpecialMode,0);
        out=say("prompt row off",f);rq=lab.board().request();CHECK(has(out,"row off ok")&&!rq.on);
        r.show.step(r.s,Image,PadOp,lab.board().request(),lab.board().picture(),r.nat,lab.board());
        out=lab.frame(f);CHECK(out.size()==1&&has(out,"PROMPT row stopped: asked off")&&r.removes==1);
        RowLab fresh;out=[&]{const auto c=parse("prompt row off S1","S1");return fresh.run(*c,f);}();CHECK(has(out,"nothing was shown"));
        out=[&]{const auto c=parse("prompt row 9 0xf3 S1","S1");return fresh.run(*c,f);}();CHECK(has(out,"refused")&&has(out,"not bound"));
        Frame none;out=[&]{const auto c=parse("prompt row dump S1","S1");return lab.run(*c,none);}();CHECK(has(out,"refused"));}
    {   // the tick's picture
        RowRig r;Frame f;f.s=&r.s;f.base=Image;f.world=7;f.porter=Porter;f.inWorld=true;
        for(int k=0;k<20;++k)f.bodies.push_back({double(k),0,0});
        r.w.put<double>(Porter+EntPos,1.5);r.w.put<double>(Porter+EntPos+8,-2);r.w.put<double>(Porter+EntPos+16,3);r.w.put<float>(Porter+EntFwd,0);r.w.put<float>(Porter+EntFwd+4,1);r.w.put<float>(Porter+EntFwd+8,0);
        RowPicture p=rowPicture(f);CHECK(p.play&&p.porterOk&&p.pos[0]==1.5&&p.pos[1]==-2&&p.pos[2]==3&&p.fwd[0]==0&&p.fwd[1]==1&&p.bodies==MaxRowBodies&&p.at[15][0]==15);
        r.w.put<float>(Porter+EntFwd,std::nanf(""));p=rowPicture(f);CHECK(!p.porterOk);
        f.inWorld=false;p=rowPicture(f);CHECK(!p.play);f.inWorld=true;f.porter=0;p=rowPicture(f);CHECK(!p.porterOk&&p.play);}
    {   // Bounded UTF-16 code units, including a second line and supplementary characters.
        CHECK(rowText("")&&rowText("00480069000a5c71d83dde00"));
        CHECK(!rowText("0")&&!rowText("zzzz")&&!rowText("0000")&&!rowText("0001"));
        CHECK(!rowText("d800")&&!rowText("dc00")&&!rowText("d8000041")&&!rowText("d800d800"));
        std::string limit;for(size_t i=0;i<MaxRowText;++i)limit+="0041";
        CHECK(rowText(limit)&&!rowText(limit+"0041"));
        CHECK(rowKey(0x48)==0x6b&&!rowKey(0x6b)&&!rowKey(0)&&!rowKey(0x41-1)&&!rowKey(0x5b)&&!rowKey(0x7c));
        CHECK(rowKey('A')==0x64&&rowKey('Z')==0x7d&&rowKey('0')==0x5a&&rowKey('6')==0x60&&rowKey(0x70)==0x4e&&rowKey(0x7b)==0x59&&rowKey(0x2d)==0x1c&&rowKey(0x2e)==0x1d&&rowKey(0x24)==0x18&&rowKey(0x23)==0x19);
        for(auto& k:common::ownkeys::choices())CHECK(rowKey(k.vk));   // whatever the launcher offers for a key can be drawn
        auto c=parse("prompt row text 00480069000a5c71 S1","S1");CHECK(c&&c->row==RowMode::Text&&c->text[2]==10&&c->text[3]==0x5c71);
        c=parse("prompt row text S1","S1");CHECK(c&&c->row==RowMode::Text&&!c->text[0]);
        CHECK(!parse("prompt row text d800 S1","S1")&&!parse("prompt row key 0x6b S1","S1"));
        c=parse("prompt row key 72 S1","S1");CHECK(c&&c->row==RowMode::Key&&c->vk==0x48);
        c=parse("prompt row elements S1","S1");CHECK(c&&c->row==RowMode::Elements);
        c=parse("prompt row glyph 1 off S1","S1");CHECK(c&&c->row==RowMode::Glyph&&c->rowIndex==1&&c->glyphOff);
        c=parse("prompt row glyph 0 on S1","S1");CHECK(c&&c->rowIndex==0&&!c->glyphOff);
        for(const char* bad:{"prompt row glyph S1","prompt row glyph 2 off S1","prompt row glyph -1 on S1","prompt row glyph 0 yes S1","prompt row glyph 1 off extra S1","prompt row glyph 0 on S2"})CHECK(!parse(bad,"S1"));
    }
    {   // The Xbox build: the producer call, the padding in the stub's place, the row code checked inside the producer, the renderer's own bytes.
        using Img=mod::fakexbox::Image;
        std::vector<uint8_t> a(0x400,0);auto A=a.data();
        auto put=[](Img& img,const std::vector<mod::codepins::OnlyPin>& ps){for(const auto& o:ps)for(size_t i=0;i<o.bytes.size();++i)img.mem[o.at.rva+i]=o.bytes[i]<0?0xcc:uint8_t(o.bytes[i]);};
        auto make=[&](Img& img,bool withSite=true){
            if(withSite){img.bytes(img.build(RowSite-7),{0x48,0x8b,0x8e,0x20,0x04,0x00,0x00,0xe8,-1,-1,-1,-1});img.rip(RowSite,1,5,RowProducer);}
            img.bytes(img.build(RowProducer),rowCode()[0].builds[0].bytes);put(img,xboxRowPins());};
        {auto img=std::make_unique<Img>();make(*img);CHECK(checkRowSite(img->sampler,img->sampler.base).empty());
         // the padding in use, and every place of the row code changed in any one byte
         img->mem[XboxRowStub.rva+5]=0x90;CHECK(checkRowSite(img->sampler,img->sampler.base).find("padding")!=std::string::npos);img->mem[XboxRowStub.rva+5]=0xcc;
         for(const auto& o:xboxRowPins())for(size_t i=0;i<o.bytes.size();++i){
             if(o.bytes[i]<0){continue;}
             auto keep=img->mem[o.at.rva+i];img->mem[o.at.rva+i]^=0x21;
             CHECK(checkRowSite(img->sampler,img->sampler.base).find("row code")!=std::string::npos);img->mem[o.at.rva+i]=keep;}
         // the producer's head: the Steam bytes there are refused, the Xbox build's own accepted (above); no helper is pinned on Xbox
         img->bytes(img->build(RowProducer),std::vector<int16_t>(RowProducerBytes,RowProducerBytes+8));
         CHECK(checkRowSite(img->sampler,img->sampler.base).find("producer's first bytes")!=std::string::npos);
         img->bytes(img->build(RowProducer),rowCode()[0].builds[0].bytes);CHECK(checkRowSite(img->sampler,img->sampler.base).empty());
         for(size_t k=1;k<rowCode().size();++k)CHECK(rowCode()[k].builds.size()==1&&rowCode()[k].builds[0].bytes.empty());
         // the call is the original one (the mov before it), and targets the producer
         img->mem[img->build(RowSite-7)+2]^=1;CHECK(!checkRowSite(img->sampler,img->sampler.base).empty());img->mem[img->build(RowSite-7)+2]^=1;
         img->rip(RowSite,1,5,RowProducer+0x30);CHECK(!checkRowSite(img->sampler,img->sampler.base).empty());}
        // The renderer: its own bytes, the three helpers it inlines left out, and what the mod calls in their place checked
        {auto img=std::make_unique<Img>();mod::codepins::Table t;
         for(const auto& rp:RenderPins){
             mod::codepins::Pin pin{"renderer target",rp.rva,std::vector<int16_t>(rp.bytes.begin(),rp.bytes.end())};
             if(!rp.xbox.empty()||rp.noXbox)pin.builds.push_back({"xbox",rp.xbox});
             if(rp.noXbox){CHECK(rp.rva==ImageSet||rp.rva==KeyEntryUpdate||rp.rva==KeyPairRelease);continue;}
             t.push_back(pin);}
         CHECK(t.size()==7&&mod::xboxpins::problems(t).empty());CHECK(mod::xboxpins::problems(xboxKeyPins()).empty());
         img->put(t);img->put(xboxKeyPins());put(*img,xboxKeyPlaces());img->pointer(RowUpdateSlot,RowUpdate);
         CHECK(checkRowRenderer(img->sampler,img->sampler.base).empty());
         for(const auto& o:xboxKeyPlaces()){img->mem[o.at.rva+1]^=0x21;CHECK(checkRowRenderer(img->sampler,img->sampler.base).find("keycap code")!=std::string::npos);img->mem[o.at.rva+1]^=0x21;}
         for(const auto& p:xboxKeyPins()){img->mem[img->build(p.rva)+1]^=0x21;CHECK(checkRowRenderer(img->sampler,img->sampler.base).find("keycap code")!=std::string::npos);img->mem[img->build(p.rva)+1]^=0x21;}
         CHECK(keyHelpAt(img->sampler.base)==0x338);
         img->mem[img->build(RowUpdate)+3]^=1;CHECK(!checkRowRenderer(img->sampler,img->sampler.base).empty());}
        {World w;auto s=w.sampler();CHECK(keyHelpAt(s.base)==0x328);}   // the pinned build's place
        // The keycap entry's update and release the Xbox build inlines: both textures from their references, one without a UUID or a
        // handle left alone; a pair's handle stopped, its slot cleared, destroyed and freed, once and in that order.
        {std::array<uint64_t,4> normal{0,0,123,0},empty{0,0,0,0};uint64_t normalRef[2]={reinterpret_cast<uint64_t>(normal.data()),0},holdRef[2]={reinterpret_cast<uint64_t>(empty.data()),0};
         std::array<uint64_t,6> icon{};icon[4]=reinterpret_cast<uint64_t>(normalRef);icon[5]=reinterpret_cast<uint64_t>(holdRef);const auto I=reinterpret_cast<uint64_t>(icon.data());
         std::vector<std::string> did;uint64_t* pairSeen=nullptr;xboxkeys::Calls c;
         c.set=[&](uint64_t h,uint64_t r){did.push_back("set "+std::to_string(h)+(r==I+0x20?" normal":r==I+0x28?" hold":" ?"));return uint64_t(0x7000+h);};
         c.stop=[&](uint64_t h){did.push_back("stop "+std::to_string(h));};
         c.destroy=[&](uint64_t h){did.push_back("destroy "+std::to_string(h)+(pairSeen&&*pairSeen?" kept":""));};
         c.free=[&](uint64_t h){did.push_back("free "+std::to_string(h));};
         using Did=std::vector<std::string>;
         KeyEntry e{1,2,5,0,6,0};xboxkeys::update(c,e,I);CHECK((did==Did{"set 5 normal"})&&e[3]==0x7005&&e[5]==0);
         did.clear();empty[3]=9;xboxkeys::update(c,e,I);CHECK((did==Did{"set 5 normal","set 6 hold"})&&e[5]==0x7006);
         did.clear();holdRef[0]=0;e[2]=0;xboxkeys::update(c,e,I);CHECK(did.empty()&&e[5]==0x7006);xboxkeys::update(c,e,0);CHECK(did.empty());
         pairSeen=&e[4];xboxkeys::release(c,&e[4]);CHECK((did==Did{"stop 6","destroy 6","free 6"})&&!e[4]&&!e[5]);
         did.clear();xboxkeys::release(c,&e[4]);CHECK(did.empty());}
        // The rows' own memory writes: what the game's helpers do (a no-op out of range; the producer's source mode refuses an add).
        {uint8_t head[0x24]={};uint32_t tok=0x4f535201u,act=5,label=9;std::memcpy(head,&tok,4);std::memcpy(head+4,&act,4);std::memcpy(head+8,&label,4);
         for(unsigned d=0;d<2;++d){head[0xc+12*d]=SourceNone;int32_t f=-1;std::memcpy(head+0x10+12*d,&f,4);}
         uint8_t* r=A+RowsAt+RowStride*2;
         xboxrows::add(A,2,head);CHECK(std::memcmp(r,head,0x24)==0&&r[RowActive]==1);
         r[RowActive]=0;r[0x2d]=7;xboxrows::add(A,2,head);CHECK(r[RowActive]==0&&r[0x2d]==7);   // the same row: nothing changed, nothing dirty
         head[RowDesc2+4]=3;xboxrows::add(A,2,head);CHECK(r[RowActive]==1&&r[0x2d]==0&&r[RowDesc2+4]==3);   // a changed descriptor: copied
         head[1]=0x77;uint32_t mode=1;std::memcpy(A+ActSpecialMode,&mode,4);xboxrows::add(A,2,head);CHECK(r[1]!=0x77);mode=0;std::memcpy(A+ActSpecialMode,&mode,4);   // the special source mode
         xboxrows::add(A,8,head);xboxrows::add(A,-1,head);CHECK(true);
         xboxrows::available(A,2,1);xboxrows::executed(A,2,1);xboxrows::feedback(A,2,3);CHECK(r[RowAvailable]==1&&r[RowExecuted]==1&&r[RowFeedbackAt]==3);
         float f;xboxrows::progress(A,2,0.5f);std::memcpy(&f,r+RowProgressAt,4);CHECK(f==0.5f);
         xboxrows::progress(A,2,7.f);std::memcpy(&f,r+RowProgressAt,4);CHECK(f==1.f);
         xboxrows::progress(A,2,-1.f);std::memcpy(&f,r+RowProgressAt,4);CHECK(f==0.f);
         xboxrows::progress(A,2,std::numeric_limits<float>::quiet_NaN());std::memcpy(&f,r+RowProgressAt,4);CHECK(f==0.f);
         xboxrows::progress(A,9,1.f);xboxrows::available(A,9,1);   // out of range: nothing
         xboxrows::remove(A,2);
         bool zero=true;for(unsigned k=0;k<RowStride;++k)if(k<RowDesc1||k>=RowDesc1+24)if(k!=RowDesc1+0&&r[k]!=0)zero=false;CHECK(zero);
         for(unsigned d=0;d<2;++d){int32_t none,z;std::memcpy(&none,r+RowDesc1+12*d+4,4);std::memcpy(&z,r+RowDesc1+12*d+8,4);CHECK(r[RowDesc1+12*d]==SourceNone&&none==-1&&z==0);}
         xboxrows::remove(A,8);xboxrows::remove(A,-1);CHECK(true);}
    }
    {   // Every called target and the exact renderer vtable slot must match before installation.
        World w;auto s=w.sampler();
        auto pins=[&]{for(const auto& pin:RenderPins)w.bytes(pin.rva,pin.bytes.data(),pin.bytes.size());w.put<uint64_t>(Image+RowUpdateSlot,Image+RowUpdate);};
        pins();CHECK(checkRowRenderer(s,Image).empty());
        for(const auto& pin:RenderPins){w.put<uint8_t>(Image+pin.rva,0);CHECK(!checkRowRenderer(s,Image).empty());pins();}
        w.put<uint64_t>(Image+RowUpdateSlot,Image+RowUpdate+1);CHECK(!checkRowRenderer(s,Image).empty());
        w.pages.clear();CHECK(!checkRowRenderer(s,Image).empty());
    }
    {   // Post-renderer overrides on two owned text elements and one glyph; native and reused rows never touched.
        constexpr uint64_t L=0x40000000,T=0x41000000,C=0x42000000,G=0x43000000,H=0x44000000,M=0x45000000,Texture=0x46000000;
        World w;auto s=w.sampler();RowRequest q;q.on=true;q.text=*rowText("00480069000a5c71");q.vk=0x48;
        RowPicture pic;pic.play=true;pic.world=7;RowRenderNative n;int custom=0,restored=0,images=0,lookups=0;uint64_t loaded=Texture;
        auto setup=[&]{
            w.put<uint64_t>(Image+HudGlobal,HudU);w.put<uint64_t>(HudU+HudActionSource,HudA);w.put<int32_t>(HudA+ActSpecialMode,0);
            w.put<int32_t>(HudA+0x1000+ActSpecialMode,0); // readable older source, not the current HUD's source
            w.put<uint64_t>(L,Image+RowLogicVtable);w.put<uint64_t>(L+RenderSource,HudA);w.put<int32_t>(L+0xc0,0);
            for(int i=0;i<RowCount;++i){w.put<uint32_t>(HudA+RowsAt+RowStride*i,100+i);w.put<uint32_t>(L+RenderStride*i+RenderToken,100+i);w.put<uint8_t>(L+RenderStride*i+RenderActive,1);}
            w.put<uint32_t>(HudA+RowsAt+RowStride*3,ModToken);w.put<uint32_t>(L+RenderStride*3+RenderToken,ModToken);
            const uint64_t item=L+RenderStride*3;
            w.put<uint64_t>(item+RenderText,T);w.put<uint64_t>(item+RenderCaution,C);w.put<uint64_t>(item+RenderGlyph,G);
            w.put<uint64_t>(T,Image+TextVtable);w.put<uint64_t>(C,Image+TextVtable);w.put<uint64_t>(G,Image+ImageVtable);
            w.put<uint64_t>(T+TextString,H);w.put<uint64_t>(C+TextString,H);w.put<uint64_t>(item+RenderString,H);
            w.put<int32_t>(H+8,2);w.put<uint16_t>(H+0x10,0x4f);w.put<uint16_t>(H+0x12,0x4b);
            w.put<uint64_t>(HudU+0x3c8,M);w.put<uint64_t>(M+0x20,M+0x100);w.put<uint32_t>(M+0x2c,16);
        };
        n.text=[&](uint64_t e,const RowText& t){CHECK((e==T||e==C)&&t[0]==0x48&&t[2]==10);++custom;};
        n.nativeText=[&](uint64_t e,uint64_t at){CHECK((e==T||e==C)&&at==L+RenderStride*3+RenderString);++restored;};
        n.key=[&](uint64_t m,const std::array<uint32_t,4>& binding){CHECK(m==M&&binding==keyboardBinding(0x6b)&&binding[0]==2);++lookups;return loaded;};
        n.image=[&](uint64_t e,uint64_t tex){CHECK(e==G&&tex==Texture);++images;};
        auto draw=[&]{return renderRow(s,Image,L,q,pic,n);};
        setup();CHECK(draw().empty()&&custom==2&&images==1&&lookups==1);
        CHECK(draw().empty()&&custom==4&&images==2); // native glyph refresh runs each frame, so reapply each frame
        q.text={};CHECK(draw().empty()&&restored==2);q.on=false;CHECK(draw().empty()&&restored==4&&images==3);
        q.on=true;q.text=*rowText("00480069000a5c71");
        const uint64_t r=HudA+RowsAt+RowStride*3,item=L+RenderStride*3;
        w.put<uint32_t>(r,123);int before=custom;CHECK(draw().empty()&&custom==before);setup();
        w.put<uint32_t>(item+RenderToken,123);before=custom;CHECK(draw().empty()&&custom==before);setup();
        w.put<uint8_t>(item+RenderActive,0);before=custom;CHECK(draw().empty()&&custom==before);setup();
        w.put<uint64_t>(L+RenderSource,HudA+0x1000);before=custom;CHECK(!draw().empty()&&custom==before);setup();
        w.put<int32_t>(HudA+ActSpecialMode,1);CHECK(!draw().empty());setup();
        w.put<int32_t>(L+0xc0,1);CHECK(!draw().empty());setup();
        w.put<uint64_t>(L,Image+RowLogicVtable+8);CHECK(!draw().empty());setup();
        w.put<uint64_t>(T,Image+ImageVtable);CHECK(!draw().empty());setup();
        w.put<int32_t>(H+8,4097);CHECK(!draw().empty());setup();
        w.put<int32_t>(H+8,-1);CHECK(!draw().empty());setup();
        w.put<uint64_t>(item+RenderText,0);CHECK(!draw().empty());setup();
        w.put<uint64_t>(G,Image+TextVtable);CHECK(!draw().empty());setup();
        for(uint32_t cap:{0u,3u,8192u}){w.put<uint32_t>(M+0x2c,cap);CHECK(!draw().empty());setup();}
        w.put<uint64_t>(M+0x20,0);CHECK(!draw().empty());setup();
        loaded=0;before=images;CHECK(!draw().empty()&&images==before);loaded=Texture;
        // Missing native H uses the owned-resource route only for a validated, matching mod glyph.
        int extra=0;n.extraKey=[&]{++extra;return Texture;};
        loaded=0;CHECK(draw().empty()&&extra==1&&images==before+1);
        loaded=Texture;CHECK(draw().empty()&&extra==1); // a native H wins, with no extra request
        loaded=0;w.put<uint32_t>(r,123);before=images;CHECK(draw().empty()&&extra==1&&images==before);setup();
        w.put<uint64_t>(G,Image+TextVtable);CHECK(!draw().empty()&&extra==1);setup();
        n.extraKey={};loaded=Texture;
        q.glyphOff=true;before=images;const int lookupsBefore=lookups;
        CHECK(draw().empty()&&images==before&&lookups==lookupsBefore);q.glyphOff=false;
        pic.play=false;before=custom;CHECK(!draw().empty()&&custom==before);pic.play=true;
        auto out=rowElements(s,Image,L);CHECK(out.size()==9&&has(out,"row 3 token=0x4f535201")&&has(out,"text=004f004b"));
        w.put<int32_t>(H+8,5000);out=rowElements(s,Image,L);CHECK(has(out,"text=unknown"));setup();
        w.put<uint64_t>(L+RenderSource,0);CHECK(has(rowElements(s,Image,L),"refused"));
    }
    {   // Command updates retain row selection; off clears custom settings; elements queues a callback-owned read.
        RowLab lab;RowRig r;Frame f;f.s=&r.s;f.base=Image;f.world=7;f.inWorld=true;
        int installs=0;RowHook h;h.install=[&](RowBoard&){++installs;return std::string();};lab.bind(h);
        auto say=[&](const std::string& line){auto c=parse(line+" S1","S1");CHECK(c);return lab.run(*c,f);};
        CHECK(has(say("prompt row text 0048"),"turn a row on first"));
        CHECK(has(say("prompt row elements"),"queued")&&installs==1&&lab.board().inspecting()&&!lab.board().inspecting()&&!lab.board().request().on);
        CHECK(has(say("prompt row keycaps"),"queued")&&installs==1&&lab.board().keycapping()&&!lab.board().keycapping());
        CHECK(!parse("prompt row keycaps extra S1","S1")&&!parse("prompt row keycaps S2","S1"));
        say("prompt row 9 0xf3 body 0 4");say("prompt row text 00480069");say("prompt row key 0x48");auto q=lab.board().request();
        CHECK(q.on&&q.gated&&q.label==9&&q.function==0xf3&&q.text[1]==0x69&&q.vk==0x48&&installs==1);
        say("prompt row text");CHECK(!lab.board().request().text[0]&&lab.board().request().vk==0x48);
        lab.board().report({"PROMPT row elements example"});CHECK(has(lab.frame(f),"example")&&lab.frame(f).empty());
        say("prompt row off");q=lab.board().request();CHECK(!q.on&&!q.vk&&!q.text[0]);
    }
    {   // Two rows reserve capacity together, stay ordered across holes, and preserve native rows.
        RowRig r;auto q=r.request(true);q.details=true;q.detail.label=0x12;q.detail.function=0x105;
        r.step(q,r.picture(),6);CHECK(r.tokenAt(6)==ModToken&&r.tokenAt(7)==DetailsToken);
        CHECK(r.w.get<uint32_t>(r.row(7)+RowAction)==0x15&&r.w.get<uint32_t>(r.row(7)+RowDesc1+4)==0x105);
        for(int k=0;k<3;++k){r.step(q,r.picture(),0,false);CHECK(r.tokenAt(6)==ModToken&&r.tokenAt(7)==DetailsToken);}
        // The producer can leave holes: choose two eligible indices in source order, regardless of old ownership.
        r.native(6,106);r.clearRow(1);r.step(q,r.picture(),0,false);
        CHECK(r.tokenAt(1)==ModToken&&r.tokenAt(7)==DetailsToken&&r.tokenAt(6)==106);
        auto ev=r.step(q,r.picture(),7);CHECK(evHas(ev,RowEvent::Stopped,"two free")&&!r.show.showing());
        CHECK(r.tokenAt(6)==106&&r.activeAt(7)==0); // one available slot never produces a partial pair
        r.step(q,r.picture(),5);CHECK(r.tokenAt(5)==ModToken&&r.tokenAt(6)==DetailsToken);
        auto p=r.picture();p.fwd[0]=0;p.fwd[1]=1;r.step(q,p,0,false);
        CHECK(!r.activeAt(5)&&!r.activeAt(6)&&r.activeAt(4));
        r.step(q,r.picture(),5);q.on=false;r.step(q,r.picture(),0,false);
        CHECK(!r.activeAt(5)&&!r.activeAt(6)&&r.activeAt(4));
        q.on=true;r.step(q,r.picture(),5);r.native(6,888);q.on=false;r.step(q,r.picture(),0,false);
        CHECK(!r.activeAt(5)&&r.tokenAt(6)==888&&r.activeAt(6));
        q.on=true;r.step(q,r.picture(),4);q.details=false;r.step(q,r.picture(),0,false);
        CHECK(r.tokenAt(4)==ModToken&&!r.activeAt(5)); // replacement by a single action clears details
        q.details=true;r.nat.add=[&](uint64_t,int i,const Header& h){if(i==5)return;
            for(size_t k=0;k<h.size();++k){r.w.put<uint8_t>(r.row(i)+k,h[k]);}r.w.put<uint8_t>(r.row(i)+RowActive,1);};
        r.step(q,r.picture(),4);CHECK(!r.activeAt(4)&&!r.activeAt(5)); // rollback if second adder refuses
    }
    {   // The indexed text command uses logical mod-row indices, keeps action settings, and caps rows at two.
        RowLab lab;RowRig r;RowHook h;h.install=[](RowBoard&){return std::string();};lab.bind(h);
        Frame f;f.s=&r.s;f.base=Image;f.world=7;f.inWorld=true;
        auto say=[&](const std::string& line){auto c=parse(line+" S1","S1");CHECK(c);return c?lab.run(*c,f):std::vector<std::string>{};};
        CHECK(has(say("prompt row add 9 0xf3"),"action row on first"));
        say("prompt row 9 0xf3 body 0 4");say("prompt row text 0 0041");say("prompt row key 0x48");
        CHECK(has(say("prompt row text 1 0042"),"add the details"));
        CHECK(has(say("prompt row add 0xbc 0xf3"),"refused")&&!lab.board().request().details);
        say("prompt row add 0x12 0x105");say("prompt row text 1 0054006f00200041006c00650078");
        auto q=lab.board().request();CHECK(q.details&&q.gated&&q.range==4&&q.vk==0x48&&q.text[0]==0x41&&q.detail.glyphOff&&!q.glyphOff);
        CHECK(q.detail.label==0x12&&q.detail.function==0x105&&q.detail.text[0]==0x54);
        CHECK(has(say("prompt row add 9 0xf3"),"two mod rows"));
        say("prompt row glyph 1 on");CHECK(!lab.board().request().detail.glyphOff&&lab.board().request().vk==0x48);
        say("prompt row glyph 0 off");CHECK(lab.board().request().glyphOff&&!lab.board().request().detail.glyphOff);
        say("prompt row glyph 1 off");CHECK(lab.board().request().glyphOff&&lab.board().request().detail.glyphOff);
        CHECK(!parse("prompt row text 2 0041 S1","S1")&&!parse("prompt row text -1 0041 S1","S1"));
        CHECK(!parse("prompt row add 9 0xf3 body 0 4 S1","S1"));
        say("prompt row text 1");CHECK(!lab.board().request().detail.text[0]&&lab.board().request().text[0]==0x41);
        say("prompt row off");q=lab.board().request();CHECK(!q.on&&!q.details&&!q.vk&&!q.text[0]&&!q.detail.text[0]);
        CHECK(!q.glyphOff&&!q.detail.glyphOff&&has(say("prompt row glyph 0 off"),"turn a row on first"));
        say("prompt row 9 0xf3");CHECK(has(say("prompt row glyph 1 off"),"add the details"));
    }
    {   // A row that stays refused is named again once a minute, until it shows or is turned off.
        RowLab lab;RowRig r;RowHook h;h.install=[](RowBoard&){return std::string();};lab.bind(h);
        double t=1000;lab.clock=[&]{return t;};
        Frame f;f.s=&r.s;f.base=Image;f.world=7;f.inWorld=true;
        auto say=[&](const std::string& line){auto c=parse(line+" S1","S1");CHECK(c);return c?lab.run(*c,f):std::vector<std::string>{};};
        say("prompt row 9 0xf3");
        RowEvent e;e.kind=RowEvent::Refused;e.why="two free HUD rows are needed";lab.board().push(e);
        auto out=lab.frame(f);CHECK(has(out,"refused: two free")&&!has(out,"still"));
        t+=30;CHECK(!has(lab.frame(f),"still"));
        t+=31;out=lab.frame(f);CHECK(has(out,"still not drawn after 61 s: two free HUD rows are needed"));
        t+=30;CHECK(!has(lab.frame(f),"still"));
        t+=30;CHECK(has(lab.frame(f),"after 121 s"));
        e.kind=RowEvent::Showing;e.row=2;lab.board().push(e);lab.frame(f);
        t+=600;CHECK(!has(lab.frame(f),"still"));
        e.kind=RowEvent::Stopped;e.why="the game is not in play";lab.board().push(e);lab.frame(f);
        t+=60;CHECK(has(lab.frame(f),"after 60 s: the game is not in play"));
        say("prompt row off");t+=600;CHECK(!has(lab.frame(f),"still"));
    }
    {   // Native image opacity: restore before refresh, mask after refresh, and never move text or replace a texture.
        constexpr uint64_t L=0x50000000,G=0x51000000,Resource=0x52000000;
        World w;auto s=w.sampler();RowGlyphs glyphs;RowRequest q;q.on=true;q.details=true;q.detail.glyphOff=true;
        RowPicture pic;pic.play=true;pic.world=7;RowRenderNative n;int hides=0,restores=0;bool writable=true,restoreOk=true;
        auto image=[&](int row,int second){return G+0x1000*uint64_t(2*row+second);};
        auto source=[&](int row){return HudA+RowsAt+RowStride*uint64_t(row);};
        auto item=[&](int row){return L+RenderStride*uint64_t(row);};
        auto fade=[&](uint64_t e){return Fade{w.get<float>(e+FadeAt),w.get<float>(e+FadeAt+4)};};
        auto setup=[&]{
            w.put<uint64_t>(Image+HudGlobal,HudU);w.put<uint64_t>(HudU+HudActionSource,HudA);w.put<int32_t>(HudA+ActSpecialMode,0);
            w.put<uint64_t>(L,Image+RowLogicVtable);w.put<uint64_t>(L+RenderSource,HudA);w.put<int32_t>(L+0xc0,0);
            for(int i=0;i<RowCount;++i){
                const uint32_t token=i==0?ModToken:i==1?DetailsToken:100+i;
                w.put<uint32_t>(source(i),token);w.put<uint8_t>(source(i)+RowActive,1);
                w.put<uint32_t>(item(i)+RenderToken,token);w.put<uint8_t>(item(i)+RenderActive,1);
                for(int j=0;j<2;++j){const uint64_t e=image(i,j);
                    w.put<uint64_t>(item(i)+RenderGlyph+0x90*j,e);w.put<uint64_t>(e,Image+ImageVtable);
                    w.put<uint64_t>(e+8,123+2*i+j);w.put<uint64_t>(e+16,456);w.put<uint64_t>(e+0x28,Resource);
                    w.put<float>(e+FadeAt,j?0.25f:0.75f);w.put<float>(e+FadeAt+4,j?0.0f:-0.125f);
                    w.put<uint64_t>(e+0x158,0x77777777); // texture/reference must never be changed by a mask
                }
            }
        };
        n.hideGlyph=[&](uint64_t e){++hides;if(!writable)return false;w.put<float>(e+FadeAt,0);w.put<float>(e+FadeAt+4,0);return true;};
        n.restoreFade=[&](uint64_t e,const Fade& f){++restores;if(!restoreOk)return false;w.put<float>(e+FadeAt,f[0]);w.put<float>(e+FadeAt+4,f[1]);return true;};
        auto post=[&]{glyphs.step(s,Image,L,q,pic,n);};
        setup();const Fade original=fade(image(1,0)),other=fade(image(1,1));
        post();CHECK(hides==2&&fade(image(1,0))==Fade{}&&fade(image(1,1))==Fade{});
        CHECK(fade(image(0,0))==original&&fade(image(2,0))==original&&w.get<uint64_t>(image(1,0)+0x158)==0x77777777);
        CHECK(has(glyphs.reports(),"glyph 1 off applied"));
        for(int k=0;k<3;++k){
            glyphs.restore(s,Image,n);CHECK(fade(image(1,0))==original&&fade(image(1,1))==other);
            // Native refresh may change texture each frame; mask still wins without touching it.
            w.put<uint64_t>(image(1,0)+0x158,0x77777778+k);post();CHECK(fade(image(1,0))==Fade{}&&glyphs.reports().empty());
        }
        glyphs.restore(s,Image,n);q.detail.glyphOff=false;post();CHECK(fade(image(1,0))==original&&has(glyphs.reports(),"on applied"));
        // Both logical rows can be hidden independently. Off/unload use the same unconditional restore operation.
        q.glyphOff=q.detail.glyphOff=true;post();CHECK(fade(image(0,0))==Fade{}&&fade(image(1,0))==Fade{});
        glyphs.restore(s,Image,n);CHECK(fade(image(0,0))==original&&fade(image(1,1))==other);
        q.on=false;post();CHECK(fade(image(0,0))==original);glyphs.restore(s,Image,n);
        q.on=true;q.glyphOff=false;glyphs.reports();
        // Each refusal leaves both images untouched, logs once, and recovers with fresh reads.
        auto refused=[&]{const int before=hides;post();CHECK(hides==before&&has(glyphs.reports(),"refused"));post();CHECK(glyphs.reports().empty());setup();post();CHECK(hides==before+2);glyphs.restore(s,Image,n);glyphs.reports();};
        w.put<uint32_t>(source(1),123);refused();
        w.put<uint32_t>(item(1)+RenderToken,123);refused();
        w.put<uint8_t>(source(1)+RowActive,0);refused();
        w.put<uint8_t>(item(1)+RenderActive,0);refused();
        w.put<uint64_t>(image(1,1),Image+TextVtable);refused();
        w.put<uint64_t>(image(1,1)+0x28,0);refused();
        w.put<float>(image(1,1)+FadeAt,std::numeric_limits<float>::quiet_NaN());refused();
        w.put<float>(image(1,1)+FadeAt+4,std::numeric_limits<float>::infinity());refused();
        w.put<uint64_t>(item(2)+RenderGlyph,image(1,0));refused(); // a shared native/template image
        w.put<int32_t>(HudA+ActSpecialMode,1);refused();
        w.put<int32_t>(L+0xc0,1);refused();
        w.put<uint64_t>(L+RenderSource,HudA+0x10000);refused();
        pic.play=false;{const int before=hides;post();CHECK(hides==before);pic.play=true;glyphs.reports();}
        // Partial failure rolls back the first image, and restoration retries refuse further masks.
        int attempts=0;n.hideGlyph=[&](uint64_t e){++hides;if(++attempts==2)return false;w.put<float>(e+FadeAt,0);w.put<float>(e+FadeAt+4,0);return true;};
        post();CHECK(fade(image(1,0))==original&&fade(image(1,1))==other&&has(glyphs.reports(),"setter refused"));
        n.hideGlyph=[&](uint64_t e){++hides;w.put<float>(e+FadeAt,0);w.put<float>(e+FadeAt+4,0);return true;};
        post();restoreOk=false;glyphs.restore(s,Image,n);const int before=hides;post();CHECK(hides==before&&has(glyphs.reports(),"restore is pending"));
        restoreOk=true;glyphs.restore(s,Image,n);CHECK(fade(image(1,0))==original);
        // Cleanup accepts native reuse but checks attachment/type/resource/UUID and preserves new native writes.
        for(int kind=0;kind<5;++kind){setup();post();const int count=restores;
            if(kind==0)w.put<uint64_t>(item(1)+RenderGlyph,image(2,0));
            if(kind==1)w.put<uint64_t>(image(1,0),Image+TextVtable);
            if(kind==2)w.put<uint64_t>(image(1,0)+0x28,Resource+8);
            if(kind==3)w.put<uint64_t>(image(1,0)+8,999);
            if(kind==4){w.put<float>(image(1,0)+FadeAt,0.5f);w.put<float>(image(1,0)+FadeAt+4,0.25f);}
            glyphs.restore(s,Image,n);CHECK(restores==count+1); // only the untouched sibling is restored
        }
        setup();post();w.put<uint32_t>(source(1),123);w.put<uint32_t>(item(1)+RenderToken,123);
        glyphs.restore(s,Image,n);CHECK(fade(image(1,0))==original&&fade(image(1,1))==other); // before native reuse update
        glyphs.restore(s,Image,n);CHECK(fade(image(1,0))==original); // idempotent unload
    }
    {   // Correct keyboard table, bounded inventory, normal textures only; report once after a valid read.
        World w;auto s=w.sampler();constexpr uint64_t M=0x45000000,Table=0x46000000,E=0x47000000,Texture=0x48000000;
        KeycapReport report;CHECK(report.step(s,Image).empty());
        w.put<uint64_t>(Image+HudGlobal,HudU);w.put<uint64_t>(HudU+0x3c8,M);
        w.put<uint64_t>(M+0x20,Table);w.put<uint32_t>(M+0x2c,3);CHECK(report.step(s,Image).empty());
        w.put<uint32_t>(M+0x2c,4);
        for(int i=0;i<4;++i)w.put<uint32_t>(Table+0x18*i,0);
        for(int i=0;i<3;++i){w.put<uint32_t>(Table+0x18*i,0x80000000+i);w.put<uint32_t>(Table+0x18*i+8,0x69+i);
            w.put<uint64_t>(Table+0x18*i+0x10,E+0x100*i);w.put<uint64_t>(E+0x100*i+0x18,i==1?0:Texture);
            w.put<uint64_t>(E+0x100*i+0x10,M+0x1000+0x100*i);w.put<uint8_t>(M+0x1040+0x100*i,0);}
        auto out=report.step(s,Image);CHECK(has(out,"0x69(F)")&&has(out,"0x6b(H)")&&!has(out,"0x6a(G)"));
        CHECK(report.step(s,Image).empty());
        report.again();CHECK(has(report.step(s,Image),"0x6b(H)"));CHECK(report.step(s,Image).empty());
        w.put<uint8_t>(M+0x1040,4);report.again();out=report.step(s,Image);
        CHECK(!has(out,"0x69(F)")&&has(out,"0x6b(H)")); // do not inventory the placeholder during a rebind
        CHECK((keyboardBinding(0x6b)==std::array<uint32_t,4>{2,0,0,0x6b}));
    }
    {   // A separately owned runtime entry streams H from object refs, without inserting into a native table.
        constexpr uint64_t Collection=0x61000000,Help=0x62000000,List=0x63000000,Key=0x64000000,Icon=0x65000000;
        constexpr uint64_t Ref=0x66000000,Obj=0x67000000,Normal=0x68000000,Hold=0x69000000,Texture=0x6a000000,Service=0x6b000000;
        World w;auto s=w.sampler();ExtraKeycap extra;KeycapNative n;int constructs=0,updates=0,releases=0;bool pending=true,partial=false;
        std::vector<uint64_t> released;uint32_t wanted=0x6b;
        n.construct=[&](KeyEntry& entry,const std::array<uint32_t,4>& binding){
            CHECK((binding==std::array<uint32_t,4>{2,0,0,wanted}));++constructs;
            std::memcpy(entry.data(),binding.data(),16);entry[2]=Normal;entry[4]=partial?0:Hold;};
        n.update=[&](KeyEntry& entry,uint64_t icon){++updates;CHECK(icon==Icon);entry[3]=Texture;
            w.put<uint8_t>(Normal+0x40,pending?6:0);};
        n.release=[&](uint64_t* pair){++releases;released.push_back(pair[0]);pair[0]=pair[1]=0;};
        auto setup=[&]{
            w.put<uint64_t>(Image+HudGlobal,HudU);w.put<uint64_t>(HudU+0x3c0,Service);w.put<uint64_t>(HudU+0x388,Collection);
            w.put<uint64_t>(Collection+0x328,Help);w.put<uint64_t>(Help,Image+KeyHelpVtable);
            w.put<uint32_t>(Help+0x30,1);w.put<uint64_t>(Help+0x38,List);w.put<uint64_t>(List,Key);
            w.put<uint64_t>(Key,Image+KeyCodeVtable);w.put<uint32_t>(Key+0x20,0x6b);w.put<uint64_t>(Key+0x28,Icon);
            w.put<uint64_t>(Icon,Image+InputIconVtable);w.put<uint64_t>(Icon+0x20,Ref);w.put<uint64_t>(Icon+0x28,Ref+8);
            w.put<uint64_t>(Ref,Obj);w.put<uint64_t>(Ref+8,0);w.put<uint64_t>(Obj+0x10,123);w.put<uint64_t>(Obj+0x18,0);
        };
        CHECK(extra.step(s,Image,7,n)==0&&constructs==0);
        setup();w.put<uint32_t>(Key+0x20,0x69);CHECK(extra.step(s,Image,7,n)==0&&constructs==0);
        CHECK(has(extra.reports(),"key absent"));CHECK(extra.step(s,Image,7,n)==0&&extra.reports().empty());setup();
        w.put<uint64_t>(Key,Image+InputIconVtable);CHECK(!extra.step(s,Image,7,n)&&!constructs);setup();
        w.put<uint64_t>(Help,Image+InputIconVtable);CHECK(!extra.step(s,Image,7,n)&&!constructs);setup();
        w.put<uint64_t>(Icon,Image+KeyCodeVtable);CHECK(!extra.step(s,Image,7,n)&&!constructs);setup();
        w.put<uint64_t>(Icon+0x28,0);CHECK(!extra.step(s,Image,7,n)&&!constructs);setup();
        w.put<uint64_t>(Obj+0x10,0);CHECK(!extra.step(s,Image,7,n)&&!constructs);setup();
        w.put<uint64_t>(Ref,0);CHECK(!extra.step(s,Image,7,n)&&!constructs);setup();
        w.put<uint32_t>(Help+0x30,2);w.put<uint64_t>(List+8,Key);CHECK(!extra.step(s,Image,7,n)&&!constructs);setup();
        // A readable oversized resource array still must not construct anything.
        w.put<uint32_t>(Help+0x30,513);
        for(int i=0;i<512;++i)w.put<uint64_t>(List+8*i,Key+0x100);
        w.put<uint64_t>(Key+0x100,Image+KeyCodeVtable);w.put<uint32_t>(Key+0x120,0x69);w.put<uint64_t>(List+8*512,Key);
        CHECK(!extra.step(s,Image,7,n)&&constructs==0);setup();
        extra.reports();CHECK(!extra.step(s,Image,7,n)&&constructs==1&&updates==1); // placeholder is never applied
        CHECK(has(extra.reports(),"requested"));
        CHECK(!extra.step(s,Image,7,n)&&constructs==1&&extra.reports().empty());
        pending=false;CHECK(extra.step(s,Image,7,n)==Texture&&constructs==1);
        CHECK(has(extra.reports(),"loaded"));extra.applied();CHECK(has(extra.reports(),"applied"));extra.applied();CHECK(extra.reports().empty());
        CHECK(extra.step(s,Image,7,n)==Texture&&constructs==1&&extra.reports().empty());
        // Native rebind/table rebuilding is independent: no hash-table pointer was supplied or written.
        CHECK(w.get<uint64_t>(List)==Key&&w.get<uint32_t>(Key+0x20)==0x6b);
        extra.sync(s,Image,8,n);CHECK(releases==2&&released[0]==Hold&&released[1]==Normal);
        CHECK(extra.step(s,Image,8,n)==Texture&&constructs==2);
        w.put<uint64_t>(HudU+0x3c0,Service+0x100);extra.sync(s,Image,8,n);CHECK(releases==4);
        CHECK(extra.step(s,Image,8,n)==Texture&&constructs==3);
        extra.reset(n);CHECK(releases==6);extra.reset(n);CHECK(releases==6); // off/unload idempotent
        partial=true;CHECK(!extra.step(s,Image,8,n)&&constructs==4);CHECK(!extra.step(s,Image,8,n)&&constructs==4);
        extra.reset(n);CHECK(releases==8&&released[6]==0&&released[7]==Normal);
        partial=false;CHECK(extra.step(s,Image,8,n)==Texture&&constructs==5);
        w.put<uint64_t>(Help+0x100,Image+KeyHelpVtable);w.put<uint32_t>(Help+0x130,1);w.put<uint64_t>(Help+0x138,List);
        w.put<uint64_t>(Collection+0x328,Help+0x100);extra.sync(s,Image,8,n);CHECK(releases==10);
        CHECK(extra.step(s,Image,8,n)==Texture&&constructs==6);
        CHECK(!extra.step(s,Image,0,n)&&constructs==6&&releases==12);
        extra.reset(n);CHECK(releases==12);
        // Another key: the picture of the one before is given back, and its own is asked for.
        w.put<uint32_t>(Key+0x20,0x6b);w.put<uint64_t>(Collection+0x328,Help);CHECK(extra.step(s,Image,8,n)==Texture&&constructs==7);
        wanted=0x60;CHECK(!extra.step(s,Image,8,n,0x60)&&constructs==7&&releases==14);
        w.put<uint32_t>(Key+0x20,0x60);CHECK(extra.step(s,Image,8,n,0x60)==Texture&&constructs==8);
        extra.reset(n);CHECK(releases==16);
    }
    {   // Each renderer token owns its own text; a missing action keycap still allows details to update.
        RowRig r;constexpr uint64_t L=0x50000000,T=0x51000000,H=0x52000000,M=0x53000000;
        r.w.put<uint64_t>(L,Image+RowLogicVtable);r.w.put<uint64_t>(L+RenderSource,HudA);r.w.put<int32_t>(L+0xc0,0);
        r.w.put<uint64_t>(HudU+0x3c8,M);r.w.put<uint64_t>(M+0x20,M+0x100);r.w.put<uint32_t>(M+0x2c,4);
        RowRequest q=r.request();q.details=true;q.text=*rowText("0041");q.detail.text=*rowText("0042");q.vk=0x48;
        r.step(q,r.picture(),2);
        for(int i=0;i<RowCount;++i){const uint64_t item=L+RenderStride*i;
            r.w.put<uint32_t>(item+RenderToken,r.tokenAt(i));r.w.put<uint8_t>(item+RenderActive,r.activeAt(i));
            for(uint64_t off:{RenderText,RenderCaution,RenderGlyph}){
                const uint64_t e=T+0x1000*i+off;r.w.put<uint64_t>(item+off,e);
                r.w.put<uint64_t>(e,Image+(off==RenderGlyph?ImageVtable:TextVtable));r.w.put<uint64_t>(e+TextString,H);}
            r.w.put<uint64_t>(item+RenderString,H);}
        r.w.put<int32_t>(H+8,1);
        int action=0,detail=0,images=0;RowRenderNative n;
        n.text=[&](uint64_t e,const RowText& t){const int i=int((e-T)/0x1000);CHECK(i==2||i==3);CHECK(t[0]==(i==2?0x41:0x42));if(i==2)++action;else ++detail;};
        n.nativeText=[](uint64_t,uint64_t){};n.key=[](uint64_t,const std::array<uint32_t,4>&){return uint64_t(0);};n.image=[&](uint64_t,uint64_t){++images;};
        CHECK(renderRow(r.s,Image,L,q,r.picture(),n).find("not loaded")!=std::string::npos);
        CHECK(action==2&&detail==2&&images==0);
        r.w.put<uint32_t>(L+RenderStride*3+RenderToken,ModToken);action=detail=0;
        renderRow(r.s,Image,L,q,r.picture(),n);CHECK(action==2&&detail==0); // distinct token must match cached token
    }
    if(failures){std::fprintf(stderr,"promptlab: %d failure(s)\n",failures);return 1;}
    std::puts("promptlab tests ok");return 0;
}
