// The order cargo creator's entry check (orderload.h creatorEntryOk), without a game: the game's own bytes; the world-cargo
// veto's entry patch to the veto's own function with the game's bytes after it; anything else refused.
#include "orderload.h"
#include <cstdio>
using namespace mod::orderload;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"orderload oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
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
    if(failures){std::fprintf(stderr,"%u orderload oracle failures\n",failures);return 1;}
    std::puts("orderload oracles passed");return 0;
}
