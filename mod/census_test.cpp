// The actor census (census.h, tickcensus.h) over a fake actor manager: the one cap, bad entries, the projections the
// features read (MULEs, camps, both gazer readers), and one build per tick shared by every reader.
#include "tickcensus.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
using namespace mod;
static int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"census oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
namespace {
struct Mem {
    std::map<uint64_t,std::vector<uint8_t>> at;
    void put(uint64_t a,const void* p,size_t n){auto& v=at[a];v.assign(static_cast<const uint8_t*>(p),static_cast<const uint8_t*>(p)+n);}
    template<class T> void put(uint64_t a,T v){put(a,&v,sizeof v);}
    void erase(uint64_t a){at.erase(a);}
    // A field inside a block put before (the block keeps its size).
    template<class T> void set(uint64_t block,uint64_t off,T v){auto& b=at.at(block);std::memcpy(b.data()+off,&v,sizeof v);}
    bool read(uint64_t a,void* out,size_t n) const {for(auto& [b,v]:at)if(a>=b&&a-b+n<=v.size()){std::memcpy(out,v.data()+(a-b),n);return true;}return false;}
};
constexpr uint64_t Base=0x10000000,Manager=0x20000000,List=0x21000000;
uint64_t unitAt(int i){return 0x30000000+uint64_t(i)*0x1000;}
uint64_t poolAt(int i){return 0x40000000+uint64_t(i)*0x10000;}
uint64_t actorAt(int i,int j){return 0x50000000+uint64_t(i)*0x100000+uint64_t(j)*0x2000;}
uint64_t locatorAt(int i,int j){return 0x60000000+uint64_t(i)*0x100000+uint64_t(j)*0x100;}
struct World {
    Mem m;std::vector<uint64_t> list;
    World(){m.put<uint64_t>(Base+game::GameActorManager::Slot,Manager);}
    void writeList(int32_t count){
        std::vector<uint8_t> b(0x450);std::memcpy(b.data()+game::GameActorManager::UnitCount,&count,4);uint64_t l=List;std::memcpy(b.data()+game::GameActorManager::Units,&l,8);
        m.put(Manager,b.data(),b.size());if(!list.empty())m.put(List,list.data(),list.size()*8);}
    // A unit of the given vtable with `n` live actors, each with a locator whose UUID is {tag, i, j}.
    int unit(uint64_t vtableRva,uint32_t n,uint32_t first=0,uint8_t tag=1){
        const int i=int(list.size());list.push_back(unitAt(i));
        std::vector<uint8_t> u(0x88);uint64_t vt=Base+vtableRva,pool=poolAt(i);std::memcpy(u.data(),&vt,8);std::memcpy(u.data()+game::GameActorUnit::FirstId,&first,4);
        std::memcpy(u.data()+game::GameActorUnit::ActorCount,&n,4);std::memcpy(u.data()+game::GameActorUnit::Actors,&pool,8);m.put(unitAt(i),u.data(),u.size());
        std::vector<uint64_t> actors(n);
        // The game's actor id: the class's own index (vt+0x38: MULE 1, camp 2, gazer 8), never the list position.
        const uint32_t index=vtableRva==game::DSMuleGameActorUnit::Vtable?1:vtableRva==game::DSMuleCPGameActorUnit::Vtable?2:vtableRva==game::DSGazerGameActorUnit::Vtable?8:0;
        for(uint32_t j=0;j<n;++j){actors[j]=actorAt(i,int(j));std::vector<uint8_t> a(0xea8);a[game::GameActor::Live]=1;uint64_t loc=locatorAt(i,int(j));
            const uint32_t id=(index<<13)|(first+j);std::memcpy(a.data()+game::GameActor::Id,&id,4);
            std::memcpy(a.data()+game::GameActor::Locator,&loc,8);double place[3]={double(i),double(j),1};std::memcpy(a.data()+game::GameActor::Place,place,24);
            uint32_t up=1;std::memcpy(a.data()+game::DSMuleGameActor::LifeState,&up,4);float life=100;std::memcpy(a.data()+game::DSGazerGameActor::Life,&life,4);
            m.put(actors[j],a.data(),a.size());
            uint8_t l[0x18]{};l[8]=tag;l[9]=uint8_t(i);l[10]=uint8_t(j);m.put(loc,l,sizeof l);}
        if(n)m.put(poolAt(i),actors.data(),actors.size()*8);
        return i;}
    discovery::Sampler sampler(){return discovery::Sampler([this](uint64_t a,void* out,size_t n){return m.read(a,out,n);},Base);}
};
}
// One cap for every reader: MaxUnits units are read, one more and the census is not readable (nothing is listed).
static void cap(){
    World w;w.unit(game::DSMuleGameActorUnit::Vtable,1);
    for(uint32_t i=1;i<census::MaxUnits;++i)w.list.push_back(0);
    w.writeList(int32_t(census::MaxUnits));auto s=w.sampler();
    {auto c=census::Census::take(s,Base);CHECK(c.readable()&&c.units().size()==census::MaxUnits&&enemies::readMules(c).size()==1);}
    w.list.push_back(0);w.writeList(int32_t(census::MaxUnits+1));
    {auto c=census::Census::take(s,Base);CHECK(!c.readable()&&c.count()==int32_t(census::MaxUnits+1)&&c.units().empty()&&enemies::readMules(c).empty());}
    w.writeList(-1);CHECK(!census::Census::take(s,Base).readable());
    w.writeList(0);{auto c=census::Census::take(s,Base);CHECK(c.readable()&&c.units().empty());}
    w.m.put<uint64_t>(Base+game::GameActorManager::Slot,0);CHECK(!census::Census::take(s,Base).readable());
}
// Bad entries are left out one by one; the rest stands, and a unit keeps its list position.
static void badEntries(){
    World w;
    w.list.push_back(0);                                                         // 0: a null entry
    const int mules=w.unit(game::DSMuleGameActorUnit::Vtable,4,8);               // 1: MULEs, ids 8..11
    w.list.push_back(0x7f000000);                                                // 2: a unit whose vtable is unreadable
    const int over=w.unit(game::DSMuleGameActorUnit::Vtable,2,census::IdSpan-1); // 3: ids past 0x2000: not a real pool
    const int gazers=w.unit(game::DSGazerGameActorUnit::Vtable,3);               // 4: gazers
    const int camps=w.unit(game::DSMuleCPGameActorUnit::Vtable,1);               // 5: a camp
    w.writeList(int32_t(w.list.size()));
    // MULEs: slot 1 null, slot 2 dead, slot 3's locator unreadable.
    {std::vector<uint64_t> p{actorAt(mules,0),0,actorAt(mules,2),actorAt(mules,3)};w.m.put(poolAt(mules),p.data(),p.size()*8);}
    w.m.set<uint8_t>(actorAt(mules,2),game::GameActor::Live,0);w.m.erase(locatorAt(mules,3));
    // Gazers: 0 has an identity, 1 no locator (made for the moment), 2 a locator whose UUID is zero.
    w.m.set<uint64_t>(actorAt(gazers,1),game::GameActor::Locator,0);
    {uint8_t z[0x18]{};w.m.put(locatorAt(gazers,2),z,sizeof z);}
    w.m.set<uint32_t>(actorAt(camps,0),game::DSMuleCPGameActor::Phase,5);
    auto s=w.sampler();auto c=census::Census::take(s,Base);
    CHECK(c.readable()&&c.units().size()==6);
    CHECK(c.units()[0].address==0&&c.units()[0].kind==census::Kind::Other);
    CHECK(!c.units()[2].vtableKnown&&c.units()[2].kind==census::Kind::Other);
    CHECK(c.units()[1].kind==census::Kind::Mule&&c.units()[4].kind==census::Kind::Gazer&&c.units()[5].kind==census::Kind::Camp);
    CHECK(!c.pool(size_t(over)).known);                                          // MUTANT_CENSUS_SPAN reads it
    CHECK(c.pool(size_t(mules)).known&&c.pool(size_t(mules)).first==8&&c.pool(size_t(mules)).count==4);
    const auto ms=enemies::readMules(c);
    CHECK(ms.size()==1);
    if(ms.size()==1)CHECK(ms[0].address==actorAt(mules,0)&&ms[0].id==((1u<<13)|8u)&&ms[0].uuid[1]==1&&ms[0].state==1);
    // Both gazer readers from one read: bts's lists the identified one (with its dynamic ones on request); the scan's
    // the identified one with its place and the game's actor id (the gazer class's index 8, not its list position 4,
    // which the scan's reader used); the zero UUID is never an identity (bts's reader listed it).
    const auto g=bts::readGazers(c),all=bts::readGazers(c,true);const auto sg=groupscan::readGazers(c);
    CHECK(g.size()==1&&all.size()==3&&sg.size()==1);
    if(g.size()==1&&sg.size()==1)CHECK(g[0].address==actorAt(gazers,0)&&g[0].uuid==sg[0].uuid&&sg[0].id==(8u<<13)&&sg[0].id!=(uint32_t(gazers)<<13)&&sg[0].at[0]==double(gazers)&&g[0].life==100);
    for(auto& x:all)if(x.address!=actorAt(gazers,0))CHECK(x.uuid==(std::array<uint8_t,16>{}));
    const auto cs=enemies::readCamps(c);CHECK(cs.size()==1&&cs[0].phase==5);
    CHECK(c.decodes()==3);
    // By id as the game finds it: the gazer class's index 8 with pool index 0, though the unit is 4th in the list (the
    // spawners' actorOf took the index as the list position); a dead or null slot, or an id the actor does not hold, is 0.
    CHECK(c.actorById(8u<<13)==actorAt(gazers,0)&&c.actorById((8u<<13)|1u)==actorAt(gazers,1));
    CHECK(c.actorById((1u<<13)|8u)==actorAt(mules,0)&&!c.actorById((1u<<13)|9u)&&!c.actorById((1u<<13)|10u));
    CHECK(!c.actorById((2u<<13)|8u)&&!c.actorById(game::GameActor::NoActor)&&c.actorById((2u<<13)|0u)==actorAt(camps,0));
    // The census's forms and the sampler's forms agree.
    CHECK(enemies::readMules(s,Base).size()==1&&bts::readGazers(s,Base).size()==1&&groupscan::readGazers(s,Base).size()==1&&enemies::readCamps(s,Base).size()==1);
}
// One build per tick, shared by every reader; a new tick or the mod's own write reads again.
static void oncePerTick(){
    World w;const int mules=w.unit(game::DSMuleGameActorUnit::Vtable,2);w.unit(game::DSGazerGameActorUnit::Vtable,1);w.unit(game::DSMuleCPGameActorUnit::Vtable,1);
    w.writeList(int32_t(w.list.size()));
    {std::vector<uint8_t> b(game::DSBaggage2Manager::Carriers+8);w.m.put(0x70000000,b.data(),b.size());w.m.put<uint64_t>(Base+game::DSBaggage2Manager::Slot,0x70000000);}
    auto s=w.sampler();census::TickCensus t;
    t.tick(1);
    const auto before=s.reads;
    CHECK(t.mules(s).size()==2&&t.camps(s).size()==1&&t.gazers(s).size()==1&&t.gazers(s,true).size()==1&&t.scanGazers(s).size()==1);t.carts(s);
    const auto first=s.reads-before;
    CHECK(t.mules(s).size()==2&&t.camps(s).size()==1&&t.gazers(s).size()==1&&t.scanGazers(s).size()==1);t.carts(s);
    CHECK(s.reads-before==first);                                               // the second round read nothing
    CHECK(t.stats().builds==2);                                                 // the actor census and the carts, once each
    // What the game does in the tick is seen from the next tick on (or after the mod's own write).
    w.m.set<uint32_t>(actorAt(mules,0),game::DSMuleGameActor::LifeState,4);
    CHECK(t.mules(s)[0].state==1);
    t.tick(1);CHECK(t.mules(s)[0].state==1&&t.stats().builds==2);              // the same tick again: no new read
    t.tick(2);CHECK(t.mules(s)[0].state==4&&t.stats().builds==3);
    w.m.set<uint32_t>(actorAt(mules,0),game::DSMuleGameActor::LifeState,3);
    t.invalidate();CHECK(t.mules(s)[0].state==3&&t.stats().builds==4&&t.stats().invalidations==1);
    // The locator UUIDs are remembered across ticks, and forgotten with another manager.
    w.m.set<uint8_t>(locatorAt(mules,0),8,0x77);t.tick(3);CHECK(t.mules(s)[0].uuid[0]==1);
    w.m.put<uint64_t>(Base+game::GameActorManager::Slot,Manager+0x1000);
    {std::vector<uint8_t> b(0x450);int32_t n=int32_t(w.list.size());uint64_t l=List;std::memcpy(b.data()+game::GameActorManager::UnitCount,&n,4);std::memcpy(b.data()+game::GameActorManager::Units,&l,8);w.m.put(Manager+0x1000,b.data(),b.size());}
    t.tick(4);CHECK(t.mules(s)[0].uuid[0]==0x77);
}
int main(){
    cap();badEntries();oncePerTick();
    if(failures){std::fprintf(stderr,"%d census failures\n",failures);return 1;}
    std::puts("census tests passed");return 0;
}
