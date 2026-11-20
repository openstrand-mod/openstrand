// Materials and repairs on shared structures (groupsupply.h), without a game: what is said, what the others' totals give
// here (never counted twice, never past the top level, nothing at the top), repairs applied once (the ledger, across a
// restart), the builder's credits, and the object fields read from memory.
#include "groupsupply.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
using namespace mod::groupsupply;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"groupsupply oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static Set set(int32_t a=0,int32_t b=0,int32_t c=0,int32_t d=0,int32_t e=0,int32_t f=0){return Set{a,b,c,d,e,f};}
static Structure structure(int64_t key,uint8_t owner,uint32_t level=1,uint32_t top=3){Structure s;s.key=key;s.owner=owner;s.level=level;s.top=top;s.object=0x1000+uint64_t(key);s.type=15;return s;}
struct Memory {
    std::map<uint64_t,std::vector<unsigned char>> blocks;
    unsigned char* at(uint64_t a,size_t n){for(auto& b:blocks)if(a>=b.first&&a+n<=b.first+b.second.size())return b.second.data()+(a-b.first);return nullptr;}
    void block(uint64_t a,size_t n){blocks[a].assign(n,0);}
    template<class T> void put(uint64_t a,T v){std::memcpy(at(a,sizeof v),&v,sizeof v);}
    bool read(uint64_t a,void* p,size_t n){auto q=at(a,n);if(!q)return false;std::memcpy(p,q,n);return true;}
};
int main(){
    // What a porter says he put in: his own counts; for his own structure the contributors list (his save's) too.
    {Structure own=structure(1,1),net=structure(2,2);own.own=set(100);own.listed=set(0,0,300);net.own=set(50);net.listed=set(400);net.repair=set(0,10);
     CHECK(mine(own).materials==set(100,0,300)&&mine(net).materials==set(50)&&mine(net).repairs==set(0,10));}
    // Saying: nothing before the load has settled; then what changed, once; not pavers, unbuilt or empty structures.
    {Supply s;Structure a=structure(1,1),b=structure(2,2),road=structure(3,0),pending=structure(4,1),none=structure(5,2);
     a.own=set(100);b.repair=set(0,0,20);road.own=set(9);road.type=PaverType;pending.own=set(7);pending.built=false;
     std::vector<Structure> all{a,b,road,pending,none};
     CHECK(s.say(all).empty());s.ready(true);
     auto said=s.say(all);CHECK(said.size()==2&&said[0].key==1&&said[0].totals.materials==set(100)&&said[1].key==2&&said[1].totals.repairs==set(0,0,20));
     CHECK(s.say(all).empty());                                     // the same numbers: not said again
     all[0].own=set(150);said=s.say(all);CHECK(said.size()==1&&said[0].totals.materials==set(150));
     std::vector<Structure> many;for(int64_t k=1;k<=40;++k){auto x=structure(100+k,1);x.own=set(1);many.push_back(x);}
     CHECK(s.say(many).size()==SayPerLook&&s.say(many).size()==SayPerLook&&s.say(many).size()==40-2*SayPerLook&&s.say(many).empty());}
    // Hearing: per player, summed; a full answer replaces what was heard.
    {Supply s;s.answer(true);s.heard(7,1,{set(100),set()});s.heard(7,2,{set(50,10),set(0,4)});s.heard(7,1,{set(120),set()});s.heard(8,1,{set(1),set()});
     CHECK(s.others(7).materials==set(170,10)&&s.others(7).repairs==set(0,4)&&s.others(8).materials==set(1)&&s.parties()==3);
     s.heard(7,0,{set(999),set()});s.heard(0,3,{set(999),set()});s.heard(7,4,{set(-5),set()});CHECK(s.others(7).materials==set(170,10));   // no party, no key, nonsense
     s.answer(true);s.heard(7,2,{set(50,10),set(0,4)});CHECK(s.others(7).materials==set(50,10)&&s.others(8).materials==set());}
    // Materials: what the others put in, less what this game counts from others (list + net); never past the top level.
    {Supply s;Ledger l;s.answer(true);s.heard(7,1,{set(600,0,200),set()});s.heard(7,2,{set(100),set()});
     Structure x=structure(7,2);x.listed=set(300);                    // the builder's upload brought 300 of the first material
     Set room=set(1000,1000,150);auto left=[&](uint64_t){return std::optional<Set>(room);};
     auto p=s.plan({x},left,l);CHECK(p.gives.size()==1&&p.gives[0].object==x.object&&p.gives[0].set==set(400,0,150));
     x.net=p.gives[0].set;room=set(600,1000,0);                       // given: the game counts it as others'
     CHECK(s.plan({x},left,l).gives.empty());                        // the same answer again: nothing twice
     s.heard(7,2,{set(160),set()});p=s.plan({x},left,l);CHECK(p.gives.size()==1&&p.gives[0].set==set(60));
     // A level event's raise gave more than the others' totals here: nothing more.
     Structure y=structure(8,2);y.net=set(5000,5000,5000);s.heard(8,1,{set(900,900,900),set()});CHECK(s.plan({y},left,l).gives.empty());
     // His own structure: its contributors list came with his save (strangers), so the others' totals are not cut by it.
     Structure mineOld=structure(11,1);mineOld.listed=set(300);s.heard(11,1,{set(100),set()});
     p=s.plan({mineOld},left,l);CHECK(p.gives.size()==1&&p.gives[0].set==set(100));
     // At its top level the game takes no materials: nothing given (and room not asked).
     Structure z=structure(9,2,3,3);s.heard(9,1,{set(10),set()});bool asked=false;
     CHECK(s.plan({z},[&](uint64_t){asked=true;return std::optional<Set>(set(99));},l).gives.empty()&&!asked);
     // Room unreadable: nothing given. A paver: nothing (roads paved together give those).
     Structure w=structure(10,2);s.heard(10,1,{set(10),set()});CHECK(s.plan({w},[](uint64_t){return std::optional<Set>();},l).gives.empty());
     w.type=PaverType;CHECK(s.plan({w},left,l).gives.empty());}
    // Repairs: the others' counts not applied before, once; the ledger survives a restart as text.
    {Supply s;Ledger l;s.answer(true);s.heard(7,1,{set(),set(0,30)});s.heard(7,2,{set(),set(0,0,5)});
     Structure x=structure(7,1,3,3);auto left=[](uint64_t){return std::optional<Set>(set());};
     auto p=s.plan({x},left,l);CHECK(p.repairs.size()==1&&p.repairs[0].counts==set(0,30,5)&&p.repairs[0].object==x.object);
     CHECK(s.plan({x},left,l).repairs.empty());                       // read again (or the save reloaded): not twice
     s.heard(7,1,{set(),set(0,45)});p=s.plan({x},left,l);CHECK(p.repairs.size()==1&&p.repairs[0].counts==set(0,15));
     Ledger again=Ledger::load(l.dump());Supply restarted;restarted.answer(true);restarted.heard(7,1,{set(),set(0,45)});restarted.heard(7,2,{set(),set(0,0,5)});
     CHECK(restarted.plan({x},left,again).repairs.empty()&&again.applied(7)==set(0,45,5)&&again.applied(99)==set());
     CHECK(Ledger::load("5 1 2 3\n6 1 1 1 1 1 -1\nx 1 1 1 1 1 1\n").empty());}   // short, negative, junk: nothing
    // Credits: an increase after the first answer, on this porter's own structure; not the first answer, not another's.
    {Supply s;Ledger l;auto left=[](uint64_t){return std::optional<Set>(set(1000,1000,1000,1000,1000,1000));};
     Structure mineOne=structure(7,1),theirs=structure(8,2);
     s.answer(true);s.heard(7,1,{set(100),set()});s.heard(8,1,{set(100),set()});CHECK(s.plan({mineOne,theirs},left,l).credits.empty());
     s.answer(false);s.heard(7,1,{set(150),set()});s.heard(8,1,{set(150),set()});s.heard(7,2,{set(),set(0,3)});
     auto p=s.plan({mineOne,theirs},left,l);CHECK(p.credits.size()==1&&p.credits[0].key==7&&p.credits[0].materials&&p.credits[0].repairs);
     CHECK(s.plan({mineOne,theirs},left,l).credits.empty());
     s.answer(true);s.heard(7,1,{set(150),set()});s.heard(7,2,{set(),set(0,3)});CHECK(s.plan({mineOne},left,l).credits.empty());}   // a full read again: old news
    // The object fields: own, the contributors list, net, repairs, level, top, durability; nonsense refused.
    {Memory m;const uint64_t o=0x10000000,config=0x11000000,list=0x12000000;m.block(o,0x500);m.block(config,0x200);m.block(list,0x38*2);
     m.put(o+0x34,uint8_t(15));m.put(o+LevelAt,uint32_t(2));m.put(o+ConfigAt,config);m.put(config+TopAt,uint32_t(3));m.put(o+DurabilityAt,250.f);
     for(int k=0;k<Kinds;++k){m.put(o+OwnAt+4*k,int32_t(k+1));m.put(o+NetAt+4*k,int32_t(10*k));m.put(o+RepairAt+4*k,int32_t(100+k));m.put(list+ListMats+4*k,int32_t(5));m.put(list+ListStride+ListMats+4*k,int32_t(7));}
     m.put(o+ListCountAt,int32_t(2));m.put(o+ListAt,list);
     mod::discovery::Sampler s{[&](uint64_t a,void* p,size_t n){return m.read(a,p,n);},0x140000000};Structure x;
     CHECK(fields(s,o,x)&&x.own==set(1,2,3,4,5,6)&&x.listed==set(12,12,12,12,12,12)&&x.net==set(0,10,20,30,40,50)&&x.repair==set(100,101,102,103,104,105)
           &&x.level==2&&x.top==3&&x.durability==250.f&&x.type==15&&x.object==o);
     m.put(o+ListCountAt,int32_t(100000));CHECK(!fields(s,o,x));
     m.put(o+ListCountAt,int32_t(0));m.put(o+NetAt,int32_t(-4));CHECK(!fields(s,o,x));
     CHECK(!fields(s,0x99999999,x));}
    // The fake world's structures behave as the plan expects.
    {Sandbox b;b.add(7,2,1,3,set(300,300,300),400);auto a=b.api();const auto* t=b.find(7);
     a.give(t->s.object,set(200,200,200));CHECK(b.find(7)->s.net==set(200,200,200)&&a.supplied(t->s.object));a.levelUp(t->s.object);CHECK(b.find(7)->s.level==2&&b.levelUps==1);
     CHECK(a.repair(t->s.object,set(0,0,100))==200.f&&b.find(7)->s.durability==600.f);
     CHECK(b.deliver(7,set(100,100,100))&&b.find(7)->s.level==3&&b.find(7)->s.own==set(100,100,100));}
    // A level-up the game is still building (it takes about 50 s): a second give at that level queues nothing more.
    {Supply s;Ledger l;Sandbox b;Counters n;b.slow=true;b.add(5,2,1,3,set(300,300,300),100);s.ready(true);
     mod::groupevents::Answer a;a.read=true;a.full=true;mod::groupevents::Event e;e.kind="supply";e.key=5;e.party=9;e.data={200,200,200,0,0,0,0,0,0,0,0,0};a.events.push_back(e);
     take(s,{a},n);auto st=step(s,l,b.read(),b.api(),n);CHECK(n.given==1&&b.levelUps==1&&st.notes.size()==1);
     a.full=false;a.events[0].data[0]=250;take(s,{a},n);step(s,l,b.read(),b.api(),n);CHECK(n.given==2&&b.levelUps==1&&b.find(5)->s.net==set(250,200,200));}
    // Two games through a server (one entry per structure and player, never one's own back): Ann's generator (hers) and
    // its copy in Bob's game, each look as mod.cpp takes it (take, then step).
    {struct Game { Supply s;Ledger l;Sandbox b;Counters n;int64_t party;std::vector<std::u16string> lines; };
     std::map<std::pair<int64_t,int64_t>,std::vector<double>> server;
     Game ann,bob;ann.party=11;bob.party=22;
     const int64_t K=4242;ann.b.add(K,1,1,3,set(300,300,300),100);bob.b.add(K,2,1,3,set(300,300,300),100);
     auto look=[&](Game& g,bool full){
         mod::groupevents::Answer a;a.read=true;a.full=full;
         for(auto& [k,d]:server)if(k.second!=g.party){mod::groupevents::Event e;e.kind="supply";e.key=k.first;e.party=k.second;e.data=d;a.events.push_back(e);}
         take(g.s,{a},g.n);g.s.ready(true);
         auto st=step(g.s,g.l,g.b.read(),g.b.api(),g.n);
         for(auto& e:st.say)server[{e.key,g.party}]=e.data;
         for(auto& x:st.lines)g.lines.push_back(x);};
     auto both=[&](bool full=false){look(ann,full);look(bob,full);look(ann,false);look(bob,false);};
     both(true);CHECK(server.empty()&&ann.n.given==0);                            // nothing put in yet
     ann.b.deliver(K,set(100,100,100));both();
     CHECK(bob.b.find(K)->s.net==set(100,100,100)&&bob.b.find(K)->s.level==1&&ann.b.find(K)->s.net==set());
     bob.b.deliver(K,set(100,100,100));CHECK(bob.b.find(K)->s.level==2);           // his menu: his and Ann's make level 2 in his game
     both();
     CHECK(ann.b.find(K)->s.net==set(100,100,100)&&ann.b.find(K)->s.level==2&&ann.b.levelUps==1&&bob.b.levelUps==0);   // hers follows, queued once
     CHECK(ann.lines.size()==1&&ann.lines[0]==u"A porter put materials into one of your structures."&&bob.lines.empty());   // the builder is told
     // The same answers again, in full (a server that started again): nothing given twice, nobody told again.
     const auto annNet=ann.b.find(K)->s.net,bobNet=bob.b.find(K)->s.net;both(true);both();
     CHECK(ann.b.find(K)->s.net==annNet&&bob.b.find(K)->s.net==bobNet&&ann.lines.size()==1&&ann.b.levelUps==1);
     // Repairs: Bob repairs his worn copy; Ann's worn generator gets the same durability, once, across her restart.
     ann.b.wear(K,100);bob.b.wear(K,100);bob.b.repairHere(K,set(0,0,50));CHECK(bob.b.find(K)->s.durability==200.f);
     both();CHECK(ann.b.find(K)->s.durability==200.f&&ann.lines.size()==2&&ann.lines[1]==u"A porter repaired one of your structures.");
     Game again;again.party=11;again.b.add(K,1,2,3,set(300,300,300),150);again.b.deliver(K,set(100,100,100));again.l=Ledger::load(ann.l.dump());
     look(again,true);look(again,false);CHECK(again.b.find(K)->s.durability==150.f);   // her restarted game: not repaired twice
     CHECK(bob.b.find(K)->s.durability==200.f&&bob.n.repaired==0);}             // his own repair is not applied to him again
    if(failures){std::fprintf(stderr,"%u groupsupply oracle failures\n",failures);return 1;}
    std::puts("groupsupply oracles passed");return 0;
}
