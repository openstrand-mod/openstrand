// Moving a MULE (enemy_poses.h): the rotation helpers, whether a MULE rides (enemies.h) and the actor checks of the
// native move on fake memory.
#include "enemy_poses.h"
#include "fakexbox.h"
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>
#include "../common/test_support.h"
using namespace mod::enemyposes;
static void units(){
    CHECK(std::fabs(heading(upright(1.25))-1.25)<1e-6&&std::fabs(heading(upright(-3.0))+3.0)<1e-6);
    { std::array<float,9> bad{};bad[0]=std::nanf("");CHECK(heading(bad)==0); }
    // The read: the entity behind the actor's +0x68 (less 0x20) has a parent at +0x70, or not; no body, no parent.
    { std::vector<uint8_t> mem(0x200);uint64_t heap=0x500000;
      mod::discovery::Sampler s{[&](uint64_t a,void* o,size_t n){if(a<heap||a+n>heap+mem.size())return false;std::memcpy(o,&mem[a-heap],n);return true;},0x100000};
      uint64_t ref=heap+0x40+0x20;CHECK(!mod::enemies::rides(s,ref));
      uint64_t truck=0x77770000;std::memcpy(&mem[0x40+0x70],&truck,8);CHECK(mod::enemies::rides(s,ref));
      CHECK(!mod::enemies::rides(s,0)&&!mod::enemies::rides(s,heap+0x10000)&&!mod::enemies::rides(s,ref+1)); }
    // The native move's checks on the actor: the MULE actor vtable with the teleport in its slot, and the live byte.
    { const uint64_t base=0x100000,heap=0x9000000;std::vector<uint8_t> image(mod::game::DSMuleGameActor::Vtable+0x100),mem(0x4000);
      auto put=[&](uint64_t a,const void* v,size_t n){if(a>=heap)std::memcpy(&mem[a-heap],v,n);else std::memcpy(&image[a-base],v,n);};
      auto q=[&](uint64_t a,uint64_t v){put(a,&v,8);};
      mod::discovery::Sampler s{[&](uint64_t a,void* o,size_t n){
          if(a>=heap&&a+n<=heap+mem.size()){std::memcpy(o,&mem[a-heap],n);return true;}
          if(a>=base&&a+n<=base+image.size()){std::memcpy(o,&image[a-base],n);return true;}return false;},base};
      q(base+mod::game::DSMuleGameActor::Vtable+TeleportSlot,base+TeleportFunction);q(base+0x1000+TeleportSlot,base+TeleportFunction);
      uint64_t good=heap+0x100,other=heap+0x800,dead=heap+0x1000,patched=heap+0x1800;uint8_t one=1;
      q(good,base+mod::game::DSMuleGameActor::Vtable);put(good+0x20,&one,1);q(other,base+0x1000);put(other+0x20,&one,1);q(dead,base+mod::game::DSMuleGameActor::Vtable);
      CHECK(movable(s,base,good));CHECK(!movable(s,base,other));CHECK(!movable(s,base,dead));CHECK(!movable(s,base,0));CHECK(!movable(s,base,good+1));
      CHECK(!movable(s,base,heap+0x100000));
      q(patched,base+0x2000);put(patched+0x20,&one,1);CHECK(!movable(s,base,patched)); }                 // a vtable without the teleport
    // The teleport's code on the Xbox app's build: the override's own call reaches the entity teleport there (the base is inlined).
    { namespace fx=mod::fakexbox;
      auto with=[](uint64_t callee){auto img=std::make_unique<fx::Image>();
          img->bytes(img->build(TeleportFunction),{0x40,0x53,0x48,0x81,0xec,0xa0,0x00,0x00,0x00,0x48,0x8b,0x05});
          img->bytes(img->build(BaseTeleport),{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x01,0x48,0x8b,0xd9,0xff,0x50,0x10,0x83});
          img->pointer(mod::game::DSMuleGameActor::Vtable+TeleportSlot,TeleportFunction);
          img->rip(MuleTeleportCall,1,5,callee);img->rip(BaseTeleportCall,1,5,EntityTeleport);
          return checkTeleport(img->sampler);};
      CHECK(with(EntityTeleport).empty());CHECK(with(BaseTeleport).find("does not call")!=std::string::npos); }
}
int main(){
    units();
    if(!failures)std::puts("MULE rotation helpers, the rider read and the native move's actor checks passed");
    return failures?1:0;
}
