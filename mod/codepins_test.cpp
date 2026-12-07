// Pinned code addresses (codepins.h) over fake memory: a table whose bytes are in place passes, a changed byte, a
// pin outside the code or unreadable memory is refused by name; wildcards match anything; a proven table is not read
// again for the same image (a new image is checked again); the offline proof finds duplicates and misplaced pins.
#include "codepins.h"
#include <cstdio>
#include <cstring>
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"codepins: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
using namespace mod::codepins;
int main(){
    const uint64_t base=0x140000000;std::vector<uint8_t> image(0x3000,0xcc);
    const uint8_t a[]={0x48,0x89,0x5c,0x24,0x08,0x57},b[]={0x40,0x53,0x48,0x8d,0x05,0x11,0x22,0x33,0x44,0xc3};
    std::memcpy(&image[0x1100],a,sizeof a);std::memcpy(&image[0x1800],b,sizeof b);
    unsigned reads=0;bool readable=true;
    mod::discovery::Sampler s([&](uint64_t at,void* out,size_t n){++reads;if(!readable||at<base||at+n>base+image.size())return false;
        std::memcpy(out,image.data()+(at-base),n);return true;},base);
    s.sections={{base,0x1000,false},{base+0x1000,0x1000,true},{base+0x2000,0x1000,false}};
    const Table pins={{"first",0x1100,{0x48,0x89,0x5c,0x24,0x08,0x57}},{"second",0x1800,{0x40,0x53,0x48,0x8d,0x05,-1,-1,-1,-1,0xc3}}};
    CHECK(check(s,pins).empty());
    image[0x1805]=0x99;CHECK(check(s,pins).empty());               // a wildcard
    image[0x1809]=0xe9;CHECK(check(s,pins)=="second (0x1800) differs from the pinned build");image[0x1809]=0xc3;
    CHECK(check(s,{{"data",0x2100,{0xcc}}})=="data (0x2100) is not in the game's code");
    CHECK(check(s,{{"edge",0x1ffe,{0xcc,0xcc,0xcc,0xcc}}})=="edge (0x1ffe) is not in the game's code");
    readable=false;CHECK(check(s,pins)=="first (0x1100) is not readable");readable=true;

    Once once;once.require(s,pins,"test");const auto after=reads;
    image[0x1100]=0xe9;                                             // patched after the proof: not read again
    for(int i=0;i<100;++i)once.require(s,pins,"test");
    CHECK(reads==after);
    bool threw=false;
    s.base=0;s.sections={{0,0x1000,false},{0x1000,0x1000,true}};   // another image (base 0 is never taken as proven)
    try{once.require(s,pins,"test");}catch(const std::runtime_error& e){threw=std::string(e.what()).find("test: ")==0;}
    CHECK(threw);
    image[0x1100]=0x48;
    {   // verify: a refusal is returned and not remembered; once the bytes are back the table is proven
        s.base=base;s.sections={{base,0x1000,false},{base+0x1000,0x1000,true},{base+0x2000,0x1000,false}};
        Once v;image[0x1101]=0x00;CHECK(v.verify(s,pins)=="first (0x1100) differs from the pinned build");
        CHECK(!v.verify(s,pins).empty());image[0x1101]=0x89;CHECK(v.verify(s,pins).empty());
        const auto before=reads;CHECK(v.verify(s,pins).empty());CHECK(reads==before);}

    std::vector<uint8_t> code(image.begin()+0x1000,image.begin()+0x2000);
    CHECK(unique(code,base+0x1000,base,pins).empty());
    std::memcpy(&code[0x300],a,sizeof a);
    CHECK(unique(code,base+0x1000,base,pins)=="first (0x1100) occurs 2 times");
    std::memset(&code[0x300],0xcc,sizeof a);
    CHECK(unique(code,base+0x1000,base,{{"moved",0x1200,{0x48,0x89,0x5c,0x24,0x08,0x57}}})=="moved (0x1200) occurs 1 times, not at its pin");
    CHECK(unique(code,base+0x1000,base,{{"elsewhere",0x2100,{0x48,0x89,0x5c}}})=="elsewhere (0x2100) also occurs in another section");
    CHECK(!unique(code,base+0x1000,base,{{"any",0x1100,{-1,-1}}}).empty());
    if(failures){std::fprintf(stderr,"codepins: %u failures\n",failures);return 1;}
    std::puts("codepins test passed");return 0;
}
