// Title flow (B9), difficulty match and subtitle relay rules (titleflow.h, settingsmatch.h, subrelay.h), without a game.
#include "titleflow.h"
#include "settingsmatch.h"
#include "subrelay.h"
#include "codepatch_fake.h"
#include "../common/test_support.h"
#include <cstring>
#include <map>
using mod::groupevents::Event;
namespace of=world::orderflags;

// Fake memory for the native New Game candidate: the three pinned prologues, the GameModule slot and the application
// object's vtable. Unknown addresses read as 0xcc so a mistaken read is visible, not mistaken for pinned code.
struct NewGameFake {
    uint64_t base=0x140000000;
    bool titleReady=true,badTarget=false;
    std::vector<uint8_t> start{0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x91,0x10,0x01,0x00,0x00};
    std::vector<uint8_t> flow{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8};
    std::vector<uint8_t> area{0x48,0x89,0x0d,0x11,0x22,0x33,0x44,0xc3};
    std::vector<uint8_t> world{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x83,0x3d,0x11,0x22,0x33,0x44,0x00,0x48,0x8b,0xfa};
    std::vector<uint8_t> update{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x40};
    // The pre-accept sentinel both the constructor (0x326f2d3) and the page init (0x32786bb) write: WORD 0x02ff at +0x130.
    std::vector<uint8_t> startTypeSentinel{0x66,0xc7,0x83,0x30,0x01,0x00,0x00,0xff,0x02};
    uint64_t updateSlot=0;   // 0: the pinned Update; else what the vtable slot holds
    // The UI hub chain the New Game accept's input lock goes through: U -> [U+0x158] -> flags at +0x20, bit 3.
    uint64_t uiHub=0x5000,uiLocks=0x6000,uiLockFlags=0;bool uiHubVtableOk=true;
    // Live DSUITitleMenuFunction fake object for read-only pre-accept field inspection (no title-memory writes).
    uint64_t titleObj=0x9000,titleCueArg=0x9110,titleFadeTarget=0x90a0,titleFadeOwner=0x9050,titleFadeCallback=0x90d0;
    bool titleVtableOk=true,titleFadeOwnerReadable=true;
    int8_t titleStartType=-1;   // the pinned pre-accept sentinel (the ctor/page init write 0x02ff at +0x130)
    uint8_t titleDiff=3;
    bool read(uint64_t at,void* out,size_t n){
        auto copy=[&](const std::vector<uint8_t>& v){if(n>v.size())return false;std::memcpy(out,v.data(),n);return true;};
        if(at==base+mod::titleflow::TitleUpdateRva)return copy(update);
        if(at==base+mod::titleflow::TitleMenuVtableRva+mod::titleflow::TitleUpdateSlot*8){
            uint64_t v=updateSlot?updateSlot:base+mod::titleflow::TitleUpdateRva;if(n>8)return false;std::memcpy(out,&v,n);return true;}
        if(at==base+mod::titleflow::NewGameStartRva)return copy(start);
        if(at==base+mod::titleflow::NewGameFlowRva)return copy(flow);
        if(at==base+mod::titleflow::NewGameSetAreaRva)return copy(area);
        if(at==base+mod::titleflow::NewGameStartWorldRva)return copy(world);
        if(at==base+mod::titleflow::TitleStartTypeCtorSite||at==base+mod::titleflow::TitleStartTypeInitSite)
            return copy(startTypeSentinel);
        // OnPressAcceptFontSize's seven direct call/jump targets, encoded as the exe has them.
        struct Site{uint64_t at,target;bool tail;const char* name;};
        static const Site sites[]={
            {0x3279de4,0x3284870,false,"start cue"},{0x3279dfe,0x1b56940,false,"root fade"},
            {0x3279e0a,0x30125a0,false,"UI globals"},{0x3279e17,0x300e240,false,"input lock"},
            {0x3279e1c,0x2dd4170,false,"profile getter"},{0x3279e31,0x2dcf930,false,"profile set"},
            {0x3279e67,0x2dcdab0,true,"settings save"}};
        for(const auto& c:sites)if(at>=base+c.at&&at<base+c.at+5){   // any read inside the 5-byte call (codepins reads the rel32 alone)
            const uint64_t off=at-(base+c.at);
            if(off+n>5)return false;
            const uint64_t target=c.target+(badTarget&&std::string(c.name)=="profile set"?1:0);
            uint8_t b[5];b[0]=c.tail?0xe9:0xe8;
            const int32_t rel=int32_t(int64_t(target)-int64_t(c.at+5));std::memcpy(b+1,&rel,4);
            std::memcpy(out,b+off,n);return true;}
        if(at==base+mod::game::GameModule::Slot){uint64_t v=titleReady?0:base+0x100;if(n>8)return false;std::memcpy(out,&v,n);return true;}
        if(at==base+mod::titleflow::AppGlobalRva){uint64_t v=titleReady?base+0x3bbd988:0;if(n>8)return false;std::memcpy(out,&v,n);return true;}
        if(at==base+mod::game::UIHub::Slot){if(n>8)return false;std::memcpy(out,&uiHub,n);return true;}
        if(uiHub&&at==uiHub){uint64_t v=uiHubVtableOk?base+mod::game::UIHub::Vtable:0;if(n>8)return false;std::memcpy(out,&v,n);return true;}
        if(uiHub&&at==uiHub+mod::game::UIHub::InputLock){if(n>8)return false;std::memcpy(out,&uiLocks,n);return true;}
        if(uiLocks&&at==uiLocks+mod::game::UIHub::InputLockFlags){if(n>8)return false;std::memcpy(out,&uiLockFlags,n);return true;}
        if(titleObj&&at==titleObj){uint64_t v=titleVtableOk?base+mod::titleflow::TitleMenuVtableRva:0x1234;if(n>8)return false;std::memcpy(out,&v,n);return true;}
        if(titleObj&&at==titleObj+mod::titleflow::TitleStartType){if(n>1)return false;std::memcpy(out,&titleStartType,n);return true;}
        if(titleObj&&at==titleObj+mod::titleflow::TitleDifficulty){if(n>1)return false;std::memcpy(out,&titleDiff,n);return true;}
        if(titleObj&&at==titleObj+mod::titleflow::TitleCueArg){if(n>8)return false;std::memcpy(out,&titleCueArg,n);return true;}
        if(titleObj&&at==titleObj+mod::titleflow::TitleFadeTarget){if(n>8)return false;std::memcpy(out,&titleFadeTarget,n);return true;}
        if(titleObj&&at==titleObj+mod::titleflow::TitleFadeOwner){if(n>8)return false;std::memcpy(out,&titleFadeOwner,n);return true;}
        if(titleFadeOwner&&at==titleFadeOwner+mod::titleflow::TitleFadeOwnerSlot){
            if(!titleFadeOwnerReadable||n>8)return false;
            std::memcpy(out,&titleFadeCallback,n);return true;}
        std::memset(out,0xcc,n);return true;
    }
    mod::discovery::Sampler sampler(){mod::discovery::Sampler s([this](uint64_t a,void* p,size_t n){return read(a,p,n);},base);s.sections={{base,0x4000000,true}};return s;}
};

// The pinned boot-splash update site (vtable 0x3E94988 slot 14): the slot must hold vfunc_14 0x3278770 and the function's
// prologue must match. Unknown reads return false so a mistaken read is refused, never accepted.
struct SplashFake {
    uint64_t base=0x140000000;
    uint64_t slotValue=0;   // 0: the pinned update
    std::vector<uint8_t> prologue{0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x83,0xec,0x30};
    bool readable=true;
    bool read(uint64_t at,void* out,size_t n){
        if(!readable)return false;
        if(at==base+mod::titleflow::SplashVtableRva+mod::titleflow::SplashSlot*8){
            const uint64_t v=slotValue?slotValue:base+mod::titleflow::SplashUpdateRva;
            if(n>8)return false;
            std::memcpy(out,&v,n);return true;}
        if(at==base+mod::titleflow::SplashUpdateRva){
            if(n>prologue.size())return false;
            std::memcpy(out,prologue.data(),n);return true;}
        std::memset(out,0xcc,n);return true;
    }
    mod::discovery::Sampler sampler(){
        mod::discovery::Sampler s([this](uint64_t a,void* p,size_t n){return read(a,p,n);},base);
        s.sections={{base,0x4000000,true}};return s;}
};

static void splash(){
    using namespace mod::titleflow;
    // The pinned site: vtable 0x3E94988 slot 14 -> vfunc_14 0x3278770 and its exact prologue.
    {SplashFake f;auto s=f.sampler();CHECK(verifySplash(s).empty());}
    // A different slot value is refused (a moved vtable or another function).
    {SplashFake f;f.slotValue=f.base+0x123456;auto s=f.sampler();CHECK(verifySplash(s).find("vtable differs")!=std::string::npos);}
    // The right slot value with a moved function body is refused too (the prologue pin).
    {SplashFake f;f.prologue[0]=0x4c;auto s=f.sampler();CHECK(verifySplash(s).find("prologue differs")!=std::string::npos);}
    // Unreadable memory is never mistaken for the pinned site.
    {SplashFake f;f.readable=false;auto s=f.sampler();CHECK(!verifySplash(s).empty());}
}

static void title(){
    using namespace mod::titleflow;
    auto a=parse("3 12");CHECK(a&&a->type==3&&a->index==12);
    CHECK(parse(" 0,0 ")&&parse("15 999"));
    CHECK(!parse("")&&!parse("3")&&!parse("16 1")&&!parse("1 1000")&&!parse("a b")&&!parse("1 2 3")&&!parse("-1 2")&&!parse("99999999999 1"));
    // Splash skip: the page-on state (0) and the same pre-logo step one update later (1), both next 1. Never when the
    // config is off, the next is not the page-on value, a settings-reset dialog is open, or a dialog/logo state is current.
    CHECK(skipSplash(true,0,1,false));
    CHECK(skipSplash(true,1,1,false));
    CHECK(!skipSplash(false,0,1,false)&&!skipSplash(false,1,1,false));
    CHECK(!skipSplash(true,0,2,false)&&!skipSplash(true,1,2,false));
    CHECK(!skipSplash(true,0,1,true)&&!skipSplash(true,1,1,true));
    CHECK(!skipSplash(true,2,1,false)&&!skipSplash(true,3,1,false)&&!skipSplash(true,4,1,false));
    CHECK(!skipSplash(true,5,1,false)&&!skipSplash(true,6,1,false)&&!skipSplash(true,7,1,false));
    // Session key hashing: empty -> default key 1; named -> deterministic 52-bit key != 1.
    CHECK(sessionKeyOf("")==of::TitleDefaultKey);
    const int64_t ka=sessionKeyOf("camp-a"),kb=sessionKeyOf("camp-b");
    CHECK(ka>=1&&ka<=of::TitleKeyMost&&ka==sessionKeyOf("camp-a")&&ka!=kb&&ka!=of::TitleDefaultKey);
    // Title UI classification: TitleMenu and SaveDataLoadMenu only, plus CommonDialogueMenu while already on title; never in world.
    mod::ui::State u;u.menuKnown=true;u.page=0x1000;
    u.pageId=TitlePageId;CHECK(isTitleUi(u,false,false)&&!isTitleUi(u,true,true));
    u.pageId=SaveLoadPageId;CHECK(isTitleUi(u,false,false)&&!isTitleUi(u,true,false));
    u.pageId=9;CHECK(!isTitleUi(u,false,false)&&!isTitleUi(u,false,true));   // SplashScreenMenu
    u.pageId=7;CHECK(!isTitleUi(u,false,true));                              // LoadingScreenMenu
    u.pageId=CommonDialogPageId;CHECK(!isTitleUi(u,false,false)&&isTitleUi(u,false,true)&&!isTitleUi(u,true,true));
    // Native New Game candidate: the pinned bytes are read-only confirmed and the title readiness is the title-load guard;
    // the starter still fails closed with the exact missing evidence (a live menu instance and live call evidence).
    {NewGameFake f;auto s=f.sampler();
     CHECK(newGamePinsDiffer(s).empty()&&newGameTitleReady(s));
     const auto why=verifyNewGame(s);
     CHECK(why.find("OnStartGameFlowImpl")!=std::string::npos&&why.find("instance")!=std::string::npos);
     std::string w;CHECK(!startNewGameNative(s,2,w)&&w==why);}
    {NewGameFake f;f.titleReady=false;auto s=f.sampler();CHECK(!newGameTitleReady(s));}
    {NewGameFake f;f.flow[3]=0x00;auto s=f.sampler();   // a changed prologue byte is refused by name
     CHECK(newGamePinsDiffer(s).find("OnStartGameFlowImpl")!=std::string::npos);
     CHECK(verifyNewGame(s).find("not confirmed")!=std::string::npos);}
    {NewGameFake f;f.badTarget=true;auto s=f.sampler();  // a moved start-chain call target is refused by name
     CHECK(newGamePinsDiffer(s).find("profile set target differs")!=std::string::npos);}
    {NewGameFake f;f.startTypeSentinel[7]=0;auto s=f.sampler();   // the -1 sentinel byte is pinned, not guessed
     CHECK(newGamePinsDiffer(s).find("start type sentinel")!=std::string::npos);}
    {   // unreadable memory is never mistaken for a pinned candidate
        mod::discovery::Sampler dummy([](uint64_t,void*,size_t){return false;},0x140000000ull);
        std::string why;CHECK(!verifyNewGame(dummy).empty()&&!startNewGameNative(dummy,2,why)&&why.find("not confirmed")!=std::string::npos);}
}

static void titleGate(){
    using namespace mod::titleflow;
    // Off by default: Continue/Load always allowed.
    {LoadInput in;in.enabled=false;in.gating=true;in.allowed=false;in.newGameArmed=true;auto v=decideLoad(in);CHECK(v.allow&&v.why==GateWhy::Off);}
    // In world: title gate never interferes.
    {LoadInput in;in.enabled=true;in.inWorld=true;in.gating=true;in.allowed=false;in.newGameArmed=true;auto v=decideLoad(in);CHECK(v.allow&&v.why==GateWhy::InWorld);}
    // Own bypass always passes.
    {LoadInput in;in.own=true;in.enabled=true;in.gating=true;in.allowed=false;in.newGameArmed=true;auto v=decideLoad(in);CHECK(v.allow&&v.why==GateWhy::Own);}
    // New Game active refuses Continue/Load.
    {LoadInput in;in.enabled=true;in.newGameArmed=true;in.gating=false;in.allowed=true;auto v=decideLoad(in);CHECK(!v.allow&&v.why==GateWhy::NewGameActive);}
    // Waiting for leader refuses Continue/Load.
    {LoadInput in;in.enabled=true;in.gating=true;in.allowed=false;auto v=decideLoad(in);CHECK(!v.allow&&v.why==GateWhy::WaitingForLeader);}
    // Allowed with pinned slot refuses mismatched slot and allows exact slot.
    {LoadInput in;in.enabled=true;in.gating=false;in.allowed=true;in.requiredSlot=ContinueSpec;in.requested=Spec{1,0};
     auto v=decideLoad(in);CHECK(!v.allow&&v.why==GateWhy::WrongSlot);
     in.requested=ContinueSpec;v=decideLoad(in);CHECK(v.allow&&v.why==GateWhy::Allowed);}
    // Published hook check + Bypass + refusal ring.
    resetGateCounts();takeLoadRefusals();
    GateView gv;gv.enabled=true;gv.gating=true;gv.allowed=false;publishGate(gv);
    CHECK(!checkLoad(15,255,1000).allow);
    {Bypass guard;CHECK(checkLoad(15,255,1000).allow);}
    auto refs=takeLoadRefusals();CHECK(refs.size()==1&&refs[0].requested==ContinueSpec&&refs[0].why==GateWhy::WaitingForLeader);
    auto cnt=gateCounts();CHECK(cnt.checked==2&&cnt.refused==1);
    publishGate(GateView{});
}

static void titleDetour(){
    using namespace mod::titleflow;
    std::map<uint64_t,uint8_t> bytes;
    mod::codepatch::MapMemory mem(bytes);
    mod::hotload::PatchTable table;
    mod::codepatch::Arena arena(mem,0);
    // Anchor base near the fake arena so Rel5 stays within 2 GiB on any host.
    uint8_t* anchor=arena.take(16);CHECK(anchor!=nullptr);
    const uint64_t base=reinterpret_cast<uint64_t>(anchor)-LoadRva+0x1000;
    const uint64_t at=base+LoadRva;
    const uint8_t orig[6]={0x40,0x56,0x41,0x54,0x41,0x57};
    for(size_t i=0;i<6;++i)bytes[at+i]=orig[i];
    // Wrong bytes are refused without changing memory.
    {mod::codepatch::Group g("bad",mem,table);bytes[at]=0x90;uint64_t entry=0;std::string why;
     CHECK(!buildLoadDetour(g,mem,arena,base,0x12345678,entry,why)&&!why.empty()&&!g.live());
     bytes[at]=orig[0];}
    // Valid prologue installs Rel5+NOP and builds a trampoline copying the 6 stolen bytes + Ind14 back to at+6.
    mod::codepatch::Group g("title load gate",mem,table);
    uint64_t entry=0;std::string why;
    CHECK(buildLoadDetour(g,mem,arena,base,reinterpret_cast<uint64_t>(anchor),entry,why)&&why.empty()&&entry!=0&&g.live());
    CHECK(bytes[at]==0xe9&&bytes[at+5]==0x90);
    const uint8_t* tramp=reinterpret_cast<const uint8_t*>(entry);
    CHECK(std::memcmp(tramp,orig,6)==0&&tramp[6]==0xff&&tramp[7]==0x25);
    uint64_t backTo=0;std::memcpy(&backTo,tramp+12,8);CHECK(backTo==at+6);
    CHECK(g.restore(why)&&!g.live());
    for(size_t i=0;i<6;++i)CHECK(bytes[at+i]==orig[i]);
}

// The menu's own Continue: held like the load, kept as a refusal, but not told as a load that passed.
static void continueGate(){
    using namespace mod::titleflow;GateView v;v.enabled=true;v.gating=true;v.allowed=false;publishGate(v);takeLoadRefusals();takeLoadPasses();
    CHECK(!continueMayStart(5));const auto r=takeLoadRefusals();CHECK(r.size()==1&&r[0].requested.type==ContinueSpec.type&&r[0].why==GateWhy::WaitingForLeader);
    v.gating=false;v.allowed=true;publishGate(v);CHECK(continueMayStart(6)&&takeLoadPasses().empty()&&takeLoadRefusals().empty());
    CHECK(checkLoad(ContinueSpec.type,ContinueSpec.index,7).allow&&takeLoadPasses().size()==1);publishGate({});
    std::map<uint64_t,uint8_t> bytes;mod::codepatch::MapMemory mem(bytes);mod::hotload::PatchTable table;mod::codepatch::Arena arena(mem,0);
    uint8_t* anchor=arena.take(16);const uint64_t base=reinterpret_cast<uint64_t>(anchor)-ContinueRva+0x1000,at=base+ContinueRva;const uint8_t orig[6]={0x40,0x53,0x48,0x83,0xec,0x20};
    for(size_t i=0;i<6;++i)bytes[at+i]=orig[i];
    mod::codepatch::Group g("title continue gate",mem,table);uint64_t entry=0;std::string why;
    CHECK(buildContinueDetour(g,mem,arena,base,reinterpret_cast<uint64_t>(anchor),entry,why)&&bytes[at]==0xe9&&!std::memcmp(reinterpret_cast<const uint8_t*>(entry),orig,6));
    CHECK(g.restore(why)&&bytes[at]==0x40);
}

static Event titleMsg(int64_t key,of::TitlePhase phase,uint32_t nonce,int64_t party,bool leader,bool own,uint64_t stamp,int64_t age=0,
                      uint8_t diff=uint8_t(of::TitleDiffNone),uint16_t sType=uint16_t(of::TitleSaveTypeNone),uint16_t sIdx=uint16_t(of::TitleSaveIndexNone),const char* name="ann"){
    Event e=mod::titleflow::toEvent(key,phase,nonce,diff,sType,sIdx);
    e.party=party;e.leader=leader;e.own=own;e.stamp=stamp;e.age=age;e.name=name;
    return e;
}

static void titleCoordinator(){
    using namespace mod::titleflow;
    const int64_t sess=sessionKeyOf("party-1");
    // 1. Disabled coordinator preserves existing title/saves completely (no events, no gating).
    {Coordinator off(false,sess);
     auto st=off.step(true,false,1000);
     CHECK(st.say.empty()&&!st.gate.enabled&&!st.gate.gating&&st.gate.allowed&&!st.triggerNewGame&&!st.triggerLoad);
     CHECK(!off.readyNewGame(2,1000).empty()&&!off.startNewGame(2,1000).empty());}

    // 2. Owned server: host & guest synchronized New Game, opt-in requirement, idempotency, Continue/Load gating.
    Coordinator host(true,sess),guest(true,sess);
    host.hear(titleMsg(sess,of::TitleWaiting,0,10,true,true,1),1000);
    guest.hear(titleMsg(sess,of::TitleWaiting,0,20,false,true,2),1000);
    guest.hear(titleMsg(sess,of::TitleWaiting,0,10,true,false,1),1000);
    CHECK(host.isLeader()&&!guest.isLeader()&&guest.sawOwner());
    // Guest cannot issue leader actions when an owner exists.
    CHECK(!guest.startNewGame(2,1000).empty()&&!guest.gateLoad(1000).empty()&&!guest.allowLoad(std::nullopt,1000).empty());
    // Entering title: host is not gated; guest waiting on owned server IS gated before host releases.
    auto hs=host.step(true,false,1000);CHECK(hs.say.size()==1&&!hs.gate.gating&&hs.gate.allowed);
    auto gs=guest.step(true,false,1000);CHECK(gs.say.size()==1&&gs.gate.gating&&!gs.gate.allowed);
    // Foreign session messages are completely harmless.
    guest.hear(titleMsg(sessionKeyOf("foreign"),of::TitleStartNewGame,9,10,true,false,99,0,4),1100);
    CHECK(guest.peerCount()==1);
    // Non-leader attempting to issue StartNewGame/AllowLoad on an owned server is ignored.
    guest.hear(titleMsg(sess,of::TitleAllowLoad,9,30,false,false,99,0,255,15,255,"eve"),1100);
    gs=guest.step(true,false,1200);CHECK(gs.gate.gating&&!gs.gate.allowed&&!gs.triggerLoad&&!gs.triggerNewGame);
    // Host starts synchronized New Game (difficulty 3): fires ONCE on host (idempotent on repeat call & next tick).
    CHECK(host.startNewGame(3,2000).empty());
    CHECK(host.startNewGame(3,2000).empty());   // idempotent
    hs=host.step(true,false,2000);CHECK(hs.triggerNewGame&&hs.newGameDifficulty==3&&hs.newGameNonce==1&&hs.gate.newGameArmed&&hs.say.size()==1);
    auto hs2=host.step(true,false,2500);CHECK(!hs2.triggerNewGame&&hs2.gate.newGameArmed&&hs2.say.empty());   // idempotent
    // Stale event (age >= 60 s) is ignored by guest.
    guest.hear(titleMsg(sess,of::TitleStartNewGame,1,10,true,false,10,60,3),2100);
    gs=guest.step(true,false,2100);CHECK(!gs.gate.newGameArmed&&!gs.triggerNewGame);
    // Fresh StartNewGame arrives on guest who has NOT readied yet: Continue/Load is gated, New Game does NOT auto-fire!
    guest.hear(titleMsg(sess,of::TitleStartNewGame,1,10,true,false,10,0,3),2200);
    gs=guest.step(true,false,2200);CHECK(gs.gate.newGameArmed&&gs.gate.gating&&!gs.gate.allowed&&!gs.triggerNewGame);
    // Guest explicitly opts in (readyNewGame) -> fires ONCE with host's difficulty and nonce; idempotent thereafter.
    CHECK(guest.readyNewGame(3,2300).empty());
    CHECK(guest.readyNewGame(3,2300).empty());   // idempotent
    gs=guest.step(true,false,2300);CHECK(gs.triggerNewGame&&gs.newGameDifficulty==3&&gs.newGameNonce==1&&gs.say.size()==1);
    auto gs2=guest.step(true,false,2400);CHECK(!gs2.triggerNewGame&&gs2.say.empty());
    // Stale older nonce / older stamp cannot regress peer state.
    guest.hear(titleMsg(sess,of::TitleAllowLoad,2,10,true,false,20,0,255,15,255),3000);
    guest.hear(titleMsg(sess,of::TitleGateLoad,1,10,true,false,21),3050);   // older nonce than 2: ignored!
    guest.hear(titleMsg(sess,of::TitleGateLoad,5,10,true,false,15),3060);   // older stamp than 20: ignored!
    gs=guest.step(true,false,3100);CHECK(!gs.gate.gating&&gs.gate.allowed&&gs.gate.requiredSlot==ContinueSpec&&gs.triggerLoad&&gs.loadSpec==ContinueSpec&&gs.loadNonce==2);
    gs2=guest.step(true,false,3200);CHECK(!gs2.triggerLoad);   // idempotent: does not trigger load twice
    // Cancel advances cancelledNonce so stale pre-cancel AllowLoad/StartNewGame cannot re-arm.
    CHECK(guest.cancel(4000).empty());
    guest.hear(titleMsg(sess,of::TitleStartNewGame,2,10,true,false,30,0,1),4050);   // nonce 2 <= cancelledNonce 2: ignored
    gs=guest.step(true,false,4100);CHECK(!gs.gate.newGameArmed&&!gs.triggerNewGame);
    // GateLoad from host (nonce 3 > cancelledNonce) gates guest; host itself stays allowed.
    CHECK(host.gateLoad(5000).empty());
    hs=host.step(true,false,5000);CHECK(hs.gate.gating&&hs.gate.allowed);
    guest.hear(titleMsg(sess,of::TitleGateLoad,3,10,true,false,40),5050);
    gs=guest.step(true,false,5100);CHECK(gs.gate.gating&&!gs.gate.allowed);
    // Entering world withdraws cleanly once, clears gate, and NEVER triggers New Game or Load during gameplay.
    guest.hear(titleMsg(sess,of::TitleAllowLoad,4,10,true,false,50,0,255,1,0),6000);
    gs=guest.step(false,true,6000);CHECK(!gs.gate.gating&&gs.gate.allowed&&!gs.triggerLoad&&!gs.triggerNewGame&&gs.say.size()==1&&gs.say[0].value==of::TitleIdle);
    gs2=guest.step(false,true,6500);CHECK(gs2.say.empty()&&!gs2.triggerLoad&&!gs2.triggerNewGame);
    CHECK(guest.describe(6500).find("in_world=1")!=std::string::npos);
}

static void titleEpoch(){
    using namespace mod::titleflow;
    const int64_t sess=sessionKeyOf("epoch-test");
    Coordinator c(true,sess);
    c.hearEpoch("srv1");   // the first answer of this process: configure() already started clean
    c.hear(titleMsg(sess,of::TitleWaiting,0,10,true,true,1),1000);    // own: the leader
    c.hear(titleMsg(sess,of::TitleWaiting,0,20,false,false,2),1000);  // a peer
    CHECK(c.isLeader()&&c.sawOwner()&&c.peerCount()==1);
    auto st=c.step(true,false,1100);
    for(auto& l:st.log)CHECK(l.find("epoch changed")==std::string::npos);
    c.hearEpoch("srv1");   // the same server process: nothing is forgotten
    CHECK(c.peerCount()==1&&c.isLeader()&&c.sawOwner());
    c.hearEpoch("srv2");   // a restart: its peers, owner and the local title phase are gone
    CHECK(c.peerCount()==0&&!c.isLeader()&&!c.sawOwner()&&c.phase()==of::TitleIdle);
    auto restarted=c.step(true,false,1200);
    bool noted=false;for(auto& l:restarted.log)if(l.find("epoch changed")!=std::string::npos)noted=true;
    CHECK(noted);
    auto again=c.step(true,false,1300);   // said once
    for(auto& l:again.log)CHECK(l.find("epoch changed")==std::string::npos);
}

// The players' own title with no command (the default flow): the host (the server's owner) leads by what it does on the title.
static void titleAuto(){
    using namespace mod::titleflow;
    const int64_t sess=sessionKeyOf("auto");
    auto has=[](const std::vector<std::string>& log,const char* what){for(auto& l:log)if(l.find(what)!=std::string::npos)return true;return false;};
    // 1. A guest waits while the host is on the title.
    Coordinator host(true,sess),guest(true,sess);host.watchLoads(true);guest.watchLoads(true);
    host.hear(titleMsg(sess,of::TitleWaiting,0,10,true,true,1),1000);
    guest.hear(titleMsg(sess,of::TitleWaiting,0,20,false,true,2),1000);
    auto hs=host.step(true,false,1000);CHECK(!hs.gate.gating&&hs.gate.allowed);
    guest.hear(titleMsg(sess,of::TitleWaiting,0,10,true,false,3),1100);
    auto gs=guest.step(true,false,1100);CHECK(gs.gate.gating&&!gs.gate.allowed);
    // 2. The host's own Continue goes through the gate: it releases the guests (said once, from its loading screen too), and
    //    the host is never loaded a second time by its own release.
    CHECK(host.titleLoadSeen(ContinueSpec,1200).find("released")!=std::string::npos);
    CHECK(host.titleLoadSeen(ContinueSpec,1210).empty());
    hs=host.step(false,false,1300);
    CHECK(hs.say.size()==1&&hs.say[0].value==of::TitleAllowLoad&&hs.say[0].data[2]==15&&hs.say[0].data[3]==255&&hs.say[0].data[0]>=1&&!hs.triggerLoad);
    const uint32_t released=uint32_t(hs.say.empty()?0:hs.say[0].data[0]);
    hs=host.step(true,false,1400);CHECK(!hs.triggerLoad&&hs.gate.allowed);
    //    The guest hears it: its game continues too, once.
    guest.hear(titleMsg(sess,of::TitleAllowLoad,released,10,true,false,4,0,uint8_t(of::TitleDiffNone),15,255),1500);
    gs=guest.step(true,false,1500);CHECK(gs.triggerLoad&&gs.loadSpec==ContinueSpec&&!gs.gate.gating&&gs.gate.allowed);
    gs=guest.step(true,false,1600);CHECK(!gs.triggerLoad);
    // 3. The host reaches the world after its load: it withdraws (idle), no New Game is said.
    hs=host.step(false,true,30000);CHECK(hs.say.size()==1&&hs.say[0].value==of::TitleIdle&&!has(hs.log,"New Game"));
    //    Another slot than Continue releases the guests to pick their own (no slot, nothing loaded for them).
    {Coordinator h(true,sess);h.watchLoads(true);h.hear(titleMsg(sess,of::TitleWaiting,0,10,true,true,1),1000);h.step(true,false,1000);
     CHECK(!h.titleLoadSeen(Spec{1,2},1100).empty());auto x=h.step(false,false,1200);
     CHECK(x.say.size()==1&&x.say[0].value==of::TitleAllowLoad&&x.say[0].data[2]==double(of::TitleSaveTypeNone));}
    // 4. A guest whose host is already in the world (idle, or no fresh entry) waits for nobody.
    {Coordinator late(true,sess);late.hear(titleMsg(sess,of::TitleWaiting,0,30,false,true,1),30000);
     late.hear(titleMsg(sess,of::TitleIdle,0,10,true,false,5),30000);
     CHECK(late.sawOwner());auto l=late.step(true,false,30100);CHECK(!l.gate.gating&&l.gate.allowed);}
    {Coordinator old(true,sess);old.hear(titleMsg(sess,of::TitleWaiting,0,10,true,false,1),1000);
     auto o=old.step(true,false,1000);CHECK(o.gate.gating);
     o=old.step(true,false,1000+KeepMs+1);CHECK(!o.gate.gating&&o.gate.allowed);}   // the host's title entry expired
    // 5. The host leaves the title for the world without a load: a New Game. Its StartNewGame is said, renewed while the
    //    hold lasts, then it withdraws; nothing is started in its own game again.
    {Coordinator h(true,sess);h.watchLoads(true);h.hear(titleMsg(sess,of::TitleWaiting,0,10,true,true,1),1000);h.step(true,false,1000);
     h.step(false,false,3000);   // its fade and loading screen
     auto w=h.step(false,true,5000);
     CHECK(w.say.size()==1&&w.say[0].value==of::TitleStartNewGame&&w.say[0].data[0]>=1&&!w.triggerNewGame&&has(w.log,"New Game"));
     const uint32_t nonce=uint32_t(w.say.empty()?0:w.say[0].data[0]);
     auto w2=h.step(false,true,5000+RenewMs+1);CHECK(w2.say.size()==1&&w2.say[0].value==of::TitleStartNewGame&&!w2.triggerNewGame);
     auto w3=h.step(false,true,5000+NewGameHoldMs+1);CHECK(w3.say.size()==1&&w3.say[0].value==of::TitleIdle);
     //    A guest on the title hears it: its Continue/Load is held (start New Game too), no New Game is started for it.
     Coordinator g(true,sess);g.hear(titleMsg(sess,of::TitleWaiting,0,20,false,true,2),5000);
     g.hear(titleMsg(sess,of::TitleStartNewGame,nonce,10,true,false,6,0,2),5100);
     auto x=g.step(true,false,5100);CHECK(x.gate.newGameArmed&&!x.gate.allowed&&!x.triggerNewGame&&has(x.log,"start New Game too"));
     LoadInput in;in.enabled=true;in.gating=x.gate.gating;in.allowed=x.gate.allowed;in.newGameArmed=x.gate.newGameArmed;in.requested=ContinueSpec;
     CHECK(decideLoad(in).why==GateWhy::NewGameActive);}
    // 5b. The New Game's world module comes up ~1.5 s after the accept, minutes before its porter (the opening cutscenes):
    //     the host's New Game is said then, while its guests are still on the title; the hold also ends off the title.
    //     A load's world module says nothing (the load was seen first).
    {Coordinator h(true,sess);h.watchLoads(true);h.hear(titleMsg(sess,of::TitleWaiting,0,10,true,true,1),1000);h.step(true,false,1000);
     auto f=h.step(false,false,2000,false);CHECK(f.say.empty()||f.say[0].value!=of::TitleStartNewGame);   // the fade: no module yet
     auto m=h.step(false,false,2500,true);
     CHECK(m.say.size()==1&&m.say[0].value==of::TitleStartNewGame&&!m.triggerNewGame&&has(m.log,"the host started a New Game"));
     auto m2=h.step(false,false,2500+RenewMs+1,true);CHECK(m2.say.size()==1&&m2.say[0].value==of::TitleStartNewGame&&m2.log.empty());
     auto w=h.step(false,true,60000);CHECK(!has(w.log,"the host started a New Game"));   // said once, not again in the world
     auto e=h.step(false,false,2500+NewGameHoldMs+1,true);CHECK(e.say.size()==1&&e.say[0].value==of::TitleIdle);}
    {Coordinator h(true,sess);h.watchLoads(true);h.hear(titleMsg(sess,of::TitleWaiting,0,10,true,true,1),1000);h.step(true,false,1000);
     h.titleLoadSeen(ContinueSpec,1100);auto m=h.step(false,false,2500,true);
     for(auto& x:m.say)CHECK(x.value!=of::TitleStartNewGame);CHECK(!has(m.log,"New Game"));}
    // 6. Without the gate detour no load can be seen, so nothing is inferred: the host just withdraws.
    {Coordinator h(true,sess);h.hear(titleMsg(sess,of::TitleWaiting,0,10,true,true,1),1000);h.step(true,false,1000);
     auto w=h.step(false,true,5000);CHECK(w.say.size()==1&&w.say[0].value==of::TitleIdle);}
    // 7. A player who is not the owner leads nothing: its load and its New Game say no release and no New Game.
    {Coordinator p(true,sess);p.watchLoads(true);p.hear(titleMsg(sess,of::TitleWaiting,0,20,false,true,1),1000);p.step(true,false,1000);
     CHECK(p.titleLoadSeen(ContinueSpec,1100).find("released")==std::string::npos);
     auto x=p.step(false,false,1200);for(auto& e:x.say)CHECK(e.value!=of::TitleAllowLoad);
     x=p.step(false,true,5000);for(auto& e:x.say)CHECK(e.value!=of::TitleStartNewGame);
     Coordinator q(true,sess);q.watchLoads(true);q.hear(titleMsg(sess,of::TitleWaiting,0,20,false,true,1),1000);q.step(true,false,1000);
     x=q.step(false,true,5000);for(auto& e:x.say)CHECK(e.value!=of::TitleStartNewGame);}
    // 8. A guest whose own load already went through is not loaded again by a release that comes after it.
    {Coordinator g(true,sess);g.hear(titleMsg(sess,of::TitleWaiting,0,20,false,true,2),1000);g.step(true,false,1000);
     g.titleLoadSeen(ContinueSpec,1100);
     g.hear(titleMsg(sess,of::TitleAllowLoad,3,10,true,false,7,0,uint8_t(of::TitleDiffNone),15,255),1200);
     auto x=g.step(true,false,1200);CHECK(!x.triggerLoad);}
    // 9. The gate keeps the loads it lets through from the title, not the refused ones and not those in the world.
    {takeLoadPasses();GateView gv;gv.enabled=true;publishGate(gv);
     CHECK(checkLoad(15,255,1000).allow);
     {Bypass guard;CHECK(checkLoad(1,2,1000).allow);}
     gv.inWorld=true;publishGate(gv);CHECK(checkLoad(3,4,1000).allow);
     gv.inWorld=false;gv.gating=true;gv.allowed=false;publishGate(gv);CHECK(!checkLoad(5,6,1000).allow);
     auto passes=takeLoadPasses();CHECK(passes.size()==2&&passes[0]==ContinueSpec&&passes[1]==(Spec{1,2}));
     publishGate(GateView{});takeLoadRefusals();}
}

static Event setting(int64_t id,int64_t v,int64_t party,const char* name){Event e=mod::settingsmatch::toEvent(id,v);e.party=party;e.name=name;return e;}
static void match(){
    using namespace mod::settingsmatch;
    const uint64_t renewMs=uint64_t(of::SettingRenewSeconds)*1000;
    CHECK(shouldSay(2,-1,1000,0));                               // first read says at once
    CHECK(!shouldSay(2,2,1000+renewMs-1,1000));                  // quiet before SettingRenewSeconds
    CHECK(shouldSay(2,2,1000+renewMs,1000));                     // renews at SettingRenewSeconds (30 s)
    CHECK(shouldSay(4,2,1500,1000));                             // value change says at once
    Book b;b.mine(Difficulty,1);
    CHECK(b.differences(Difficulty).empty()&&b.warn(Difficulty).empty());
    b.hear(setting(1,1,2,"Ann"));CHECK(b.differences(1).empty());
    b.hear(setting(1,2,3,"Bob"));auto d=b.differences(1);CHECK(d.size()==1&&d[0]=="Bob=2");
    auto w=b.warn(1);CHECK(w.find("Bob=2")!=std::string::npos&&w.find("here 1")!=std::string::npos);
    CHECK(b.warn(1).empty());                                   // said once per change
    b.hear(setting(1,1,3,"Bob"));CHECK(b.differences(1).empty()&&b.warn(1).empty());   // they match again: nothing to warn
    Event own=setting(1,3,4,"Cy");own.own=true;b.hear(own);Event bad=setting(99,1,4,"Cy");b.hear(bad);bad=setting(1,5000,4,"Cy");b.hear(bad);bad=setting(1,1,0,"Cy");b.hear(bad);CHECK(b.differences(1).empty());
}
static void subs(){
    using namespace mod::subrelay;
    uint8_t k1[16]={1,2,3},k2[16]={1,2,4};CHECK(hashKey(k1)!=hashKey(k2)&&hashKey(k1)==hashKey(k1)&&hashKey(k1)<=(1ull<<52)-1);
    Line l;l.key=hashKey(k1);l.text="Hello";l.speaker="Sam";l.kind=1;l.word5=5;l.word6=6;l.mode=2;
    Event e=show(l);e.party=2;CHECK(e.kind=="subtitle"&&e.value==1&&e.data.size()==4);
    const uint64_t t=1000;
    Book b;Line got;CHECK(b.hear(e,got,t)&&got.text=="Hello"&&got.speaker=="Sam"&&got.word5==5&&got.word6==6&&got.mode==2&&got.kind==1&&b.shown()==1);
    CHECK(!b.hear(e,got,t));                                     // a repeat is not shown twice
    Event r=remove(l.key);r.party=2;uint64_t rk=0;CHECK(b.removeOf(r,rk,t+5)&&rk==l.key&&b.shown()==0&&!b.removeOf(r,rk,t+5));
    CHECK(!b.hear(e,got,t+60000)&&b.hear(e,got,t+5+RecentMs));   // a second friend's copy of the same line is not shown again; much later it is
    Book c;CHECK(c.localShown(l.key,t).empty());CHECK(!c.hear(e,got,t));   // this game plays the scene itself
    c.localRemoved(l.key,t+1000);CHECK(!c.hear(e,got,t+2000));   // and just played it: a friend's later copy is not shown again
    CHECK(c.hear(e,got,t+1000+RecentMs));                   // long after its own remove a friend's line shows
    // A relayed copy is up when this game plays the line itself: forgotten here, the caller takes it down.
    {Book f;CHECK(f.hear(e,got,t));auto down=f.localShown(l.key,t+500);CHECK(down.size()==1&&down[0]==l.key&&f.shown()==0&&!f.hear(e,got,t+600));}
    // Any line of this game's own: the friend's lines go, and none comes while it is up or shortly after it.
    {Event o=e;o.key=int64_t(hashKey(k2));Book f;CHECK(f.hear(e,got,t));auto down=f.localShown(77,t+500);CHECK(down.size()==1&&down[0]==l.key&&f.shown()==0);
     CHECK(!f.hear(o,got,t+600)&&!f.hear(o,got,t+500+2*OwnTalkMs));f.localRemoved(77,t+60000);
     CHECK(!f.hear(o,got,t+60000+OwnTalkMs-1)&&!f.hear(e,got,t+60000+OwnTalkMs)&&f.hear(o,got,t+60000+OwnTalkMs));}
    // A line heard StaleAgeS late is over in the sender's game.
    {Event late=e;late.age=StaleAgeS;Book g;CHECK(!g.hear(late,got,t));late.age=StaleAgeS-1;CHECK(g.hear(late,got,t));}
    // A relayed line whose remove never comes is taken down after ShownMostMs, once; its late remove changes nothing.
    {Book x;CHECK(x.hear(e,got,t)&&x.expired(t+ShownMostMs-1).empty());auto gone=x.expired(t+ShownMostMs);
     CHECK(gone.size()==1&&gone[0]==l.key&&x.shown()==0&&x.expired(t+2*ShownMostMs).empty());uint64_t rk2=0;CHECK(!x.removeOf(r,rk2,t+2*ShownMostMs)&&!x.hear(e,got,t+2*ShownMostMs));}
    // A menu or a load while a friend's line is up: the line stays known, so that its remove (or the time) still takes it down.
    {Book y;CHECK(y.hear(e,got,t));y.leave(t+10);uint64_t k=0;CHECK(y.shown()==1&&y.removeOf(r,k,t+20)&&k==l.key);}
    {Book y;CHECK(y.hear(e,got,t));y.leave(t+10);CHECK(y.expired(t+ShownMostMs).size()==1);}
    // This game's own line, its remove lost with the world: over, not playing for ever.
    {Book y;y.localShown(l.key,t);y.leave(t+10);CHECK(!y.hear(e,got,t+20)&&y.hear(e,got,t+10+RecentMs));}
    // A friend far away talks to somebody else.
    {Book z;CHECK(!z.hear(e,got,t,true)&&z.shown()==0&&z.hear(e,got,t+1,false));}
    Event own=e;own.own=true;Book d;CHECK(!d.hear(own,got,t));
    Event odd=e;odd.data.pop_back();CHECK(!d.hear(odd,got,t));
}
static void titleObserve(){
    using namespace mod::titleflow;
    // The title menu Update vtable slot: pinned only when the prologue and the slot both match (or the slot holds the
    // observation stub while it is armed). Nothing here calls the game.
    {NewGameFake f;auto s=f.sampler();CHECK(titleMenuPinsDiffer(s).empty());}
    {NewGameFake f;f.update[5]=0x00;auto s=f.sampler();   // a changed Update byte is refused by name
     CHECK(titleMenuPinsDiffer(s).find("title menu update")!=std::string::npos);}
    {NewGameFake f;f.updateSlot=0x12345678;auto s=f.sampler();
     CHECK(titleMenuPinsDiffer(s).find("vtable slot differs")!=std::string::npos);
     CHECK(titleMenuPinsDiffer(s,0x12345678).empty());}   // the armed stub is accepted
    {   // unreadable memory is never mistaken for the pinned Update
        mod::discovery::Sampler dummy([](uint64_t,void*,size_t){return false;},0x140000000ull);
        CHECK(!titleMenuPinsDiffer(dummy).empty());}
    // Instance report: off, then each of the three required conditions, then the current one.
    {ObserveInput in;auto v=validateTitleObservation(in);CHECK(!v.valid&&std::string(v.why)=="observation_off");}
    {ObserveInput in;in.armed=true;auto v=validateTitleObservation(in);CHECK(!v.valid&&std::string(v.why)=="no_title_update");}
    {ObserveInput in;in.armed=true;in.observed=true;in.instance=0x1000;
     auto v=validateTitleObservation(in);CHECK(!v.valid&&std::string(v.why)=="build_differs");}
    {ObserveInput in;in.armed=true;in.observed=true;in.instance=0x1000;in.pinnedBuild=true;
     auto v=validateTitleObservation(in);CHECK(!v.valid&&std::string(v.why)=="not_title");
     in.gameModuleNull=true;v=validateTitleObservation(in);CHECK(!v.valid&&std::string(v.why)=="not_title");
     in.titlePage=true;v=validateTitleObservation(in);CHECK(!v.valid&&std::string(v.why)=="vtable_differs");
     in.vtableMatches=true;in.nowMs=TitleObserveCurrentMs+1;v=validateTitleObservation(in);CHECK(!v.valid&&std::string(v.why)=="stale");}
    {ObserveInput in;in.armed=true;in.observed=true;in.instance=0x1000;in.pinnedBuild=true;in.gameModuleNull=true;
     in.titlePage=true;in.vtableMatches=true;in.lastMs=5000;in.nowMs=5000;
     auto v=validateTitleObservation(in);CHECK(v.valid&&v.ageMs==0);
     in.nowMs=5000+TitleObserveCurrentMs;v=validateTitleObservation(in);CHECK(v.valid&&v.ageMs==double(TitleObserveCurrentMs));
     in.nowMs=5000+TitleObserveCurrentMs+1;v=validateTitleObservation(in);CHECK(!v.valid&&std::string(v.why)=="stale");
     in.nowMs=4999;v=validateTitleObservation(in);CHECK(!v.valid&&std::string(v.why)=="stale");}
    // Status text reports an address only when the instance passed all checks.
    {ObserveStatus o;CHECK(observeStatusText(o)=="ng_observe=0 ng_instance=0 ng_accept=0 ng_world=0");
     o.armed=true;o.why="build_differs";
     CHECK(observeStatusText(o)=="ng_observe=1 ng_instance=0 ng_instance_why=build_differs ng_accept=0 ng_world=0");
     o.valid=true;o.instance=0xdeadbeef;o.ticks=7;o.ageMs=3;
     CHECK(observeStatusText(o).find("ng_instance=1 ng_this=0xdeadbeef ng_ticks=7 ng_age_ms=3")!=std::string::npos);}
}
static void titleNewGameObserve(){
    using namespace mod::titleflow;
    const uint64_t title=0x140000000ull+TitleMenuVtableRva,other=0x1234;
    auto step=[&](bool armed,uint64_t inst,uint64_t vt,int st){
        NewGameStepInput in;in.armed=armed;in.instance=inst;in.vtable=vt;in.titleVtable=title;in.startType=st;
        in.fadeTarget=0x1a2b;in.fadeOwner=0x3c4d;in.nowMs=1000;return in;};
    // Only the pinned DSUITitleMenuFunction instance (its vtable) with the New Game start type 1 is an accept.
    {NewGameAccept a;CHECK(!latchNewGameAccept(a,step(false,0x9000,title,1))&&!a.accepted);}
    {NewGameAccept a;CHECK(!latchNewGameAccept(a,step(true,0,title,1))&&!a.accepted);}
    {NewGameAccept a;CHECK(!latchNewGameAccept(a,step(true,0x9000,other,1))&&!a.accepted);}
    {NewGameAccept a;CHECK(!latchNewGameAccept(a,step(true,0x9000,title,0))&&!a.accepted);
     CHECK(!latchNewGameAccept(a,step(true,0x9000,title,3))&&!a.accepted);}
    {NewGameAccept a;auto in=step(true,0x9000,title,1);
     CHECK(latchNewGameAccept(a,in)&&a.accepted&&a.instance==0x9000&&a.vtable==title&&a.titleVtable==title&&
           a.startType==1&&a.fadeTarget==in.fadeTarget&&a.fadeOwner==in.fadeOwner&&a.atMs==1000);
     // Idempotent and first-wins: a later accept on another instance does not replace this one.
     CHECK(!latchNewGameAccept(a,step(true,0x9100,title,1))&&a.instance==0x9000);}
    // Flow: the accepted instance must still carry the pinned title vtable; the world is the flow completion.
    {NewGameFlowInput f;auto v=validateNewGameFlow(f);CHECK(!v.accepted&&!v.sameInstance&&!v.world&&v.flowMs==-1);}
    {NewGameAccept a;a.accepted=true;a.instance=0x9000;a.vtable=title;a.titleVtable=title;a.atMs=1000;
     NewGameFlowInput f;f.accept=&a;f.moduleKnown=true;f.gameModuleNull=true;f.lockKnown=true;f.lockHeld=true;f.nowMs=1500;
     auto v=validateNewGameFlow(f);CHECK(v.accepted&&v.sameInstance&&v.inputLocked&&!v.world&&v.flowMs==-1);
     f.gameModuleNull=false;f.lockKnown=false;f.lockHeld=false;f.nowMs=2500;
     v=validateNewGameFlow(f);CHECK(v.accepted&&v.world&&v.flowMs==1500&&!v.inputLocked);
     f.moduleKnown=false;CHECK(!validateNewGameFlow(f).world);   // an unread GameModule slot is never the world
     a.vtable=other;f.moduleKnown=true;f.gameModuleNull=true;CHECK(!validateNewGameFlow(f).sameInstance);}
    // The New Game accept's input lock (0x300e240 -> 0x300e320): U = *(image+UIHub::Slot), held = bit 3 (value 8) of
    // [*(U+InputLock)+InputLockFlags]. Read only; a broken chain is unknown, never mistaken for "not held".
    {NewGameFake f;f.uiLockFlags=mod::game::UIHub::InputLockHeld;auto s=f.sampler();bool known=false;
     CHECK(readTitleInputLock(s,known)&&known);}
    {NewGameFake f;auto s=f.sampler();bool known=false;CHECK(!readTitleInputLock(s,known)&&known);}
    {NewGameFake f;f.uiHub=0;auto s=f.sampler();bool known=true;CHECK(!readTitleInputLock(s,known)&&!known);}
    {NewGameFake f;f.uiLocks=0;auto s=f.sampler();bool known=true;CHECK(!readTitleInputLock(s,known)&&!known);}
    {NewGameFake f;f.uiHubVtableOk=false;auto s=f.sampler();bool known=true;CHECK(!readTitleInputLock(s,known)&&!known);}
    // The latch: only the accepted start, only while the world module is absent, and it must survive the transition.
    {bool seen=false;NewGameLockInput l;l.accepted=true;l.moduleKnown=true;l.gameModuleNull=true;l.lockKnown=true;l.lockHeld=true;
     CHECK(latchNewGameLock(seen,l)&&seen);
     l.lockHeld=false;CHECK(!latchNewGameLock(seen,l)&&seen);          // a later released read never clears it
     l.gameModuleNull=false;l.lockKnown=false;
     CHECK(!latchNewGameLock(seen,l)&&seen);                          // the title->world transition keeps it
     bool after=false;CHECK(!latchNewGameLock(after,l)&&!after);}     // but a start after the world never latches
    {bool seen=false;NewGameLockInput l;l.accepted=true;l.moduleKnown=true;l.gameModuleNull=true;l.lockKnown=true;l.lockHeld=false;
     CHECK(!latchNewGameLock(seen,l)&&!seen);}                        // an unlocked read is not evidence
    {bool seen=false;NewGameLockInput l;l.accepted=false;l.moduleKnown=true;l.gameModuleNull=true;l.lockKnown=true;l.lockHeld=true;
     CHECK(!latchNewGameLock(seen,l)&&!seen);}                        // no accept, no lock evidence
    {bool seen=false;NewGameLockInput l;l.accepted=true;l.moduleKnown=false;l.gameModuleNull=true;l.lockKnown=true;l.lockHeld=true;
     CHECK(!latchNewGameLock(seen,l)&&!seen);}                        // an unread module is never assumed to be the title
    // Status text: the existing tokens stay first; the accept/flow tokens appear only with evidence.
    {ObserveStatus o;CHECK(observeStatusText(o)=="ng_observe=0 ng_instance=0 ng_accept=0 ng_world=0");}
    {ObserveStatus o;o.armed=true;o.valid=true;o.instance=0x9000;o.ticks=3;o.ageMs=4;o.accept=true;
     o.acceptSameInstance=true;o.acceptInstance=0x9000;o.acceptVtable=title;o.acceptStartType=1;
     o.acceptFadeTarget=0x1a2b;o.acceptFadeOwner=0x3c4d;o.acceptAgeMs=7;o.lockKnown=true;o.lockHeld=true;o.lockSeen=true;
     o.world=true;o.flowMs=123;
     const auto t=observeStatusText(o);
     CHECK(t.find("ng_observe=1 ng_instance=1")==0);
     CHECK(t.find("ng_accept=1 ng_accept_this=0x9000 ng_start_type=1")!=std::string::npos);
     CHECK(t.find("ng_same_instance=1 ng_lock=1 ng_lock_seen=1 ng_world=1 ng_flow_ms=123")!=std::string::npos);
     o.lockKnown=false;CHECK(observeStatusText(o).find("ng_lock=?")!=std::string::npos);}
    // The accept latch blocks only the instance observed now. The stale input-lock latch from an earlier title
    // instance (live 2026-12-11: start type -1, all pre-accept fields ready, ng_lock_seen=1) is not a started flow.
    {ObserveStatus o;o.lockSeen=true;CHECK(!newGameAcceptAlreadyLatched(o));}
    {ObserveStatus o;o.accept=true;o.instance=0x9000;o.acceptInstance=0x9000;CHECK(newGameAcceptAlreadyLatched(o));}
    {ObserveStatus o;o.accept=true;o.instance=0x9000;o.acceptInstance=0x9100;CHECK(!newGameAcceptAlreadyLatched(o));}
    {ObserveStatus o;o.accept=true;o.instance=0;o.acceptInstance=0;CHECK(!newGameAcceptAlreadyLatched(o));}
    {ObserveStatus o;o.accept=true;o.instance=0x9000;o.acceptInstance=0x9000;o.lockSeen=true;
     CHECK(newGameAcceptAlreadyLatched(o));}
}
static void titleNewGameAdapter(){
    using namespace mod::titleflow;
    // 1. Strict nonce parser for lab commands: 1..TitleNonceMost only; rejects 0, signs, overflow, non-digits.
    CHECK(parseNewGameNonce("1")==1u&&parseNewGameNonce(" 42 ")==42u&&parseNewGameNonce("4294967295")==4294967295u);
    CHECK(!parseNewGameNonce("")&&!parseNewGameNonce("   ")&&!parseNewGameNonce("0")&&!parseNewGameNonce("-1")&&
          !parseNewGameNonce("+1")&&!parseNewGameNonce("4294967296")&&!parseNewGameNonce("99999999999999")&&
          !parseNewGameNonce("1 2")&&!parseNewGameNonce("1a")&&!parseNewGameNonce("abc"));

    // 2. Ordinary New Game preparation: text-size (+0xB8) panel classifier (page 8, focusRead, no dialog, font-size words).
    //    The focus names are the ones the live smoke saw: itm_title_menu_fontsize_large on the text-size panel and
    //    itm_title_menu_difficulty_normal on the difficulty panel.
    auto makeTitleUi=[](const char* focusName,const char* focusText,uint64_t dialogTag=0){
        mod::ui::State u;
        u.menuKnown=true;u.page=0x2000;u.pageId=TitlePageId;u.inWorld=false;
        u.focusRead=true;u.focusKnown=true;u.focusTag=0x3000;u.dialogTag=dialogTag;
        u.focusName=focusName;u.focusText=focusText;
        return u;
    };
    const auto fontPanel=makeTitleUi("itm_title_menu_fontsize_large","Large|Large");
    CHECK(isNewGameTextSizePanel(fontPanel));
    CHECK(isNewGameTextSizePanel(makeTitleUi("itm_font_size_normal","Normal")));
    CHECK(!isNewGameTextSizePanel(makeTitleUi("itm_continue","Continue|Continue")));
    CHECK(!isNewGameTextSizePanel(makeTitleUi("itm_new_game","New Game|New Game")));
    CHECK(!isNewGameTextSizePanel(makeTitleUi("itm_title_menu_difficulty_normal","Normal|Normal")));
    CHECK(!isNewGameTextSizePanel(makeTitleUi("itm_font_size_normal","Normal",0x4000)));   // modal dialog still open
    {auto u=fontPanel;u.focusRead=false;CHECK(!isNewGameTextSizePanel(u));}
    {auto u=fontPanel;u.focusKnown=false;CHECK(!isNewGameTextSizePanel(u));}
    {auto u=fontPanel;u.inWorld=true;CHECK(!isNewGameTextSizePanel(u));}
    {auto u=fontPanel;u.pageId=SaveLoadPageId;CHECK(!isNewGameTextSizePanel(u));}

    // 3. Read-only pre-accept DSUITitleMenuFunction state inspection (zero title-memory writes).
    NewGameFake fake;
    const auto s=fake.sampler();
    {const auto ts=readNewGameTitleState(s,fake.titleObj);
     CHECK(ts.readable&&ts.instance==fake.titleObj&&ts.vtable==fake.base+TitleMenuVtableRva&&
           ts.startType==TitleStartTypeIdle&&ts.difficultyKnown&&ts.difficulty==3&&
           ts.cueArg==fake.titleCueArg&&ts.fadeTarget==fake.titleFadeTarget&&
           ts.fadeOwner==fake.titleFadeOwner&&ts.fadeCallback==fake.titleFadeCallback&&
           ts.lockKnown&&!ts.lockHeld);}
    // The pinned sentinel: -1 from the constructor/page init is pre-accept; 0 is inert; an accept (1) or another flow
    // (3) is not. No title-memory write is involved.
    CHECK(newGamePreAcceptStartType(TitleStartTypeIdle)&&!newGamePreAcceptStartType(0));
    CHECK(!newGamePreAcceptStartType(TitleStartTypeNewGame)&&!newGamePreAcceptStartType(TitleStartTypeOtherFlow));
    CHECK(!newGamePreAcceptStartType(4));
    {NewGameFake bad=fake;bad.titleVtableOk=false;CHECK(!readNewGameTitleState(bad.sampler(),bad.titleObj).readable);}
    {NewGameFake bad=fake;bad.titleFadeOwnerReadable=false;CHECK(!readNewGameTitleState(bad.sampler(),bad.titleObj).readable);}
    CHECK(!readNewGameTitleState(s,0).readable);

    // 4. Coordinator integration: host starts New Game (difficulty 3, nonce 1), guest readies explicitly.
    const int64_t sess=sessionKeyOf("ng-adapter");
    Coordinator host(true,sess),guest(true,sess);
    host.hearEpoch("srv1");guest.hearEpoch("srv1");
    host.hear(titleMsg(sess,of::TitleWaiting,0,10,true,true,1),1000);
    guest.hear(titleMsg(sess,of::TitleWaiting,0,20,false,true,2),1000);
    guest.hear(titleMsg(sess,of::TitleWaiting,0,10,true,false,1),1000);
    (void)host.step(true,false,1000);
    (void)guest.step(true,false,1000);
    CHECK(host.startNewGame(3,2000).empty());
    (void)host.step(true,false,2000);
    guest.hear(titleMsg(sess,of::TitleStartNewGame,1,10,true,false,10,0,3),2100);
    (void)guest.step(true,false,2100);

    // Helper building a fully satisfied NewGameDispatchInput (for post-proof testing) from guest + fake.
    auto makeValidInput=[&](const Coordinator& c,double nowMs,bool withProof){
        NewGameDispatchInput in;
        in.releaseBuild=false;
        in.titleFlowEnabled=c.enabled();
        in.applyEnabled=true;
        in.disposableOptIn=true;
        in.automaticInvocation=false;
        in.runtimeProofVerified=withProof;
        in.titleReady=newGameTitleReady(s);
        in.textSizePanel=isNewGameTextSizePanel(fontPanel);
        in.acceptAlreadyLatched=false;
        in.coord=c.newGameState(nowMs);
        in.observe.armed=true;in.observe.observed=true;in.observe.gameModuleNull=true;in.observe.titlePage=true;
        in.observe.pinnedBuild=true;in.observe.vtableMatches=true;
        in.observe.instance=fake.titleObj;in.observe.lastMs=uint64_t(nowMs-50);in.observe.nowMs=uint64_t(nowMs);
        in.titleState=readNewGameTitleState(s,fake.titleObj);
        in.requestedNonce=in.coord.directiveNonce;
        return in;
    };

    // Unreadied guest MUST abort with LocalNotReady even if every other prerequisite is ready.
    {const auto in=makeValidInput(guest,2100,true);
     const auto v=validateNewGameDispatch(in);
     CHECK(!v.allow&&v.abort==NewGameAbort::LocalNotReady);}

    // Guest explicitly readies for synchronized New Game.
    CHECK(guest.readyNewGame(3,2200).empty());
    (void)guest.step(true,false,2200);
    const auto baseValid=makeValidInput(guest,2250,true);
    CHECK(validateNewGameDispatch(baseValid).allow);

    // Real production default: NewGameRuntimeProofVerified is false -> the ordinary path MUST fail closed; only the
    // explicit one-shot lab call may pass the proof gate, and it is still refused in release builds and when automatic.
    CHECK(!NewGameRuntimeProofVerified);
    {auto in=makeValidInput(guest,2250,NewGameRuntimeProofVerified);
     const auto v=validateNewGameDispatch(in);
     CHECK(!v.allow&&v.abort==NewGameAbort::RuntimeProofMissing);
     CHECK(v.detail.find("authenticated host's one-shot direct call")!=std::string::npos&&
           v.detail.find("Paired same-nonce acceptance and independent world readback")!=std::string::npos);}
    {auto in=makeValidInput(guest,2250,false);in.explicitLabCall=true;
     CHECK(validateNewGameDispatch(in).allow);}
    {auto in=makeValidInput(guest,2250,false);in.explicitLabCall=true;in.releaseBuild=true;
     CHECK(validateNewGameDispatch(in).abort==NewGameAbort::ReleaseBuild);}
    {auto in=makeValidInput(guest,2250,false);in.explicitLabCall=true;in.automaticInvocation=true;
     CHECK(validateNewGameDispatch(in).abort==NewGameAbort::AutomaticDisabled);}
    {auto in=makeValidInput(guest,2250,false);in.explicitLabCall=true;in.coord.localReady=false;
     CHECK(validateNewGameDispatch(in).abort==NewGameAbort::LocalNotReady);}
    {auto in=makeValidInput(guest,2250,false);in.explicitLabCall=true;in.requestedNonce=99;
     CHECK(validateNewGameDispatch(in).abort==NewGameAbort::MalformedNonce);}
    {auto in=makeValidInput(guest,2250,false);in.explicitLabCall=true;in.observe.pinnedBuild=false;
     CHECK(validateNewGameDispatch(in).abort==NewGameAbort::BuildNotPinned);}

    // Live helper always keeps runtimeProofVerified=false and never invokes on host/unproved builds.
    {NewGameLaunchAdapter liveAd;
     int calls=0;
     const auto v=dispatchNewGameNative(liveAd,s,guest,fontPanel,2250,true,true,false,1,
                                        [&](uint64_t){++calls;return true;});
     CHECK(!v.allow&&calls==0&&liveAd.dispatchedNonce()==0);}
    // The live builder never marks a call explicit: only dispatchNewGameLabOnce/the lab verb may do that.
    {const auto in=buildLiveNewGameDispatchInput(s,guest,fontPanel,2250,true,true,true,1);
     CHECK(!in.explicitLabCall);}

    // Every single guard must abort cleanly and never allow dispatch:
    // Release build
    {auto in=baseValid;in.releaseBuild=true;const auto v=validateNewGameDispatch(in);
     CHECK(!v.allow&&v.abort==NewGameAbort::ReleaseBuild);}
    // Opt-in off (any of the three flags off)
    {auto in=baseValid;in.disposableOptIn=false;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::OptInOff);}
    {auto in=baseValid;in.applyEnabled=false;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::OptInOff);}
    {auto in=baseValid;in.titleFlowEnabled=false;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::OptInOff);}
    // Automatic invocation disabled
    {auto in=baseValid;in.automaticInvocation=true;const auto v=validateNewGameDispatch(in);
     CHECK(!v.allow&&v.abort==NewGameAbort::AutomaticDisabled);}
    // Wrong phase (waiting, gate_load, allow_load, off-title, in-world, no directive)
    {auto in=baseValid;in.coord.directivePhase=of::TitleWaiting;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::WrongPhase);}
    {auto in=baseValid;in.coord.directivePhase=of::TitleGateLoad;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::WrongPhase);}
    {auto in=baseValid;in.coord.directivePhase=of::TitleAllowLoad;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::WrongPhase);}
    {auto in=baseValid;in.coord.hasDirective=false;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::WrongPhase);}
    {auto in=baseValid;in.coord.onTitle=false;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::WrongPhase);}
    {auto in=baseValid;in.coord.inWorld=true;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::WrongPhase);}
    // Malformed / mismatched / cancelled nonce
    {auto in=baseValid;in.requestedNonce=0;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::MalformedNonce);}
    {auto in=baseValid;in.requestedNonce=uint64_t(of::TitleNonceMost)+1;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::MalformedNonce);}
    {auto in=baseValid;in.requestedNonce=2;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::MalformedNonce);}
    {auto in=baseValid;in.coord.directiveNonce=0;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::MalformedNonce);}
    {auto in=baseValid;in.coord.cancelledNonce=1;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::MalformedNonce);}
    // Duplicate nonce
    {auto in=baseValid;in.dispatchedNonce=1;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::DuplicateNonce);}
    // Invalid difficulty
    {auto in=baseValid;in.coord.directiveDifficulty=5;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::InvalidDifficulty);}
    // Unpinned build & not on title
    {auto in=baseValid;in.observe.pinnedBuild=false;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::BuildNotPinned);}
    {auto in=baseValid;in.titleReady=false;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::NotOnTitle);}
    // Stale / invalid / drifted instance
    {auto in=baseValid;in.observe.armed=false;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::StaleInstance);}
    {auto in=baseValid;in.observe.observed=false;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::StaleInstance);}
    {auto in=baseValid;in.observe.instance=0;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::StaleInstance);}
    {auto in=baseValid;in.observe.vtableMatches=false;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::StaleInstance);}
    {auto in=baseValid;in.observe.lastMs=0;in.observe.nowMs=TitleObserveCurrentMs+1;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::StaleInstance);}
    {auto in=baseValid;in.observe.lastMs=5000;in.observe.nowMs=4999;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::StaleInstance);}
    {auto in=baseValid;in.titleState.instance=fake.titleObj+0x10;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::StaleInstance);}
    // Ordinary New Game preparation: not on text-size panel
    {auto in=baseValid;in.textSizePanel=false;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::NotTextSizePanel);}
    // Title object state: idle sentinel accepted, already started, unreadable, null cue/fade/owner/callback.
    {auto in=baseValid;in.titleState.startType=TitleStartTypeIdle;CHECK(validateNewGameDispatch(in).allow);}
    {auto in=baseValid;in.titleState.startType=0;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::FlowAlreadyStarted);}
    {auto in=baseValid;in.acceptAlreadyLatched=true;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::FlowAlreadyStarted);}
    {auto in=baseValid;in.titleState.startType=TitleStartTypeNewGame;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::FlowAlreadyStarted);}
    {auto in=baseValid;in.titleState.startType=TitleStartTypeOtherFlow;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::FlowAlreadyStarted);}
    {auto in=baseValid;in.titleState.startType=4;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::FlowAlreadyStarted);}
    {auto in=baseValid;in.titleState.readable=false;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::TitleStateUnready);}
    {auto in=baseValid;in.titleState.cueArg=0;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::TitleStateUnready);}
    {auto in=baseValid;in.titleState.fadeTarget=0;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::TitleStateUnready);}
    {auto in=baseValid;in.titleState.fadeOwner=0;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::TitleStateUnready);}
    {auto in=baseValid;in.titleState.fadeCallback=0;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::TitleStateUnready);}
    // Difficulty byte [this+0x131] must match coordinated difficulty (no guessing/overwriting)
    {auto in=baseValid;in.titleState.difficultyKnown=false;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::DifficultyNotConfirmed);}
    {auto in=baseValid;in.titleState.difficulty=2;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::DifficultyNotConfirmed);}
    // Input lock (ea480546): must be known and not held
    {auto in=baseValid;in.titleState.lockKnown=false;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::InputLockHeld);}
    {auto in=baseValid;in.titleState.lockHeld=true;CHECK(validateNewGameDispatch(in).abort==NewGameAbort::InputLockHeld);}

    // 5. Smallest guarded dispatch seam: single-shot dispatch, no-invoker/failed-invoker safety, and epoch reset.
    {NewGameLaunchAdapter ad;
     ad.syncEpoch(guest.epochGeneration());
     // Empty invoker fails closed without latching dispatchedNonce.
     auto v0=ad.dispatch(baseValid,{});
     CHECK(!v0.allow&&v0.abort==NewGameAbort::NoInvoker&&ad.dispatchedNonce()==0);
     // Failing invoker does not latch dispatchedNonce.
     int calls=0;uint64_t calledWith=0;
     auto vFail=ad.dispatch(baseValid,[&](uint64_t inst){++calls;calledWith=inst;return false;});
     CHECK(!vFail.allow&&vFail.abort==NewGameAbort::InvokeFailed&&calls==1&&calledWith==fake.titleObj&&ad.dispatchedNonce()==0);
     // Passing invoker fires ONCE with the verified live instance and latches dispatchedNonce.
     calls=0;calledWith=0;
     auto vOk=ad.dispatch(baseValid,[&](uint64_t inst){++calls;calledWith=inst;return true;});
     CHECK(vOk.allow&&vOk.abort==NewGameAbort::None&&vOk.instance==fake.titleObj&&vOk.nonce==1&&vOk.difficulty==3);
     CHECK(calls==1&&calledWith==fake.titleObj&&ad.dispatchedNonce()==1);
     // Repeat dispatch of the same nonce MUST abort with DuplicateNonce and never call again.
     auto vDup=ad.dispatch(baseValid,[&](uint64_t){++calls;return true;});
     CHECK(!vDup.allow&&vDup.abort==NewGameAbort::DuplicateNonce&&calls==1);
     // Aborted guard call never touches invoker.
     auto bad=baseValid;bad.requestedNonce=99;
     auto vBad=ad.dispatch(bad,[&](uint64_t){++calls;return true;});
     CHECK(!vBad.allow&&vBad.abort==NewGameAbort::MalformedNonce&&calls==1);
     // Server restart (epoch change) resets both Coordinator and adapter dispatchedNonce.
     guest.hearEpoch("srv2");
     ad.syncEpoch(guest.epochGeneration());
     CHECK(ad.dispatchedNonce()==0);}

    // 6. Existing Continue/Load gating is completely preserved even alongside an active/cancelled New Game adapter.
    {CHECK(host.cancel(3000).empty());
     (void)host.step(true,false,3000);
     CHECK(host.gateLoad(3100).empty());
     (void)host.step(true,false,3100);
     guest.hear(titleMsg(sess,of::TitleWaiting,0,10,true,false,100),3100);
     guest.hear(titleMsg(sess,of::TitleGateLoad,2,10,true,false,101),3100);
     auto gsGate=guest.step(true,false,3100);
     CHECK(gsGate.gate.gating&&!gsGate.gate.allowed);
     LoadInput li;li.enabled=true;li.gating=gsGate.gate.gating;li.allowed=gsGate.gate.allowed;li.requested=ContinueSpec;
     CHECK(!decideLoad(li).allow&&decideLoad(li).why==GateWhy::WaitingForLeader);
     guest.hear(titleMsg(sess,of::TitleAllowLoad,3,10,true,false,102,0,255,15,255),3200);
     auto gsAllow=guest.step(true,false,3200);
     CHECK(!gsAllow.gate.gating&&gsAllow.gate.allowed&&gsAllow.triggerLoad&&gsAllow.loadSpec==ContinueSpec);
     // And attempting New Game launch during AllowLoad aborts with WrongPhase.
     auto inAllow=makeValidInput(guest,3250,true);
     CHECK(!validateNewGameDispatch(inAllow).allow&&validateNewGameDispatch(inAllow).abort==NewGameAbort::WrongPhase);}

    // 7. Status text formatting: preserves exact "ng_adapter=off" when opt-in is off; emits full diagnostics when opted in.
    {const auto v=validateNewGameDispatch(makeValidInput(guest,2250,false));
     const auto ts=readNewGameTitleState(s,fake.titleObj);
     CHECK(adapterStatusText(false,v,true,ts)=="ng_adapter=off");
     const auto verbose=adapterStatusText(true,v,true,ts);
     CHECK(verbose.find("ng_adapter=disposable_no_auto")==0);
     CHECK(verbose.find("ng_launch_ready=0")!=std::string::npos);
     CHECK(verbose.find("ng_panel_fontsize=1")!=std::string::npos);
     CHECK(verbose.find("ng_start_type_now=-1 ng_diff_byte=3")!=std::string::npos);   // the pinned pre-accept sentinel
     CHECK(verbose.find("ng_lock_now=0")!=std::string::npos);}

    // The explicit one-shot lab call: allowed once even while the proof gate is off, then LabProofUsed; reset clears it.
    {NewGameLaunchAdapter lab;
     auto in=baseValid;in.runtimeProofVerified=false;in.explicitLabCall=true;
     int calls=0;uint64_t calledWith=0;
     const auto v=lab.dispatch(in,[&](uint64_t inst){++calls;calledWith=inst;return true;});
     CHECK(v.allow&&v.abort==NewGameAbort::None&&calls==1&&calledWith==fake.titleObj&&lab.labCallUsed());
     const auto v2=lab.dispatch(in,[&](uint64_t){++calls;return true;});
     CHECK(!v2.allow&&v2.abort==NewGameAbort::LabProofUsed&&calls==1);
     lab.reset();
     CHECK(!lab.labCallUsed()&&lab.dispatchedNonce()==0);
     const auto v3=lab.dispatch(in,[&](uint64_t){++calls;return true;});
     CHECK(v3.allow&&calls==2);}
    // A failing explicit lab invoker still spends the one shot (the proof is one attempt, not a retry loop).
    {NewGameLaunchAdapter lab;
     auto in=baseValid;in.runtimeProofVerified=false;in.explicitLabCall=true;
     int calls=0;
     const auto v=lab.dispatch(in,[&](uint64_t){++calls;return false;});
     CHECK(!v.allow&&v.abort==NewGameAbort::InvokeFailed&&calls==1&&lab.labCallUsed());
     const auto v2=lab.dispatch(in,[&](uint64_t){++calls;return true;});
     CHECK(!v2.allow&&v2.abort==NewGameAbort::LabProofUsed&&calls==1);}
}
// Alone the game does not try to log in; on a group's server it does again, unless he turned it off himself.
void login(){using mod::titleflow::loginStep;
    auto s=loginStep(true,1,false);CHECK(s.write==uint8_t(0)&&s.held==true);s=loginStep(true,1,true);CHECK(s.write==uint8_t(0)&&!s.held);s=loginStep(true,0,false);CHECK(!s.write&&!s.held);s=loginStep(true,0,true);CHECK(!s.write&&!s.held);
    s=loginStep(false,0,true);CHECK(s.write==uint8_t(1)&&s.held==false);s=loginStep(false,1,true);CHECK(!s.write&&s.held==false);s=loginStep(false,0,false);CHECK(!s.write&&!s.held);s=loginStep(false,1,false);CHECK(!s.write&&!s.held);}
int main(){login();splash();title();titleObserve();titleNewGameObserve();titleNewGameAdapter();titleGate();titleDetour();titleCoordinator();titleAuto();titleEpoch();match();subs();std::puts(failures?"storysmall FAILED":"storysmall ok");return failures?1:0;}
