#pragma once
// Shot sync's state (shotsync.h, shotrules.h), Runtime::shotsState: read only by mod_runtime_shots.cpp. Game thread.
#include "runtime.h"
#include "shothit.h"
#include "shotrules.h"
#include "shotsync.h"
#include "throwrules.h"
#include "throwprops.h"
#include "throwsend.h"
#include "warshell.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::ShotsState {
    bool tried=false,on=false;std::string why;
    uint32_t nextId=0;
    mod::shotrules::RateCap sendCap{mod::shotrules::SenderCap};mod::shotrules::PullGroup pull;
    std::vector<mod::shotrules::Shot> out;   // captured, not yet sent (at most OutMax)
    struct Source {mod::shotrules::Dedupe dedupe;mod::shotrules::RateCap cap{mod::shotrules::SourceCap};};
    std::map<uint64_t,Source> sources;mod::shotrules::Pending pending;
    uint64_t sent=0,heard=0,replayed=0,refused=0,badPayload=0,rateDropped=0,dupes=0;uint64_t notedAt=0;
    // The D4 live readouts (bounded to the first eight of each): a captured shot as sent, and a replay with the drawn body
    // root, the body yaw and the origin it was actually made at, so an offline reader can align the tracer from process state.
    uint64_t capNoted=0,replayNoted=0;
    std::map<std::string,uint64_t> refusals;
    // Thrown items ride the same channel (throwrules.h, payload magic "TH"): tickShots hands them to the channel, tickThrows sends and ages them.
    mod::throwrules::Channel throws;mod::throwrules::Sent lastSent=mod::throwrules::Sent::None;uint64_t throwsNotedAt=0,throwsNotedHeard=0;
    // Receiver-only visual props for exact throw descriptors (throwprops.h; opt-in config throw_props_apply, off by default).
    std::unique_ptr<mod::throwprops::Manager> throwProps;bool throwPropsFailed=false;uint64_t throwPropsPorter=0,throwPropsNotedAt=0;
    // War shells (warshell.h): the opt-in observation detour on the launcher fire, and the flight of the shells this game started.
    // tickWarShells drains the detour's fires, decides whose launcher it is, tracks the shell and queues samples into `throws`; the
    // samples then go out in tickThrows with the throws. A game that is not the authority stops sending; the freeze
    // (war_shells_freeze) also holds its own launcher once it hears that launcher's shells from the authority's game.
    bool warTried=false,warOn=false;std::string warWhy;
    mod::warshell::Tracker warTracker;uint64_t warWorld=0;int warArea=-1;
    std::map<uint64_t,std::pair<uint64_t,uint64_t>> warAuthorities;   // launcher actor -> (authority player, last fire ms)
    uint64_t warFires=0,warSent=0,warSamples=0,warEnded=0,warNotAuthority=0,warNoAuthority=0,warTooFar=0,warFull=0,warQueueFull=0,warNotedAt=0,warImpacts=0;
    // Drawing the other players' war shells (war_shells_draw): the shell resource each launcher tag uses, learned from this game's
    // own fires; the game's effect call (pinned once); what was put on the carriers. warTest: the lab's test shell (`warshelltest`),
    // received from a test source as if another player's.
    mod::warshell::Launchers warLaunchers;
    bool warEffectTried=false;std::function<uint64_t(uint64_t,uint64_t)> warEffect;std::string warEffectWhy;
    uint64_t warLooks=0,warLooksExact=0,warLookMissing=0,warEffects=0,warLookNoted=0;
    // The freeze (warshell.h "The freeze"): the launcher tags whose shells another player's game sends (from the received throws),
    // the tags held now (published to the detour each tick), the fires held, and the fires this game made of a launcher another
    // player's game was sending at the time (a shell shown twice: what the freeze removes).
    mod::warshell::Heard warHeard;std::vector<uint16_t> warHeldNow;
    uint64_t warHeld=0,warDoubled=0,warHoldNoted=0;
    struct WarTest {bool on=false;uint64_t start=0,durMs=3000;double from[3]={},to[3]={};uint16_t id=0,seq=0;uint64_t lastMs=0;} warTest;
    static constexpr uint64_t WarTestSource=0x7e57;
    // Player throwables (throwsend.h): the opt-in observation detour on the native DSThrowable ejector, and the flight of
    // the throws this game's own Sam started. tickThrowsSend drains the ejects, decides whose throw it is, tracks the
    // entity and queues samples into `throws`; the samples then go out in tickThrows with the other throws.
    bool throwTried=false,throwOn=false;std::string throwWhy;
    mod::throwsend::Tracker throwTracker;uint64_t throwWorld=0;
    uint64_t throwEjects=0,throwSent=0,throwSamples=0,throwEnded=0,throwNotOurs=0,throwNoSam=0,throwNoKind=0,throwUnsupported=0,throwTooFar=0,throwFull=0,throwQueueFull=0,throwRefused=0,throwNotedAt=0;
    // The aim at other players' bodies (shotaim.h): the camera frame last seen and the shot clock when it moved on, the lines logged.
    uint64_t aimFrame=0;double aimFrameAt=-1;uint64_t aimNoCamera=0;int aimState=0;uint64_t bloodTaken=0,bloodSkipped=0;   // hostile_round_blood: setter calls made, losses skipped (not a gauge, or at the floor)
       // aimState: 0 off, 1 on without a camera read, 2 on with one
    // Rounds others turned onto him, judged here (shothit.h): where he was, what hits still cost him, who hit him last and from where, and when his own were at somebody.
    mod::shothit::Trail trail;mod::hostiledmg::Budget hitBudget;float owed=0;uint64_t hitBy=0,hitAt=0,outBy=0,backAt=0,claimsNoted=0,notedOf=0;double atClock=0,hurtClock=0,looks=0;float hurtTurn=0,hurtPart=0;std::array<double,3> hitFrom{};std::array<uint64_t,9> judged{};
    static constexpr size_t OutMax=64,SourcesKept=64,ReplaysPerTick=8,WarAuthoritiesMax=16;
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
