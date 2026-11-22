// Reuse only the in-memory network fixture; this entry point runs the job relay tests, not the broadcast suite.
#define main originalBroadcastMain
#include <broadcast_test.cpp>
#undef main
static size_t jobGot(const Sim::Peer& p){size_t n=0;for(const auto& bytes:p.got){bc::Message m;if(bc::parse(bytes.data(),bytes.size(),m)==bc::Error::None&&m.type==bc::Type::Signalled&&uint8_t(m.signal.kind)>=113&&uint8_t(m.signal.kind)<=115)++n;}return n;}
int main(){
    Sim s;auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});auto& c=s.add(3,"Cy",{20,0,0},buildOf(1),ds::GameBuild,bc::Show::Nobody);
    auto& far=s.add(4,"Di",{1000,0,0});auto& other=s.add(5,"Eve",{30,0,0},buildOf(2));
    auto& pairs=s.addPairs(6,"Flo",{40,0,0});s.run(1000);s.clear();
    constexpr uint32_t digest=123,team=456;
    auto send=[&](Sim::Peer& p,bc::SignalKind kind,uint64_t target,std::array<double,3> at){s.raw(p.address,signalRaw(p.id,kind,digest,target,at));};
    send(a,bc::SignalKind::JobJoin,bc::jobTarget(team,1,2,0),{0,0,0});
    CHECK(jobGot(b)==1&&jobGot(c)==0&&jobGot(far)==0&&jobGot(other)==0&&jobGot(pairs)==0);
    send(far,bc::SignalKind::JobJoin,bc::jobTarget(team,1,2,0),{1000,0,0});
    s.step(250);send(a,bc::SignalKind::JobEvent,bc::jobTarget(team,2,0,1),{0,0,0});
    CHECK(jobGot(b)==2&&jobGot(c)==0&&jobGot(far)==1&&jobGot(other)==0);
    // Four per second has a separate budget from ordinary pings. Duplicated/too-fast events are refused.
    send(a,bc::SignalKind::JobEvent,bc::jobTarget(team,2,0,2),{0,0,0});CHECK(jobGot(b)==2);
    s.step(250);send(a,bc::SignalKind::JobEvent,bc::jobTarget(team,2,0,2),{400,0,0});CHECK(jobGot(b)==2);
    send(a,bc::SignalKind::JobEvent,bc::jobTarget(team,2,0,2),{0,0,0});CHECK(jobGot(b)==3);
    s.step(250);send(far,bc::SignalKind::JobLeave,bc::jobTarget(team,1,0,0),{1000,0,0});
    const auto gone=jobGot(far);s.step(250);send(a,bc::SignalKind::JobEvent,bc::jobTarget(team,2,0,3),{0,0,0});CHECK(jobGot(far)==gone);
    auto refused=s.relay->stats().spoofed;auto raw=signalRaw(1,bc::SignalKind::JobJoin,digest,bc::jobTarget(team,1,2,0),{0,0,0});s.raw(b.address,raw);CHECK(s.relay->stats().spoofed==refused+1);
    if(!failures)std::puts("job relay: near visibility, distant convoy, builds, spoofing, reach, leave and rates passed");
    return failures?1:0;
}
