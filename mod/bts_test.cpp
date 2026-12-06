#include "bts.h"
#include <cstdio>
#include <cstring>
#include <map>
using namespace mod::bts;
static int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"bt oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
static Gazer gazer(uint8_t n,float life,uint32_t flags=0){Gazer g;g.address=0x1000+n;g.uuid[0]=n;g.uuid[9]=n;g.life=life;g.flags=flags;return g;}
// readCatchers over a fake catcher manager: two Octpus catchers of one territory and one of none (record +0x30 null).
static void readCatchersKeys(){
    std::map<uint64_t,std::vector<uint8_t>> mem;
    auto put=[&](uint64_t a,const void* p,size_t n){mem[a].assign(static_cast<const uint8_t*>(p),static_cast<const uint8_t*>(p)+n);};
    auto put8=[&](uint64_t a,uint64_t v){put(a,&v,8);};
    const uint64_t base=0x10000000,manager=0x20000000,records=0x21000000,territory=0x22000000;
    put8(base+0x7bee060,manager);
    { std::vector<uint8_t> m(0x98);int32_t n=3;std::memcpy(m.data()+0x88,&n,4);std::memcpy(m.data()+0x90,&records,8);put(manager,m.data(),m.size()); }
    std::vector<uint8_t> recs(0x110*3);
    for(uint32_t i=0;i<3;++i){
        const uint64_t entity=0x30000000+0x1000000*i,list=entity+0x800,part=entity+0x1000,weak=entity+0x20;uint32_t id=500-i;
        uint8_t* r=recs.data()+0x110*i;std::memcpy(r,&weak,8);std::memcpy(r+0x20,&id,4);r[0x28]=0;
        const uint64_t t=i<2?territory:0;std::memcpy(r+0x30,&t,8);
        { std::vector<uint8_t> e(0xa0);int32_t one=1;std::memcpy(e.data()+0x90,&one,4);std::memcpy(e.data()+0x98,&list,8);put(entity,e.data(),e.size()); }
        put8(list,part);
        { std::vector<uint8_t> c(0x140);uint64_t vt=base+0x3daf340;float life[2]={1000.f,500.f+100.f*float(i)};std::memcpy(c.data(),&vt,8);std::memcpy(c.data()+0x48,&entity,8);std::memcpy(c.data()+0x58,&id,4);std::memcpy(c.data()+0x138,life,8);put(part,c.data(),c.size()); }
    }
    put(records,recs.data(),recs.size());
    { uint8_t t[0x18]{};t[8]=0xe9;t[23]=0x86;put(territory,t,sizeof t); }
    mod::discovery::Sampler s{[&mem](uint64_t a,void* out,size_t n){for(auto& [b,v]:mem)if(a>=b&&a-b+n<=v.size()){std::memcpy(out,v.data()+(a-b),n);return true;}return false;},base};
    auto cs=readCatchers(s,base);
    std::array<uint8_t,16> uuid{};uuid[0]=0xe9;uuid[15]=0x86;
    CHECK(cs.size()==3);
    if(cs.size()==3){
        CHECK(cs[0].id==500&&cs[1].id==499&&cs[0].percent>49.9f&&cs[0].percent<50.1f);
        CHECK(cs[0].key==catcherKey(uuid,0,0)&&cs[1].key==catcherKey(uuid,0,1)&&cs[2].key==catcherKey({},0,0)); }
}
int main(){
    // A gazer seen alive and then destroyed is news once; the first look learns; one never seen alive is not news.
    { GazerSync s;CHECK(s.observe({gazer(1,300),gazer(2,0)}).empty());
      CHECK(s.observe({gazer(1,300),gazer(2,0),gazer(3,0)}).empty());
      auto d=s.observe({gazer(1,0),gazer(2,0),gazer(3,0)});CHECK(d.size()==1&&d[0]==key(gazer(1,1).uuid));
      CHECK(s.observe({gazer(1,0)}).empty());
      CHECK(s.observe({gazer(1,800)}).empty());CHECK(s.observe({gazer(1,-1)}).size()==1); }      // back, destroyed again
    // The game's own short-lived gazers are not shared; a whole area gone at once is not a kill.
    { GazerSync s;s.observe({gazer(1,300,1u<<20),gazer(2,300)});auto d=s.observe({gazer(1,0,1u<<20),gazer(2,0)});CHECK(d.size()==1&&d[0]==key(gazer(2,1).uuid)); }
    { GazerSync s;std::vector<Gazer> a,b;for(uint8_t i=1;i<=MassDeath+1;++i){a.push_back(gazer(i,300));b.push_back(gazer(i,0));}
      s.observe(a);CHECK(s.observe(b).empty());
      GazerSync t;a.pop_back();b.pop_back();t.observe(a);CHECK(t.observe(b).size()==MassDeath); }
    // On joining: the gazers destroyed now, not the game's short-lived ones.
    { auto all=GazerSync::everything({gazer(1,300),gazer(2,0),gazer(3,0,1u<<20),gazer(4,-1)});
      CHECK(all.size()==2&&all[0]==key(gazer(2,1).uuid)&&all[1]==key(gazer(4,1).uuid)); }
    // The partner's kill applies to a living gazer known here.
    { std::vector<Gazer> v{gazer(1,300),gazer(2,0)};
      auto* g=GazerSync::wanted(v,key(gazer(1,1).uuid));CHECK(g&&g->address==0x1001);
      CHECK(!GazerSync::wanted(v,key(gazer(2,1).uuid)));CHECK(!GazerSync::wanted(v,key(gazer(9,1).uuid))); }
    // What this side destroyed for the partner is not sent back, once.
    { GazerSync s;s.observe({gazer(1,300),gazer(2,300)});s.applied(key(gazer(1,1).uuid));
      auto d=s.observe({gazer(1,0),gazer(2,0)});CHECK(d.size()==1&&d[0]==key(gazer(2,1).uuid));
      s.observe({gazer(1,300)});CHECK(s.observe({gazer(1,0)}).size()==1); }
    // Fights: a start is news at once and again while it runs; a newly cleared sphere is news; the first look learns.
    { FightSync s;Fights idle{true,0,2},on{true,1,2},won{true,0,3},fewer{true,0,1},blind{};
      CHECK(s.observe(on).empty());CHECK(s.observe(idle).empty());
      auto a=s.observe(on);CHECK(a.size()==1&&a[0]==FightOn);
      int repeats=0;for(int i=0;i<FightSync::RepeatLooks*2;++i)for(auto w:s.observe(on))if(w==FightOn)++repeats;
      CHECK(repeats==2);
      CHECK(s.observe(blind).empty());
      auto b=s.observe(won);CHECK(b.size()==1&&b[0]==AreaCleared);CHECK(s.observe(won).empty());
      CHECK(s.observe(fewer).empty());CHECK(s.observe(idle).size()==1); }
    // A fight that stops without a cleared sphere (a voidout here) keeps the partner's fight news away for a while.
    { FightSync s;Fights idle{true,0,2},on{true,1,2},won{true,0,3};
      s.observe(idle,1000);s.observe(on,2000);CHECK(!s.resting(2000));
      s.observe(idle,3000);CHECK(s.resting(3000)&&s.resting(3000+FightSync::LostQuietMs-1)&&!s.resting(3000+FightSync::LostQuietMs));
      FightSync w;w.observe(idle,1000);w.observe(on,2000);w.observe(won,3000);CHECK(!w.resting(3000)); }
    // What the partner's news asks: a fight only when none runs here and the partner is near; an end only of a running one.
    { Fights idle{true,0,0},on{true,1,0},blind{};
      CHECK(FightSync::wanted(idle,FightOn,FightRange));CHECK(!FightSync::wanted(idle,FightOn,FightRange+1));CHECK(!FightSync::wanted(on,FightOn,10));
      CHECK(FightSync::wanted(on,AreaCleared,1e9));CHECK(!FightSync::wanted(idle,AreaCleared,0));
      CHECK(!FightSync::wanted(blind,FightOn,0));CHECK(!FightSync::wanted(on,GazerDead,0)); }
    // One health bar: what one catcher loses is news once; what is taken off for the partner is not sent back; a
    // catcher is never taken to zero from outside; a new fight learns first.
    { auto c=[](float p,uint32_t id=1){Catcher x;x.life=0x5000+id;x.percent=p;x.id=id;x.key=catcherKey({},0,uint8_t(id-1));return x;};
      HealthSync s;CHECK(s.observe({c(100)}).empty());CHECK(s.observe({c(100)}).empty());
      auto a=s.observe({c(80)});CHECK(a.size()==1&&a[0].key==c(0).key&&a[0].percent>19.9f&&a[0].percent<20.1f);CHECK(s.observe({c(80)}).empty());
      CHECK(s.observe({c(85)}).empty());CHECK(s.observe({c(85)}).empty());                                    // life back up is not news
      auto w=s.applied({c(85)},{c(0).key,30});CHECK(w&&*w>54.9f&&*w<55.1f);CHECK(s.observe({c(55)}).empty());
      auto h=s.observe({c(50)});CHECK(h.size()==1&&h[0].percent>4.9f&&h[0].percent<5.1f);                      // the local hit after it
      auto f=s.applied({c(50)},{c(0).key,70});CHECK(f&&*f==HealthSync::Floor);
      CHECK(!s.applied({c(HealthSync::Floor)},{c(0).key,5}));CHECK(!s.applied({c(50)},{c(0,2).key,5}));CHECK(!s.applied({c(50)},{c(0).key,-5}));
      CHECK(s.observe({c(50),c(100,2)}).empty());CHECK(s.observe({c(50),c(90,2)}).size()==1);                  // a second catcher: learn, then news
      CHECK(s.observe({}).empty());CHECK(s.observe({c(100)}).empty()); }                                       // no fight: the next one learns
    // Catchers are matched by key, not by their place in the list: the first catcher not read for one look does not
    // make the second one's life look like the first's loss, and the partner's damage lands on the catcher it names.
    { auto c=[](float p,uint32_t id){Catcher x;x.life=0x5000+id;x.percent=p;x.id=id;x.key=catcherKey({},0,uint8_t(id-1));return x;};
      HealthSync s;CHECK(s.observe({c(100,1),c(40,2)}).empty());
      CHECK(s.observe({c(40,2)}).empty());                                                                     // 1 not read: 2 keeps its own life
      auto back=s.observe({c(90,1),c(40,2)});CHECK(back.size()==1&&back[0].key==c(0,1).key);                   // 1 lost 10 meanwhile
      std::vector<Catcher> only2{c(40,2)};auto w=s.applied(only2,{c(0,1).key,30});CHECK(!w);                   // 1 is not here: nothing
      auto v=s.applied({c(90,1),c(40,2)},{c(0,2).key,10});CHECK(v&&*v>29.9f&&*v<30.1f);
      CHECK(indexOf({c(90,1),c(40,2)},c(0,2).key)==size_t(1)&&!indexOf({c(90,1)},c(0,2).key)); }
    // The key: the territory's UUID and the type, the same in every game whatever the record's id; a second catcher of one
    // territory and type counts up; below 2^52.
    { std::array<uint8_t,16> t{};t[0]=0xe9;t[15]=0x86;std::array<uint8_t,16> u=t;u[15]^=1;
      CHECK(catcherKey(t,0,0)!=catcherKey(u,0,0)&&catcherKey(t,0,0)!=catcherKey(t,1,0)&&catcherKey(t,0,1)==(catcherKey(t,0,0)|1));
      CHECK(catcherKey(t,4,255)<(uint64_t(1)<<52)); }
    readCatchersKeys();
    // Fixed places: a catcher keeps its place while another is not read; a new one goes after them; forget() starts over.
    { auto c=[](float p,uint32_t id){Catcher x;x.life=0x5000+id;x.percent=p;x.id=id;return x;};
      Slots s;auto a=s.place({c(100,7),c(80,9)});CHECK(a.size()==2&&a[0].id==7&&a[1].id==9);
      auto b=s.place({c(70,9)});CHECK(b.size()==2&&b[0].id==7&&!b[0].life&&b[0].percent==100&&b[1].id==9&&b[1].life&&b[1].percent==70);
      auto d=s.place({c(60,9),c(50,3),c(90,7)});CHECK(d.size()==3&&d[0].id==7&&d[0].percent==90&&d[1].id==9&&d[2].id==3);
      s.forget();auto e=s.place({c(60,9)});CHECK(e.size()==1&&e[0].id==9); }
    if(failures){std::fprintf(stderr,"bt oracle: %d failures\n",failures);return 1;}
    std::puts("bts ok");return 0;
}
