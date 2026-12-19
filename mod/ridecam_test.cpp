// The passenger's ride camera (ridecam.h): the parameters by kind, the yaw quaternion, the base point, the detours' freshness
// rule and the feeder's life cycle, against a fake camera mode.
#include "ridecam.h"
#include "fakexbox.h"
#include <cmath>
#include <cstring>
#include <map>
#include "../common/test_support.h"
using namespace mod::ridecam;
namespace {
mod::puppet::Transform at(double x,double y,double z,std::array<float,9> r={1,0,0,0,1,0,0,0,1}){mod::puppet::Transform t;t.position={x,y,z};t.rotation=r;return t;}
struct CameraGame {
    uint64_t mode=0x7000;bool still=true,failWrite=false;unsigned writes=0,modeCalls=0;Feed last;uint64_t lastMode=0;std::array<float,3> point{0,-1,2};
    Api api(){Api a;
        a.mode=[this](uint64_t){++modeCalls;return mode;};
        a.still=[this](uint64_t,uint64_t){return still;};
        a.write=[this](uint64_t m,const Feed& f){if(failWrite)return false;++writes;last=f;lastMode=m;return true;};
        a.cameraPoint=[this](uint64_t){return point;};
        a.onRoad=[](uint64_t){return false;};
        return a;}
};
}

// A fake game image of the pinned build (no map): every pin's bytes at base+rva, the camera vtables, the calls of the collision cast.
struct PinnedImage {
    std::map<uint64_t,uint8_t> mem;uint64_t at=0x150000000;mod::discovery::Sampler sampler;
    PinnedImage():sampler([this](uint64_t a,void* out,size_t n){
            if(a<at)return false;
            for(size_t i=0;i<n;++i){auto it=mem.find(a-at+i);static_cast<uint8_t*>(out)[i]=it==mem.end()?0xcc:it->second;}
            return true;},mod::image::Base(at,nullptr)){sampler.sections={{at,0x8000000,true}};}
    void bytes(uint64_t rva,const std::vector<int16_t>& b){for(size_t i=0;i<b.size();++i)mem[rva+i]=b[i]<0?0xcc:uint8_t(b[i]);}
    void qword(uint64_t rva,uint64_t v){for(unsigned i=0;i<8;++i)mem[rva+i]=uint8_t(v>>(8*i));}
    void call(uint64_t rva,uint64_t to){const int32_t rel=int32_t(int64_t(to)-int64_t(rva+5));mem[rva]=0xe8;for(unsigned i=0;i<4;++i)mem[rva+1+i]=uint8_t(uint32_t(rel)>>(8*i));}
    void lay(){
        for(const auto& p:sites(""))bytes(p.rva,p.bytes);
        qword(ModeVtable,at+ModeVtable0);qword(ModeWeakVtable,at+ModeWeakVtable0);qword(AroundVtable+8*AroundSelectSlot,at+AroundSelect);
        call(CollFilterCall,FilterIgnorePlayer);call(IgnoreParentThunk,IgnoreParent);call(BuildParentCall,IgnoreParentThunk);
    }
};
// The Xbox image: the build's own bytes of every row, the inline sites of the camera's filters, the vtables through the map.
struct XboxImage {
    mod::fakexbox::Image img;
    static std::vector<mod::fakexbox::Site> hand(){
        // the places of the ride group's hints (xbox-hints-ride.json): the Manual base copy, the cast's player load, the world's
        // entity-ignore body, the parent ignore of the filter build (its pin holds 50 bytes: the append and the sort calls in them)
        return {{0x26ce300,0x271558c,8},{0x26c8fb7,0x271f872,7},{0x23f60d0,0x2477b10,0x10},{0x2698add,0x2717af1,14}};
    }
    XboxImage():img(hand()){}
    void callAt(uint64_t buildRva,uint64_t pinnedTarget){
        const int32_t rel=int32_t(int64_t(img.build(pinnedTarget))-int64_t(buildRva+5));
        img.mem[buildRva]=0xe8;for(unsigned i=0;i<4;++i)img.mem[buildRva+1+i]=uint8_t(uint32_t(rel)>>(8*i));
    }
    void lay(){
        img.put(sites("xbox"));
        img.pointer(ModeVtable,ModeVtable0);img.pointer(ModeWeakVtable,ModeWeakVtable0);img.pointer(AroundVtable+8*AroundSelectSlot,AroundSelect);
        for(const auto& p:xboxCastSites)img.bytes(p.at.rva,p.bytes);
        for(uint64_t c:{0x27148f1,0x271f8c8,0x271fd5e,0x271fe03})callAt(c,IgnoreWorld);
        callAt(0x2717b0a,FilterAppend);callAt(0x2717b1e,FilterSort);
    }
};
// The game's filter list for the parent ignore: count at +0x18, items at +0x20 (an array here), append puts at the end.
struct FakeFilter {
    uint64_t base=0x9000;std::vector<uint64_t> items;std::vector<std::string> log;int32_t count=0;
    mod::ridecam::ParentOps ops(bool xbox){
        mod::ridecam::ParentOps o;o.xbox=xbox;
        o.whole=[this](uint64_t v,uint64_t f){log.push_back("whole "+std::to_string(v)+" "+std::to_string(f));};
        o.append=[this](uint64_t f,uint64_t e){log.push_back("append "+std::to_string(f)+" "+std::to_string(e));items.push_back(e);count=int32_t(items.size());};
        o.sort=[this](uint64_t b,uint64_t e){log.push_back("sort "+std::to_string(b)+" "+std::to_string(e));};
        o.read=[this](uint64_t at,void* out,size_t n){
            if(at==base+FilterCount&&n==4){std::memcpy(out,&count,4);return true;}
            if(at==base+FilterItems&&n==8){const uint64_t v=0x40000;std::memcpy(out,&v,8);return true;}
            return false;};
        return o;}
};
int main(){
    // parameters by kind (1 trike, 2 truck, 3 roadster) and road
    CHECK(parameter(2,false)==0x2b&&parameter(1,false)==0x2c&&parameter(3,false)==0x2d);
    CHECK(parameter(2,true)==0x2e&&parameter(1,true)==0x2f&&parameter(3,true)==0x30);
    CHECK(parameter(0,false)==0&&parameter(9,true)==0);
    // yaw quaternion: facing +y is the identity; turned a quarter (forward -x) is 90 degrees about up; straight up has none
    float q[4];
    CHECK(yawQuaternion({1,0,0,0,1,0,0,0,1},q)&&std::fabs(q[3]-1)<1e-5&&std::fabs(q[0])+std::fabs(q[1])+std::fabs(q[2])<1e-5);
    CHECK(yawQuaternion({0,1,0,-1,0,0,0,0,1},q)&&std::fabs(q[2]-std::sqrt(0.5f))<1e-5&&std::fabs(q[3]-std::sqrt(0.5f))<1e-5);
    CHECK(!yawQuaternion({1,0,0,0,0,1,0,-1,0},q));
    // camera point sanity
    CHECK(sanePoint({1,2,3})==std::array<float,3>({1,2,3}));
    CHECK(sanePoint({11,0,0})==std::array<float,3>({0,0,0})&&sanePoint({0,NAN,0})==std::array<float,3>({0,0,0}));
    // lead: only from a recent tick and under 3 m
    CHECK(leadOf({1,0,0},{0,0,0},true,1100,1000)[0]==1);
    CHECK(leadOf({1,0,0},{0,0,0},false,1100,1000)[0]==0);
    CHECK(leadOf({1,0,0},{0,0,0},true,2000,1000)[0]==0);   // a second ago: a stale tick
    CHECK(leadOf({9,0,0},{0,0,0},true,1100,1000)[0]==0);   // a jump
    // the base: origin + camera point in the vehicle's frame + lead
    {auto f=makeFeed(2,false,at(10,20,5,{0,1,0,-1,0,0,0,0,1}),{2,3,4},{0.5,0,0});
     // right = +y, forward = -x: 2*right + 3*forward + 4*up
     CHECK(f&&f->parameter==0x2b&&f->flags==0xf&&std::fabs(f->base[0]-(10+0-3+0.5))<1e-4&&std::fabs(f->base[1]-(20+2))<1e-4&&std::fabs(f->base[2]-9)<1e-4&&f->haveYaw);
     CHECK(!makeFeed(0,false,at(0,0,0),{0,0,0},{}));}
    // the detours' rule: only the fed porter, only from the camera, only while fresh
    {Published p;p.set(0x7000,0x5000,0x6000,1000);
     CHECK(ignoreTreeFor(p,0x5000,true,1100)&&!ignoreTreeFor(p,0x5001,true,1100)&&!ignoreTreeFor(p,0x5000,false,1100));
     CHECK(!ignoreTreeFor(p,0x5000,true,1300));   // 300 ms after the feed: stale
     CHECK(ignoreParentFor(p,0x7000,1100)&&!ignoreParentFor(p,0x7001,1100)&&!ignoreParentFor(p,0x7000,1300));
     p.enabled=false;CHECK(!ignoreTreeFor(p,0x5000,true,1100)&&!ignoreParentFor(p,0x7000,1100));
     p.enabled=true;p.clear();CHECK(!ignoreTreeFor(p,0x5000,true,1000)&&!ignoreParentFor(p,0x7000,1000));}
    // The Xbox build (docs/design/xbox.md): its own bytes, the inline cast sites, no FilterIgnorePlayer / entity-ignore function.
    {XboxImage x;
     CHECK(!verify(x.img.sampler).empty());   // nothing laid: refused
     x.lay();
     const std::string why=verify(x.img.sampler);if(!why.empty())std::printf("xbox: %s\n",why.c_str());
     CHECK(why.empty());
     // the table of this build has none of the pinned build's two functions, and the sort the parent ignore needs
     auto has=[](const mod::codepins::Table& t,uint64_t rva){for(const auto& p:t)if(p.rva==rva)return true;return false;};
     CHECK(has(sites(""),FilterIgnorePlayer)&&has(sites(""),IgnoreParent)&&!has(sites("xbox"),FilterIgnorePlayer)&&!has(sites("xbox"),IgnoreParent));
     CHECK(has(sites("xbox"),FilterSort)&&has(sites("xbox"),FilterAppend)&&has(sites("xbox"),IgnoreEntityTree));
     CHECK(sites("xbox").size()+2==sites("").size());
     // each DIFFERS row of the pinned build holds its own bytes here: the pinned bytes are refused at the same place
     unsigned own=0;for(const auto& p:sites("xbox"))if(!p.builds.empty())++own;
     CHECK(own>=17);
     for(const auto& p:sites("xbox"))if(!p.builds.empty()){
         XboxImage y;y.lay();y.img.bytes(y.img.build(p.rva),p.bytes);
         CHECK(!verify(y.img.sampler).empty());}   // the pinned build's bytes where this build has its own
     // a cast site's call that goes elsewhere, the sort or the append that moved, a missing vtable: refused
     {XboxImage y;y.lay();y.callAt(0x271f8c8,FilterSort);CHECK(!verify(y.img.sampler).empty());}
     {XboxImage y;y.lay();y.callAt(0x2717b1e,FilterAppend);CHECK(!verify(y.img.sampler).empty());}
     {XboxImage y;y.lay();y.callAt(0x2717b0a,FilterSort);CHECK(!verify(y.img.sampler).empty());}
     {XboxImage y;y.lay();y.img.mem[0x271fd43+10]^=0xff;CHECK(!verify(y.img.sampler).empty());}   // the second cast's filter offset
     {XboxImage y;y.lay();y.img.value(AroundVtable+8*AroundSelectSlot,0);CHECK(!verify(y.img.sampler).empty());}
     // the sites' filter offsets are the ones the detour tests (CastFilters), in the same order: attach, cast 1, 2, 3
     const uint64_t offs[4]={0x1578,0x1578,0x16c8,0x1730};
     CHECK(xboxCastSites.size()==4);
     for(size_t i=0;i<4;++i){
         const auto& b=xboxCastSites[i].bytes;
         const uint64_t off=uint64_t(b[10])|uint64_t(b[11])<<8|uint64_t(b[12])<<16|uint64_t(b[13])<<24;
         bool listed=false;for(uint64_t c:CastFilters)listed|=c==off;
         CHECK(off==offs[i]&&listed&&b[27]==0xe8);}}
    // the pinned build still checks as before (its calls, thunks and pins), and the Xbox table is refused there
    {PinnedImage p;CHECK(!verify(p.sampler).empty());p.lay();
     const std::string why=verify(p.sampler);if(!why.empty())std::printf("pinned: %s\n",why.c_str());
     CHECK(why.empty());
     PinnedImage q;q.lay();q.call(BuildParentCall,FilterIgnorePlayer);CHECK(!verify(q.sampler).empty());
     PinnedImage r;r.lay();r.call(CollFilterCall,IgnoreParent);CHECK(!verify(r.sampler).empty());}
    // the Xbox cast detour's rule: the fed mode's own filters only (at +0x1578, +0x16C8, +0x1730), nothing else
    {Published p;p.set(0x7000,0x5000,0x6000,1000);
     CHECK(castModeOf(p,0x7000+0x1578)==0x7000&&castModeOf(p,0x7000+0x16c8)==0x7000&&castModeOf(p,0x7000+0x1730)==0x7000);
     CHECK(castModeOf(p,0x7000+0x1579)==0&&castModeOf(p,0x7000)==0&&castModeOf(p,0x8000+0x1578)==0&&castModeOf(p,0x1578)==0);
     Published none;CHECK(castModeOf(none,0x1578)==0&&castModeOf(none,0)==0);   // no fed mode: no cast is ours
     // and the porter and the freshness still decide (the detour passes the mode's player)
     CHECK(ignoreTreeFor(p,0x5000,true,1100)&&!ignoreTreeFor(p,0x5001,true,1100)&&!ignoreTreeFor(p,0x5000,true,1400));}
    // the parent ignore: the pinned build's one function; the Xbox build's append of vehicle+0x38, then the sort of the list
    {FakeFilter f;auto o=f.ops(false);
     CHECK(ignoreParentTree(o,0x6000,0x9000)&&f.log==std::vector<std::string>({"whole 24576 36864"}));
     FakeFilter g;g.items={1,2};auto x=g.ops(true);
     CHECK(ignoreParentTree(x,0x6000,0x9000));
     CHECK(g.log.size()==2&&g.log[0]=="append 36864 "+std::to_string(0x6000+0x38));      // the entity tree at +0x38
     CHECK(g.log[1]=="sort 262144 "+std::to_string(0x40000+8*3));                          // the list as it is after the append: 3 items
     FakeFilter h;auto n=h.ops(true);CHECK(!ignoreParentTree(n,0,0x9000)&&!ignoreParentTree(n,0x6000,0)&&h.log.empty());
     FakeFilter k;auto m=k.ops(true);m.sort=nullptr;CHECK(!ignoreParentTree(m,0x6000,0x9000)&&k.log.empty());}
    // the feeder
    {CameraGame g;auto a=g.api();Published pub;Feeder f;std::string why;
     CHECK(f.feed(5,6,2,at(0,0,0),a,pub,1000,why)&&f.active()&&g.writes==1&&g.last.parameter==0x2b&&pub.vehicle.load()==6);
     CHECK(f.feed(5,6,2,at(1,0,0),a,pub,1100,why)&&g.writes==2&&g.modeCalls==1);   // the mode is kept while it is still the porter's
     CHECK(std::fabs(g.last.base[0]-2)<1e-3&&std::fabs(g.last.base[1]-(-1))<1e-3&&std::fabs(g.last.base[2]-2)<1e-3);
     g.still=false;CHECK(f.feed(5,6,2,at(1,0,0),a,pub,1200,why)&&g.modeCalls==2&&f.counters().modeLost==1);
     f.stop(pub);CHECK(!f.active()&&pub.vehicle.load()==0&&!ignoreTreeFor(pub,5,true,1210));
     // a kind without a camera still publishes the vehicle for the collision filter
     g.still=true;CHECK(!f.feed(5,6,0,at(0,0,0),a,pub,1300,why)&&pub.vehicle.load()==6&&!why.empty());
     // no mode: nothing fed, nothing published
     CameraGame h;h.mode=0;auto b=h.api();Published p2;Feeder g2;CHECK(!g2.feed(5,6,2,at(0,0,0),b,p2,1000,why)&&p2.vehicle.load()==0);
     // a failed write ends the feed for this ride and clears the detours
     CameraGame w;w.failWrite=true;auto c=w.api();Published p3;Feeder f3;CHECK(!f3.feed(5,6,2,at(0,0,0),c,p3,1000,why)&&p3.vehicle.load()==0&&f3.counters().writeFailures==1);
     w.failWrite=false;CHECK(!f3.feed(5,6,2,at(0,0,0),c,p3,1100,why)&&w.writes==0);
     CHECK(f3.feed(5,7,2,at(0,0,0),c,p3,1200,why));}   // another vehicle: a fresh try
    return failures?1:0;
}
