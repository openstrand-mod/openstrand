#include "train.h"
#include <algorithm>
#include <cmath>
namespace mod::train {
namespace {
constexpr double Step=.4;                                    // a place of the way every so far
Vec3 less(const Vec3& a,const Vec3& b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
double len(const Vec3& v){return std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);}
Vec3 unit(const Vec3& v,const Vec3& other){const double l=len(v);return l>1e-6?Vec3{v[0]/l,v[1]/l,v[2]/l}:other;}
}
// So far back along the way it came: the newest place first.
Vec3 Train::behind(double metres) const {
    for(size_t i=0;i+1<way_.size();++i){const auto d=less(way_[i+1],way_[i]);const double l=len(d);if(metres<=l||i+2==way_.size()){const double u=l>1e-9?metres/l:0;return {way_[i][0]+d[0]*u,way_[i][1]+d[1]*u,way_[i][2]+d[2]*u};}metres-=l;}
    return way_.empty()?Vec3{}:way_.front();}
void Train::step(double dt,const Vec3& at,const Vec3& nose,unsigned count,double hitch){
    count=std::min(count,Most);const double all=hitch+count*Pitch+8;
    // The first look, another train, or it was put somewhere else: the wagons stand in line behind it.
    const double far=way_.empty()?0:len(less(at,way_.front()));
    if(way_.empty()||wagons_.size()!=count||far>1000*dt+30){way_.clear();for(double m=0;m<=all;m+=Step*4)way_.push_back({at[0]-nose[0]*m,at[1]-nose[1]*m,at[2]-nose[2]*m});wagons_.assign(count,Place());swings_.assign(count,0);speed_=0;}
    else if(dt>0)speed_+=(far/dt-speed_)*(1-std::exp(-dt*4));
    way_.front()=at;if(way_.size()<2||len(less(way_[0],way_[1]))>=Step)way_.push_front(at);
    double sum=0;for(size_t i=0;i+1<way_.size();++i){sum+=len(less(way_[i],way_[i+1]));if(sum>all){way_.resize(i+2);break;}}
    for(unsigned i=0;i<count;++i){auto& w=wagons_[i];if(!w.held)continue;
        const double d=hitch+i*Pitch;const Vec3 a=behind(d),m=behind(d+Length/2),b=behind(d+Length);const Vec3 ahead=unit(less(a,b),w.ahead);
        w.ahead=ahead;w.at={(a[0]+b[0])/2,(a[1]+b[1])/2,(a[2]+b[2])/2+Floats};
        // How hard it is pulled round there: the way's turn over its length, at this speed.
        const Vec3 u=unit(less(a,m),ahead),v=unit(less(m,b),ahead);const double turn=std::acos(std::clamp(u[0]*v[0]+u[1]*v[1]+u[2]*v[2],-1.,1.)),pull=speed_>Slow?speed_*speed_*turn/(Length/2):0;
        swings_[i]=pull>Holds?swings_[i]+dt:0;
        if(swings_[i]>LetsGoS){for(unsigned k=i;k<count;++k)if(wagons_[k].held){const double e=hitch+k*Pitch;const Vec3 x=behind(e),y=behind(e+Length);if(k>i){wagons_[k].ahead=unit(less(x,y),wagons_[k].ahead);wagons_[k].at={(x[0]+y[0])/2,(x[1]+y[1])/2,(x[2]+y[2])/2+Floats};}wagons_[k].held=false;}
            break;}}}
}
