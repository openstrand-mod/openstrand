// Game-free tests of the achievements rule and the ISteamUserStats012 hook (achievements.h): which uses of the game keep the
// game's achievements and stats from reaching Steam, the vtable patched through the patch table in a fake process, every call
// through the patched slots, the log lines, and the way it fails. Every protection has a mutant (the Makefile).
#include "achievements.h"
#include "codepatch_fake.h"
#include <cstring>
#include <map>
#include <string>
#include "../common/test_support.h"
using namespace mod::achievements;
namespace cp=mod::codepatch;

// The fake Steam: the original methods record what reached them.
struct Reached {unsigned ach=0,statI=0,statF=0,prog=0,store=0;std::string lastAch;};
static Reached reached;
static bool oAch(void*,const char* n){++reached.ach;reached.lastAch=n;return true;}
static bool oStatI(void*,const char*,int32_t){++reached.statI;return true;}
static bool oStatF(void*,const char*,float){++reached.statF;return true;}
static bool oProg(void*,const char*,uint32_t,uint32_t){++reached.prog;return true;}
static bool oStore(void*){++reached.store;return true;}
static bool other(void*){return true;}

struct Fake {
    static constexpr uint64_t Iface=0x500000,Vt=0x510000,Base=0x140000000;
    std::map<uint64_t,uint8_t> mem;cp::MapMemory memory{mem};mod::hotload::PatchTable table;
    uint64_t iface=0;int userStatsCalls=0;bool fatal=false;std::string pinsBad;bool codeOk=true;
    void put8(uint64_t at,uint64_t v){for(int i=0;i<8;++i)mem[at+i]=uint8_t(v>>(8*i));}
    uint64_t get8(uint64_t at){uint64_t v=0;memory.read(at,&v,8);return v;}
    Fake(){
        put8(Iface,Vt);
        for(unsigned s=0;s<20;++s)put8(Vt+s*8,uint64_t(uintptr_t(&other))+s);   // every slot its own address by default
        put8(Vt+slotOffset(Method::SetAchievement),uint64_t(uintptr_t(&oAch)));put8(Vt+slotOffset(Method::SetStatInt),uint64_t(uintptr_t(&oStatI)));
        put8(Vt+slotOffset(Method::SetStatFloat),uint64_t(uintptr_t(&oStatF)));put8(Vt+slotOffset(Method::Progress),uint64_t(uintptr_t(&oProg)));
        put8(Vt+slotOffset(Method::Store),uint64_t(uintptr_t(&oStore)));
        const char ver[]="STEAMUSERSTATS_INTERFACE_VERSION012";for(size_t i=0;i<sizeof ver;++i)mem[Base+kVersionStringRva+i]=uint8_t(ver[i]);
        reached=Reached{};
    }
    Hook::Env env(){
        Hook::Env e;
        e.read=[this](uint64_t a,void* o,size_t n){
            if(memory.read(a,o,n))return true;
            if(a>0x1000000){std::memcpy(o,reinterpret_cast<const void*>(uintptr_t(a)),n);return true;}   // a name the test holds in its own memory
            return false;};
        e.userStats=[this](std::string& why,bool& f){++userStatsCalls;f=fatal;if(!iface)why="not yet";return iface;};
        e.isCode=[this](uint64_t){return codeOk;};
        e.pinsFailure=[this]{return pinsBad;};
        e.imageBase=Base;e.memory=&memory;e.table=&table;return e;
    }
    // A call through the vtable, as the game's thunk makes it: JMP [vtable+slot*8].
    template<class F> F slotFn(Method m){return reinterpret_cast<F>(uintptr_t(get8(Vt+slotOffset(m))));}
};
static bool linesHave(const std::vector<std::string>& lines,const std::string& needle){for(auto& l:lines)if(l.find(needle)!=std::string::npos)return true;return false;}

static void rule(){
    // The table of the rule: each source, whether it holds, whether it taints.
    struct Row{Source s;bool hold,taint;};
    const Row rows[]={{Source::TestCopy,true,false},{Source::TestMode,true,false},{Source::Panel,true,false},{Source::Editor,true,false},
                      {Source::Godmode,true,true},{Source::Spawn,false,true},{Source::Command,false,true},{Source::Action,false,true}};
    for(const auto& r:rows){
        CHECK(isHold(r.s)==r.hold);CHECK(isTaint(r.s)==r.taint);
        Guard g;CHECK(!g.blocked()&&g.why().empty());
        g.hold(r.s,true);g.taint(r.s);
        CHECK(g.blocked());CHECK(g.why().find(name(r.s))!=std::string::npos);
        g.hold(r.s,false);
        // A hold that is not a taint ends with it; a taint stays for the session; Godmode (both) stays because of the taint.
        CHECK(g.blocked()==r.taint);
    }
    {   // Ordinary play: nothing is held back, whatever has been looked at.
        Guard g;Inputs before,now;apply(g,now,before);CHECK(!g.blocked());
        now.commands=0;now.placed=0;now.actions=0;apply(g,now,before);CHECK(!g.blocked());
    }
    {   // apply: holds follow the inputs, counters taint on a rise only.
        Guard g;Inputs before,now;now.panel=true;apply(g,now,before);CHECK(g.blocked()&&g.held(Source::Panel));
        now.panel=false;apply(g,now,before);CHECK(!g.blocked());
        now.placed=1;apply(g,now,before);CHECK(g.blocked()&&g.tainted(Source::Spawn)&&!g.held(Source::Spawn));
        apply(g,now,before);CHECK(g.uses(Source::Spawn)==1);   // the same count again is no new use
        Guard h;Inputs b2,n2;n2.commands=3;apply(h,n2,b2);CHECK(h.tainted(Source::Command)&&!h.tainted(Source::Spawn));
        Guard i;Inputs b3,n3;n3.actions=1;apply(i,n3,b3);CHECK(i.tainted(Source::Action));
        Guard j;Inputs b4,n4;n4.godmode=true;apply(j,n4,b4);CHECK(j.tainted(Source::Godmode));
        n4.godmode=false;apply(j,n4,b4);CHECK(j.blocked()&&j.why()=="tainted: Godmode");   // switched off before the unlock: still held back
        Guard k;Inputs b5,n5;n5.testCopy=true;apply(k,n5,b5);CHECK(k.blocked()&&k.why()=="held: TestCopy");
        Guard l;Inputs b6,n6;n6.testMode=true;n6.editor=true;apply(l,n6,b6);CHECK(l.held(Source::TestMode)&&l.held(Source::Editor));
    }
    {   // A hold is reported before a taint.
        Guard g;g.taint(Source::Spawn);g.hold(Source::Panel,true);CHECK(g.why()=="held: Panel");g.hold(Source::Panel,false);CHECK(g.why()=="tainted: Spawn");
    }
}
static void names(){
    CHECK(sanitize("012",3)=="012");CHECK(sanitize("a\tb\x80",4)=="a?b?");CHECK(sanitize("",0)=="<unreadable>");CHECK(sanitize(nullptr,5)=="<unreadable>");
    std::string long64(100,'x');CHECK(sanitize(long64.c_str(),100).size()==63);
    CHECK(sanitize("ab\0cd",5)=="ab");
    CHECK(slotOf(Method::SetAchievement)==7&&slotOf(Method::SetStatInt)==4&&slotOf(Method::SetStatFloat)==3&&slotOf(Method::Progress)==13&&slotOf(Method::Store)==10);
    CHECK(slotOffset(Method::SetAchievement)==0x38&&slotOffset(Method::Store)==0x50&&slotOffset(Method::SetStatInt)==0x20&&slotOffset(Method::SetStatFloat)==0x18);
    CHECK(achievementLine("012",true,"held: Panel")=="ACHIEVEMENTS SetAchievement 012 (blocked: held: Panel)\n");
    CHECK(achievementLine("012",false,"")=="ACHIEVEMENTS SetAchievement 012 (passed)\n");
    CHECK(statLine("kills",false,5,true,"tainted: Spawn").find("SetStat kills int 5 (blocked: tainted: Spawn)")!=std::string::npos);
    CHECK(statLine("dist",true,1.5,false,"").find("float 1.500 (passed)")!=std::string::npos);
    CHECK(progressLine("012",3,10,true,"x")=="ACHIEVEMENTS IndicateAchievementProgress 012 3/10 (blocked: x)\n");
    CHECK(storeLine(8,false,"").find("(later ones counted)")!=std::string::npos&&storeLine(7,false,"").find("later")==std::string::npos);
    // The pins: five of them, each a concrete signature of the right length in the game's code, wildcards only for displacements.
    const auto& p=pins();CHECK(p.size()==5);
    for(const auto& pin:p){CHECK(pin.rva>=0x1A1F7B0&&pin.rva<=0x1A1F9F0);CHECK(pin.bytes.size()>=30);size_t concrete=0;for(auto b:pin.bytes)concrete+=b>=0;CHECK(concrete>=20);}
    CHECK(p[4].bytes.size()==31&&p[4].bytes.back()==0x50&&p[1].bytes.back()==0x38&&p[2].bytes.back()==0x20&&p[3].bytes.back()==0x18);   // the vtable offsets the thunks jump to
    CHECK(signature("40 ?? 5B")==(std::vector<int16_t>{0x40,-1,0x5B}));CHECK(signature("4").empty());CHECK(signature("zz 40").empty());CHECK(signature("").empty());
}
static void hook(){
    Fake f;Guard guard;Hook h(guard);
    CHECK(h.state()==Hook::State::Off);
    h.step(f.env(),1000);CHECK(h.state()==Hook::State::Off&&f.userStatsCalls==0);   // not armed: nothing asked of Steam
    h.arm();CHECK(h.state()==Hook::State::Waiting);
    h.step(f.env(),1000);CHECK(h.state()==Hook::State::Waiting&&f.userStatsCalls==1);
    h.step(f.env(),1100);CHECK(f.userStatsCalls==1);          // asked again only after the retry delay
    h.step(f.env(),1300);CHECK(f.userStatsCalls==2);
    const uint64_t original=f.get8(Fake::Vt+slotOffset(Method::SetAchievement));
    f.iface=Fake::Iface;h.step(f.env(),1600);
    CHECK(h.state()==Hook::State::Installed);
    CHECK(f.get8(Fake::Vt+slotOffset(Method::SetAchievement))==uint64_t(uintptr_t(&Hook::detSetAchievement)));
    CHECK(f.get8(Fake::Vt+slotOffset(Method::Store))==uint64_t(uintptr_t(&Hook::detStore)));
    CHECK(f.get8(Fake::Vt+slotOffset(Method::Progress))==uint64_t(uintptr_t(&Hook::detProgress)));
    CHECK(f.get8(Fake::Vt+slotOffset(Method::SetStatInt))==uint64_t(uintptr_t(&Hook::detSetStatInt)));
    CHECK(f.get8(Fake::Vt+slotOffset(Method::SetStatFloat))==uint64_t(uintptr_t(&Hook::detSetStatFloat)));
    CHECK(f.get8(Fake::Vt+0x30)==uint64_t(uintptr_t(&other))+6);   // GetAchievement (slot 6) and every other slot untouched
    CHECK(f.get8(Fake::Vt+0x70)==uint64_t(uintptr_t(&other))+14);
    CHECK(linesHave(h.take(),"guard ON"));
    {   // Ordinary play: every call reaches Steam, and is logged as passed.
        auto ach=f.slotFn<bool(*)(void*,const char*)>(Method::SetAchievement);
        CHECK(ach(nullptr,"012"));CHECK(reached.ach==1&&reached.lastAch=="012");
        CHECK(f.slotFn<bool(*)(void*,const char*,int32_t)>(Method::SetStatInt)(nullptr,"kills",5)&&reached.statI==1);
        CHECK(f.slotFn<bool(*)(void*,const char*,float)>(Method::SetStatFloat)(nullptr,"dist",1.5f)&&reached.statF==1);
        CHECK(f.slotFn<bool(*)(void*,const char*,uint32_t,uint32_t)>(Method::Progress)(nullptr,"013",1,5)&&reached.prog==1);
        CHECK(f.slotFn<bool(*)(void*)>(Method::Store)(nullptr)&&reached.store==1);
        const auto lines=h.take();CHECK(linesHave(lines,"SetAchievement 012 (passed)"));CHECK(linesHave(lines,"SetStat kills int 5 (passed)"));CHECK(linesHave(lines,"StoreStats #1 (passed)"));
        CHECK(h.counts().blocked==0&&h.counts().achievements==1);
    }
    {   // A hold: held back, answered true, not reaching Steam, logged with the reason.
        guard.hold(Source::Panel,true);
        const unsigned before=reached.ach;
        CHECK(f.slotFn<bool(*)(void*,const char*)>(Method::SetAchievement)(nullptr,"014"));CHECK(reached.ach==before);
        CHECK(f.slotFn<bool(*)(void*,const char*,int32_t)>(Method::SetStatInt)(nullptr,"kills2",9));CHECK(reached.statI==1);
        CHECK(f.slotFn<bool(*)(void*,const char*,float)>(Method::SetStatFloat)(nullptr,"dist2",2.f));CHECK(reached.statF==1);
        CHECK(f.slotFn<bool(*)(void*,const char*,uint32_t,uint32_t)>(Method::Progress)(nullptr,"014",2,5));CHECK(reached.prog==1);
        CHECK(f.slotFn<bool(*)(void*)>(Method::Store)(nullptr));CHECK(reached.store==1);
        const auto lines=h.take();
        CHECK(linesHave(lines,"SetAchievement 014 (blocked: held: Panel)"));CHECK(linesHave(lines,"SetStat kills2 int 9 (blocked"));
        CHECK(linesHave(lines,"SetStat dist2 float 2.000 (blocked"));CHECK(linesHave(lines,"IndicateAchievementProgress 014 2/5 (blocked"));CHECK(linesHave(lines,"StoreStats #2 (blocked"));
        CHECK(h.counts().blocked==5);
        guard.hold(Source::Panel,false);
        CHECK(f.slotFn<bool(*)(void*,const char*)>(Method::SetAchievement)(nullptr,"015")&&reached.lastAch=="015");   // the hold ended: through again
    }
    {   // A taint: held back from then on, even after the thing that caused it is over.
        guard.taint(Source::Spawn);const unsigned before=reached.ach;
        CHECK(f.slotFn<bool(*)(void*,const char*)>(Method::SetAchievement)(nullptr,"016"));CHECK(reached.ach==before);
        CHECK(linesHave(h.take(),"SetAchievement 016 (blocked: tainted: Spawn)"));
    }
    {   // A stat name is logged once; the later calls are counted.
        auto stat=f.slotFn<bool(*)(void*,const char*,int32_t)>(Method::SetStatInt);
        stat(nullptr,"repeat",1);stat(nullptr,"repeat",2);stat(nullptr,"repeat",3);
        unsigned n=0;for(auto& l:h.take())if(l.find("SetStat repeat")!=std::string::npos)++n;
        CHECK(n==1);
    }
    {   // StoreStats is logged one by one up to the cap, then counted.
        auto store=f.slotFn<bool(*)(void*)>(Method::Store);for(int i=0;i<20;++i)store(nullptr);
        unsigned n=0;for(auto& l:h.take())if(l.find("StoreStats #")!=std::string::npos)++n;
        CHECK(n==kStoreLogged-2);   // two lines were taken before in this test
        CHECK(h.counts().store>=20);
    }
    {   // Restored: every slot back as it was.
        std::string why;CHECK(h.restore(why));
        CHECK(f.get8(Fake::Vt+slotOffset(Method::SetAchievement))==original);
        CHECK(f.get8(Fake::Vt+slotOffset(Method::Store))==uint64_t(uintptr_t(&oStore)));
        CHECK(Hook::current()==nullptr);
    }
}
static void failPaths(){
    {   Fake f;Guard g;Hook h(g);h.arm();f.iface=Fake::Iface;f.put8(Fake::Vt+slotOffset(Method::Store),uint64_t(uintptr_t(&oAch)));   // two slots share one function
        h.step(f.env(),1);CHECK(h.state()==Hook::State::Failed);CHECK(linesHave(h.take(),"share one function"));
        CHECK(f.get8(Fake::Vt+slotOffset(Method::SetAchievement))==uint64_t(uintptr_t(&oAch)));}   // nothing patched
    {   Fake f;Guard g;Hook h(g);h.arm();f.iface=Fake::Iface;f.codeOk=false;h.step(f.env(),1);CHECK(h.state()==Hook::State::Failed);CHECK(linesHave(h.take(),"not code in a loaded module"));}
    {   Fake f;Guard g;Hook h(g);h.arm();f.iface=0x777000;h.step(f.env(),1);CHECK(h.state()==Hook::State::Failed);CHECK(linesHave(h.take(),"vtable is unreadable"));}
    {   Fake f;Guard g;Hook h(g);h.arm();f.fatal=true;h.step(f.env(),1);CHECK(h.state()==Hook::State::Failed);CHECK(linesHave(h.take(),"guard OFF"));}
    {   Fake f;Guard g;Hook h(g);h.arm();   // Steam never ready: gives up after 3 minutes, not before
        h.step(f.env(),1000);CHECK(h.state()==Hook::State::Waiting);
        h.step(f.env(),1000+179000);CHECK(h.state()==Hook::State::Waiting);
        h.step(f.env(),1000+181000);CHECK(h.state()==Hook::State::Failed);CHECK(linesHave(h.take(),"within 3 minutes"));}
    {   Fake f;Guard g;Hook h(g);h.arm();f.iface=Fake::Iface;f.pinsBad="steam stats: SetAchievement thunk differs from the pinned build";   // a thunk differs: logged, still hooks
        h.step(f.env(),1);CHECK(h.state()==Hook::State::Installed);CHECK(linesHave(h.take(),"byte check FAILED: steam stats: SetAchievement thunk"));}
    {   Fake f;Guard g;Hook h(g);h.arm();f.iface=Fake::Iface;f.mem[Fake::Base+kVersionStringRva+34]='3';   // ds.exe asks for another version: logged, still hooks
        h.step(f.env(),1);CHECK(h.state()==Hook::State::Installed);CHECK(linesHave(h.take(),"may use another ISteamUserStats version"));}
    {   Fake f;Guard g;Hook h(g);h.arm();f.iface=Fake::Iface;f.memory.failAt=0;   // the first write is refused: nothing stays patched
        h.step(f.env(),1);CHECK(h.state()==Hook::State::Failed);CHECK(linesHave(h.take(),"could not be patched"));
        CHECK(f.get8(Fake::Vt+slotOffset(Method::SetAchievement))==uint64_t(uintptr_t(&oAch)));}
    {   Fake f;Guard g;Hook h(g);h.arm();f.iface=Fake::Iface;   // the vtable changed between the read and the write: refused (expect)
        auto e=f.env();auto realRead=e.read;int reads=0;
        e.read=[&](uint64_t a,void* o,size_t n){bool ok=realRead(a,o,n);if(a==Fake::Vt+slotOffset(Method::Store)&&++reads==1)f.put8(a,uint64_t(uintptr_t(&other))+99);return ok;};
        h.step(e,1);CHECK(h.state()==Hook::State::Failed);CHECK(linesHave(h.take(),"could not be patched"));
        CHECK(f.get8(Fake::Vt+slotOffset(Method::SetAchievement))==uint64_t(uintptr_t(&oAch)));}   // the ones already written went back
}
int main(){
    rule();names();hook();failPaths();
    if(!failures)std::puts("achievements checks passed");
    return failures?1:0;
}
