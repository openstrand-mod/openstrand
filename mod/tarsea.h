#pragma once
// The tar of a job, as it is seen (jobs.h Tar, docs/design/wild.md): the game's own sea of tar, with its waves and what drifts in them. The game keeps one for
// the world, for its fights and for scenes of its story: a disc of the land, whatever height that has (game_offsets.md "The sea of tar"). What a timed event
// of the story writes for it each frame, this writes. Pure but for the writes it is given.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
namespace mod::tarsea {
using Vec3=std::array<double,3>;
constexpr uint64_t World=0x7bf9a30;                     // the global that points to what keeps it
constexpr uint64_t Watcher=0x6a18,Middle=0x6a30,Area=0x6a48,Share=0x6a88,Radius=0x6a8c,Weight=0x6a90,AreaRadius=0x6a94,Told=0x6aa9,Changed=0x6aac;   // 3 x f64 each up to Share, then f32, then two bytes
constexpr double All=1500,Side=600;                     // so wide where all the land is tar; and where it has a shore: so nearly a straight one
constexpr double Seen=75;                               // it is drawn so much wider than it is
constexpr double InS=2.5,OutS=2;                        // so long until it is all there, and gone
struct Disc { Vec3 middle{};double radius=0; };          // radius: to where it is seen
class Sea {
public:
    // One frame. disc: where it lies, nothing for none; write(offset, bytes, size). True while there is any.
    template<class Write> bool step(double dt,const std::optional<Disc>& disc,const Vec3& watcher,double most,Write write){
        if(disc){disc_=*disc;weight_=std::min(most,weight_+dt*most/InS);}
        else{if(!told_)return false;weight_=std::max(0.,weight_-dt/OutS);}
        const bool on=weight_>0;const uint8_t yes=1,is=on?1:0;const float share=on?1.f:0.f,w=float(weight_),r=on?float(std::max(1.,disc_.radius-Seen)):0.f;
        write(Watcher,watcher.data(),24);write(Middle,disc_.middle.data(),24);write(Radius,&r,4);write(Weight,&w,4);write(Share,&share,4);
        if(is!=uint8_t(told_)){write(Told,&is,1);write(Changed,&yes,1);told_=on;}
        write(Area,disc_.middle.data(),24);write(AreaRadius,&r,4);
        return on;}
    bool on() const {return told_;}
    const Disc& where() const {return disc_;}
    void forget(){*this=Sea();}                            // the world it was laid in is gone
private:
    Disc disc_{};double weight_=0;bool told_=false;
};
// The shore of tar that stands at a height: only one disc can be drawn, so it is the one whose edge is the shore nearest to him, and it lies where the land goes
// under. A little of the land is looked at in every frame; ground(x, y): how high it is there, nothing where none is known.
class Shore {
public:
    static constexpr int Ways=16;
    template<class Ground> std::optional<Disc> step(double dt,const Vec3& at,double level,Ground ground){
        static constexpr double Far[]={3,7,12,19,28,40,56,78,105,140,190};
        const auto here=ground(at[0],at[1]);
        for(int n=0;n<2;++n){next_=(next_+1)%Ways;auto& p=wet_[size_t(next_)];p.reset();const double a=next_*6.283185307179586/Ways,x=std::sin(a),y=std::cos(a);double dry=0;
            for(double d:Far){const auto z=ground(at[0]+x*d,at[1]+y*d);if(!z)continue;if(*z>=level){dry=d;continue;}
                for(int k=0;k<4;++k){const double m=(dry+d)/2;const auto q=ground(at[0]+x*m,at[1]+y*m);if(q&&*q>=level)dry=m;else d=m;}   // where between the two it goes under
                p=std::array<double,2>{at[0]+x*d,at[1]+y*d};break;}}
        if(here&&*here<level){way_.reset();return Disc{at,All};}                       // he stands in it
        double least=1e18;for(auto& p:wet_)if(p)least=std::min(least,std::hypot((*p)[0]-at[0],(*p)[1]-at[1]));
        if(least>1e17){way_.reset();return std::nullopt;}
        double gx=0,gy=0;for(auto& p:wet_)if(p){const double x=(*p)[0]-at[0],y=(*p)[1]-at[1],d=std::max(.5,std::hypot(x,y)),w=1/(d*d*d);gx+=x*w;gy+=y*w;}
        const double l=std::hypot(gx,gy);if(l<1e-12)return Disc{at,All};gx/=l;gy/=l;
        double edge=1e18;for(auto& p:wet_)if(p){const double x=(*p)[0]-at[0],y=(*p)[1]-at[1];if(std::hypot(x,y)<least*2.5+2)edge=std::min(edge,x*gx+y*gy);}
        edge=std::max(.5,edge);const double way=std::atan2(gx,gy);
        if(!way_){way_=way;edge_=edge;}else{const double turn=std::remainder(way-*way_,6.283185307179586);*way_+=std::clamp(turn,-dt*1.2,dt*1.2);edge_+=(edge-edge_)*(1-std::exp(-dt*3));}
        return Disc{{at[0]+std::sin(*way_)*(edge_+Side),at[1]+std::cos(*way_)*(edge_+Side),at[2]},Side};}
    void forget(){*this=Shore();}
private:
    std::array<std::optional<std::array<double,2>>,Ways> wet_{};int next_=0;std::optional<double> way_;double edge_=0;
};
}
