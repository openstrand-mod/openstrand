// The chiral crystal census (crystals.h) against fake memory laid out like the game's collectible manager: which entries
// are crystals, the slot and entity checks, the radius, the order and the log lines. Nothing reads a game.
#include "crystals.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
using namespace mod::crystals;
namespace discovery=mod::discovery;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"crystals oracle line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)
static bool has(const std::string& s,const std::string& t){return s.find(t)!=std::string::npos;}

struct Memory {
    static constexpr uint64_t Base=0x140000000,Manager=0x20000000,Config=0x21000000,Entities=0x22000000;
    std::map<uint64_t,std::vector<uint8_t>> regions;
    std::vector<std::pair<uint64_t,size_t>> denied;
    discovery::Sampler s{[this](uint64_t a,void* out,size_t n){
        for(auto [b,size]:denied)if(a<b+size&&b<a+n)return false;
        for(auto& [start,bytes]:regions)
            if(a>=start&&a-start<=bytes.size()&&n<=bytes.size()-(a-start)){std::memcpy(out,bytes.data()+(a-start),n);return true;}
        return false;},Base};
    Memory(){
        regions[Base+ManagerRva-0x8]=std::vector<uint8_t>(0x20);
        regions[Manager]=std::vector<uint8_t>(0x32490);
        regions[Config]=std::vector<uint8_t>(0x240);
        regions[Entities]=std::vector<uint8_t>(0x10000);
        put(Base+ManagerRva,Manager);put(Manager,Base+ManagerVtable);put(Manager+mod::crystals::Config,Config);
        const float v[6]={1,3,4,8,10,20};
        for(int k=0;k<3;++k){put(Config+ConfigValue+ConfigValueStride*k,v[2*k]);put(Config+ConfigValue+ConfigValueStride*k+4,v[2*k+1]);}}
    uint8_t* at(uint64_t a){for(auto& [start,bytes]:regions)if(a>=start&&a<start+bytes.size())return bytes.data()+(a-start);std::abort();}
    template<class T> void put(uint64_t a,T v){std::memcpy(at(a),&v,sizeof v);}
    static uint64_t entry(unsigned i){return Manager+Entries+EntrySize*i;}
    static uint64_t slot(unsigned k){return Manager+Slots+SlotSize*k;}
    static uint64_t entity(unsigned k){return Entities+0x400*k;}
    void collectible(unsigned i,uint8_t type,double x,double y,double z,uint8_t state=StateInWorld,int16_t slotIndex=-1){
        const auto a=entry(i);put(a,Base+EntryVtable);put(a+EntryType,type);put(a+EntryState,state);put(a+EntrySlot,slotIndex);
        put(a+EntryPosition,x);put(a+EntryPosition+8,y);put(a+EntryPosition+16,z);put(a+EntryId,uint32_t(0x5000+i));put(a+EntryFlags,uint32_t(0x100001));}
    // Slot k holds entry i and the entity k with that vtable at that place.
    void realize(unsigned i,unsigned k,uint64_t vtable,double x,double y,double z){
        put(entry(i)+EntrySlot,int16_t(k));put(slot(k)+SlotEntry,entry(i));put(slot(k)+SlotEntity,entity(k)+EntityWeak);
        put(entity(k),vtable);put(entity(k)+EntityPosition,x);put(entity(k)+EntityPosition+8,y);put(entity(k)+EntityPosition+16,z);put(entity(k)+EntityState,uint32_t(1));}
    std::vector<std::string> lines;
    Log log(){return [this](const std::string& l){lines.push_back(l);};}
    std::string all(){std::string t;for(auto& l:lines)t+=l;return t;}
    const std::string* row(unsigned i){const std::string k="row=crystal i="+std::to_string(i)+" ";for(auto& l:lines)if(has(l,k))return &l;return nullptr;}
};

static void kinds(){
    CHECK(classify(0)&&classify(0)->size==0&&std::string(classify(0)->kind)=="placed");
    CHECK(classify(2)&&classify(2)->size==2);
    CHECK(classify(15)&&classify(15)->size==1&&std::string(classify(15)->kind)=="fixed");
    CHECK(classify(19)&&classify(19)->size==2&&std::string(classify(19)->kind)=="drop");
    for(uint8_t t:{3,4,7,10,11,13,20,21,22,23,255})CHECK(!classify(t));
}

static void census(){
    Memory m;
    m.collectible(0,0,100,0,0);                       // a small placed crystal, 100 m away, not realized
    m.collectible(1,18,3,4,0);                        // a middle drop, realized as a crystal entity a little off its spot
    m.realize(1,7,Memory::Base+CrystalVtable,3,4,1);
    m.collectible(2,2,10,0,0,StateGone);              // a large crystal already taken
    m.collectible(3,5,1,0,0);                         // cryptobiosis: no crystal
    m.collectible(4,1,0,20,0);                        // a slot that names another entry: not realized
    m.put(Memory::entry(4)+EntrySlot,int16_t(9));m.put(Memory::slot(9)+SlotEntry,Memory::entry(5));m.put(Memory::slot(9)+SlotEntity,Memory::entity(9)+EntityWeak);
    m.put(Memory::entity(9),Memory::Base+CrystalVtable);m.put(Memory::entity(9)+EntityPosition,500.0);
    m.collectible(6,16,0,0,30);                       // a fixed large crystal whose slot entity is something else
    m.realize(6,3,Memory::Base+0x1234560,0,0,900);
    m.collectible(8,1,0,0,0);m.put(Memory::entry(8),uint64_t(0x99));   // in use with another vtable: not an entry
    m.put(Memory::Manager+PickTarget,Memory::entry(1));
    const auto c=read(m.s,Memory::Base);
    CHECK(c.why.empty()&&c.crystals.size()==4&&c.gone==1&&c.used==7&&c.odd==1&&c.unreadable==0&&c.target==1);
    CHECK(c.value[0]&&(*c.value[0])[0]==1&&(*c.value[2])[1]==20);

    report(c,std::nullopt,std::array<double,3>{0,0,0},Memory::Base,m.log());
    CHECK(m.lines.size()==5);
    // Nearest first: entry 1 (d about 5.1), 4 (20), 6 (30), 0 (100).
    CHECK(has(m.lines[0],"row=crystal i=1 ")&&has(m.lines[1],"i=4 ")&&has(m.lines[2],"i=6 ")&&has(m.lines[3],"i=0 "));
    const auto* r1=m.row(1);
    CHECK(r1&&has(*r1,"at=3.000,4.000,1.000 d=5.1 size=M kind=drop type=18 amount=4.0..8.0 slot=7 vtable=0x3dec128 entity=crystal estate=1 spot=3.000,4.000,0.000 target=1 id=0x5001 flags=0x100001"));
    const auto* r0=m.row(0);
    CHECK(r0&&has(*r0,"at=100.000,0.000,0.000 d=100.0 size=S kind=placed type=0 amount=1.0..3.0 slot=-1 vtable=none entity=none target=0"));
    const auto* r4=m.row(4);
    CHECK(r4&&has(*r4,"at=0.000,20.000,0.000 d=20.0")&&has(*r4,"slot=9 vtable=none entity=none"));
    const auto* r6=m.row(6);
    CHECK(r6&&has(*r6,"at=0.000,0.000,30.000 d=30.0 size=L kind=fixed")&&has(*r6,"vtable=0x1234560 entity=other")&&!has(*r6,"estate"));
    CHECK(!m.row(2)&&!m.row(3)&&!m.row(8));
    CHECK(has(m.lines[4],"WCARGO row=end crystals=4 shown=4 radius=all centre=0.0,0.0,0.0 realized=1 gone=1 entries=7 odd=1 unreadable=0 target=1"));

    // near 25: only the two within 25 m.
    m.lines.clear();report(c,25.0,std::array<double,3>{0,0,0},Memory::Base,m.log());
    CHECK(m.lines.size()==3&&m.row(1)&&m.row(4)&&!m.row(6)&&!m.row(0));
    CHECK(has(m.lines.back(),"row=end crystals=4 shown=2 radius=25.0 centre=0.0,0.0,0.0"));
    // No porter: table order, no distances; with a radius: refused.
    m.lines.clear();report(c,std::nullopt,std::nullopt,Memory::Base,m.log());
    CHECK(m.lines.size()==5&&has(m.lines[0],"i=0 ")&&!has(m.lines[0]," d=")&&has(m.lines[4],"radius=all centre=?"));
    m.lines.clear();report(c,25.0,std::nullopt,Memory::Base,m.log());
    CHECK(m.lines.size()==1&&has(m.lines[0],"WCARGO refused: porter unknown"));
}

static void refusals(){
    {Memory m;m.put(Memory::Base+ManagerRva,uint64_t(0));auto c=read(m.s,Memory::Base);CHECK(c.why=="collectible manager null");
     report(c,std::nullopt,std::nullopt,Memory::Base,m.log());CHECK(m.lines.size()==1&&has(m.lines[0],"WCARGO row=end crystals unavailable: collectible manager null"));}
    {Memory m;m.put(Memory::Manager,uint64_t(0x1234));CHECK(read(m.s,Memory::Base).why=="collectible manager vtable differs");}
    {Memory m;m.denied.push_back({Memory::Base+ManagerRva,8});CHECK(read(m.s,Memory::Base).why=="collectible manager slot unreadable");}
    {Memory m;m.put(Memory::Base+ManagerRva,uint64_t(0x30000000));CHECK(read(m.s,Memory::Base).why=="collectible manager unreadable");}
    // An unreadable entry is counted and skipped; the others are read one by one. An unreadable config: no amounts.
    // An unreadable entity: vtable=?.
    Memory m;
    m.collectible(0,0,1,0,0);m.collectible(1,1,2,0,0);m.collectible(2,2,3,0,0);
    m.put(Memory::entry(2)+EntrySlot,int16_t(4));m.put(Memory::slot(4)+SlotEntry,Memory::entry(2));m.put(Memory::slot(4)+SlotEntity,uint64_t(0x31000020));
    m.denied.push_back({Memory::entry(1)+0x40,8});m.denied.push_back({Memory::Config,0x240});
    const auto c=read(m.s,Memory::Base);
    CHECK(c.why.empty()&&c.unreadable==1&&c.crystals.size()==2&&!c.value[0]&&c.target==-1);
    report(c,std::nullopt,std::nullopt,Memory::Base,m.log());
    CHECK(m.row(0)&&!has(*m.row(0),"amount=")&&m.row(2)&&has(*m.row(2),"slot=4 vtable=? entity=?")&&!m.row(1));
    CHECK(has(m.lines.back(),"unreadable=1 target=none"));
}

int main(){
    kinds();census();refusals();
    if(failures){std::fprintf(stderr,"%u crystals oracle failures\n",failures);return 1;}
    std::puts("crystals tests passed");return 0;
}
