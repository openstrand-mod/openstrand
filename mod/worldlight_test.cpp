// The light of a job (worldlight.h): fading, what the game reads of the effect, and its place in the game's list, on a list of the test's own. Each MUTANT_WORLDLIGHT_* build must fail.
#include "worldlight.h"
#include "timing.h"
#include "../common/test_support.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
using namespace mod;using namespace mod::worldlight;
namespace {
template<class T> T get(const uint8_t* b,size_t at){T v;std::memcpy(&v,b+at,sizeof v);return v;}
// The game's list, as it stands in its memory: how many, where, and entries of 0x28 bytes.
struct List {
    struct alignas(8) One { uint64_t effect=0,settings=0;int32_t state=-1;float weight=0;uint8_t paused=0,pad[3]{};float time=0;uint8_t loop=0,views=0,rest[6]{}; };
    static_assert(sizeof(One)==Entry);
    std::vector<One> v;uint8_t sys[0x30]{};bool there=true;unsigned adds=0,plays=0;
    List(){v.reserve(64);sync();}
    void sync(){int32_t n=int32_t(v.size());uint64_t p=uint64_t(v.data());std::memcpy(sys+ListCount,&n,4);std::memcpy(sys+ListAt,&p,8);}
    static float weigh(const void* e,float t){const auto* f=*reinterpret_cast<void* const* const*>(e);return reinterpret_cast<float(*)(const void*,float)>(f[0x70/8])(e,t);}
    static bool changes(const void* e){const auto* f=*reinterpret_cast<void* const* const*>(e);return (uint64_t(reinterpret_cast<uint64_t(*)(const void*)>(f[0x68/8])(e))&0xff)!=0;}
    Api api(){Api a;a.system=[this]{return there?uint64_t(sys):0;};
        a.add=[this](uint64_t s,const void* e){CHECK(s==uint64_t(sys));++adds;size_t i=0;while(i<v.size()&&v[i].state!=-1)++i;if(i==v.size())v.push_back({});v[i]=One();v[i].effect=uint64_t(e);v[i].state=0;v[i].views=0xff;v[i].weight=weigh(e,0);sync();return int(i);};
        a.play=[this](uint64_t,int at){++plays;auto& o=v[size_t(at)];o.time=0;o.weight=weigh(reinterpret_cast<const void*>(o.effect),0);o.state=1;o.loop=1;};return a;}
    // One frame of the game: every effect that changes says its weight; what has one shows.
    const Memory* frame(){const Memory* shown=nullptr;for(auto& o:v)if(o.state==1&&o.effect){if(changes(reinterpret_cast<const void*>(o.effect)))o.weight=weigh(reinterpret_cast<const void*>(o.effect),o.time);if(o.weight>0)shown=reinterpret_cast<const Memory*>(o.effect);}return shown;}
};
}
int main(){
    const Light night{-3,1,1,{1,1,1},{.2f,.4f,1},.8f},red{-1,1,1,{1,1,1},{1,.1f,.1f},.5f};
    // Half way it is half as dark; a film that comes out of none keeps its colour all the while, and is gone when it is back.
    {const auto h=between(Light{},night,.5);CHECK(h.stops==-1.5f&&h.over==.4f&&h.film==night.film);const auto b=between(night,Light{},.75);CHECK(b.film==night.film&&b.over>.19f&&b.over<.21f);
     Light dark=night;dark.day=.01f;CHECK(std::fabs(between(Light{},dark,.5).day-.1f)<1e-4f&&between(Light{},dark,1).day==.01f&&between(dark,Light{},1).day==1&&!same(dark,night));
     Light gold;gold.tint={1.21f,1,.25f};gold.ground=4;CHECK(std::fabs(between(Light{},gold,.5).ground-2)<1e-4f);const auto g=between(Light{},gold,.5);CHECK(std::fabs(g.tint[0]-1.1f)<1e-4f&&std::fabs(g.tint[1]-1)<1e-6f&&std::fabs(g.tint[2]-.5f)<1e-4f&&!same(gold,Light{}));
     Light low;low.height=6;low.side=-160;low.there=1;const auto w=between(Light{},low,.25);CHECK(w.there==.25f&&w.height==6&&w.side==-160&&!same(low,Light{})&&same(between(low,Light{},1),Light{}));
     const auto m=between(night,red,.5);CHECK(m.stops==-2&&std::fabs(m.film[0]-.6f)<1e-6f);CHECK(same(between(night,red,-1),night)&&same(between(night,red,2),red));}
    {Fade f;CHECK(f.own(5));f.to(night,1000000,2);CHECK(f.own(1000000)&&f.at(2000000).stops==-1.5f&&same(f.at(3000000),night)&&same(f.at(99000000),night)&&!f.own(3000000));
     f.to(red,2000000,1);CHECK(f.at(2000000).stops==-1.5f&&same(f.at(3000000),red));                        // from where it was in that moment, not from the start
     f.to(Light{},4000000,1);CHECK(!f.own(4500000)&&f.own(5000000));f.to(night,6000000,0);CHECK(same(f.at(6000000),night));}
    // A film lies over the whole picture alike: as the game works out its edge, from the middle to beyond the corners.
    {const auto edge=[](const Memory& m,double r){const double a=get<float>(m.vignette,VigInner),b=get<float>(m.vignette,VigOuter),t=std::clamp((r-a)/(b-a),0.,1.);return t*t*(3-2*t);};
     static const void* t[Asked]{};Memory m;lay(m,t);for(float part:{0.f,.1f,.3f,.5f,.8f,1.f}){Light l;l.over=part;set(m,l);for(double r:{0.,.7,1.5})CHECK(std::fabs(edge(m,r)-part)<.004);}}
    // What the game reads.
    {static const void* t[Asked]{};Memory m;lay(m,t);CHECK(get<const void*>(m.effect,0)==t&&get<const void*>(m.effect,EffectSettings)==m.settings&&get<const void*>(m.settings,SetExposure)==m.exposure&&get<const void*>(m.settings,SetVignette)==m.vignette);
     for(size_t at=0x20;at<sizeof m.settings;at+=8)CHECK((get<uint64_t>(m.settings,at)!=0)==(at==SetExposure||at==SetVignette));      // nothing else of the picture is ours
     for(auto* o:{m.effect,m.settings,m.exposure,m.vignette})CHECK(get<int32_t>(o,Counted)>0x1000000&&uint64_t(o)%16==0);
     CHECK(m.exposure[ExpOnlyAdds]==1&&get<float>(m.exposure,ExpStops)==0&&std::fabs(get<float>(m.vignette,VigInner))<.001f&&get<float>(m.vignette,VigOuter)>=Far);
     set(m,night);CHECK(get<float>(m.exposure,ExpStops)==-3&&get<float>(m.vignette,VigColour+4)==.4f&&get<float>(m.vignette,VigColour+8)==1&&get<float>(m.vignette,VigColour+12)==1&&get<float>(m.vignette,VigInner)<0);}
    // In the list: once, however often it is asked for; the fade is worked out as the game asks; the game's own light leaves it there with nothing to say.
    {List l;l.v.push_back({});l.v[0].effect=0x1234;l.v[0].state=0;l.sync();discovery::Sampler s{[](uint64_t a,void* p,size_t n){if(a<4096)return false;std::memcpy(p,reinterpret_cast<const void*>(a),n);return true;},image::Base(0x10000000)};
     Screen c(s,l.api());CHECK(c.show(Light{},0,nowUs())&&!c.listed()&&l.adds==0);                       // nothing to show: the list stays as it is
     l.there=false;CHECK(!c.show(night,0,nowUs())&&l.adds==0);l.there=true;
     CHECK(c.show(night,0,nowUs())&&c.listed()&&l.adds==1&&l.plays==1&&l.v.size()==2);const Memory* m=l.frame();CHECK(m&&get<float>(m->exposure,ExpStops)==-3);
     CHECK(c.show(red,0,nowUs())&&l.adds==1);m=l.frame();CHECK(m&&get<float>(m->exposure,ExpStops)==-1&&same(now(),red));
     CHECK(c.show(Light{},0,nowUs())&&c.listed());CHECK(!l.frame()&&same(now(),Light{}));CHECK(c.show(night,30,nowUs()));CHECK(l.adds==1);m=l.frame();CHECK(!m||get<float>(m->exposure,ExpStops)>-.5f);
     // The game made its list anew (the title, another world): it goes in again.
     l.v.clear();l.sync();CHECK(!c.listed()&&c.show(night,0,nowUs())&&c.listed()&&l.adds==2&&l.frame());
     Screen other(s,l.api());CHECK(other.listed()&&other.show(red,0,nowUs())&&l.adds==2);                 // whoever asks, it is the same one
     // While there is a light it is looked after; with none, nothing is put anywhere.
     CHECK(c.keep(nowUs())&&l.adds==2);l.v.clear();l.sync();CHECK(c.keep(nowUs())&&l.adds==3&&l.frame());l.there=false;CHECK(!c.keep(nowUs()));l.there=true;
     // The module goes: the game does not ask it any more, and the effect it knows is still there to be looked at.
     const auto write=[](uint64_t a,const void* p,size_t n){std::memcpy(reinterpret_cast<void*>(a),p,n);return true;};c.leave(write);CHECK(!l.frame()&&l.v[0].state==0&&same(now(),Light{}));
     l.v.clear();l.sync();CHECK(c.keep(nowUs())&&l.adds==3&&l.v.empty());c.leave(write);c.leave({});}
    {std::set<std::string> ids;for(auto& x:lightkinds::Kinds){CHECK(ids.insert(x.id).second&&lightkinds::find(x.id)==&x&&std::string(x.id)!="own"&&*x.title&&*x.what&&!same(x.light,Light{}));
         CHECK(x.light.stops>=-6&&x.light.stops<=4&&x.light.over>=0&&x.light.over<=1&&x.light.day>0&&x.light.day<=1);for(float v:x.light.film)CHECK(v>=0&&v<=1);for(float v:x.light.tint)CHECK(v>=.05f&&v<=2);CHECK(x.light.ground>=.5f&&x.light.ground<=8&&x.light.height>=-20&&x.light.height<=90&&(x.light.there==0||x.light.there==1));}CHECK(!lightkinds::find("noon")&&!lightkinds::find("")&&!lightkinds::find("own"));}
    if(failures)return 1;
    std::puts("PASS: the light of a job, faded and in the game's list");return 0;
}
