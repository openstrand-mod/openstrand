// Pinned code addresses (codepins.h) over fake memory: a table whose bytes are in place passes, a changed byte, a
// pin outside the code or unreadable memory is refused by name; wildcards match anything; a proven table is not read
// again for the same image (a new image is checked again); the offline proof finds duplicates and misplaced pins.
// Hand-made checks on a mapped build: a moved rel32 in the bytes passes (also one the pin cuts short), and the
// relative-target variant decodes a rel32 where the instruction is in that build (never as the pinned RVA plus the
// build's displacement). A pin with another build's own bytes (Pin::builds) is compared with those, as they are, where
// the map has that build's name; never on the pinned build.
#include "codepins.h"
#include <array>
#include <cstdio>
#include <cstring>
#include "../common/test_support.h"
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

    {   // Hand-made checks on a mapped build (image.h): differs() and the relative-target variant reaches()/target().
        // Runs: [0x1000,0x1100) stays; [0x2000,0x2100) -> [0x2040,0x2140); [0x3000,0x3100) -> [0x3080,0x3180); 0x2f00 has no place.
        static const mod::image::Run runs[]={{0x1000,0x1000,0x100},{0x2000,0x2040,0x100},{0x3000,0x3080,0x100}};
        static const mod::image::Map map{"fake","00",runs,3};
        std::vector<uint8_t> mem(0x4000,0xcc);
        auto put=[&](uint64_t at,std::initializer_list<uint8_t> b){std::copy(b.begin(),b.end(),mem.begin()+long(at));};
        auto rel=[](uint64_t next,uint64_t to){return int32_t(int64_t(to)-int64_t(next));};
        auto le=[](int32_t v){return std::array<uint8_t,4>{{uint8_t(v),uint8_t(v>>8),uint8_t(v>>16),uint8_t(v>>24)}};};
        // pinned 0x2010: call 0x3020 (e8 rel32); in the build at 0x2050 calling 0x30a0 with the build's own rel32.
        const auto bc=le(rel(0x2055,0x30a0));put(0x2050,{0xe8,bc[0],bc[1],bc[2],bc[3]});
        // pinned 0x2030: jmp 0x1080 (an e9 thunk, the story panel's kind); in the build at 0x2070, the target unmoved.
        const auto bj=le(rel(0x2075,0x1080)),pj=le(rel(0x2035,0x1080));put(0x2070,{0xe9,bj[0],bj[1],bj[2],bj[3]});
        // pinned 0x2040: mov rax,[rip+d] reaching 0x3040; in the build at 0x2080 reaching 0x30c0.
        const auto bm=le(rel(0x2087,0x30c0));put(0x2080,{0x48,0x8b,0x05,bm[0],bm[1],bm[2],bm[3]});
        bool ok=true;
        mod::discovery::Sampler m([&](uint64_t at,void* out,size_t n){if(!ok||at<base||at+n>base+mem.size())return false;
            std::memcpy(out,mem.data()+(at-base),n);return true;},mod::image::Base(base,&map));
        // the relative-target variant: the build's rel32 counted from the build's address, compared with the mapped target
        CHECK(reaches(m,"call",0x2010,1,5,0x3020).empty());
        CHECK(target(m,0x2010,1,5)==0x3020);
        CHECK(reaches(m,"load",0x2040,3,7,0x3040).empty()&&target(m,0x2040,3,7)==0x3040);
        CHECK(reaches(m,"call",0x2010,1,5,0x3024)=="call (0x2010) does not reach 0x3024 as in the pinned build");
        CHECK(reaches(m,"gap",0x2f00,1,5,0x3020)=="gap (0x2f00) has no place in this game build (fake)");
        CHECK(reaches(m,"call",0x2010,1,5,0x2f00)=="call target (0x2f00) has no place in this game build (fake)");
        CHECK(mod::image::unmapped(target(m,0x2f00,1,5)));
        ok=false;CHECK(reaches(m,"call",0x2010,1,5,0x3020)=="call (0x2010) is not readable");ok=true;
        CHECK(direct(m,"call",0x2010,0xe8,0x3020).empty()&&direct(m,"thunk",0x2030,0xe9,0x1080).empty());
        CHECK(direct(m,"call",0x2010,0xe9,0x3020)=="call (0x2010) differs from the pinned build");   // a jump, not a call
        CHECK(direct(m,"thunk",0x2030,0xe9,0x1084)=="thunk (0x2030) does not reach 0x1084 as in the pinned build");
        // a hand-made byte check: the thunk's moved rel32 reaches the same place, so the pinned bytes pass; any other byte not
        CHECK(differs(m,"thunk",0x2030,std::vector<int16_t>{0xe9,pj[0],pj[1],pj[2],pj[3]}).empty());
        const uint8_t thunk[]={0xe9,pj[0],pj[1],pj[2],pj[3]};CHECK(differs(m,"thunk",0x2030,thunk,sizeof thunk).empty());
        CHECK(differs(m,"thunk",0x2030,std::vector<int16_t>{0xe8,pj[0],pj[1],pj[2],pj[3]})=="thunk (0x2030) differs from the pinned build");
        CHECK(differs(m,"gap",0x2f00,std::vector<int16_t>{0xcc})=="gap (0x2f00) has no place in this game build (fake)");
        // a pin that ends inside a displacement (a function head cut through mov rax,[rip+d]): the pin holds the pinned
        // rel32's low bytes; the game's whole rel32, read past the pin, reaches the mapped place, so it passes; a wrong low
        // byte does not.
        const auto pm=le(rel(0x2047,0x3040));
        CHECK(differs(m,"load head",0x2040,std::vector<int16_t>{0x48,0x8b,0x05,pm[0],pm[1]}).empty());
        CHECK(differs(m,"load head",0x2040,std::vector<int16_t>{0x48,0x8b,0x05,pm[0]}).empty());
        CHECK(differs(m,"load head",0x2040,std::vector<int16_t>{0x48,0x8b,0x05,uint8_t(pm[0]^1),pm[1]})=="load head (0x2040) differs from the pinned build");
        CHECK(differs(m,"load head",0x2040,std::vector<int16_t>{0x48,0x8b,0x05,pm[0],uint8_t(pm[1]^1)})=="load head (0x2040) differs from the pinned build");
        // another compile's own bytes (Pin::builds): chosen by the map's name, at the map's place, compared as they are
        {
            const Pin own{"own",0x2010,{0x48,0x83,0xec,0x28,0x90},{{"other",{0x90}},{"fake",{0xe8,-1,-1,-1,-1}}}};
            CHECK(differs(m,own).empty());
            CHECK(differs(m,Pin{"own",0x2010,{0x48,0x83,0xec,0x28,0x90}})=="own (0x2010) differs from the pinned build");
            CHECK(differs(m,Pin{"own",0x2010,{0xe8},{{"other",{0x90}}}}).empty());          // another build's bytes: not these
            CHECK(differs(m,Pin{"own",0x2010,{0x90},{{"other",{0xe8}}}})=="own (0x2010) differs from the pinned build");
            CHECK(differs(m,Pin{"own",0x2010,{0xe8},{{"fake",{0xe9,-1}}}})=="own (0x2010) differs from this build's own bytes (fake)");
            // the build's own bytes are taken as they are: no moved displacement is accepted in them
            CHECK(differs(m,Pin{"own",0x2010,{0xe8},{{"fake",{0xe8,uint8_t(bc[0]^1),bc[1],bc[2],bc[3]}}}})=="own (0x2010) differs from this build's own bytes (fake)");
            CHECK(differs(m,Pin{"own",0x2010,{0xe8},{{"fake",{0xe8,bc[0],bc[1],bc[2],bc[3]}}}}).empty());
            CHECK(differs(m,Pin{"gap",0x2f00,{0xcc},{{"fake",{0xcc}}}})=="gap (0x2f00) has no place in this game build (fake)");
            // check(): the section bound counts the build's own length
            m.sections={{base+0x2000,0x1000,true}};
            CHECK(check(m,{own}).empty());
            CHECK(check(m,{Pin{"long",0x2010,{0xe8},{{"fake",std::vector<int16_t>(0xfc0,-1)}}}})=="long (0x2010) is not in the game's code");
            // no bytes for this build: absent by design, refused there (mapped or not, the pinned bytes present or not)
            CHECK(differs(m,Pin{"steam api",0x2010,{0xe8},{{"fake",{}}}})=="steam api (0x2010) is absent in this game build (fake) by design");
            CHECK(differs(m,Pin{"steam api",0x2f00,{0xcc},{{"fake",{}}}})=="steam api (0x2f00) is absent in this game build (fake) by design");
            CHECK(check(m,{Pin{"steam api",0x2010,{0xe8},{{"fake",{}}}}})=="steam api (0x2010) is absent in this game build (fake) by design");
            CHECK(differs(m,Pin{"steam api",0x2010,{0xe8},{{"other",{}}}}).empty());   // another build's absence: not this one
            // code only one build has (image.h BuildOnly): its own place in that build, its bytes as they are; none elsewhere
            CHECK(m.base.only(mod::image::BuildOnly{"fake",0x2050})==base+0x2050);
            CHECK(mod::image::unmapped(m.base.only(mod::image::BuildOnly{"other",0x2050})));
            CHECK(compare(m,OnlyPin{"hook",{"fake",0x2050},{0xe8,bc[0],-1,bc[2],bc[3]}}).empty());
            CHECK(compare(m,OnlyPin{"hook",{"fake",0x2050},{0xe9}})=="hook (fake 0x2050) differs from its bytes");
            CHECK(compare(m,OnlyPin{"hook",{"other",0x2050},{0xe8}})=="hook (other 0x2050) is not in this game build");
            m.sections.clear();
        }
        // the pinned build (no map): the same calls are the plain sum and the plain compare
        std::vector<uint8_t> flat(0x4000,0xcc);
        const auto pc=le(rel(0x2015,0x3020));std::copy_n(std::array<uint8_t,5>{{0xe8,pc[0],pc[1],pc[2],pc[3]}}.begin(),5,flat.begin()+0x2010);
        mod::discovery::Sampler p([&](uint64_t at,void* out,size_t n){if(at<base||at+n>base+flat.size())return false;
            std::memcpy(out,flat.data()+(at-base),n);return true;},base);
        CHECK(reaches(p,"call",0x2010,1,5,0x3020).empty()&&target(p,0x2010,1,5)==0x3020);
        CHECK(differs(p,"call",0x2010,std::vector<int16_t>{0xe8,pc[0],pc[1],pc[2],pc[3]}).empty());
        CHECK(!differs(p,"thunk",0x2030,thunk,sizeof thunk).empty());
        // the pinned build has no map name: a build-only place is never its, a build's absence never applies to it
        CHECK(compare(p,OnlyPin{"hook",{"fake",0x2010},{0xe8}})=="hook (fake 0x2010) is not in this game build");
        CHECK(differs(p,Pin{"steam api",0x2010,{0xe8},{{"fake",{}}}}).empty());
        // the pinned build has no map name: a pin's other-build bytes never apply to it
        CHECK(differs(p,Pin{"own",0x2010,{0xe8,pc[0],pc[1],pc[2],pc[3]},{{"fake",{0x90}}}}).empty());
        CHECK(!differs(p,Pin{"own",0x2010,{0x90},{{"fake",{0xe8}}}}).empty());
    }
    if(failures){std::fprintf(stderr,"codepins: %u failures\n",failures);return 1;}
    std::puts("codepins test passed");return 0;
}
