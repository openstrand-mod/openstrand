#include "picks.h"
#include <algorithm>
#include <cmath>
#include <utility>
namespace mod::picks {
double nearest(const Vec3& a,const Vec3& b,const Vec3& p,double high){
    // In the plane first, where the way is longest; at that point the nearest height of his body.
    const double x=b[0]-a[0],z=b[2]-a[2],y=b[1]-a[1],n=x*x+y*y+z*z;
    double best=1e18;const auto look=[&](double u){
        u=std::clamp(u,0.,1.);const double px=a[0]+x*u,py=a[1]+y*u,pz=a[2]+z*u,dy=p[1]<py?py-p[1]:p[1]>py+high?p[1]-py-high:0;
        best=std::min(best,std::sqrt((p[0]-px)*(p[0]-px)+dy*dy+(p[2]-pz)*(p[2]-pz)));};
    look(0);look(1);
    if(n>1e-9){const double u=((p[0]-a[0])*x+(p[2]-a[2])*z+(p[1]-high/2-a[1])*y)/n;look(u);const double flat=x*x+z*z;if(flat>1e-9)look(((p[0]-a[0])*x+(p[2]-a[2])*z)/flat);}
    return best;}
Id surprise(unsigned index,uint64_t who,unsigned nth){
    static constexpr Id Of[]={Id::Leap,Id::Speed,Id::Shield,Id::Blood,Id::Giant};
    uint64_t h=who*0x9e3779b97f4a7c15ull+uint64_t(index)*0xc2b2ae3d27d4eb4full;h^=h>>29;h*=0xbf58476d1ce4e5b9ull;h^=h>>32;
    return Of[(h+nth*2)%5];}                                                  // two further each time: never the same twice, and every one of them in five
void Picks::begin(std::vector<Thing> t,uint64_t self){*this=Picks();things_=std::move(t);if(things_.size()>PerWord*Words)things_.resize(PerWord*Words);state_.resize(things_.size());self_=self;}
bool Picks::there(unsigned i,uint64_t ms) const {
    if(i>=things_.size())return false;
    const auto& s=state_[i];if(!s.times)return true;
    return things_[i].back&&ms>=s.at+uint64_t(things_[i].back)*1000;}
uint64_t Picks::again(unsigned i,uint64_t ms) const {
    if(i>=things_.size()||!things_[i].back||there(i,ms))return 0;
    return state_[i].at+uint64_t(things_[i].back)*1000-ms;}
Took Picks::take(unsigned i,uint64_t who,uint64_t ms){
    Took t;t.index=i;t.who=who;t.ms=ms;t.gives=things_[i].kind;const unsigned nth=nth_[{who,i}]++;if(t.gives==Id::Surprise)t.gives=surprise(i,who,nth);
#ifndef MUTANT_PICKS_COUNT_TWICE
    if((!things_[i].own||who==self_)&&there(i,ms)){auto& s=state_[i];++s.times;s.at=ms;}   // of two who took it at once the second finds nothing, and has it all the same
#else
    if(!things_[i].own||who==self_){auto& s=state_[i];++s.times;s.at=ms;}
#endif
    if(const auto n=pickkinds::of(t.gives).seconds)has_[who][size_t(t.gives)]=ms+uint64_t(n)*1000;
    return t;}
std::vector<Took> Picks::step(const Vec3& from,const Vec3& to,bool rides,uint64_t ms,double slack){
    std::vector<Took> v;const double reach=(rides?ReachRide:ReachFoot)+slack,high=rides?RideHigh:BodyHigh,wide=reach+high;
    const double x0=std::min(from[0],to[0])-wide,x1=std::max(from[0],to[0])+wide,z0=std::min(from[2],to[2])-wide,z1=std::max(from[2],to[2])+wide;
    for(unsigned i=0;i<things_.size();++i){const auto& p=things_[i].at;if(p[0]<x0||p[0]>x1||p[2]<z0||p[2]>z1||!there(i,ms)||nearest(from,to,p,high)>reach)continue;
        v.push_back(take(i,self_,ms));mine_[i/PerWord]^=uint16_t(1u<<(i%PerWord));dirty_[i/PerWord]=true;}
    return v;}
std::vector<Took> Picks::heard(uint64_t player,uint16_t seq,uint16_t w,uint64_t ms){
    std::vector<Took> v;const unsigned b=blockOf(w);if(player==self_||b*PerWord>=things_.size())return v;
    auto& h=heard_[player];
#ifndef MUTANT_PICKS_OLD_WORDS
    if(h.known[b]&&int16_t(uint16_t(seq-h.seq[b]))<=0)return v;               // an older word than the last one of these
#endif
    const unsigned changed=(h.mask[b]^w)&0x7ffu;h.mask[b]=w&0x7ff;h.seq[b]=seq;h.known[b]=true;
    for(unsigned k=0;k<PerWord;++k)if(changed>>k&1u)if(const unsigned i=b*PerWord+k;i<things_.size())v.push_back(take(i,player,ms));
    return v;}
std::optional<uint16_t> Picks::say(uint64_t ms){
    if(saidAt_&&ms<saidAt_+SayEveryMs)return std::nullopt;
    for(unsigned k=0;k<Words;++k){const unsigned b=(turn_+k)%Words;if(!dirty_[b])continue;   // in turn, so that none of them waits for ever
        dirty_[b]=false;turn_=b+1;saidAt_=ms;
#ifndef MUTANT_PICKS_SAID_ONCE
        again_[b]=ms+SayAgainMs;
#endif
        return word(b,mine_[b]);}
    for(unsigned b=0;b<Words;++b)if(again_[b]&&ms>=again_[b]){again_[b]=0;saidAt_=ms;return word(b,mine_[b]);}
    return std::nullopt;}
unsigned Picks::crystals(int tint) const {unsigned n=0;for(auto& t:things_)n+=t.kind==Id::Crystal&&(tint<0||t.tint==unsigned(tint));return n;}
unsigned Picks::taken(int tint) const {unsigned n=0;for(size_t i=0;i<things_.size();++i)if(things_[i].kind==Id::Crystal&&(tint<0||things_[i].tint==unsigned(tint)))n+=state_[i].times;return n;}
unsigned Picks::found(int tint) const {unsigned n=0;for(size_t i=0;i<things_.size();++i)n+=things_[i].kind==Id::Crystal&&(tint<0||things_[i].tint==unsigned(tint))&&state_[i].times;return n;}
bool Picks::every(int tint) const {for(size_t i=0;i<things_.size();++i)if(things_[i].kind==Id::Crystal&&(tint<0||things_[i].tint==unsigned(tint))&&!state_[i].times)return false;return true;}
bool Picks::endless(int tint) const {for(auto& t:things_)if(t.kind==Id::Crystal&&t.back&&(tint<0||t.tint==unsigned(tint)))return true;return false;}
uint64_t Picks::left(uint64_t player,Id id,uint64_t ms) const {const auto i=has_.find(player);if(i==has_.end())return 0;const auto until=i->second[size_t(id)];return until>ms?until-ms:0;}
std::vector<uint64_t> Picks::having(Id id,uint64_t ms) const {std::vector<uint64_t> v;for(auto& h:has_)if(h.second[size_t(id)]>ms)v.push_back(h.first);return v;}
}
