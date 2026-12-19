// The shared world cargo lab readers against fake memory: parsing, the census and its filters, the generator census, the mission
// counter, the W4 tag and the refusals. Nothing reads or writes a game.
#include "worldlab.h"
#include "recprobe.h"
#include "worldpost.h"
#include "fakexbox.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include "../common/test_support.h"
using namespace mod::worldlab;
namespace rp=mod::recprobe;
namespace discovery=mod::discovery;
static bool has(const std::string& s,const std::string& t){return s.find(t)!=std::string::npos;}

struct Memory : testsup::FlatMemory {
    static constexpr uint64_t Base=0x100000,Manager=Base+0x1000,Vtable=0xabcdef,Item=Base+0x300,ConstManager=Base+0x100,
        GenManager=Base+0x10,Slots=Base+0x600000,Resources=Base+0x620000,Resource0=Base+0x621000,Nodes=Base+0x622000,MissionSystem=Base+0x630000;
    // The game's globals sit at image+0x7bf/0x7c0xxxx: that 0x30000-byte window of the image is mapped at the end of the table.
    discovery::Sampler s{reader(),Base};
    Memory():FlatMemory(Base,0x680000){window(0x7bf0000,0x7c20000,0x640000);put(Manager,Vtable);}
    static uint64_t rec(unsigned i){return Manager+0x20+0x240ull*i;}
    static uint64_t object(uint32_t index){return ConstManager+mod::worldpost::ArrayBase+uint64_t(index)*mod::worldpost::Stride;}
    // A crate lying in the world (kind 7, loc 1), with a GUID when given.
    void crate(unsigned i,uint32_t hash,double x,double y,double z,const char* guid=nullptr){
        auto a=rec(i);put(a+0x28,Item);put(a+0x18,uint64_t(0x1000+i));put(a+0x20,uint8_t(7));put(a+0x21,uint8_t(1));put(a+0xc8,hash);
        put(a+0x38,x);put(a+0x40,y);put(a+0x48,z);put(a+0x104,uint8_t(0));
        if(guid){auto g=*rp::parseGuid(guid);std::memcpy(bytes.data()+(a + 0xde - Base),g.data(),16);}}
    void wire(){   // generator manager, resources and the mission system
        put(Base+GeneratorManagerRva,GenManager);put(Base+GeneratorArrayRva,Resources);put(Base+mod::game::DSMissionSystem::Slot,MissionSystem);
        put(Resources,Resource0);put(Resources+8,Resource0+0x100);}
    static void slotAt(Memory& m,unsigned i,uint64_t head,uint32_t seed,uint32_t uid,uint16_t gen,uint16_t nodes,uint16_t flags,uint32_t time){
        auto a=Slots+0x20ull*i;m.put(a,head);m.put(a+8,seed);m.put(a+0xc,uid);m.put(a+0x10,gen);m.put(a+0x12,nodes);m.put(a+0x16,flags);m.put(a+0x18,time);}
    std::vector<std::string> lines;
    Log log(){return [this](const std::string& l){lines.push_back(l);};}
    std::string end(){return lines.empty()?"":lines.back();}
};
static const char* G1="0123456789abcdef0123456789abcdef";
static const char* G2="fedcba9876543210fedcba9876543210";

static void parsing(){
    const std::string t="t1";
    auto c=parse("wcargo census guid t1",t);CHECK(c&&c->verb==Command::Verb::Census&&c->mode==Command::Mode::Guid&&!c->radius);
    c=parse("wcargo census used near 50 t1",t);CHECK(c&&c->mode==Command::Mode::Used&&c->radius==50.0&&!c->centre);
    c=parse("wcargo census guid at 25.5 1054.5 412.75 143.6 t1",t);CHECK(c&&c->radius==25.5&&c->centre&&(*c->centre)[2]==143.6);
    c=parse(std::string("wcargo census find ")+G1+" t1",t);CHECK(c&&c->mode==Command::Mode::Find&&c->guid[0]==0x01&&c->guid[15]==0xef);
    CHECK(parse("wcargo gen t1",t)&&!parse("wcargo gen t1",t)->all&&parse("wcargo gen all t1",t)->all);
    c=parse("wcargo posts t1",t);CHECK(c&&c->verb==Command::Verb::Posts&&!c->radius);
    c=parse("wcargo posts near 80 t1",t);CHECK(c&&c->verb==Command::Verb::Posts&&c->radius==80.0);
    CHECK(parse("wcargo counter t1",t)&&parse("wcargo counter t1",t)->verb==Command::Verb::Counter);
    c=parse("wcargo crystals t1",t);CHECK(c&&c->verb==Command::Verb::Crystals&&!c->radius);
    c=parse("wcargo crystals near 120.5 t1",t);CHECK(c&&c->verb==Command::Verb::Crystals&&c->radius==120.5);
    for(const char* bad:{"wcargo crystals near t1","wcargo crystals near -3 t1","wcargo crystals all t1","wcargo crystals near 5 6 t1","wcargo crystals t2","wcargo crystals near 5 t2"})
        CHECK(!parse(bad,t));
    c=parse(std::string("wcargo tag 7 ")+G1+" t1",t);CHECK(c&&c->verb==Command::Verb::Tag&&c->index==7);
    c=parse("wcargo untag 7 t1",t);CHECK(c&&c->verb==Command::Verb::Untag&&c->index==7);
    c=parse(std::string("wcargo gather ")+G1+" 7 t1",t);CHECK(c&&c->verb==Command::Verb::Gather&&c->index==7&&c->guid[0]==0x01&&c->guid[15]==0xef);
    for(const char* bad:{"wcargo gather 0123456789abcdef0123456789abcdef 7 t2","wcargo gather 0123456789abcdef0123456789abcdef 7","wcargo gather 0123456789abcdef0123456789abcdef t1",
        "wcargo gather 0123456789abcdef0123456789abcdef 7832 t1","wcargo gather 0123456789abcdef0123456789abcdef -1 t1","wcargo gather 0123456789abcdef0123456789abcdef 7 8 t1",
        "wcargo gather 00000000000000000000000000000000 7 t1","wcargo gather 0123 7 t1","wcargo gather zz23456789abcdef0123456789abcdef 7 t1","wcargo gather 7 t1",
        "wcargo census guid t2","wcargo census guid","wcargo census t1","wcargo census all t1","wcargo census guid near t1",
        "wcargo census guid near -1 t1","wcargo census guid near nan t1","wcargo census guid at 5 1 2 t1","wcargo census guid near 5 extra t1",
        "wcargo census find 0123 t1","wcargo census find zz23456789abcdef0123456789abcdef t1","wcargo gen none t1","wcargo gen all extra t1",
        "wcargo counter 1 t1","wcargo tag 7 t1","wcargo tag 7832 0123456789abcdef0123456789abcdef t1","wcargo tag -1 0123456789abcdef0123456789abcdef t1",
        "wcargo tag 7 00000000000000000000000000000000 t1","wcargo untag t1","wcargo untag 7832 t1","wcargo untag 7 8 t1","rec 12 t1","wcargo foo t1",
        "wcargo posts near t1","wcargo posts near -1 t1","wcargo posts near 5 extra t1","wcargo posts all t1"})
        CHECK(!parse(bad,t));
    CHECK(!parse("wcargo counter x","")&&!parse("wcargo counter t1",""));
    CHECK(refusal(true,true)[0]&&has(refusal(true,true),"release")&&has(refusal(false,false),"puppet_probe")&&!*refusal(true,false));
    CHECK(rp::guidText(rp::parseGuid(G2)->data())==G2&&rp::guidText(std::array<uint8_t,16>{}.data())=="none"&&!rp::parseGuid("ABCDEFabcdef0123456789ABCDEF01234")&&rp::parseGuid("ABCDEFABCDEF0123456789ABCDEF0123"));
}
static void recDump(){
    uint8_t r[rp::RecordSize]{};auto g=*rp::parseGuid(G1);std::memcpy(r+0xde,g.data(),16);r[0x104]=2;r[0xdc]=3;r[0xdd]=4;
    uint32_t v=0x77;std::memcpy(r+0xf4,&v,4);v=0x1234;std::memcpy(r+0x23c,&v,4);
    auto d=rp::dump(r,5,10,0xdeadbeefll);
    for(const char* t:{"guid=0123456789abcdef0123456789abcdef","cat=2","unit=3/4","f4=0x77","nm=0x1234","item34=0xdeadbeef","c4=0x0","o88=0x0"})CHECK(has(d,t));
    d=rp::dump(r,5);CHECK(!has(d,"item34="));
    uint8_t none[rp::RecordSize]{};CHECK(has(rp::dump(none,1),"guid=none"));
}
static void census(){
    Memory m;
    m.crate(3,0x11,100,200,10,G1);m.crate(9,0x22,101,200,10,G2);m.crate(700,0x33,5000,5000,0);   // 700: no GUID
    m.crate(7000,0x44,102,201,11,G1);                                                            // far record, duplicate GUID
    m.put(Memory::rec(9)+0xb0,uint64_t(0x55));m.put(Memory::rec(9)+0x80,uint8_t(1));
    census(m.s,Memory::Manager,Memory::Vtable,*parse("wcargo census guid t",std::string("t")),std::nullopt,m.log());
    CHECK(m.lines.size()==4);
    CHECK(has(m.lines[0],"i=3 guid="+std::string(G1)+" n=2 ")&&has(m.lines[0],"hash=0x11")&&has(m.lines[0],"at=100.000,200.000,10.000")&&has(m.lines[0],"kind=7 loc=1 cat=0"));
    CHECK(has(m.lines[1],"i=9 guid="+std::string(G2)+" n=1 ")&&has(m.lines[1],"mission=0x55")&&has(m.lines[1],"carrier=1"));
    CHECK(has(m.lines[2],"i=7000 ")&&has(m.lines[2],"n=2"));   // a record far down the array counts
    CHECK(has(m.end(),"mode=guid scanned=7832 used=4 guid=3 shown=3 dup_guids=1 unreadable=0 truncated=0"));
    const std::string digest=m.end().substr(m.end().find("guid_hash_digest="));
    // used: every record in use, the one with no GUID too.
    m.lines.clear();census(m.s,Memory::Manager,Memory::Vtable,*parse("wcargo census used t",std::string("t")),std::nullopt,m.log());
    CHECK(m.lines.size()==5&&has(m.lines[2],"i=700 guid=none n=0")&&has(m.end(),"shown=4")&&has(m.end(),digest));   // digests ignore the filter
    // find: only that GUID; the count is the answer to "how many records carry it".
    m.lines.clear();census(m.s,Memory::Manager,Memory::Vtable,*parse(std::string("wcargo census find ")+G1+" t",std::string("t")),std::nullopt,m.log());
    CHECK(m.lines.size()==3&&has(m.end(),"mode=find")&&has(m.end(),"shown=2"));
    m.lines.clear();census(m.s,Memory::Manager,Memory::Vtable,*parse("wcargo census find 00000000000000000000000000000001 t",std::string("t")),std::nullopt,m.log());
    CHECK(m.lines.size()==1&&has(m.end(),"shown=0"));
    // radius: around the porter, then around a given place; d in metres.
    m.lines.clear();census(m.s,Memory::Manager,Memory::Vtable,*parse("wcargo census guid near 1.5 t",std::string("t")),std::array<double,3>{100,200,10},m.log());
    CHECK(m.lines.size()==3&&has(m.lines[0],"i=3 ")&&has(m.lines[0],"d=0.0")&&has(m.lines[1],"i=9 ")&&has(m.lines[1],"d=1.0")&&has(m.end(),"shown=2")&&has(m.end(),"radius=1.5 centre=100.0,200.0,10.0"));
    m.lines.clear();census(m.s,Memory::Manager,Memory::Vtable,*parse("wcargo census guid at 0.5 102 201 11 t",std::string("t")),std::nullopt,m.log());
    CHECK(m.lines.size()==2&&has(m.lines[0],"i=7000 ")&&has(m.end(),"shown=1"));
    m.lines.clear();census(m.s,Memory::Manager,Memory::Vtable,*parse("wcargo census guid near 3 t",std::string("t")),std::nullopt,m.log());
    CHECK(m.lines.size()==1&&has(m.end(),"unavailable: porter position unreadable"));
    // The digest tells two copies apart: one moved 2 cm, one with another item hash.
    Memory a,b,c2;for(Memory* x:{&a,&b,&c2}){x->crate(3,0x11,100,200,10,G1);x->crate(9,0x22,101,200,10,G2);}
    b.put(Memory::rec(3)+0x38,100.02);c2.put(Memory::rec(9)+0xc8,uint32_t(0x23));
    auto run=[](Memory& x){x.lines.clear();census(x.s,Memory::Manager,Memory::Vtable,*parse("wcargo census guid t",std::string("t")),std::nullopt,x.log());return x.end();};
    auto field=[](const std::string& l,const char* k){auto p=l.find(k);return l.substr(p,l.find(' ',p)-p);};
    const auto ea=run(a),eb=run(b),ec=run(c2);
    CHECK(field(ea,"guid_hash_digest=")==field(eb,"guid_hash_digest=")&&field(ea,"guid_place_digest=")!=field(eb,"guid_place_digest="));
    CHECK(field(ea,"guid_hash_digest=")!=field(ec,"guid_hash_digest="));
    // A carried record's place does not count in the place digest.
    Memory d1,d2;for(Memory* x:{&d1,&d2}){x->crate(3,0x11,100,200,10,G1);x->put(Memory::rec(3)+0x21,uint8_t(2));}
    d2.put(Memory::rec(3)+0x38,5.0);CHECK(field(run(d1),"guid_place_digest=")==field(run(d2),"guid_place_digest="));
}
static void censusRefusals(){
    Memory m;m.crate(3,0x11,1,2,3,G1);
    auto cmd=*parse("wcargo census guid t",std::string("t"));
    census(m.s,0,Memory::Vtable,cmd,std::nullopt,m.log());CHECK(m.lines.size()==1&&has(m.end(),"unavailable: cargo manager"));
    m.lines.clear();census(m.s,Memory::Manager,0x1234,cmd,std::nullopt,m.log());CHECK(has(m.end(),"unavailable"));
    m.lines.clear();census(m.s,UINT64_MAX-0x100,Memory::Vtable,cmd,std::nullopt,m.log());CHECK(has(m.end(),"unavailable"));
    // A page that cannot be read: the records before and after it still come out, the bad ones are counted.
    for(unsigned i:{5u,6000u})m.crate(i,0x20+i,1,2,3,G2);
    m.denied={{Memory::rec(5)+0x100,0x40}};m.lines.clear();
    census(m.s,Memory::Manager,Memory::Vtable,cmd,std::nullopt,m.log());
    CHECK(std::any_of(m.lines.begin(),m.lines.end(),[](const auto& l){return has(l,"i=6000 ");}));
    CHECK(has(m.end(),"unreadable=1 ")&&has(m.end(),"guid=2 "));   // record 5 is lost, 3 and 6000 are not
    // Rows are capped.
    Memory big;for(unsigned i=0;i<4000;++i)big.crate(i,1,i,0,0,G1);
    census(big.s,Memory::Manager,Memory::Vtable,cmd,std::nullopt,big.log());
    CHECK(big.lines.size()==MaxRows+1&&has(big.end(),"truncated=1")&&has(big.end(),"guid=4000"));
}
static void generatorsAndCounter(){
    Memory m;m.wire();m.crate(11,0x9,1,2,3);m.put(Memory::rec(11)+0x18,uint64_t(0x2000000000abcdef));
    m.put(Memory::GenManager+0x50,int32_t(4));m.put(Memory::GenManager+0x58,Memory::Slots);
    m.put(Memory::Resource0+0x90,uint32_t(100));m.put(Memory::Resource0+0x94,uint32_t(3600));m.put(Memory::Resource0+0x100+0x90,uint32_t(200));m.put(Memory::Resource0+0x100+0x94,uint32_t(0));
    // node: one live item whose handle is a cargo record's; node 2 of slot 1 has no record.
    m.put(Memory::Nodes+0x20,uint64_t(0x2000000000abcdef));m.put(Memory::Nodes+0x28,uint32_t(777));m.put(Memory::Nodes+0x34,uint32_t(0x4472f0e3));m.put(Memory::Nodes+0x38,uint32_t(0xc0));m.put(Memory::Nodes+0x3c,uint32_t(5));
    m.put(Memory::Nodes,uint64_t(Memory::Nodes+0x100));m.put(Memory::Nodes+0x100+0x20,uint64_t(0x42));
    Memory::slotAt(m,0,Memory::Nodes,0xaaaa,100,0,2,0x8,555);Memory::slotAt(m,1,0,0xbbbb,200,1,0,0x80,0);
    Memory::slotAt(m,2,0,0xcccc,300,1,0,0,0);Memory::slotAt(m,3,0,0xdddd,250,1,0,0,0);   // 300 then 250: not sorted
    generators(m.s,Memory::Manager,Memory::Vtable,*parse("wcargo gen t",std::string("t")),m.log());
    CHECK(m.lines.size()==5);
    CHECK(has(m.lines[0],"row=gen slot=0 gen=0 uid=100 ruid=100 period=3600 seed=0xaaaa flags=0x8 nodes=2 time=555"));
    CHECK(has(m.lines[1],"row=node slot=0 n=1 handle=0x2000000000abcdef gentime=777 hash=0x4472f0e3 cand=0x5 crc=0xc0 rec=11"));
    CHECK(has(m.lines[2],"n=2 handle=0x42")&&has(m.lines[2],"rec=none"));
    CHECK(has(m.lines[3],"slot=1 gen=1 uid=200 ruid=200 period=0 seed=0xbbbb flags=0x80 nodes=0"));
    CHECK(has(m.end(),"slots=4 rows=2 sorted=no ")&&has(m.end(),"with_nodes=1 multi_node=1 node_mismatch=0 disabled=1 rec_found=1 rec_missing=1 unreadable=0"));
    m.lines.clear();generators(m.s,Memory::Manager,Memory::Vtable,*parse("wcargo gen all t",std::string("t")),m.log());
    CHECK(m.lines.size()==7&&has(m.end(),"rows=4"));
    // Sorted, and the digests: equal for equal slots, different when a seed differs, state digest also sees flags.
    Memory::slotAt(m,3,0,0xdddd,350,1,0,0,0);auto fld=[](const std::string& l,const char* k){auto p=l.find(k);return l.substr(p,l.find(' ',p)-p);};
    m.lines.clear();generators(m.s,Memory::Manager,Memory::Vtable,*parse("wcargo gen t",std::string("t")),m.log());
    const auto e1=m.end();CHECK(has(e1,"sorted=yes"));
    m.put(Memory::Slots+0x20*2+0x16,uint16_t(0x8));m.lines.clear();generators(m.s,Memory::Manager,Memory::Vtable,*parse("wcargo gen t",std::string("t")),m.log());
    CHECK(fld(m.end(),"uid_seed_digest=")==fld(e1,"uid_seed_digest=")&&fld(m.end(),"state_digest=")!=fld(e1,"state_digest="));
    m.put(Memory::Slots+0x20*2+8,uint32_t(1));m.lines.clear();generators(m.s,Memory::Manager,Memory::Vtable,*parse("wcargo gen t",std::string("t")),m.log());
    CHECK(fld(m.end(),"uid_seed_digest=")!=fld(e1,"uid_seed_digest="));
    // A node count that disagrees with the list is counted; a loop in the list stops at MaxNodes.
    m.put(Memory::Nodes+0x100,uint64_t(Memory::Nodes));m.lines.clear();generators(m.s,Memory::Manager,Memory::Vtable,*parse("wcargo gen t",std::string("t")),m.log());
    CHECK(m.lines.size()==MaxNodes+4&&has(m.end(),"node_mismatch=1"));
    // Refusals: no manager, a bad count, a null slot table, an unreadable resource array.
    Memory n;generators(n.s,Memory::Manager,Memory::Vtable,*parse("wcargo gen t",std::string("t")),n.log());CHECK(n.lines.size()==1&&has(n.end(),"unavailable: generator manager"));
    n.wire();n.lines.clear();n.put(Memory::GenManager+0x50,int32_t(-5));generators(n.s,0,0,*parse("wcargo gen t",std::string("t")),n.log());CHECK(has(n.end(),"slot count"));
    n.lines.clear();n.put(Memory::GenManager+0x50,int32_t(MaxSlots+1));generators(n.s,0,0,*parse("wcargo gen t",std::string("t")),n.log());CHECK(has(n.end(),"slot count"));
    n.lines.clear();n.put(Memory::GenManager+0x50,int32_t(3));generators(n.s,0,0,*parse("wcargo gen t",std::string("t")),n.log());CHECK(has(n.end(),"slot table"));
    Memory k;k.wire();k.put(Memory::GenManager+0x50,int32_t(1));k.put(Memory::GenManager+0x58,Memory::Slots);
    Memory::slotAt(k,0,0,7,9,0,0,1,0);k.put(Memory::Base+GeneratorArrayRva,uint64_t(0));generators(k.s,0,0,*parse("wcargo gen t",std::string("t")),k.log());
    CHECK(has(k.lines[0],"ruid=? period=?")&&has(k.end(),"resources=unreadable"));
    k.lines.clear();k.denied={{Memory::Slots,0x20}};generators(k.s,0,0,*parse("wcargo gen t",std::string("t")),k.log());CHECK(has(k.lines[0],"slot=0 unreadable")&&has(k.end(),"unreadable=1"));
    // The counter.
    Memory c;c.wire();c.put(Memory::MissionSystem+0xa8,uint32_t(1234));c.put(Memory::MissionSystem+0xac,uint32_t(98765));
    counter(c.s,c.log());CHECK(c.lines.size()==1&&has(c.lines[0],"counter=1234 timebase=98765 next_id=0x2000000000989b52"));
    Memory z;z.lines.clear();counter(z.s,z.log());CHECK(has(z.end(),"unavailable"));
    z.wire();z.put(Memory::Base+mod::game::DSMissionSystem::Slot,uint64_t(0x1000));z.lines.clear();counter(z.s,z.log());CHECK(has(z.end(),"counter=? timebase=?\n"));   // a pointer into nothing: both reads refuse
    z.lines.clear();z.put(Memory::Base+mod::game::DSMissionSystem::Slot,uint64_t(Memory::MissionSystem));z.denied={{Memory::MissionSystem+0xa8,4}};counter(z.s,z.log());CHECK(has(z.end(),"counter=? timebase=0\n")&&!has(z.end(),"next_id"));
}
static void tagging(){
    Memory m;m.crate(20,0x51,50,60,5);m.crate(21,0x52,51,60,5,G1);m.crate(22,0x53,52,60,5);m.crate(23,0x54,53,60,5);m.crate(24,0x55,54,60,5);
    m.put(Memory::rec(22)+0xb0,uint64_t(9));m.put(Memory::rec(23)+0x20,uint8_t(5));m.put(Memory::rec(24)+0x21,uint8_t(2));
    unsigned writes=0;Writer write=[&](uint64_t a,const void* p,size_t n){++writes;if(a<Memory::Base||a+n>Memory::Base+m.bytes.size())return false;std::memcpy(m.bytes.data()+(a-Memory::Base),p,n);return true;};
    Tagger t;auto go=[&](const std::string& text,Writer w=nullptr){m.lines.clear();auto c=parse(text,"t");CHECK(c.has_value());if(c)t.tag(m.s,Memory::Manager,Memory::Vtable,*c,w?w:write,m.log());return m.lines.empty()?std::string():m.lines[0];};
    // Refused, nothing written: a GUID already there (a map item's), an order's cargo, another kind, not in the world, not in use, a bad index.
    for(auto [i,why]:std::vector<std::pair<unsigned,const char*>>{{21,"has a GUID already"},{22,"belongs to an order"},{23,"kind 5"},{24,"location 2"},{25,"not in use"}})
        CHECK(has(go("wcargo tag "+std::to_string(i)+" "+G2+" t"),why)&&has(m.lines[0],"refused"));
    CHECK(writes==0&&m.get<uint8_t>(Memory::rec(21)+0xde)==0x01);
    CHECK(has(go("wcargo untag 20 t"),"not tagged by this command"));CHECK(writes==0);
    // Tag, read back, then clear; the other bytes of the record stay as they were.
    const auto before=m.bytes;
    auto line=go("wcargo tag 20 "+std::string(G2)+" t");
    CHECK(has(line,"was=none now="+std::string(G2)+" result=written")&&writes==1&&t.tagged()==1);
    auto after=m.bytes;size_t differing=0;for(size_t i=0;i<after.size();++i)if(after[i]!=before[i]){++differing;CHECK(i+Memory::Base>=Memory::rec(20)+0xde&&i+Memory::Base<Memory::rec(20)+0xee);}
    CHECK(differing>0&&differing<=16);
    CHECK(has(go("wcargo tag 20 "+std::string(G1)+" t"),"has a GUID already"));   // no re-tag over the tag
    CHECK(has(go("wcargo untag 20 t"),"now=none result=written")&&t.tagged()==0&&m.bytes==before);
    CHECK(has(go("wcargo untag 20 t"),"not tagged"));
    // A record reused after the tag (another handle): untag refuses and leaves the new record's GUID.
    go("wcargo tag 20 "+std::string(G2)+" t");m.put(Memory::rec(20)+0x18,uint64_t(0x9999));
    CHECK(has(go("wcargo untag 20 t"),"not tagged by this command (or the record was reused)")&&m.get<uint8_t>(Memory::rec(20)+0xde)==0xfe);
    // A write that does not happen, and one that does not stick.
    Memory k;k.crate(1,1,0,0,0);Tagger u;std::vector<std::string> out;Log log=[&](const std::string& l){out.push_back(l);};
    u.tag(k.s,Memory::Manager,Memory::Vtable,*parse("wcargo tag 1 "+std::string(G1)+" t","t"),Writer{},log);
    CHECK(has(out[0],"write not possible")&&u.tagged()==0);
    out.clear();u.tag(k.s,Memory::Manager,Memory::Vtable,*parse("wcargo tag 1 "+std::string(G1)+" t","t"),[](uint64_t,const void*,size_t){return true;},log);
    CHECK(has(out[0],"readback differs")&&u.tagged()==0);
    out.clear();u.tag(k.s,0,Memory::Vtable,*parse("wcargo tag 1 "+std::string(G1)+" t","t"),write,log);CHECK(has(out[0],"refused: cargo manager"));
    k.denied={{Memory::rec(1),0x240}};out.clear();u.tag(k.s,Memory::Manager,Memory::Vtable,*parse("wcargo tag 1 "+std::string(G1)+" t","t"),write,log);CHECK(has(out[0],"unreadable"));
}

static void muleCensus(){
    Memory mem;auto cmd=parse("wcargo mule near 30 t","t");CHECK(cmd&&cmd->verb==Command::Verb::Mule&&cmd->radius==30);
    CHECK(parse("wcargo mule t","t")&&!parse("wcargo mule near -1 t","t")&&!parse("wcargo mule near 5 wrong","t"));
    mod::mulecargo::Mule mule;mule.actor.uuid[0]=0x12;mule.actor.position={10,0,0};mule.carrier=42;mule.name=0xabc;
    mem.crate(1,77,10,0,0);mem.put(Memory::rec(1)+0x104,uint8_t(4));mem.put(Memory::rec(1)+0x21,uint8_t(2));mem.put(Memory::rec(1)+0x80,uint8_t(8));mem.put(Memory::rec(1)+0x84,uint32_t(42));mem.put(Memory::rec(1)+0xfc,uint32_t(0xabc));
    mem.crate(2,88,11,0,0);mem.put(Memory::rec(2)+0x104,uint8_t(16));
    mules(mem.s,Memory::Manager,Memory::Vtable,*cmd,std::array<double,3>{0,0,0},{mule},mem.log());
    std::string text;for(auto& l:mem.lines)text+=l;CHECK(has(text,"uuid=12000000000000000000000000000000")&&has(text,"id=0x2a")&&has(text,"cat=4")&&has(text,"fc=0xabc")&&has(text,"cat=16"));
    // A gathered case: foreign origin name, its +0x90 slot leads (+0x28) to the MULE's carrier pointer. It shows under that MULE only.
    {Memory m2;mod::mulecargo::Mule a,b;a.actor.uuid[0]=0x12;a.actor.address=Memory::Base+0x6000;a.actor.state=1;a.actor.position={10,0,0};a.carrierPtr=0x7e81064800;a.name=0xabc;
     b.actor.uuid[0]=0x34;b.actor.state=1;b.actor.position={12,0,0};b.carrierPtr=0x7e81065000;b.name=0xdef;
     m2.crate(5,77,10,0,0);m2.put(Memory::rec(5)+0x104,uint8_t(0));m2.put(Memory::rec(5)+0x21,uint8_t(2));m2.put(Memory::rec(5)+0x80,uint8_t(8));
     m2.put(Memory::rec(5)+0x84,uint32_t(0x204d));m2.put(Memory::rec(5)+0x90,Memory::Base+0x9000);m2.put(Memory::Base+0x9000+0x28,uint64_t(0x7e81064800));m2.put(a.actor.address+0xe58,uint64_t(0x7e81064800));m2.put(Memory::rec(5)+0xfc,uint32_t(0x1234));
     mules(m2.s,Memory::Manager,Memory::Vtable,*cmd,std::array<double,3>{0,0,0},{a,b},m2.log());
     std::string t2;for(auto& l:m2.lines)t2+=l;
     const auto p1=t2.find("row=mulecargo uuid=12000000000000000000000000000000 i=5");CHECK(p1!=std::string::npos);
     CHECK(has(t2,"e58=0x7e81064800 carrierPtr=0x7e81064800"));
     CHECK(t2.find("row=mulecargo uuid=34000000000000000000000000000000")==std::string::npos);}
}
static void postsCensus(){
    Memory m;
    const uint64_t slotPtr=Memory::Base+0x8000;
    m.put(Memory::Base+mod::game::DSConstructionPointManager::Slot,Memory::ConstManager);
    m.put(Memory::object(0x105)+0x30,uint32_t(4242));
    m.put(slotPtr+1,uint8_t(mod::worldpost::SlotPublic));
    // A map item (GUID) on a MULE post, and an order item on another post; an ordinary world record is not listed.
    m.crate(3,0x11,10,0,0,G1);
    m.put(Memory::rec(3)+0x21,uint8_t(2));m.put(Memory::rec(3)+0x80,uint8_t(9));m.put(Memory::rec(3)+0x84,uint32_t(0x105));m.put(Memory::rec(3)+0x90,slotPtr);
    m.crate(4,0x22,100,0,0);
    m.put(Memory::rec(4)+0x21,uint8_t(2));m.put(Memory::rec(4)+0x80,uint8_t(9));m.put(Memory::rec(4)+0x84,uint32_t(0x106));m.put(Memory::rec(4)+0xb0,uint64_t(9));
    m.crate(5,0x33,50,0,0);
    posts(m.s,Memory::Manager,Memory::Vtable,*parse("wcargo posts near 30 t",std::string("t")),std::array<double,3>{0,0,0},m.log());
    CHECK(m.lines.size()==2);
    CHECK(has(m.lines[0],"row=post i=3 construction=4242 slot=20")&&has(m.lines[0],"family=w")&&has(m.lines[0],"cid=0x105")&&has(m.lines[0],"d=10.0"));
    CHECK(has(m.lines[1],"row=end posts=2 shown=1 named=1"));
    m.lines.clear();posts(m.s,Memory::Manager,Memory::Vtable,*parse("wcargo posts t",std::string("t")),std::nullopt,m.log());
    CHECK(m.lines.size()==3&&has(m.lines[0],"family=w")&&has(m.lines[1],"family=u")&&has(m.lines[1],"construction=?"));
    CHECK(has(m.lines[2],"posts=2 shown=2 named=1"));
    // With a radius and no porter: refused; a bad manager: unavailable.
    m.lines.clear();posts(m.s,Memory::Manager,Memory::Vtable,*parse("wcargo posts near 30 t",std::string("t")),std::nullopt,m.log());
    CHECK(m.lines.size()==1&&has(m.lines[0],"porter unknown"));
    m.lines.clear();posts(m.s,0,Memory::Vtable,*parse("wcargo posts t",std::string("t")),std::nullopt,m.log());
    CHECK(m.lines.size()==1&&has(m.lines[0],"unavailable"));
}
void mulefixVerb(){
    const std::string u(32,'a');auto c=parse("wcargo mulefix "+u+" 123 t","t");
    CHECK(c&&c->verb==Command::Verb::MuleFix&&c->uuid==u&&c->hash==123);
    c=parse("wcargo mulefix "+u+" 0x1F2e t","t");CHECK(c&&c->hash==0x1f2e);
    CHECK(!parse("wcargo mulefix "+u+" 0 t","t")&&!parse("wcargo mulefix "+u+" 4294967296 t","t")&&!parse("wcargo mulefix "+u+" 0x t","t")
          &&!parse("wcargo mulefix "+u+" 12x t","t")&&!parse("wcargo mulefix "+u.substr(1)+" 5 t","t")&&!parse("wcargo mulefix "+std::string(32,'A')+" 5 t","t")
          &&!parse("wcargo mulefix "+u+" 5 wrong","t")&&!parse("wcargo mulefix "+u+" t","t"));
    c=parse("wcargo mulefix "+u+" 0x1F2e 3 t","t");CHECK(c&&c->hash==0x1f2e&&c->amount&&*c->amount==3);
    CHECK(!parse("wcargo mulefix "+u+" 5 0 t","t")&&!parse("wcargo mulefix "+u+" 5 -2 t","t")&&!parse("wcargo mulefix "+u+" 5 x t","t")&&!parse("wcargo mulefix "+u+" 5 2e7 t","t"));
    CHECK(!parse("wcargo mulefix "+u+" 5 t","t")->amount);
    mod::cargo::Record a,b,c3;a.index=3;a.slot=0x99;a.hash=7;a.type=4;a.state=2u<<8|7;a.carrier=8;a.amount=2;a.mule=u;
    b=a;b.index=4;b.mule=std::string(32,'b');c3=a;c3.type=16;
    std::vector<std::string> lines;muleFixRows({a,b,c3},u,"later",[&](const std::string& l){lines.push_back(l);});
    CHECK(lines.size()==2&&has(lines[0],"when=later")&&has(lines[0],"i=3 handle=0x99 hash=7 loc=2 carrier=8 amount=2")&&has(lines[1],"records=1"));
}
// C8: the verb's checks and its log, against a fake take call. The native itself is the game's (mod_runtime_worldlab.cpp).
static void gathering(){
    Memory m;mod::mulecargo::Mule mule;mule.actor.address=Memory::Base+0x5000;mule.actor.uuid=*rp::parseGuid(G1);mule.actor.state=1;mule.actor.flags=0;
    m.put(mule.actor.address+0xea4,uint32_t(0x10));
    const auto cmd=*parse(std::string("wcargo gather ")+G1+" 3 t",std::string("t"));
    m.crate(3,77,10,0,0);m.put(Memory::rec(3)+0x104,uint8_t(4));
    uint64_t gotActor=0,gotRecord=0;unsigned calls=0;
    const Take ok=[&](uint64_t a,uint64_t r)->std::optional<bool>{++calls;gotActor=a;gotRecord=r;
        m.put(r+0x21,uint8_t(2));m.put(r+0x80,uint8_t(8));m.put(r+0x84,uint32_t(0x2049));m.put(a+0xea4,uint32_t(0x12));return true;};
    auto run=[&](const Take& t,const std::vector<mod::mulecargo::Mule>& ms){m.lines.clear();gather(m.s,Memory::Manager,Memory::Vtable,cmd,ms,t,m.log());std::string all;for(auto& l:m.lines)all+=l;return all;};
    auto text=run(ok,{mule});
    CHECK(calls==1&&gotActor==mule.actor.address&&gotRecord==Memory::rec(3)&&m.lines.size()==2);
    CHECK(has(text,"before:")&&has(text,"loc=1 carrier=0")&&has(text,"after:")&&has(text,"loc=2 carrier=8 cid=0x2049")&&has(text,"mule_flags=0x10")&&has(text,"mule_flags=0x12")&&has(text,"result=on the MULE"));
    // The record now rides a MULE (location 2): refused, the native is not called again.
    calls=0;text=run(ok,{mule});CHECK(calls==0&&has(text,"refused: not lying in the world (location 2")&&m.lines.size()==1);
    // A record that is not in use, an unknown or downed MULE, a bad manager and an unavailable native: refused, nothing called.
    m.put(Memory::rec(3)+0x21,uint8_t(1));
    auto other=mule;other.actor.uuid=*rp::parseGuid(G2);
    calls=0;CHECK(has(run(ok,{other}),"no live MULE has that locator UUID")&&has(run(ok,{}),"no live MULE"));
    auto down=mule;down.actor.state=4;down.actor.flags=0;CHECK(has(run(ok,{down}),"the MULE is not standing")&&calls==0);
    {auto far=*parse(std::string("wcargo gather ")+G1+" 5 t",std::string("t"));m.lines.clear();gather(m.s,Memory::Manager,Memory::Vtable,far,{mule},ok,m.log());CHECK(m.lines.size()==1&&has(m.end(),"the record is not in use")&&calls==0);}
    CHECK(has(run(nullptr,{mule}),"the game's take call is unavailable"));
    CHECK(has(run([](uint64_t,uint64_t)->std::optional<bool>{return std::nullopt;},{mule}),"the game's take call is unavailable"));
    // The native answers false and nothing moves: said plainly.
    text=run([](uint64_t,uint64_t)->std::optional<bool>{return false;},{mule});CHECK(has(text,"native=false")&&has(text,"result=not taken"));
    // The native answers true but the record did not move: not reported as taken.
    text=run([](uint64_t,uint64_t)->std::optional<bool>{return true;},{mule});CHECK(has(text,"native said true but the record is not on a MULE carrier"));
    Memory n;n.put(Memory::Manager,uint64_t(0));calls=0;m.lines.clear();gather(n.s,Memory::Manager,Memory::Vtable,cmd,{mule},ok,n.log());CHECK(has(n.end(),"cargo manager unreadable")&&calls==0);
}
// C10: taking a record off a MULE post onto the porter's back, against fake game calls that change the fake memory as the game's do.
static void taking(){
    constexpr uint64_t Entity=Memory::Base+0x9000,Comp=Memory::Base+0x9100,Carrier=Memory::Base+0x9200,SlotArr=Memory::Base+0x9300,BackSlot=Memory::Base+0x9400,
        OtherSlot=Memory::Base+0x9500,PostCarrier=Memory::Base+0xa000,PostSlot=Memory::Base+0xa100;
    Memory m;
    m.put(Entity+mod::game::DSPlayerEntity::CarrierComponent,Comp);m.put(Comp,Memory::Base+mod::game::DSBaggage2CarrierComponent::Vtable);m.put(Comp+mod::game::DSBaggage2CarrierComponent::Carrier,Carrier);
    m.put(Carrier+0x10,int32_t(2));m.put(Carrier+0x18,SlotArr);m.put(SlotArr,OtherSlot);m.put(SlotArr+8,BackSlot);
    m.put(OtherSlot,uint8_t(1));m.put(OtherSlot+1,uint8_t(6));m.put(OtherSlot+0x28,Carrier);m.put(BackSlot,uint8_t(1));m.put(BackSlot+1,uint8_t(1));
    m.put(PostSlot,uint8_t(9));m.put(PostSlot+1,uint8_t(20));m.put(PostSlot+0x28,PostCarrier);
    const auto port=porterBack(m.s,Entity);CHECK(port&&port->carrier==Carrier&&port->slot==BackSlot);
    CHECK(!porterBack(m.s,0)&&!porterBack(m.s,Entity+8));
    {Memory bad;bad.put(Entity+mod::game::DSPlayerEntity::CarrierComponent,Comp);bad.put(Comp,uint64_t(1));CHECK(!porterBack(bad.s,Entity));}   // not the carrier component's vtable
    m.put(BackSlot,uint8_t(9));CHECK(!porterBack(m.s,Entity));m.put(BackSlot,uint8_t(1));   // a slot of another carrier type is not the back
    m.crate(3,77,10,0,0);auto a=Memory::rec(3);m.put(a+0x104,uint8_t(4));
    m.put(a+0x21,uint8_t(2));m.put(a+0x80,uint8_t(9));m.put(a+0x84,uint32_t(0x105));m.put(a+0x90,PostSlot);
    const auto cmd=*parse("wcargo take 3 t",std::string("t"));
    struct Calls{unsigned fit=0,rem=0,add=0;uint64_t remCarrier=0,addCarrier=0;uint8_t remType=0,addType=0;bool fitAnswer=true,addAnswer=true;} k;
    const Move mv{[&](uint64_t r,uint64_t slot){++k.fit;CHECK(r==a&&slot==BackSlot);return k.fitAnswer;},
        [&](uint64_t c,uint64_t r,uint8_t t){++k.rem;k.remCarrier=c;k.remType=t;CHECK(r==a);},
        [&](uint64_t c,uint8_t t,uint64_t r){++k.add;k.addCarrier=c;k.addType=t;
            if(k.addAnswer){m.put(r+0x21,uint8_t(2));m.put(r+0x80,uint8_t(c==Carrier?1:9));m.put(r+0x84,uint32_t(c==Carrier?0:0x105));m.put(r+0x90,c==Carrier?BackSlot:PostSlot);}
            return k.addAnswer;}};
    auto run=[&](const Command& cm,const std::optional<Port>& p,const Move& mm){m.lines.clear();take(m.s,Memory::Manager,Memory::Vtable,cm,p,mm,m.log());std::string all;for(auto& l:m.lines)all+=l;return all;};
    auto text=run(cmd,port,mv);
    CHECK(k.fit==1&&k.rem==1&&k.add==1&&k.remCarrier==PostCarrier&&k.remType==20&&k.addCarrier==Carrier&&k.addType==1&&m.lines.size()==2);
    CHECK(has(text,"before:")&&has(text,"loc=2 carrier=9 cid=0x105")&&has(text,"post_slot_type=20")&&has(text,"after:")&&has(text,"loc=2 carrier=1 cid=0x0")&&has(text,"native=true")&&has(text,"result=on the porter"));
    // It is on the porter now (carrier 1): refused, nothing called.
    k=Calls();text=run(cmd,port,mv);CHECK(k.fit==0&&k.rem==0&&k.add==0&&m.lines.size()==1&&has(text,"refused: not on a MULE post carrier (location 2, carrier 1"));
    // A ground record, a record not in use, an ordinary carrier, an unreadable or non-post slot: refused before any call.
    m.put(a+0x80,uint8_t(9));m.put(a+0x90,PostSlot);
    m.put(a+0x21,uint8_t(1));CHECK(has(run(cmd,port,mv),"not on a MULE post carrier (location 1")&&k.rem==0);m.put(a+0x21,uint8_t(2));
    {auto far=*parse("wcargo take 5 t",std::string("t"));CHECK(has(run(far,port,mv),"the record is not in use")&&k.rem==0);}
    m.put(a+0x90,uint64_t(0));CHECK(has(run(cmd,port,mv),"the post's slot is unreadable")&&k.rem==0);
    m.put(a+0x90,OtherSlot);CHECK(has(run(cmd,port,mv),"not a MULE post slot (carrier type 1)")&&k.rem==0);m.put(a+0x90,PostSlot);
    // No porter back, no natives: refused. Does not fit: refused after the fit test with nothing removed.
    CHECK(has(run(cmd,std::nullopt,mv),"the porter's back slot was not found")&&k.rem==0);
    CHECK(has(run(cmd,port,Move{}),"the game's calls are unavailable")&&k.rem==0);
    k.fitAnswer=false;text=run(cmd,port,mv);CHECK(k.fit==1&&k.rem==0&&k.add==0&&has(text,"does not fit the porter's back")&&m.lines.size()==2);k.fitAnswer=true;
    {Memory n;n.put(Memory::Manager,uint64_t(0));n.lines.clear();take(n.s,Memory::Manager,Memory::Vtable,cmd,port,mv,n.log());CHECK(has(n.end(),"cargo manager unreadable"));}
    // The add refused after the removal (the record's fields untouched by the fake: still on the post): not taken, nothing to restore.
    k=Calls();k.addAnswer=false;text=run(cmd,port,mv);
    CHECK(k.rem==1&&k.add==1&&has(text,"native=false")&&has(text,"restored=not needed")&&has(text,"result=not taken"));
    // The add refused and the record left on no carrier: put back on the slot it came from.
    k=Calls();const Move lost{mv.fits,[&](uint64_t,uint64_t r,uint8_t){++k.rem;m.put(r+0x80,uint8_t(0));m.put(r+0x90,uint64_t(0));},
        [&](uint64_t c,uint8_t t,uint64_t r){++k.add;k.addCarrier=c;k.addType=t;if(c==PostCarrier){m.put(r+0x80,uint8_t(9));m.put(r+0x90,PostSlot);return true;}return false;}};
    text=run(cmd,port,lost);CHECK(k.rem==1&&k.add==2&&k.addCarrier==PostCarrier&&k.addType==20&&has(text,"restore_add=true")&&has(text,"restored=yes")&&has(text,"result=not taken"));
    // The native says true but the record is not on the porter: not reported as taken.
    m.put(a+0x80,uint8_t(9));m.put(a+0x90,PostSlot);k=Calls();
    text=run(cmd,port,Move{mv.fits,mv.remove,[&](uint64_t,uint8_t,uint64_t){return true;}});CHECK(has(text,"native=true")&&has(text,"result=not taken"));
    CHECK(!parse("wcargo take t",std::string("t"))&&!parse("wcargo take 3",std::string("t"))&&!parse("wcargo take 3 u",std::string("t"))&&!parse("wcargo take 7832 t",std::string("t"))
          &&!parse("wcargo take -1 t",std::string("t"))&&!parse("wcargo take x t",std::string("t"))&&!parse("wcargo take 3 4 t",std::string("t")));
    // The baggage gate's post rule: the game's can-move check asked for the post slot that holds the record, with the gate's counter.
    {m.put(a+0x21,uint8_t(2));m.put(a+0x80,uint8_t(9));m.put(a+0x90,PostSlot);
     const auto pcmd=*parse("wcargo postcheck 3 t",std::string("t"));CHECK(pcmd.verb==Command::Verb::PostCheck&&pcmd.index==3);
     CHECK(!parse("wcargo postcheck t",std::string("t"))&&!parse("wcargo postcheck 3 u",std::string("t"))&&!parse("wcargo postcheck 3 4 t",std::string("t"))&&!parse("wcargo postcheck x t",std::string("t")));
     uint64_t refusedCount=4,asked=0;unsigned calls=0;
     PostCheck pc;pc.gated=true;pc.postsHeld=true;pc.refused=[&]{return refusedCount;};
     pc.check=[&](uint64_t slot)->std::optional<std::pair<uint8_t,uint32_t>>{++calls;asked=slot;++refusedCount;return std::make_pair(uint8_t(0),uint32_t(3));};
     auto runp=[&](const Command& cm,const PostCheck& p){m.lines.clear();postCheck(m.s,Memory::Manager,Memory::Vtable,cm,p,m.log());std::string all;for(auto& l:m.lines)all+=l;return all;};
     auto text=runp(pcmd,pc);
     CHECK(calls==1&&asked==PostSlot&&has(text,"slot_carrier=9 slot_type=20")&&has(text,"gated=yes posts_held=yes")&&has(text,"answer=0 reason=3")
           &&has(text,"gate_refused=4->5")&&has(text,"result=refused by the gate"));
     // The game's own answer for an empty list (where this game runs a MULE): allowed, the counter unchanged.
     pc.postsHeld=false;pc.check=[&](uint64_t)->std::optional<std::pair<uint8_t,uint32_t>>{++calls;return std::make_pair(uint8_t(1),uint32_t(0));};
     text=runp(pcmd,pc);CHECK(calls==2&&has(text,"posts_held=no")&&has(text,"answer=1")&&has(text,"gate_refused=5->5")&&has(text,"result=allowed"));
     // A 0 without the gate's counter moving is not the gate's.
     pc.check=[&](uint64_t)->std::optional<std::pair<uint8_t,uint32_t>>{++calls;return std::make_pair(uint8_t(0),uint32_t(2));};
     CHECK(has(runp(pcmd,pc),"result=refused (not by the gate)"));
     pc.check=[&](uint64_t)->std::optional<std::pair<uint8_t,uint32_t>>{++calls;return std::nullopt;};CHECK(has(runp(pcmd,pc),"result=unavailable"));
     // Refused before any call: no check, a record not on a post, a slot of another carrier type, unreadable slot, record not in use.
     calls=0;CHECK(has(runp(pcmd,PostCheck{}),"can-move check is unavailable"));
     pc.check=[&](uint64_t)->std::optional<std::pair<uint8_t,uint32_t>>{++calls;return std::make_pair(uint8_t(1),uint32_t(0));};
     m.put(a+0x90,OtherSlot);CHECK(has(runp(pcmd,pc),"not a MULE post slot (carrier type 1)")&&calls==0);
     m.put(a+0x90,uint64_t(0));CHECK(has(runp(pcmd,pc),"the post's slot is unreadable")&&calls==0);m.put(a+0x90,PostSlot);
     m.put(a+0x80,uint8_t(1));CHECK(has(runp(pcmd,pc),"not on a MULE post carrier")&&calls==0);m.put(a+0x80,uint8_t(9));
     CHECK(has(runp(*parse("wcargo postcheck 5 t",std::string("t")),pc),"the record is not in use")&&calls==0);
     {Memory n;n.put(Memory::Manager,uint64_t(0));n.lines.clear();postCheck(n.s,Memory::Manager,Memory::Vtable,pcmd,pc,n.log());CHECK(has(n.end(),"cargo manager unreadable")&&calls==0);}}
}
static void fitCodeTest(){
    // The fit test's head on the Xbox build: the same bytes but for the stack-probe call's displacement, which is that build's own.
    namespace cp=mod::codepins;
    auto img=std::make_unique<mod::fakexbox::Image>();img->put(mod::worldlab::fitCode());
    CHECK(cp::check(img->sampler,mod::worldlab::fitCode()).empty());
    const uint64_t at=img->build(mod::worldlab::FitRva);
    img->mem[at+7]^=0x55;CHECK(cp::check(img->sampler,mod::worldlab::fitCode()).empty());   // the probe's displacement is free
    img->mem[at+7]^=0x55;img->mem[at+11]^=1;CHECK(!cp::check(img->sampler,mod::worldlab::fitCode()).empty());
    img->mem[at+11]^=1;img->mem[at+1]^=1;CHECK(!cp::check(img->sampler,mod::worldlab::fitCode()).empty());
    CHECK(mod::worldlab::fitCode().size()==1);
}
int main(){fitCodeTest();
    mulefixVerb();muleCensus();postsCensus();parsing();recDump();census();censusRefusals();generatorsAndCounter();tagging();gathering();taking();
    if(failures){std::fprintf(stderr,"%u worldlab oracle failures\n",failures);return 1;}
    std::puts("worldlab tests passed");return 0;
}
