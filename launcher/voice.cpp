#include "voice.h"
#include "../vendor/g711/g711.h"
#include <algorithm>
#include <cmath>
namespace ds::voice {
Audio compress(const Pcm& pcm){Audio a{};for(size_t i=0;i<Samples;++i)a[i]=g711::encode(pcm[i]);return a;}
Pcm decompress(const Audio& audio){Pcm p{};for(size_t i=0;i<Samples;++i)p[i]=g711::decode(audio[i]);return p;}
bool Gate::capture(const Pcm& pcm,bool pressed,uint64_t now){
    if(mode_==Mode::Off){until_=0;
#ifndef MUTANT_VOICE_MUTE
        return false;
#else
        return true;
#endif
    }
    if(mode_==Mode::PushToTalk)return pressed;
    double energy=0;for(auto s:pcm)energy+=double(s)*s;
    if(energy/Samples>=600.*600.)until_=now+200;
    return until_&&now<until_;
}
bool Mixer::push(const Packet& p,uint64_t now){
    if(p.type!=Type::Deliver||!valid(p)||p.player==local_||p.session!=session_)return false;
#ifndef MUTANT_VOICE_JITTER_STALE
    if(!fresh(p.stamp,now)||(now>=p.stamp&&now-p.stamp>=JitterMs+FrameMs))return false;
#endif
    auto it=tracks_.find(p.player);
    if(it==tracks_.end()){
        // Expired speakers make room without growing with every id a server sends.
        for(auto old=tracks_.begin();old!=tracks_.end();)if(now>old->second.newestStamp&&now-old->second.newestStamp>MaxAgeMs)old=tracks_.erase(old);else ++old;
#ifndef MUTANT_VOICE_JITTER_CAP
        if(tracks_.size()>=MaxTalkers)return false;
#endif
        it=tracks_.emplace(p.player,Track{}).first;
    }
    auto& t=it->second;
    if(t.stream!=p.stream){
        if(t.stream&&p.stamp<=t.newestStamp)return false;
        t=Track{};t.stream=p.stream;
    }
#ifndef MUTANT_VOICE_JITTER_REPLAY
    if(t.played&&p.stamp<=t.playedStamp)return false;
    if(t.haveSequence){
        if(later(p.sequence,t.highest)){
            uint32_t d=p.sequence-t.highest;t.window=d>=64?1:(t.window<<d)|1;t.highest=p.sequence;
        }else{
            uint32_t d=t.highest-p.sequence;if(d>=64||(t.window&(uint64_t(1)<<d)))return false;
            t.window|=uint64_t(1)<<d;
        }
    }else{t.haveSequence=true;t.highest=p.sequence;t.window=1;}
#else
    t.highest=p.sequence;
#endif
    if(t.frames.count(p.stamp)||t.frames.size()>=MaxFrames)return false;
    t.newestStamp=std::max(t.newestStamp,p.stamp);t.frames.emplace(p.stamp,p);return true;
}
Pcm Mixer::render(uint64_t now){
    std::array<int64_t,Samples> sum{};
    for(auto it=tracks_.begin();it!=tracks_.end();){
        auto& t=it->second;
        if(now>t.newestStamp&&now-t.newestStamp>MaxAgeMs){it=tracks_.erase(it);continue;}
        auto due=t.frames.end();
        for(auto f=t.frames.begin();f!=t.frames.end();++f){
            if(f->first>now||now-f->first<JitterMs)break;
            due=f;
        }
        if(due!=t.frames.end()){
            auto packet=due->second;t.played=true;t.playedStamp=packet.stamp;
            t.frames.erase(t.frames.begin(),std::next(due));
            // A missed audio callback drops old audio instead of playing a backlog.
            if(now-packet.stamp<JitterMs+FrameMs){
                auto pcm=decompress(packet.audio);
                for(size_t i=0;i<Samples;++i)sum[i]+=int64_t(pcm[i])*packet.gain/FullGain;
            }
        }
        ++it;
    }
    Pcm out{};for(size_t i=0;i<Samples;++i)out[i]=int16_t(std::clamp<int64_t>(sum[i],-32768,32767));return out;
}
size_t Mixer::queued()const{size_t n=0;for(auto& entry:tracks_)n+=entry.second.frames.size();return n;}
}
