// The real broadcast clients and relay in memory, with independent player clocks.
// A porter's gathered gesture controls reach both nearby players whole, once;
// a player inside presence range but outside animation range gets no gesture.
#include "gestures.h"
#include "controls.h"
#include "../core/broadcast_client.h"
#include "../world/relay.h"
#include <cstdio>
#include <cstring>
#include <memory>
namespace bc=ds::broadcast;
namespace controls=mod::controls;
namespace {
unsigned failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"gestures group oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
unsigned bi(const char* n){for(unsigned i=0;i<controls::BoolCount;++i)if(controls::BoolNames[i]&&!std::strcmp(n,controls::BoolNames[i]))return i;return controls::BoolCount;}
unsigned fi(const char* n){for(unsigned i=0;i<controls::FloatCount;++i)if(controls::FloatNames[i]&&!std::strcmp(n,controls::FloatNames[i]))return i;return controls::FloatCount;}
const unsigned On=bi("Is_InGameGesture"),Rewind=bi("Action_Rewind"),Long=bi("Action_Rewind_Long");
const unsigned Type=fi("InGameGesture_Type"),Variant=fi("Temporary_Float0");
struct Player {
    uint64_t id=0;world::RelayAddress address;std::unique_ptr<bc::Client> client;
    mod::gestures::Seen seen;std::optional<ds::Animation> last;
    unsigned starts=0,rewinds=0,longs=0,shorts=0,held=0;float type=-1,variant=-1;
};
struct Sim {
    struct Datagram{bool up;world::RelayAddress address;ds::relay::Buffer bytes;};
    uint64_t now=100000;std::deque<Datagram> queue;std::array<Player,4> players;
    controls::Gather gather;bool collect=true;
    static world::RelayConfig config(){world::RelayConfig c;c.token="gestures";return c;}
    world::Relay relay{config(),[this](const world::RelayAddress& a,const uint8_t* d,size_t n){queue.push_back({false,a,{d,d+n}});}};
    Sim(){for(size_t i=0;i<players.size();++i){auto& p=players[i];p.id=i+1;p.address={0x7f000001,uint16_t(40000+i)};
        bc::ClientConfig c;c.id=p.id;c.token="gestures";c.nickname="Porter "+std::to_string(p.id);
        p.client=std::make_unique<bc::Client>(c,[this,a=p.address](const uint8_t* d,size_t n){queue.push_back({true,a,{d,d+n}});});}}
    uint64_t clock(const Player& p)const{return now+p.id*7919;}
    void step(bool on=false,float type=0,float variant=0,bool pulse=false){
        now+=20;
        std::array<uint8_t,ds::AnimationBoolBytes> bits{};std::array<float,ds::AnimationFloats> floats{};
        controls::setBit(bits,On,on);controls::setBit(bits,Rewind,pulse);controls::setBit(bits,Long,pulse);
        floats[Type]=type;floats[Variant]=variant;gather.add(bits,floats);
        for(size_t i=0;i<players.size();++i){auto& p=players[i];ds::State state;state.position={i==3?100.:double(i)*3,0,0};
            p.client->setPosition(state.position);p.client->setLocal(state,true,false,clock(p),false);
            if(i==0&&p.client->offerAnimation(gather.current(),clock(p)))gather.sent();
            p.client->tick(clock(p));p.client->takeEvents();}
        // Deliver without recursion; replies join the same queue.
        while(!queue.empty()){auto d=std::move(queue.front());queue.pop_front();
            if(d.up)relay.receive(d.address,d.bytes.data(),d.bytes.size(),now);
            else for(auto& p:players)if(p.address==d.address)p.client->receive(d.bytes.data(),d.bytes.size(),clock(p));}
        relay.flush(now);relay.tick(now);
        if(!collect)return;
        for(size_t i=1;i<players.size();++i){auto& p=players[i];auto sample=p.client->takeAnimation(1,clock(p));if(!sample)continue;
            auto a=controls::blend(*sample);
            if(p.seen.feed(1,a)){++p.starts;p.type=a.floats[Type];p.variant=a.floats[Variant];}
            auto writes=controls::plan(p.last?&*p.last:nullptr,a,sample->fresh);
            for(auto& w:writes)if(w.isBool){if(w.index==On&&!w.trigger)p.held=unsigned(w.value);
                if(w.trigger&&w.index==Rewind)++p.rewinds;
                // Long is also a held control in other actions. A sampled
                // entry sets it; an entry between sends triggers it instead.
                if(w.value>0&&w.index==Long)++p.longs;
                if(w.trigger&&w.index==On)++p.shorts;}
            p.last=a;
        }
    }
    void run(unsigned ms,bool on=false,float type=0,float variant=0){for(unsigned t=0;t<ms;t+=20)step(on,type,variant);}
};
}
int main(){
    CHECK(On<controls::BoolCount&&Long<controls::BoolCount&&Type<controls::FloatCount&&Variant<controls::FloatCount);
    Sim s;s.run(3000);
    for(auto& p:s.players)CHECK(p.client->online());
    CHECK(s.players[3].client->nearby().count(1)); // far player still receives presence
    unsigned expected=0;
    for(auto tv:{std::pair<float,float>{4,0},{3,1},{3,2}}){
        ++expected;s.step(true,tv.first,tv.second,true);s.run(800,true,tv.first,tv.second);
        for(size_t i=1;i<3;++i){auto& p=s.players[i];CHECK(p.starts==expected&&p.type==tv.first&&p.variant==tv.second);
            CHECK(p.held==1&&p.rewinds==expected&&p.longs==expected);}
        s.run(1000);
        for(size_t i=1;i<3;++i)CHECK(s.players[i].held==0&&s.players[i].starts==expected);
    }
    // A receiving tick stalls across the complete gesture: rose bits survive the
    // skipped samples, including a held gesture that ended before the tick.
    s.collect=false;s.step(true,4,0,true);s.run(80,true,4);s.run(400);s.collect=true;s.run(500);
    for(size_t i=1;i<3;++i){auto& p=s.players[i];
        CHECK(p.starts==4&&p.held==0&&p.rewinds==4&&p.longs==4&&p.shorts==1);}
    auto& far=s.players[3];CHECK(far.starts==0&&far.rewinds==0&&far.longs==0&&!far.last);
    if(failures)return 1;
    std::puts("gestures group: two near players, types and variants, entry pulses once, stop, skipped samples, none beyond animation range");
}
