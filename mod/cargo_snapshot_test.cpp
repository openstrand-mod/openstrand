// Read-only cargo research against fake memory: full table, failed pages, independent ids and exact log fields.
#include "cargo_snapshot.h"
#include "storycases.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
using namespace mod;
using namespace mod::cargosnapshot;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"cargosnapshot oracle line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)
struct Memory {
    static constexpr uint64_t Base=0x100000,Manager=Base+0x100,Vtable=0xabcdef,Item=Base+0x480000;
    std::vector<uint8_t> bytes=std::vector<uint8_t>(0x490000);
    std::vector<std::pair<uint64_t,size_t>> denied;
    discovery::Sampler s{[this](uint64_t a,void* out,size_t n){
        if(a<Base||a-Base>bytes.size()||n>bytes.size()-(a-Base))return false;
        for(auto [b,size]:denied)if(a<b+size&&b<a+n)return false;
        std::memcpy(out,bytes.data()+a-Base,n);return true;},Base};
    Memory(){put(Manager,Vtable);put(Item+0x34,uint32_t(0x12345678));}
    template<class T> void put(uint64_t a,T v){std::memcpy(bytes.data()+a-Base,&v,sizeof v);}
    static uint64_t at(unsigned index){return Manager+0x20+0x240ull*index;}
    void record(unsigned i){auto a=at(i);put(a+0x28,Item);put(a+0x18,uint64_t(0x1234000000000000ull+i));
        put(a+0x20,uint32_t(0x107));put(a+0xc8,uint32_t(0x42));put(a+0x84,uint32_t(100+i));put(a+0xf8,uint32_t(200+i));
        put(a+0x38,double(i));put(a+0x40,0.0);put(a+0x48,0.0);put(a+0xa0,int32_t(-1));}
    std::vector<std::string> run(Ask ask={},Context context={}){std::vector<std::string> lines;auto before=bytes;
        scan(s,Manager,Vtable,ask,context,[&](const std::string& l){lines.push_back(l);});
        CHECK(bytes==before);for(const auto& l:lines)CHECK(l.back()=='\n'&&std::count(l.begin(),l.end(),'\n')==1);return lines;}
};
static bool has(const std::string& s,const std::string& text){return s.find(text)!=std::string::npos;}
static void commands(){
    CHECK(parse("snapshot run42\n","run42")&&!parse("snapshot run42","run42")->area);
    CHECK(parse("snapshot 12.5 run42","run42")->area==12.5);CHECK(parse("snapshot 0 run42","run42")->area==0);
    for(const char* text:{"snapshot other","snapshot 1 other","snapshot","snapshot run42 extra","snapshot 1 run42 extra",
        "list 1 run42","snapshot -1 run42","snapshot nan run42","snapshot inf run42","snapshot 1.2.3 run42",
        "snapshot . run42","snapshot 1e999 run42"})CHECK(!parse(text,"run42"));
    CHECK(!parse("snapshot x",""));
}
static void counts(){for(unsigned n:{0u,511u,512u,4000u}){Memory m;for(unsigned i=0;i<n;++i)m.record(i);
    auto lines=m.run();CHECK(lines.size()==n+1);CHECK(has(lines.back(),"summary total="+std::to_string(n)+" no_id=0 distinct_ids="+std::to_string(n)));
    if(n&&lines.size()==n+1)CHECK(has(lines[n-1],"index="+std::to_string(n-1)+" slot/handle=0x"));}}
static void fields(){Memory m;for(unsigned i=0;i<4;++i)m.record(i);
    for(unsigned i=0;i<4;++i)m.put(Memory::at(i)+0x84,uint32_t(i<2?0x1fffff:0x55));
    auto a=Memory::at(0);m.put(a+0x20,uint32_t(0x207));m.put(a+0x38,1.26);m.put(a+0x40,2.36);m.put(a+0x48,3.46);
    m.put(a+0xb0,uint64_t(0x99));m.put(a+0xdc,uint8_t(3));m.put(a+0x104,uint8_t(2));m.put(a+0x204,uint32_t(0x800080));
    m.put(a+0x30,90.25f);m.put(a+0x34,80.5f);m.put(a+0x80,uint8_t(1));m.put(a+0x90,uint64_t(0x7788));
    m.put(Memory::at(1)+0x80,uint8_t(3));m.put(Memory::at(2)+0x80,uint8_t(7));
    // Detail fields are read even for an ordinary item with no mission.
    m.put(Memory::at(1)+0x104,uint8_t(8));m.put(Memory::at(1)+0x204,uint32_t(0xaabb));
    Context c;c.porters[0]=4;c.made=[](const cargo::Record& r){return r.index==0;};auto lines=m.run({},c);
    for(const char* text:{"slot/handle=0x1234000000000000","persistent=0x1fffff copy=0xc8","item_hash=0x42 item_id=0x12345678",
        "category=7 location=2 mission=0x99 unit=3 type=2 flags=0x800080","point=-1 kind=7 live=0x207",
        "position=1.3,2.4,3.5","life=90.2,80.5","carrier=porter index=4 carrier_type=1 holder=0x7788 mod=yes"})CHECK(has(lines[0],text));
    CHECK(has(lines[1],"type=8 flags=0xaabb"));CHECK(has(lines[1],"carrier=vehicle/truck"));CHECK(has(lines[1],"mod=?"));
    CHECK(has(lines[2],"carrier=storage/terminal"));
    CHECK(lines.back()=="CARGO snapshot summary total=4 no_id=2 distinct_ids=2 duplicate_ids=2 duplicates=[0x55:2,0x1fffff:2] unknown_ids=0 unreadable=0\n");
    m.denied={{Memory::Item+0x34,4}};lines=m.run();CHECK(has(lines[0],"item_id=?"));
    m.denied={{a+0x30,4}};lines=m.run();CHECK(lines.size()==5&&has(lines[0],"life=?,80.5"));
}
static void failuresAndBounds(){Memory m;for(unsigned i=0;i<4000;++i)m.record(i);
    // A genuinely inaccessible page inside a chunk: readable records before and after that chunk still appear.
    uint64_t page=(Memory::at(600)/4096)*4096;m.denied={{page,4096}};auto lines=m.run();
    CHECK(std::any_of(lines.begin(),lines.end(),[](const auto& l){return has(l,"index=600 unreadable skipped");}));
    CHECK(std::any_of(lines.begin(),lines.end(),[](const auto& l){return has(l,"index=3999 slot/handle=");}));
    CHECK(!std::any_of(lines.begin(),lines.end(),[](const auto& l){return has(l,"index=600 slot/handle=");}));
    Memory second;second.record(0);second.record(512);second.denied={{Memory::at(0)+0xf8,4}};lines=second.run();
    CHECK(lines.size()==3);CHECK(has(lines[0],"persistent=0x64 copy=?"));CHECK(has(lines[1],"index=512 slot/handle="));
    CHECK(has(lines.back(),"total=2 no_id=0 distinct_ids=2"));
    second.denied={{Memory::at(0)+0x84,4}};lines=second.run();CHECK(has(lines[0],"persistent=? copy=0xc8"));CHECK(has(lines.back(),"unknown_ids=1"));
    uint32_t value=0;auto reads=second.s.reads;
    CHECK(!cargo::readRecordField(second.s,Memory::Manager,cargo::MaxRecords,0,&value,4));
    CHECK(!cargo::readRecordField(second.s,Memory::Manager,0,0x23e,&value,4));
    CHECK(!cargo::readRecordField(second.s,UINT64_MAX-0x10,0,0,&value,4));
    CHECK(second.s.reads==reads);
    CHECK(cargo::readRecordField(second.s,Memory::Manager,cargo::MaxRecords-1,0x23c,&value,4));
    m.put(Memory::Manager,uint64_t(0));lines=m.run();CHECK(lines.size()==2&&has(lines.back(),"total=?"));
}
static void area(){Memory m;for(unsigned i=0;i<3;++i)m.record(i);
    m.put(Memory::at(1)+0x38,3.0);m.put(Memory::at(1)+0x48,4.0);m.put(Memory::at(2)+0x48,5.01);
    Context c;c.porter=std::array<double,3>{0,0,0};auto lines=m.run(Ask{5},c);
    CHECK(lines.size()==3&&has(lines.back(),"total=2 "));CHECK(has(lines[1],"index=1 "));
    lines=m.run(Ask{0},c);CHECK(lines.size()==2&&has(lines.back(),"total=1 "));
    lines=m.run(Ask{5});CHECK(lines.size()==2&&has(lines[0],"porter position unreadable")&&has(lines.back(),"total=?"));
}
static void provenance(){cargo::Record r;r.slot=17;r.index=1;r.hash=42;r.state=0x107;r.position={1,0,0};
    cargo::Sync sync;CHECK(!sync.mirrored(r));sync.expect({42,{1,0,0},99},100);sync.observe({r},{0,0,0},200);
    CHECK(sync.mirrored(r));auto other=r;other.hash=43;CHECK(!sync.mirrored(other));other=r;++other.index;CHECK(!sync.mirrored(other));
    storycases::Share share;storycases::Step step;orderload::Case item;item.tag.mission=10;item.tag.unit=2;step.make.push_back(item);
    storycases::Ops ops;ops.persist=[](const std::string&){return true;};ops.make=[](const orderload::Case&){return true;};
    r.mission=10;r.unit=2;CHECK(!share.made(r));CHECK(share.apply(step,ops));CHECK(share.made(r));++r.unit;CHECK(!share.made(r));
}
int main(){commands();counts();fields();failuresAndBounds();area();provenance();
    if(failures){std::fprintf(stderr,"%u cargosnapshot oracle failures\n",failures);return 1;}
    std::puts("cargo snapshot: ok");return 0;}
