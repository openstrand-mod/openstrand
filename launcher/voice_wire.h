#pragma once
// Launcher-only UDP voice envelope. See VOICE.md; independent of the game's wire identity.
#include <array>
#include <cstdint>
#include <string>
#include <vector>
namespace ds::voice {
constexpr uint32_t Magic=0x31565344; // DSV1, little endian
constexpr size_t Samples=160,Header=48,TokenBytes=32,AudioBytes=Header+Samples,AttachBytes=Header+TokenBytes;
constexpr uint64_t FrameMs=20,MaxAgeMs=250,AheadMs=60,AttachTimeoutMs=1500,PositionFreshMs=1500;
constexpr uint16_t FullGain=65535,RadiusCm=3000; // 30 metres
constexpr size_t MaxTalkers=32,MaxFrames=16;
enum class Type:uint8_t {Attach=1,Welcome=2,Audio=3,Deliver=4,Detach=5};
using Buffer=std::vector<uint8_t>;
using Pcm=std::array<int16_t,Samples>;
using Audio=std::array<uint8_t,Samples>;
struct Packet {
    Type type=Type::Attach;uint64_t player=0,session=0,stamp=0,stream=0;
    uint32_t sequence=0;uint16_t gain=0;std::string token;Audio audio{};
};
inline uint64_t get(const uint8_t* p,unsigned n){uint64_t v=0;for(unsigned i=0;i<n;++i)v|=uint64_t(p[i])<<(8*i);return v;}
inline void put(Buffer& b,uint64_t v,unsigned n){for(unsigned i=0;i<n;++i)b.push_back(uint8_t(v>>(8*i)));}
inline bool isVoice(const uint8_t* p,size_t n){return n>=4&&get(p,4)==Magic;}
inline bool later(uint32_t a,uint32_t b){return a!=b&&uint32_t(a-b)<0x80000000u;}
inline bool fresh(uint64_t stamp,uint64_t now){return stamp>now?stamp-now<=AheadMs:now-stamp<=MaxAgeMs;}
inline bool tokenText(const std::string& t){
    if(t.empty()||t.size()>TokenBytes)return false;
    for(char c:t)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'))return false;
    return true;
}
inline bool valid(const Packet& p){
    if(!p.player||!p.session)return false;
    switch(p.type){
    case Type::Attach:return tokenText(p.token)&&!p.sequence&&!p.stamp&&!p.stream&&!p.gain;
    case Type::Welcome:return p.gain==RadiusCm&&!p.sequence&&!p.stream;
    case Type::Audio:return !p.gain&&!p.stream;
    case Type::Deliver:return p.gain>0&&p.stream!=0;
    case Type::Detach:return !p.sequence&&!p.stamp&&!p.stream&&!p.gain;
    }
    return false;
}
inline Buffer encode(const Packet& p){
    if(!valid(p))return {};
    Buffer b;put(b,Magic,4);put(b,1,2);put(b,uint8_t(p.type),1);put(b,0,1);
    put(b,p.player,8);put(b,p.session,8);put(b,p.stamp,8);put(b,p.sequence,4);put(b,p.gain,2);put(b,0,2);put(b,p.stream,8);
    if(p.type==Type::Attach){b.insert(b.end(),p.token.begin(),p.token.end());b.resize(AttachBytes,0);}
    if(p.type==Type::Audio||p.type==Type::Deliver)b.insert(b.end(),p.audio.begin(),p.audio.end());
    return b;
}
inline bool parse(const uint8_t* b,size_t n,Packet& out){
    if(n<Header||!isVoice(b,n)||get(b+4,2)!=1||b[7]||get(b+38,2))return false;
    Packet p;p.type=Type(b[6]);p.player=get(b+8,8);p.session=get(b+16,8);p.stamp=get(b+24,8);
    p.sequence=uint32_t(get(b+32,4));p.gain=uint16_t(get(b+36,2));p.stream=get(b+40,8);
    size_t expected=(p.type==Type::Attach)?AttachBytes:(p.type==Type::Audio||p.type==Type::Deliver)?AudioBytes:Header;
#ifndef MUTANT_VOICE_WIRE_LENGTH
    if(n!=expected)return false;
#else
    if(n<expected||n>expected+1)return false;
#endif
    if(p.type==Type::Attach){
        size_t k=Header;while(k<n&&b[k])p.token+=char(b[k++]);
        while(k<n)if(b[k++])return false;
    }
    if(!valid(p))return false;
    if(n==AudioBytes)for(size_t i=0;i<Samples;++i)p.audio[i]=b[Header+i];
    out=std::move(p);return true;
}
}
