// The native body lookup must refuse an observation whose entity has since gone or changed class; the Xbox app's build
// makes two controller calls by hand (SetEngine, SetController) and finds the body through the model; every pin has its
// place and bytes in that build (the map's hand sites as the hints give them).
#include "drivenative.h"
#include "drivepins.h"
#include "fakexbox.h"
#include "../common/test_support.h"
#include <cstring>
#include <vector>
using namespace mod::drivenative;
namespace {
// The hand-placed sites of the driven follower's rows (structmap hints): inlined code and moved instructions.
std::vector<mod::fakexbox::Site> sites(){
    return {{0x2f5a310,0x2f45990,24},{0x2f6f4a0,0x34a3081,24},{0x2f5a678,0x3492277,19},{0x242d660,0x3492333,24},
            {0x2f5a65a,0x3492249,20},{0x2f5a68b,0x349228a,14},{0x2f5a6b2,0x34922b1,25},{0x1c43e24,0x23f9c26,24},
            {0x1c34496,0x1ca705f,11},{0x1c344b5,0x1ca707c,5},
            {0x2f7c74a,0x34dd7d5,7},{0x2f7c751,0x34dd7e3,4}};
}
}
int main(){
    Api api;bool live=true;std::vector<int> calls;int index=-1;
    api.alive=[&](uint64_t e,uint8_t kind){calls.push_back(1);return live&&e==0x10000&&kind==2;};
    auto native=[&](uint64_t e,int* idx){calls.push_back(2);CHECK(e==0x10000);*idx=3;return uint64_t(0x20000);};
    CHECK(firstInstance(api,0x10000,2,&index,native)==0x20000&&index==3);
    CHECK(calls==std::vector<int>({1,2}));
    calls.clear();live=false;index=-1;
    CHECK(firstInstance(api,0x10000,2,&index,native)==0&&index==-1);
    CHECK(calls==std::vector<int>({1}));
    calls.clear();live=true;
    CHECK(firstInstance(api,0x10000,1,&index,native)==0&&calls==std::vector<int>({1}));
    api.alive={};calls.clear();CHECK(firstInstance(api,0x10000,2,&index,native)==0&&calls.empty());

    // The body through the model (entity +0xb8): no model, no call and the index left; a model, its first instance.
    {uint64_t model=0;int idx=7;unsigned n=0;
     auto read=[&](uint64_t a,uint64_t& v){CHECK(a==0x5000+0xb8);v=model;return true;};
     auto first=[&](uint64_t m,int* i){++n;CHECK(m==0x7000);*i=2;return uint64_t(0x9000);};
     CHECK(viaModel(0x5000,&idx,read,first)==0&&n==0&&idx==7);
     model=0x7000;CHECK(viaModel(0x5000,&idx,read,first)==0x9000&&n==1&&idx==2);
     CHECK(viaModel(0x5000,&idx,[](uint64_t,uint64_t&){return false;},first)==0&&n==1);}

    // Which build makes the calls by hand.
    CHECK(byHand("xbox"));CHECK(!byHand(""));CHECK(!byHand("epic"));

    // SetEngine by hand: on 2 -> 3, flags (f & ~2) | 1; off 3 -> 2, (f & ~1) | 2 without 0x20; through an addref'd copy.
    {alignas(16) uint8_t ctl[0x200]{};alignas(16) uint8_t vehicle[0x800]{};
     const uint64_t handle=reinterpret_cast<uint64_t>(vehicle)+0x20;std::memcpy(ctl,&handle,8);
     auto state=[&]{uint32_t v;std::memcpy(&v,ctl+CtlState,4);return v;};auto setState=[&](uint32_t v){std::memcpy(ctl+CtlState,&v,4);};
     auto flags=[&]{uint32_t v;std::memcpy(&v,vehicle+0x564,4);return v;};auto setFlags=[&](uint32_t v){std::memcpy(vehicle+0x564,&v,4);};
     std::vector<int> seen;
     auto addRef=[&](uint64_t* h){seen.push_back(1);CHECK(h[0]==handle&&h[1]==0&&h[2]==0);};
     auto release=[&](uint64_t* h){seen.push_back(2);CHECK(h[0]==handle);};
     const uint64_t c=reinterpret_cast<uint64_t>(ctl);
     setState(2);setFlags(0x22);engineByHand(c,true,addRef,release);
     CHECK(state()==3&&flags()==0x21&&seen==std::vector<int>({1,2}));
     seen.clear();engineByHand(c,true,addRef,release);   // already on: nothing
     CHECK(state()==3&&flags()==0x21&&seen.empty());
     setFlags(0x25);engineByHand(c,false,addRef,release);
     CHECK(state()==2&&flags()==0x6&&seen==std::vector<int>({1,2}));
     seen.clear();setState(5);engineByHand(c,false,addRef,release);
     CHECK(state()==5&&flags()==0x6&&seen.empty());
     // a handle that let go while being copied: the state moves, no flags written, the copy still released
     setState(2);seen.clear();
     engineByHand(c,true,[&](uint64_t* h){seen.push_back(1);h[0]=0;},[&](uint64_t*){seen.push_back(2);});
     CHECK(state()==3&&flags()==0x6&&seen==std::vector<int>({1,2}));
     // no handle at all: the state only
     const uint64_t none=0;std::memcpy(ctl,&none,8);setState(2);seen.clear();engineByHand(c,true,addRef,release);
     CHECK(state()==3&&seen.empty());}

    // SetController by hand: an addref'd temporary {vehicle+0x20, 0, 0}, its address and the input passed.
    {std::vector<int> seen;uint64_t* addrefd=nullptr;
     controllerByHand(0x123420,0x5530,[&](uint64_t* h){seen.push_back(1);addrefd=h;CHECK(h[0]==0x123420&&h[1]==0&&h[2]==0);},
                      [&](uint64_t* h,uint64_t input){seen.push_back(2);CHECK(h==addrefd&&h[0]==0x123420&&input==0x5530);});
     CHECK((seen==std::vector<int>({1,2})));}

    // Every row of the driven follower has its place and its own bytes in the Xbox app's build.
    {mod::fakexbox::Image img(sites());
     for(auto* t:{&mod::drivepins::controller(),&mod::drivepins::lite(),&mod::drivepins::npcBits(),&mod::drivepins::body(),&mod::drivepins::teleport()})
         img.put(*t);
     for(auto* t:{&mod::drivepins::controller(),&mod::drivepins::lite(),&mod::drivepins::npcBits(),&mod::drivepins::body(),&mod::drivepins::teleport()}){
         const std::string why=mod::codepins::check(img.sampler,*t);
         if(!why.empty())std::printf("xbox: %s\n",why.c_str());
         CHECK(why.empty());}
     CHECK(img.build(0x2f5a310)==0x2f45990&&img.build(0x2f5a65a)==0x3492249);}
    // SetDriver's NPC bits: the Xbox build puts the hub load between the load of +0x898 and the or, so the pinned bytes are not there.
    {mod::fakexbox::Image img(sites());
     const auto& row=mod::drivepins::npcBits()[0];
     CHECK(row.rva==0x2f7c74a&&img.build(0x2f7c74a)==0x34dd7d5);
     img.bytes(img.build(row.rva),row.bytes);
     CHECK(!mod::codepins::compare(img.sampler,row).empty());   // the pinned bytes: refused on Xbox
     img.put(row);
     CHECK(mod::codepins::compare(img.sampler,row).empty());}
    // The pinned bytes where the build has its own: refused (the Xbox rows are what is compared there).
    {mod::fakexbox::Image img(sites());
     for(const auto& p:mod::drivepins::controller())img.bytes(img.build(p.rva),p.bytes);
     CHECK(!mod::codepins::check(img.sampler,mod::drivepins::controller()).empty());}
    return failures?1:0;
}
