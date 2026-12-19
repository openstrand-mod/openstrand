// The lab natives' heads, per build.
#include "labpins.h"
#include "bt_layout.h"
#include "fakexbox.h"
#include "../common/test_support.h"
using namespace mod::labpins;
namespace fx=mod::fakexbox;
int main(){
    const std::vector<int16_t> rep{0x48,0x89,0x5c,0x24,0x18,0x55,0x48,0x83,0xec,0x20,0x48,0x8b,0x99,0x28,0x02,0x00,0x00};
    const std::vector<int16_t> command{0x4c,0x8b,0xdc,0x48,0x81,0xec,0xf8,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1};
    const std::vector<int16_t> end{0x4c,0x8b,0xdc,0x53,0x48,0x83,0xec,0x70,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4};
    const std::vector<int16_t> link{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x6c,0x24,0x20,0x56,0x57,0x41,0x56};
    auto sites=[]{return std::vector<fx::Site>{{RepFlush,0x23de1f0,0x40},{mod::game::CatcherNative::Command,0x2b07fd0,0x40},{mod::game::CatcherNative::EndReason,0x2afd110,0x40},{CartLink,0x26fc3f0,0x40}};};
    auto lay=[&](fx::Image& i){i.bytes(0x23de1f0,rep);i.bytes(0x2b07fd0,command);i.bytes(0x2afd110,end);i.bytes(0x26fc3f0,link);};
    {fx::Image i(sites());lay(i);CHECK(repFlushDiffers(i.sampler).empty());CHECK(catcherCommandDiffers(i.sampler).empty());
        CHECK(catcherEndDiffers(i.sampler).empty());CHECK(cartLinkDiffers(i.sampler).empty());}
    {fx::Image i(sites());lay(i);i.mem[0x23de1f0+5]^=1;CHECK(!repFlushDiffers(i.sampler).empty());}
    {fx::Image i(sites());lay(i);i.mem[0x2b07fd0+6]^=1;CHECK(!catcherCommandDiffers(i.sampler).empty());}
    {fx::Image i(sites());lay(i);i.mem[0x2afd110+7]^=1;CHECK(!catcherEndDiffers(i.sampler).empty());}
    {fx::Image i(sites());lay(i);i.mem[0x26fc3f0+12]^=1;CHECK(!cartLinkDiffers(i.sampler).empty());}
    // the pinned build's heads are not the Xbox build's code
    {fx::Image i(sites());lay(i);i.bytes(0x26fc3f0,{0x40,0x55,0x56,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xfa,0x48,0x8b,0xf1});CHECK(!cartLinkDiffers(i.sampler).empty());}
    if(failures)return 1;
    std::puts("labpins: the lab natives' heads in the Xbox build passed");
}
