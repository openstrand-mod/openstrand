#include "worldlight.h"
#include "codepatch.h"
#include "timing.h"
#include "wrapguard.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <stdexcept>
namespace mod::worldlight {
bool same(const Light& a,const Light& b){return a.stops==b.stops&&a.day==b.day&&a.ground==b.ground&&a.tint==b.tint&&a.over==b.over&&(a.over==0||a.film==b.film)&&a.there==b.there&&(a.there==0||(a.height==b.height&&a.side==b.side));}
Light between(const Light& a,const Light& b,double t){
    t=std::clamp(t,0.,1.);if(t<=0)return a;if(t>=1)return b;
    const auto mix=[t](float x,float y){return float(double(x)+(double(y)-double(x))*t);};
    // The eye sees how many times brighter, not how much: half way from a day to a night of a hundredth is a tenth.
    const auto times=[t](float x,float y){return float(std::exp(std::log(std::max(1e-3,double(x)))*(1-t)+std::log(std::max(1e-3,double(y)))*t));};
    Light l;l.stops=mix(a.stops,b.stops);l.over=mix(a.over,b.over);l.day=times(a.day,b.day);l.ground=times(a.ground,b.ground);
    // A light with no film has no colour for one: the other's stays while it comes or goes.
    for(size_t i=0;i<3;++i){l.tint[i]=times(a.tint[i],b.tint[i]);l.film[i]=a.over==0?b.film[i]:b.over==0?a.film[i]:mix(a.film[i],b.film[i]);}
    l.there=mix(a.there,b.there);l.height=a.there==0?b.height:b.there==0?a.height:mix(a.height,b.height);l.side=a.there==0?b.side:b.there==0?a.side:mix(a.side,b.side);   // as with a film
    return l;}
float evenly(float part){const double p=std::clamp(double(part),0.,1.);return float(std::clamp(.5-std::sin(std::asin(1-2*p)/3),0.,1.));}   // the smoothstep, the other way round
void Fade::to(const Light& l,uint64_t us,double seconds){from_=at(us);to_=l;since_=us;seconds_=std::max(0.,seconds);}
Light Fade::at(uint64_t us) const {return between(from_,to_,seconds_<=0?1:us<=since_?0:double(us-since_)/1e6/seconds_);}
namespace {
template<class T> void put(uint8_t* b,size_t at,T v){std::memcpy(b+at,&v,sizeof v);}
}
void lay(Memory& m,const void* const* table){
    std::memset(&m,0,sizeof m);
    for(uint8_t* o:{m.effect,m.settings,m.exposure,m.vignette}){put(o,0,table);put(o,Counted,int32_t(0x40000000));}   // counted once more by nobody who would let go of it
    const void *settings=m.settings,*exposure=m.exposure,*vignette=m.vignette;put(m.effect,EffectSettings,settings);put(m.effect,EffectPriority,int32_t(1000));
    put(m.settings,SetExposure,exposure);put(m.settings,SetVignette,vignette);
    // As the game's own constructors leave them (0x1c6fb80, 0x1d28f80), except that this exposure only adds to what the others say.
    put(m.exposure,0x20,66.f);put(m.exposure,0x30,.1f);put(m.exposure,0x34,.3f);put(m.exposure,0x38,.9f);put(m.exposure,0x3c,.9f);put(m.exposure,0x44,.5f);put(m.exposure,0x50,1.f);
    put(m.exposure,0x5c,30.f);put(m.exposure,0x60,30.f);put(m.exposure,0x64,.666f);put(m.exposure,0x6c,8.f);put(m.exposure,0x70,8.f);put(m.exposure,0x74,4096.f);put(m.exposure,0x78,4096.f);
    m.exposure[ExpOnlyAdds]=1;set(m,{});}
void set(Memory& m,const Light& l){
    const float at=evenly(l.over);put(m.exposure,ExpStops,l.stops);put(m.vignette,VigInner,-Far*at);put(m.vignette,VigOuter,Far*(1-at)+.01f);put(m.vignette,VigOver,1.f);
    for(size_t i=0;i<3;++i)put(m.vignette,VigColour+4*i,l.film[i]);
    put(m.vignette,VigColour+12,1.f);}
const codepins::Table& pins(){
    static const codepins::Table t={
        // (system, views, effect) -> its place; (system, place, again and again). The Xbox app's build took the system's address into both.
        {"picture effect add",Add,{0x4c,0x8b,0xdc,0x41,0x57,0x48,0x83,0xec,0x70,0x48,0x8b,0x05,0xb0,0x05,0xb9,0x02,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x40,0x49,0x89,0x5b,0x10,0x4c,0x8d,0x79,0x08},
         {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x50}}}},
        {"picture effect play",Play,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x59,0x08,0x48,0x63,0xfa,0x48,0x8b,0xf1,0x41,0x0f,0xb6,0xe8},
         {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x35,-1,-1,-1,-1,0x41,0x0f,0xb6,0xe8,0x48,0x63,0xfa}}}}};
    return t;}
namespace {
// One effect in one game. The game asks from its own threads, a wish comes from ours.
std::mutex guard;Fade fade;
Memory& memory(){static Memory* m=reinterpret_cast<Memory*>(codepatch::dataPages(sizeof(Memory)));return *m;}   // never given back
uint64_t nothing(){return 0;}
uint8_t changes(void*){const wrapguard::Scope inside;return 1;}                                // it is asked for its weight in every frame
float lasts(void*){return 1e9f;}
float weighs(void*,float){const wrapguard::Scope inside;const uint64_t us=nowUs();std::lock_guard<std::mutex> l(guard);if(fade.own(us))return 0;set(memory(),fade.at(us));return 1;}
const void* const* table(){
    static const void* t[Asked];static const bool made=[]{for(auto& f:t)f=reinterpret_cast<const void*>(&nothing);
        t[0x68/8]=reinterpret_cast<const void*>(&changes);t[0x70/8]=reinterpret_cast<const void*>(&weighs);t[0x78/8]=reinterpret_cast<const void*>(&lasts);return true;}();(void)made;return t;}
const void* effect(){static const bool laid=[]{lay(memory(),table());return true;}();(void)laid;return memory().effect;}
}
Light now(){const uint64_t us=nowUs();std::lock_guard<std::mutex> l(guard);return fade.at(us);}
std::optional<int> Screen::place(uint64_t* entry) const {
    const uint64_t sys=api_.system?api_.system():0;int32_t n=0;uint64_t at=0;if(!sys||!s_->read(sys+ListCount,&n,4)||n<1||n>4096||!s_->read(sys+ListAt,&at,8)||!at)return std::nullopt;
    const uint64_t ours=uint64_t(effect());
    for(int i=0;i<n;++i){uint64_t e=0;int32_t state=-1;if(s_->read(at+uint64_t(i)*Entry,&e,8)&&e==ours&&s_->read(at+uint64_t(i)*Entry+EntryState,&state,4)&&state!=-1){if(entry)*entry=at+uint64_t(i)*Entry;return i;}}
    return std::nullopt;}
bool Screen::show(const Light& l,double seconds,uint64_t us){
    if(!api_.system||!api_.system())return false;
    {std::lock_guard<std::mutex> g(guard);fade.to(l,us,seconds);}
    if(place())return true;
    if(same(l,Light{})&&same(now(),Light{}))return true;                    // nothing to show and nothing there
    return put();}
bool Screen::put(){const uint64_t sys=api_.system();if(!sys)return false;const int at=api_.add(sys,effect());if(at<0)return false;++added;api_.play(sys,at);return true;}
bool Screen::keep(uint64_t us){
    if(!api_.system||!api_.system())return false;
    {std::lock_guard<std::mutex> g(guard);if(fade.own(us))return true;}
    return place()||put();}
void Screen::leave(const Write& write){
    {std::lock_guard<std::mutex> g(guard);fade.to(Light{},0,0);}
    uint64_t entry=0;if(place(&entry)&&write)write(entry+EntryState,&Waits,sizeof Waits);}
Api nativeApi(const discovery::Sampler& s){
    static codepins::Once checked;checked.require(s,pins(),"the picture of the world");
    Api a;const auto* sp=&s;const uint64_t slot=s.base+SystemSlot,add=s.base+Add,play=s.base+Play;
    a.system=[sp,slot]{uint64_t v=0;return sp->read(slot,&v,8)?v:0;};
    a.add=[add](uint64_t sys,const void* e){return int(reinterpret_cast<uint32_t(*)(uint64_t,uint8_t,const void*)>(add)(sys,0xff,e));};
    a.play=[play](uint64_t sys,int at){reinterpret_cast<void(*)(uint64_t,int,bool)>(play)(sys,at,true);};
    return a;}
}
