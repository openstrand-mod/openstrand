#include "walk.h"
#include "standin.h"
#include <set>
#include <algorithm>
#include <cstdio>
#include "../common/test_support.h"
using namespace mod::walk;
int main(){
    {   // Recorded animation samples, on the walk's time base (ms from the first available local row).
        ds::Animation a;a.held[2]=4;a.floats[7]=1.5f;auto pay=ds::encodeAnimationPayload(a);std::string h;
        for(auto b:pay){char x[3];std::snprintf(x,3,"%02x",b);h+=x;}
        std::string text="{\"t_us\":500,\"animation\":\""+h+"\"}\n"                      // before any walk: no time base
            "{\"t_us\":1000000,\"local\":{\"available\":true,\"x\":1,\"y\":2,\"z\":3,\"yaw_deg\":0}}\n"
            "{\"t_us\":1250000,\"animation\":\""+h+"\"}\n"
            "{\"t_us\":1300000,\"animation\":\"zz\"}\n"                                       // malformed
            "{\"t_us\":1400000,\"animation\":\""+h.substr(0,h.size()-2)+"\"}\n";             // cut short
        auto r=parseAnimations(text);
        CHECK(r.size()==1&&r[0].first==250&&r[0].second==a);
        CHECK(parseRecording(text).size()==1);   // the walk parser skips the animation rows
    }
    {   // Recording: only available local poses, time from the first row, degrees to radians; replay loops.
        std::string text=
            "{\"t_us\":1000000,\"local\":{\"available\":false},\"remote\":{}}\n"
            "{\"t_us\":2000000,\"local\":{\"available\":true,\"x\":10,\"y\":5,\"z\":20,\"yaw_deg\":90,\"speed\":0},\"remote\":{\"visible\":false}}\n"
            "garbage\n"
            "{\"t_us\":3000000,\"local\":{\"available\":true,\"x\":12,\"y\":5,\"z\":20,\"yaw_deg\":90,\"speed\":2},\"remote\":{\"visible\":true,\"x\":1,\"y\":2,\"z\":3,\"yaw_deg\":4}}\n"
            "{\"t_us\":3000000,\"local\":{\"available\":true,\"x\":99,\"y\":5,\"z\":20,\"yaw_deg\":90}}\n"
            "{\"t_us\": 3500000, \"local\": {\"available\": true, \"x\": 12, \"y\": 5, \"z\": 22, \"yaw_deg\": 0}}\n"
            "{\"t_us\":4000000,\"local\":{\"available\":true,\"x\":12,\"y\":5,\"z\":24,\"yaw_deg\":0}}\n";
        auto rows=parseRecording(text);CHECK(rows.size()==4);   // spaced JSON (Python's json.dumps) parses too
        rows.erase(rows.begin()+2);
        CHECK(rows.size()==3&&rows[0].t==0&&rows[1].t==1000&&rows[2].t==2000&&std::fabs(rows[0].yaw-Pi/2)<1e-9&&rows[1].position[0]==12);
        Replay r(rows);CHECK(r.usable()&&r.span()==2000&&r.first()[0]==10);
        CHECK(std::fabs(r.at(0,r.first()).position[0]-10)<1e-9);   // played where it was recorded
        auto a=r.at(500,{0,0,0});CHECK(std::fabs(a.position[0]-1)<1e-9&&std::fabs(a.velocity[0]-2)<1e-9&&std::fabs(a.yaw-Pi/2)<1e-9);
        auto b=r.at(2500,{100,0,0});CHECK(std::fabs(b.position[0]-101)<1e-9);   // looped
        auto c=r.at(1500,{0,0,0});CHECK(std::fabs(c.position[2]-2)<1e-9&&std::fabs(c.yaw-Pi/4)<1e-9);
    }
    {   // what other players are sent: the controls, without the hands, the wheels and the carts
        ds::Animation a;a.held[3]=1;a.rose[3]=1;a.floats[9]=2.5f;a.handCount=1;a.hands[0].item=5;a.jointCount=2;a.skeleton=40;a.cartCount=1;
        auto x=controlsOnly(a);CHECK(x.held==a.held&&x.rose==a.rose&&x.floats==a.floats&&!x.handCount&&!x.jointCount&&!x.cartCount&&!x.skeleton);
        a.pose={1,2,3};CHECK(controlsOnly(a).pose.empty());
        auto y=controlsAndPose(a);CHECK(y.pose==a.pose&&y.held==a.held&&y.rose==a.rose&&y.floats==a.floats&&!y.handCount&&!y.jointCount&&!y.cartCount&&!y.skeleton);
    }
    {   // the animation cursor: the newest sample not yet sent, each once per loop; an unsent one is offered again
        std::vector<std::pair<double,ds::Animation>> samples(3);samples[0].first=100;samples[1].first=200;samples[2].first=900;
        AnimationCursor c;CHECK(c.due(samples,50,1000)==-1);
        CHECK(c.due(samples,150,1000)==0);CHECK(c.due(samples,160,1000)==0);c.sent(0);CHECK(c.due(samples,170,1000)==-1);
        CHECK(c.due(samples,950,1000)==2);c.sent(2);CHECK(c.due(samples,990,1000)==-1);   // one passed over is not sent late
        CHECK(c.due(samples,1050,1000)==-1);CHECK(c.due(samples,1150,1000)==0);            // the next loop: from the start again
        AnimationCursor none;CHECK(none.due({},100,1000)==-1&&none.due(samples,100,0)==-1);
    }
    {   // a stand-in on its circle: where it starts, how far a speed takes it, which way it faces, and standing still
        CircleWalker w({100,50,-200},10,0);
        auto s=w.step(0,.1);CHECK(std::fabs(s.position[0]-100)<1e-9&&s.position[1]==50&&std::fabs(s.position[2]+190)<1e-9);
        CHECK(s.velocity==std::array<double,3>({0,0,0})&&std::fabs(std::fabs(s.yaw)-Pi)<1e-9&&w.walked()==0);   // standing: faces the centre
        for(int i=0;i<10;++i)s=w.step(1.6,.1);                                                // 1.6 m along a 10 m circle: 0.16 rad
        CHECK(std::fabs(w.walked()-1.6)<1e-9&&std::fabs(s.position[0]-(100+10*std::sin(.16)))<1e-6&&std::fabs(s.position[2]-(-200+10*std::cos(.16)))<1e-6);
        CHECK(std::fabs(std::hypot(s.velocity[0],s.velocity[2])-1.6)<1e-9&&s.velocity[0]>1.5&&!(s.flags&ds::Sprint));
        CHECK(std::fabs(std::sin(s.yaw)*1.6-s.velocity[0])<1e-9&&std::fabs(std::cos(s.yaw)*1.6-s.velocity[2])<1e-9);   // faces the way he walks
        auto walkingYaw=s.yaw;s=w.step(0,.1);CHECK(s.yaw==walkingYaw&&s.velocity[0]==0&&std::fabs(w.walked()-1.6)<1e-9);   // stops: keeps facing
        s=w.step(5.8,1);CHECK((s.flags&ds::Sprint)&&std::fabs(w.walked()-7.4)<1e-9);
        CircleWalker still({1,2,3},0,1);s=still.step(3,1);CHECK(s.position==std::array<double,3>({1,2,3})&&still.walked()==0&&s.velocity[0]==0);
    }
    {   // coop-swarm's dressed stand-ins (standin.h): the same for the same id; 2..5 cases each, not all alike; the backpack
        // always (the cases hang on its copy), a weapon only when asked for; the helper names hashed as gear.h does.
        auto fnv=[](const char* t){uint32_t h=2166136261u;for(;*t;++t){h^=uint8_t(*t);h*=16777619u;}return h;};
        CHECK(mod::gear::fnv("HLP_Backpack")==fnv("HLP_Backpack")&&mod::gear::WeaponHash==fnv("@weapon"));
        std::set<size_t> counts;std::set<uint8_t> weapons;size_t cuffs=0;
        const std::vector<uint32_t> items{mod::standin::Resins,mod::standin::PlainCase};
        for(uint64_t id=1001;id<1030;++id){
            auto c=mod::standin::carries(id,mod::standin::VariedLeast,mod::standin::VariedMost,items);
            CHECK(c==mod::standin::carries(id,2,5,items)&&c.size()>=2&&c.size()<=5);counts.insert(c.size());
            for(auto& e:c)CHECK(e.slot==1&&e.count==1&&(e.hash==mod::standin::Resins||e.hash==mod::standin::PlainCase));
            auto g=mod::standin::wears(id,true),bare=mod::standin::wears(id,false);
            CHECK(g==mod::standin::wears(id,true)&&!g.empty()&&g[0].helper==fnv("HLP_Backpack")&&g.back().helper==mod::gear::WeaponHash&&g.size()==bare.size()+1);
            for(auto& w:bare)CHECK(w.helper!=mod::gear::WeaponHash);
            weapons.insert(g.back().ordinal);cuffs+=bare.size()==2;
        }
        CHECK(counts.size()>=3&&weapons.size()>=4&&cuffs>3&&cuffs<26);
        CHECK(mod::standin::carries(7,3,3,items).size()==3&&mod::standin::carries(7,20,30,items).size()==12&&mod::standin::carries(7,1,2,{}).empty());
    }
    if(!failures)std::puts("walk, replay and stand-in checks passed");
    return failures?1:0;
}
