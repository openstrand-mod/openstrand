// The optional ENVIRONMENT sample (host -> guest): wire round trip, ranges and reserved fields.
#include "../core.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
using namespace ds;
namespace {
Protection protection;unsigned failures=0;
void check(bool ok,const char* name){if(!ok){std::fprintf(stderr,"FAIL %s\n",name);++failures;}}
void parser() {
    Packet p;p.kind=Kind::Environment;p.t0=EnvironmentDayMs-1;p.sequence=1;Packet q;
    auto bytes=encode(p);check(decode(bytes.data(),bytes.size(),q)==Error::None&&q.t0==EnvironmentDayMs-1&&q.kind==Kind::Environment,"environment_roundtrip");
    p.t0=EnvironmentDayMs;bytes=encode(p);check(decodeForTest(bytes.data(),bytes.size(),q,protection)==Error::Range,"environmentRange");
    p.t0=0;
    {   // rain rides in t1: bit 32 + int16 thousandths; other t1 bits are reserved; |rain| <= 2.5
        Packet r=p;r.t1=(uint64_t(1)<<32)|uint16_t(int16_t(-1750));auto b=encode(r);
        check(decodeForTest(b.data(),b.size(),q,protection)==Error::None,"environment_rain_roundtrip");
        check((q.t1>>32)==1&&std::abs(int16_t(uint16_t(q.t1&0xffffu))/1000.f+1.75f)<0.001f,"environment_rain_value");
        r.t1=(uint64_t(1)<<32)|uint16_t(int16_t(2500));b=encode(r);check(decodeForTest(b.data(),b.size(),q,protection)==Error::None,"environment_rain_limit");
        r.t1=(uint64_t(1)<<32)|uint16_t(int16_t(-2600));b=encode(r);check(decodeForTest(b.data(),b.size(),q,protection)==Error::Range,"environmentRange");
        r.t1=(uint64_t(1)<<33)|5;b=encode(r);check(decodeForTest(b.data(),b.size(),q,protection)==Error::Reserved,"reserved");
        r.t1=5;b=encode(r);check(decodeForTest(b.data(),b.size(),q,protection)==Error::Reserved,"reserved");}   // rain bits without the rain flag
    for(unsigned field=0;field<9;++field){Packet bad=p;if(field==0)bad.t1=1;if(field==1)bad.t2=1;if(field==2)bad.state.position[0]=1;if(field==3)bad.state.flags=1;
        if(field==4)bad.state.action=1;
        if(field==5)bad.state.velocity[2]=1;
        if(field==6)bad.state.yaw=1;
        if(field==7)bad.state.health=0;
        if(field==8)bad.byeReason=1;
        bytes=encode(bad);check(decode(bytes.data(),bytes.size(),q)==Error::Reserved,"environment_reserved");}
    // Every time of day either decodes to itself or is refused as out of range, over a spread of values.
    for(uint64_t i=0;i<20000;++i){Packet x;x.kind=Kind::Environment;x.t0=(i*1009*7919)%(EnvironmentDayMs*2ULL);
        auto raw=encode(x);Packet decoded;
        check(decodeForTest(raw.data(),raw.size(),decoded,protection)==(x.t0<EnvironmentDayMs?Error::None:Error::Range)&&(x.t0>=EnvironmentDayMs||decoded.t0==x.t0),"environment_fuzz_range");}
}
}
int main(int argc,char** argv){
    std::string mutant=argc>1?argv[1]:"";
#define MUTATE(name) if(mutant==#name)protection.name=false
    MUTATE(environmentRange);
#undef MUTATE
    parser();
    std::printf("environment core failures=%u\n",failures);return failures?1:0;
}
