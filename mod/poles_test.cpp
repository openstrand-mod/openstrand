// A camp's scan poles left silent (poles.h): the pins, the detour through a fake code space, and what it takes at the entry.
#include "codepatch_fake.h"
#include "fakexbox.h"
#include "poles.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include "../common/test_support.h"
using namespace mod::poles;
static const auto& Entry=SteamEntry;
int main(){
    const uint64_t base=0x140000000;std::map<uint64_t,uint8_t> mem;
    for(const auto& p:pins())for(size_t i=0;i<p.bytes.size();++i)mem[base+p.rva+i]=p.bytes[i]<0?uint8_t(0x5a):uint8_t(p.bytes[i]);
    mod::discovery::Sampler s([&](uint64_t a,void* out,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}return true;},base);
    s.sections={{base+0x2b00000,0x200000,true}};
    CHECK(mod::codepins::check(s,pins()).empty());
    mem[base+Alarm+20]^=1;CHECK(mod::codepins::check(s,pins()).empty());mem[base+Alarm+20]^=1;   // where a global lies is no part of the function
    mem[base+Alarm+14]^=1;CHECK(!mod::codepins::check(s,pins()).empty());mem[base+Alarm+14]^=1;
    for(size_t i=0;i<Entry.size();++i)CHECK(int16_t(Entry[i])==pins()[0].bytes[i]);
    mod::codepatch::MapMemory code(mem);mod::hotload::PatchTable table;mod::codepatch::Group g("poles",code,table);mod::codepatch::Arena arena(code,0);
    uint64_t entry=0;std::string why;const auto before=mem;constexpr uint64_t Hook=0x7ff600001000;
    code.failAt=0;CHECK(!installOn(g,code,arena,base,Hook,entry,why)&&mem==before&&!entry);   // a refused write changes nothing
    code.failAt=-1;code.writes=0;why.clear();CHECK(installOn(g,code,arena,base,Hook,entry,why)&&why.empty()&&entry);
    uint64_t target=0;uint8_t head[12];for(size_t i=0;i<12;++i)head[i]=mem[base+Alarm+i];std::memcpy(&target,head+2,8);
    CHECK(head[0]==0x48&&head[1]==0xb8&&target==Hook&&head[10]==0xff&&head[11]==0xe0);
    CHECK(mem[base+Alarm+Entry.size()]==0x48&&mem[base+Alarm+Entry.size()+1]==0x8b);           // the rest of the function untouched
    const auto* t=reinterpret_cast<const uint8_t*>(entry);uint64_t back=0;std::memcpy(&back,t+Entry.size()+6,8);
    CHECK(std::memcmp(t,Entry.data(),Entry.size())==0&&t[Entry.size()]==0xff&&back==base+Alarm+Entry.size());
    CHECK(g.restore()&&mem==before);
    mem[base+Alarm+3]^=1;uint64_t e2=1;CHECK(!installOn(g,code,arena,base,1,e2,why)&&why.find("differs")!=std::string::npos&&!e2);mem[base+Alarm+3]^=1;
    // The Xbox app's build: its own opening, one byte longer, and the way back after it. The pinned build's bytes there are refused.
    {auto img=std::make_unique<mod::fakexbox::Image>();CHECK(!mod::codepins::check(img->sampler,pins()).empty());img->put(pins());CHECK(mod::codepins::check(img->sampler,pins()).empty());
        for(size_t i=0;i<XboxEntry.size();++i)CHECK(int16_t(XboxEntry[i])==pins()[0].builds[0].bytes[i]);
        std::map<uint64_t,uint8_t> at;const uint64_t site=img->sampler.base+Alarm;for(size_t i=0;i<XboxEntry.size()+8;++i)at[site+i]=img->mem.at(site-img->at_+i);
        mod::codepatch::MapMemory xc(at);mod::hotload::PatchTable xt;mod::codepatch::Group xg("poles",xc,xt);mod::codepatch::Arena xa(xc,0);uint64_t e=0;std::string no;
        CHECK(installOn(xg,xc,xa,img->sampler.base,Hook,e,no)&&no.empty()&&e);const auto* x=reinterpret_cast<const uint8_t*>(e);uint64_t to=0;std::memcpy(&to,x+XboxEntry.size()+6,8);
        CHECK(std::memcmp(x,XboxEntry.data(),XboxEntry.size())==0&&to==site+XboxEntry.size());CHECK(xg.restore());}
    quiet(true);quiet(false);CHECK(!installed()&&counts().calls==0);uninstall();
    if(!failures)std::puts("scan pole checks passed");
    return failures?1:0;
}
