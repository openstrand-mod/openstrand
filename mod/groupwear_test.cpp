// Timefall wear kept in step (groupwear.h), without a game: what is said (near, settled, changed or due again), what is
// followed (another player's structure, beyond the threshold, within its most and above the floor, once per hearing,
// not a lower value just after a repair here), and two games through a server that hands the builder's durability.
#include "groupwear.h"
#include <cmath>
#include <cstdio>
#include <map>
#include <vector>
using namespace mod::groupwear;
using mod::groupsupply::Structure;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"groupwear oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static Structure structure(int64_t key,uint8_t owner,float durability,double x=0){Structure s;s.key=key;s.owner=owner;s.durability=durability;s.object=0x1000+uint64_t(key);s.type=15;s.position={x,0,0};return s;}
struct Fake {
    std::map<uint64_t,float> most,durability;std::vector<std::pair<uint64_t,float>> writes;
    Api api(){Api a;a.most=[this](uint64_t o)->std::optional<float>{auto it=most.find(o);return it==most.end()?std::nullopt:std::optional<float>(it->second);};
        a.set=[this](uint64_t o,float d){writes.push_back({o,d});durability[o]=d;return true;};return a;}
};
static mod::groupevents::Answer answer(int64_t key,double durability,bool full=false){
    mod::groupevents::Answer a;a.read=true;a.full=full;mod::groupevents::Event e;e.kind="wear";e.key=key;e.party=9;e.data={durability,1};a.events.push_back(e);return a;}
int main(){
    CHECK(threshold(1000)==20&&threshold(10)==Least);
    const std::array<double,3> here{0,0,0};
    // Saying: nothing before the load settles or without a porter; then the structures near, with whether he built it.
    {Wear w(20000);Fake f;Counters n;std::vector<Structure> all{structure(1,1,800),structure(2,2,500,100),structure(3,2,500,NearMetres+50),structure(4,2,500,10)};
     all[3].type=mod::groupsupply::PaverType;for(auto& s:all)f.most[s.object]=1000;
     CHECK(w.step(all,&here,false,f.api(),1000,n).say.empty()&&w.step(all,nullptr,true,f.api(),1000,n).say.empty());
     auto st=w.step(all,&here,true,f.api(),1000,n);
     CHECK(st.say.size()==2&&st.say[0].key==1&&st.say[0].data==(std::vector<double>{800,1})&&st.say[1].key==2&&st.say[1].data==(std::vector<double>{500,0}));
     CHECK(w.step(all,&here,true,f.api(),2000,n).say.empty());                     // the same: not again
     all[1].durability=490;CHECK(w.step(all,&here,true,f.api(),3000,n).say.empty());   // less than the threshold (20)
     all[1].durability=470;st=w.step(all,&here,true,f.api(),4000,n);CHECK(st.say.size()==1&&st.say[0].key==2);
     st=w.step(all,&here,true,f.api(),21000,n);CHECK(st.say.size()==1&&st.say[0].key==1);   // due again: the server forgets a quiet game
     f.most.erase(all[0].object);CHECK(w.step(all,&here,true,f.api(),60000,n).say.size()==1);   // one that does not wear: not said
     std::vector<Structure> many;for(int64_t k=1;k<=40;++k){many.push_back(structure(100+k,2,500));f.most[many.back().object]=1000;}
     Wear m;CHECK(m.step(many,&here,true,f.api(),1,n).say.size()==SayPerLook&&m.step(many,&here,true,f.api(),2,n).say.size()==SayPerLook);}
    // Following: another player's structure near, beyond the threshold, once per hearing.
    {Wear w;Fake f;Counters n;std::vector<Structure> all{structure(7,2,1000)};f.most[all[0].object]=1000;
     w.take({answer(7,600)},1000,n);auto st=w.step(all,&here,true,f.api(),1000,n);
     CHECK(f.writes.size()==1&&f.writes[0].second==600&&n.set==1&&st.notes.size()==1);
     all[0].durability=590;w.step(all,&here,true,f.api(),2000,n);CHECK(f.writes.size()==1);   // heard once, followed once
     w.take({answer(7,600)},3000,n);w.step(all,&here,true,f.api(),3000,n);CHECK(f.writes.size()==1);   // within the threshold
     w.take({answer(7,5000)},4000,n);w.step(all,&here,true,f.api(),4000,n);CHECK(f.writes.size()==2&&f.writes[1].second==1000);   // never past its most
     all[0].durability=1000;w.take({answer(7,0)},5000,n);w.step(all,&here,true,f.api(),5000,n);CHECK(f.writes.size()==3&&f.writes[2].second==Floor);   // never below the floor
     // Too old when the game can look again: dropped.
     all[0].durability=Floor;w.take({answer(7,400)},6000,n);w.step(all,&here,true,f.api(),6000+HeardMs+1,n);CHECK(f.writes.size()==3);
     // Not settled, or far: not followed.
     w.take({answer(7,400)},70000,n);w.step(all,&here,false,f.api(),70000,n);CHECK(f.writes.size()==3);
     std::array<double,3> far{NearMetres+1,0,0};w.take({answer(7,400)},71000,n);w.step(all,&far,true,f.api(),71000,n);CHECK(f.writes.size()==3);}
    // His own structure: the others follow his, he follows nobody.
    {Wear w;Fake f;Counters n;std::vector<Structure> all{structure(7,1,1000)};f.most[all[0].object]=1000;
     w.take({answer(7,600)},1000,n);w.step(all,&here,true,f.api(),1000,n);CHECK(f.writes.empty());}
    // Repaired here lately: a lower durability heard is not followed for GraceMs; a higher one is.
    {Wear w;Fake f;Counters n;std::vector<Structure> all{structure(7,2,500)};f.most[all[0].object]=1000;
     w.step(all,&here,true,f.api(),1000,n);all[0].durability=800;w.step(all,&here,true,f.api(),2000,n);   // a repair
     w.take({answer(7,500)},3000,n);w.step(all,&here,true,f.api(),3000,n);CHECK(f.writes.empty()&&n.held==1);
     w.take({answer(7,900)},4000,n);w.step(all,&here,true,f.api(),4000,n);CHECK(f.writes.size()==1&&f.writes[0].second==900);
     all[0].durability=900;w.take({answer(7,500)},2000+GraceMs+1,n);w.step(all,&here,true,f.api(),2000+GraceMs+1,n);CHECK(f.writes.size()==2&&f.writes[1].second==500);}
    // A full answer drops what was heard before it.
    {Wear w;Fake f;Counters n;std::vector<Structure> all{structure(7,2,1000),structure(8,2,1000)};for(auto& s:all)f.most[s.object]=1000;
     w.take({answer(7,600),answer(8,600,true)},1000,n);w.step(all,&here,true,f.api(),1000,n);CHECK(f.writes.size()==1&&f.writes[0].first==all[1].object);}
    // Two games through a server that hands the others the builder's durability: Ann built it, Bob has a copy.
    {struct Game { Wear w{3000};Fake f;Counters n;std::vector<Structure> all; };
     Game ann,bob;ann.all={structure(42,1,1000)};bob.all={structure(42,2,1000)};
     for(auto* g:{&ann,&bob})g->f.most[g->all[0].object]=1000;
     std::map<int64_t,std::vector<double>> builder;   // the server: per structure the builder's say
     uint64_t now=0;
     auto look=[&](Game& g){
         std::vector<mod::groupevents::Answer> reads;if(&g==&bob&&builder.count(42))reads.push_back(answer(42,builder[42][0]));
         g.w.take(reads,now,g.n);
         auto st=g.w.step(g.all,&here,true,g.f.api(),now,g.n);
         for(auto& e:st.say)if(e.data[1]==1)builder[e.key]=e.data;
         auto it=g.f.durability.find(g.all[0].object);if(it!=g.f.durability.end())g.all[0].durability=it->second;};
     auto both=[&]{now+=2000;look(ann);look(bob);};
     both();both();CHECK(bob.f.writes.empty());                                 // the same: nothing to do
     ann.all[0].durability=600;both();CHECK(bob.all[0].durability==600&&bob.f.writes.size()==1);
     bob.all[0].durability=300;both();both();CHECK(bob.all[0].durability==600&&ann.all[0].durability==600&&ann.f.writes.empty());   // his copy wore faster: back to hers
     ann.all[0].durability=590;both();both();CHECK(bob.all[0].durability==600&&bob.f.writes.size()==2);}   // less than the threshold: left
    if(failures){std::fprintf(stderr,"%u groupwear oracle failures\n",failures);return 1;}
    std::puts("groupwear oracles passed");return 0;
}
