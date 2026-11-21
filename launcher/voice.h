#pragma once
#include "voice_wire.h"
#include <map>
namespace ds::voice {
// Socket/audio-device-free launcher core. All times passed here are on the server clock.
// Playout delay after capture on the server clock: two relay hops over the internet plus clock error.
constexpr uint64_t JitterMs=120;
Audio compress(const Pcm&);
Pcm decompress(const Audio&);
enum class Mode {Off,PushToTalk,Activity};
class Gate {
public:
    // Defaults are muted. PTT has no hangover; activity has a 200 ms release.
    void mode(Mode m){mode_=m;until_=0;}
    bool capture(const Pcm&,bool pressed,uint64_t now);
private:
    Mode mode_=Mode::Off;uint64_t until_=0;
};
class Mixer {
public:
    Mixer(uint64_t localPlayer,uint64_t session):local_(localPlayer),session_(session){}
    bool push(const Packet&,uint64_t now);
    Pcm render(uint64_t now); // call once per 20 ms; silence for loss, saturating sum for simultaneous speakers
    void clear(){tracks_.clear();}
    size_t talkers()const{return tracks_.size();}
    size_t queued()const;
private:
    struct Track {
        uint64_t stream=0,newestStamp=0,playedStamp=0;bool played=false,haveSequence=false;
        uint32_t highest=0;uint64_t window=0;std::map<uint64_t,Packet> frames;
    };
    uint64_t local_,session_;std::map<uint64_t,Track> tracks_;
};
}
