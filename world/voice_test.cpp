#include "voice.h"
#include "relay.h"
#include <cstdio>
using namespace world;
namespace v=ds::voice;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"voice relay oracle line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)
struct Sim {
    std::map<uint64_t,VoicePeer> peers;
    struct Sent {VoiceAddress to;v::Packet packet;};std::vector<Sent> sent;
    bool enabled=true,hidden=false;uint64_t now=1000;
    VoiceRouter router;
    Sim():router([&](uint64_t id,uint64_t)->std::optional<VoicePeer>{auto it=peers.find(id);return it==peers.end()?std::nullopt:std::optional<VoicePeer>(it->second);},
        [](uint64_t,const std::string& token){return token=="secret";},
        [&](uint64_t,uint64_t){return !hidden;},[&]{return enabled;},
        [&](const VoiceAddress& to,const uint8_t* data,size_t size){v::Packet p;CHECK(v::parse(data,size,p));sent.push_back({to,p});}){}
    void add(uint64_t id,double x){VoicePeer p;p.id=id;p.epoch=1;p.area=226;p.game=123;p.build[0]=1;p.position={x,0,0};peers[id]=p;}
    static VoiceAddress address(uint64_t id){return {0x7f000001,uint16_t(40000+id)};}
    void raw(v::Packet p,VoiceAddress from){auto b=v::encode(p);CHECK(!b.empty());router.receive(from,b.data(),b.size(),now);}
    void attach(uint64_t id,const std::string& token="secret",uint64_t session=0){v::Packet p;p.type=v::Type::Attach;p.player=id;p.session=session?session:100+id;p.token=token;raw(p,address(id));}
    void audio(uint64_t id,uint32_t sequence=1,uint64_t stamp=0){v::Packet p;p.type=v::Type::Audio;p.player=id;p.session=100+id;p.sequence=sequence;p.stamp=stamp?stamp:now;p.audio.fill(0xff);raw(p,address(id));}
    size_t deliveries(uint64_t id)const{size_t n=0;for(auto& s:sent)if(s.to==address(id)&&s.packet.type==v::Type::Deliver)++n;return n;}
};
int main(){
    {Sim s;for(auto [id,x]:std::vector<std::pair<uint64_t,double>>{{1,0},{2,15},{3,30},{4,100}}){s.add(id,x);s.attach(id);}
     s.sent.clear();s.audio(1);CHECK(s.deliveries(1)==0&&s.deliveries(2)==1&&s.deliveries(3)==0&&s.deliveries(4)==0);
     for(auto& sent:s.sent)CHECK(sent.packet.player==1&&sent.packet.session==102&&sent.packet.stream==101&&sent.packet.gain==32768&&sent.packet.audio[0]==255);
     CHECK(s.router.stats().accepted==1&&s.router.stats().delivered==1);
     s.sent.clear();s.audio(1);s.audio(1,0);s.audio(1,2,s.now-v::MaxAgeMs-1);s.audio(1,3,s.now+v::AheadMs+1);
     CHECK(s.sent.empty()&&s.router.stats().stale==4);
     s.now+=20;s.audio(1,2);CHECK(s.deliveries(2)==1);
     s.sent.clear();s.hidden=true;s.now+=20;s.audio(1,3);CHECK(s.sent.empty());}
    {Sim s;s.add(1,0);s.add(2,1);s.attach(1);s.attach(2);s.sent.clear();s.enabled=false;s.audio(1);CHECK(s.sent.empty()&&s.router.sessions()==0);
     s.enabled=true;s.audio(1);CHECK(s.sent.empty());s.attach(1);s.attach(2);CHECK(s.router.sessions()==2);s.enabled=false;s.router.tick(s.now);CHECK(s.router.sessions()==0);}
    {Sim s;s.add(1,0);s.attach(1,"wrong");s.attach(99);CHECK(s.sent.empty()&&s.router.sessions()==0);
     s.attach(1);CHECK(s.router.sessions()==1);s.sent.clear();
     v::Packet p;p.type=v::Type::Audio;p.player=1;p.session=101;p.stamp=s.now;p.sequence=1;
     s.raw(p,Sim::address(9));CHECK(s.router.stats().refused==3);
     p.session=99;s.raw(p,Sim::address(1));CHECK(s.router.stats().refused==4);
     // A second socket or session cannot displace the active microphone.
     p.type=v::Type::Attach;p.stamp=0;p.sequence=0;p.token="secret";p.session=101;s.raw(p,Sim::address(9));
     s.attach(1,"secret",999);CHECK(s.sent.empty());}
    {Sim s;s.add(1,0);s.add(2,1);s.attach(1);s.attach(2);s.sent.clear();for(unsigned i=0;i<20;++i)s.audio(1,i);
     CHECK(s.deliveries(2)==3&&s.router.stats().rate==17);s.now+=20;s.audio(1,20);CHECK(s.deliveries(2)==4);
     s.now+=v::AttachTimeoutMs+1;s.sent.clear();s.audio(1,21);CHECK(s.sent.empty());s.router.tick(s.now);CHECK(s.router.sessions()==0);}
    {Sim s;s.add(1,0);s.add(2,1);s.attach(1);s.attach(2);s.peers[1].epoch++;s.sent.clear();s.audio(1);CHECK(s.sent.empty());
     s.router.tick(s.now);CHECK(s.router.sessions()==1);s.attach(1,"secret",777);CHECK(s.router.sessions()==2);}
    {VoicePeer a,b;a.game=b.game=1;a.area=b.area=2;b.position={0,15,0};CHECK(VoiceRouter::gain(a,b)==32768);
     b.area=3;CHECK(VoiceRouter::gain(a,b)==0);b.area=2;b.game=2;CHECK(VoiceRouter::gain(a,b)==0);b.game=1;b.build[0]=1;CHECK(VoiceRouter::gain(a,b)==0);}
    // Real relay supplies only fresh local broadcast places, and never learns a place from voice.
    {RelayConfig config;config.token="secret";Relay relay(config,[](const RelayAddress&,const uint8_t*,size_t){});
     ds::broadcast::Hello h;h.base.id=1;h.base.token="secret";h.base.sequence=1;h.base.havePosition=true;h.base.position={1,2,3};h.game=123;
     auto b=ds::broadcast::encode(h);relay.receive({0x7f000001,1234},b.data(),b.size(),1000);
     auto p=relay.voicePeer(1,1000);CHECK(p&&p->position==h.base.position&&p->game==123&&p->epoch);
     CHECK(!relay.voicePeer(1,2501)&&!relay.voicePeer(999,1000));CHECK(relay.voiceAdmit(1,"secret")&&!relay.voiceAdmit(1,"wrong"));
     h.base.havePosition=false;h.base.sequence=2;b=ds::broadcast::encode(h);relay.receive({0x7f000001,1234},b.data(),b.size(),1100);CHECK(!relay.voicePeer(1,1100));}
    // Full relay/router integration on a simulated datagram boundary, available without OS sockets.
    {uint64_t now=10000;RelayConfig config;config.token="secret";
     Relay relay(config,[](const RelayAddress&,const uint8_t*,size_t){});std::map<uint64_t,uint32_t> sequence,epoch;
     auto place=[&](uint64_t id,double x,uint32_t area=0,ds::broadcast::Show show=ds::broadcast::Show::Everyone){
         ds::broadcast::Hello h;h.base.id=id;h.base.token="secret";h.base.sequence=++sequence[id];h.base.stream=epoch[id];
         h.base.havePosition=true;h.base.position={x,0,0};h.base.area=area;h.game=123;h.show=show;
         auto b=ds::broadcast::encode(h);relay.receive({0x7f000001,uint16_t(id+20000)},b.data(),b.size(),now);
         auto peer=relay.voicePeer(id,now);CHECK(peer);if(peer)epoch[id]=peer->epoch;
     };
     place(1,0);place(2,15);place(3,31);place(4,1,1);place(5,1,0,ds::broadcast::Show::Nobody);
     std::vector<std::pair<VoiceAddress,v::Packet>> sent;bool enabled=true;
     VoiceRouter router([&](uint64_t id,uint64_t time){return relay.voicePeer(id,time);},
         [&](uint64_t id,const std::string& token){return relay.voiceAdmit(id,token);},
         [&](uint64_t viewer,uint64_t source){return viewer==source||relay.shows(viewer,source);},[&]{return enabled;},
         [&](const VoiceAddress& address,const uint8_t* data,size_t size){v::Packet p;CHECK(v::parse(data,size,p));sent.push_back({address,p});});
     auto post=[&](v::Packet p){auto b=v::encode(p);CHECK(!b.empty());router.receive(Sim::address(p.player),b.data(),b.size(),now);};
     for(uint64_t id=1;id<=5;++id){v::Packet p;p.type=v::Type::Attach;p.player=id;p.session=id+100;p.token="secret";post(p);}
     CHECK(sent.size()==5);sent.clear();v::Packet a;a.type=v::Type::Audio;a.player=1;a.session=101;a.stamp=now;a.sequence=1;post(a);
     CHECK(sent.size()==1&&sent[0].first==Sim::address(2)&&sent[0].second.gain==32768);
     sent.clear();place(2,35);now+=20;a.stamp=now;a.sequence++;post(a);CHECK(sent.empty());
     place(2,15);now+=20;a.stamp=now;a.sequence++;post(a);CHECK(sent.size()==1);
     sent.clear();now+=v::PositionFreshMs+1;a.stamp=now;a.sequence++;post(a);CHECK(sent.empty());
     router.tick(now);CHECK(router.sessions()==0);
    }
    return failures?1:0;
}
