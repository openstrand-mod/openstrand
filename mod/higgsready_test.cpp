// Whether Higgs's unit is ready, answered for the one the mod loaded (higgsready.h).
#include "higgsready.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace mod;
int main(){
    testsup::Memory m;const uint64_t base=0x7ff700000000;discovery::Sampler s(m.reader(),image::Base(base));using namespace higgsready;
    const uint64_t higgs=base+0x2fb91c0,yes=base+0x18ea810;const uint8_t code[3]={0xb0,1,0xc3};
    m.put(base+HiggsUnitVtable+ReadySlot,higgs);m.put(base+CatcherUnitVtable+ReadySlot,yes);m.put_bytes(yes,code,3);
    CHECK(verify(s).empty());
    // The one the mod listed, none before that and none after it; the game's own never.
    CHECK(!ours(0)&&!ours(0x5000));own(0x5000);CHECK(ours(0x5000)&&!ours(0x6000)&&!ours(0));own(0);CHECK(!ours(0x5000)&&!ours(0));
    // Another table than the one known: left alone.
    m.put(yes,uint8_t(0x48));CHECK(!verify(s).empty());m.put(yes,uint8_t(0xb0));m.put(base+HiggsUnitVtable+ReadySlot,yes);CHECK(!verify(s).empty());m.put(base+HiggsUnitVtable+ReadySlot,higgs);CHECK(verify(s).empty());
    m.deny(base+CatcherUnitVtable+ReadySlot,8);CHECK(!verify(s).empty());
    bool threw=false;try{install(s);}catch(const std::exception&){threw=true;}CHECK(threw&&!installed());
    if(!failures)std::puts("higgsready tests passed");
    return failures?1:0;
}
