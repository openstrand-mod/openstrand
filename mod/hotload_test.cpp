// Feature-module hot reload, the resident core (hotload.h, hotload_name.h) on fake memory and a fake module backend.
// Each protection has a MUTANT_HOTLOAD_* macro this test must fail on (Makefile hotload-test).
#include "hotload.h"
#include "hotload_name.h"
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
using namespace mod::hotload;
static int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"hotload oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
namespace {
// Game memory: a byte map; unreadable outside [Low, High).
struct FakeMemory final : Memory {
    static constexpr uint64_t Low=0x140001000,High=0x140100000;
    std::map<uint64_t,uint8_t> bytes;unsigned writes=0;
    uint8_t at(uint64_t a) const {auto it=bytes.find(a);return it==bytes.end()?0xCC:it->second;}
    bool read(uint64_t a,void* out,size_t n) override {
        if(a<Low||a+n>High)return false;
        for(size_t i=0;i<n;++i){static_cast<uint8_t*>(out)[i]=at(a+i);}
        return true;}
    bool write(uint64_t a,const void* in,size_t n) override {
        if(a<Low||a+n>High){return false;}
        ++writes;
        for(size_t i=0;i<n;++i){bytes[a+i]=static_cast<const uint8_t*>(in)[i];}
        return true;}
    std::vector<uint8_t> get(uint64_t a,size_t n) const {std::vector<uint8_t> v(n);for(size_t i=0;i<n;++i)v[i]=at(a+i);return v;}
};
// A module "image" and what it does when the machine calls it.
struct FakeBackend final : Backend {
    struct Mod {std::string source;uint64_t base=0,size=0x10000;bool pinned=false,attachOk=true;};
    std::vector<std::string> bad;          // sources that fail to stage
    std::optional<Mod> current,candidate;
    bool quiet=true,detachOk=true,detached=false;unsigned discards=0,unloads=0,attaches=0;
    std::vector<uint64_t> mapped;          // images still in the "process"
    uint64_t nextBase=0x7ff000000000;
    std::function<void()> onAttach,onDetach;
    bool stage(const std::string& s,std::string& why) override {
        for(const auto& b:bad)if(b==s){why="bad build";return false;}
        Mod m;m.source=s;m.base=nextBase;nextBase+=0x100000;m.attachOk=s.find("noattach")==std::string::npos;
        m.pinned=s.find("pinned")!=std::string::npos;candidate=m;mapped.push_back(m.base);return true;}
    void discard() override {if(candidate){++discards;unmap(candidate->base);candidate.reset();}}
    bool quiesce() override {return quiet;}
    bool detach() override {if(!detachOk)return false;detached=true;if(onDetach)onDetach();return true;}
    void image(uint64_t& b,uint64_t& s) const override {b=current?current->base:0;s=current?current->size:0;}
    bool unload() override {++unloads;if(!current)return true;const bool pinned=current->pinned;if(!pinned)unmap(current->base);current.reset();return !pinned;}
    bool attach(std::string& why) override {
        ++attaches;if(!candidate){why="none";return false;}
        if(onAttach)onAttach();
        if(!candidate->attachOk){why="refused";return false;}
        current=candidate;candidate.reset();detached=false;return true;}
    void unmap(uint64_t b){for(auto it=mapped.begin();it!=mapped.end();++it)if(*it==b){mapped.erase(it);return;}}
};
const std::vector<uint8_t> Game{0x48,0x89,0x5c,0x24,0x08},Nop{0x90,0x90,0x90,0x90,0x90};
}
static void patchTable() {
    FakeMemory m;PatchTable t;std::string why;
    for(size_t i=0;i<Game.size();++i)m.bytes[0x140002000+i]=Game[i];
    // install keeps the game's bytes and writes the new ones
    auto id=t.install(m,Owner::Module,"nop",0x140002000,Nop,&Game,why);
    CHECK(id>0);CHECK(m.get(0x140002000,5)==Nop);CHECK(t.count(Owner::Module)==1);
    // expected bytes must match
    std::vector<uint8_t> other{1,2,3,4,5};
    CHECK(!t.install(m,Owner::Module,"x",0x140003000,Nop,&other,why));CHECK(m.get(0x140003000,5)!=Nop);
    // no overlap with a patch in the table
    CHECK(!t.install(m,Owner::Module,"over",0x140002004,Nop,nullptr,why));CHECK(m.at(0x140002005)==0xCC);
    // unreadable and oversized
    CHECK(!t.install(m,Owner::Module,"far",0x10,Nop,nullptr,why));
    CHECK(!t.install(m,Owner::Module,"big",0x140004000,std::vector<uint8_t>(65,0x90),nullptr,why));
    // remove puts the game's bytes back
    CHECK(t.remove(m,id,why));CHECK(m.get(0x140002000,5)==Game);CHECK(t.count(Owner::Module)==0);
    // a patch someone else overwrote since is left alone, and stays in the table
    id=t.install(m,Owner::Module,"nop",0x140002000,Nop,&Game,why);CHECK(id>0);
    m.bytes[0x140002002]=0x77;
    CHECK(!t.remove(m,id,why));CHECK(m.at(0x140002002)==0x77);CHECK(t.count(Owner::Module)==1);
    m.bytes[0x140002002]=0x90;CHECK(t.remove(m,id,why));
    // restoreOwner: newest first, the resident's untouched
    PatchTable u;
    auto r1=u.install(m,Owner::Resident,"pool",0x140010000,{1,1,1,1},nullptr,why);
    auto a=u.install(m,Owner::Module,"a",0x140011000,{2,2},nullptr,why);
    auto b=u.install(m,Owner::Module,"b",0x140011002,{3,3},nullptr,why);
    CHECK(r1&&a&&b);
    auto res=u.restoreOwner(m,Owner::Module);
    CHECK(res.restored==2);CHECK(res.conflicts.empty());CHECK(m.get(0x140011000,4)==std::vector<uint8_t>(4,0xCC));
    CHECK(u.count(Owner::Resident)==1);CHECK(m.get(0x140010000,4)==std::vector<uint8_t>(4,1));
    // a conflict is reported, not overwritten
    auto c=u.install(m,Owner::Module,"c",0x140012000,{4,4,4},nullptr,why);CHECK(c);
    m.bytes[0x140012001]=9;
    res=u.restoreOwner(m,Owner::Module);CHECK(res.conflicts.size()==1);CHECK(m.at(0x140012001)==9);
}
static void references() {
    FakeMemory m;PatchTable t;std::string why;
    const uint64_t base=0x7ff000000000,size=0x10000;
    // FF 25 00000000 + absolute target in the module
    std::vector<uint8_t> jmp{0xFF,0x25,0,0,0,0};uint64_t target=base+0x1230;
    for(int i=0;i<8;++i)jmp.push_back(uint8_t(target>>(8*i)));
    CHECK(t.install(m,Owner::Resident,"abs",0x140020000,jmp,nullptr,why));
    CHECK(t.referencesInto(base,size).size()==1);
    CHECK(t.referencesInto(base+size,size).empty());
    // E9 rel32 into the module: the patch sits 0x10000 below a module placed right after it
    PatchTable r;const uint64_t at=0x140030000;const uint64_t mod2=at+5+0x100;
    std::vector<uint8_t> rel{0xE9,0,1,0,0};   // +0x100
    CHECK(r.install(m,Owner::Resident,"rel",at,rel,nullptr,why));
    CHECK(r.referencesInto(mod2,0x1000).size()==1);
    CHECK(r.referencesInto(mod2+0x1000,0x1000).empty());
    // a plain data patch reaches nowhere
    PatchTable d;CHECK(d.install(m,Owner::Resident,"data",0x140040000,{0x10,0,0,0},nullptr,why));
    CHECK(d.referencesInto(base,size).empty());
}
static void handOver() {
    HandOver h;std::string why;
    Entry e;e.kind="spawn";e.schema=2;e.key=7;e.words={1,2,3,4};e.text="titan at 1 2 3";
    CHECK(h.park(e,why));
    Entry dup=e;CHECK(!h.park(dup,why));
    Entry bad=e;bad.key=8;bad.kind="Bad-Kind";CHECK(!h.park(bad,why));
    bad.kind="spawn";bad.text="line\nbreak";CHECK(!h.park(bad,why));
    bad.text=std::string(256,'a');CHECK(!h.park(bad,why));
    Entry other=e;other.key=9;other.schema=3;CHECK(h.park(other,why));
    // only the exact schema is claimed; the other stays for a module that knows it
    auto got=h.claim("spawn",2);CHECK(got.size()==1);CHECK(got.size()==1&&got[0].key==7&&got[0].words[3]==4&&got[0].text=="titan at 1 2 3");
    CHECK(h.size()==1);CHECK(h.left()[0].schema==3);
    CHECK(h.claim("spawn",2).empty());
    for(uint64_t k=100;k<100+HandOver::MaxEntries;++k){Entry x;x.kind="t";x.key=k;h.park(x,why);}
    CHECK(h.size()==HandOver::MaxEntries);
    // data (ABI 2): any bytes, kept exactly; bounded per entry and in all
    HandOver d;Entry s;s.kind="spawnreg";s.schema=1;s.data=std::string("\0\x01\xff state",9);
    CHECK(d.park(s,why));CHECK(d.has("spawnreg"));CHECK(d.bytes()==9);
    auto back=d.claim("spawnreg",1);CHECK(back.size()==1&&back[0].data==s.data);CHECK(!d.has("spawnreg"));
    Entry big=s;big.data.assign(HandOver::MaxData+1,'x');CHECK(!d.park(big,why));CHECK(d.size()==0);
    big.data.assign(HandOver::MaxData,'x');
    for(uint64_t k=0;k<HandOver::MaxTotal/HandOver::MaxData;++k){big.key=k;CHECK(d.park(big,why));}
    big.key=99;big.data="y";CHECK(!d.park(big,why));CHECK(d.bytes()==HandOver::MaxTotal);
}
static void names() {
    const std::string stamp="1234-01dc5f0e1a2b3c4d";
    CHECK(stampOk(stamp));CHECK(!stampOk("1234-01DC"));CHECK(!stampOk("x-01dc5f0e1a2b3c4d"));
    const auto n=stagedName(stamp,7);
    CHECK(n=="modfeat-1234-01dc5f0e1a2b3c4d-7.dll");
    CHECK(stagedGeneration(n,stamp)==7);
    CHECK(stagedGeneration("MODFEAT-1234-01DC5F0E1A2B3C4D-7.DLL",stamp)==7);   // file systems ignore case
    CHECK(!stagedGeneration(n,"1235-01dc5f0e1a2b3c4d"));                         // another process's copy
    CHECK(!stagedGeneration("modfeat-1234-01dc5f0e1a2b3c4d-07.dll",stamp));
    CHECK(!stagedGeneration("modfeat-1234-01dc5f0e1a2b3c4d-.dll",stamp));
    CHECK(!stagedGeneration("..\\modfeat-1234-01dc5f0e1a2b3c4d-7.dll",stamp));
    CHECK(sourceName("modfeat.dll"));CHECK(sourceName("modfeat-k20261125.dll"));CHECK(sourceName("modfeat-test-a.so"));
    CHECK(!sourceName("../modfeat.dll"));CHECK(!sourceName("modfeat\\..\\x.dll"));CHECK(!sourceName("C:modfeat.dll"));
    CHECK(!sourceName("mod.dll"));CHECK(!sourceName("modfeat.exe"));CHECK(!sourceName("modfeat/x.dll"));CHECK(!sourceName(""));
    auto stale=staleStaged({"mod.dll","modfeat.dll",n,stagedName(stamp,6),stagedName("99-0000000000000001",3),"modfeat-x-1.dll"},n);
    CHECK(stale.size()==2);
}
static void machine() {
    FakeMemory m;PatchTable t;Machine x;FakeBackend b;std::string why;HandOver h;
    // first load
    CHECK(x.reload(b,t,m,"modfeat.dll",why)==Outcome::Loaded);CHECK(x.phase()==Phase::Running);CHECK(x.generation()==1);
    const uint64_t first=b.current->base;
    // the module patches the game, parks a timer when it detaches; the next one claims it
    b.onAttach=[&]{h.claim("timer",1);};
    b.onDetach=[&]{Entry e;e.kind="timer";e.schema=1;e.key=1;h.park(e,why);};
    for(size_t i=0;i<Game.size();++i)m.bytes[0x140002000+i]=Game[i];
    CHECK(t.install(m,Owner::Module,"nop",0x140002000,Nop,&Game,why));
    CHECK(x.reload(b,t,m,"modfeat.dll",why)==Outcome::Reloaded);
    CHECK(x.generation()==2);CHECK(b.detached==false);CHECK(m.get(0x140002000,5)==Game);CHECK(t.count(Owner::Module)==0);
    CHECK(h.size()==0);   // parked by the old, claimed by the new
    CHECK(b.current&&b.current->base!=first);
    bool firstGone=true;for(auto a:b.mapped)if(a==first)firstGone=false;CHECK(firstGone);
    // a build that does not stage: the running module is untouched (never detached)
    b.bad={"modfeat-broken.dll"};const auto keep=b.current->base;
    CHECK(x.reload(b,t,m,"modfeat-broken.dll",why)==Outcome::StageFailed);
    CHECK(x.phase()==Phase::Running);CHECK(b.current&&b.current->base==keep);CHECK(!b.detached);
    // busy and refusing modules run on, the candidate is dropped
    b.quiet=false;const auto d0=b.discards;
    CHECK(x.reload(b,t,m,"modfeat.dll",why)==Outcome::Busy);CHECK(x.phase()==Phase::Running);CHECK(b.discards==d0+1);CHECK(!b.candidate);
    b.quiet=true;b.detachOk=false;
    CHECK(x.reload(b,t,m,"modfeat.dll",why)==Outcome::DetachRefused);CHECK(x.phase()==Phase::Running);CHECK(b.current&&b.current->base==keep);
    b.detachOk=true;
    // inside a module call nothing is unloaded
    x.enter();CHECK(x.reload(b,t,m,"modfeat.dll",why)==Outcome::Refused);CHECK(b.current&&b.current->base==keep);x.leave();
    // a new module that refuses to attach: its patches are put back and it is unloaded; no module now
    b.onAttach=[&]{t.install(m,Owner::Module,"half",0x140005000,{7,7},nullptr,why);};
    CHECK(x.reload(b,t,m,"modfeat-noattach.dll",why)==Outcome::AttachFailed);
    CHECK(x.phase()==Phase::Empty);CHECK(t.count(Owner::Module)==0);CHECK(m.get(0x140005000,2)==std::vector<uint8_t>(2,0xCC));CHECK(!b.candidate);
    CHECK(b.mapped.empty());
    b.onAttach=nullptr;
    // from Empty a reload is a first load again
    CHECK(x.reload(b,t,m,"modfeat.dll",why)==Outcome::Loaded);CHECK(x.phase()==Phase::Running);
    // featunload
    CHECK(x.unload(b,t,m,why)==Outcome::Unloaded);CHECK(x.phase()==Phase::Empty);CHECK(b.mapped.empty());
    CHECK(x.unload(b,t,m,why)==Outcome::Refused);
    // an image that does not leave the process is reported, never re-attached as if gone
    CHECK(x.reload(b,t,m,"modfeat-pinned.dll",why)==Outcome::Loaded);
    CHECK(x.reload(b,t,m,"modfeat.dll",why)==Outcome::UnloadPinned);CHECK(x.phase()==Phase::Empty);CHECK(!b.current);
    // a resident patch reaching into the module keeps it loaded and inert; nothing more is loaded until a restart
    CHECK(x.reload(b,t,m,"modfeat.dll",why)==Outcome::Loaded);
    {std::vector<uint8_t> jmp{0xFF,0x25,0,0,0,0};uint64_t to=b.current->base+0x40;for(int i=0;i<8;++i)jmp.push_back(uint8_t(to>>(8*i)));
     CHECK(t.install(m,Owner::Resident,"bad",0x140060000,jmp,nullptr,why));}
    const auto held=b.current->base;
    CHECK(x.reload(b,t,m,"modfeat.dll",why)==Outcome::StillReferenced);CHECK(x.phase()==Phase::Failed);
    bool still=false;for(auto a:b.mapped)if(a==held)still=true;CHECK(still);
    CHECK(x.reload(b,t,m,"modfeat.dll",why)==Outcome::Refused);
    // a module patch someone else overwrote: Failed, the foreign bytes kept
    FakeMemory m2;PatchTable t2;Machine y;FakeBackend b2;
    CHECK(y.reload(b2,t2,m2,"modfeat.dll",why)==Outcome::Loaded);
    CHECK(t2.install(m2,Owner::Module,"p",0x140070000,{1,2,3},nullptr,why));m2.bytes[0x140070001]=0x55;
    CHECK(y.reload(b2,t2,m2,"modfeat.dll",why)==Outcome::RestoreConflict);CHECK(y.phase()==Phase::Failed);CHECK(m2.at(0x140070001)==0x55);
    CHECK(b2.current.has_value());   // not unloaded: the patch may still reach it
}
int main() {
    patchTable();references();handOver();names();machine();
    if(failures){std::fprintf(stderr,"hotload: %d failure(s)\n",failures);return 1;}
    std::puts("hotload: patch table, references, hand-over, names and the reload machine pass");
    return 0;
}
