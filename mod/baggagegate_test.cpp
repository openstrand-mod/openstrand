// The baggage can-move gate (baggagegate.h): the rule, the pins over fake memory and the detour's patch through a fake code space.
#include "baggagegate.h"
#include "codepatch_fake.h"
#include "fakexbox.h"
#include <memory>
#include <cstdio>
#include <cstring>
#include <map>
#include "../common/test_support.h"
using namespace mod::baggagegate;
int main(){
    // The rule: a move into a MULE only when that MULE is a puppet here; into a MULE post only while this game follows MULEs and runs
    // none; never anything else; never with the key off.
    for(uint8_t c=0;c<32;++c){
        const bool other=c!=carrier::Mule&&c!=carrier::MulePost;
        if(other){for(int b=0;b<4;++b)CHECK(!refuse(true,c,b&1,b&2));continue;}
        for(int b=0;b<4;++b)CHECK(!refuse(false,c,b&1,b&2));   // the key off
    }
    CHECK(refuse(true,carrier::Mule,true,false)&&refuse(true,carrier::Mule,true,true));      // into a puppet: refused
    CHECK(!refuse(true,carrier::Mule,false,false));                                             // into a MULE this game runs
    CHECK(!refuse(true,carrier::Mule,false,true));                                              // even while it follows others (live ae8ma)
    CHECK(refuse(true,carrier::MulePost,false,true)&&refuse(true,carrier::MulePost,true,true)); // a post where this game runs no MULE
    CHECK(!refuse(true,carrier::MulePost,false,false));                                         // a post in a split camp: its MULEs deliver
    // While the game puts pieces back where they were (its menu's restore), nothing is refused: a piece out of every slot would have no place.
    CHECK(!refuse(true,carrier::Mule,true,true,true)&&!refuse(true,carrier::MulePost,false,true,true));
    // Which MULE: by the carrier component, zeros never match, at most PuppetsMax looked at.
    {   const uint64_t set[3]={0x7000,0x7100,0};
        CHECK(isPuppet(set,3,0x7100)&&!isPuppet(set,3,0x7200)&&!isPuppet(set,3,0)&&!isPuppet(set,0,0x7000)&&!isPuppet(nullptr,3,0x7000));
        std::vector<uint64_t> many(PuppetsMax+4,0x9000);many.back()=0x9100;
        CHECK(!isPuppet(many.data(),many.size(),0x9100)&&isPuppet(many.data(),many.size(),0x9000)); }
    CHECK(DstCarrierPtr==0x28&&ActorCarrierPtr==0xe58);
    CHECK(intoMule(8)&&intoMule(9)&&!intoMule(1)&&!intoMule(6)&&!intoMule(7)&&!intoMule(0xc));   // a Sam, a postbox, a terminal, the ground: never
    // The pins and the detour over a byte map.
    const uint64_t base=0x140000000;std::map<uint64_t,uint8_t> mem;
    for(const auto& p:pins())for(size_t i=0;i<p.bytes.size();++i)mem[base+p.rva+i]=uint8_t(p.bytes[i]);
    mod::discovery::Sampler s([&](uint64_t a,void* out,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(out)[i]=it->second;}return true;},base);
    s.sections={{base+0x2c00000,0x200000,true}};
    CHECK(mod::codepins::check(s,pins()).empty());
    mem[base+Check+13]^=1;CHECK(mod::codepins::check(s,pins()).find("differs")!=std::string::npos);mem[base+Check+13]^=1;
    // The entry the detour steals is the head of the pinned bytes (whole instructions: push r13 ends at 12).
    CHECK(Entry.size()==12);
    for(size_t i=0;i<Entry.size();++i)CHECK(int16_t(Entry[i])==pins()[0].bytes[i]);
    {   mod::codepatch::MapMemory code(mem);mod::hotload::PatchTable table;mod::codepatch::Group g("baggagegate",code,table);
        static uint8_t page[4096];mod::codepatch::Arena arena(code,0);(void)page;
        uint64_t entry=0;std::string why;const auto before=mem;
        code.failAt=0;CHECK(!installOn(g,code,arena,base,0x7ff600001000,entry,why)&&mem==before&&entry==0);   // a refused write changes nothing
        code.failAt=-1;code.writes=0;why.clear();
        CHECK(installOn(g,code,arena,base,0x7ff600001000,entry,why)&&why.empty()&&entry);
        std::vector<uint8_t> head(12);for(size_t i=0;i<12;++i)head[i]=mem[base+Check+i];
        CHECK(head[0]==0x48&&head[1]==0xb8&&head[10]==0xff&&head[11]==0xe0);                       // mov rax,hook ; jmp rax
        uint64_t target=0;std::memcpy(&target,&head[2],8);CHECK(target==0x7ff600001000);
        CHECK(mem[base+Check+12]==0x41&&mem[base+Check+13]==0x56);                                 // the rest of the function untouched
        const auto* t=reinterpret_cast<const uint8_t*>(entry);                                      // the trampoline: the stolen bytes, then a jump back
        CHECK(std::memcmp(t,Entry.data(),12)==0&&t[12]==0xff&&t[13]==0x25);
        uint64_t back=0;std::memcpy(&back,t+18,8);CHECK(back==base+Check+12);
        CHECK(g.restore()&&mem==before);
        mem[base+Check+3]^=1;uint64_t e2=1;CHECK(!installOn(g,code,arena,base,1,e2,why)&&why.find("differs")!=std::string::npos&&e2==0);mem[base+Check+3]^=1; }
    // The Xbox app's build: its own entry and reason store pass; the stolen 12 bytes are the same there; its store's rip operand
    // is at +2 of 6 bytes (read as the pinned build's +3 of 7 it reaches elsewhere).
    {   auto img=std::make_unique<mod::fakexbox::Image>();img->put(pins());
        const auto x=reasonStore("xbox"),p=reasonStore("");
        img->rip(ReasonStore,x.relOff,x.len,Reason,{0x89,0x3d});
        CHECK(mod::codepins::check(img->sampler,pins()).empty());
        CHECK(mod::codepins::reaches(img->sampler,"reason store",ReasonStore,x.relOff,x.len,Reason).empty());
        CHECK(!mod::codepins::reaches(img->sampler,"reason store",ReasonStore,p.relOff,p.len,Reason).empty());
        CHECK(p.relOff==3&&p.len==7&&reasonStore("epic").len==7);
        for(size_t i=0;i<Entry.size();++i)CHECK(int16_t(Entry[i])==pins()[0].builds[0].bytes[i]); }
    {   auto img=std::make_unique<mod::fakexbox::Image>();for(auto q:pins()){q.builds.clear();img->put(q);}
        CHECK(!mod::codepins::check(img->sampler,pins()).empty()); }
    CHECK(counts().checks==0&&!installed());
    if(!failures)std::puts("baggage gate checks passed");
    return failures?1:0;
}
