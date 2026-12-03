#include "recprobe.h"
#include <cstdio>
#include <cstring>
#include <string>
using namespace mod::recprobe;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"recprobe oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
int main(){
    const std::string s="t1";
    auto r=parse("rec 12 t1",s);CHECK(r&&!r->write&&r->index==12);
    CHECK(!parse("rec 12 t2",s)&&!parse("rec 12",s)&&!parse("rec 7832 t1",s)&&!parse("rec -1 t1",s)&&!parse("rec 1 2 t1",s));
    auto w=parse("field 3 0x21 u8 10 t1",s);CHECK(w&&w->write&&w->index==3&&w->offset==0x21&&w->type==Type::U8&&w->value==10);
    auto f=parse("field 3 48 f32 0.5 t1",s);CHECK(f&&f->offset==0x30&&f->type==Type::F32&&f->real==0.5f);
    auto q=parse("field 3 0x18 u64 0x123456789 t1",s);CHECK(q&&q->value==0x123456789ull);
    // Bounds: below +18 (vtable, header), past the record, a value too wide for its type, a bad type or number.
    CHECK(!parse("field 3 0x10 u32 1 t1",s)&&!parse("field 3 0x23e u32 1 t1",s)&&!parse("field 3 0x239 u64 1 t1",s)&&!parse("field 3 0x240 u8 1 t1",s));
    CHECK(!parse("field 3 0x21 u8 256 t1",s)&&!parse("field 3 0x30 u32 0x100000000 t1",s));
    CHECK(parse("field 3 0x23c u32 1 t1",s)&&parse("field 3 0x238 u64 1 t1",s));
    CHECK(!parse("field 3 0x21 i8 1 t1",s)&&!parse("field 3 0x21 u8 x t1",s)&&!parse("field 3 0x30 f32 nan t1",s)&&!parse("field 3 0x30 f32 1e12 t1",s));
    auto mv=parse("move 7 1054.5 412.75 143.6 t1",s);CHECK(mv&&mv->move&&!mv->write&&mv->index==7&&mv->at[0]==1054.5&&mv->at[2]==143.6);
    CHECK(!parse("move 7 1 2 t1",s)&&!parse("move 7 1 2 nan t1",s)&&!parse("move 7 1 2 3e7 t1",s)&&!parse("move 7832 1 2 3 t1",s));
    uint8_t rec[RecordSize]{};uint64_t handle=0xabc;std::memcpy(rec+0x18,&handle,8);rec[0x20]=7;rec[0x21]=2;float amount=40,life=900;
    std::memcpy(rec+0x100,&amount,4);std::memcpy(rec+0x30,&life,4);
    auto d=dump(rec,5,40);
    CHECK(d.find("CARGO rec 5 ")==0&&d.find("handle=0xabc")!=std::string::npos&&d.find("loc=2 kind=7")!=std::string::npos
          &&d.find("amount=40 itemAmount=40")!=std::string::npos&&d.find("life=900,0")!=std::string::npos);
    if(failures){std::fprintf(stderr,"%u recprobe oracle failures\n",failures);return 1;}
    std::puts("recprobe tests passed");return 0;
}
