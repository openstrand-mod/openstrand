#pragma once
// Socket-free launcher voice router, driven by the relay's authenticated game records.
#include "../launcher/voice_wire.h"
#include <functional>
#include <map>
#include <optional>
namespace world {
struct VoiceAddress {
    uint32_t ip=0;uint16_t port=0;
    bool operator==(const VoiceAddress& o)const{return ip==o.ip&&port==o.port;}
};
struct VoicePeer {
    uint64_t id=0;uint32_t epoch=0,area=0,game=0;std::array<uint8_t,16> build{};
    std::array<double,3> position{};
};
struct VoiceStats {uint64_t attached=0,accepted=0,delivered=0,malformed=0,refused=0,stale=0,rate=0;};
class VoiceRouter {
public:
    using Peer=std::function<std::optional<VoicePeer>(uint64_t,uint64_t)>;
    using Admit=std::function<bool(uint64_t,const std::string&)>;
    using Shows=std::function<bool(uint64_t,uint64_t)>;
    using Send=std::function<void(const VoiceAddress&,const uint8_t*,size_t)>;
    VoiceRouter(Peer,Admit,Shows,std::function<bool()> enabled,Send);
    void receive(const VoiceAddress&,const uint8_t*,size_t,uint64_t now);
    void tick(uint64_t now);
    const VoiceStats& stats()const{return stats_;}
    size_t sessions()const{return sessions_.size();}
    static uint16_t gain(const VoicePeer&,const VoicePeer&);
private:
    struct Session {
        VoiceAddress address;uint64_t nonce=0,attached=0,rateAt=0,welcomeAt=0;uint32_t epoch=0,last=0;
        bool have=false;double tokens=3;
    };
    Peer peer_;Admit admit_;Shows shows_;std::function<bool()> enabled_;Send send_;
    std::map<uint64_t,Session> sessions_;VoiceStats stats_;
    bool alive(uint64_t,const Session&,uint64_t now)const;
};
}
