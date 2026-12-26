#include "jobsaves.h"
#include "../common/test_support.h"
#include <memory>
using namespace mod::jobsaves;
namespace M=mod::game::DSBaggage2Manager;namespace B=mod::game::DSBaggage2;
int main(){
    std::vector<uint8_t> t(size_t(M::RecordCount)*M::RecordStride);
    const auto at=[&](unsigned i){return t.data()+size_t(i)*M::RecordStride;};
    const auto put=[&](unsigned i,uint64_t handle){const uint64_t item=0x1000;std::memcpy(at(i)+B::Handle,&handle,8);std::memcpy(at(i)+B::Item,&item,8);at(i)[B::Where]=1;};
    for(unsigned i=0;i<20;++i)put(i,100+i);
    auto k=std::make_unique<Kept>();
    unsigned same=0;for(unsigned i=0;i<M::RecordCount;++i)same+=k->instead(t.data(),at(i))==at(i);CHECK(same==M::RecordCount);   // no job: every record is written as it is
    k->now({{3,103},{7,107},{M::RecordCount,5}});CHECK(k->has(3,103)&&!k->has(3,104)&&!k->has(4,104)&&!k->has(5,0)&&!k->has(M::RecordCount,5));
    unsigned other=0;for(unsigned i=0;i<M::RecordCount;++i){const auto* r=k->instead(t.data(),at(i));if(r!=at(i)){++other;CHECK((i==3||i==7)&&freeRecord(r));}}CHECK(other==2);
    put(3,555);CHECK(k->instead(t.data(),at(3))==at(3));                      // its place used again is his own cargo
    k->now({{7,107},{3,555}});CHECK(k->instead(t.data(),at(3))!=at(3));k->now({{7,107}});CHECK(k->instead(t.data(),at(3))==at(3)&&k->instead(t.data(),at(7))!=at(7));
    k->now({});CHECK(k->size()==0&&k->instead(t.data(),at(7))==at(7));        // the run is over
    CHECK(k->instead(t.data()+1,at(7))==at(7)&&k->instead(at(8),at(7))==at(7));   // not one of the table's
    k->now({{7,107}});for(unsigned i=0;i<M::RecordCount;++i)put(i,100+i);CHECK(k->instead(t.data(),at(7))==at(7));   // no free one: as it is
    CHECK(!freeRecord(at(7)));std::memset(at(9),0,M::RecordStride);CHECK(freeRecord(at(9))&&k->instead(t.data(),at(7))==at(9));at(9)[B::Where]=2;CHECK(!freeRecord(at(9)));
    if(!failures)std::puts("jobsaves: a run's crates are written as nothing, everything else as it is");
    return failures?1:0;
}
