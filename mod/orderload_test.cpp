// The order cargo creator's entry check (orderload.h creatorEntryOk), without a game: the game's own bytes; the world-cargo
// veto's entry patch to the veto's own function with the game's bytes after it; anything else refused.
#include "orderload.h"
#include "fakexbox.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace mod::orderload;
static std::array<uint8_t,16> patched(uint64_t to){
    auto b=CreatorBytes;b[0]=0x48;b[1]=0xb8;for(int i=0;i<8;++i)b[2+i]=uint8_t(to>>(8*i));b[10]=0xff;b[11]=0xe0;b[12]=0x90;return b;}
int main(){
    const uint64_t hook=0x00007ffd12345678ull;
    CHECK(creatorEntryOk(CreatorBytes,0)&&creatorEntryOk(CreatorBytes,hook));        // the game's own entry, veto or not
    CHECK(creatorEntryOk(patched(hook),hook));                                       // the veto's patch to the veto
    CHECK(!creatorEntryOk(patched(hook),0));                                         // a patch while no veto is installed: someone else's
    CHECK(!creatorEntryOk(patched(hook+16),hook));                                   // a patch to another place
    auto tail=patched(hook);tail[14]^=1;CHECK(!creatorEntryOk(tail,hook));           // the game's bytes after the patch changed
    auto other=CreatorBytes;other[3]=0x55;CHECK(!creatorEntryOk(other,hook));        // a different build
    auto jmp=patched(hook);jmp[11]=0xe1;CHECK(!creatorEntryOk(jmp,hook));            // not the veto's jump
    // The Xbox app's build: its creator's own first bytes, the veto's patch over them, and the three functions around it.
    const auto& xb=CreatorBytesXbox;
    CHECK(creatorEntryOk(xb,0,xb)&&creatorEntryOk(xb,hook,xb)&&!creatorEntryOk(CreatorBytes,hook,xb)&&!creatorEntryOk(xb,hook));
    {auto p=patched(hook);for(int i=13;i<16;++i)p[i]=xb[i];CHECK(creatorEntryOk(p,hook,xb)&&!creatorEntryOk(p,hook));}
    { mod::fakexbox::Image img;
      CHECK(creatorOriginal(img.sampler)==xb);                                        // the Xbox map names the Xbox bytes
      img.put(sites());CHECK(sitesWhy(img.sampler).empty());
      for(const auto& p:sites()){mod::fakexbox::Image bad;bad.put(sites());bad.mem[bad.build(p.rva)]^=1;CHECK(!sitesWhy(bad.sampler).empty());}
      mod::fakexbox::Image pinnedBytes;pinnedBytes.put(sites());pinnedBytes.bytes(pinnedBytes.build(0x277fc90),sites()[0].bytes);CHECK(!sitesWhy(pinnedBytes.sampler).empty()); }
    if(failures){std::fprintf(stderr,"%u orderload oracle failures\n",failures);return 1;}
    std::puts("orderload oracles passed");return 0;
}
