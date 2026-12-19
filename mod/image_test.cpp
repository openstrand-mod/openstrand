// The image of a mapped build (image.h, builds.h, docs/design/epic.md), game-free: a pinned-build RVA moves through the
// build's runs (inside a run, at a run's exclusive end, nowhere else); an address gives its pinned RVA back; what no run
// holds is never readable and never a real pointer; a hook gets the running image's map back from its load address;
// only the pinned hash and a mapped build's hash are known builds; a code pin accepts a moved rel32 only when it reaches
// the same place; the game-thread stack is matched in pinned RVAs on a mapped build; the proxy tells the executables
// apart by their PE header.
#include "builds.h"
#include "codehash.h"
#include "codepins.h"
#include "game_thread.h"
#include <cstdio>
#include <cstring>
#include <sstream>
#include "../common/test_support.h"
namespace mod::discovery {
#include "discovery_signatures.h"
}
using namespace mod;
using namespace mod::image;

int main() {
    // Two runs: [0x1000,0x1100) -> [0x1000,0x1100); [0x2000,0x2100) -> [0x2040,0x2140); 0x3000.. is only pinned.
    static const Run runs[]={{0x1000,0x1000,0x100},{0x2000,0x2040,0x100}};
    static const Map map{"test","00",runs,2};
    CHECK(toBuild(map,0x1010)==0x1010);
    CHECK(toBuild(map,0x2010)==0x2050);                       // moved by its run
    CHECK(toBuild(map,0x2100)==0x2140);                       // a range's exclusive end
    CHECK(unmapped(toBuild(map,0x3000)));                     // only the pinned build has it
    CHECK(unmapped(toBuild(map,0x1f00)));
    CHECK(toPinned(map,0x2050)==0x2010);
    {   // Runs in another order on the build side (the Epic map has 1,892 such runs): the inverse finds each.
        static const Run swapped[]={{0x1000,0x5000,0x10},{0x2000,0x1000,0x10},{0x3000,0x3000,0x10}};
        static const Map other{"swapped","00",swapped,3};
        CHECK(toPinned(other,0x5004)==0x1004);
        CHECK(toPinned(other,0x1008)==0x2008);
        CHECK(toPinned(other,0x3000)==0x3000);
        CHECK(unmapped(toPinned(other,0x2000)));
        CHECK(toBuild(other,0x1004)==0x5004&&toBuild(other,0x2008)==0x1008);
    }
    CHECK(toPinned(map,0x2140)==0x2100);
    CHECK(unmapped(toPinned(map,0x2000)));                    // the build's own bytes before the moved run

    {   // Another compile (docs/design/xbox.md): functions in another order, so the runs sorted by `pinned` are not sorted
        // by `build`; byBuild lists them in the build's order and both directions still find their run.
        static const Run cross[]={{0x1000,0x5000,0x10},{0x2000,0x1000,0x10},{0x3000,0x3000,0x10}};
        static const uint32_t order[]={1,2,0};
        static const Map xmap{"cross","00",cross,3,order};
        CHECK(toBuild(xmap,0x1004)==0x5004&&toBuild(xmap,0x2004)==0x1004&&toBuild(xmap,0x3004)==0x3004);
        CHECK(toPinned(xmap,0x5004)==0x1004&&toPinned(xmap,0x1004)==0x2004&&toPinned(xmap,0x3004)==0x3004);
        CHECK(toPinned(xmap,0x5010)==0x1010);                    // a run's exclusive end, on the build side
        CHECK(unmapped(toPinned(xmap,0x2004))&&unmapped(toPinned(xmap,0x5020)));
    }

    const uint64_t at=0x140000000;
    const Base pinned(at),epic(at,&map);
    CHECK(pinned+0x3000==at+0x3000);                          // the pinned build: the plain sum
    CHECK(epic+0x2010==at+0x2050);
    CHECK(0x2010+epic==at+0x2050);
    CHECK(unmapped(epic+0x3000)&&epic+0x3000!=at+0x3000);     // never a readable address, never a real pointer
    CHECK((at+0x2050)-epic==0x2010);                          // a game pointer back to the pinned RVA
    CHECK(unmapped((at+0x2000)-epic));
    CHECK(unmapped((at-0x10)-epic));                          // below the image
    uint64_t p=at+0x2050;p-=epic;CHECK(p==0x2010);
    CHECK(at+0x10>=epic&&at-1<epic);                          // comparisons use the load address
    CHECK(epic.address()==at&&epic.map()==&map&&pinned.map()==nullptr);

    // A hook keeps the load address in an atomic and gets the Base back (with the map) only for the running image.
    setProcess(epic);
    CHECK(loaded(at)==epic);
    CHECK(loaded(at+0x1000).map()==nullptr);
    CHECK(!loaded(0));

    // Known builds: the pinned hash (no map), a mapped build's hash (its map), nothing else.
    CHECK(identify(discovery::PinnedHash).known&&!identify(discovery::PinnedHash).map&&std::string(storeOf(discovery::PinnedHash))=="steam");
    CHECK(identify(EpicMap.sha256).known&&identify(EpicMap.sha256).map==&EpicMap&&std::string(storeOf(EpicMap.sha256))=="epic");
    CHECK(!identify(std::string(64,'0')).known&&!identify("").known);
    CHECK(EpicMap.count>1000&&std::string(EpicMap.sha256).size()==64);
    // Placed by the map's gap rule (tools/buildmap.py, docs/design/epic.md "Mapped later"): the rescue pull's drag routine
    // and its two pins, and the construction request's type-to-id-kind call. A map made without them turns both off again.
    CHECK(toBuild(EpicMap,0x287f250)==0x2881fc0&&toBuild(EpicMap,0x287fd26)==0x2882a96&&toBuild(EpicMap,0x287fd96)==0x2882b06);
    CHECK(toBuild(EpicMap,0x2ccf1d0)==0x2cd1f40);
    // The inverse on the checked-in map, where the build side runs in another order: the rain shelter's two class
    // pointers (live 2026-12-17) and the generator's, each back at its pinned RVA.
    CHECK(toPinned(EpicMap,0x3ddd058)==0x3ddb098&&toPinned(EpicMap,0x3ddd088)==0x3ddb0a8);
    CHECK(toPinned(EpicMap,0x3ddffa8)==0x3dde050&&toPinned(EpicMap,0x3ddffb8)==0x3dde060);
    { size_t back=0;for(size_t i=0;i<EpicMap.count;++i){const Run& r=EpicMap.runs[i];back+=toPinned(EpicMap,r.build)==r.pinned;}
      CHECK(back==EpicMap.count); }

    {   // A code pin on a mapped build: a rel32 that reaches the same place through the map is the same code.
        std::vector<uint8_t> image(0x3000,0xcc);
        // pinned: call rel32 at 0x1010 reaching 0x1080 (in the first run, which does not move): e8 6b 00 00 00
        // the build: the same function at 0x1010, the callee at 0x1080 too -> the same displacement.
        // pinned: lea rax,[rip+d] at 0x1020 reaching 0x2010 (moved to 0x2050): the build's displacement is 0x40 more.
        const uint64_t pinnedDisp=0x2010-(0x1020+7),buildDisp=0x2050-(0x1020+7);
        const uint8_t call[5]={0xe8,0x6b,0,0,0};std::memcpy(&image[0x1010],call,5);
        uint8_t lea[7]={0x48,0x8d,0x05,0,0,0,0};std::memcpy(lea+3,&buildDisp,4);std::memcpy(&image[0x1020],lea,7);
        uint8_t leaPinned[7]={0x48,0x8d,0x05,0,0,0,0};std::memcpy(leaPinned+3,&pinnedDisp,4);
        discovery::Sampler s([&](uint64_t a,void* out,size_t n){if(a<at||a+n>at+image.size())return false;std::memcpy(out,image.data()+(a-at),n);return true;},Base(at,&map));
        s.sections={{at,0x1000,false},{at+0x1000,0x1000,true},{at+0x2000,0x1000,false}};
        codepins::Table pins={{"call",0x1010,{0xe8,0x6b,0,0,0}},{"lea",0x1020,{leaPinned[0],leaPinned[1],leaPinned[2],leaPinned[3],leaPinned[4],leaPinned[5],leaPinned[6]}}};
        CHECK(codepins::check(s,pins).empty());
        // A displacement that reaches anywhere else is a difference, as is any other byte.
        const uint64_t wrong=buildDisp+8;std::memcpy(&image[0x1023],&wrong,4);
        CHECK(codepins::check(s,pins)=="lea (0x1020) differs from the pinned build");
        std::memcpy(&image[0x1023],&buildDisp,4);image[0x1021]=0x8b;
        CHECK(codepins::check(s,pins)=="lea (0x1020) differs from the pinned build");
        image[0x1021]=0x8d;CHECK(codepins::check(s,pins).empty());
        // The pinned build never takes a moved displacement: there is no map to move it through.
        discovery::Sampler plain([&](uint64_t a,void* out,size_t n){if(a<at||a+n>at+image.size())return false;std::memcpy(out,image.data()+(a-at),n);return true;},Base(at));
        plain.sections=s.sections;
        CHECK(codepins::check(plain,pins)=="lea (0x1020) differs from the pinned build");
        // A pin the build has no place for.
        CHECK(codepins::check(s,{{"gone",0x1f00,{0xcc}}}).find("has no place in this game build (test)")!=std::string::npos);
    }

    {   // The game-thread stack on a mapped build: matched in pinned RVAs. Map the five frames 0x100 further on.
        static const Run frameRuns[]={{0x1a00000,0x1a00100,0x100000},{0x2600000,0x2600100,0x100000}};
        static const Map frameMap{"frames","00",frameRuns,2};
        const Base b(at,&frameMap);
        uint64_t frames[8]={0x7ff000001234};
        for(size_t i=0;i<dispatch::FrameStack.size();++i)frames[i+1]=b+dispatch::FrameStack[i];
        CHECK(dispatch::frameStack(frames,6,b,0x8000000));
        CHECK(!dispatch::frameStack(frames,6,at,0x8000000));     // the raw load address does not move them
        frames[3]=at+dispatch::FrameStack[2];CHECK(!dispatch::frameStack(frames,6,b,0x8000000));
    }
    {   // The real Xbox map: the stack seen on its game thread (the proxy's Host) is the pinned stack in this image, although
        // its fifth return address, the end of one mapped run, is also where the next run starts.
        const Base b(at,&XboxMap);
        uint64_t frames[8]={0x7ff000001234};
        for(size_t i=0;i<dispatch::XboxHost.frames.size();++i)frames[i+1]=at+dispatch::XboxHost.frames[i];
        CHECK(dispatch::frameStack(frames,6,b,0x86e0000));
        ++frames[5];CHECK(!dispatch::frameStack(frames,6,b,0x86e0000));
    }

    {   // The identity of an executable read from memory (codehash.h, docs/design/xbox.md): its code sections only, so a
        // load at another address (relocated data) or data the game changed since keeps it; one code byte does not.
        std::vector<uint8_t> img(0x4000,0);
        auto put16=[&](size_t o,uint16_t v){std::memcpy(&img[o],&v,2);};auto put32=[&](size_t o,uint32_t v){std::memcpy(&img[o],&v,4);};
        img[0]='M';img[1]='Z';put32(0x3c,0x80);put32(0x80,0x4550);put16(0x84,0x8664);put16(0x86,3);put16(0x94,0xf0);put16(0x98,0x20b);put32(0x98+56,0x4000);
        const size_t table=0x98+0xf0;
        auto section=[&](unsigned i,const char* name,uint32_t rva,uint32_t vsize,uint32_t flags){std::memcpy(&img[table+40*i],name,std::strlen(name));put32(table+40*i+8,vsize);put32(table+40*i+12,rva);put32(table+40*i+36,flags);};
        section(0,".text",0x1000,0x1800,0x60000020);section(1,".data",0x3000,0x800,0xc0000040);section(2,".text2",0x3800,0x100,0x60000020);
        for(size_t i=0x1000;i<0x2800;++i)img[i]=uint8_t(i*7);
        for(size_t i=0x2800;i<0x3000;++i)img[i]=0xee;                 // past the section's VirtualSize: not code
        for(size_t i=0x3000;i<0x3800;++i)img[i]=uint8_t(i);
        for(size_t i=0x3800;i<0x3900;++i)img[i]=uint8_t(i*3);
        auto hashAt=[&](uint64_t base){return codeSha256([&](uint64_t a,void* out,size_t n){if(a<base||a-base+n>img.size())return false;std::memcpy(out,img.data()+(a-base),n);return true;},base);};
        sha256_ctx c;sha256_init(&c);sha256_update(&c,&img[0x1000],0x1800);sha256_update(&c,&img[0x3800],0x100);char want[65];sha256_final_hex(&c,want);
        const auto h=hashAt(0x140000000);
        CHECK(h==want&&h.size()==64);
        CHECK(hashAt(0x7ff600000000)==h);                                // another load address
        img[0x3010]^=0xff;img[0x2900]^=0xff;CHECK(hashAt(0x140000000)==h);   // data, and bytes past a code section, changed
        img[0x1234]^=1;CHECK(hashAt(0x140000000)!=h);img[0x1234]^=1;
        img[0x3880]^=1;CHECK(hashAt(0x140000000)!=h);img[0x3880]^=1;      // every code section counts
        CHECK(hashAt(0x140000000)==h);
        img[0]='X';CHECK(hashAt(0x140000000).empty());img[0]='M';         // not an image
        CHECK(codeSha256([](uint64_t,void*,size_t){return false;},0x140000000).empty());
    }

    // The proxy: the Epic executable by its PE header, everything else as the pinned one.
    CHECK(&dispatch::hostFor(0x65b64487,0x81b8000)==&dispatch::EpicHost);
    CHECK(&dispatch::hostFor(0x698aa5db,0x86e0000)==&dispatch::XboxHost);
    CHECK(&dispatch::hostFor(0x65b642b2,0x81b6000)==&dispatch::SteamHost);
    CHECK(&dispatch::hostFor(0x65b64487,0x81b6000)==&dispatch::SteamHost);
    CHECK(&dispatch::hostFor(0,0)==&dispatch::SteamHost);
    // Its Epic addresses are the pinned ones moved through the Epic map.
    CHECK(dispatch::EpicHost.peekReturn==toBuild(EpicMap,dispatch::SteamHost.peekReturn));
    for(size_t i=0;i<dispatch::FrameStack.size();++i)CHECK(dispatch::EpicHost.frames[i]==toBuild(EpicMap,dispatch::SteamHost.frames[i]));
    CHECK(dispatch::EpicHost.foregroundReturn==toBuild(EpicMap,dispatch::SteamHost.foregroundReturn));
    // The Xbox app's (another compile, tools/structmap.py): the same places through its map, the slots too. The
    // PeekMessage return 0x1a7a107 was also seen live, before any map existed (docs/design/xbox.md).
    CHECK(dispatch::XboxHost.peekReturn==0x1a7a107&&dispatch::XboxHost.peekReturn==toBuild(XboxMap,dispatch::SteamHost.peekReturn));
    for(size_t i=0;i<dispatch::FrameStack.size();++i)CHECK(dispatch::XboxHost.frames[i]==toBuild(XboxMap,dispatch::SteamHost.frames[i]));
    CHECK(dispatch::XboxHost.foregroundReturn==toBuild(XboxMap,dispatch::SteamHost.foregroundReturn));
    CHECK(dispatch::XboxHost.keyboardSlot==toBuild(XboxMap,dispatch::SteamHost.keyboardSlot)&&dispatch::XboxHost.mouseSlot==toBuild(XboxMap,dispatch::SteamHost.mouseSlot));
    {   // The main-loop sites validateSites reads, each placed by instruction alignment (the calls, the frame call's
        // pattern, the two import slots, the two callees and the application global).
        const auto& p=dispatch::PinnedSites;
        CHECK(toBuild(XboxMap,p.peekCall)==0x1a7a101&&toBuild(XboxMap,p.getCall)==0x1a7a118&&toBuild(XboxMap,p.framePattern)==0x26b003e);
        CHECK(toBuild(XboxMap,p.outerCall)==0x26af7a1&&toBuild(XboxMap,p.loopCall)==0x26af3a4);
        CHECK(toBuild(XboxMap,p.peekIat)==0x3e0cb48&&toBuild(XboxMap,p.getIat)==0x3e0cb28);
        CHECK(toBuild(XboxMap,p.outerTarget)==0x26afd20&&toBuild(XboxMap,p.loopTarget)==0x26af580&&toBuild(XboxMap,p.applicationGlobal)==0x548d558);
    }
    CHECK(identify(XboxMap.sha256).known&&identify(XboxMap.sha256).map==&XboxMap&&std::string(storeOf(XboxMap.sha256))=="xbox");
    CHECK(XboxMap.byBuild!=nullptr&&EpicMap.byBuild==nullptr);
    {   // Its map in both directions: every run found again from its build side.
        size_t bad=0;
        for(size_t i=0;i<XboxMap.count;++i){const Run& r=XboxMap.runs[i];bad+=toPinned(XboxMap,r.build)!=r.pinned||toBuild(XboxMap,r.pinned)!=r.build;}
        CHECK(bad==0);
        for(size_t i=1;i<XboxMap.count;++i)CHECK(XboxMap.runs[XboxMap.byBuild[i-1]].build+XboxMap.runs[XboxMap.byBuild[i-1]].size<=XboxMap.runs[XboxMap.byBuild[i]].build);
    }
    {   // The Xbox app's start-up signatures (another compile): the same names, references and order as the pinned list,
        // and the scan of an Xbox image takes them. Last: the scan sets the process's map.
        const auto pinnedList=discovery::candidates(),xboxList=discovery::xboxCandidates();
        CHECK(pinnedList.size()==xboxList.size());
        for(size_t k=0;k<pinnedList.size()&&k<xboxList.size();++k){
            CHECK(std::string(pinnedList[k].name)==xboxList[k].name&&pinnedList[k].refs.size()==xboxList[k].refs.size());
            for(size_t r=0;r<pinnedList[k].refs.size()&&r<xboxList[k].refs.size();++r)CHECK(std::string(pinnedList[k].refs[r].name)==xboxList[k].refs[r].name);
        }
        std::vector<uint8_t> image(0x4000,0xcc);
        auto put32=[&](size_t o,uint32_t v){std::memcpy(&image[o],&v,4);};auto put16=[&](size_t o,uint16_t v){std::memcpy(&image[o],&v,2);};
        std::memset(image.data(),0,0x1000);
        put16(0,0x5a4d);put32(0x3c,0x80);put32(0x80,0x4550);put16(0x84,0x8664);put16(0x86,2);put16(0x94,0xf0);put16(0x98,0x20b);put32(0x98+56,0x4000);
        size_t h=0x188;put32(h+8,0x1000);put32(h+12,0x1000);put32(h+16,0x1000);put32(h+36,0x20000000);
        h+=40;put32(h+8,0x2000);put32(h+12,0x2000);put32(h+16,0x2000);
        unsigned k=0;
        for(const auto& c:xboxList){size_t o=0x1000+k*0x100,j=0;std::istringstream tokens(c.pattern);std::string t;
            while(tokens>>t)image[o+j++]=t=="??"?0:uint8_t(std::stoul(t,nullptr,16));
            for(const auto& r:c.refs){size_t target=std::string(r.name)=="player_manager_global"?0x2000:0x2100+k*0x100;size_t end=o+r.instruction+r.length;put32(end-4,uint32_t(int32_t(target-end)));}
            ++k;}
        discovery::Sampler s([&](uint64_t a,void* out,size_t n){if(a<at||a+n>at+image.size())return false;std::memcpy(out,image.data()+(a-at),n);return true;},Base(at));
        std::string why;try{s.scan(XboxMap.sha256,discovery::PinnedHash);}catch(const std::exception& e){why=e.what();}
        CHECK(why.empty()&&s.signatures.size()==6&&s.base.map()==&XboxMap);
        if(s.signatures.size()==6)CHECK(s.signatures[1].targets.at("player_manager_global")==at+0x2000&&s.signatures[5].targets.at("cutscene_sound_global")==at+0x2600);
        if(!why.empty())std::fprintf(stderr,"xbox scan: %s\n",why.c_str());
    }
    if(failures){std::fprintf(stderr,"image: %u failures\n",failures);return 1;}
    std::puts("image test passed: map, inverse, unmapped, loaded, known builds, moved displacements, frame stack, proxy host");return 0;
}
