#include "flow.h"
#include "../common/test_support.h"
#include <cstring>
#include <map>
using namespace mod::flow;
struct Mem : testsup::Memory {
    uint8_t at(uint64_t a){return bytes.count(a)?bytes[a]:0xee;}
    bool has(uint64_t a,size_t n){for(size_t i=0;i<n;++i)if(!bytes.count(a+i))return false;return true;}
    Read read=[this](uint64_t a,void* o,size_t n){if(!has(a,n))return false;for(size_t i=0;i<n;++i)static_cast<uint8_t*>(o)[i]=bytes[a+i];return true;};
    Write write=[this](uint64_t a,const void* f,size_t n){if(!has(a,n))return false;put_bytes(a,f,n);return true;};
};
int main(){
    CHECK(scenesOf("all")==Scenes::All&&scenesOf("off")==Scenes::Off&&scenesOf("repeated")==Scenes::Repeated&&!scenesOf("yes"));
    // The camera: the option and both marks, only when they differ; a load brings the save's marks back; off again, the option is as he had it.
    {Mem m;m.put<uint8_t>(0x1000+OptionCameraOnce,0);m.put<uint16_t>(0x90000+PlayerSeen,0);Camera c;CHECK(c.tick(m.read,m.write,0x1000,0x90000)&&m.at(0x1000+36)==1&&m.at(0x90000+PlayerSeen)==1&&m.at(0x90000+PlayerSeen+1)==1);
     CHECK(!c.tick(m.read,m.write,0x1000,0x90000));m.put<uint16_t>(0x90000+PlayerSeen,0);CHECK(c.tick(m.read,m.write,0x1000,0x90000));CHECK(!c.tick(m.read,m.write,0,0));c.restore(m.write);CHECK(m.at(0x1000+36)==0&&!c.on());}
    {Mem m;m.put<uint8_t>(0x1000+OptionCameraOnce,1);Camera c;c.tick(m.read,m.write,0x1000,0);c.restore(m.write);CHECK(m.at(0x1000+36)==1);}   // he had it on himself
    // The tips: at never, whatever he had; a load brings the save's own back and it is set again; off again, the option is as he had it; never or none is his own.
    for(uint8_t had:{0,1,3}){Mem m;m.put<uint8_t>(0x1000+OptionTips,had);Tips t;CHECK(t.tick(m.read,m.write,0x1000)&&m.at(0x1000+58)==2&&!t.tick(m.read,m.write,0x1000)&&!t.tick(m.read,m.write,0));
     m.put<uint8_t>(0x1000+OptionTips,had);CHECK(t.tick(m.read,m.write,0x1000)&&m.at(0x1000+58)==2);t.restore(m.write);CHECK(m.at(0x1000+58)==had);}
    for(uint8_t had:{2,4}){Mem m;m.put<uint8_t>(0x1000+OptionTips,had);Tips t;CHECK(!t.tick(m.read,m.write,0x1000));t.restore(m.write);CHECK(m.at(0x1000+58)==had);}
    // The results: held at every step, the last page confirmed once, the question whether to run again left alone, anything else never touched.
    const uint64_t image=0x140000000;auto code=[&](uint64_t r){return image+r;};
    auto make=[&](Mem& m,uint8_t part,uint8_t parts,int count,int now){const uint64_t o=0x5000,p=0x6000,q=0x6800,f=0x7000;
        m.put<uint64_t>(o,image+ResultsVtable);m.put<uint8_t>(o+ResultsAuto,0);m.put<uint8_t>(o+ResultsPart,part);m.put<uint64_t>(o+ResultsParts,0x5800);m.put<uint8_t>(0x5800,parts);m.put<int32_t>(o+ResultsCount,count);m.put<int32_t>(o+ResultsNow,now);
        m.put<uint64_t>(o+ResultsOrder,p);m.put<uint64_t>(o+ResultsPorter,q);m.put<uint64_t>(p,image+OrderPageVtable);m.put<uint64_t>(q,image+PorterPageVtable);for(auto x:{p,q}){m.put<uint64_t>(x+PageMenu,f);m.put<uint8_t>(x+PageDone,0);}
        m.put<uint64_t>(f,image+MenuVtable);m.put<uint8_t>(f+MenuUp,1);m.put<uint8_t>(f+MenuBusy,0);m.put<uint8_t>(f+MenuNext,0);return o;};
    {Mem m;Results r;const auto o=make(m,1,0x40,2,0);CHECK(r.tick(m.read,m.write,o,code)==Page::Held&&m.at(o+ResultsAuto)==1&&r.tick(m.read,m.write,o,code)==Page::None);
     m.put<uint8_t>(0x6000+PageDone,1);CHECK(r.tick(m.read,m.write,o,code)==Page::None&&m.at(0x7000+MenuNext)==0);                      // not the last: the game goes on by itself
     m.put<int32_t>(o+ResultsNow,1);CHECK(r.tick(m.read,m.write,o,code)==Page::Confirmed&&m.at(0x7000+MenuNext)==1);m.put<uint8_t>(0x7000+MenuNext,0);CHECK(r.tick(m.read,m.write,o,code)==Page::None&&m.at(0x7000+MenuNext)==0);   // once
     m.put<uint8_t>(o+ResultsAuto,0);CHECK(r.tick(m.read,m.write,o,code)==Page::Held);}
    {Mem m;Results r;const auto o=make(m,1,0x60,1,0);m.put<uint8_t>(0x6000+PageDone,1);r.tick(m.read,m.write,o,code);CHECK(m.at(0x7000+MenuNext)==0);   // his evaluation is still to come
     m.put<uint8_t>(o+ResultsPart,2);m.put<uint8_t>(0x6800+PageDone,1);CHECK(r.tick(m.read,m.write,o,code)==Page::Confirmed);}
    {Mem m;Results r;const auto o=make(m,3,0x10,1,0);CHECK(r.tick(m.read,m.write,o,code)==Page::None&&m.at(o+ResultsAuto)==0);}
    {Mem m;Results r;const auto o=make(m,1,0x40,1,0);m.put<uint64_t>(o,image+0x1234);CHECK(r.tick(m.read,m.write,o,code)==Page::None&&m.at(o+ResultsAuto)==0&&r.tick(m.read,m.write,0,code)==Page::None);}
    {Mem m;Results r;const auto o=make(m,1,0x40,1,0);m.put<uint8_t>(0x6000+PageDone,1);m.put<uint8_t>(0x7000+MenuBusy,1);r.tick(m.read,m.write,o,code);CHECK(m.at(0x7000+MenuNext)==0);}   // a dialog is up
    // The game's own list of scenes it repeats; empty until the game has made it.
    {Mem m;Listed l;std::array<uint8_t,16> a{},z{};a[0]=7;a[15]=9;for(size_t i=0;i<ScenesListed*16;++i)m.put<uint8_t>(0x20000+i,0);CHECK(!l.has(m.read,0x20000,a));for(size_t i=0;i<16;++i)m.put<uint8_t>(0x20000+16*399+i,a[i]);CHECK(l.has(m.read,0x20000,a)&&!l.has(m.read,0x20000,z));a[1]=1;CHECK(!l.has(m.read,0x20000,a));}
    // Once per scene, a moment after it began; longer with others about.
    {Skipper s;CHECK(!s.ask(1,true,true,true,false,1000)&&s.ask(1,true,true,true,false,1400)&&!s.ask(1,true,true,true,false,5300)&&s.ask(1,true,true,true,false,5400));{unsigned n=2;for(uint64_t t=5500;t<120000;t+=100)n+=s.ask(1,true,true,true,false,t);CHECK(n==Skipper::Most);}CHECK(!s.ask(2,true,true,true,true,9000)&&!s.ask(2,true,true,true,true,11900)&&s.ask(2,true,true,true,true,12000));
     CHECK(!s.ask(3,true,false,true,false,20000)&&s.ask(3,true,true,true,false,21000));s.ask(3,false,false,false,false,22000);CHECK(!s.ask(3,true,true,true,false,23000)&&s.ask(3,true,true,true,false,23400)&&!s.ask(4,true,true,false,false,30000)&&!s.ask(4,true,true,false,false,40000));}
    if(!failures)std::puts("flow: the camera's option, the results held and confirmed, the scenes that repeat, a scene asked again while it goes on");
    return failures?1:0;
}
