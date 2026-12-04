// worldgen.h against fake memory: the generator manager, its slots and history nodes, and the marking of cargo records.
#include "worldgen.h"
#include <cstdio>
#include <cstring>
using namespace mod::worldgen;
static constexpr size_t MaxLines=Watch::MaxLines;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"worldgen oracle line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)
struct Memory {
    static constexpr uint64_t Base=0x100000,GenManager=Base+0x10,Slots=Base+0x1000,Nodes=Base+0x4000;
    std::vector<uint8_t> bytes=std::vector<uint8_t>(0x30000);
    static uint64_t off(uint64_t a){const uint64_t o=a-Base;return o>=0x7c00000&&o<0x7c20000?o-0x7c00000+0x6000:o;}
    std::vector<std::pair<uint64_t,size_t>> denied;
    mod::discovery::Sampler s{[this](uint64_t a,void* out,size_t n){
        if(a<Base)return false;
        const uint64_t o=off(a);if(o>bytes.size()||n>bytes.size()-o)return false;
        for(auto [b,size]:denied)if(a<b+size&&b<a+n)return false;
        std::memcpy(out,bytes.data()+o,n);return true;},Base};
    template<class T> void put(uint64_t a,T v){std::memcpy(bytes.data()+off(a),&v,sizeof v);}
    void wire(int slots){put(Base+GeneratorManagerRva,GenManager);put(GenManager+0x50,int32_t(slots));put(GenManager+0x58,Slots);}
    void slot(unsigned i,uint64_t head,uint32_t seed,uint32_t uid,uint16_t flags){auto a=Slots+0x20ull*i;put(a,head);put(a+8,seed);put(a+0xc,uid);put(a+0x16,flags);}
    // A history node at Nodes+0x40*i: its next pointer and the handle of the record it made.
    void node(unsigned i,uint64_t next,uint64_t handle){auto a=Nodes+0x40ull*i;put(a,next);put(a+0x20,handle);}
};
int main(){
    Memory m;m.wire(4);
    m.slot(0,0,0x11,100,0);                                   // nothing made
    m.slot(1,Memory::Nodes,0xdcaa4139,3037179189u,0x8);       // two nodes
    m.node(0,Memory::Nodes+0x40,0x2000000000989681ull);m.node(1,0,0x2000000000989682ull);
    m.slot(2,Memory::Nodes+0x80,0x22,200,0);m.node(2,0,0x77);
    std::string why;auto o=read(m.s,&why);
    CHECK(o.size()==3&&why.empty());
    CHECK(o.at(0x2000000000989681ull).uid==3037179189u&&o.at(0x2000000000989681ull).seed==0xdcaa4139u&&o.at(0x2000000000989681ull).flags==0x8);
    CHECK(o.at(0x2000000000989682ull).uid==3037179189u);      // the second node of a slot is found too
    CHECK(o.at(0x77).uid==200&&o.at(0x77).seed==0x22);
    // A loop in the list stops at MaxNodes; a page that cannot be read marks nothing and does not crash.
    m.node(1,Memory::Nodes,0x2000000000989682ull);CHECK(read(m.s).size()==3);
    Memory d;d.wire(4);d.slot(1,Memory::Nodes,1,5,0);d.node(0,0,9);d.denied={{Memory::Slots,0x80}};CHECK(read(d.s).empty());
    // No manager, a bad count, no table.
    Memory n;auto none=read(n.s,&why);CHECK(none.empty()&&why.find("manager")!=std::string::npos);
    n.wire(-5);why.clear();CHECK(read(n.s,&why).empty()&&why.find("count")!=std::string::npos);
    n.wire(3);n.put(Memory::GenManager+0x58,uint64_t(0));why.clear();CHECK(read(n.s,&why).empty()&&why.find("table")!=std::string::npos);
    // Marking: a record whose handle a node holds gets the generator and the round; an order's cargo never does.
    std::vector<mod::cargo::Record> rs(3);rs[0].slot=0x2000000000989681ull;rs[1].slot=0x2000000000989682ull;rs[1].mission=0xa;rs[2].slot=5;
    CHECK(annotate(rs,read(m.s))==1&&rs[0].generator==3037179189u&&rs[0].round==0xdcaa4139u&&!rs[1].generator&&!rs[2].generator);
    // The watch: first seen, picked up, unlinked, freed, made again (the same round, then the next).
    {Watch w;std::vector<mod::cargo::Record> r(1);r[0].slot=0x2000000000989681ull;r[0].index=8;r[0].hash=0x44;r[0].state=uint32_t(1)<<8;
     std::map<uint64_t,Origin> o{{0x2000000000989681ull,{100,7,0}}};
     auto l=w.update(r,o,true);CHECK(l.size()==1&&l[0].find("WCARGO generated record 8 handle 0x2000000000989681")==0&&l[0].find("uid 100 seed 7")!=std::string::npos&&l[0].find("[first]")!=std::string::npos);
     CHECK(w.update(r,o,true).empty());                                  // nothing changed: nothing said
     r[0].state=uint32_t(2)<<8;l=w.update(r,o,true);CHECK(l.size()==1&&l[0].find("moved: loc 1 -> 2")!=std::string::npos&&l[0].find("(still linked)")!=std::string::npos);
     l=w.update(r,{},true);CHECK(l.size()==1&&l[0].find("unlinked")!=std::string::npos);
     r.clear();CHECK(w.update(r,{},false).empty());                      // a partial read says nothing of what is missing
     l=w.update(r,{},true);CHECK(l.size()==1&&l[0].find("freed")!=std::string::npos&&w.tracked()==0);
     r.resize(1);r[0].slot=0x2000000000989690ull;r[0].index=9;r[0].state=uint32_t(1)<<8;
     l=w.update(r,{{0x2000000000989690ull,{100,7,0}}},true);CHECK(l.size()==1&&l[0].find("the same seed: the same round again")!=std::string::npos);
     r[0].slot=0x2000000000989691ull;l=w.update(r,{{0x2000000000989691ull,{100,9,0}}},true);
     CHECK(l.size()==2&&l[0].find("[new (after handle 0x2000000000989690, seed 7 before: the next round)]")!=std::string::npos&&l[1].find("freed")!=std::string::npos);
     // The seed moving while the record exists is said.
     l=w.update(r,{{0x2000000000989691ull,{100,11,0}}},true);CHECK(l.size()==1&&l[0].find("seed 9 -> 11")!=std::string::npos);
     // Order cargo is never watched, and the lines are capped.
     r[0].mission=5;r[0].slot=0x55;l=w.update(r,{{0x55,{100,1,0}}},true);for(auto& x:l)CHECK(x.find("0x55")==std::string::npos);
     Watch many;for(unsigned i=0;i<MaxLines+50u;++i){r[0].mission=0;r[0].slot=0x1000+i;r[0].index=i;many.update(r,{{0x1000+i,{200+i,1,0}}},true);}
     CHECK(many.update(r,{},true).size()<=2);}
    if(failures){std::fprintf(stderr,"worldgen: %u failures\n",failures);return 1;}
    std::puts("worldgen ok");return 0;
}
