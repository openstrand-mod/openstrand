// Game-free tests of the MULE actor pool start-up patch (mulepool.h): the clamp, the byte and timing checks.
#include "mulepool.h"
#include <iostream>
#include <map>
#include <stdexcept>
using namespace mod::mulepool;
#define CHECK(x) do{if(!(x))throw std::runtime_error(std::string(#x)+" line "+std::to_string(__LINE__));}while(0)
int main(){try{
    CHECK(Max==494&&clamp(100)==Default&&clamp(256)==256&&clamp(400)==400&&clamp(512)==Max&&clamp(100000)==Max);
    std::map<uint64_t,uint8_t> mem;const uint64_t B=0x140000000;
    const uint8_t imm[5]={0xba,0x00,0x01,0x00,0x00};
    for(uint64_t at:{CtorImm,InitImm})for(int i=0;i<5;++i)mem[B+at+i]=imm[i];
    for(uint64_t slot:{mod::game::MuleManager::Slot,RegistrySlot})for(int i=0;i<8;++i)mem[B+slot+i]=0;
    mod::discovery::Sampler s{[&](uint64_t a,void* p,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+i);if(it==mem.end())return false;static_cast<uint8_t*>(p)[i]=it->second;}return true;},B};
    CHECK(check(s).empty());
    mem[B+mod::game::MuleManager::Slot+2]=0x40;CHECK(check(s).find("too late")!=std::string::npos);mem[B+mod::game::MuleManager::Slot+2]=0;
    mem[B+RegistrySlot]=0x10;CHECK(check(s).find("too late")!=std::string::npos);mem[B+RegistrySlot]=0;
    mem[B+InitImm+2]=0x02;CHECK(check(s).find("mov edx")!=std::string::npos);mem[B+InitImm+2]=0x01;
    uint32_t wrote=0;CHECK(install(s,256,wrote).empty()&&wrote==256);   // the default writes nothing
    std::cout<<"mulepool tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
