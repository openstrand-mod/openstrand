// What the MULEs of the world come to know of a player they leave alone (muletold.h): which notices of which store, the pins, the detour's bytes.
#include "codepatch_fake.h"
#include "fakexbox.h"
#include "muletold.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include "../common/test_support.h"
using namespace mod::muletold;
int main(){
    const uint64_t base=0x140000000;std::map<uint64_t,uint8_t> mem;
    for(const auto& p:pins())for(size_t i=0;i<p.bytes.size();++i)mem[base+p.rva+i]=p.bytes[i]<0?uint8_t(0x5a):uint8_t(p.bytes[i]);
    mod::discovery::Sampler s([&](uint64_t a,void* out,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}return true;},base);
    s.sections={{base+0x2e00000,0x200000,true}};
    CHECK(mod::codepins::check(s,pins()).empty());
    mem[base+Insert+17]^=1;CHECK(!mod::codepins::check(s,pins()).empty());mem[base+Insert+17]^=1;
    for(size_t i=0;i<Entry.size();++i)CHECK(int16_t(Entry[i])==pins()[0].bytes[i]);
    mod::codepatch::MapMemory code(mem);mod::hotload::PatchTable table;mod::codepatch::Group g("muletold",code,table);mod::codepatch::Arena arena(code,0);
    uint64_t entry=0;std::string why;const auto before=mem;constexpr uint64_t Hook=0x7ff600001000;
    code.failAt=0;CHECK(!installOn(g,code,arena,base,Hook,entry,why)&&mem==before&&!entry);   // a refused write changes nothing
    code.failAt=-1;code.writes=0;why.clear();CHECK(installOn(g,code,arena,base,Hook,entry,why)&&why.empty()&&entry);
    uint64_t target=0;uint8_t head[12];for(size_t i=0;i<12;++i)head[i]=mem[base+Insert+i];std::memcpy(&target,head+2,8);
    CHECK(head[0]==0x48&&head[1]==0xb8&&target==Hook&&head[10]==0xff&&head[11]==0xe0);
    CHECK(mem[base+Insert+Entry.size()]==0x48&&mem[base+Insert+Entry.size()+1]==0x8b&&mem[base+Insert+Entry.size()+2]==0xfa);   // the rest of the function untouched
    const auto* t=reinterpret_cast<const uint8_t*>(entry);uint64_t back=0;std::memcpy(&back,t+Entry.size()+6,8);
    CHECK(std::memcmp(t,Entry.data(),Entry.size())==0&&t[Entry.size()]==0xff&&back==base+Insert+Entry.size());
    CHECK(g.restore()&&mem==before);
    mem[base+Insert+3]^=1;uint64_t e2=1;CHECK(!installOn(g,code,arena,base,1,e2,why)&&why.find("differs")!=std::string::npos&&!e2);mem[base+Insert+3]^=1;
    // The Xbox app's build: its own instructions at the entry, taken whole and put back.
    {auto img=std::make_unique<mod::fakexbox::Image>();CHECK(!mod::codepins::check(img->sampler,pins()).empty());
     img->bytes(img->build(Insert),pins()[0].builds[0].bytes);CHECK(mod::codepins::check(img->sampler,pins()).empty());
     CHECK(&entryOf(img->sampler.base)==&EntryXbox&&&entryOf(mod::ImageBase(base,nullptr))==&Entry);
     for(size_t i=0;i<EntryXbox.size();++i)CHECK(int16_t(EntryXbox[i])==pins()[0].builds[0].bytes[i]);
     const uint64_t site=img->sampler.base+Insert;std::map<uint64_t,uint8_t> xm;for(size_t i=0;i<32;++i)xm[site+i]=i<EntryXbox.size()?EntryXbox[i]:0xcc;
     mod::codepatch::MapMemory xc(xm);mod::hotload::PatchTable xt;mod::codepatch::Group xg("muletold",xc,xt);mod::codepatch::Arena xa(xc,0);uint64_t e=0;std::string w;const auto was=xm;
     CHECK(installOn(xg,xc,xa,img->sampler.base,Hook,e,w)&&e&&std::memcmp(reinterpret_cast<const void*>(e),EntryXbox.data(),EntryXbox.size())==0&&xm[site]==0x48&&xm[site+1]==0xb8&&xm[site+12]==0xcc);
     CHECK(xg.restore()&&xm==was);}
    // Which notices are held back: those about the porter, in the stores named, and only while some are named.
    constexpr uint64_t A=0x20000000,B=0x30000000;
    CHECK(!held(A+ListsAt,0x01));
    hold({A});CHECK(held(A+ListsAt,0x01)&&held(A+ListsAt,0x57)&&held(A+ListsAt,0x5d)&&held(A+ListsAt,0x33)&&held(A+ListsAt,0x54));
    CHECK(!held(B+ListsAt,0x01)&&!held(A,0x01));                                              // a job's own enemy, a BT: as the game does it
    for(uint8_t k:OwnKinds)CHECK(!held(A+ListsAt,k));                                          // his own search for him
    CHECK(!held(A+ListsAt,0x5b)&&!held(A+ListsAt,0x87)&&!held(A+ListsAt,0x35)&&!held(A+ListsAt,0x51)&&!held(A+ListsAt,0x84));   // timefall, a BT near, a friend's noise, a blow, a gazer's
    hold({});CHECK(!held(A+ListsAt,0x01));
    CHECK(!installed()&&counts().calls==0&&counts().held==0);uninstall();
    if(!failures)std::puts("what MULEs are told: checks passed");
    return failures?1:0;
}
