#include "enemies.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
using namespace mod::enemies;
static int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"enemy oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
static Mule mule(uint8_t n,uint32_t state,uint32_t flags=0){Mule m;m.address=0x1000+n;m.uuid[0]=n;m.uuid[9]=n;m.state=state;m.flags=flags;return m;}
// A clone of the mod's (muleat.cpp): the locator UUID "openstra" and a serial in bytes 8-15, so every clone has one key().
static Mule clone(uint8_t n,uint32_t state,uint32_t flags=0){Mule m;m.address=0x3000+n;std::memcpy(m.uuid.data(),"openstra",8);m.uuid[8]=n;m.state=state;m.flags=flags;m.clone=true;return m;}
struct Mem { std::map<uint64_t,std::vector<uint8_t>> at; void put(uint64_t a,const void* p,size_t n){auto& v=at[a];v.assign(static_cast<const uint8_t*>(p),static_cast<const uint8_t*>(p)+n);}
    template<class T> void put(uint64_t a,T v){put(a,&v,sizeof v);}
    bool read(uint64_t a,void* out,size_t n) const {for(auto& [b,v]:at)if(a>=b&&a-b+n<=v.size()){std::memcpy(out,v.data()+(a-b),n);return true;}return false;} };
// readMules over a fake actor manager: one MULE unit with a native MULE and a clone.
static void readMulesMarksClones(){
    Mem mem;
    const uint64_t base=0x10000000,manager=0x20000000,units=0x21000000,unit=0x22000000,array=0x23000000,actor0=0x24000000,actor1=0x25000000,loc0=0x26000000,loc1=0x27000000;
    mem.put<uint64_t>(base+0x7bbb8c0,manager);
    { std::vector<uint8_t> m(0x450);int32_t one=1;std::memcpy(m.data()+0x440,&one,4);std::memcpy(m.data()+0x448,&units,8);mem.put(manager,m.data(),m.size()); }
    mem.put<uint64_t>(units,unit);
    { std::vector<uint8_t> u(0x50);uint64_t vt=base+0x3db71b8;uint32_t two=2;std::memcpy(u.data(),&vt,8);std::memcpy(u.data()+0x40,&two,4);std::memcpy(u.data()+0x48,&array,8);mem.put(unit,u.data(),u.size()); }
    { uint64_t a[2]={actor0,actor1};mem.put(array,a,sizeof a); }
    for(auto [actor,loc]:{std::pair<uint64_t,uint64_t>{actor0,loc0},{actor1,loc1}}){std::vector<uint8_t> b(0xea8);b[0x20]=1;std::memcpy(b.data()+0x18,&loc,8);uint32_t up=1;std::memcpy(b.data()+0xea0,&up,4);mem.put(actor,b.data(),b.size());}
    { uint8_t u[0x18]{};u[8]=0x42;mem.put(loc0,u,sizeof u); }
    { uint8_t u[0x18]{};std::memcpy(u+8,"openstra",8);u[16]=7;mem.put(loc1,u,sizeof u); }
    mod::discovery::Sampler s{[&mem](uint64_t a,void* out,size_t n){return mem.read(a,out,n);},base};
    auto ms=readMules(s,base);
    CHECK(ms.size()==2);
    if(ms.size()==2){CHECK(!ms[0].clone&&ms[0].uuid[0]==0x42);CHECK(ms[1].clone);}
}
int main(){
    CHECK(condition(1,0)==Up&&condition(2,0x2040000)==Up&&condition(5,0)==Up);
    CHECK(condition(4,1u<<19)==Knocked&&condition(4,1u<<20)==Fainted&&condition(4,1u<<21)==Asleep&&condition(3,0)==Dead);
    { std::array<uint8_t,16> u{};for(int i=0;i<16;++i)u[size_t(i)]=0xff;CHECK(key(u)==(uint64_t(1)<<52)-1); }
    // Only a MULE seen standing and then down is news; the first look learns; each defeat once.
    { Sync s;CHECK(s.observe({mule(1,1),mule(2,4,1u<<20)}).empty());
      CHECK(s.observe({mule(1,1),mule(2,4,1u<<20),mule(3,3)}).empty());             // 3 was never seen standing
      CHECK(s.observe({mule(1,4,1u<<21),mule(2,4,1u<<20)}).empty());                 // down at one look: not yet
      auto d=s.observe({mule(1,4,1u<<21),mule(2,4,1u<<20)});CHECK(d.size()==1&&d[0].key==key(mule(1,1).uuid)&&d[0].kind==Asleep);
      CHECK(s.observe({mule(1,4,1u<<21)}).empty());
      CHECK(s.observe({mule(1,1)}).empty());CHECK(s.observe({mule(1,4,1u<<19)}).empty());CHECK(s.observe({mule(1,1)}).empty());   // down for a moment only: never news
      CHECK(s.observe({mule(1,3)}).empty());auto e=s.observe({mule(1,3)});CHECK(e.size()==1&&e[0].kind==Dead); }   // up again, down again
    // What this side put down for the partner is not sent back; the partner's report is applied to a standing MULE only.
    { Sync s;std::vector<Mule> v{mule(1,1),mule(2,4,1u<<19)};s.observe(v);
      Down a{key(mule(1,1).uuid),Fainted},b{key(mule(2,1).uuid),Fainted},c{key(mule(9,1).uuid),Fainted};
      auto* m=s.wanted(v,a);CHECK(m&&m->address==0x1001);CHECK(!s.wanted(v,b));CHECK(!s.wanted(v,c));
      s.applied(a.key);CHECK(s.observe(v).empty());CHECK(s.observe({mule(1,4,1u<<20),mule(2,4,1u<<19)}).empty());
      CHECK(s.observe({mule(1,4,1u<<20),mule(2,4,1u<<19)}).empty());CHECK(s.observe({mule(1,4,1u<<20),mule(2,4,1u<<19)}).empty());
      CHECK(s.observe({mule(1,1),mule(2,4,1u<<19)}).empty());s.observe({mule(1,4,1u<<19),mule(2,4,1u<<19)});auto d=s.observe({mule(1,4,1u<<19),mule(2,4,1u<<19)});CHECK(d.size()==1); }   // later, by this player: news
    // On joining: the MULEs that are down now, with how.
    { auto all=Sync::everything({mule(1,1),mule(2,4,1u<<20),mule(3,3),mule(4,5)});
      CHECK(all.size()==2&&all[0].key==key(mule(2,1).uuid)&&all[0].kind==Fainted&&all[1].kind==Dead); }
    // Camps: one that goes on alert after being seen calm is news, once; the partner's alert applies to a calm camp only.
    { auto camp=[](uint8_t n,uint32_t phase){Camp c;c.address=0x2000+n;c.uuid[1]=n;c.phase=phase;return c;};
      CampSync s;CHECK(s.observe({camp(1,0),camp(2,5)}).empty());
      auto a=s.observe({camp(1,5),camp(2,5),camp(3,5)});CHECK(a.size()==1&&a[0]==key(camp(1,0).uuid));
      CHECK(s.observe({camp(1,5),camp(2,5)}).empty());
      std::vector<Camp> v{camp(1,5),camp(2,0)};CHECK(!s.wanted(v,key(camp(1,0).uuid)));CHECK(!s.wanted(v,key(camp(7,0).uuid)));
      auto* w=s.wanted(v,key(camp(2,0).uuid));CHECK(w&&w->address==0x2002);
      s.observe(v);s.applied(key(camp(2,0).uuid));CHECK(s.observe(v).empty());        // still calm right after the request
      CHECK(s.observe({camp(1,5),camp(2,3)}).empty());CHECK(s.observe({camp(1,5),camp(2,5)}).empty());
      s.observe({camp(1,5),camp(2,0)});auto b=s.observe({camp(1,5),camp(2,5)});CHECK(b.size()==1); }   // calm, then alerted by this player: news
    // The mod's clones all have one key: a clone's down is never news, the partner's down never lands on a clone, and
    // joining never reports one. Two clones that differ only in bytes 8-15 must not stand for each other.
    { CHECK(isClone(clone(1,1).uuid)&&!isClone(mule(1,1).uuid));
      CHECK(key(clone(1,1).uuid)==key(clone(2,1).uuid));                               // what made the bug
      Sync s;s.observe({clone(1,1),clone(2,1),mule(3,1)});
      CHECK(s.observe({clone(1,4,1u<<19),clone(2,1),mule(3,1)}).empty());
      CHECK(s.observe({clone(1,4,1u<<19),clone(2,1),mule(3,1)}).empty());
      CHECK(s.observe({clone(1,4,1u<<19),clone(2,4,1u<<19),mule(3,1)}).empty());
      CHECK(s.observe({clone(1,4,1u<<19),clone(2,4,1u<<19),mule(3,1)}).empty());
      std::vector<Mule> v{clone(1,1),clone(2,1),mule(3,1)};
      CHECK(!s.wanted(v,{key(clone(1,1).uuid),Knocked}));
      auto* m=s.wanted(v,{key(mule(3,1).uuid),Knocked});CHECK(m&&m->address==0x1003);
      CHECK(Sync::everything({clone(1,4,1u<<20),clone(2,3),mule(3,1)}).empty()); }
    readMulesMarksClones();
    CHECK(!alarmed(0)&&!alarmed(2)&&alarmed(3)&&alarmed(5)&&!alarmed(6));
    if(!failures)std::puts("enemy condition, key and sync checks passed");
    return failures?1:0;
}
