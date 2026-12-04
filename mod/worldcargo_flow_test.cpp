// Two fake games through the real ledger store, without sockets. test_cases_group.py covers the DLL/HTTP path.
#include "caseledger.h"
#include "worldpost.h"
#include "../world/cases.h"
#include <algorithm>
#include <cstdio>
using namespace mod::caseledger;
namespace wc=mod::worldcargo;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"world cargo flow line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)
struct Game {
    std::string me;Core core;std::vector<mod::cargo::Record> records;std::set<std::string> claims;uint64_t clock=10000,serial=100;
    explicit Game(std::string name):me(std::move(name)){}
    bool stream(const wc::Guid& guid,uint32_t hash){
        if(wc::veto(true,claims,guid))return false;
        for(auto& r:records)if(r.origin==guid)return false;
        mod::cargo::Record r;r.slot=++serial;r.index=uint32_t(serial);r.origin=guid;r.hash=hash;r.state=1u<<8;r.position={1,0,0};r.life[0]=10;r.life[1]=20;records.push_back(r);return true;
    }
    void step(world::cases::Store& server){
        clock+=250;auto feed=parseFeed(server.read(me,0,1,0,0,3000,int64_t(clock/1000)).dump());claims=feed.worldSet;core.feed(feed,clock);
        Tick t;t.account=me;t.area=1;t.now=clock;t.world=1;t.menu=Menu::Closed;t.records=records;
        auto o=core.tick(t);
        for(auto& q:o.requests){auto reply=server.say(me,json::parse(body(q)),int64_t(clock/1000),[&](const auto&,const auto&,const auto&){return world::cases::Place{0,0,0,0,1,int64_t(clock/1000),true};});core.reply(q.tag,reply.status,reply.body.dump(),clock);}
        for(auto& a:o.actions){
            if(a.kind==Action::Create||a.kind==Action::AddToPorter){mod::cargo::Record r;r.slot=++serial;r.index=uint32_t(serial);r.hash=a.hash;r.state=uint32_t(a.kind==Action::Create?1:2)<<8|7;r.position=a.at;r.carrier=a.kind==Action::Create?0:mod::cargo::CarrierPlayer;records.push_back(r);}
            if(a.kind==Action::Delete)records.erase(std::remove_if(records.begin(),records.end(),[&](const auto& r){return r.index==a.index;}),records.end());
            if(a.kind==Action::Tag)for(auto& r:records)if(r.index==a.index)CHECK(wc::guid(a.id,r.origin));
        }
    }
    void take(uint32_t hash){for(auto& r:records)if(r.hash==hash){r.state=2u<<8;r.carrier=mod::cargo::CarrierPlayer;r.postConstruction=0;r.postSlot=0;r.position={100,100,20};return;}}
    void put(uint32_t hash){for(auto& r:records)if(r.hash==hash){r.state=1u<<8;r.carrier=0;r.position={1,0,0};return;}}
    // A world item sitting in a MULE post: the carrier is the post, not a porter.
    bool onPost(const wc::Guid& guid,uint32_t hash,uint32_t construction,uint8_t slot){
        if(wc::veto(true,claims,guid))return false;
        for(auto& r:records)if(r.origin==guid)return false;
        mod::cargo::Record r;r.slot=++serial;r.index=uint32_t(serial);r.origin=guid;r.hash=hash;r.state=2u<<8;
        r.carrier=mod::worldpost::CarrierMulePost;r.carrierId=0x123;r.postConstruction=construction;r.postSlot=slot;r.position={1,0,0};r.life[0]=10;r.life[1]=20;records.push_back(r);return true;
    }
    void takePost(uint32_t hash){for(auto& r:records)if(r.hash==hash){r.state=2u<<8;r.carrier=mod::cargo::CarrierPlayer;r.carrierId=0;r.postConstruction=0;r.postSlot=0;r.position={100,100,20};return;}}
    bool has(uint32_t hash)const{for(auto& r:records)if(r.hash==hash)return true;return false;}
};
int main(){
    world::cases::Store server;Game a("ann"),b("bob");wc::Guid g{},untouched{};CHECK(wc::guid("w00112233445566778899aabbccddeeff",g));CHECK(wc::guid("wffeeddccbbaa99887766554433221100",untouched));
    auto run=[&](unsigned n){for(unsigned i=0;i<n;++i){a.step(server);b.step(server);}};
    CHECK(a.stream(g,123)&&b.stream(g,123));CHECK(a.stream(untouched,456)&&b.stream(untouched,456));run(4);CHECK(server.size()==0);
    a.take(123);run(4);const auto id=wc::id(g);CHECK(server.find(id)&&server.find(id)->holder=="ann"&&a.has(123)&&!b.has(123));
    CHECK(!b.stream(g,123)&&!b.has(123));
    // A cache reload before any feed; an old save's record also gets removed by reconciliation.
    auto saved=wc::encode("world",b.claims);b.claims.clear();CHECK(wc::decode(saved,"world",b.claims));CHECK(!b.stream(g,123));
    b.claims.clear();CHECK(b.stream(g,123));run(3);CHECK(!b.has(123));
    a.put(123);run(12);CHECK(b.has(123));bool tagged=false;for(auto& r:b.records)if(r.hash==123)tagged=r.origin==g;CHECK(tagged&&!b.stream(g,123));
    b.take(123);run(6);CHECK(server.find(id)&&server.find(id)->holder=="bob"&&!a.has(123)&&b.has(123));
    for(auto& r:b.records)if(r.hash==123)b.core.delivered(r.slot);
    b.records.erase(std::remove_if(b.records.begin(),b.records.end(),[](const auto& r){return r.hash==123;}),b.records.end());run(4);
    CHECK(server.find(id)&&server.find(id)->where=="delivered"&&server.retiredSize()==1);
    server.maintain(1000,0,{});world::cases::Store back;back.load(server.save());CHECK(back.retiredSize()==1);CHECK(!a.stream(g,123)&&!b.stream(g,123));CHECK(a.has(456)&&b.has(456));
    // A map item sitting in a MULE post is untouched (both games keep it); taking it from the post claims it like any
    // world item, and the other game's copy goes. The post itself is a holder, not the item's identity.
    wc::Guid post{};CHECK(wc::guid("wabcdefabcdefabcdefabcdefabcdefab",post));
    CHECK(a.onPost(post,789,4242,mod::worldpost::SlotPublic)&&b.onPost(post,789,4242,mod::worldpost::SlotPublic));
    run(4);CHECK(server.find(wc::id(post))==nullptr&&a.has(789)&&b.has(789));
    a.takePost(789);run(4);
    CHECK(server.find(wc::id(post))&&server.find(wc::id(post))->holder=="ann"&&!b.has(789));
    if(failures)return 1;
    std::puts("world cargo two-game flow passed");return 0;
}
