#include "talkview.h"
#include "../common/utf8.h"
#include <algorithm>
#include <cmath>
namespace mod::talkview {
namespace {
// Letters of a line, one after another: their first byte and how many.
std::vector<std::string> letters(const std::string& t){
    std::vector<std::string> v;for(size_t i=0;i<t.size();){size_t n=1;const auto c=static_cast<unsigned char>(t[i]);if(c>=0xF0)n=4;else if(c>=0xE0)n=3;else if(c>=0xC0)n=2;v.push_back(t.substr(i,n));i+=n;}
    return v;}
bool wide(const std::string& l){return l.size()>=3&&static_cast<unsigned char>(l[0])>=0xE3;}   // kana, han, hangul and their marks
bool ends(const std::string& l){return l=="."||l=="!"||l=="?"||l=="\xe2\x80\xa6"||l=="\xe3\x80\x82"||l=="\xef\xbc\x81"||l=="\xef\xbc\x9f";}
bool breathes(const std::string& l){return l==","||l==";"||l==":"||l=="\xe3\x80\x81"||l=="\xef\xbc\x8c";}
}
Talk::Talk(std::vector<std::string> lines,std::vector<std::string> answers,uint64_t now):lines_(std::move(lines)),answers_(std::move(answers)){if(!lines_.empty())begin(0,now);}
void Talk::begin(size_t line,uint64_t now){
    line_=line;from_=now;when_.clear();double at=0;const auto l=letters(lines_[line]);
    for(size_t i=0;i<l.size();++i){at+=1000/(wide(l[i])?WidePerSecond:LettersPerSecond);when_.push_back(uint64_t(at));
        if(i+1<l.size())at+=ends(l[i])&&!ends(l[i+1])?double(PauseMs):breathes(l[i])?double(ShortPauseMs):0;}}
const std::string& Talk::text() const {static const std::string none;return line_<lines_.size()?lines_[line_]:none;}
size_t Talk::shown(uint64_t now) const {
    const uint64_t t=now>from_?now-from_:0;return size_t(std::upper_bound(when_.begin(),when_.end(),t)-when_.begin());}
bool Talk::whole(uint64_t now) const {return shown(now)>=when_.size();}
bool Talk::asks(uint64_t now) const {return !answers_.empty()&&line_+1>=lines_.size()&&whole(now);}
Talk::End Talk::press(Key k,uint64_t now){
    if(k==Key::No||lines_.empty())return {};
    if(k==Key::Back)return {true,false,0};
    const bool asked=asks(now);
    if(k==Key::Up||k==Key::Down){if(asked)chosen_=unsigned((chosen_+(k==Key::Down?1:answers_.size()-1))%answers_.size());return {};}
    if(k!=Key::On){const unsigned n=unsigned(k)-unsigned(Key::First);if(!asked||n>=answers_.size())return {};chosen_=n;return {true,true,n+1};}
#ifndef MUTANT_TALKVIEW_DEAF
    if(now<from_+DeafMs)return {};
#endif
    if(!whole(now)){                                             // all of it at once
#ifndef MUTANT_TALKVIEW_HURRY
        std::fill(when_.begin(),when_.end(),uint64_t(0));return {};
#endif
    }
    if(line_+1<lines_.size()){begin(line_+1,now);return {};}
    return {true,true,answers_.empty()?0:chosen_+1};}
std::optional<flycam::View> shot(const Vec3& face,const Vec3& his,double high,const Free& free,std::optional<double> front){
    double x=his[0]-face[0],y=his[1]-face[1];double far=std::hypot(x,y);if(far<.05){x=0;y=1;far=1;}x/=far;y/=far;const double hx=x*far,hy=y*far;
    // Somebody who sits with their back to him would be a cap and a collar (live 2026-12-25): from before them, a little to his side.
#ifndef MUTANT_TALKVIEW_THEIR_BACK
    if(front){const double fx=std::sin(*front),fy=std::cos(*front);if(x*fx+y*fy<.35){const double a=*front+(fx*y-fy*x<0?.45:-.45);x=std::sin(a);y=std::cos(a);}}
#else
    (void)front;
#endif
    const double up=std::clamp((1.5-high)*.35,.04,.6);const Vec3 chest{face[0],face[1],face[2]-std::clamp(high-.2,0.,.3)};
    // The nicest first: as far as it likes to stand, little to the side of him, and no higher than it has to be.
    struct Place { double cost,metres,side,lift; };std::vector<Place> all;
    for(double metres:{Metres,1.6,CloseMetres})for(double lift:{0.,.35,.75})for(double side:{24.,-24.,40.,-40.,62.,-62.,85.,-85.})all.push_back({std::fabs(side)/85+lift*.9+(Metres-metres)*.8,metres,side,lift});
    std::stable_sort(all.begin(),all.end(),[](const Place& a,const Place& b){return a.cost<b.cost;});
    std::optional<flycam::View> least;
    for(auto& p:all){
        const double a=p.side*3.14159265358979/180,s=std::sin(a),c=std::cos(a),metres=p.metres;
        // He stands between, or the camera in his back: another side.
#ifndef MUTANT_TALKVIEW_IN_THE_WAY
        {const double dx=x*c-y*s,dy=x*s+y*c,along=hx*dx+hy*dy;if(along>0&&along<metres+.45&&std::fabs(hx*dy-hy*dx)<std::min(.5,far*.85))continue;}
#endif
        const Vec3 at{face[0]+(x*c-y*s)*metres,face[1]+(x*s+y*c)*metres,face[2]+(up+p.lift)*metres/Metres};
        if(free&&(!free(face,at)||!free(face,{at[0],at[1],at[2]-.2})))continue;
        // The face a little over the middle and to the side he stands on.
        flycam::View v;v.at=at;const double dx=face[0]-at[0],dy=face[1]-at[1],dz=face[2]-.16*metres/Metres-at[2];
        v.yaw=std::atan2(dx,dy)+(p.side>0?-1:1)*.05;v.pitch=std::atan2(-dz,std::hypot(dx,dy));
        // Somebody who sits behind a rock: over it, not only their eyes above its edge (live wk6).
#ifndef MUTANT_TALKVIEW_BEHIND_A_ROCK
        if(free&&!free(chest,at)){if(!least)least=v;continue;}
#endif
        return v;}
    return least;}
flycam::View drift(const flycam::View& v,const Vec3& face,double ms){
    const double u=.07*(1-std::exp(-std::max(0.,ms)/7000));flycam::View o=v;for(size_t i=0;i<3;++i)o.at[i]+=(face[i]-v.at[i])*u;return o;}
flycam::Lens lens(double from,double u,double metres){
    u=std::clamp(u,0.,1.);u=u*u*(3-2*u);flycam::Lens l;l.across=float(from+(Across-from)*u);l.nearFuzzy=.05f;l.nearSharp=float(std::max(.1,metres-.9));l.farSharp=float(metres+.55);l.farFuzzy=float(metres+16);l.softNear=float(.4*u);l.softFar=float(u);return l;}
}
