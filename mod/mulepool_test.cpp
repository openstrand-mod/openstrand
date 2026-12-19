// Game-free tests of the MULE actor pool start-up patch (mulepool.h): the clamp, the byte and timing checks.
#include "mulepool.h"
#include "fakexbox.h"
#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>
#include "../common/test_support.h"
using namespace mod::mulepool;
int main(){try{
    REQUIRE(Max==494&&clamp(100)==Default&&clamp(256)==256&&clamp(400)==400&&clamp(512)==Max&&clamp(100000)==Max);
    std::map<uint64_t,uint8_t> mem;const uint64_t B=0x140000000;
    const uint8_t imm[5]={0xba,0x00,0x01,0x00,0x00};
    for(uint64_t at:{CtorImm,InitImm})for(int i=0;i<5;++i)mem[B+at+i]=imm[i];
    for(uint64_t slot:{mod::game::MuleManager::Slot,RegistrySlot})for(int i=0;i<8;++i)mem[B+slot+i]=0;
    mod::discovery::Sampler s{[&](uint64_t a,void* p,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(p)[i]=it->second;}return true;},B};
    REQUIRE(check(s).empty());
    mem[B+mod::game::MuleManager::Slot+2]=0x40;REQUIRE(check(s).find("too late")!=std::string::npos);mem[B+mod::game::MuleManager::Slot+2]=0;
    mem[B+RegistrySlot]=0x10;REQUIRE(check(s).find("too late")!=std::string::npos);mem[B+RegistrySlot]=0;
    mem[B+InitImm+2]=0x02;REQUIRE(check(s).find("mov edx")!=std::string::npos);mem[B+InitImm+2]=0x01;
    uint32_t wrote=0;REQUIRE(install(s,256,wrote).empty()&&wrote==256);   // the default writes nothing
    // The Xbox app's build has the initialiser's size inlined at six places: each must hold its own constant.
    {namespace fx=mod::fakexbox;
     const std::vector<std::pair<uint64_t,std::vector<int16_t>>> code={{PoolBlockSizeAt,{0xb9,0x10,0x40,0x00,0x00}},{PoolCountAt,{0x48,0xc7,0x00,0x00,0x01,0x00,0x00}},
         {PoolConstructorLoopAt,{0xb9,0x00,0x01,0x00,0x00}},{PoolRegistryLoopAt,{0x41,0xb9,0x00,0x01,0x00,0x00}},
         {PoolGroupSizeAt,{0xc7,0x83,0x7c,0x5e,0x00,0x00,0x00,0x01,0x00,0x00}},{PoolRegistryCountAt,{0x81,0x83,0xc0,0x5d,0x00,0x00,0x00,0x01,0x00,0x00}}};
     std::vector<fx::Site> sites;for(const auto& c:code)sites.push_back({c.first,0x3400000+0x40*sites.size(),3});
     for(size_t bad=0;bad<=code.size();++bad){auto img=std::make_unique<fx::Image>(sites);
         img->bytes(img->build(CtorImm),{0xba,0x00,0x01,0x00,0x00});img->value(mod::game::MuleManager::Slot,0);img->value(RegistrySlot,0);
         for(const auto& c:code)img->bytes(img->build(c.first),c.second);
         if(bad<code.size())img->mem[img->build(code[bad].first)+1]^=0x01;   // one constant is another
         const auto why=check(img->sampler);REQUIRE(bad==code.size()?why.empty():why.find("the inlined pool size")==0);}}
    std::cout<<"mulepool tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
