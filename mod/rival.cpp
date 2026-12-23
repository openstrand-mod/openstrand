#include "../common/utf8.h"
#include "rival.h"
#include "../world/json.h"
#include <algorithm>
#include <cmath>
namespace mod::rival {
namespace {
constexpr double FastestMs=.09;                           // 90 m/s: further between two places of the track is a jump
double at(double a,double b,double c,double d,double u){return .5*(2*b+(c-a)*u+(2*a-5*b+4*c-d)*u*u+(3*b-a-3*c+d)*u*u*u);}
}
std::optional<Best> bestOf(const std::string& body,const jobs::Job& job,std::string* why){
    auto no=[&](const char* w){if(why)*why=w;return std::optional<Best>();};
    try{
        const auto v=json::parse(body);Best b;b.id=v.get("id").string();b.digest=v.get("digest").string();b.mode=v.get("mode").string();b.name=v.get("name").string();b.mine=v.get("mine").boolean();
        b.name=unicode::first(b.name,48);
        for(char& c:b.name)if(static_cast<unsigned char>(c)<0x20)c=' ';
        if(!v.get("ms").isInt()||v.get("ms").integer()<=0)return no("no time");
        b.ms=uint64_t(v.get("ms").integer());std::string bad;const auto t=jobs::decodeTrack(v.get("track").string(),job.start.at,&bad);if(!t)return no("the track cannot be read");
        if(t->points.size()<2)return no("the track is empty");
        b.track=t->points;b.lead=int64_t(b.track.back().ms-b.track.front().ms)-int64_t(b.ms);
        const int64_t first=int64_t(b.track.front().ms);for(auto& p:b.track)p.ms=uint64_t(int64_t(p.ms)-first);
        // When he reached each checkpoint, in the order they are in: the first time after the one before, at all when he went another way.
        int64_t after=0;const int64_t end=int64_t(b.track.back().ms);
        for(auto& c:job.checkpoints){auto seek=[&](int64_t from){for(int64_t ms=from;ms<=end;ms+=100)if(const auto p=spot(b,ms-b.lead))if(std::hypot((*p)[0]-c.at.x,(*p)[1]-c.at.z)<=c.radius+1.0)return ms;return int64_t(-1);};
            int64_t ms=seek(after);if(ms<0)ms=seek(0);else after=ms;b.passes.push_back(ms<0?-1:std::max<int64_t>(0,ms-b.lead));}
        return b;
    }catch(const std::exception&){return no("the answer cannot be read");}}
std::optional<std::array<double,3>> spot(const Best& b,int64_t clock){
    const auto& t=b.track;if(t.size()<2)return std::nullopt;
    const int64_t ms=std::clamp<int64_t>(clock+b.lead,0,int64_t(t.back().ms));
    size_t i=size_t(std::upper_bound(t.begin(),t.end(),uint64_t(ms),[](uint64_t v,const jobs::TrackPoint& p){return v<p.ms;})-t.begin());i=std::clamp<size_t>(i,1,t.size()-1);
    const auto &p=t[i-1],&q=t[i];if(p.suspended||q.suspended)return std::nullopt;
    const double span=double(q.ms-p.ms),u=span>0?std::clamp((double(ms)-double(p.ms))/span,0.,1.):1;
    if(span>0&&std::hypot(q.at.x-p.at.x,q.at.z-p.at.z)>FastestMs*span)return std::nullopt;
    auto near=[&](size_t k,const jobs::TrackPoint& other)->const jobs::TrackPoint&{const auto& r=t[k];return r.suspended||std::hypot(r.at.x-other.at.x,r.at.z-other.at.z)>FastestMs*std::max(1.,std::fabs(double(r.ms)-double(other.ms)))?other:r;};
    const auto &o=i>=2?near(i-2,p):p,&r=i+1<t.size()?near(i+1,q):q;
    return std::array<double,3>{at(o.at.x,p.at.x,q.at.x,r.at.x,u),at(o.at.z,p.at.z,q.at.z,r.at.z,u),p.at.y+(q.at.y-p.at.y)*u};}
std::optional<int64_t> Gap::tick(const Best* b,const std::vector<bool>& reached,uint64_t clock){
    if(had_.size()!=reached.size()){had_=reached;done_=unsigned(std::count(had_.begin(),had_.end(),true));return std::nullopt;}
    std::optional<int64_t> gap;
    for(size_t i=0;i<reached.size();++i)if(reached[i]&&!had_[i]&&b&&i<b->passes.size()&&b->passes[i]>=0)gap=int64_t(clock)-b->passes[i];
    had_=reached;done_=unsigned(std::count(had_.begin(),had_.end(),true));return gap;}
std::string said(int64_t gap,const Best& b){
    const int64_t t=(std::llabs(gap)+50)/100;const std::string who=b.mine?"your best":b.name.empty()?std::string("the best"):b.name;
    if(!t)return "Level with "+who;
    std::string s=t>=600?std::to_string(t/600)+":"+(t/10%60<10?"0":"")+std::to_string(t/10%60)+"."+std::to_string(t%10):std::to_string(t/10)+"."+std::to_string(t%10)+" s";
    return s+(gap<0?" ahead of ":" behind ")+who;}
}
