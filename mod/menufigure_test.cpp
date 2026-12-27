// The figure of the cargo menu (menufigure.h): reading the scene from memory laid out like the game's, when the figure stands, and
// hiding its top parts and giving them back.
#include "menufigure.h"
#include "gamelayout.h"
#include "../common/test_support.h"
#include <cstring>
#include <optional>
using namespace mod::menufigure;
namespace {
constexpr uint64_t Image=0x140000000,Work=0x20000000,Body=0x20010000,Porter=0x20020000;
struct MenuScene {
    // Three small blocks far apart, each a window of the shared fake memory; everything else cannot be read.
    testsup::FlatMemory global{Image+WorkGlobal,8},work{Work,Block},body{Body,mod::game::Entity::Flags+8};
    testsup::FlatMemory& at(uint64_t a){return a>=Body&&a<Body+body.bytes.size()?body:a>=Work&&a<Work+work.bytes.size()?work:global;}
    template<class T> void put(uint64_t a,T v){at(a).put(a,v);}
    mod::discovery::Sampler sampler{[this](uint64_t a,void* out,size_t n){return at(a).read(a,out,n);},Image};
    MenuScene(int state,int kind,bool awake=true){
        put(Image+WorkGlobal,Work);put(Work+Kind,int32_t(kind));put(Work+KindAsked,int32_t(kind));put(Work+State,int32_t(state));put(Work+Player,Porter);
        put(Work+Figure,Body);put(Work+FigureRef,Body+RefToEntity);put(Body,uint64_t(Image+FigureVtable));put(Body+mod::game::Entity::Flags,awake?uint64_t(0):FlagSleeping);}
};
void scene(){
    for(int state=0;state<=7;++state){MenuScene m(state,0);const auto s=read(m.sampler);REQUIRE(s.ok);CHECK(s.state==state&&s.figure==Body&&s.player==Porter&&s.awake);
        CHECK(stands(s,Porter)==(state>=3&&state<=5));CHECK(!stands(s,Porter+8)&&!stands(s,0));}
    // It sleeps while nothing is open; when it is woken it may still read asleep for a tick.
    {MenuScene m(5,0,false);CHECK(!stands(read(m.sampler),Porter));}{MenuScene m(3,0,false);CHECK(stands(read(m.sampler),Porter));}
    // The terminal's cargo pages are other kinds of the same menu; the private room's previews show Sam's own clothes.
    for(int kind:{0,2,5,8}){MenuScene m(5,kind);CHECK(stands(read(m.sampler),Porter));}
    for(int kind:{6,7}){MenuScene m(5,kind);CHECK(!stands(read(m.sampler),Porter));MenuScene n(5,0);n.put(Work+KindAsked,int32_t(kind));CHECK(!stands(read(n.sampler),Porter));}
    // What does not check out is no figure.
    {MenuScene m(5,0);m.put(Body,uint64_t(Image+8));CHECK(!read(m.sampler).ok);}
    {MenuScene m(5,0);m.put(Work+FigureRef,Body);CHECK(!read(m.sampler).ok);}
    {MenuScene m(5,0);m.put(Image+WorkGlobal,uint64_t(0));CHECK(!read(m.sampler).ok&&!stands(read(m.sampler),Porter));}
    {MenuScene m(5,0);m.work.deny(Work+Figure+7,1);CHECK(!read(m.sampler).ok);}
}
// A model of six parts: 0, 2 and 5 at the top, 2 not drawn by the game.
struct Model {
    mod::charlooks::Tree t{{-1,0,-1,2,0,-1},{true,true,false,true,true,true}};int refuse=-1;unsigned calls=0;bool reads=true;
    mod::charlooks::PartsApi api(){return {[this](uint64_t e)->std::optional<mod::charlooks::Tree>{if(e!=Body||!reads)return std::nullopt;return t;},
        [this](uint64_t,unsigned part,bool on){++calls;if(int(part)==refuse)return false;t.shown[part]=on;return true;}};}
};
void hider(){
    const std::vector<bool> was{true,true,false,true,true,true};
    {Model m;Hider h;const auto a=m.api();CHECK(h.hide(Body,a)&&h.figure()==Body&&h.hidden()==2);
     CHECK(!m.t.shown[0]&&!m.t.shown[5]&&m.t.shown[1]&&m.t.shown[3]&&m.calls==2);       // only the top ones that were drawn
     CHECK(h.hide(Body,a)&&m.calls==2&&h.again()==0);
     m.t.shown[5]=true;CHECK(h.hide(Body,a)&&!m.t.shown[5]&&h.again()==1&&h.hidden()==2);   // shown again by the game
     m.t.shown[2]=true;CHECK(h.hide(Body,a)&&!m.t.shown[2]&&h.hidden()==3);
     CHECK(h.show(a)&&h.figure()==0&&m.t.shown[0]&&m.t.shown[5]&&m.t.shown[2]);CHECK(h.show(a));}
    {Model m;Hider h;const auto a=m.api();CHECK(h.hide(Body,a)&&h.show(a)&&m.t.shown==was);}
    // Half done: put back.
    {Model m;m.refuse=5;Hider h;const auto a=m.api();CHECK(!h.hide(Body,a)&&m.t.shown==was&&h.figure()==0);}
    // Cannot be put back now: kept, and tried again.
    {Model m;Hider h;const auto a=m.api();CHECK(h.hide(Body,a));m.reads=false;CHECK(!h.show(a)&&h.figure()==Body);m.reads=true;CHECK(h.show(a)&&m.t.shown==was);}
    // Another model under the same figure: its parts are not the numbers that were kept.
    {Model m;Hider h;const auto a=m.api();CHECK(h.hide(Body,a));m.t.parent.push_back(-1);m.t.shown.push_back(true);CHECK(!h.hide(Body,a)&&m.t.shown[6]);CHECK(!h.show(a));h.forget();CHECK(h.hide(Body,a));}
    {Model m;Hider h;CHECK(!h.hide(0,m.api())&&!h.hide(Body+8,m.api())&&!h.hide(Body,{}));}
}
}
int main(){scene();hider();
    if(failures)return 1;
    std::puts("menufigure: the scene, when the figure stands, hiding and giving back");return 0;}
