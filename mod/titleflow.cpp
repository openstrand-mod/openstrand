#include "titleflow.h"
#include "image.h"
#include "codepatch.h"
#include "codepins.h"
#include "../common/hash.h"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <utility>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "providers.h"
// One-shot fault-guarded native call trampoline (MinGW has no __try/__except). It saves every non-volatile register the
// Windows x64 ABI requires, calls the one function once, and returns 1. On a first-chance fault inside the game image
// the vectored handler below restores the saved frame and resumes at mod_ng_call_fault, which restores the registers and
// returns 0. mod_ng_frame is the frame the handler restores (layout: 0x20 shadow, 0x38 non-volatile GPRs, 0xa0 XMM6-15;
// the 0x100-byte frame keeps the call's 16-byte alignment). It never runs on another thread or without arming.
extern "C" bool mod_ng_guarded_call(void (*fn)(uint64_t), uint64_t arg);
extern "C" const char mod_ng_call_begin[], mod_ng_call_fault[];
extern "C" uint64_t mod_ng_frame;
asm(".text\n"
    ".p2align 4\n"
    ".globl mod_ng_guarded_call\n.globl mod_ng_call_begin\n.globl mod_ng_call_fault\n"
    "mod_ng_guarded_call:\n"
    "    push %rbp\n"
    "    mov %rsp,%rbp\n"
    "    sub $0x100,%rsp\n"
    "    mov %rbp,mod_ng_frame(%rip)\n"
    "    mov %rbx,-0xe0(%rbp)\n"
    "    mov %rsi,-0xd8(%rbp)\n"
    "    mov %rdi,-0xd0(%rbp)\n"
    "    mov %r12,-0xc8(%rbp)\n"
    "    mov %r13,-0xc0(%rbp)\n"
    "    mov %r14,-0xb8(%rbp)\n"
    "    mov %r15,-0xb0(%rbp)\n"
    "    movdqu %xmm6,-0xa8(%rbp)\n"
    "    movdqu %xmm7,-0x98(%rbp)\n"
    "    movdqu %xmm8,-0x88(%rbp)\n"
    "    movdqu %xmm9,-0x78(%rbp)\n"
    "    movdqu %xmm10,-0x68(%rbp)\n"
    "    movdqu %xmm11,-0x58(%rbp)\n"
    "    movdqu %xmm12,-0x48(%rbp)\n"
    "    movdqu %xmm13,-0x38(%rbp)\n"
    "    movdqu %xmm14,-0x28(%rbp)\n"
    "    movdqu %xmm15,-0x18(%rbp)\n"
    "    mov %rcx,%rax\n"
    "    mov %rdx,%rcx\n"
    "mod_ng_call_begin:\n"
    "    call *%rax\n"
    "    movdqu -0xa8(%rbp),%xmm6\n"
    "    movdqu -0x98(%rbp),%xmm7\n"
    "    movdqu -0x88(%rbp),%xmm8\n"
    "    movdqu -0x78(%rbp),%xmm9\n"
    "    movdqu -0x68(%rbp),%xmm10\n"
    "    movdqu -0x58(%rbp),%xmm11\n"
    "    movdqu -0x48(%rbp),%xmm12\n"
    "    movdqu -0x38(%rbp),%xmm13\n"
    "    movdqu -0x28(%rbp),%xmm14\n"
    "    movdqu -0x18(%rbp),%xmm15\n"
    "    mov -0xe0(%rbp),%rbx\n"
    "    mov -0xd8(%rbp),%rsi\n"
    "    mov -0xd0(%rbp),%rdi\n"
    "    mov -0xc8(%rbp),%r12\n"
    "    mov -0xc0(%rbp),%r13\n"
    "    mov -0xb8(%rbp),%r14\n"
    "    mov -0xb0(%rbp),%r15\n"
    "    add $0x100,%rsp\n"
    "    pop %rbp\n"
    "    mov $1,%eax\n"
    "    ret\n"
    "mod_ng_call_fault:\n"
    "    movdqu -0xa8(%rbp),%xmm6\n"
    "    movdqu -0x98(%rbp),%xmm7\n"
    "    movdqu -0x88(%rbp),%xmm8\n"
    "    movdqu -0x78(%rbp),%xmm9\n"
    "    movdqu -0x68(%rbp),%xmm10\n"
    "    movdqu -0x58(%rbp),%xmm11\n"
    "    movdqu -0x48(%rbp),%xmm12\n"
    "    movdqu -0x38(%rbp),%xmm13\n"
    "    movdqu -0x28(%rbp),%xmm14\n"
    "    movdqu -0x18(%rbp),%xmm15\n"
    "    mov -0xe0(%rbp),%rbx\n"
    "    mov -0xd8(%rbp),%rsi\n"
    "    mov -0xd0(%rbp),%rdi\n"
    "    mov -0xc8(%rbp),%r12\n"
    "    mov -0xc0(%rbp),%r13\n"
    "    mov -0xb8(%rbp),%r14\n"
    "    mov -0xb0(%rbp),%r15\n"
    "    leave\n"
    "    xor %eax,%eax\n"
    "    ret\n");
extern "C" { uint64_t mod_ng_frame=0; }
#endif
namespace mod::titleflow {
namespace of=world::orderflags;

std::optional<Spec> parse(const std::string& s){
    size_t i=0;auto num=[&](uint32_t most)->std::optional<uint32_t>{
        if(i>=s.size()||!std::isdigit((unsigned char)s[i]))return std::nullopt;
        uint64_t v=0;while(i<s.size()&&std::isdigit((unsigned char)s[i])){v=v*10+uint64_t(s[i]-'0');if(v>most)return std::nullopt;++i;}
        return uint32_t(v);};
    while(i<s.size()&&s[i]==' ')++i;
    auto t=num(15);if(!t)return std::nullopt;
    if(i>=s.size()||(s[i]!=' '&&s[i]!=','))return std::nullopt;
    while(i<s.size()&&(s[i]==' '||s[i]==','))++i;
    auto n=num(999);if(!n)return std::nullopt;
    while(i<s.size()&&s[i]==' ')++i;
    if(i!=s.size())return std::nullopt;
    return Spec{*t,*n};
}

// The pinned splash page (build 13300582): OnPageOn 0x3279ac0 writes the two-byte state word 0x100 at +0xa0, i.e. state 0
// (+0xa0) and next 1 (+0xa1), after it creates the +0xa8 tag widget. Update vfunc_14 0x3278770 in state 0 advances with
// FUN_143277790(this, next); next 1 is not a logo state, so it only writes state=1 and resets elapsed. The hook can
// therefore first see either the page-on update (state 0, next 1) or the same pre-logo step one update later (state 1,
// next 1) when the game ran its first update before `skip_logos` installed the slot. Both hold the page-on widgets and
// precede the settings-reset dialog (state 2) and logo fade states (3, 5, 6, 7); the game's own skip is the same
// SetFocus(tag) + PageFinished(menu) and does not depend on the state byte. Never skip in a dialog or logo state, and
// require the page-on next 1 so a state-1 report cannot be a logo step.
bool skipSplash(bool enabled,int state,int next,bool dialogOpen){
#ifndef MUTANT_TITLEFLOW_ENABLED
    if(!enabled)return false;
#endif
#ifdef MUTANT_TITLEFLOW_SKIP_STATE0
    const bool preLogo=state==0;    // mutant: the old state-0-only predicate misses the observed one-update-late state 1
#else
    const bool preLogo=state==0||state==1;   // state 0 page-on; state 1 the same pre-logo step one update later
#endif
#ifdef MUTANT_TITLEFLOW_SKIP_ANY_NEXT
    (void)next;const bool initialNext=true;  // mutant: drops the page-on next==1 (non-logo) guard
#else
    const bool initialNext=next==1;
#endif
#ifdef MUTANT_TITLEFLOW_SKIP_DIALOG
    (void)dialogOpen;const bool dialogClear=true;   // mutant: ignores the settings-reset dialog guard
#else
    const bool dialogClear=!dialogOpen;
#endif
    return preLogo&&initialNext&&dialogClear;
}

bool isTitleUi(const ui::State& u,bool inWorld,bool wasOnTitle){
    if(inWorld||!u.menuKnown||!u.page)return false;
    if(u.pageId==TitlePageId||u.pageId==SaveLoadPageId)return true;
    return wasOnTitle&&u.pageId==CommonDialogPageId;
}

int64_t sessionKeyOf(const std::string& name){
    if(name.empty())return of::TitleDefaultKey;
    const int64_t k=common::key52("title:"+name);
    return k<=0?of::TitleDefaultKey:k;
}

const char* gateWhyText(GateWhy w){
    switch(w){
    case GateWhy::Own:return "the mod's own authorized load";
    case GateWhy::Off:return "title_flow is off";
    case GateWhy::InWorld:return "already in the world";
    case GateWhy::Allowed:return "allowed by the shared title flow";
    case GateWhy::WaitingForLeader:return "waiting for the host to release Continue/Load";
    case GateWhy::NewGameActive:return "synchronized New Game is active";
    case GateWhy::WrongSlot:return "save slot differs from the host's selected slot";
    }
    return "";
}

GateVerdict decideLoad(const LoadInput& in){
#ifndef MUTANT_TITLEFLOW_GATE_OWN
    if(in.own)return {true,GateWhy::Own};
#endif
#ifndef MUTANT_TITLEFLOW_GATE_OFF
    if(!in.enabled)return {true,GateWhy::Off};
#endif
#ifndef MUTANT_TITLEFLOW_GATE_WORLD
    if(in.inWorld)return {true,GateWhy::InWorld};
#endif
#ifndef MUTANT_TITLEFLOW_GATE_NEWGAME
    if(in.newGameArmed)return {false,GateWhy::NewGameActive};
#endif
#ifndef MUTANT_TITLEFLOW_GATE_HOLD
    if(in.gating&&!in.allowed)return {false,GateWhy::WaitingForLeader};
#endif
#ifndef MUTANT_TITLEFLOW_GATE_SLOT
    if(in.allowed&&in.requiredSlot&&in.requested!=*in.requiredSlot)return {false,GateWhy::WrongSlot};
#endif
    return {true,GateWhy::Allowed};
}

namespace {
std::mutex gateLock;
GateView gateView;
std::mutex refusalLock;
std::vector<LoadRefusal> refusalRing;
std::vector<Spec> passRing;
std::atomic<uint64_t> nGateChecked{0},nGateRefused{0};
constexpr size_t RefusalRingMax=64;
}

void publishGate(GateView v){std::lock_guard<std::mutex> g(gateLock);gateView=v;}
namespace {
GateVerdict judge(uint32_t type,uint32_t index,double nowMs,bool keepPass){
    nGateChecked.fetch_add(1);
    GateView v;{std::lock_guard<std::mutex> g(gateLock);v=gateView;}
    LoadInput in;
    in.own=bypassHere()>0;
    in.enabled=v.enabled;in.inWorld=v.inWorld;in.gating=v.gating;in.allowed=v.allowed;
    in.newGameArmed=v.newGameArmed;in.requiredSlot=v.requiredSlot;in.requested=Spec{type,index};
    const GateVerdict r=decideLoad(in);
    if(!r.allow){
        nGateRefused.fetch_add(1);
        std::lock_guard<std::mutex> g(refusalLock);
        if(refusalRing.size()<RefusalRingMax)refusalRing.push_back({in.requested,r.why,nowMs});
    }
#ifndef MUTANT_TITLEFLOW_PASS_UNRECORDED
    else if(keepPass&&(r.why==GateWhy::Own||r.why==GateWhy::Allowed)){   // a load from the title (in the world nothing is kept)
        std::lock_guard<std::mutex> g(refusalLock);
        if(passRing.size()<RefusalRingMax)passRing.push_back(in.requested);
    }
#endif
    (void)keepPass;
    return r;
}
}
GateVerdict checkLoad(uint32_t type,uint32_t index,double nowMs){return judge(type,index,nowMs,true);}
bool continueMayStart(double nowMs){return judge(ContinueSpec.type,ContinueSpec.index,nowMs,false).allow;}
std::vector<LoadRefusal> takeLoadRefusals(){std::lock_guard<std::mutex> g(refusalLock);return std::exchange(refusalRing,{});}
std::vector<Spec> takeLoadPasses(){std::lock_guard<std::mutex> g(refusalLock);return std::exchange(passRing,{});}
GateCounts gateCounts(){return {nGateChecked.load(),nGateRefused.load()};}
void resetGateCounts(){nGateChecked=0;nGateRefused=0;}

// ---- Coordinator ------------------------------------------------------------------------------------------------------
const char* phaseName(Phase p){
    switch(p){
    case of::TitleIdle:return "idle";
    case of::TitleWaiting:return "waiting";
    case of::TitleReadyNewGame:return "ready_newgame";
    case of::TitleStartNewGame:return "start_newgame";
    case of::TitleGateLoad:return "gate_load";
    case of::TitleAllowLoad:return "allow_load";
    }
    return "unknown";
}

groupevents::Event toEvent(int64_t sessionKey,Phase phase,uint32_t nonce,uint8_t difficulty,uint16_t saveType,uint16_t saveIndex){
    groupevents::Event e;
    e.kind="titleflow";
    e.key=sessionKey;
    e.value=int64_t(phase);
    e.data={double(nonce),double(difficulty),double(saveType),double(saveIndex)};
    return e;
}

Coordinator::Coordinator(bool enabled,int64_t sessionKey){configure(enabled,sessionKey);}
void Coordinator::configure(bool enabled,int64_t sessionKey){
    enabled_=enabled;
    sessionKey_=sessionKey>=1&&sessionKey<=of::TitleKeyMost?sessionKey:of::TitleDefaultKey;
    peers_.clear();
    localPhase_=of::TitleIdle;localNonce_=0;
    localDifficulty_=uint8_t(of::TitleDiffNone);
    localSaveType_=uint16_t(of::TitleSaveTypeNone);
    localSaveIndex_=uint16_t(of::TitleSaveIndexNone);
    lastSaidAt_=-1e9;dirty_=false;
    executedNewGameNonce_=0;executedLoadNonce_=0;cancelledNonce_=0;notedNewGameNonce_=0;
    ++epochGen_;
    me_=0;isLeader_=false;sawOwner_=false;epoch_.clear();epochReset_=false;
    titleVisit_=false;loadSeen_=false;newGameHoldUntil_=0;
}

size_t Coordinator::readyCount() const {
    size_t n=(localPhase_==of::TitleReadyNewGame||localPhase_==of::TitleStartNewGame)?1:0;
    for(const auto& kv:peers_)if(kv.second.phase==of::TitleReadyNewGame||kv.second.phase==of::TitleStartNewGame)++n;
    return n;
}

uint32_t Coordinator::highestHeardNonce() const {
    uint32_t best=0;
    for(const auto& kv:peers_)if(kv.second.nonce>best)best=kv.second.nonce;
    return best;
}

void Coordinator::prunePeers(double nowMs){
    for(auto it=peers_.begin();it!=peers_.end();){
        if(nowMs-it->second.heardAt>=KeepMs)it=peers_.erase(it);
        else ++it;
    }
}

void Coordinator::hear(const groupevents::Event& e,double nowMs){
    if(!enabled_||e.kind!="titleflow"||e.party<=0||!of::titleValid(e.key,e.value,e.data))return;
#ifndef MUTANT_TITLEFLOW_FOREIGN
    if(e.key!=sessionKey_)return;
#endif
    const double heardAt=
#ifndef MUTANT_TITLEFLOW_STALE_AGE
        nowMs-double(std::max<int64_t>(0,e.age))*1000.0;
    if(nowMs-heardAt>=KeepMs)return;
#else
        nowMs;
#endif
    if(e.leader)sawOwner_=true;
    if(e.own){
        me_=e.party;
        isLeader_=e.leader;
        return;
    }
    const Phase phase=Phase(e.value);
    const uint32_t nonce=uint32_t(e.data[0]);
#ifndef MUTANT_TITLEFLOW_NONLEADER
    if(sawOwner_&&!e.leader&&of::titleLeaderPhase(e.value))return;
#endif
    auto it=peers_.find(e.party);
    if(it!=peers_.end()){
#ifndef MUTANT_TITLEFLOW_STALE_NONCE
        if(e.stamp!=0&&it->second.stamp!=0&&e.stamp<it->second.stamp)return;
        if(phase!=of::TitleIdle&&it->second.phase!=of::TitleIdle&&nonce<it->second.nonce)return;
#endif
    }else if(peers_.size()>=MaxPeers){
        return;
    }
    PeerState& p=peers_[e.party];
    p.party=e.party;p.name=e.name;p.phase=phase;p.nonce=nonce;
    p.difficulty=uint8_t(e.data[1]);p.saveType=uint16_t(e.data[2]);p.saveIndex=uint16_t(e.data[3]);
    p.leader=e.leader;p.stamp=e.stamp;p.heardAt=heardAt;
}

void Coordinator::hearEpoch(const std::string& epoch){
    if(epoch.empty()||epoch==epoch_)return;
    const bool first=epoch_.empty();
    epoch_=epoch;
    if(first)return;   // the first answer of this process: configure() already started clean
#ifndef MUTANT_TITLEFLOW_EPOCH
    // The server restarted (one process's epoch): its title flow entries, the owner it told and the local title phase
    // it was coordinating are gone. Forget the peers and the derived leadership/nonces; the opt-in and session stay.
    peers_.clear();
    me_=0;isLeader_=false;sawOwner_=false;
    localPhase_=of::TitleIdle;localNonce_=0;
    localDifficulty_=uint8_t(of::TitleDiffNone);
    localSaveType_=uint16_t(of::TitleSaveTypeNone);localSaveIndex_=uint16_t(of::TitleSaveIndexNone);
    lastSaidAt_=-1e9;dirty_=false;
    executedNewGameNonce_=0;executedLoadNonce_=0;cancelledNonce_=0;notedNewGameNonce_=0;
    titleVisit_=false;loadSeen_=false;newGameHoldUntil_=0;
    ++epochGen_;
    epochReset_=true;
#endif
}

const PeerState* Coordinator::activeDirective(double nowMs) const {
    const PeerState* best=nullptr;
    for(const auto& kv:peers_){
        const PeerState& p=kv.second;
        if(nowMs-p.heardAt>=KeepMs)continue;
        if(!of::titleLeaderPhase(int64_t(p.phase)))continue;
#ifndef MUTANT_TITLEFLOW_NONLEADER
        if(sawOwner_&&!p.leader)continue;
#endif
#ifndef MUTANT_TITLEFLOW_CANCEL_STALE
        if(p.nonce<=cancelledNonce_)continue;
#endif
        if(!best){best=&p;continue;}
        if(p.leader!=best->leader){if(p.leader)best=&p;continue;}
        if(p.nonce>best->nonce||(p.nonce==best->nonce&&p.party<best->party))best=&p;
    }
    return best;
}

std::string Coordinator::readyNewGame(uint8_t difficulty,double nowMs,uint32_t nonce){
    if(!enabled_)return "title_flow is off";
    if(inWorld_||!onTitle_)return "not on the title screen";
    if(difficulty>uint8_t(of::TitleDiffMost))return "difficulty must be 0..4";
    prunePeers(nowMs);
    uint32_t use=nonce;
    if(use==0){
        if(const auto* d=activeDirective(nowMs);d&&d->phase==of::TitleStartNewGame)use=d->nonce;
        else use=std::max({localNonce_,highestHeardNonce(),cancelledNonce_,executedNewGameNonce_})+1;
    }
#ifndef MUTANT_TITLEFLOW_STALE_NONCE
    if(use<=cancelledNonce_||(use<=executedNewGameNonce_&&!(localPhase_==of::TitleReadyNewGame&&localNonce_==use)))return "stale New Game nonce";
#endif
    if(localPhase_==of::TitleReadyNewGame&&localNonce_==use&&localDifficulty_==difficulty)return {};   // idempotent
    localPhase_=of::TitleReadyNewGame;localNonce_=use;localDifficulty_=difficulty;
    localSaveType_=uint16_t(of::TitleSaveTypeNone);localSaveIndex_=uint16_t(of::TitleSaveIndexNone);
    dirty_=true;
    return {};
}

std::string Coordinator::startNewGame(uint8_t difficulty,double nowMs){
    if(!enabled_)return "title_flow is off";
    if(inWorld_||!onTitle_)return "not on the title screen";
    if(difficulty>uint8_t(of::TitleDiffMost))return "difficulty must be 0..4";
#ifndef MUTANT_TITLEFLOW_NONLEADER
    if(sawOwner_&&!isLeader_)return "only the server host may start a synchronized New Game";
#endif
    prunePeers(nowMs);
    if(localPhase_==of::TitleStartNewGame&&localDifficulty_==difficulty&&localNonce_>cancelledNonce_)return {};   // idempotent
    const uint32_t next=std::max({localNonce_,highestHeardNonce(),cancelledNonce_,executedNewGameNonce_})+1;
    localPhase_=of::TitleStartNewGame;localNonce_=next;localDifficulty_=difficulty;
    localSaveType_=uint16_t(of::TitleSaveTypeNone);localSaveIndex_=uint16_t(of::TitleSaveIndexNone);
    dirty_=true;
    return {};
}

std::string Coordinator::gateLoad(double nowMs){
    if(!enabled_)return "title_flow is off";
    if(inWorld_||!onTitle_)return "not on the title screen";
#ifndef MUTANT_TITLEFLOW_NONLEADER
    if(sawOwner_&&!isLeader_)return "only the server host may gate Continue/Load";
#endif
    prunePeers(nowMs);
    if(localPhase_==of::TitleGateLoad&&localNonce_>cancelledNonce_)return {};   // idempotent
    const uint32_t next=std::max({localNonce_,highestHeardNonce(),cancelledNonce_,executedLoadNonce_})+1;
    localPhase_=of::TitleGateLoad;localNonce_=next;
    localDifficulty_=uint8_t(of::TitleDiffNone);
    localSaveType_=uint16_t(of::TitleSaveTypeNone);localSaveIndex_=uint16_t(of::TitleSaveIndexNone);
    dirty_=true;
    return {};
}

std::string Coordinator::allowLoad(std::optional<Spec> slot,double nowMs){
    if(!enabled_)return "title_flow is off";
    if(inWorld_||!onTitle_)return "not on the title screen";
#ifndef MUTANT_TITLEFLOW_NONLEADER
    if(sawOwner_&&!isLeader_)return "only the server host may release Continue/Load";
#endif
    if(slot&&(slot->type>uint32_t(of::TitleSaveTypeMost)||slot->index>uint32_t(of::TitleSaveIndexMost)))return "save slot out of range";
    prunePeers(nowMs);
    const uint16_t st=slot?uint16_t(slot->type):uint16_t(of::TitleSaveTypeNone);
    const uint16_t si=slot?uint16_t(slot->index):uint16_t(of::TitleSaveIndexNone);
    if(localPhase_==of::TitleAllowLoad&&localSaveType_==st&&localSaveIndex_==si&&localNonce_>cancelledNonce_)return {};   // idempotent
    const uint32_t next=std::max({localNonce_,highestHeardNonce(),cancelledNonce_,executedLoadNonce_})+1;
    localPhase_=of::TitleAllowLoad;localNonce_=next;
    localDifficulty_=uint8_t(of::TitleDiffNone);
    localSaveType_=st;localSaveIndex_=si;
    dirty_=true;
    return {};
}

std::string Coordinator::cancel(double nowMs){
    if(!enabled_)return "title_flow is off";
    prunePeers(nowMs);
    const uint32_t high=std::max({localNonce_,highestHeardNonce(),cancelledNonce_});
#ifndef MUTANT_TITLEFLOW_CANCEL_STALE
    cancelledNonce_=high;
#endif
    const Phase next=(onTitle_&&!inWorld_)?of::TitleWaiting:of::TitleIdle;
    if(localPhase_==next&&localDifficulty_==uint8_t(of::TitleDiffNone)&&localSaveType_==uint16_t(of::TitleSaveTypeNone))return {};   // idempotent
    localPhase_=next;
    localDifficulty_=uint8_t(of::TitleDiffNone);
    localSaveType_=uint16_t(of::TitleSaveTypeNone);localSaveIndex_=uint16_t(of::TitleSaveIndexNone);
    dirty_=true;
    return {};
}

bool Coordinator::ownerOnTitle(double nowMs) const {
    for(const auto& kv:peers_){
        const PeerState& p=kv.second;
        if(p.leader&&nowMs-p.heardAt<KeepMs&&p.phase!=of::TitleIdle)return true;
    }
    return false;
}

std::string Coordinator::titleLoadSeen(const Spec& requested,double nowMs){
    if(!enabled_||inWorld_)return {};
    loadSeen_=true;
    const std::string slot=std::to_string(requested.type)+" "+std::to_string(requested.index);
#ifndef MUTANT_TITLEFLOW_AUTO_NONLEADER
    if(!isLeader_)return "this game's title load slot "+slot+" went through";   // only the server's owner (the host) leads
#endif
#ifndef MUTANT_TITLEFLOW_HOST_LOAD_SILENT
    // The host loads: the guests are released. A Continue makes theirs continue too; another slot means nothing in their
    // games (each has its own save list), so they pick their own.
    const bool cont=requested==ContinueSpec;
    const uint16_t st=cont?uint16_t(requested.type):uint16_t(of::TitleSaveTypeNone);
    const uint16_t si=cont?uint16_t(requested.index):uint16_t(of::TitleSaveIndexNone);
    if(localPhase_==of::TitleAllowLoad&&localSaveType_==st&&localSaveIndex_==si&&localNonce_>cancelledNonce_)return {};   // idempotent
    prunePeers(nowMs);
    localPhase_=of::TitleAllowLoad;localNonce_=std::max({localNonce_,highestHeardNonce(),cancelledNonce_,executedLoadNonce_})+1;
    localDifficulty_=uint8_t(of::TitleDiffNone);localSaveType_=st;localSaveIndex_=si;
    executedLoadNonce_=localNonce_;   // the host's own load is under way: its release never loads it a second time
    dirty_=true;
    return "the host loads slot "+slot+": the guests are released (nonce "+std::to_string(localNonce_)+(cont?", their games continue too)":", each picks their own save)");
#else
    (void)nowMs;return "this game's title load slot "+slot+" went through";
#endif
}

void Coordinator::emitLocal(Step& out,double nowMs){
    if(!dirty_&&(localPhase_==of::TitleIdle||nowMs-lastSaidAt_<RenewMs))return;
    dirty_=false;lastSaidAt_=nowMs;
    out.say.push_back(toEvent(sessionKey_,localPhase_,localNonce_,localDifficulty_,localSaveType_,localSaveIndex_));
}

// The title visit ends (the world module is up, or the porter is in the world). The host left the title and no load went
// through the gate: a New Game. Its guests' Continue/Load is held for a while so they start New Game too (said as the
// host's StartNewGame; nobody's New Game is started for them).
void Coordinator::endTitleVisit(Step& out,double nowMs){
    const bool newGame=isLeader_&&watchLoads_&&titleVisit_&&!loadSeen_
#ifndef MUTANT_TITLEFLOW_NEWGAME_ANY_LOAD
        ;
#else
        ||(isLeader_&&watchLoads_&&titleVisit_);
#endif
    titleVisit_=false;loadSeen_=false;
#ifndef MUTANT_TITLEFLOW_HOST_NEWGAME_SILENT
    if(newGame){
        localPhase_=of::TitleStartNewGame;localNonce_=std::max({localNonce_,highestHeardNonce(),cancelledNonce_,executedNewGameNonce_})+1;
        localDifficulty_=uint8_t(2);localSaveType_=uint16_t(of::TitleSaveTypeNone);localSaveIndex_=uint16_t(of::TitleSaveIndexNone);
        executedNewGameNonce_=localNonce_;   // this game's own New Game is done: it is never started again here
        newGameHoldUntil_=nowMs+NewGameHoldMs;dirty_=true;
        out.log.push_back("the host started a New Game: the guests' Continue/Load is held (nonce "+std::to_string(localNonce_)+") so they start New Game too");
    }
#else
    (void)newGame;(void)nowMs;(void)out;
#endif
}

Coordinator::Step Coordinator::step(bool onTitle,bool inWorld,double nowMs,bool worldModule){
    Step out;
    out.gate.enabled=enabled_;out.gate.inWorld=inWorld;out.gate.gating=false;out.gate.allowed=true;out.gate.newGameArmed=false;
    if(!enabled_)return out;
    inWorld_=inWorld;onTitle_=onTitle&&!inWorld;
    if(epochReset_){
        epochReset_=false;
        out.log.push_back("server epoch changed: forgot the peers and the local title flow state");
    }
    prunePeers(nowMs);
    // In-world: withdraw from title flow once and never gate or trigger title actions.
#ifndef MUTANT_TITLEFLOW_IN_WORLD
    if(inWorld){
        if(titleVisit_)endTitleVisit(out,nowMs);
        if(localPhase_==of::TitleStartNewGame&&newGameHoldUntil_>0
#ifndef MUTANT_TITLEFLOW_NEWGAME_HOLD_FOREVER
           &&nowMs<newGameHoldUntil_
#endif
           ){
            emitLocal(out,nowMs);   // said again every RenewMs while the hold lasts
            peers_.clear();
            return out;
        }
        newGameHoldUntil_=0;
        if(localPhase_!=of::TitleIdle){
            cancelledNonce_=std::max({cancelledNonce_,localNonce_,highestHeardNonce()});
            localPhase_=of::TitleIdle;
            localDifficulty_=uint8_t(of::TitleDiffNone);
            localSaveType_=uint16_t(of::TitleSaveTypeNone);localSaveIndex_=uint16_t(of::TitleSaveIndexNone);
            dirty_=true;emitLocal(out,nowMs);
            out.log.push_back("entered the world: withdrew from shared title flow");
        }
        peers_.clear();
        return out;
    }
#endif
    if(!onTitle){
        // Splash screen or loading screen before entering the world: keep gate safe (never trigger actions off-title).
        // What this game said stays said (the host's release is said here, while its own load runs).
        // A New Game's world module is up long before its porter is (its opening cutscenes): the visit ends there, so the
        // guests hear the host's New Game while they are still on the title (2026-12-16 live: waiting for the porter
        // said nothing within a minute).
#ifndef MUTANT_TITLEFLOW_NEWGAME_WAITS_WORLD
        if(worldModule&&titleVisit_)endTitleVisit(out,nowMs);
#else
        (void)worldModule;
#endif
        if(localPhase_==of::TitleStartNewGame&&newGameHoldUntil_>0&&nowMs>=newGameHoldUntil_){   // the hold is over before the world
            newGameHoldUntil_=0;cancelledNonce_=std::max(cancelledNonce_,localNonce_);
            localPhase_=of::TitleIdle;localDifficulty_=uint8_t(of::TitleDiffNone);dirty_=true;
        }
#ifndef MUTANT_TITLEFLOW_OFFTITLE_SILENT
        emitLocal(out,nowMs);
#endif
        return out;
    }
    titleVisit_=true;
    if(newGameHoldUntil_>0){newGameHoldUntil_=0;localPhase_=of::TitleIdle;}   // back on the title: a held New Game is over
    if(localPhase_==of::TitleIdle){
        localPhase_=of::TitleWaiting;dirty_=true;
        out.log.push_back("on the title screen: waiting in shared title flow (session "+std::to_string(sessionKey_)+")");
    }

    // Evaluate leader directive: local leader action takes precedence if this game is issuing one, else peer directive.
    const bool localDirecting=of::titleLeaderPhase(int64_t(localPhase_))&&localNonce_>cancelledNonce_;
    const PeerState* peerDir=activeDirective(nowMs);
    Phase effPhase=of::TitleWaiting;
    uint32_t effNonce=0;
    uint8_t effDiff=uint8_t(of::TitleDiffNone);
    uint16_t effType=uint16_t(of::TitleSaveTypeNone),effIndex=uint16_t(of::TitleSaveIndexNone);
    bool haveDir=false;
    if(localDirecting&&(!peerDir||localNonce_>=peerDir->nonce)){
        haveDir=true;effPhase=localPhase_;effNonce=localNonce_;effDiff=localDifficulty_;effType=localSaveType_;effIndex=localSaveIndex_;
    }else if(peerDir){
        haveDir=true;effPhase=peerDir->phase;effNonce=peerDir->nonce;effDiff=peerDir->difficulty;effType=peerDir->saveType;effIndex=peerDir->saveIndex;
    }

    if(haveDir&&effPhase==of::TitleStartNewGame){
        out.gate.gating=true;out.gate.allowed=false;out.gate.newGameArmed=true;
        const bool optedIn=
#ifndef MUTANT_TITLEFLOW_READY_REQ
            localDirecting||localPhase_==of::TitleReadyNewGame;
#else
            true;
#endif
        if(optedIn){
            const bool fresh=
#ifndef MUTANT_TITLEFLOW_IDEMPOTENT
                effNonce>executedNewGameNonce_;
#else
                true;
#endif
            if(fresh){
                executedNewGameNonce_=effNonce;
                out.triggerNewGame=true;out.newGameDifficulty=effDiff<=uint8_t(of::TitleDiffMost)?effDiff:2;out.newGameNonce=effNonce;
                out.log.push_back("synchronized New Game triggered (nonce "+std::to_string(effNonce)+" difficulty "+std::to_string(out.newGameDifficulty)+")");
            }
        }else if(effNonce>notedNewGameNonce_){
            notedNewGameNonce_=effNonce;
            out.log.push_back("host started synchronized New Game (nonce "+std::to_string(effNonce)+" difficulty "+std::to_string(effDiff)+"); Continue/Load gated: start New Game too (or ready, or the host cancels)");
        }
    }else if(haveDir&&effPhase==of::TitleGateLoad){
        out.gate.gating=true;out.gate.allowed=isLeader_||localDirecting;
    }else if(haveDir&&effPhase==of::TitleAllowLoad){
        out.gate.gating=false;out.gate.allowed=true;
        if(effType<=uint16_t(of::TitleSaveTypeMost)&&effIndex<=uint16_t(of::TitleSaveIndexMost)){
            out.gate.requiredSlot=Spec{effType,effIndex};
            const bool fresh=
#ifndef MUTANT_TITLEFLOW_IDEMPOTENT
                effNonce>executedLoadNonce_;
#else
                true;
#endif
            // A load of this game's own already went through in this visit: a second request while it loads is never made
            // (two title loads at once crashed the game).
#ifndef MUTANT_TITLEFLOW_LOAD_TWICE
            if(fresh&&loadSeen_)executedLoadNonce_=effNonce;
            else
#endif
            if(fresh){
                executedLoadNonce_=effNonce;
                out.triggerLoad=true;out.loadSpec=*out.gate.requiredSlot;out.loadNonce=effNonce;
                out.log.push_back("synchronized load released (nonce "+std::to_string(effNonce)+" slot "+std::to_string(effType)+" "+std::to_string(effIndex)+")");
            }
        }
    }else{
        // No active directive yet: a guest on an owned shared-story server waits while the host is on the title too, for the
        // host to load (which releases it) or start New Game. A host already in the world (idle or gone) holds nobody.
#ifndef MUTANT_TITLEFLOW_OWNER_STICKY
        const bool guestWaiting=!isLeader_&&ownerOnTitle(nowMs);
#else
        const bool guestWaiting=!isLeader_&&sawOwner_;
#endif
        out.gate.gating=guestWaiting;out.gate.allowed=!guestWaiting;
    }

    emitLocal(out,nowMs);
    return out;
}

Coordinator::NewGameCoordView Coordinator::newGameState(double nowMs) const {
    NewGameCoordView v;
    v.enabled=enabled_;v.onTitle=onTitle_;v.inWorld=inWorld_;
    v.localPhase=localPhase_;
    v.cancelledNonce=cancelledNonce_;v.executedNewGameNonce=executedNewGameNonce_;
    if(!enabled_)return v;
    v.localDirecting=of::titleLeaderPhase(int64_t(localPhase_))&&localNonce_>cancelledNonce_;
    v.localReady=v.localDirecting||localPhase_==of::TitleReadyNewGame;
    const PeerState* peerDir=activeDirective(nowMs);
    if(v.localDirecting&&(!peerDir||localNonce_>=peerDir->nonce)){
        v.hasDirective=true;v.directivePhase=localPhase_;v.directiveNonce=localNonce_;v.directiveDifficulty=localDifficulty_;
    }else if(peerDir){
        v.hasDirective=true;v.directivePhase=peerDir->phase;v.directiveNonce=peerDir->nonce;v.directiveDifficulty=peerDir->difficulty;
    }
    return v;
}

Coordinator::Seen Coordinator::seen(double nowMs) const {
    Seen s;s.leader=isLeader_;s.hostSeen=sawOwner_;s.hostWaits=!isLeader_&&ownerOnTitle(nowMs);
    const auto* d=activeDirective(nowMs);s.newGame=!isLeader_&&d&&d->phase==of::TitleStartNewGame;
    for(const auto& kv:peers_){const PeerState& p=kv.second;if(p.leader)s.hostName=p.name;
        if(p.party!=me_&&nowMs-p.heardAt<KeepMs&&p.phase!=of::TitleIdle)s.here.push_back(p.name.empty()?"A player":p.name);}
    return s;}
std::string Coordinator::describe(double nowMs) const {
    std::ostringstream o;
    o<<"phase="<<phaseName(localPhase_)<<" session="<<sessionKey_<<" nonce="<<localNonce_
     <<" leader="<<(isLeader_?1:0)<<" owner_seen="<<(sawOwner_?1:0)
     <<" on_title="<<(onTitle_?1:0)<<" in_world="<<(inWorld_?1:0)
     <<" peers="<<peers_.size()<<" ready="<<readyCount();
    if(const auto* d=activeDirective(nowMs))
        o<<" directive="<<phaseName(d->phase)<<"#"<<d->nonce<<"("<<(d->name.empty()?std::to_string(d->party):d->name)<<")";
    return o.str();
}

// ---- Pins & pure detour builder ---------------------------------------------------------------------------------------
const codepins::Table& loadPins(){
    // Xbox app build (docs/design/xbox.md): the same function compiled with the application object's fields read as
    // globals (app+0x8d4/+0x700/+0x710 at image+0x712b0d4/...), so rcx (the app the callers still pass) is not read:
    // push rsi; push r13; push r14; push r15; sub rsp,0x88; xor r13d,r13d.
    static const codepins::Table t={{"title load",LoadRva,{0x40,0x56,0x41,0x54,0x41,0x57,0x48,0x81,0xec,0x90,0x00,0x00,0x00,0x48,0x8b,0x05},
        {{"xbox",{0x40,0x56,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x81,0xec,0x88,0x00,0x00,0x00,0x45,0x33,0xed}}}}};
    return t;
}
const codepins::Table& roomPins(){
    // Xbox: the body the script export's thunk jumps to (the room-flow start it tail-calls on Steam is inlined after it):
    // sub rsp,0x48; mov edx,ecx; mov rcx,[rooms]; call find; mov rdx,rax; test rax,rax; je.
    static const codepins::Table t={{"private room wake",RoomWakeRva,{0x48,0x83,0xec,0x28,0x8b,0xd1,0x48,0x8b,0x0d,-1,-1,-1,-1,0xe8,-1,-1,-1,-1,0x48,0x85,0xc0,0x74,0x1a},
        {{"xbox",{0x48,0x83,0xec,0x48,0x8b,0xd1,0x48,0x8b,0x0d,-1,-1,-1,-1,0xe8,-1,-1,-1,-1,0x48,0x8b,0xd0,0x48,0x85,0xc0,0x0f,0x84,-1,-1,-1,-1}}}}};
    return t;
}
std::string verifyLoad(const discovery::Sampler& s){static codepins::Once once;return once.verify(s,loadPins());}
std::string verifyRoom(const discovery::Sampler& s){static codepins::Once once;return once.verify(s,roomPins());}
const codepins::Table& newGamePins(){
    // DSUITitleMenuFunction::OnPressAcceptFontSize (0x3279dd0) is the game's New Game start: it queues the cue and the
    // root fade, sets start type +0x130 = 1, takes the input lock 0x63ed7512 and writes the profile difficulty. The
    // fade's end runs OnStartGameFlowImpl (0x327b1a0): push rbx; sub rsp,0x20; mov rbx,rcx; call the UI hub getter. Its
    // New Game branch writes the starting area (0x32cc050) and starts the "ds_world" asset (0x3669400) while GameModule
    // is null. RIP displacements wildcarded.
    // Xbox app build: OnPressAcceptFontSize is the RTTI method itself (no thunk) with the start cue inlined (Menu+0xe0:
    // +0x40 = [this+0x110], +0x48 = 1); OnStartGameFlowImpl likewise, its New Game branch with the starting-area write
    // inlined (that pin sits on the inlined `lea rax,"_l000_area00"; mov [area],rax`) and the "ds_world" start inlined
    // too; the world start's own copy (MenuModule::StartGame's target) is pinned as before.
    static const codepins::Table t={
        {"native New Game start (DSUITitleMenuFunction::OnPressAcceptFontSize)",NewGameStartRva,{0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x91,0x10,0x01,0x00,0x00},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x8b,0xf9,0x41,0xb0,0x01,0x48,0x8b,0x90,0xe0,0x00,0x00,0x00,0x48,0x8b,0x81,0x10,0x01,0x00,0x00,0x48,0x89,0x42,0x40,0xc6,0x42,0x48,0x01}}}},
        {"native New Game flow end (DSUITitleMenuFunction::OnStartGameFlowImpl)",NewGameFlowRva,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8},
            {{"xbox",{0x4c,0x89,0x44,0x24,0x18,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8}}}},
        {"native New Game starting area",NewGameSetAreaRva,{0x48,0x89,0x0d,-1,-1,-1,-1,0xc3},
            {{"xbox",{0x48,0x8d,0x05,-1,-1,-1,-1,0x48,0x89,0x05,-1,-1,-1,-1}}}},
        {"native New Game world start",NewGameStartWorldRva,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x83,0x3d,-1,-1,-1,-1,0x00,0x48,0x8b,0xfa},
            {{"xbox",{0x48,0x83,0xec,0x28,0x48,0x83,0x3d,-1,-1,-1,-1,0x00,0x0f,0x85,-1,-1,-1,-1,0x48,0x85,0xd2}}}},
        // The pre-accept sentinel: both the constructor and the title page init write 0x02ff at +0x130 (start type
        // 0xff = -1, difficulty 2 = Normal). The live text-size-panel read on 2026-12-11 saw exactly -1/2.
        {"native New Game start type sentinel (constructor)",TitleStartTypeCtorSite,{0x66,0xc7,0x83,0x30,0x01,0x00,0x00,0xff,0x02}},
        {"native New Game start type sentinel (page init)",TitleStartTypeInitSite,{0x66,0xc7,0x83,0x30,0x01,0x00,0x00,0xff,0x02}},
    };
    return t;
}
namespace {
// The direct call/jump targets of OnPressAcceptFontSize's start sequence, at the offsets the partner's verified sources
// name (native/mod/title_wait.cpp, the text-size accept's own start). Read-only; a target that moved is refused.
bool xboxBuild(const discovery::Sampler& s){return s.base.map()&&s.base.map()->name&&std::strcmp(s.base.map()->name,"xbox")==0;}
// The Xbox app build inlines four of the seven callees (the start cue, the profile getter, the profile set of type 6 and
// the settings save; only the set has an out-of-line copy there, 0x366e880): their call sites are checked as the inlined bytes
// (the cue in the start pin above, the other three here), the fade, the UI getter and the input lock stay direct calls.
const codepins::Table& newGameInlinedPins(){
    static const codepins::Table t={
        // mov rbx,[profile holder]; movzx eax,[this+0x131]; mov rcx,[rbx+0x300]; cmp [rcx+6],al; je; mov [rcx+6],al;
        // mov rax,[profile holder]; mov byte [rax+0x69d],1  (Steam: getter -> holder+0x260, set(profile, 6, [this+0x131]))
        {"native New Game profile difficulty (inlined getter and set)",NewGameProfileGetSite,{0xe8,-1,-1,-1,-1},
            {{"xbox",{0x48,0x8b,0x1d,-1,-1,-1,-1,0x0f,0xb6,0x87,0x31,0x01,0x00,0x00,0x48,0x8b,0x8b,0x00,0x03,0x00,0x00,0x38,0x41,0x06,0x74,0x11,0x88,0x41,0x06,0x48,0x8b,0x05,-1,-1,-1,-1,0xc6,0x80,0x9d,0x06,0x00,0x00,0x01}}}},
        // the settings save (holder+0x69d dirty -> write, +0x30 = 1; +0x698 -> +0x248 = 1) and the function's return
        {"native New Game settings save (inlined)",NewGameSaveSite,{0xe9,-1,-1,-1,-1},
            {{"xbox",{0x48,0x8b,0x1d,-1,-1,-1,-1,0x80,0xbb,0x9d,0x06,0x00,0x00,0x00,0x74,0x33,0x48,0x8b,0x0d,-1,-1,-1,-1,0x48,0x8b,0x83,0x00,0x03,0x00,0x00,0x4c,0x8b,0x01,0x80,0x78,0x5e,0x00,0x0f,0x95,0xc2,0x41,0xff,0x50,0x28,0xe8,-1,-1,-1,-1,0xe8,-1,-1,-1,-1,0x83,0x7b,0x30,0x00,0x75,0x07,0xc7,0x43,0x30,0x01,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x80,0xb8,0x98,0x06,0x00,0x00,0x00,0x74,0x13,0x83,0xb8,0x48,0x02,0x00,0x00,0x00,0x75,0x0a,0xc7,0x80,0x48,0x02,0x00,0x00,0x01,0x00,0x00,0x00,0x48,0x8b,0x5c,0x24,0x30,0x48,0x83,0xc4,0x20,0x5f,0xc3}}}},
    };
    return t;
}
std::string newGameCallChainDiffer(const discovery::Sampler& s){
    struct Site{uint64_t at,target;bool tail;const char* name;bool inlinedXbox;};
    static const Site sites[]={
        {NewGameCueSite,NewGameCueRva,false,"start cue",true},
        {NewGameFadeSite,NewGameFadeRva,false,"root fade",false},
        {NewGameUiSite,game::UIHub::Getter,false,"UI globals",false},
        {NewGameInputSite,NewGameInputRva,false,"input lock",false},
        {NewGameProfileGetSite,NewGameProfileGetRva,false,"profile getter",true},
        {NewGameProfileSetSite,NewGameProfileSetRva,false,"profile set",true},
        {NewGameSaveSite,NewGameSaveRva,true,"settings save",true},
    };
    const bool xbox=xboxBuild(s);
    if(xbox)if(auto why=codepins::check(s,newGameInlinedPins());!why.empty())return why;
    for(const auto& c:sites){
        if(xbox&&c.inlinedXbox)continue;
        // the target decoded where the call is in the running build (codepins.h direct): a mapped build moves the rel32
        uint8_t b=0;
        if(!codepins::read(s,s.base+c.at,&b,1))return std::string("native New Game ")+c.name+" call site is not readable";
        if(b!=(c.tail?0xe9:0xe8))return std::string("native New Game ")+c.name+" call site is not a direct "+(c.tail?"jump":"call");
        if(!codepins::direct(s,c.name,c.at,c.tail?0xe9:0xe8,c.target).empty())return std::string("native New Game ")+c.name+" target differs";
    }
    return {};
}
}
std::string newGamePinsDiffer(const discovery::Sampler& s){
#ifndef MUTANT_TITLEFLOW_NEWGAME_PIN
    if(auto why=codepins::check(s,newGamePins());!why.empty())return why;
    return newGameCallChainDiffer(s);
#else
    return {};
#endif
}
bool newGameTitleReady(const discovery::Sampler& s){
    uint64_t module=1,appVtable=0;
    if(!s.read(s.base+game::GameModule::Slot,&module,8)||module!=0)return false;
    return s.read(s.base+AppGlobalRva,&appVtable,8)&&appVtable!=0;
}
std::string verifyNewGame(const discovery::Sampler& s){
    if(auto why=newGamePinsDiffer(s);!why.empty())
        return "native New Game callback candidate is not confirmed on this build: "+why;
    return "native New Game path (DSUITitleMenuFunction::OnPressAcceptFontSize 0x3279dd0 -> OnStartGameFlowImpl 0x327b1a0) is "
           "pinned, but automatic entry is off: live DSUITitleMenuFunction instance requires opt-in observation and "
           +unresolvedNewGamePrerequisites();
}
bool startNewGameNative(const discovery::Sampler& s,uint8_t,std::string& why){
    why=verifyNewGame(s);return false;
}

// ---- Native title-menu Update instance observation (pure side) --------------------------------------------------------
const codepins::Table& titleMenuPins(){
    // DSUITitleMenuFunction::vfunc_14 (Update) prologue, build 13300582:
    // mov [rsp+0x10],rbx; mov [rsp+0x18],rbp; mov [rsp+0x20],rsi; push rdi; sub rsp,0x40.
    // Xbox: mov [rsp+8],rbx; mov [rsp+0x10],rbp; mov [rsp+0x18],rsi; mov [rsp+0x20],rdi; push r14; sub rsp,0x30
    // (this in rcx, dt in xmm1 as on Steam).
    static const codepins::Table t={{"title menu update (DSUITitleMenuFunction::vfunc_14)",TitleUpdateRva,
        {0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x40},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x41,0x56,0x48,0x83,0xec,0x30}}}}};
    return t;
}
std::string titleMenuPinsDiffer(const discovery::Sampler& s,uint64_t stub){
    if(auto why=codepins::check(s,titleMenuPins());!why.empty())return why;
    uint64_t slot=0;
    const uint64_t at=s.base+TitleMenuVtableRva+TitleUpdateSlot*8;
    if(!s.read(at,&slot,8))return "the title menu vtable slot is not readable";
    if(slot!=s.base+TitleUpdateRva&&!(stub&&slot==stub))return "the title menu vtable slot differs";
    return {};
}
ObserveView validateTitleObservation(const ObserveInput& in){
#ifdef MUTANT_TITLEFLOW_OBSERVE
    ObserveView v;v.valid=in.observed;v.why=v.valid?"":"no_title_update";return v;   // the mutant: trust any observed pointer
#else
    ObserveView v;
    if(!in.armed){v.why="observation_off";return v;}
    if(!in.observed||in.instance==0){v.why="no_title_update";return v;}
    if(!in.pinnedBuild){v.why="build_differs";return v;}
    if(!in.gameModuleNull||!in.titlePage){v.why="not_title";return v;}
    if(!in.vtableMatches){v.why="vtable_differs";return v;}
    const int64_t age=int64_t(in.nowMs)-int64_t(in.lastMs);
    v.ageMs=double(age);
    if(age<0||age>int64_t(TitleObserveCurrentMs)){v.why="stale";return v;}
    v.valid=true;v.why="";
    return v;
#endif
}
std::string observeStatusText(const ObserveStatus& o){
    std::ostringstream s;
    s<<"ng_observe="<<(o.armed?1:0)<<" ng_instance="<<(o.valid?1:0);
    if(o.valid){
        char at[32];std::snprintf(at,sizeof at,"0x%llx",static_cast<unsigned long long>(o.instance));
        s<<" ng_this="<<at<<" ng_ticks="<<o.ticks<<" ng_age_ms="<<static_cast<long long>(o.ageMs);
    }else if(o.armed)s<<" ng_instance_why="<<o.why;
    s<<" ng_accept="<<(o.accept?1:0);
    if(o.accept){
        char at[32],fade[32],owner[32];
        std::snprintf(at,sizeof at,"0x%llx",static_cast<unsigned long long>(o.acceptInstance));
        std::snprintf(fade,sizeof fade,"0x%llx",static_cast<unsigned long long>(o.acceptFadeTarget));
        std::snprintf(owner,sizeof owner,"0x%llx",static_cast<unsigned long long>(o.acceptFadeOwner));
        s<<" ng_accept_this="<<at<<" ng_start_type="<<o.acceptStartType<<" ng_fade="<<fade<<" ng_fade_owner="<<owner
         <<" ng_accept_age_ms="<<static_cast<long long>(o.acceptAgeMs)<<" ng_same_instance="<<(o.acceptSameInstance?1:0)
         <<" ng_lock="<<(o.lockKnown?(o.lockHeld?"1":"0"):"?")<<" ng_lock_seen="<<(o.lockSeen?1:0);
    }
    s<<" ng_world="<<(o.world?1:0);
    if(o.world)s<<" ng_flow_ms="<<static_cast<long long>(o.flowMs);
    return s.str();
}
bool newGameAcceptAlreadyLatched(const ObserveStatus& o){
#ifdef MUTANT_TITLEFLOW_NG_STALE_LOCK
    return o.accept||o.lockSeen;   // mutant: a stale input-lock latch from an earlier title instance blocks again
#else
    // Only an accept on the instance observed now is a started flow. lockSeen is the accept's separate input-lock
    // evidence and survives the title->world transition; on a fresh title instance it is not an accept.
    return o.accept&&o.instance!=0&&o.acceptInstance==o.instance;
#endif
}

// ---- Native New Game accept/flow observation (pure side) -------------------------------------------------------------
bool latchNewGameAccept(NewGameAccept& out,const NewGameStepInput& in){
#ifdef MUTANT_TITLEFLOW_NEWGAME_OBSERVE
    // The mutant: any observed start type is an accept, whatever instance or vtable it came from.
    if(!in.armed||in.instance==0)return false;
    out.accepted=true;out.instance=in.instance;out.vtable=in.vtable;out.titleVtable=in.titleVtable;
    out.startType=in.startType;out.fadeTarget=in.fadeTarget;out.fadeOwner=in.fadeOwner;out.atMs=in.nowMs;
    return true;
#else
    if(out.accepted)return false;                          // the first accept wins
    if(!in.armed||in.instance==0)return false;             // no live instance
    if(!in.titleVtable||in.vtable!=in.titleVtable)return false;   // the pinned DSUITitleMenuFunction instance
    if(in.startType!=1)return false;                       // OnPressAcceptFontSize's New Game start type
    out.accepted=true;out.instance=in.instance;out.vtable=in.vtable;out.titleVtable=in.titleVtable;
    out.startType=in.startType;out.fadeTarget=in.fadeTarget;out.fadeOwner=in.fadeOwner;out.atMs=in.nowMs;
    return true;
#endif
}
NewGameFlowView validateNewGameFlow(const NewGameFlowInput& in){
    NewGameFlowView v;
#ifdef MUTANT_TITLEFLOW_NEWGAME_FLOW
    // The mutant: an accept proves itself and the world without any instance or flow check.
    if(in.accept&&in.accept->accepted){v.accepted=true;v.sameInstance=true;v.inputLocked=in.lockKnown&&in.lockHeld;
        v.world=true;v.flowMs=in.nowMs-in.accept->atMs;}
    return v;
#else
    if(!in.accept||!in.accept->accepted)return v;
    v.accepted=true;
    v.sameInstance=in.accept->vtable==in.accept->titleVtable&&in.accept->instance!=0;
    v.inputLocked=in.lockKnown&&in.lockHeld;
    v.world=in.moduleKnown&&!in.gameModuleNull;            // the world module exists: the flow end started it
    v.flowMs=v.world?in.nowMs-in.accept->atMs:-1;
    return v;
#endif
}
bool readTitleInputLock(const discovery::Sampler& s,bool& known){
    known=false;
    uint64_t hub=0,vtable=0,locks=0,flags=0;
    if(!s.read(s.base+game::UIHub::Slot,&hub,8)||!hub)return false;
    if(!s.read(hub,&vtable,8)||vtable!=s.base+game::UIHub::Vtable)return false;
    if(!s.read(hub+game::UIHub::InputLock,&locks,8)||!locks)return false;
    if(!s.read(locks+game::UIHub::InputLockFlags,&flags,8))return false;
    known=true;
    return (flags&game::UIHub::InputLockHeld)!=0;
}
bool latchNewGameLock(bool& seen,const NewGameLockInput& in){
#ifdef MUTANT_TITLEFLOW_NEWGAME_LOCK
    // The mutant: the latch only proves the title screen, so the title->world transition loses the evidence.
    if(!in.gameModuleNull){seen=false;return false;}
#endif
    if(seen)return false;                                  // the first held read wins
    if(!in.accepted||!in.moduleKnown||!in.gameModuleNull)return false;   // only the title's own accept, before the world
    if(!in.lockKnown||!in.lockHeld)return false;
    seen=true;return true;
}

// ---- B9 Synchronized New Game native launch adapter (pure side) ------------------------------------------------------
std::optional<uint32_t> parseNewGameNonce(const std::string& s){
    size_t i=0;while(i<s.size()&&s[i]==' ')++i;
    size_t end=s.size();while(end>i&&s[end-1]==' ')--end;
    if(i==end)return std::nullopt;
    uint64_t v=0;
    for(size_t k=i;k<end;++k){
        const unsigned char c=static_cast<unsigned char>(s[k]);
        if(c<'0'||c>'9')return std::nullopt;
        v=v*10+uint64_t(c-'0');
        if(v>uint64_t(of::TitleNonceMost))return std::nullopt;
    }
    if(v<1)return std::nullopt;
    return uint32_t(v);
}

namespace {
bool hasFontWord(const std::string& text){
    std::string word;
    auto check=[&]()->bool{
        return word=="font"||word=="fontsize"||word=="size"||word=="large";
    };
    for(unsigned char ch:text){
        if(std::isalnum(ch))word+=char(std::tolower(ch));
        else{if(!word.empty()&&check())return true;word.clear();}
    }
    return !word.empty()&&check();
}
}

bool isNewGameTextSizePanel(const ui::State& u){
#ifdef MUTANT_TITLEFLOW_NG_PANEL
    return !u.inWorld&&u.menuKnown&&u.page!=0&&u.pageId==TitlePageId;   // mutant: any TitleMenu focus counts as text-size
#else
    if(u.inWorld||!u.menuKnown||!u.page||u.pageId!=TitlePageId)return false;
    if(!u.focusRead||!u.focusKnown||!u.focusTag||u.dialogTag!=0)return false;
    return hasFontWord(u.focusName)||hasFontWord(u.focusText);
#endif
}
bool newGamePreAcceptStartType(int type){
#ifdef MUTANT_TITLEFLOW_NG_START_IDLE
    (void)type;return true;   // mutant: an actual accept (or another flow) passes as the pre-accept sentinel
#else
    return type==TitleStartTypeIdle;
#endif
}

NewGameTitleState readNewGameTitleState(const discovery::Sampler& s,uint64_t instance){
    NewGameTitleState out;
    out.instance=instance;
    if(!instance)return out;
    uint64_t vtable=0;
    if(!s.read(instance,&vtable,8)||vtable!=s.base+TitleMenuVtableRva)return out;
    out.vtable=vtable;
    int8_t st=0;uint8_t diff=uint8_t(of::TitleDiffNone);
    uint64_t cue=0,fade=0,owner=0,cb=0;
    if(!s.read(instance+TitleStartType,&st,1))return out;
    if(!s.read(instance+TitleDifficulty,&diff,1))return out;
    if(!s.read(instance+TitleCueArg,&cue,8))return out;
    if(!s.read(instance+TitleFadeTarget,&fade,8))return out;
    if(!s.read(instance+TitleFadeOwner,&owner,8))return out;
    if(owner&&!s.read(owner+TitleFadeOwnerSlot,&cb,8))return out;
    out.startType=int(st);
    out.difficultyKnown=true;out.difficulty=diff;
    out.cueArg=cue;out.fadeTarget=fade;out.fadeOwner=owner;out.fadeCallback=cb;
    out.lockHeld=readTitleInputLock(s,out.lockKnown);
    out.readable=true;
    return out;
}

std::string unresolvedNewGamePrerequisites(){
    return "live proof covers the authenticated host's one-shot direct call through the guarded lab path. "
           "Paired same-nonce acceptance and independent world readback are still required before automatic or release dispatch.";
}

const char* newGameAbortCode(NewGameAbort a){
    switch(a){
    case NewGameAbort::None:return "ready";
    case NewGameAbort::ReleaseBuild:return "release_build";
    case NewGameAbort::OptInOff:return "opt_in_off";
    case NewGameAbort::AutomaticDisabled:return "automatic_disabled";
    case NewGameAbort::WrongPhase:return "wrong_phase";
    case NewGameAbort::LocalNotReady:return "local_not_ready";
    case NewGameAbort::MalformedNonce:return "malformed_nonce";
    case NewGameAbort::DuplicateNonce:return "duplicate_nonce";
    case NewGameAbort::InvalidDifficulty:return "invalid_difficulty";
    case NewGameAbort::BuildNotPinned:return "build_not_pinned";
    case NewGameAbort::NotOnTitle:return "not_on_title";
    case NewGameAbort::StaleInstance:return "stale_instance";
    case NewGameAbort::NotTextSizePanel:return "not_text_size_panel";
    case NewGameAbort::TitleStateUnready:return "title_state_unready";
    case NewGameAbort::FlowAlreadyStarted:return "flow_already_started";
    case NewGameAbort::DifficultyNotConfirmed:return "difficulty_not_confirmed";
    case NewGameAbort::InputLockHeld:return "input_lock_held";
    case NewGameAbort::RuntimeProofMissing:return "runtime_proof_missing";
    case NewGameAbort::LabProofUsed:return "lab_proof_used";
    case NewGameAbort::NoInvoker:return "no_invoker";
    case NewGameAbort::InvokeFailed:return "invoke_failed";
    }
    return "unknown";
}

const char* newGameAbortText(NewGameAbort a){
    switch(a){
    case NewGameAbort::None:return "guarded synchronized New Game dispatch is ready";
    case NewGameAbort::ReleaseBuild:return "disposable New Game launch adapter is refused in release builds";
    case NewGameAbort::OptInOff:return "explicit disposable opt-in (title_flow, title_flow_apply, title_flow_newgame_lab) is off";
    case NewGameAbort::AutomaticDisabled:return "automatic synchronized New Game invocation is disabled";
    case NewGameAbort::WrongPhase:return "coordinator is not in an active StartNewGame phase on the title screen";
    case NewGameAbort::LocalNotReady:return "local player has not explicitly readied for synchronized New Game";
    case NewGameAbort::MalformedNonce:return "synchronized New Game nonce is malformed, cancelled, or mismatches the active directive";
    case NewGameAbort::DuplicateNonce:return "synchronized New Game nonce was already dispatched";
    case NewGameAbort::InvalidDifficulty:return "coordinated New Game difficulty is outside 0..4";
    case NewGameAbort::BuildNotPinned:return "native New Game or title menu Update code pins are not confirmed";
    case NewGameAbort::NotOnTitle:return "game is not on the title screen (GameModule non-null or application uninitialized)";
    case NewGameAbort::StaleInstance:return "live DSUITitleMenuFunction instance is missing, invalid, or stale";
    case NewGameAbort::NotTextSizePanel:return "ordinary New Game preparation has not reached the text-size panel";
    case NewGameAbort::TitleStateUnready:return "live DSUITitleMenuFunction pre-accept fields (cue/fade/owner) are unreadable or null";
    case NewGameAbort::FlowAlreadyStarted:return "a native New Game or title transition flow is already active on this title instance";
    case NewGameAbort::DifficultyNotConfirmed:return "live title difficulty byte [this+0x131] is unreadable or does not match the coordinated difficulty";
    case NewGameAbort::InputLockHeld:return "title UI input lock is unreadable or already held";
    case NewGameAbort::RuntimeProofMissing:return "exact live runtime proof is missing for direct OnPressAcceptFontSize invocation";
    case NewGameAbort::LabProofUsed:return "the one-shot lab-only direct New Game invocation was already used in this process";
    case NewGameAbort::NoInvoker:return "no native New Game invoker is bound";
    case NewGameAbort::InvokeFailed:return "native New Game invoker returned false";
    }
    return "unknown";
}

NewGameDispatchVerdict validateNewGameDispatch(const NewGameDispatchInput& in){
    auto fail=[](NewGameAbort a,std::string detail={}){
        NewGameDispatchVerdict v;v.allow=false;v.abort=a;
        v.detail=detail.empty()?std::string(newGameAbortText(a)):std::move(detail);
        return v;
    };
#ifndef MUTANT_TITLEFLOW_NG_RELEASE
    if(in.releaseBuild)return fail(NewGameAbort::ReleaseBuild);
#endif
#ifndef MUTANT_TITLEFLOW_NG_OPTIN
    if(!in.titleFlowEnabled||!in.applyEnabled||!in.disposableOptIn)return fail(NewGameAbort::OptInOff);
#endif
#ifndef MUTANT_TITLEFLOW_NG_NO_AUTO
    if(in.automaticInvocation)return fail(NewGameAbort::AutomaticDisabled,
        std::string(newGameAbortText(NewGameAbort::AutomaticDisabled))+"; "+unresolvedNewGamePrerequisites());
#endif
#ifndef MUTANT_TITLEFLOW_NG_PHASE
    if(!in.coord.enabled||in.coord.inWorld||!in.coord.onTitle||!in.coord.hasDirective||
       in.coord.directivePhase!=of::TitleStartNewGame)
        return fail(NewGameAbort::WrongPhase);
#endif
#ifndef MUTANT_TITLEFLOW_NG_READY
    if(!in.coord.localReady)return fail(NewGameAbort::LocalNotReady);
#endif
#ifndef MUTANT_TITLEFLOW_NG_NONCE
    if(in.coord.directiveNonce<1||uint64_t(in.coord.directiveNonce)>uint64_t(of::TitleNonceMost)||
       in.requestedNonce<1||in.requestedNonce>uint64_t(of::TitleNonceMost)||
       in.requestedNonce!=uint64_t(in.coord.directiveNonce)||
       in.coord.directiveNonce<=in.coord.cancelledNonce)
        return fail(NewGameAbort::MalformedNonce);
#endif
#ifndef MUTANT_TITLEFLOW_NG_DUPLICATE
    if(in.coord.directiveNonce<=in.dispatchedNonce)return fail(NewGameAbort::DuplicateNonce);
#endif
#ifndef MUTANT_TITLEFLOW_NG_DIFFICULTY
    if(in.coord.directiveDifficulty>uint8_t(of::TitleDiffMost))return fail(NewGameAbort::InvalidDifficulty);
#endif
    if(!in.observe.armed||!in.observe.observed||in.observe.instance==0){
#ifndef MUTANT_TITLEFLOW_NG_STALE
        return fail(NewGameAbort::StaleInstance,std::string(newGameAbortText(NewGameAbort::StaleInstance))+" (observation_off_or_empty)");
#endif
    }
    if(!in.observe.pinnedBuild)return fail(NewGameAbort::BuildNotPinned);
    if(!in.titleReady)return fail(NewGameAbort::NotOnTitle);
#ifndef MUTANT_TITLEFLOW_NG_STALE
    {const auto ov=validateTitleObservation(in.observe);
     if(!ov.valid)return fail(NewGameAbort::StaleInstance,std::string(newGameAbortText(NewGameAbort::StaleInstance))+" ("+ov.why+")");}
    if(in.titleState.instance!=0&&in.titleState.instance!=in.observe.instance)
        return fail(NewGameAbort::StaleInstance,"title instance changed between observation and field read");
#endif
#ifndef MUTANT_TITLEFLOW_NG_PANEL
    if(!in.textSizePanel)return fail(NewGameAbort::NotTextSizePanel);
#endif
    if(in.acceptAlreadyLatched)return fail(NewGameAbort::FlowAlreadyStarted);
#ifndef MUTANT_TITLEFLOW_NG_TITLE_STATE
    if(!in.titleState.readable||in.titleState.instance!=in.observe.instance)return fail(NewGameAbort::TitleStateUnready);
    // -1 is the pinned pre-accept sentinel (the constructor writes 0x02ff at +0x130). A 1
    // (the native accept) or 3 (another flow) means the flow already started.
    if(!newGamePreAcceptStartType(in.titleState.startType))return fail(NewGameAbort::FlowAlreadyStarted);
    if(in.titleState.cueArg==0||in.titleState.fadeTarget==0||in.titleState.fadeOwner==0||in.titleState.fadeCallback==0)
        return fail(NewGameAbort::TitleStateUnready);
#endif
#ifndef MUTANT_TITLEFLOW_NG_DIFF_MATCH
    if(!in.titleState.difficultyKnown||in.titleState.difficulty>uint8_t(of::TitleDiffMost)||
       in.titleState.difficulty!=in.coord.directiveDifficulty)
        return fail(NewGameAbort::DifficultyNotConfirmed);
#endif
#ifndef MUTANT_TITLEFLOW_NG_INPUT_LOCK
    if(!in.titleState.lockKnown||in.titleState.lockHeld)return fail(NewGameAbort::InputLockHeld);
#endif
#if !defined(MUTANT_TITLEFLOW_NG_PROOF) && !defined(MUTANT_TITLEFLOW_NG_LAB_PROOF)
    // The explicit one-shot lab call is the only way past this gate while NewGameRuntimeProofVerified is false; the
    // release and automatic checks above still refuse it. Every other caller stays fail-closed.
    if(!in.runtimeProofVerified&&!in.explicitLabCall)return fail(NewGameAbort::RuntimeProofMissing,unresolvedNewGamePrerequisites());
#endif
    NewGameDispatchVerdict ok;
    ok.allow=true;ok.abort=NewGameAbort::None;
    ok.instance=in.observe.instance;
    ok.nonce=in.coord.directiveNonce;
    ok.difficulty=in.coord.directiveDifficulty;
    return ok;
}

NewGameDispatchVerdict NewGameLaunchAdapter::dispatch(NewGameDispatchInput in,const Invoker& invoke){
    in.dispatchedNonce=dispatchedNonce_;
#ifndef MUTANT_TITLEFLOW_NG_LAB_ONCE
    if(in.explicitLabCall&&labCallUsed_){
        last_=NewGameDispatchVerdict{};last_.allow=false;last_.abort=NewGameAbort::LabProofUsed;
        last_.detail=newGameAbortText(NewGameAbort::LabProofUsed);
        return last_;
    }
#endif
    last_=validateNewGameDispatch(in);
    if(!last_.allow)return last_;
    if(!invoke){
        last_.allow=false;last_.abort=NewGameAbort::NoInvoker;last_.detail=newGameAbortText(NewGameAbort::NoInvoker);
        return last_;
    }
    // One-shot even when the call faults or fails: a second explicit lab call is always refused.
    if(in.explicitLabCall)labCallUsed_=true;
    if(!invoke(last_.instance)){
        last_.allow=false;last_.abort=NewGameAbort::InvokeFailed;last_.detail=newGameAbortText(NewGameAbort::InvokeFailed);
        return last_;
    }
    dispatchedNonce_=last_.nonce;
    return last_;
}

std::string adapterStatusText(bool disposableOptIn,const NewGameDispatchVerdict& v,bool textSizePanel,
                              const NewGameTitleState& ts,bool verbose){
    if(!disposableOptIn&&!verbose)return "ng_adapter=off";
    std::ostringstream s;
    s<<"ng_adapter="<<(disposableOptIn?"disposable_no_auto":"off")
     <<" ng_launch_ready="<<(v.allow?1:0)
     <<" ng_launch_why="<<newGameAbortCode(v.abort)
     <<" ng_panel_fontsize="<<(textSizePanel?1:0);
    if(ts.readable){
        char cue[32],cb[32];
        std::snprintf(cue,sizeof cue,"0x%llx",static_cast<unsigned long long>(ts.cueArg));
        std::snprintf(cb,sizeof cb,"0x%llx",static_cast<unsigned long long>(ts.fadeCallback));
        s<<" ng_start_type_now="<<ts.startType
         <<" ng_diff_byte="<<int(ts.difficulty)
         <<" ng_cue="<<cue<<" ng_fade_cb="<<cb
         <<" ng_lock_now="<<(ts.lockKnown?(ts.lockHeld?"1":"0"):"?");
    }
    return s.str();
}

namespace {
// A jump over the whole first instructions `first` of `at` to `hook`; `entry` runs them and goes on behind them.
bool buildDetour(const char* what,uint64_t at,const std::vector<uint8_t>& first,codepatch::Group& group,codepatch::Memory& memory,codepatch::Arena& arena,uint64_t hook,uint64_t& entry,std::string& why){
    const std::string name=what;
    std::vector<uint8_t> current(first.size());
    if(!memory.read(at,current.data(),current.size())){why=name+" prologue could not be read";return false;}
    if(current!=first){why=name+" prologue bytes differ";return false;}
    uint8_t* back=arena.take(32);uint8_t* stub=arena.take(32);
    if(!back||!stub){why=name+" detour allocation failed";return false;}
    std::memcpy(back,first.data(),first.size());
    const auto jb=codepatch::jump(codepatch::Jump::Ind14,reinterpret_cast<uint64_t>(back)+first.size(),at+first.size());
    std::memcpy(back+first.size(),jb.data(),jb.size());
    memory.flush(back,first.size()+jb.size());
    const auto js=codepatch::jump(codepatch::Jump::Ind14,reinterpret_cast<uint64_t>(stub),hook);
    std::memcpy(stub,js.data(),js.size());
    memory.flush(stub,js.size());
    const auto j=codepatch::jump(codepatch::Jump::Rel5,at,reinterpret_cast<uint64_t>(stub),first.size());
    if(j.empty()){why=name+" detour target out of rel32 range";return false;}
    if(!group.apply({codepatch::code((name+" gate").c_str(),at,j,first)},why))return false;
    entry=reinterpret_cast<uint64_t>(back);
    return true;
}
}
bool buildLoadDetour(codepatch::Group& group,codepatch::Memory& memory,codepatch::Arena& arena,mod::ImageBase base,uint64_t hook,uint64_t& entry,std::string& why){
    // push rsi; push r12; push r15 (6 whole bytes, no rip-relative operand). The Xbox app build: push rsi; push r13;
    // push r14 (also 6 whole bytes, Rel5 fits; its push r15 follows and runs from the original after the jump back).
    static const std::vector<uint8_t> pinned={0x40,0x56,0x41,0x54,0x41,0x57},xbox={0x40,0x56,0x41,0x55,0x41,0x56};
    const auto* map=base.map();
    return buildDetour("title load",base+LoadRva,map&&map->name&&std::strcmp(map->name,"xbox")==0?xbox:pinned,group,memory,arena,hook,entry,why);
}
bool buildContinueDetour(codepatch::Group& group,codepatch::Memory& memory,codepatch::Arena& arena,mod::ImageBase base,uint64_t hook,uint64_t& entry,std::string& why){
    static const std::vector<uint8_t> first={0x40,0x53,0x48,0x83,0xec,0x20};
    return buildDetour("title Continue",base+ContinueRva,first,group,memory,arena,hook,entry,why);
}
const codepins::Table& continuePins(){
    // push rbx; sub rsp,0x20; mov rdx,[rcx+0x108]; mov rbx,rcx; call the cue; ... byte [rbx+0x130]=0 (start type Continue).
    // Not in the Xbox app's map yet: there it is not hooked, and a refused Continue still goes black.
    static const codepins::Table t={{"title Continue",ContinueRva,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x91,0x08,0x01,0x00,0x00,0x48,0x8b,0xd9,0xe8}},
                                    {"title Continue, its start type",ContinueTypeSite,{0xc6,0x83,0x30,0x01,0x00,0x00,0x00}}};
    return t;
}

std::string verifySplash(const discovery::Sampler& s){
    if(!s.base)return "the game image is unknown";
#ifndef MUTANT_TITLEFLOW_SPLASH_SLOT
    const uint64_t at=s.base+SplashVtableRva+SplashSlot*8;
    uint64_t vt=0;
    if(!s.read(at,&vt,8))return "the splash page's vtable could not be read";
    if(vt!=s.base+SplashUpdateRva)return "the splash page's vtable differs";
#endif
    // DSUISplashScreenMenuFunction::vfunc_14 prologue (build 13300582): mov [rsp+0x10],rbx; push rdi; sub rsp,0x30.
    // Xbox: rbx saved at [rsp+8]; the same fields (+0xa0 state, +0xa1 next, +0xa8 tag) and dt in xmm1.
    static const codepins::Pin prologue{"splash update",SplashUpdateRva,{0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x83,0xec,0x30},
        {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x30}}}};
#ifndef MUTANT_TITLEFLOW_SPLASH_PIN
    if(auto why=codepins::differs(s,prologue);!why.empty())
        return why.find("not readable")!=std::string::npos?"the splash update prologue could not be read":"the splash update prologue differs";
#endif
    return {};
}

#ifdef _WIN32
namespace {
std::atomic<bool> installed{false};std::atomic<uint32_t> splashObservation{0};
mod::ImageBase imageBase={};
codepatch::Group splashGroup("skip logos");
void stubSplash(uint64_t self,float dt){
    const auto orig=reinterpret_cast<void(*)(uint64_t,float)>(imageBase+SplashUpdateRva);
    if(splashObservation.load()==0){
        uint8_t state=0xff,next=0xff,dialog=1;uint64_t tag=0,menu=0;
        state=*reinterpret_cast<volatile uint8_t*>(self+SplashState);next=*reinterpret_cast<volatile uint8_t*>(self+SplashNext);
        dialog=*reinterpret_cast<volatile uint8_t*>(imageBase+DialogFlagRva);tag=*reinterpret_cast<volatile uint64_t*>(self+SplashEndTag);
        menu=*reinterpret_cast<volatile uint64_t*>(imageBase+MenuSysGlobalRva);
        const uint32_t fields=uint32_t(state)<<8 | uint32_t(next)<<16 |
            uint32_t(dialog!=0)<<24 | uint32_t(tag!=0)<<25 | uint32_t(menu!=0)<<26;
        // The first update may already have advanced state 0 -> 1 (next stays 1); skipSplash accepts that pre-logo step too.
        // `tag`/`menu` stay the initialization guard: both page-on widgets must exist before the native finish is called.
        if(skipSplash(true,state,next,dialog!=0)&&tag&&menu){
            splashObservation.store(fields|3);   // guard a re-entrant splash update during the native transition
            reinterpret_cast<void(*)(uint64_t,uint64_t,uint8_t)>(imageBase+SetFocusRva)(tag,tag,0);
            reinterpret_cast<void(*)(uint64_t)>(imageBase+PageFinishedRva)(menu);
            splashObservation.store(fields|1);
            return;}
        splashObservation.store(fields|2);}
    orig(self,dt);
}
std::atomic<bool> gateInstalled{false};
uint64_t loadBackEntry=0;
codepatch::Group gateGroup("title load gate");
using LoadFn=uint8_t(*)(uint64_t,uint32_t,uint32_t);   // 0x2624a70 returns 1 when the game accepted the load, 0 otherwise
uint64_t continueBackEntry=0;std::string continueWhy;codepatch::Group continueGroup("title continue gate");
void runTitleContinue(uint64_t menu){
    if(continueBackEntry&&continueMayStart(double(mod::nowMs())))reinterpret_cast<void(*)(uint64_t)>(continueBackEntry)(menu);
}
uint8_t runTitleLoad(uint64_t app,uint32_t type,uint32_t index){
    // Keep the native return: the application's continue path (0x262c0c0) clears its waiting state on 0, so a refused
    // Continue/Load must report 0 rather than leave it waiting, and an accepted one must pass the game's own 1 back.
    if(!loadBackEntry||!checkLoad(type,index,double(mod::nowMs())).allow)return 0;
    return reinterpret_cast<LoadFn>(loadBackEntry)(app,type,index);
}
// Opt-in title menu Update observation: the one vtable slot is replaced by this stub, which records `this` and then calls
// the untouched original. The dispatcher has already dereferenced `this`, so the stub adds no new fault assumption; the
// New Game accept latch below reads only fixed fields of that live object (no game call, no other dereference).
std::atomic<bool> observeInstalled{false};
std::atomic<uint64_t> observeInstance{0},observeTicks{0},observeLastMs{0};
mod::ImageBase observeBase{};
const discovery::Sampler* observeSampler=nullptr;   // the fault-safe reader installTitleObservation was given
codepatch::Group observeGroup("title menu observation");
NewGameAccept observeAccept;
bool observeLockSeen=false;
void stubTitleMenuUpdate(uint64_t self,float dt){
    const uint64_t now=mod::nowMs();
    observeInstance.store(self,std::memory_order_relaxed);
    observeTicks.fetch_add(1,std::memory_order_relaxed);
    observeLastMs.store(now,std::memory_order_relaxed);
    NewGameStepInput in;
    in.armed=true;in.instance=self;in.nowMs=double(now);
    in.vtable=*reinterpret_cast<volatile uint64_t*>(self);
    in.titleVtable=observeBase+TitleMenuVtableRva;
    in.startType=int(*reinterpret_cast<volatile int8_t*>(self+TitleStartType));
    in.fadeTarget=*reinterpret_cast<volatile uint64_t*>(self+TitleFadeTarget);
    in.fadeOwner=*reinterpret_cast<volatile uint64_t*>(self+TitleFadeOwner);
    latchNewGameAccept(observeAccept,in);
    // The accept's input lock (0x300e240 -> 0x300e320, released by the flow end 0x300e270) is held only while the title
    // is still the frontend. Sample it in the same opt-in callback that latched the accept: a `titleflow status` request
    // that arrives after the flow end sees the world module, so its read is too late to catch the lock (that was the
    // observation cutoff). The latch keeps the evidence across the title->world transition.
    if(observeAccept.accepted&&observeSampler&&observeSampler->base==observeBase){
        uint64_t module=1;
        const bool moduleKnown=observeSampler->read(observeSampler->base+game::GameModule::Slot,&module,8);
        NewGameLockInput lock;
        lock.accepted=true;lock.moduleKnown=moduleKnown;lock.gameModuleNull=moduleKnown&&module==0;
        if(lock.gameModuleNull)lock.lockHeld=readTitleInputLock(*observeSampler,lock.lockKnown);
        latchNewGameLock(observeLockSeen,lock);
    }
    reinterpret_cast<void(*)(uint64_t,float)>(observeBase+TitleUpdateRva)(self,dt);
}
uint64_t observeStubAddress(){return reinterpret_cast<uint64_t>(&stubTitleMenuUpdate);}
void forgetTitleObservation(){
    observeInstance.store(0,std::memory_order_relaxed);
    observeTicks.store(0,std::memory_order_relaxed);
    observeLastMs.store(0,std::memory_order_relaxed);
    observeAccept=NewGameAccept{};
    observeLockSeen=false;
}
}
// The one-shot handler behind invokeNewGameNativeGuarded: only the armed thread, only a fault inside the game image,
// and only exception kinds that mean the call cannot continue. It restores the trampoline's frame and returns through
// mod_ng_call_fault, which returns 0 to the caller (the same effect as the partner's MSVC __try/__except around this
// one call). The game's own first-chance handler is registered earlier, so this later first-position handler runs first.
// The process-wide handler is inert when no call is armed.
namespace {
std::atomic<DWORD> ngGuardTid{0};
std::atomic<uint64_t> ngGuardImage{0},ngGuardImageEnd{0};
LONG CALLBACK ngGuardHandler(EXCEPTION_POINTERS* e){
    const DWORD tid=ngGuardTid.load(std::memory_order_acquire);
    if(!tid||GetCurrentThreadId()!=tid)return EXCEPTION_CONTINUE_SEARCH;
    if(!e||!e->ExceptionRecord||!e->ContextRecord)return EXCEPTION_CONTINUE_SEARCH;
    auto* r=e->ExceptionRecord;auto* c=e->ContextRecord;
    switch(r->ExceptionCode){
    case EXCEPTION_ACCESS_VIOLATION:case EXCEPTION_IN_PAGE_ERROR:case EXCEPTION_ILLEGAL_INSTRUCTION:
    case EXCEPTION_PRIV_INSTRUCTION:case EXCEPTION_INT_DIVIDE_BY_ZERO:case EXCEPTION_INT_OVERFLOW:break;
    default:return EXCEPTION_CONTINUE_SEARCH;
    }
    const mod::ImageBase image=mod::image::loaded(ngGuardImage.load(std::memory_order_acquire));const uint64_t end=ngGuardImageEnd.load(std::memory_order_acquire);
    if(!image||!end||c->Rip<image||c->Rip>=end)return EXCEPTION_CONTINUE_SEARCH;
    ngGuardTid.store(0,std::memory_order_release);
    c->Rip=reinterpret_cast<DWORD64>(mod_ng_call_fault);
    c->Rsp=mod_ng_frame;
    c->Rbp=mod_ng_frame;
    return EXCEPTION_CONTINUE_EXECUTION;
}
struct NgGuardRegistration{
    PVOID handle=nullptr;
    NgGuardRegistration(){handle=AddVectoredExceptionHandler(1,ngGuardHandler);}
    ~NgGuardRegistration(){if(handle)RemoveVectoredExceptionHandler(handle);}
};
bool ngGuardReady(){static NgGuardRegistration reg;return reg.handle!=nullptr;}
}
bool invokeNewGameNativeGuarded(const discovery::Sampler& s,uint64_t instance,uint8_t expectedDifficulty,std::string& why){
    why.clear();
    if(!s.base||!instance){why="no live title instance";return false;}
    if(auto d=newGamePinsDiffer(s);!d.empty()){why="the New Game pins differ: "+d;return false;}
    if(!newGameTitleReady(s)){why="the game is not on the title";return false;}
    if(!isNewGameTextSizePanel(ui::read(s,s.base,false,true))){why="the exact text-size panel is not focused";return false;}
    const auto ts=readNewGameTitleState(s,instance);
    if(!ts.readable||ts.instance!=instance){why="the live title instance is not readable";return false;}
    if(!newGamePreAcceptStartType(ts.startType)){why="the title is no longer in the pre-accept state";return false;}
    if(!ts.difficultyKnown||ts.difficulty>uint8_t(of::TitleDiffMost)||ts.difficulty!=expectedDifficulty){
        why="the live title difficulty byte does not match the coordinated difficulty";return false;}
    if(ts.cueArg==0||ts.fadeTarget==0||ts.fadeOwner==0||ts.fadeCallback==0){
        why="a pre-accept cue/fade pointer is null";return false;}
    if(!ts.lockKnown||ts.lockHeld){why="the title input lock is not known clear";return false;}
    if(!ngGuardReady()){why="the one-shot fault guard could not be installed";return false;}
    if(ngGuardTid.load(std::memory_order_acquire)!=0){why="another guarded native call is active";return false;}
    uint64_t end=0;for(const auto& sec:s.sections)if(sec.executable&&sec.address+sec.size>end)end=sec.address+sec.size;
    if(!end||end<=s.base.address()){why="the game image range is unknown";return false;}
    ngGuardImage.store(s.base.address(),std::memory_order_release);
    ngGuardImageEnd.store(end,std::memory_order_release);
    ngGuardTid.store(GetCurrentThreadId(),std::memory_order_release);
    const bool ok=mod_ng_guarded_call(reinterpret_cast<void(*)(uint64_t)>(s.base+NewGameStartRva),instance);
    ngGuardTid.store(0,std::memory_order_release);
    if(!ok){why="the direct native New Game start faulted; the one-shot guard returned to the caller";return false;}
    return true;
}
bool titleLoad(const discovery::Sampler& s,const Spec& sp){
    if(!verifyLoad(s).empty())return false;
    // Same guard as Application_sExportedContinueLastSave (0x2642a00): refuse while a game module runs, and pass the static
    // application object at image+0x7be6330 (verified constructed by a non-null vtable slot).
    uint64_t module=0,appVtable=0;
    if(!s.read(s.base+game::GameModule::Slot,&module,8)||module!=0)return false;
    if(!s.read(s.base+AppGlobalRva,&appVtable,8)||!appVtable)return false;
    Bypass guard;
    // 0 is the game's own refusal (for example a save it does not list); report it rather than claiming it loaded.
    return reinterpret_cast<LoadFn>(s.base+LoadRva)(s.base+AppGlobalRva,sp.type,sp.index)!=0;
}
std::string installTitleGate(discovery::Sampler& s){
    if(gateInstalled.load())return {};
    if(auto why=verifyLoad(s);!why.empty())return why;
    std::string why;
    if(!buildLoadDetour(gateGroup,codepatch::process(),codepatch::arena(),s.base,reinterpret_cast<uint64_t>(&runTitleLoad),loadBackEntry,why))return why;
    // Without it the load itself is still held, as before; only the screen goes black meanwhile.
    std::string how=codepins::check(s,continuePins());
    if(how.empty())buildContinueDetour(continueGroup,codepatch::process(),codepatch::arena(),s.base,reinterpret_cast<uint64_t>(&runTitleContinue),continueBackEntry,how);
    continueWhy=how;gateInstalled=true;
    return {};
}
void uninstallTitleGate(){
    if(!gateInstalled.load())return;
    gateInstalled=false;
    continueGroup.restore();gateGroup.restore();
}
bool titleGateInstalled(){return gateInstalled.load();}
std::string titleContinueWhy(){return continueWhy;}
std::string installTitleObservation(discovery::Sampler& s){
    if(observeInstalled.load())return {};
    if(auto why=titleMenuPinsDiffer(s);!why.empty())return why;
    if(auto why=newGamePinsDiffer(s);!why.empty())return "the New Game candidate pins differ: "+why;
    observeBase=s.base;
    observeSampler=&s;
    forgetTitleObservation();
    std::string why;
    const uint64_t at=s.base+TitleMenuVtableRva+TitleUpdateSlot*8;
    // expect: only the pinned slot is patched; a different slot is never touched. The stub forwards every call.
    if(!observeGroup.apply({codepatch::slot("title menu update observation",at,observeStubAddress(),s.base+TitleUpdateRva)},why)){
        observeSampler=nullptr;return why;}
    observeInstalled=true;
    return {};
}
void uninstallTitleObservation(){
    if(!observeInstalled.load())return;
    observeInstalled=false;
    observeGroup.restore();
    observeSampler=nullptr;
    forgetTitleObservation();
}
bool titleObservationArmed(){return observeInstalled.load();}
namespace {
void sampleTitleObservation(const discovery::Sampler& s,uint64_t nowMs,ObserveInput& in,ObserveStatus& out){
    out=ObserveStatus{};
    in=ObserveInput{};
    out.armed=observeInstalled.load(std::memory_order_relaxed);
    out.instance=observeInstance.load(std::memory_order_relaxed);
    out.ticks=observeTicks.load(std::memory_order_relaxed);
    if(!out.armed){out.why="observation_off";return;}
    in.armed=true;in.observed=out.ticks>0;in.instance=out.instance;
    in.lastMs=observeLastMs.load(std::memory_order_relaxed);in.nowMs=nowMs;
    // Pinned build: the Update prologue and its vtable slot (our stub while armed) and the New Game candidate pins.
    in.pinnedBuild=titleMenuPinsDiffer(s,observeStubAddress()).empty()&&newGamePinsDiffer(s).empty();
    // Title menu context: no game module (the title is a frontend screen) and the open page is the title flow's.
    uint64_t module=1;
    const bool moduleRead=s.read(s.base+game::GameModule::Slot,&module,8);
    in.gameModuleNull=moduleRead&&module==0;
    if(in.gameModuleNull){
        const auto u=ui::read(s,s.base,false,false);
        in.titlePage=isTitleUi(u,false,true);
    }
    // Current lifetime: only in the title context, the recorded pointer still carries the title menu vtable, and its
    // Update ran recently. Outside it the pointer may already be freed, so it is not dereferenced at all.
    uint64_t vtable=0;
    in.vtableMatches=in.gameModuleNull&&in.titlePage&&in.instance!=0&&s.read(in.instance,&vtable,8)&&vtable==s.base+TitleMenuVtableRva;
    const auto v=validateTitleObservation(in);
    out.valid=v.valid;out.why=v.why;out.ageMs=v.ageMs;
    // The native New Game accept/flow the same opt-in callback latched: the first start type 1 on the pinned title
    // instance, the input lock it took (latched by the callback while the title is up, so it survives the world start),
    // and the world module its flow end starts. A status read is still tried in the title window for `ng_lock` itself.
    out.accept=observeAccept.accepted;
    if(out.accept){
        out.acceptInstance=observeAccept.instance;
        out.acceptVtable=observeAccept.vtable;
        out.acceptStartType=observeAccept.startType;
        out.acceptFadeTarget=observeAccept.fadeTarget;
        out.acceptFadeOwner=observeAccept.fadeOwner;
        out.acceptAgeMs=double(nowMs)-observeAccept.atMs;
    }
    NewGameFlowInput fi;
    fi.accept=&observeAccept;fi.moduleKnown=moduleRead;fi.gameModuleNull=in.gameModuleNull;fi.nowMs=double(nowMs);
    if(out.accept&&in.gameModuleNull){   // the fade's input lock is held while the title is still the frontend
        fi.lockHeld=readTitleInputLock(s,fi.lockKnown);
        if(fi.lockHeld)observeLockSeen=true;
    }
    out.lockKnown=fi.lockKnown;out.lockHeld=fi.lockHeld;out.lockSeen=observeLockSeen;
    const auto fv=validateNewGameFlow(fi);
    out.acceptSameInstance=fv.sameInstance;out.world=fv.world;out.flowMs=fv.flowMs;
}
}
ObserveStatus titleObservation(const discovery::Sampler& s,uint64_t nowMs){
    ObserveInput in;ObserveStatus out;
    sampleTitleObservation(s,nowMs,in,out);
    return out;
}
NewGameDispatchInput buildLiveNewGameDispatchInput(const discovery::Sampler& s,const Coordinator& coord,
                                                   const ui::State& u,uint64_t nowMs,bool applyEnabled,
                                                   bool disposableOptIn,bool automaticInvocation,
                                                   uint64_t requestedNonce){
    NewGameDispatchInput in;
#ifdef COOP_RELEASE
    in.releaseBuild=true;
#else
    in.releaseBuild=false;
#endif
    in.titleFlowEnabled=coord.enabled();
    in.applyEnabled=applyEnabled;
    in.disposableOptIn=disposableOptIn;
    in.automaticInvocation=automaticInvocation;
    in.runtimeProofVerified=NewGameRuntimeProofVerified;
    in.titleReady=newGameTitleReady(s);
    in.textSizePanel=isNewGameTextSizePanel(u);
    in.coord=coord.newGameState(double(nowMs));
    in.requestedNonce=requestedNonce;
    ObserveStatus obs;
    sampleTitleObservation(s,nowMs,in.observe,obs);
    // Only an accept on the instance observed now blocks; a lockSeen left by an earlier title instance does not.
    in.acceptAlreadyLatched=newGameAcceptAlreadyLatched(obs);
    // Never dereference the recorded instance unless the observation already proved it live and current on the title.
    if(obs.valid&&obs.instance!=0)in.titleState=readNewGameTitleState(s,obs.instance);
    return in;
}
bool roomWake(const discovery::Sampler& s,uint32_t id){if(!verifyRoom(s).empty())return false;reinterpret_cast<void(*)(uint32_t)>(s.base+RoomWakeRva)(id);return true;}
std::string installSkipLogos(discovery::Sampler& s){
    if(installed.load())return {};
    if(auto why=verifySplash(s);!why.empty())return why;
    imageBase=s.base;
    const uint64_t at=s.base+SplashVtableRva+SplashSlot*8;
    std::string why;
    if(!splashGroup.apply({codepatch::slot("splash update",at,reinterpret_cast<uint64_t>(&stubSplash),s.base+SplashUpdateRva)},why))return why;
    installed=true;return {};
}
bool skipLogosInstalled(){return installed.load();}
std::string skipLogosReceipt(){
    const auto fields=splashObservation.load();
    if(!fields||(fields&0xff)==3)return {};
    std::ostringstream out;
    out<<"TITLE boot-logo skip result "<<((fields&0xff)==1?"skipped":"native")
       <<" state="<<((fields>>8)&0xff)<<" next="<<((fields>>16)&0xff)
       <<" dialog="<<((fields>>24)&1)<<" tag="<<((fields>>25)&1)<<" menu="<<((fields>>26)&1)<<'\n';
    return out.str();
}
#else
bool titleLoad(const discovery::Sampler&,const Spec&){return false;}
bool invokeNewGameNativeGuarded(const discovery::Sampler&,uint64_t,uint8_t,std::string& why){
    why="the one-shot guarded native New Game start requires the game";return false;}
std::string installTitleGate(discovery::Sampler&){return "the title load gate requires the game";}
void uninstallTitleGate(){}
bool titleGateInstalled(){return false;}
std::string titleContinueWhy(){return {};}
bool roomWake(const discovery::Sampler&,uint32_t){return false;}
std::string installSkipLogos(discovery::Sampler&){return "the splash skip requires the game";}
bool skipLogosInstalled(){return false;}
std::string skipLogosReceipt(){return {};}
std::string installTitleObservation(discovery::Sampler&){return "the title menu observation requires the game";}
void uninstallTitleObservation(){}
bool titleObservationArmed(){return false;}
ObserveStatus titleObservation(const discovery::Sampler&,uint64_t){ObserveStatus out;out.why="requires_game";return out;}
NewGameDispatchInput buildLiveNewGameDispatchInput(const discovery::Sampler& s,const Coordinator& coord,
                                                   const ui::State& u,uint64_t nowMs,bool applyEnabled,
                                                   bool disposableOptIn,bool automaticInvocation,
                                                   uint64_t requestedNonce){
    NewGameDispatchInput in;
#ifdef COOP_RELEASE
    in.releaseBuild=true;
#else
    in.releaseBuild=false;
#endif
    in.titleFlowEnabled=coord.enabled();
    in.applyEnabled=applyEnabled;
    in.disposableOptIn=disposableOptIn;
    in.automaticInvocation=automaticInvocation;
    in.runtimeProofVerified=NewGameRuntimeProofVerified;
    in.titleReady=newGameTitleReady(s);
    in.textSizePanel=isNewGameTextSizePanel(u);
    in.coord=coord.newGameState(double(nowMs));
    in.requestedNonce=requestedNonce;
    in.observe.pinnedBuild=titleMenuPinsDiffer(s).empty()&&newGamePinsDiffer(s).empty();
    in.observe.gameModuleNull=in.titleReady;
    in.observe.titlePage=isTitleUi(u,false,true);
    return in;
}
#endif
NewGameDispatchVerdict dispatchNewGameNative(NewGameLaunchAdapter& adapter,const discovery::Sampler& s,
                                             const Coordinator& coord,const ui::State& u,uint64_t nowMs,
                                             bool applyEnabled,bool disposableOptIn,bool automaticInvocation,
                                             uint64_t requestedNonce,const NewGameLaunchAdapter::Invoker& invoker){
    adapter.syncEpoch(coord.epochGeneration());
    const auto in=buildLiveNewGameDispatchInput(s,coord,u,nowMs,applyEnabled,disposableOptIn,automaticInvocation,requestedNonce);
    return adapter.dispatch(in,invoker);
}
NewGameDispatchVerdict dispatchNewGameLabOnce(NewGameLaunchAdapter& adapter,const discovery::Sampler& s,
                                              const Coordinator& coord,const ui::State& u,uint64_t nowMs,
                                              bool applyEnabled,bool disposableOptIn,uint64_t requestedNonce,
                                              const NewGameLaunchAdapter::Invoker& invoker){
    adapter.syncEpoch(coord.epochGeneration());
    auto in=buildLiveNewGameDispatchInput(s,coord,u,nowMs,applyEnabled,disposableOptIn,false,requestedNonce);
    in.explicitLabCall=true;
    return adapter.dispatch(in,invoker);
}
LoginStep loginStep(bool alone,uint8_t now,bool held) {
    if(alone){if(!now)return {};return {uint8_t(0),held?std::nullopt:std::optional<bool>(true)};}
#ifndef MUTANT_LOGIN_LEFT_OFF
    if(held)return {now?std::nullopt:std::optional<uint8_t>(uint8_t(1)),false};
#endif
    return {};
}
}
