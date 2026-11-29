// Unit tests for TEST-ONLY fast-timers mode on the server (world/fast_timers.h, --test-fast-timers).
// Verifies default mode leaves all timers unchanged, fast mode shrinks every server timer safely,
// and COOP_RELEASE refuses/ignores fast mode.
#include "fast_timers.h"
#include "../core/broadcast_client.h"
#include "identity.h"
#include "link.h"
#include "relay.h"
#include "world.h"
#include <cassert>
#include <iostream>
#include <string>
#include <vector>

#ifndef COOP_RELEASE
namespace {
int64_t waitMs(const world::Reply& r){
    assert(r.status==200);
    auto j=json::parse(r.body);
    assert(j.has("wait_ms")&&j.get("wait_ms").isInt());
    return j.get("wait_ms").integer();
}
void checkAllWorldEndpoints(world::World& w,const std::string& token,const std::string& ownerAccount,const world::Timers& expect,int64_t now){
    assert(waitMs(w.built(token,"",now))==expect.builtWaitMs);
    assert(waitMs(w.signs(token,"",now))==expect.signsWaitMs);
    assert(waitMs(w.eventRead(token,"",now))==expect.eventWaitMs);
    assert(waitMs(w.cargoRead(token,"",now))==expect.cargoWaitMs);
    assert(waitMs(w.vehicleRead(token,"",now))==expect.vehicleWaitMs);
    assert(waitMs(w.footpathRead(token,"",now))==expect.footpathWaitMs);
    assert(waitMs(w.togetherRead(token,"","",now))==expect.togetherWaitMs);
    assert(waitMs(w.pinsRead(token,now))==expect.pinsWaitMs);
    assert(waitMs(w.boardCall(token,"GET","",now))==expect.boardWaitMs);
    assert(waitMs(w.chatRead(token,"",now))==expect.chatWaitMinMs);
    assert(waitMs(w.mapRead(token,now))==expect.mapWaitMinMs);
    assert(waitMs(w.worldIds(token,now))==expect.worldIdsWaitMs);
    assert(waitMs(w.handoverRead(token,"1",now))==expect.handoverWaitIdleMs);
    assert(waitMs(w.playerColours(token,now))==expect.coloursWaitMs);
    assert(waitMs(w.dashboardRead("",ownerAccount,now,json::Value::object()))==expect.dashboardWaitMs);
}
}
#endif

int main(){
    const auto& n=world::normalTimers();
    const auto& f=world::fastTimers();

    // Default-off gate (killed by MUTANT_WORLD_FAST_TIMERS_DEFAULT_ON).
    assert(!world::defaultFastTimers());

#ifdef COOP_RELEASE
    // In release builds, fastTimers() and setFastTimers(true) must stay identical to normalTimers().
    assert(f.builtWaitMs==n.builtWaitMs&&f.chatWaitMinMs==n.chatWaitMinMs&&f.boardWaitMs==n.boardWaitMs&&f.relayTimeoutMs==n.relayTimeoutMs);
    world::World rw;
    rw.setFastTimers(true);
    assert(!rw.fastTimers());
    assert(rw.timers().builtWaitMs==n.builtWaitMs);
    world::RelayConfig rrc;
    world::applyFastTimers(rrc);
    assert(!rrc.fastTimers&&rrc.timeoutMs==n.relayTimeoutMs&&rrc.intervalMs==n.relayIntervalMs&&rrc.flushMs==n.relayFlushMs&&rrc.fightSilentMs==n.relayFightSilentMs);
    std::cout<<"world fast-timers release gate passed\n";
    return 0;
#else
    // Every single fast timer must be strictly smaller than normal and safe (> 0, within bounds).
    auto strictlyFaster=[](int64_t fast,int64_t normal){assert(fast>0&&fast<normal);};
    strictlyFaster(f.chatWaitMinMs,n.chatWaitMinMs);
    strictlyFaster(f.chatWaitMaxMs,n.chatWaitMaxMs);
    assert(f.chatWaitMinMs<=f.chatWaitMaxMs);
    strictlyFaster(f.chatWindowSeconds,n.chatWindowSeconds);
    strictlyFaster(f.mapWaitMinMs,n.mapWaitMinMs);
    strictlyFaster(f.mapWaitMaxMs,n.mapWaitMaxMs);
    assert(f.mapWaitMinMs<=f.mapWaitMaxMs);
    strictlyFaster(f.worldIdsWaitMs,n.worldIdsWaitMs);
    strictlyFaster(f.builtWaitMs,n.builtWaitMs);
    strictlyFaster(f.signsWaitMs,n.signsWaitMs);
    strictlyFaster(f.eventWaitMs,n.eventWaitMs);
    strictlyFaster(f.footpathWaitMs,n.footpathWaitMs);
    strictlyFaster(f.vehicleWaitMs,n.vehicleWaitMs);
    strictlyFaster(f.cargoWaitMs,n.cargoWaitMs);
    strictlyFaster(f.togetherWaitMs,n.togetherWaitMs);
    strictlyFaster(f.pinsWaitMs,n.pinsWaitMs);
    strictlyFaster(f.boardWaitMs,n.boardWaitMs);
    strictlyFaster(f.boardPutCooldownSeconds,n.boardPutCooldownSeconds);
    strictlyFaster(f.handoverWaitLiveMs,n.handoverWaitLiveMs);
    strictlyFaster(f.handoverWaitIdleMs,n.handoverWaitIdleMs);
    assert(f.handoverWaitLiveMs<=f.handoverWaitIdleMs);
    strictlyFaster(f.coloursWaitMs,n.coloursWaitMs);
    strictlyFaster(f.dashboardWaitMs,n.dashboardWaitMs);
    strictlyFaster(f.travelCooldownCapSeconds,n.travelCooldownCapSeconds);
    strictlyFaster(f.relayTimeoutMs,n.relayTimeoutMs);
    assert(f.relayTimeoutMs>=1000);
    strictlyFaster(f.relayIntervalMs,n.relayIntervalMs);
    strictlyFaster(f.relayFlushMs,n.relayFlushMs);
    strictlyFaster(f.relayFightSilentMs,n.relayFightSilentMs);
    assert(f.relayFightSilentMs>=1000);
    // Ratios: a silence or timeout is at least 2.5x the other side's keep-alive, which may be in normal mode (the
    // owner's fight keep-alive, core FightKeepMs, is not a fast timer at all).
    assert(f.relayFightSilentMs*2>=ds::broadcast::FightKeepMs*5);
    assert(f.relayTimeoutMs>=4*ds::broadcast::ClientConfig{}.helloMs);
    strictlyFaster(int64_t(f.relayTickMs),int64_t(n.relayTickMs));
    strictlyFaster(int64_t(f.relaySpottedMs),int64_t(n.relaySpottedMs));
    strictlyFaster(f.relayFetchEveryMs,n.relayFetchEveryMs);
    strictlyFaster(int64_t(f.relayFightOfferEveryMs),int64_t(n.relayFightOfferEveryMs));
    strictlyFaster(int64_t(f.relaySteerEveryMs),int64_t(n.relaySteerEveryMs));
    strictlyFaster(int64_t(f.relayActEveryMs),int64_t(n.relayActEveryMs));
    strictlyFaster(int64_t(f.relaySignalEveryMs),int64_t(n.relaySignalEveryMs));
    strictlyFaster(int64_t(f.relayMarkEveryMs),int64_t(n.relayMarkEveryMs));
    strictlyFaster(int64_t(f.relayRaceEveryMs),int64_t(n.relayRaceEveryMs));
    strictlyFaster(f.linkHelloMs,n.linkHelloMs);
    strictlyFaster(f.linkListsMs,n.linkListsMs);
    strictlyFaster(f.linkSilentMs,n.linkSilentMs);
    assert(f.linkSilentMs>=4*n.linkHelloMs&&f.linkSilentMs>=4*f.linkHelloMs);
    strictlyFaster(f.linkReportMs,n.linkReportMs);
    strictlyFaster(f.linkEverySeconds,n.linkEverySeconds);
    strictlyFaster(f.linkFullEverySeconds,n.linkFullEverySeconds);
    strictlyFaster(f.idleExitPollSeconds,n.idleExitPollSeconds);

    // World default mode vs fast mode across all HTTP endpoints, board PUT cooldown, chat rate window, travel cooldown, and live handover.
    world::World w;
    assert(!w.fastTimers());
    auto pol=world::presetPolicy("public");
    pol.dashboard="owner";
    pol.travel="everyone";
    pol.board="on";
    pol.chat="on";
    w.setPolicy(pol);
    auto k1=world::identity::makeKeys(),k2=world::identity::makeKeys();
    const std::string ownerAccount=world::identity::account(k1.pub);
    const std::string bobAccount=world::identity::account(k2.pub);
    const uint64_t id1=world::identity::relayId(k1.pub),id2=world::identity::relayId(k2.pub);
    const std::string sid1=std::to_string(id1),sid2=std::to_string(id2);
    w.setOwner(ownerAccount);
    const int64_t t0=10000;
    auto tok1=w.apiNoticeToken(ownerAccount,t0,"",id1).get("token").string();
    auto tok2=w.apiNoticeToken(bobAccount,t0,"",id2).get("token").string();
    world::Spot s1;s1.x=0;s1.y=0;s1.z=0;s1.at=t0;s1.area=1;s1.name="Alice";
    world::Spot s2;s2.x=10;s2.y=0;s2.z=0;s2.at=t0;s2.area=1;s2.name="Bob";
    w.noteSpot(id1,s1);w.noteSpot(id2,s2);

    // Normal mode: every endpoint returns normal wait_ms.
    checkAllWorldEndpoints(w,tok1,ownerAccount,n,t0);

    // Board PUT cooldown in normal mode is 10 s (refused at +2 s, accepted at +10 s).
    const std::string orderA=R"({"orders":[{"id":"1","number":1,"destination":"Capital","cargo":1,"weight":"10","premium":false,"grade":"S"}]})";
    const std::string orderB=R"({"orders":[{"id":"2","number":2,"destination":"Capital","cargo":1,"weight":"10","premium":false,"grade":"S"}]})";
    assert(w.boardCall(tok1,"POST",orderA,t0).status==200);
    assert(w.boardCall(tok1,"POST",orderB,t0+2).status==429);

    // Chat rate window in normal mode is 10 s (5 messages in window -> 6th refused at +2 s).
    for(int i=0;i<5;++i)assert(w.chatSay(tok1,R"({"text":"hi"})",t0).status==200);
    assert(w.chatSay(tok1,R"({"text":"six"})",t0+2).status==429);

    // Travel cooldown in normal mode is policy default (60 s -> refused at +2 s).
    const std::string travelTarget=std::string(R"({"play":true,"vehicle":false,"cases":0,"target":")")+sid2+R"("})";
    assert(w.travelCall(tok2,"POST",R"({"play":true,"vehicle":false,"cases":0})",t0).status==200);
    assert(w.travelCall(tok1,"POST",travelTarget,t0).status==200);
    assert(w.travelCall(tok1,"POST",travelTarget,t0+2).status==429);

    // Live handover wait_ms in normal mode.
    auto offerRes=w.handoverSay(tok1,std::string(R"({"op":"offer","me":")")+sid1+R"(","to":")"+sid2+R"(","ref":"r1","hash":1,"x":0,"y":0,"z":0})",t0);
    assert(offerRes.status==200);
    assert(waitMs(w.handoverRead(tok1,sid1,t0))==n.handoverWaitLiveMs);

    // Enable fast timers on World.
    w.setFastTimers(true);
    assert(w.fastTimers());
    // Withdraw offer first to test idle handover wait_ms, then re-offer to test live handover wait_ms.
    auto offerId=json::parse(offerRes.body).get("id").string();
    assert(w.handoverSay(tok1,std::string(R"({"op":"withdraw","me":")")+sid1+R"(","id":")"+offerId+R"("})",t0).status==200);
    checkAllWorldEndpoints(w,tok1,ownerAccount,f,t0+20);
    auto offerRes2=w.handoverSay(tok1,std::string(R"({"op":"offer","me":")")+sid1+R"(","to":")"+sid2+R"(","ref":"r2","hash":2,"x":0,"y":0,"z":0})",t0+20);
    assert(offerRes2.status==200);
    assert(waitMs(w.handoverRead(tok1,sid1,t0+20))==f.handoverWaitLiveMs);

    // Board PUT cooldown in fast mode is 1 s (accepted at +1 s).
    const int64_t t1=t0+100;
    assert(w.boardCall(tok1,"POST",orderA,t1).status==200);
    assert(w.boardCall(tok1,"POST",orderB,t1+1).status==200);

    // Chat rate window in fast mode is 1 s (6th accepted at +1 s).
    for(int i=0;i<5;++i)assert(w.chatSay(tok1,R"({"text":"fast"})",t1).status==200);
    assert(w.chatSay(tok1,R"({"text":"six"})",t1+1).status==200);

    // Travel cooldown in fast mode is capped at 1 s.
    s1.at=t1;s2.at=t1;w.noteSpot(id1,s1);w.noteSpot(id2,s2);
    assert(w.travelCall(tok2,"POST",R"({"play":true,"vehicle":false,"cases":0})",t1).status==200);
    assert(w.travelCall(tok1,"POST",travelTarget,t1).status==200);
    s1.at=t1+1;s2.at=t1+1;w.noteSpot(id1,s1);w.noteSpot(id2,s2);
    assert(w.travelCall(tok2,"POST",R"({"play":true,"vehicle":false,"cases":0})",t1+1).status==200);
    assert(w.travelCall(tok1,"POST",travelTarget,t1+1).status==200);

    // RelayConfig defaults and applyFastTimers (plus CLI override preservation).
    world::RelayConfig rcDefault;
    assert(!rcDefault.fastTimers);
    assert(rcDefault.timeoutMs==n.relayTimeoutMs);
    assert(rcDefault.intervalMs==n.relayIntervalMs);
    assert(rcDefault.flushMs==n.relayFlushMs);
    assert(rcDefault.fightSilentMs==n.relayFightSilentMs);

    world::RelayConfig rcFast=rcDefault;
    world::applyFastTimers(rcFast);
    assert(rcFast.fastTimers);
    assert(rcFast.timeoutMs==f.relayTimeoutMs);
    assert(rcFast.intervalMs==f.relayIntervalMs);
    assert(rcFast.flushMs==f.relayFlushMs);
    assert(rcFast.fightSilentMs==f.relayFightSilentMs);

    world::RelayConfig rcOverride=rcDefault;
    rcOverride.timeoutMs=7000;rcOverride.intervalMs=120;rcOverride.flushMs=15;
    world::applyFastTimers(rcOverride,true,true,true);
    assert(rcOverride.fastTimers);
    assert(rcOverride.timeoutMs==7000&&rcOverride.intervalMs==120&&rcOverride.flushMs==15&&rcOverride.fightSilentMs==f.relayFightSilentMs);

    // Relay runtime check: bug mark gate (2000 ms normal vs 200 ms fast) and signal gate (500 ms normal vs 100 ms fast).
    auto runRelayGate=[](bool fast){
        world::RelayConfig c;
        c.token="secret";
        if(fast)world::applyFastTimers(c);
        world::Relay r(c,[](const world::RelayAddress&,const uint8_t*,size_t){});
        world::RelayAddress addr{0x7f000001,40001};
        ds::broadcast::Hello h;
        h.base.id=1;h.base.sequence=1;h.base.token="secret";h.base.area=1;h.base.havePosition=true;h.base.position={0,0,0};h.base.nickname="A";
        auto hb=ds::broadcast::encode(h);
        r.receive(addr,hb.data(),hb.size(),1000);
        ds::broadcast::Mark m;m.player=1;m.mark=1;
        auto mb=ds::broadcast::encodeMark(m);
        r.receive(addr,mb.data(),mb.size(),1000);
        m.mark=2;mb=ds::broadcast::encodeMark(m);
        r.receive(addr,mb.data(),mb.size(),1250); // +250 ms: refused in normal (2000 ms), accepted in fast (200 ms)
        ds::broadcast::Signal sig;sig.player=1;sig.kind=ds::broadcast::SignalKind::Ping;sig.serial=1;sig.place={0,0,0};
        auto sb=ds::broadcast::encodeSignal(sig);
        r.receive(addr,sb.data(),sb.size(),2000);
        sig.serial=2;sb=ds::broadcast::encodeSignal(sig);
        r.receive(addr,sb.data(),sb.size(),2150); // +150 ms: refused in normal (500 ms), accepted in fast (100 ms)
        return r.stats();
    };
    auto normalStats=runRelayGate(false);
    assert(normalStats.marks==1&&normalStats.marksRefused==1);
    assert(normalStats.signals==1&&normalStats.signalsRefused==1);
    auto fastStats=runRelayGate(true);
    assert(fastStats.marks==2&&fastStats.marksRefused==0);
    assert(fastStats.signals==2&&fastStats.signalsRefused==0);

    // LinkConfig & Puller full-resync cadence (600 s normal vs 10 s fast).
    auto runLinkResync=[](bool fast){
        world::World lw;lw.setServerId("local1");
        world::LinkConfig lc;lc.name="peer";lc.key="12345678";lc.fastTimers=fast;
        std::vector<std::string> haves;
        world::Puller p(lw,lc,[&](const std::string& req,std::string& resp){
            auto q=json::parse(req);
            haves.push_back(q.get("have").string());
            json::Value out=json::Value::object();
            out.set("format",1);out.set("kind","coop-world-objects");out.set("server","remote1");out.set("version","e-1");
            if(!q.get("have").string().empty()){out.set("same",true);}
            else{out.set("objects",json::Value::array());out.set("more",false);out.set("next","");}
            resp=out.dump();return true;
        });
        assert(p.poll(1000)==world::Puller::Result::Synced);
        auto second=p.poll(1015); // +15 s: incremental (Same) in normal (600 s), full (Synced) in fast (10 s)
        return std::pair{second,haves};
    };
    auto [linkNormalRes,linkNormalHaves]=runLinkResync(false);
    assert(linkNormalRes==world::Puller::Result::Same&&linkNormalHaves.size()==2&&linkNormalHaves[1]=="e-1");
    auto [linkFastRes,linkFastHaves]=runLinkResync(true);
    assert(linkFastRes==world::Puller::Result::Synced&&linkFastHaves.size()==2&&linkFastHaves[1].empty());

    std::cout<<"world fast-timers tests passed\n";
    return 0;
#endif
}
