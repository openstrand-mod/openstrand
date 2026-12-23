#include "../common/utf8.h"
#include "grouppings.h"
#include "../common/hash.h"
#include "nametag.h"
#include <algorithm>
#include <cmath>
namespace mod::grouppings {
uint64_t markId(uint64_t sender,uint32_t serial){
    uint64_t h=common::Fnv64ShortBasis;
    auto mix=[&](uint64_t v,unsigned n){unsigned char b[8];for(unsigned i=0;i<n;++i)b[i]=uint8_t(v>>(8*i));h=common::fnv1a64Bytes(b,n,h);};
    mix(sender,8);mix(serial,4);
#ifndef MUTANT_GROUPPINGS_IDS
    return 0x5047000000000000ull|(h&0xffffffffffffull);
#else
    return 0x4855000000000000ull|(h&0xffffffffffffull);
#endif
}
void Pings::expire(uint64_t now){
#ifndef MUTANT_GROUPPINGS_LIFE
    while(!live_.empty()&&(now<live_.front().since||now-live_.front().since>=ShowMs))live_.pop_front();
#else
    (void)now;
#endif
}
bool Pings::take(uint64_t sender,uint32_t serial,const std::array<double,3>& at,uint64_t now){
    for(double x:at)if(!std::isfinite(x))return false;
    const auto key=std::make_pair(sender,serial);
#ifndef MUTANT_GROUPPINGS_DEDUPE
    if(std::find(seen_.begin(),seen_.end(),key)!=seen_.end())return false;
#endif
    seen_.push_back(key);if(seen_.size()>Remembered)seen_.pop_front();
    expire(now);
    // A sender's newer ping replaces his older one: one place per player, as on the partner's map pin.
    live_.erase(std::remove_if(live_.begin(),live_.end(),[&](const Ping& p){return p.sender==sender;}),live_.end());
    live_.push_back({sender,serial,at,now});
    while(live_.size()>MaxPings)live_.pop_front();
    return true;
}
std::vector<hudmarkers::Mark> Pings::marks(uint64_t now){
    expire(now);std::vector<hudmarkers::Mark> out;
    for(auto it=live_.rbegin();it!=live_.rend()&&out.size()<hudmarkers::MaxMarks;++it){
        hudmarkers::Mark m;m.x=float(it->at[0]);m.y=float(it->at[1]);m.z=float(it->at[2]);m.id=markId(it->sender,it->serial);m.player=it->sender;out.push_back(m);}
    return out;
}
size_t Pings::shown(uint64_t now){expire(now);return live_.size();}
std::optional<uint64_t> likeTarget(const std::array<double,3>& here,const std::vector<Candidate>& all,double range){
    std::optional<uint64_t> best;double bestD=0;
    for(auto& c:all){
        if(!c.shown)continue;
        double d=0;for(int i=0;i<3;++i)d+=(c.at[i]-here[i])*(c.at[i]-here[i]);
        if(!std::isfinite(d))continue;
#ifndef MUTANT_GROUPPINGS_RANGE
        if(d>range*range)continue;
#else
        (void)range;
#endif
#ifndef MUTANT_GROUPPINGS_NEAREST
        if(!best||d<bestD){best=c.id;bestD=d;}
#else
        if(!best||d>bestD){best=c.id;bestD=d;}
#endif
    }
    return best;
}
bool LikeGate::accept(uint64_t sender,uint32_t serial,uint64_t now){
    const auto key=std::make_pair(sender,serial);
    if(std::find(seen_.begin(),seen_.end(),key)!=seen_.end())return false;
    auto& times=by_[sender];
    while(!times.empty()&&(now<times.front()||now-times.front()>=60000))times.pop_front();
#ifndef MUTANT_GROUPPINGS_GATE
    if(times.size()>=PerSenderPerMinute)return false;
#endif
    if(!all_.accept(now))return false;
    times.push_back(now);seen_.push_back(key);if(seen_.size()>Remembered)seen_.pop_front();
    if(by_.size()>Remembered){for(auto it=by_.begin();it!=by_.end();){if(it->second.empty())it=by_.erase(it);else ++it;}}
    return true;
}
std::u16string pingLine(const std::string& name,double metres){
    auto n=nametag::fromUtf8(name);
    while(!n.empty()&&n.back()==u' ')n.pop_back();
    if(n.empty())n=u"A player";
    if(metres<0||!std::isfinite(metres))return n+u" pinged a place.";
    if(metres<5)return n+u" pinged a place here.";
    std::string d=metres<1000?std::to_string(long(std::lround(metres)))+" m":std::to_string(long(std::lround(metres/100)))+" km";
    if(metres>=1000)d.insert(d.size()-4,".");   // tenths of a kilometre
    return n+u" pinged a place "+unicode::units(d)+u" away.";
}
PingPress::Kind PingPress::fire(Kind k,uint64_t now){
    fired_=true;
    if(ever_&&now-last_<CooldownMs)return Kind::None;
    ever_=true;last_=now;return k;
}
PingPress::Kind PingPress::tick(bool down,uint64_t now){
    if(down&&!down_){down_=true;fired_=false;since_=now;return Kind::None;}
    if(!down&&down_){down_=false;
#ifndef MUTANT_GROUPPINGS_HOLD
        if(!fired_)return fire(Kind::Here,now);
#else
        if(!fired_)return fire(Kind::Aimed,now);
#endif
        return Kind::None;}
    if(down&&!fired_&&now-since_>=AimHoldMs)return fire(Kind::Aimed,now);
    return Kind::None;
}
std::optional<Aim> aim(const std::array<double,3>& camera,const std::array<float,9>& rows,const std::array<double,3>& porter,double reach){
    for(double c:camera)if(!std::isfinite(c))return std::nullopt;
    for(double c:porter)if(!std::isfinite(c))return std::nullopt;
    std::array<std::array<double,3>,3> r{};
    for(int i=0;i<3;++i){double n=0;
        for(int j=0;j<3;++j){const double v=rows[size_t(3*i+j)];if(!std::isfinite(v))return std::nullopt;r[size_t(i)][size_t(j)]=v;n+=v*v;}
        if(n<0.81||n>1.21)return std::nullopt;}
    std::array<double,3> to{porter[0]-camera[0],porter[1]-camera[1],porter[2]-camera[2]};
    const double d=std::sqrt(to[0]*to[0]+to[1]*to[1]+to[2]*to[2]);
    if(!(d>=0.3&&d<=50))return std::nullopt;
    for(auto& v:to)v/=d;
    Aim a;double best=-2;std::array<double,3> f{};
    for(int i=0;i<3;++i){
        double dot=0;for(int j=0;j<3;++j)dot+=r[size_t(i)][size_t(j)]*to[size_t(j)];
#ifdef MUTANT_GROUPPINGS_AIM_AXIS
        if(i!=1)continue;   // the mutant: the second row is taken as forward, whatever the camera
#endif
        for(int s:{1,-1})if(s*dot>best){best=s*dot;a.axis=s*(i+1);for(int j=0;j<3;++j)f[size_t(j)]=s*r[size_t(i)][size_t(j)];}}
    if(best<0.7)return std::nullopt;   // 45 degrees
    auto from=[&](const std::array<double,3>& p){const double x=p[0]-porter[0],y=p[1]-porter[1];return std::sqrt(x*x+y*y);};
    if(f[2]<-1e-3){
        const double t=(porter[2]-camera[2])/f[2];
        if(t>0){std::array<double,3> p{camera[0]+t*f[0],camera[1]+t*f[1],porter[2]};
#ifndef MUTANT_GROUPPINGS_AIM_REACH
            if(from(p)<=reach)
#endif
            {a.at=p;a.metres=from(p);return a;}}}
    const double h=std::sqrt(f[0]*f[0]+f[1]*f[1]);
    if(h<1e-3)return std::nullopt;
    a.at={porter[0]+reach*f[0]/h,porter[1]+reach*f[1]/h,porter[2]};a.clamped=true;a.metres=reach;
    return a;
}
}
