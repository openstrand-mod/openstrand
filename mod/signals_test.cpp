// Signals (signals.h): the read-only scan counter (refused unless it is this porter's) and the name tag's text.
#include "signals.h"
#include <cstdio>
#include <cstring>
#include <vector>
using namespace mod::signals;
unsigned failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"signals oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
int main(){
    const uint64_t base=0x10000,entity=base+0x1000,state=base+0x8000,other=base+0x400;
    std::vector<uint8_t> mem(0x12000);bool deny=false;
    mod::discovery::Sampler s{[&](uint64_t a,void* p,size_t n){if(deny||a<base||a-base>mem.size()||n>mem.size()-(a-base))return false;std::memcpy(p,mem.data()+(a-base),n);return true;},base};
    auto put=[&](uint64_t at,const void* v,size_t n){std::memcpy(mem.data()+(at-base),v,n);};
    auto put64=[&](uint64_t at,uint64_t v){put(at,&v,8);};auto put32=[&](uint64_t at,uint32_t v){put(at,&v,4);};
    {   // The scan counter: only from a state object that points back at this porter and has a plausible scan state.
        CHECK(!readScanCount(s,entity));
        put64(entity+PlayerState,state);put64(state+StateOwner,entity);put32(state+mod::game::DSPlayerInventoryComponent::ScanState,4);put32(state+mod::game::DSPlayerInventoryComponent::ScanCount,41);
        CHECK(readScanCount(s,entity)&&*readScanCount(s,entity)==41);
        put64(state+StateOwner,other);CHECK(!readScanCount(s,entity));put64(state+StateOwner,entity);
        put32(state+mod::game::DSPlayerInventoryComponent::ScanState,900);CHECK(!readScanCount(s,entity));put32(state+mod::game::DSPlayerInventoryComponent::ScanState,0);
        CHECK(!readScanCount(s,0));deny=true;CHECK(!readScanCount(s,entity));deny=false;
    }
    {   // The receiver and the name tag's text.
        Vitals v;v.blood=90;v.stamina=60;
        CHECK(label(u"Higgs",nullptr)==u"Higgs");CHECK(label(u"Higgs",&v)==u"Higgs  B90 S60");
        v.overloaded=true;v.unsteady=true;CHECK(label(u"Higgs",&v)==u"Higgs  B90 S60 heavy unsteady");
        Vitals part;part.stamina=5;CHECK(label(u"Higgs",&part)==u"Higgs  S5");
        Vitals none;CHECK(label(u"Higgs",&none)==u"Higgs");none.unsteady=true;CHECK(label(u"Higgs",&none)==u"Higgs unsteady");
        // The tag's text changes at most once every GapMs, whatever arrives; a new name at once.
        LabelPacer p;Vitals a;a.blood=100;a.stamina=100;unsigned changes=0;std::u16string was;uint64_t t=1000;
        for(int i=0;i<200;++i){a.stamina=uint8_t(100-i%100);auto now=p.text(t+=50,u"Higgs",&a);if(now!=was){++changes;was=now;}}
        CHECK(changes>=2&&changes<=1+200*50/LabelPacer::GapMs);
        a.stamina=40;CHECK(p.text(t+=LabelPacer::GapMs,u"Higgs",&a)==u"Higgs  B100 S40");
        CHECK(p.text(t+=50,u"Sam",&a)==u"Sam  B100 S40");
    }
    if(failures)return 1;
    std::puts("signals tests passed");return 0;
}
