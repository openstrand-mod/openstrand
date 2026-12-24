#pragma once
// The tar that rises, as it is seen (jobs.h Tar, docs/design/wild.md): the game's own sea of tar, with its waves. The game keeps one for the world, for
// its fights and for scenes of its story: a ball, and all ground that lies in it is tar (game_offsets.md "The sea of tar"). Here the ball follows the
// player, its top as high as the tar stands, and is so large that the top is nearly flat. What a timed event of the story writes for it each frame, this
// writes. Pure but for the writes it is given.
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
constexpr double Rim=.9667,Deep=.95;                    // of the radius: there the tar begins, there it is as deep as it gets
constexpr double Wide=420;                              // the ball: at its rim it slopes by 1 in 40 ten metres from him, and is 6 m thick
constexpr double InS=2.5,OutS=2;                        // so long until it is all there, and gone
struct Ball { Vec3 middle{};double radius=0; };
// So that it stands at that height under him.
inline Ball ball(const Vec3& at,double level,double radius=Wide){return {{at[0],at[1],level-radius*Rim},radius};}
// How high it stands somewhere else.
inline double levelAt(const Ball& b,double x,double y){const double r=b.radius*Rim,d=std::hypot(x-b.middle[0],y-b.middle[1]);return d>=r?-1e9:b.middle[2]+std::sqrt(r*r-d*d);}
class Sea {
public:
    // One frame. level: how high it stands, nothing for none; write(offset, bytes, size). True while there is any.
    template<class Write> bool step(double dt,const std::optional<double>& level,const Vec3& at,double radius,double most,Write write){
        if(level){ball_=ball(at,*level,radius);weight_=std::min(most,weight_+dt*most/InS);}
        else{if(!told_)return false;weight_=std::max(0.,weight_-dt/OutS);}
        const bool on=weight_>0;const uint8_t yes=1,is=on?1:0;const float share=on?1.f:0.f,w=float(weight_),r=on?float(ball_.radius):0.f;
        write(Watcher,at.data(),24);write(Middle,ball_.middle.data(),24);write(Radius,&r,4);write(Weight,&w,4);write(Share,&share,4);
        if(is!=uint8_t(told_)){write(Told,&is,1);write(Changed,&yes,1);told_=on;}
        write(Area,ball_.middle.data(),24);write(AreaRadius,&r,4);
        return on;}
    bool on() const {return told_;}
    const Ball& where() const {return ball_;}
    void forget(){*this=Sea();}                            // the world it was laid in is gone
private:
    Ball ball_{};double weight_=0;bool told_=false;
};
}
