#include "voice.h"
#include "../vendor/g711/g711.h"
#include <cmath>
#include <cstdio>
using namespace ds::voice;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"voice launcher oracle line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)
static Packet frame(uint64_t id,uint32_t sequence,uint64_t stamp,int16_t value=10000){
    Packet p;p.type=Type::Deliver;p.player=id;p.session=99;p.stream=123;p.stamp=stamp;p.sequence=sequence;p.gain=FullGain;
    Pcm pcm;pcm.fill(value);p.audio=compress(pcm);return p;
}
static bool silent(const Pcm& p){for(auto x:p)if(x)return false;return true;}
int main(){
    CHECK(ds::g711::encode(0)==255&&ds::g711::encode(32767)==128&&ds::g711::encode(-32768)==0);
    CHECK(ds::g711::decode(255)==0&&ds::g711::decode(127)==0&&ds::g711::decode(128)==32124&&ds::g711::decode(0)==-32124);
    CHECK(ds::g711::encode(1000)==206&&ds::g711::encode(-1000)==78);
    for(unsigned i=0;i<256;++i)CHECK(ds::g711::encode(ds::g711::decode(uint8_t(i)))==(i==127?255:i));
    for(int n=-32768;n<=32767;++n){auto r=ds::g711::decode(ds::g711::encode(int16_t(n)));CHECK(std::abs(n-r)<=645);}
    Pcm wave{};for(size_t i=0;i<Samples;++i)wave[i]=int16_t(12000*std::sin(i*2*3.141592653589793*400/8000));
    auto decoded=decompress(compress(wave));double energy=0,error=0;
    for(size_t i=0;i<Samples;++i){energy+=double(wave[i])*wave[i];double d=wave[i]-decoded[i];error+=d*d;}
    CHECK(10*std::log10(energy/error)>30);
    for(auto type:{Type::Attach,Type::Welcome,Type::Audio,Type::Deliver,Type::Detach}){
        Packet p;p.type=type;p.player=1;p.session=2;
        if(type==Type::Attach)p.token="abc-DEF_123";
        if(type==Type::Welcome)p.gain=RadiusCm;
        if(type==Type::Deliver){p.stream=3;p.gain=123;}
        auto b=encode(p);Packet out;CHECK(parse(b.data(),b.size(),out)&&out.type==type&&out.session==2);
        for(size_t n=0;n<b.size();++n)CHECK(!parse(b.data(),n,out));
        auto extra=b;extra.push_back(0);CHECK(!parse(extra.data(),extra.size(),out));
        for(auto off:{4,7,38}){auto changed=b;changed[size_t(off)]=255;CHECK(!parse(changed.data(),changed.size(),out));}
    }
    Gate gate;Pcm loud;loud.fill(1000);Pcm quiet{};
    CHECK(!gate.capture(loud,true,1000));gate.mode(Mode::PushToTalk);
    CHECK(gate.capture(quiet,true,1000)&&!gate.capture(loud,false,1020));
    gate.mode(Mode::Activity);CHECK(!gate.capture(quiet,false,1000)&&gate.capture(loud,false,1020));
    CHECK(gate.capture(quiet,false,1219)&&!gate.capture(quiet,false,1220));gate.mode(Mode::Off);CHECK(!gate.capture(loud,true,1221));
    Mixer m(1,99);auto a=frame(2,1,1000),b=frame(2,2,1020);
    const uint64_t J=JitterMs,T=1040+J;
    CHECK(m.push(b,1030)&&m.push(a,1040));CHECK(!m.push(a,1040));CHECK(silent(m.render(1000+J-1)));
    CHECK(m.render(1000+J)[0]==ds::g711::decode(a.audio[0]));CHECK(!m.push(a,1000+J+1));
    CHECK(m.render(1020+J)[0]==ds::g711::decode(b.audio[0])&&silent(m.render(T)));
    CHECK(!m.push(frame(2,3,1020),T));CHECK(!m.push(frame(2,4,0),T));CHECK(!m.push(frame(2,5,T+AheadMs+1),T));
    CHECK(!m.push(frame(1,1,T),T));auto wrong=frame(2,6,T);wrong.session=100;CHECK(!m.push(wrong,T));
    // Late callback drops old frames rather than replaying a queue.
    CHECK(m.push(frame(2,7,T+20),T+20)&&silent(m.render(T+20+J+FrameMs+20)));
    // New source stream resets its sequence; a delayed retired stream cannot replace it.
    auto restart=frame(2,0,1400);restart.stream=555;CHECK(m.push(restart,1400));
    CHECK(!m.push(frame(2,8,1390),1400));CHECK(!silent(m.render(1400+J)));
    // Sequence rollover and reordering across it.
    m.clear();CHECK(m.push(frame(2,0,1500),1500));CHECK(m.push(frame(2,0xffffffffu,1480),1500));
    CHECK(!m.push(frame(2,0xffffffffu,1480),1500));
    // Bounded talkers, bounded queues, mix attenuation and clipping.
    m.clear();for(size_t i=0;i<MaxTalkers;++i)CHECK(m.push(frame(2+i,1,2000,32000),2000));
    CHECK(!m.push(frame(100,1,2000),2000)&&m.talkers()==MaxTalkers);CHECK(m.render(2000+J)[0]==32767);
    m.clear();auto half=frame(2,1,3000);half.gain=32768;CHECK(m.push(half,3000));CHECK(std::abs(m.render(3000+J)[0]-5000)<100);
    m.clear();for(size_t i=0;i<MaxFrames;++i)CHECK(m.push(frame(2,uint32_t(i),4000+i),4000));
    CHECK(!m.push(frame(2,17,4017),4000)&&m.queued()==MaxFrames);CHECK(silent(m.render(4300))&&m.talkers()==0);
    return failures?1:0;
}
