// The answer guard (answerguard.h): which events are dropped and what that does to the game's reader, on a fake reader; and
// the install check on both builds' fake memory. One mutant per protection.
#include "answerguard.h"
#include "gamelayout.h"
#include "xboxpins_test.h"
#include <array>
#include <cstring>
#include <iostream>
#include "../common/test_support.h"
using namespace mod::answerguard;
namespace reader=mod::game::AnswerReader;
namespace {
struct Reader {
    std::array<uint8_t,0x60> b{};
    Reader(int32_t depth,int32_t skip){put(reader::Depth,depth);put(reader::Skip,skip);}
    template<class T> void put(uint64_t at,T v){std::memcpy(b.data()+at,&v,sizeof v);}
    int32_t skip() const {int32_t v;std::memcpy(&v,b.data()+reader::Skip,4);return v;}
};
constexpr uint64_t End=reader::Vtable+reader::ObjectEndSlot,Value=reader::Vtable+reader::ValueSlot;
std::string check(bool xbox,const std::function<void(mod::fakexbox::Image&,uint64_t)>& change={}){
    mod::fakexbox::Image img;const uint64_t shift=xbox?mod::fakexbox::Shift:0;
    for(const auto& p:pinTable())img.bytes(p.rva+shift,xbox?p.builds.at(0).bytes:p.bytes);
    auto slot=[&](uint64_t at,uint64_t fn){const uint64_t v=img.at_+fn+shift;for(int i=0;i<8;++i)img.mem[at+shift+i]=uint8_t(v>>(8*i));};
    slot(End,pinTable()[0].rva);slot(Value,pinTable()[1].rva);
    if(change)change(img,shift);
    if(!xbox)img.sampler.base=mod::image::Base(img.at_);
    return verify(img.sampler);
}
}
int main(){try{
    // inside an object: the game's handler runs, the reader is untouched
    {Reader r(1,0);const auto was=r.b;REQUIRE(!stray(r.b.data()));REQUIRE(r.b==was);}
    // skipping already (an object it has no field for): the game's own early return
    {Reader r(0,3);REQUIRE(!stray(r.b.data()));REQUIRE(r.skip()==3);}
    REQUIRE(dropped()==0);
    // an event with nothing open (after the outermost object, or before any): dropped once, the reader skips what follows, however deep it nests
    {Reader r(0,0);REQUIRE(stray(r.b.data()));REQUIRE(r.skip()>1000000);REQUIRE(!stray(r.b.data()));}
    REQUIRE(dropped()==1);
    // a count below zero is no stack either
    {Reader r(-1,-1);REQUIRE(stray(r.b.data()));REQUIRE(dropped()==2);}

    REQUIRE(mod::xboxpins::problems(pinTable()).empty());REQUIRE(mod::xboxpins::withXbox(pinTable())==2);
    for(bool x:{false,true}){
        REQUIRE(check(x).empty());
        for(uint64_t slot:{End,Value})REQUIRE(!check(x,[&](auto& i,uint64_t shift){i.mem[slot+shift]^=1;}).empty());   // another mod's hook is left alone
        for(const auto& p:pinTable())REQUIRE(!check(x,[&](auto& i,uint64_t shift){i.mem[p.rva+shift+3]^=1;}).empty());
    }
    std::cout<<"answerguard: dropped events and the install check on both builds passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
