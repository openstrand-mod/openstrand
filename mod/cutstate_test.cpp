// The cutscene state reader (cutstate.h) over fake memory: the kind from the game-state words, the entity's component
// search, the sequence and its root, the pinned functions, the steady tracker and the group's clusters.
#include "cutstate.h"
#include "gamelayout.h"
#include <cstdio>
#include <cstring>
#include "../common/test_support.h"
using namespace mod::cutstate;
namespace {
struct Fake : testsup::Memory {
    const uint64_t base=0x140000000,gs=0x100000,entity=0x200000,keys=0x210000,comps=0x220000,comp=0x230000,seq=0x300000,root=0x310000,ref=0x320000,entry=0x330000,res=0x340000;
    mod::discovery::Sampler sampler;
    Fake():sampler([this](uint64_t a,void* o,size_t n){return read(a,o,n);},base){}
    void q(uint64_t a,uint64_t v){put(a,v);}void d(uint64_t a,int32_t v){put(a,v);}
    // The entity has three components; the sequence type is {key 7, range 0}; the second one is the sequence component.
    void setup(){
        q(base+mod::game::DSGameState::Slot,gs);q(gs,base+mod::game::DSGameState::Vtable);q(gs+8,0);q(gs+0x10,0);
        put(base+SequenceType,uint16_t(7));put(base+SequenceType+2,uint16_t(0));
        q(entity+Components+ComponentsList,comps);d(entity+Components+ComponentsCount,3);q(entity+Components+ComponentsKeys,keys);
        put(keys,int16_t(3));put(keys+2,int16_t(7));put(keys+4,int16_t(9));
        q(comps,0x400000);q(comps+8,comp);q(comps+16,0x410000);
        q(comp+ComponentSequence,seq);
        d(seq+SeqFrame,120);d(seq+SeqStop,900);d(seq+SeqNext,121);q(seq+SeqParent,root+WeakBias);
        q(root+SeqParent,0);d(root+SeqFrame,95);q(root+SeqResource,ref);q(ref,entry);q(ref+RefFlags,uint64_t(1)<<59);q(entry+EntryResource,res);
        for(unsigned i=0;i<16;++i)put(res+ResGuid+i,uint8_t(0xa0+i));
    }
};
void kinds(){
    CHECK(kindOf(0)==Kind::None);
    CHECK(kindOf(GsCutscene)==Kind::Cutscene);
    CHECK(kindOf(GsMovie)==Kind::Movie&&kindOf(GsMovie|GsCutscene)==Kind::Movie);
    CHECK(kindOf(GsInGame)==Kind::InGame&&kindOf(GsInGame|GsCutscene)==Kind::InGame);
    // The private room one walks in carries the Cutscene bit: no cutscene. The room before it settles (no StayPrivateRoom) is one.
    CHECK(kindOf(GsCutscene|GsPrivateRoom|GsStayRoom)==Kind::None);
    CHECK(kindOf(GsCutscene|GsPrivateRoom)==Kind::Cutscene);
    CHECK(std::string(kindName(Kind::InGame))=="in-game cutscene");
}
void reading(){
    Fake f;f.setup();
    f.q(f.gs+8,GsCutscene);f.q(f.gs+0x10,GsMovie);
    auto r=read(f.sampler,f.entity);
    CHECK(r.gsKnown&&r.kind==Kind::Movie&&r.gs==(GsCutscene|GsMovie));   // current | requested
    CHECK(r.lookedUp&&r.bound&&r.frameKnown&&r.frame==120&&r.stop==900&&r.next==121);
    CHECK(r.steps==1&&r.root==f.root&&r.rootFrameKnown&&r.rootFrame==95);
    CHECK(r.rootLoaded&&r.rootGuid()&&r.guid[0]==0xa0&&r.guid[15]==0xaf);
    CHECK(describe(r).find("root=a0a1a2")!=std::string::npos&&describe(r).find("frame=120 stop=900 next=121")!=std::string::npos);
    // A sequence with no parent is its own root.
    f.q(f.seq+SeqParent,0);f.q(f.seq+SeqResource,f.ref);
    r=read(f.sampler,f.entity);CHECK(r.steps==0&&r.root==f.seq&&r.rootLoaded&&r.guid[0]==0xa0);
    f.q(f.seq+SeqParent,f.root+WeakBias);
    // The entity's own component table: the sequence key found by a lower bound (not the first key that is greater or equal by luck).
    f.put(f.keys,int16_t(5));f.put(f.keys+2,int16_t(7));f.put(f.keys+4,int16_t(7));f.q(f.comps+16,0x410000);
    r=read(f.sampler,f.entity);CHECK(r.bound);                                   // the first of equal keys
    f.put(f.keys,int16_t(3));f.put(f.keys+2,int16_t(7));f.put(f.keys+4,int16_t(9));
    // The type's range: a key within range matches, one beyond does not.
    f.put(f.keys+2,int16_t(8));r=read(f.sampler,f.entity);CHECK(r.lookedUp&&!r.bound);   // 8 - 7 > range 0
    f.put(f.base+SequenceType+2,uint16_t(1));r=read(f.sampler,f.entity);CHECK(r.bound);     // within range 1
    f.put(f.keys+2,int16_t(7));f.put(f.base+SequenceType+2,uint16_t(0));
    // The type is filled in at run time: until it is, nothing is searched.
    f.put(f.base+SequenceType,uint16_t(0xffff));r=read(f.sampler,f.entity);CHECK(!r.lookedUp&&!r.bound&&std::string(r.why)=="components unreadable");
    f.put(f.base+SequenceType,uint16_t(7));
    // No sequence in the component (an actor with the component but no sequence playing).
    f.q(f.comp+ComponentSequence,0);r=read(f.sampler,f.entity);CHECK(r.lookedUp&&!r.bound&&!r.frameKnown);f.q(f.comp+ComponentSequence,f.seq);
    // No such component at all.
    f.put(f.keys+2,int16_t(6));r=read(f.sampler,f.entity);CHECK(r.lookedUp&&!r.bound&&std::string(r.why)=="no sequence component");f.put(f.keys+2,int16_t(7));
    // A resource not loaded: no GUID, however the entry reads.
    f.q(f.ref+RefFlags,0);r=read(f.sampler,f.entity);CHECK(r.bound&&!r.rootLoaded&&!r.rootGuid()&&std::string(r.why)=="resource not loaded");f.q(f.ref+RefFlags,uint64_t(1)<<59);
    // A parent handle that is not a handle is refused, never followed.
    f.q(f.seq+SeqParent,0x1000);r=read(f.sampler,f.entity);CHECK(!r.rootLoaded&&std::string(r.why)=="parent unreadable");f.q(f.seq+SeqParent,f.root+WeakBias);
    // A parent loop ends at the step limit (never an endless walk).
    f.q(f.root+SeqParent,f.seq+WeakBias);r=read(f.sampler,f.entity);CHECK(r.steps==MaxSteps);f.q(f.root+SeqParent,0);
    // Unreadable memory is not a zero.
    f.deny(f.seq+SeqFrame,4);r=read(f.sampler,f.entity);CHECK(r.bound&&!r.frameKnown);
    // The game state is read only through its class.
    Fake g;g.setup();g.q(g.gs,0x1234);r=read(g.sampler,g.entity);CHECK(!r.gsKnown&&r.kind==Kind::None&&r.bound);
    r=read(g.sampler,0);CHECK(!r.lookedUp&&std::string(r.why)=="no entity");
}
Reading cut(Kind k,const Guid& root,bool loaded=true){Reading r;r.gsKnown=true;r.kind=k;r.bound=r.lookedUp=true;r.rootLoaded=loaded;r.guid=root;r.frameKnown=true;r.frame=10;r.stop=99;r.next=11;return r;}
void tracker(){
    Guid a{},b{},zero{};a[0]=1;b[0]=2;
    Tracker t;
    CHECK(t.feed(cut(Kind::None,zero),0).kind==Kind::None&&t.now().cutNo==0);
    // A cutscene rises: its number, its time, the root the first non-zero time.
    auto o=t.feed(cut(Kind::Cutscene,zero),1000);CHECK(o.kind==Kind::Cutscene&&o.cutNo==1&&o.kindSince==1000&&!o.rootKnown);
    o=t.feed(cut(Kind::Cutscene,a),1100);CHECK(o.rootKnown&&o.root==a&&o.rootSince==1100);
    // A zero root (the resource gone for a moment) never replaces the last one.
    o=t.feed(cut(Kind::Cutscene,zero),1200);CHECK(o.rootKnown&&o.root==a&&o.rootSince==1100);
    o=t.feed(cut(Kind::Cutscene,a),1250);CHECK(o.rootSince==1100);
    // The log hears of a root that comes after the cutscene began (live: "root unknown" was the only line for cs02_s03300), once each.
    { Tracker u;double seen=0;
      CHECK(!rootNews(u.feed(cut(Kind::Cutscene,zero),1000),seen));            // began, root not read yet: the kind line says so
      CHECK(rootNews(u.feed(cut(Kind::Cutscene,a),1100),seen));                // the root arrives later: told
      CHECK(!rootNews(u.feed(cut(Kind::Cutscene,a),1200),seen)&&!rootNews(u.feed(cut(Kind::Cutscene,zero),1250),seen));   // same root, or a gap in the reading: not again
      CHECK(rootNews(u.feed(cut(Kind::Cutscene,b),1300),seen));                // another root in the same run: told
      u.feed(cut(Kind::None,zero),1400);CHECK(!rootNews(u.feed(cut(Kind::None,zero),1800),seen)&&seen==0);   // over: forgotten
      CHECK(rootNews(u.feed(cut(Kind::Cutscene,b),1900),seen)); }             // the next cutscene's root, even the same one: told
    // A gap shorter than the fall is no end (back to back sequences); a longer one is, and the root is forgotten.
    o=t.feed(cut(Kind::None,zero),1400);CHECK(o.kind==Kind::Cutscene&&o.cutNo==1);
    o=t.feed(cut(Kind::Cutscene,a),1500);CHECK(o.kind==Kind::Cutscene&&o.cutNo==1);
    o=t.feed(cut(Kind::None,zero),1600);o=t.feed(cut(Kind::None,zero),1799);CHECK(o.kind==Kind::Cutscene);
    o=t.feed(cut(Kind::None,zero),1800);CHECK(o.kind==Kind::None&&!o.rootKnown);
    o=t.feed(cut(Kind::Movie,b),2000);CHECK(o.kind==Kind::Movie&&o.cutNo==2&&o.root==b&&o.rootSince==2000);
    // A movie into an in-game cutscene is a new segment of one run (the kind time moves, the number does not).
    o=t.feed(cut(Kind::InGame,b),2500);CHECK(o.cutNo==2&&o.kindSince==2500&&o.root==b);
    // Another root inside the run: seen first now.
    o=t.feed(cut(Kind::InGame,a),3000);CHECK(o.root==a&&o.rootSince==3000);
    // The frames follow the reading, and are unknown when it did not read them.
    auto lost=cut(Kind::InGame,a);lost.frameKnown=false;o=t.feed(lost,3100);CHECK(!o.frameKnown&&o.kind==Kind::InGame);
    t.reset();CHECK(t.now().cutNo==0&&t.now().kind==Kind::None);
}
void links(){
    Guid a{},b{},zero{};a[0]=1;b[0]=2;
    CHECK(linked(a,1000,a,1000)&&linked(a,1000,a,5999)&&linked(a,6000,a,1000)&&!linked(a,1000,a,6001)&&!linked(a,6001,a,1000));
    CHECK(!linked(a,1000,b,1000));
    CHECK(!linked(zero,1000,zero,1000));   // two unknown roots are no cutscene in common
    CHECK(linked(a,1000,a,9000,10000));
}
void together(){
    using M=Together::Member;
    Together t;
    auto say=[&](int64_t party,uint64_t key,double first,double heard,Kind k=Kind::Cutscene){t.say(M{party,key,k,first,heard});};
    say(1,77,1000,1000);say(2,77,3000,3000);say(3,77,6000,6000);   // 1-2 and 2-3 are within 5 s, 1-3 are 5 s apart
    auto c=t.cuts(6000,45000);CHECK(c.size()==1&&c[0].parties.size()==3&&c[0].key==77);
    CHECK(t.sameCut(1,2,6000,45000)&&t.sameCut(1,3,6000,45000)&&!t.sameCut(1,1,6000,45000));
    // The same cutscene played again much later is another cluster.
    say(4,77,20000,20000);c=t.cuts(20000,45000);CHECK(c.size()==2&&c[0].parties.size()==3&&c[1].parties==std::vector<int64_t>{4});
    CHECK(!t.sameCut(1,4,20000,45000));
    // Another cutscene is another cluster; a lone player is a cluster of one.
    say(5,88,1000,1000);c=t.cuts(20000,45000);CHECK(c.size()==3);
    const auto* mine=t.cutOf(c,5);CHECK(mine&&mine->key==88&&mine->parties.size()==1);
    // Said again, it keeps its first time (the link window is about when it began, not when it was last heard).
    say(1,77,9999,8000);c=t.cuts(8000,45000);CHECK(t.cutOf(c,1)&&t.cutOf(c,1)->firstMs==1000);
    // A player not heard for the stale time is gone from the clusters; leaving removes him.
    say(2,77,3000,100000);c=t.cuts(100000,45000);CHECK(c.size()==1&&c[0].parties==std::vector<int64_t>{2});
    t.leave(2);c=t.cuts(100000,45000);CHECK(c.empty());
    // A key said by a new cutscene of a player replaces his old one.
    Together u;u.say(M{1,5,Kind::Cutscene,0,0});u.say(M{1,6,Kind::Movie,10,10});c=u.cuts(10,45000);CHECK(c.size()==1&&c[0].key==6&&c[0].kind==Kind::Movie);
    u.say(M{0,5,Kind::Cutscene,0,0});u.say(M{2,0,Kind::Cutscene,0,0});CHECK(u.size()==1);   // no party or no key: nobody
    Together v;for(int i=1;i<=100;++i)v.say(M{i,uint64_t(i),Kind::Cutscene,double(i),double(i)});CHECK(v.size()<=64);
}
void pinned(){
    // The pins' bytes laid into fake memory: every function must be there, and the type operand must be the sequence type.
    // A table proven for a base is not read again, so each case has a base of its own.
    struct Image : testsup::Memory {
        uint64_t base;mod::discovery::Sampler sampler;
        explicit Image(uint64_t b):base(b),sampler([this](uint64_t a,void* o,size_t n){return read(a,o,n);},b){
            for(auto& p:pins())for(size_t i=0;i<p.bytes.size();++i)put(base+p.rva+i,p.bytes[i]>=0?uint8_t(p.bytes[i]):uint8_t(0));
            rip(IsBound+IsBoundTypeOperand,3,7,SequenceType);rip(IsBound+IsBoundCall,1,5,Lookup);
            sampler.sections={{base,0x4000000,true}};}
        void rip(uint64_t at,unsigned dispAt,unsigned len,uint64_t target){put(base+at+dispAt,int32_t(int64_t(target)-int64_t(at+len)));}
    };
    {Image i(0x150000000);i.put(i.base+0x22b2a60+3,uint8_t(0));CHECK(verify(i.sampler)=="component lookup (0x22b2a60) differs from the pinned build");}
    {Image i(0x160000000);i.rip(IsBound+IsBoundTypeOperand,3,7,SequenceType+0x10);CHECK(verify(i.sampler)=="the sequence bound test does not use the sequence type");}
    {Image i(0x170000000);i.rip(IsBound+IsBoundCall,1,5,Lookup+0x10);CHECK(verify(i.sampler)=="the sequence bound test does not call the component lookup");}
    {Image i(0x180000000);CHECK(verify(i.sampler).empty());}
    {Image i(0x190000000);i.sampler.sections={{i.base,0x1000,true}};CHECK(!verify(i.sampler).empty());}   // the code is not where the pins say
}
}
int main(){
    kinds();reading();tracker();links();together();pinned();
    if(failures)std::fprintf(stderr,"cutstate: %u failures\n",failures);else std::puts("cutstate: all checks passed");
    return failures?1:0;
}
