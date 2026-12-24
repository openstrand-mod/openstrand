// A round of another player's, judged where it lands (shothit.h).
#include "shothit.h"
#include "../common/test_support.h"
#include <cmath>
#include <string>
using namespace mod::shothit;using mod::hostiledmg::Budget;
int main(){
    const auto open=[](const Vec3&,const Vec3&){return true;};
    Facts f;f.on=f.foe=true;f.hitCap=100;f.budget=450;
    const Vec3 shooter{0,0,0};auto round=[&](const Vec3& to,uint8_t weapon=1){Round r;r.from={.3,0,1.4};r.shooter=shooter;r.weapon=weapon;Vec3 w{to[0]-r.from[0],to[1]-r.from[1],to[2]-r.from[2]};const double l=std::sqrt(w[0]*w[0]+w[1]*w[1]+w[2]*w[2]);for(size_t i=0;i<3;++i)r.way[i]=w[i]/l;return r;};
    // He stands still, 40 m off: his chest is hit, a metre beside him is not, over his head neither.
    {Trail t;for(int i=0;i<=20;++i)t.put(1000+i*50,{0,40,0},false);Budget b;
     const auto v=judge(round({0,40,1.2}),t,f,b,2000,open);CHECK(v.why==Why::Hit&&v.blood==50&&v.metres<.05&&std::fabs(v.along-40)<.1);
     CHECK(judge(round({1.2,40,1.2}),t,f,b,2000,open).why==Why::Beside&&judge(round({.5,40,1.2}),t,f,b,2000,open).why==Why::Hit&&judge(round({0,40,2.9}),t,f,b,2000,open).why==Why::Beside);
     CHECK(judge(round({0,-40,1.2}),t,f,b,2000,open).why==Why::Beside);                                                             // fired the other way
     CHECK(judge(round({0,40,1.2}),t,f,b,2000,[](const Vec3&,const Vec3&){return false;}).why==Why::Wall);}
    // He runs: 5 m a second to the east. The shooter saw him 300 ms ago and aimed at that: hit. Two seconds ago: not any more, and nobody hits what he has not reached yet.
    {Trail t;for(int i=0;i<=60;++i)t.put(i*50.,{i*.25,40,0},false);const double now=3000;
     for(const auto& [ago,why]:{std::pair{0.,Why::Hit},{300.,Why::Hit},{700.,Why::Hit},{2000.,Why::Beside},{-600.,Why::Beside}}){Budget b;CHECK(judge(round({(now-ago)*.005,40,1.2}),t,f,b,now,open).why==why);}
     // Between two of his places as well, though they are half a second apart.
     Trail far;far.put(0,{0,40,0},false);far.put(400,{4,40,0},false);Budget b;CHECK(judge(round({2,40,1}),far,f,b,410,open).why==Why::Hit);
     // Put somewhere else he was not in between.
     Trail put;put.put(0,{0,40,0},false);put.put(50,{30,40,0},false);CHECK(judge(round({15,40,1}),put,f,b,60,open).why==Why::Beside&&judge(round({30,40,1}),put,f,b,60,open).why==Why::Hit);}
    // Crouched he is lower: over the wall they fire at nothing.
    {Trail t;for(int i=0;i<=20;++i)t.put(i*50,{0,40,0},true);Budget b;CHECK(judge(round({0,40,1.9}),t,f,b,1000,open).why==Why::Beside&&judge(round({0,40,1}),t,f,b,1000,open).why==Why::Hit);}
    // From right above, and at his feet.
    {Trail t;t.put(0,{0,0,0},false);Round r;r.from={0,.1,30};r.way={0,0,-1};r.weapon=27;r.shooter=Vec3{0,0,28.6};Budget b;const auto v=judge(r,t,f,b,10,open);CHECK(v.why==Why::Hit&&v.blood==90&&v.metres<.2);}
    // Who may not be hit, and by what.
    {Trail t;t.put(0,{0,40,0},false);Budget b;const auto r=round({0,40,1.2});auto g=f;g.on=false;CHECK(judge(r,t,g,b,10,open).why==Why::Off);g=f;g.foe=false;CHECK(judge(r,t,g,b,10,open).why==Why::Mate);g=f;g.safe=true;CHECK(judge(r,t,g,b,10,open).why==Why::Safe);
     g=f;g.shooterSafe=true;CHECK(judge(r,t,g,b,10,open).why==Why::Safe);CHECK(judge(round({0,40,1.2},22),t,f,b,10,open).why==Why::Harmless&&judge(round({0,40,1.2},200),t,f,b,10,open).why==Why::Harmless);
     auto away=r;away.shooter=Vec3{0,30,0};CHECK(judge(away,t,f,b,10,open).why==Why::NotThere);away.shooter.reset();CHECK(judge(away,t,f,b,10,open).why==Why::NotThere);   // a round out of nowhere
     auto bad=r;bad.way={0,3,0};CHECK(judge(bad,t,f,b,10,open).why==Why::NotThere);bad.way={NAN,1,0};CHECK(judge(bad,t,f,b,10,open).why==Why::NotThere);CHECK(judge(r,Trail(),f,b,10,open).why==Why::NotThere);}
    // No faster than the limit: 450 a second, 100 a round.
    {Trail t;t.put(0,{0,40,0},false);Budget b;float sum=0;for(int i=0;i<40;++i)sum+=judge(round({0,40,1.2}),t,f,b,10+i,open).blood;CHECK(sum==450);CHECK(judge(round({0,40,1.2}),t,f,b,60,open).why==Why::Spent);t.put(1190,{0,40,0},false);CHECK(judge(round({0,40,1.2}),t,f,b,1200,open).why==Why::Hit);
     {auto e=f;e.each=20;Budget q;CHECK(judge(round({0,40,1.2}),t,e,q,1200,open).blood==20&&judge(round({0,40,1.2},22),t,e,q,1200,open).why==Why::Harmless);}
     auto g=f;g.hitCap=30;Budget c;CHECK(judge(round({0,40,1.2}),t,g,c,10,open).blood==30);}
    for(int w=0;w<256;++w)CHECK(blood(uint8_t(w))>=0&&blood(uint8_t(w))<=100);
    CHECK(blood(0)==0&&blood(5)==0&&std::string(name(Why::Wall))=="behind something");
    if(failures)return 1;
    std::puts("shot hits: ok");return 0;}
