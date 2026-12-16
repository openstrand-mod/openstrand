// Poses on character bodies (charpose.h) against a fake hook: the pose goes to the character body and not to the double, a
// body on Sam's own skeleton is registered at once with the identity rig, any other body only after its latch, with the
// latched frame and the fit made from it, a failed latch leaves the body shown and unposed with one log line, a body is
// taken out of the hook when it goes (before its entity is freed), and a body with no pose for the wait is said once.
// Each protection has a MUTANT_CHARPOSE_* macro this test must fail on (Makefile charpose-test). The latch and ratios follow
// Stranded Together's recorded bodies (TrollTaylor/stranded-together@781ee2a, docs/real-partner-body.md), used with permission.
#define TEST_LABEL "charpose"
#include "charpose.h"
#include <cmath>
#include <cstdio>
#include "../common/test_support.h"
using namespace mod;using namespace mod::charpose;
namespace {
constexpr unsigned J=77;
std::vector<std::string> names(){std::vector<std::string> v;for(unsigned i=0;i<J;++i)v.push_back("JNT_"+std::to_string(i));return v;}
bool near(float a,float b,float e=1e-3f){return std::fabs(a-b)<=e;}
charfit::Frame frame(float pelvis){
    charfit::Frame f(J);
    for(unsigned i=1;i<J;++i)f[i].t={0.f,0.f,0.1f};
    f[1].t={0.f,0.f,pelvis};
    for(unsigned k:{62u,63u,67u,68u})f[k].t={0.f,0.f,pelvis*0.829f/2};
    return f;}
struct Seen {animpose::Registration r;charfit::Frame latch;bool hasLatch=false;};
struct Hooked {
    std::vector<Seen> added;std::vector<uint64_t> removed;std::vector<std::string> log;
    bool full=false,drains=true;float pelvis=0.975f;unsigned reads=0;uint64_t w=0,rf=0;
    Api api(){
        Api a;
        a.add=[this](const animpose::Registration& r){if(full)return false;Seen s;s.r=r;s.r.latch=nullptr;if(r.latch){s.latch=*r.latch;s.hasLatch=true;}added.push_back(s);return true;};
        a.remove=[this](uint64_t m){removed.push_back(m);return drains;};
        a.readLocal=[this](const Target&,charfit::Frame& f){++reads;f=frame(pelvis);return true;};
        a.names=[](const Target&,std::vector<std::string>& n){n=names();return true;};
        a.counts=[this](uint64_t,uint64_t& x,uint64_t& y){x=w;y=rf;};
        a.log=[this](const std::string& s){log.push_back(s);};
        return a;}
    size_t said(const char* part) const {size_t n=0;for(auto& l:log)if(l.find(part)!=std::string::npos)++n;return n;}
};
Target tg(uint64_t e){Target t;t.entity=e;t.model=e+0x100;t.skeleton=0x9000+(e&0xf);t.joints=J;return t;}
Player player(uint64_t id,uint64_t body,bool same,uint64_t other=0x77,bool posed=true){Player p;p.player=id;p.body=tg(body);p.other=tg(other);p.sameSkeleton=same;p.posed=posed;return p;}
}
int main(){
    const auto sam=names();
    // ---- a body on Sam's own skeleton: in the hook at once, identity rig, ratio 1, no latch; the double is never given the pose
    {
        Hooked g;Settings s;Poser p(g.api(),s);
        p.tick(1000,{player(5,0xA0,true)},sam);
        CHECK(g.added.size()==1);
        if(!g.added.empty()){const auto& r=g.added[0].r;
            CHECK(r.entity==0xA0&&r.model==0xA0+0x100);                       // the body's, not the double's (0x77)
            CHECK(!g.added[0].hasLatch&&near(r.fit.ratio,1.f));
            bool id=r.rig.map.size()==J;for(unsigned i=0;i<J&&id;++i)id=r.rig.map[i]==int(i);CHECK(id);}
        CHECK(p.registered(5)&&p.mode(5)==Mode::Identity&&g.reads==0);
        for(const auto& a:g.added)CHECK(a.r.entity!=0x77);
    }
    // ---- another skeleton: the latch first (ten frames), then the fit and the latched frame go in together
    {
        Hooked g;Settings s;Poser p(g.api(),s);g.pelvis=0.975f;
        auto wide=[&]{auto w=player(5,0xA0,false);w.armSpreadDeg=14.f;return w;};   // Deadman's arm spread goes in with the fit
        for(unsigned i=0;i<9;++i){p.tick(1000+i*16,{wide()},sam);CHECK(g.added.empty()&&!p.registered(5)&&p.mode(5)==Mode::Latching);}
        p.tick(1200,{wide()},sam);
        CHECK(g.added.size()==1&&p.registered(5)&&p.mode(5)==Mode::Fitted);
        // The registration another model takes to stand in the same pose (the exo carrier): the body's, with its latched frame.
        {auto reg=p.registration(5);CHECK(reg&&reg->entity==0xA0&&reg->latch&&reg->latch->size()==J&&near((*reg->latch)[1].t[2],0.975f)&&!p.registration(6));}
        if(!g.added.empty()){const auto& a=g.added[0];
            CHECK(a.hasLatch&&a.latch.size()==J&&near(a.latch[1].t[2],0.975f));
            CHECK(near(a.r.fit.ratio,0.975f)&&a.r.entity==0xA0&&near(a.r.fit.armSpreadDeg,14.f));}
        p.tick(1300,{player(5,0xA0,false)},sam);CHECK(g.added.size()==1);   // not again
        CHECK(g.said("latched over 10 frames")==1);
        // latch frames are a setting
        Hooked h;Settings s3;s3.params.latchFrames=3;Poser q(h.api(),s3);
        for(unsigned i=0;i<2;++i)q.tick(10+i,{player(6,0xB0,false)},sam);
        CHECK(h.added.empty());q.tick(20,{player(6,0xB0,false)},sam);CHECK(h.added.size()==1);
    }
    // ---- a latch that fails: shown, unposed, said once
    {
        Hooked g;Settings s;Poser p(g.api(),s);g.pelvis=0.2f;   // never a plausible hips length
        for(unsigned i=0;i<200;++i)p.tick(1000+i*16,{player(5,0xA0,false)},sam);
        CHECK(g.added.empty()&&!p.registered(5)&&p.mode(5)==Mode::Unposed);
        CHECK(g.said("could not be latched")==1);
    }
    // ---- the table is full: unposed meanwhile, said once, tried again after a second
    {
        Hooked g;Settings s;Poser p(g.api(),s);g.full=true;
        p.tick(1000,{player(5,0xA0,true)},sam);p.tick(1500,{player(5,0xA0,true)},sam);p.tick(2100,{player(5,0xA0,true)},sam);
        CHECK(g.added.empty()&&!p.registered(5)&&g.said("table")==1&&p.status().find("table full")!=std::string::npos);
        g.full=false;p.tick(3200,{player(5,0xA0,true)},sam);CHECK(g.added.size()==1&&p.registered(5)&&p.mode(5)==Mode::Identity);
    }
    // ---- the body goes: out of the hook (its model), and the double is not touched
    {
        Hooked g;Settings s;Poser p(g.api(),s);
        p.tick(1000,{player(5,0xA0,true)},sam);
        p.tick(1100,{},sam);
        CHECK(g.removed==std::vector<uint64_t>{0xA0+0x100}&&!p.registered(5)&&p.size()==0);
        // another entity takes the player's place: the old one out, the new one in
        p.tick(1200,{player(5,0xA0,true)},sam);p.tick(1300,{player(5,0xC0,true)},sam);
        CHECK(g.removed.size()==2&&g.removed[1]==0xA0+0x100&&g.added.size()==3&&g.added[2].r.entity==0xC0);
        // detach before the entity is freed: out first, drained or not is reported
        g.drains=false;CHECK(!p.detach(0xC0)&&g.removed.size()==3&&g.removed[2]==0xC0+0x100&&p.size()==0);
        g.drains=true;CHECK(p.detach(0xD0));   // not ours: nothing to do
        p.tick(1400,{player(5,0xA0,true),player(6,0xB0,true)},sam);p.forget();
        CHECK(p.size()==0&&g.removed.size()==5);
    }
    // ---- a hidden body is out of the hook, with its latch kept; shown again it goes back in without a new latch
    {
        Hooked g;Settings s;Poser p(g.api(),s);
        for(unsigned i=0;i<10;++i)p.tick(1000+i*16,{player(5,0xA0,false)},sam);
        CHECK(g.added.size()==1&&g.reads==10);
        auto hide=player(5,0xA0,false);hide.shown=false;
        p.tick(1500,{hide},sam);CHECK(!p.registered(5)&&g.removed.size()==1&&p.size()==1&&p.mode(5)==Mode::Fitted);
        p.tick(1600,{hide},sam);CHECK(g.removed.size()==1&&g.added.size()==1);   // nothing is written while hidden, nothing more to remove
        p.tick(1700,{player(5,0xA0,false)},sam);
        CHECK(p.registered(5)&&g.added.size()==2&&g.reads==10&&g.added[1].hasLatch&&near(g.added[1].latch[1].t[2],0.975f)&&near(g.added[1].r.fit.ratio,0.975f));
    }
    // ---- a player with no body shown (the double is shown) is not registered here
    {
        Hooked g;Settings s;Poser p(g.api(),s);
        p.tick(1000,{player(5,0,true)},sam);
        CHECK(g.added.empty()&&p.size()==0);
    }
    // ---- no pose for the wait: said once; a pose in time: not said
    {
        Hooked g;Settings s;Poser p(g.api(),s);
        for(uint64_t t=1000;t<9000;t+=100)p.tick(t,{player(5,0xA0,true,0x77,false)},sam);
        CHECK(g.said("no pose")==1);
        Hooked h;Poser q(h.api(),s);
        q.tick(1000,{player(5,0xA0,true,0x77,false)},sam);
        for(uint64_t t=1100;t<9000;t+=100)q.tick(t,{player(5,0xA0,true,0x77,t>1500)},sam);
        CHECK(h.said("no pose")==0);
    }
    // ---- the status line: mode, poses, refused, latch, ratio
    {
        Hooked g;Settings s;Poser p(g.api(),s);g.w=123;g.rf=4;
        p.tick(1000,{player(5,0xA0,true)},sam);
        const auto t=p.status();
        CHECK(t.find("player 5 identity poses 123 refused 4")!=std::string::npos&&t.find("ratio 1")!=std::string::npos);
    }
    if(failures){std::fprintf(stderr,"charpose: %u failures\n",failures);return 1;}
    std::puts("charpose test ok");
    return 0;
}
