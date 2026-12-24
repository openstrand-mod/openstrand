// How much light there is in the open world (ambience.h): the cycle's share taken times the amount, whatever was blended before. Each MUTANT_AMBIENCE_* build must fail.
#include "ambience.h"
#include "../common/test_support.h"
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>
using namespace mod;using namespace mod::ambience;
namespace {
constexpr size_t Size=0x900;
struct State { std::vector<float> f=std::vector<float>(Size/4,0);uint8_t* bytes(){return reinterpret_cast<uint8_t*>(f.data());} };
bool light(size_t at){for(auto& x:Fields)if(x.part!=Ground&&at>=x.at&&at<size_t(x.at)+4*x.count)return true;return false;}
bool floor(size_t at){for(auto& x:Fields)if(x.part==Ground&&at>=x.at&&at<size_t(x.at)+4*x.count)return true;return false;}
// As the game blends one of its cycles into the state.
void blend(State& s,const std::vector<float>& cycle,float w){for(size_t i=0;i<s.f.size();++i)s.f[i]+=(cycle[i]-s.f[i])*w;}
void game(State& s,const std::vector<float>& cycle,float w,float amount,uint16_t parts=All){float was[Floats];take(s.bytes(),was);blend(s,cycle,w);dim(s.bytes(),was,w,Share{amount},parts);}
bool near(float a,float b){return std::fabs(a-b)<=1e-4f*(1+std::fabs(b));}
}
int main(){
    size_t n=0;uint16_t last=0;for(auto& x:Fields){CHECK(x.at%4==0&&x.at+4u*x.count<=Size&&x.count&&x.at>=last);last=uint16_t(x.at+4*x.count);n+=x.count;}CHECK(n==Floats);   // in order, none twice
    std::vector<float> noon(Size/4),storm(Size/4),mist(Size/4);for(size_t i=0;i<noon.size();++i){noon[i]=1+float(i%17);storm[i]=.25f*float(i%11);mist[i]=3-float(i%5);}
    // The hour's cycle, then two of the weather's in part: the light is the game's own times the amount, all other numbers are the game's own.
    for(float amount:{0.f,.03f,.5f,.99f,1.f}){State own,s;blend(own,noon,1);blend(own,storm,.35f);blend(own,mist,.6f);game(s,noon,1,amount);game(s,storm,.35f,amount);game(s,mist,.6f,amount);
        for(size_t i=0;i<s.f.size();++i)CHECK(near(s.f[i],light(4*i)?own.f[i]*amount:own.f[i]));}
    // A state that begins with whatever was there, and a cycle that counts for nothing.
    {State s;for(auto& v:s.f)v=std::numeric_limits<float>::quiet_NaN();float was[Floats];take(s.bytes(),was);s.f=noon;dim(s.bytes(),was,1,Share{.5f});for(size_t i=0;i<s.f.size();++i)CHECK(near(s.f[i],light(4*i)?noon[i]*.5f:noon[i]));
     const auto before=s.f;game(s,storm,0,.5f);CHECK(s.f==before);}
    // Only some of it; no amount that is none.
    {State s;game(s,noon,1,.5f,Still|Mist);for(size_t i=0;i<s.f.size();++i){const size_t at=4*i;const bool some=at==0x51c||(at>=0x6a0&&at<0x6ac);CHECK(near(s.f[i],some?noon[i]*.5f:noon[i]));}
     for(float bad:{-1.f,2.f,std::numeric_limits<float>::quiet_NaN()}){State t;game(t,noon,1,bad);CHECK(t.f==noon);}}
    // A colour: of the sun before the air and of the glowing mist each of the three, of everything else nothing.
    {Share gold{.5f,3,{1.5f,1,.4f}};CHECK(gold.sound()&&!gold.whole()&&Share{}.whole()&&!(Share{1,1,{-1,1,1}}).sound()&&!(Share{1,99,{1,1,1}}).sound()&&!(Share{1,1,{1,1,std::numeric_limits<float>::quiet_NaN()}}).sound());
     State s;float was[Floats];take(s.bytes(),was);blend(s,noon,1);dim(s.bytes(),was,1,gold);for(size_t i=0;i<s.f.size();++i){const size_t at=4*i;const float k=at>=0x5e0&&at<0x5ec?gold.tint[(at-0x5e0)/4]:at>=0x6a0&&at<0x6ac?gold.tint[(at-0x6a0)/4]:1;CHECK(near(s.f[i],light(at)?noon[i]*.5f*k:floor(at)?noon[i]*3:noon[i]));}
     State t;take(t.bytes(),was);blend(t,noon,1);dim(t.bytes(),was,1,Share{1,1,{1,1,2}});for(size_t i=0;i<t.f.size();++i)CHECK(near(t.f[i],4*i==0x5e8||4*i==0x6a8?noon[i]*2:noon[i]));}
    // The sun somewhere else, the short way round.
    {State s;const auto put=[&](float h,float a){s.f[Height/4]=h;s.f[Side/4]=a;};put(30,-160);stand(s.bytes(),10,170,.5f);CHECK(near(s.f[Height/4],20)&&near(s.f[Side/4],-175));put(30,-160);stand(s.bytes(),6,-160,1);CHECK(s.f[Height/4]==6&&s.f[Side/4]==-160);
     put(30,-160);for(float bad:{0.f,-1.f,2.f}){stand(s.bytes(),6,0,bad);CHECK(s.f[Height/4]==30);}stand(s.bytes(),600,0,1);CHECK(s.f[Height/4]==30);}
    if(failures)return 1;
    std::puts("PASS: less light in the world, whatever its cycles");return 0;
}
