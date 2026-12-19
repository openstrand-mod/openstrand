#include "worldcargo.h"
#include "fakexbox.h"
#include <cstdio>
#include <cstring>
#include "../common/test_support.h"
using namespace mod::worldcargo;
int main(){
    std::array<uint8_t,1024> memory{};auto put=[&](size_t at,auto n){std::memcpy(memory.data()+at,&n,sizeof n);};
    mod::discovery::Sampler m{[&](uint64_t at,void* out,size_t n){if(at<0x1000||at-0x1000+n>memory.size())return false;std::memcpy(out,memory.data()+at-0x1000,n);return true;},0};
    put(0x80+0x70,uint32_t(2));put(0x80+0x74,uint32_t(0x12345678));put(0x10+0x50,uint32_t(3));put(0x10+0x58,uint64_t(0x1200));put(0x200+2*0x20+0xc,uint32_t(777));
    const auto key=generatorKey(m,0x1010,0x1080);CHECK(key.uid==777&&key.seed==0x12345678);put(0x10+0x50,uint32_t(2));CHECK(!generatorKey(m,0x1010,0x1080).uid);CHECK(!generatorKey(m,0x9000,0x1080).uid);
    Guid g{};CHECK(id(g).empty());CHECK(guid("w00112233445566778899aabbccddeeff",g));CHECK(id(g)=="w00112233445566778899aabbccddeeff");
    CHECK(!guid("w00000000000000000000000000000000",g)&&!guid("w00112233445566778899AABBCCDDEEFF",g));
    Guid copy{};CHECK(tag(copy,g)&&copy==g);Guid different=g;different[0]=1;CHECK(!tag(copy,different)&&copy==g);
    const std::set<std::string> ids{id(g),"g111.4294967295"};
    CHECK(veto(true,ids,g)&&!veto(false,ids,g)&&!veto(true,{},g));CHECK(veto(true,ids,{},111,0xffffffff)&&!veto(true,ids,{},111,0xfffffffe));
    const auto a=scope("http://one","token"),b=scope("http://two","token");CHECK(a!=b&&a!=scope("http://one","other"));
    std::set<std::string> cache{"unchanged"};const auto text=encode(a,ids);CHECK(text.find("token")==std::string::npos);
    CHECK(!decode(text,b,cache)&&cache==std::set<std::string>{"unchanged"});CHECK(decode(text,a,cache)&&cache==ids);CHECK(!decode("{",a,cache)&&cache==ids);
    constexpr uint8_t create[]={0x4c,0x8b,0xdc,0x53,0x41,0x56,0x48,0x81,0xec,0x58,0x01,0x00,0x00};
    constexpr uint8_t gen[]={0x40,0x55,0x56,0x41,0x57,0x48,0x8d,0xac,0x24,0x30,0xfd,0xff,0xff};bool bad=false;
    mod::discovery::Sampler s{[&](uint64_t at,void* out,size_t n){if(n!=13)return false;if(at==CreateRva)std::memcpy(out,create,13);else if(at==GeneratorRva)std::memcpy(out,gen,13);else return false;if(bad)static_cast<uint8_t*>(out)[0]^=1;return true;},0};
    CHECK(verify(s).empty());bad=true;CHECK(!verify(s).empty());set(true,ids);uninstall();CHECK(!installed());
    // The Xbox app's build: its own entry bytes (16 stolen from the creator, whose 13th byte is inside an instruction), the
    // pinned build's refused there, and nothing read at the pinned build's bytes.
    { mod::fakexbox::Image img;img.put(createPin());img.put(generatorPin());
      CHECK(verify(img.sampler).empty());
      CHECK(stolen(img.sampler,createPin()).size()==16&&stolen(img.sampler,generatorPin()).size()==13);
      CHECK(stolen(s,createPin()).size()==13);                                             // the pinned build: 13
      mod::fakexbox::Image a;a.put(createPin());a.put(generatorPin());a.mem[a.build(CreateRva)+14]^=1;CHECK(!verify(a.sampler).empty());       // past the pinned 13 bytes
      mod::fakexbox::Image b;b.put(createPin());b.put(generatorPin());b.mem[b.build(GeneratorRva)+3]^=1;CHECK(!verify(b.sampler).empty());
      mod::fakexbox::Image c;c.put(createPin());c.put(generatorPin());c.bytes(c.build(CreateRva),createPin().bytes);CHECK(!verify(c.sampler).empty()); }   // pinned bytes there
    {   // the carrier calls and the MULE take method, each with the Xbox build's own head where the map places it
        namespace fx=mod::fakexbox;
        const std::vector<int16_t> remove{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x20};
        const std::vector<int16_t> add{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57};
        const std::vector<int16_t> take{0x40,0x53,0x55,0x41,0x56,0x48,0x83,0xec,0x70,0x48,0x8b,0x05,0x50,0x65,0xce,0x01};
        auto lay=[&](fx::Image& i){i.bytes(i.build(CarrierRemoveRva),remove);i.bytes(i.build(CarrierAddRva),add);i.bytes(i.build(MuleTakeRva),take);};
        {fx::Image i;lay(i);CHECK(carrierCallsDiffer(i.sampler).empty());CHECK(muleTakeDiffers(i.sampler).empty());}
        {fx::Image i;lay(i);i.mem[i.build(CarrierRemoveRva)+9]^=1;CHECK(!carrierCallsDiffer(i.sampler).empty());}
        {fx::Image i;lay(i);i.mem[i.build(CarrierAddRva)+9]^=1;CHECK(!carrierCallsDiffer(i.sampler).empty());}
        {fx::Image i;lay(i);i.mem[i.build(MuleTakeRva)+8]^=1;CHECK(!muleTakeDiffers(i.sampler).empty());}
        // the pinned build's heads are not the Xbox build's code
        {fx::Image i;lay(i);i.bytes(i.build(CarrierRemoveRva),{0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x89,0x74,0x24,0x48,0x48,0x8d,0x99,0xa0,0x00});CHECK(!carrierCallsDiffer(i.sampler).empty());}
        {fx::Image i;lay(i);i.bytes(i.build(MuleTakeRva),{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,0xcd});CHECK(!muleTakeDiffers(i.sampler).empty());}
    }
    if(failures)return 1;
    std::puts("worldcargo passed");return 0;
}
