// The newer event types through the real core, both ways: what one copy tells is what the other reads. The codecs'
// own tests hand encode's result straight to decode; the wire between them holds a position to +-100 km in
// centimetres, numbers each event in its id and refuses integers of 2^53 and over.
#include "signals.h"
#include "../core/core.h"
#include <cstdio>
#include <deque>
static int failures=0;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);++failures;}}while(0)
namespace {
struct End final:ds::StateProvider,ds::Transport {
    std::deque<ds::Bytes>* out=nullptr;
    bool readLocal(ds::State& s) override {s=ds::State{};s.position={1,0,1};return true;}
    bool isInCutsceneOrLoading() const override {return false;}
    void applyRemote(const ds::Render&) override {}
    void send(const ds::Bytes& b) override {out->push_back(b);}
};
}
int main(){
    using namespace mod;
    std::deque<ds::Bytes> aToB,bToA;End ea,eb;ea.out=&aToB;eb.out=&bToA;
    ds::Config ca;ca.role=ds::Role::Host;ca.session=9;ca.nonce=0xfedcba9876543210ull;ds::Config cb=ca;cb.role=ds::Role::Client;cb.nonce=22;
    ds::Core a(ca,ea,ea),b(cb,eb,eb);uint64_t now=0;std::vector<ds::CargoEvent> got;
    auto pump=[&](std::deque<ds::Bytes>& q,ds::Core& to){while(!q.empty()){auto p=q.front();q.pop_front();to.receive(p.data(),p.size(),now);}};
    auto run=[&](uint64_t until){for(;now<until;now+=10){a.tick(now);b.tick(now);pump(aToB,b);pump(bToA,a);for(auto& e:b.takeCargo())got.push_back(e);a.takeCargo();}};
    run(3000);CHECK(a.connected()&&b.connected());
    auto through=[&](ds::CargoEvent e)->std::optional<ds::CargoEvent>{got.clear();a.queueCargo(e);run(now+1500);
        if(got.size()!=1)return std::nullopt;return got[0];};
    // Shout and scan, and the vitals at their extremes.
    for(auto k:{signals::Kind::Shout,signals::Kind::Scan}){auto e=through(signals::encodeEvent(k,0xffffffffu));CHECK(e);auto d=e?signals::decodeEvent(*e):std::nullopt;CHECK(d&&*d==k);}
    for(signals::Vitals v:{signals::Vitals{0,0,false,false},signals::Vitals{100,100,true,true},signals::Vitals{signals::Unknown,37,true,false}}){
        auto e=through(signals::encodeVitals(v,0xffffffffu));CHECK(e);auto d=e?signals::decodeVitals(*e):std::nullopt;CHECK(d&&*d==v);
    }
    if(!failures)std::puts("wire round trips passed");
    return failures?1:0;
}
