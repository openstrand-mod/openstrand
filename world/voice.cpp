#include "voice.h"
#include "relay.h"
#include <algorithm>
#include <cmath>
namespace world {
namespace v=ds::voice;
// This query never admits another game or updates its place from a launcher message.
std::optional<VoicePeer> Relay::voicePeer(uint64_t id,uint64_t now)const{
    auto it=players_.find(id);
    if(it==players_.end())return {};
    const auto& p=it->second;
    if(p.link||p.mode!=ds::broadcast::Version||!p.have)return {};
#ifndef MUTANT_VOICE_POSITION
    if(now<p.lastSeen||now-p.lastSeen>v::PositionFreshMs)return {};
#endif
    VoicePeer out;out.id=id;out.epoch=p.stream;out.area=p.area;out.game=p.game;out.build=p.build;out.position=where(p);return out;
}
VoiceRouter::VoiceRouter(Peer peer,Admit admit,Shows shows,std::function<bool()> enabled,Send send)
    :peer_(std::move(peer)),admit_(std::move(admit)),shows_(std::move(shows)),enabled_(std::move(enabled)),send_(std::move(send)){
#ifdef MUTANT_VOICE_POLICY
    enabled_=[](){return true;};
#endif
}
bool VoiceRouter::alive(uint64_t id,const Session& s,uint64_t now)const{
    if(now<s.attached||now-s.attached>v::AttachTimeoutMs)return false;
    auto p=peer_(id,now);
#ifndef MUTANT_VOICE_EPOCH
    return p&&p->epoch==s.epoch;
#else
    return bool(p);
#endif
}
void VoiceRouter::tick(uint64_t now){
    if(!enabled_()){sessions_.clear();return;}
    for(auto it=sessions_.begin();it!=sessions_.end();)if(!alive(it->first,it->second,now))it=sessions_.erase(it);else ++it;
}
uint16_t VoiceRouter::gain(const VoicePeer& a,const VoicePeer& b){
    if(a.area!=b.area||a.game!=b.game||a.build!=b.build)return 0;
    double d2=0;for(size_t i=0;i<3;++i){double d=a.position[i]-b.position[i];d2+=d*d;}
    if(!std::isfinite(d2))return 0;
    double distance=std::sqrt(d2),radius=double(v::RadiusCm)/100;
#ifndef MUTANT_VOICE_RADIUS
    if(distance>=radius)return 0;
    return uint16_t(std::max(1.,std::round((1-distance/radius)*v::FullGain)));
#else
    (void)distance;(void)radius;return v::FullGain;
#endif
}
void VoiceRouter::receive(const VoiceAddress& from,const uint8_t* data,size_t size,uint64_t now){
    if(!enabled_()){sessions_.clear();++stats_.refused;return;}
    v::Packet p;if(!v::parse(data,size,p)){++stats_.malformed;return;}
    if(p.type==v::Type::Attach){
        auto peer=peer_(p.player,now);
#ifndef MUTANT_VOICE_AUTH
        if(!peer||!admit_(p.player,p.token)){++stats_.refused;return;}
#else
        if(!peer){++stats_.refused;return;}
#endif
        auto it=sessions_.find(p.player);
        if(it!=sessions_.end()&&alive(p.player,it->second,now)&&(!(from==it->second.address)||p.session!=it->second.nonce)){++stats_.refused;return;}
        if(it==sessions_.end()&&sessions_.size()>=1024){++stats_.refused;return;}
        auto& s=sessions_[p.player];
        if(s.nonce!=p.session||s.epoch!=peer->epoch||!(s.address==from)||!alive(p.player,s,now)){
            s=Session{};s.nonce=p.session;s.epoch=peer->epoch;s.address=from;s.rateAt=now;++stats_.attached;
        }
        s.attached=now;
        if(s.welcomeAt&&now>=s.welcomeAt&&now-s.welcomeAt<250)return;
        s.welcomeAt=now;v::Packet w;w.type=v::Type::Welcome;w.player=p.player;w.session=p.session;w.stamp=now;w.gain=v::RadiusCm;
        auto b=v::encode(w);send_(from,b.data(),b.size());return;
    }
    auto it=sessions_.find(p.player);
    if(it==sessions_.end()||!alive(p.player,it->second,now)||it->second.nonce!=p.session){++stats_.refused;return;}
#ifndef MUTANT_VOICE_ENDPOINT
    if(!(it->second.address==from)){++stats_.refused;return;}
#endif
    auto& s=it->second;
    if(p.type==v::Type::Detach){sessions_.erase(it);return;}
    if(p.type!=v::Type::Audio){++stats_.refused;return;}
#ifndef MUTANT_VOICE_STALE
    if(!v::fresh(p.stamp,now)||(s.have&&!v::later(p.sequence,s.last))){++stats_.stale;return;}
#endif
    if(now>s.rateAt)s.tokens=std::min(3.,s.tokens+double(now-s.rateAt)*50/1000.);
    s.rateAt=std::max(s.rateAt,now);
#ifndef MUTANT_VOICE_RATE
    if(s.tokens<1){++stats_.rate;return;}
#endif
    s.tokens-=1;s.have=true;s.last=p.sequence;++stats_.accepted;
    auto source=peer_(p.player,now);if(!source)return;
    for(auto& [id,r]:sessions_){
#ifndef MUTANT_VOICE_ECHO
        if(id==p.player)continue;
#endif
        if(!alive(id,r,now))continue;
#ifndef MUTANT_VOICE_HIDDEN
        if(!shows_(id,p.player))continue;
#endif
        auto receiver=peer_(id,now);if(!receiver)continue;
        auto volume=gain(*source,*receiver);if(!volume)continue;
        v::Packet out=p;out.type=v::Type::Deliver;out.session=r.nonce;out.stream=s.nonce;out.gain=volume;
        auto b=v::encode(out);send_(r.address,b.data(),b.size());++stats_.delivered;
    }
}
}
