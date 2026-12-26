#include "xboxpins_test.h"
#include "bts.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include "../common/test_support.h"
using namespace mod::bts;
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
    // A gazer's defeat cause travels as a code the server keeps (0..1000) and comes back as the same cause; unknown ones are 1
    // and come back as 0 (the receiving game's own cause is left alone).
    { CHECK(causeCode(CauseHematic)==2&&causeOf(2)==CauseHematic);
      for(uint32_t c:{CauseHematic,0x74fb05eeu,0x1322187u,0x5414860du}){CHECK(causeCode(c)>=2&&causeCode(c)<=1000&&causeOf(causeCode(c))==c);}
      CHECK(causeCode(0)==1&&causeCode(0x12345678)==1&&causeOf(1)==0&&causeOf(0)==0&&causeOf(999)==0&&causeOf(-3)==0); }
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
    // A hurt gazer's life shared (GazerHp): three games, no authority. Ann hurts a gazer 300 -> 240: Bob and Cid, who have the same gazer, hear
    // it through the server and lower theirs to the same share; Ann does not hear herself, nobody is raised, nobody goes to 0.
    { auto at=[](float life){return std::vector<Gazer>{gazer(1,life)};};
      GazerHp ann,bob,cid;uint64_t t=1000;
      // everyone learns the gazer at full life
      ann.observe(at(300),t,true);bob.observe(at(300),t,true);cid.observe(at(300),t,true);
      // a drop below 2 % of the most seen (6) is no news; one of 6 or more is said, as permille of the most seen
      t+=200;CHECK(ann.observe(at(296),t,true).empty());
      t+=200;auto say=ann.observe(at(240),t,true);CHECK(say.size()==1&&say[0].key==key(gazer(1,0).uuid)&&say[0].permille==800);
      // not again within the gap, whatever the drop; after it, the next drop
      t+=100;CHECK(ann.observe(at(200),t,true).empty());
      t+=500;say=ann.observe(at(200),t,true);CHECK(say.size()==1&&say[0].permille==667);
      // the others hear it: lowered to the same share, and only the gazer that is there; Ann's own say does not come back to her
      for(auto* g:{&bob,&cid})g->heard(say[0].key,say[0].permille,t);
      auto w=bob.apply(at(300),t);CHECK(w.size()==1&&w[0].address==gazer(1,0).address&&w[0].life>199.9f&&w[0].life<200.2f&&w[0].was==300);
      CHECK(bob.apply(at(300),t).empty());                                                          // heard once, written once
      CHECK(bob.observe(at(w[0].life),t+600,true).empty());                                          // its own write is not said back
      // never raised: Cid's copy is already lower (it was hurt here by its own player)
      auto low=cid.apply(at(150),t);CHECK(low.empty());
      cid.heard(say[0].key,say[0].permille,t);CHECK(cid.apply(at(199.5f),t).empty());               // within the least (0.5 % of full): left alone
      // never to 0, whatever is said: a death is the destroy event's
      GazerHp d;d.observe(at(300),t,true);d.heard(key(gazer(1,0).uuid),1,t);auto z=d.apply(at(300),t);CHECK(z.size()==1&&z[0].life>0.29f&&z[0].life<0.31f);
      GazerHp e;e.observe(at(300),t,true);e.heard(key(gazer(1,0).uuid),500,t);CHECK(e.apply(at(0),t).empty()&&e.pending()==0);   // it died meanwhile
      // out-of-range says are not kept
      GazerHp f;f.observe(at(300),t,true);f.heard(5,0,t);f.heard(5,1001,t);f.heard(0,500,t);CHECK(f.pending()==0);
      // a say for a gazer not streamed in here is held, then applied when it appears, and given up after HpHoldMs
      GazerHp g;g.observe({},t,true);g.heard(key(gazer(1,0).uuid),600,t);CHECK(g.apply({},t+1000).empty()&&g.pending()==1);
      g.observe(at(300),t+2000,true);auto late=g.apply(at(300),t+3000);CHECK(late.size()==1&&late[0].life>179.9f&&late[0].life<180.1f);
      GazerHp h;h.heard(key(gazer(1,0).uuid),600,t);h.apply({},t+HpHoldMs+1);CHECK(h.pending()==0);
      // the lowest of what was heard counts
      GazerHp m;m.observe(at(300),t,true);m.heard(key(gazer(1,0).uuid),700,t);m.heard(key(gazer(1,0).uuid),900,t);CHECK(m.apply(at(300),t)[0].life<210.1f); }
    // Two hurt it at the same moment: each says what he took himself, also when the other's life was written over his blow before he said it.
    { auto at=[](float life){return std::vector<Gazer>{gazer(1,life)};};const uint64_t k=key(gazer(1,0).uuid);
      GazerHp a,b;uint64_t t=1000;a.observe(at(300),t,true);b.observe(at(300),t,true);
      auto s=a.observe(at(210),t+=1000,true);CHECK(s.size()==1&&s[0].permille==700&&s[0].dealt==300);
      b.heard(k,700,t);auto w=b.apply(at(240),t);CHECK(w.size()==1&&w[0].life>209&&w[0].life<211);        // b took 60 and had not said it
      s=b.observe(at(210),t+=1000,true);CHECK(s.size()==1&&s[0].permille==700&&s[0].dealt==200);          // ... and does now
      for(auto* g:{&a,&b}){g->heard(k,500,t);w=g->apply(at(210),t);CHECK(w.size()==1&&w[0].life>149&&w[0].life<151);}   // the server: 1000-300-200
      CHECK(a.observe(at(150),t+=1000,true).empty()&&b.observe(at(150),t,true).empty());
      // What was written here is never his; more of his own adds to what he took; it is kept while the gazer is out of sight, and ends with it.
      s=a.observe(at(120),t+=1000,true);CHECK(s.size()==1&&s[0].dealt==400);a.observe({},t+=1000,true);a.observe(at(300),t+=1000,true);s=a.observe(at(270),t+=1000,true);CHECK(s.size()==1&&s[0].dealt==500);
      a.observe(at(0),t+=1000,true);a.observe(at(300),t+=1000,true);s=a.observe(at(270),t+=1000,true);CHECK(s.size()==1&&s[0].dealt==100);
      GazerHp p;auto mute=[](uint64_t){return true;};p.observe(at(300),t,true,{},mute);p.heard(k,500,t);p.apply(at(200),t,{},mute);CHECK(p.observe(at(150),t+=1000,true).empty()); }   // the authority has his blow already
    // The game's list is read before a life is written into it: the next looks still show the old one. That is no recovery, and what shows then no blow of his.
    { auto at=[](float life){return std::vector<Gazer>{gazer(1,life)};};const uint64_t k=key(gazer(1,0).uuid);
      GazerHp b;uint64_t t=1000;b.observe(at(300),t,true);b.heard(k,700,t);CHECK(b.apply(at(300),t).size()==1);
      CHECK(b.observe(at(300),t+=100,true).empty()&&b.observe(at(300),t+=100,true).empty()&&b.observe(at(210),t+=600,true).empty()&&b.observe(at(210),t+=600,true).empty());
      auto s=b.observe(at(180),t+=600,true);CHECK(s.size()==1&&s[0].permille==600&&s[0].dealt==100);          // his own after it: 30 of 300
      GazerHp c;c.observe(at(300),t,true);c.heard(k,700,t);c.apply(at(300),t);c.observe(at(300),t+=100,true);s=c.observe(at(180),t+=600,true);CHECK(s.size()==1&&s[0].dealt==100);   // and one that landed with it
      GazerHp d;d.observe(at(300),t,true);d.heard(k,700,t);d.apply(at(300),t);d.observe(at(300),t+=HpSettleMs+100,true);s=d.observe(at(270),t+=600,true);CHECK(s.size()==1&&s[0].dealt==100); }   // it never took: the old life counts again
    // Two games, their lists one look old, and the server's sum between them: a blow of 300 and one of 200 leave 500, and nothing runs on by itself.
    { const uint64_t k=key(gazer(1,0).uuid);GazerHp hp[2];float life[2]={300,300},list[2]={300,300};int64_t dealt[2]={0,0};uint64_t t=1000;int says=0;
      for(int round=0;round<60;++round){t+=250;if(round==4)life[0]-=90;if(round==9)life[1]-=60;
          for(int i=0;i<2;++i){const std::vector<Gazer> g{gazer(1,list[i])};
              for(auto& w:hp[i].apply(g,t))life[i]=w.life;
              for(auto& s:hp[i].observe(g,t,true)){++says;dealt[i]=s.dealt;const auto left=uint16_t(std::max<int64_t>(1,std::min<int64_t>(s.permille,1000-dealt[0]-dealt[1])));hp[1-i].heard(k,left,t);if(left<s.permille)hp[i].heard(k,left,t);}
              list[i]=life[i];}}
      CHECK(dealt[0]==300&&dealt[1]==200);CHECK(life[0]>149.5f&&life[0]<150.5f&&life[1]>149.5f&&life[1]<150.5f&&says<20); }
    // Said only while another player is near; the baseline still follows, so the player who arrives hears the gazer's life; and again while it stays hurt.
    { auto at=[](float life){return std::vector<Gazer>{gazer(1,life)};};
      GazerHp a;uint64_t t=0;a.observe(at(300),t,false);
      t+=1000;CHECK(a.observe(at(200),t,false).empty());                                            // hurt with nobody near: nothing said
      t+=1000;auto s=a.observe(at(200),t,true);CHECK(s.size()==1&&s[0].permille==667);              // someone arrives: told at once
      t+=1000;CHECK(a.observe(at(200),t,true).empty());                                              // not again at once
      t+=HpRefreshMs;s=a.observe(at(200),t,true);CHECK(s.size()==1&&s[0].permille==667);             // refreshed while hurt (a late arrival hears it)
      GazerHp full;full.observe(at(300),0,true);CHECK(full.observe(at(300),HpRefreshMs*3,true).empty());   // an unhurt gazer says nothing
      // its own recovery moves the baseline up, and a hurt below full is judged from there
      GazerHp r;r.observe(at(300),0,true);r.observe(at(200),1000,true);r.observe(at(260),2000,true);CHECK(r.observe(at(255),3000,true).empty()&&r.observe(at(240),4000,true).size()==1); }
    // Not shared: a gazer the game made for the moment, one with no identity, two with one key, a dead one, and one the authority scheme follows (its hit path counts the blow).
    { GazerHp a;auto dyn=gazer(1,300,1u<<20);auto two=std::vector<Gazer>{gazer(2,300),gazer(2,300)};uint64_t t=0;
      auto drop=[&](std::vector<Gazer> v,float life){for(auto& x:v)x.life=life;return v;};
      a.observe({dyn},t,true);CHECK(a.observe(drop({dyn},100),t+1000,true).empty());
      GazerHp a2;a2.observe(two,t,true);CHECK(a2.observe(drop(two,100),t+1000,true).empty());
      {   // a copy the authority runs (muted) says nothing but learns, so the owner's share still lowers it; the owner's game takes what others took before it ran the gazer, and goes on from there
       GazerHp p;uint64_t u=5000;auto mute=[](uint64_t){return true;};
       p.observe({gazer(4,300)},u,true,{},mute);CHECK(p.observe({gazer(4,200)},u+1000,true,{},mute).empty()&&p.fullOf(key(gazer(4,0).uuid))>299.f);
       p.heard(key(gazer(4,0).uuid),800,u+2000);auto w=p.apply({gazer(4,200)},u+2000);CHECK(w.empty());   // already lower than the share: not raised
       p.heard(key(gazer(4,0).uuid),300,u+2100);w=p.apply({gazer(4,200)},u+2100);CHECK(w.size()==1&&w[0].life>89.f&&w[0].life<91.f);   // lower than this copy: lowered
       GazerHp q;q.observe({gazer(4,300)},u,true,{},mute);q.heard(key(gazer(4,0).uuid),500,u+10);w=q.apply({gazer(4,300)},u+10);CHECK(w.size()==1&&w[0].life>149.f&&w[0].life<151.f);
       GazerHp o;o.observe({gazer(4,300)},u,true);o.heard(key(gazer(4,0).uuid),500,u+10);CHECK(o.apply({gazer(4,300)},u+10,[](uint64_t){return true;}).empty());
       {GazerHp r;const uint64_t k=key(gazer(4,0).uuid);r.observe({gazer(4,300)},u,true);auto s=r.observe({gazer(4,210)},u+1000,true);CHECK(s.size()==1&&s[0].permille==700&&s[0].dealt==300);
        r.heard(k,120,u+1100);auto x=r.apply({gazer(4,210)},u+1100);CHECK(x.size()==1&&x[0].life>35.f&&x[0].life<37.f);   // the server's sum of all, his own in it
        s=r.observe({gazer(4,36)},u+9000,true);CHECK(s.size()==1&&s[0].permille==120&&s[0].dealt==300);}                        // and none of it is said as his
       GazerHp n;n.observe({gazer(4,300)},u,true);auto said=n.observe({gazer(4,150)},u+1000,true,{},[](uint64_t){return false;});CHECK(said.size()==1);   // not muted: said
      }
      GazerHp b;auto skip=[](uint64_t){return true;};b.observe({gazer(3,300)},t,true,skip);CHECK(b.observe({gazer(3,100)},t+1000,true,skip).empty());
      b.heard(key(gazer(3,0).uuid),500,t);CHECK(b.apply({gazer(3,300)},t,skip).empty()&&b.pending()==0);
      GazerHp c;c.observe({gazer(4,300)},t,true);CHECK(c.observe({gazer(4,0)},t+1000,true).empty()); }
    readCatchersKeys();
    // The bring's pins and the catcher command on the Xbox build: its own bytes pass there, the pinned bytes do not (the fight
    // start and the command were compiled otherwise), and the pinned build still reads the pinned bytes.
    { CHECK(bringTable().size()==4&&mod::xboxpins::withXbox(bringTable())==1&&mod::xboxpins::problems(bringTable()).empty());
      const mod::codepins::Table cmd={commandPin()};CHECK(mod::xboxpins::withXbox(cmd)==1&&mod::xboxpins::problems(cmd).empty());
      auto x=std::make_unique<mod::fakexbox::Image>();x->put(bringTable());CHECK(bringPins(x->sampler).empty());
      auto old=std::make_unique<mod::fakexbox::Image>();for(auto p:bringTable()){p.builds.clear();old->put(p);}CHECK(!bringPins(old->sampler).empty());
      x->put(commandPin());CHECK(mod::codepins::differs(x->sampler,commandPin()).empty());
      auto oc=std::make_unique<mod::fakexbox::Image>();auto q=commandPin();q.builds.clear();oc->put(q);CHECK(!mod::codepins::differs(oc->sampler,commandPin()).empty()); }
    // Fixed places: a catcher keeps its place while another is not read; a new one goes after them; forget() starts over.
    { auto c=[](float p,uint32_t id){Catcher x;x.life=0x5000+id;x.percent=p;x.id=id;return x;};
      Slots s;auto a=s.place({c(100,7),c(80,9)});CHECK(a.size()==2&&a[0].id==7&&a[1].id==9);
      auto b=s.place({c(70,9)});CHECK(b.size()==2&&b[0].id==7&&!b[0].life&&b[0].percent==100&&b[1].id==9&&b[1].life&&b[1].percent==70);
      auto d=s.place({c(60,9),c(50,3),c(90,7)});CHECK(d.size()==3&&d[0].id==7&&d[0].percent==90&&d[1].id==9&&d[2].id==3);
      s.forget();auto e=s.place({c(60,9)});CHECK(e.size()==1&&e[0].id==9); }
    if(failures){std::fprintf(stderr,"bt oracle: %d failures\n",failures);return 1;}
    std::puts("bts ok");return 0;
}
