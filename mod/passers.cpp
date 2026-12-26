#include "passers.h"
#include "../common/hash.h"
#include <algorithm>
#include <cmath>
#include <functional>
namespace mod::passers {
using jobs::Point;
namespace {
double flat(const Point& a,const Point& b){return std::hypot(a.x-b.x,a.z-b.z);}
bool no(std::string* why,const char* text){if(why)*why=text;return false;}
// How far p is from the straight way between a and b, in all three directions.
double off(const Point& p,const Point& a,const Point& b){
    const double x=b.x-a.x,y=b.y-a.y,z=b.z-a.z,n=x*x+y*y+z*z,t=n>0?std::clamp(((p.x-a.x)*x+(p.y-a.y)*y+(p.z-a.z)*z)/n,0.,1.):0;
    return std::hypot(p.x-a.x-t*x,p.y-a.y-t*y,p.z-a.z-t*z);}
// The points that matter: none of those left out is further than `most` from the way that remains.
std::vector<Point> fewer(const std::vector<Point>& v,double most){
    if(v.size()<3)return v;
    std::vector<bool> keep(v.size(),false);keep.front()=keep.back()=true;
    const std::function<void(size_t,size_t)> cut=[&](size_t a,size_t b){
        double far=0;size_t at=a;for(size_t i=a+1;i<b;++i)if(const double d=off(v[i],v[a],v[b]);d>far){far=d;at=i;}
        if(far<=most){if(flat(v[a],v[b])<=StepMost||b-a<2)return;at=(a+b)/2;}   // straight on, but too far for one step
        keep[at]=true;cut(a,at);cut(at,b);};
    cut(0,v.size()-1);std::vector<Point> out;for(size_t i=0;i<v.size();++i)if(keep[i])out.push_back(v[i]);
    return out;}
// Whom one meets, what they are called and what they say. A name is a name in every language; the lines are translated as everything they say is (lang/keys.txt).
constexpr const char* Folk[]={"porter","porter_v01","porter_v02","porter_plain","bridges_member","bridges_member_v01","bridges_driver","bridges_driver_v01","prepper","prepper_f","prepper_f_v01","medic"};
constexpr const char* Names[]={"Ada","Bram","Cleo","Dario","Edda","Finn","Greta","Hollis","Ines","Jonah","Kaya","Lorne","Mira","Nico","Odile","Pike","Quinn","Rosa","Silas","Tove","Udo","Vera","Wes","Yara"};
constexpr const char* Calls[]={"Hey there!","Still on your feet?","A face, at last!","Over here!"};
constexpr const char* Lines[]={"One more hill. It is always one more hill.","Somebody walked this way before me, and I walk where they walked.","You carry all that by yourself?","I count my steps. I always lose count at the river.",
    "Somebody left a ladder where I needed one, and I never met them.","Quiet today. I do not trust it.","If it starts to rain, do not wait for me.","I took a wrong turn once. Best view of my life.",
    "They say it gets lonely out here after dark. They are right.","My back wants a rest, my cargo does not.","I have not met anybody since this morning.","There is always a longer way round, and it is usually the better one."};
template<size_t N> const char* pick(const char* const (&of)[N],uint64_t seed,unsigned which){return of[mixed(seed,which)%N];}
}
uint64_t mixed(uint64_t seed,unsigned which){uint64_t h=seed+which*0x9e3779b97f4a7c15ull;h^=h>>30;h*=0xbf58476d1ce4e5b9ull;h^=h>>27;h*=0x94d049bb133111ebull;return h^(h>>31);}
std::string nameOf(uint64_t seed,unsigned which){return pick(Names,seed,which);}
std::string bodyOf(uint64_t seed,unsigned which){return std::string(personkinds::Prefix)+pick(Folk,seed,which);}
double metres(const std::vector<Point>& v){double m=0;for(size_t i=1;i<v.size();++i)m+=flat(v[i-1],v[i]);return m;}
double apart(const std::vector<Point>& v,double x,double z){double d=1e18;for(auto& p:v)d=std::min(d,std::hypot(p.x-x,p.z-z));return d;}
bool usable(const std::vector<Point>& v,std::string* why){
    if(v.size()<2||v.size()>PointsMost)return no(why,"a path has 2 to 48 points");
    for(auto& p:v)if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)||std::fabs(p.x)>20000||std::fabs(p.y)>5000||std::fabs(p.z)>20000)return no(why,"a point of the path is nowhere");
    for(size_t i=1;i<v.size();++i){const double d=flat(v[i-1],v[i]);if(d>2*StepMost+1)return no(why,"two points of the path are too far apart");
#ifndef MUTANT_PASSERS_CLIFF
        if(std::fabs(v[i].y-v[i-1].y)>Steepest*d+1)return no(why,"nobody walks up there");
#endif
    }
    const double m=metres(v);if(m<ShortestM||m>LongestM+3*StepMost)return no(why,"a path is 140 to 420 m long");
    if(flat(v.front(),v.back())<StraightM)return no(why,"its ends are too close together");
    return true;}
bool beside(const std::vector<Point>& a,const std::vector<Point>& b){size_t n=0;for(auto& p:a)n+=apart(b,p.x,p.z)<GapM;return 2*n>=a.size();}
std::optional<std::vector<Point>> Trodden::done(){
    const auto way=std::move(way_);const double m=metres_;drop();
    if(way.size()<8||m<ShortestM||flat(way.front(),way.back())<std::max(StraightM,.4*m))return std::nullopt;   // to and fro over one field is no way anywhere
    for(double most:{.5,1.,2.,3.5}){auto v=fewer(way,most);if(v.size()<=PointsMost&&usable(v))return v;}
    return std::nullopt;}
std::optional<std::vector<Point>> Trodden::at(const Point& p,bool onFoot,uint64_t now){
    if(!onFoot){lastAt_=0;return done();}
    if(!lastAt_||way_.empty()){way_={p};metres_=0;last_=p;lastAt_=movedAt_=now;return std::nullopt;}
    const double d=flat(p,last_),s=double(now-lastAt_)/1000;
    if(d<1.5&&std::fabs(p.y-last_.y)<1.5){lastAt_=std::max(lastAt_,now-std::min<uint64_t>(now,500));
        if(now>=movedAt_+45000&&way_.size()>1){lastAt_=0;return done();}       // he stays: that was the way here
        return std::nullopt;}
    // Quicker than anybody runs, or up where nobody walks: a leap, a rope, a ladder, a portal.
    if(d/std::max(s,.02)>8.5||std::fabs(p.y-last_.y)>Steepest*d+.4){auto out=done();way_={p};last_=p;lastAt_=movedAt_=now;return out;}
    way_.push_back(p);metres_+=d;last_=p;lastAt_=movedAt_=now;
    if(metres_>=LongestM){auto out=done();way_={p};return out;}
    return std::nullopt;}
std::vector<const Way*> near(const std::vector<Way>& all,const Point& me,unsigned region,const std::vector<std::string>& shown,size_t most){
    std::vector<std::pair<double,const Way*>> v;
    for(auto& w:all){if(w.region&&region&&w.region!=region)continue;
        const double d=apart(w.points,me.x,me.z);const bool was=std::find(shown.begin(),shown.end(),w.id)!=shown.end();if(d<=(was?DropM:ShowM))v.push_back({was?d-100:d,&w});}   // who is there stays before somebody new comes
    std::sort(v.begin(),v.end(),[](auto& a,auto& b){return a.first!=b.first?a.first<b.first:a.second->id<b.second->id;});
    std::vector<const Way*> out;for(size_t i=0;i<v.size()&&i<most;++i)out.push_back(v[i].second);
    return out;}
jobs::Job walking(const std::vector<const Way*>& ways,int64_t serverMs){
    jobs::Job j;j.objects.clear();
    for(const auto* w:ways){if(w->points.size()<2)continue;
        const uint64_t seed=common::fnv1a64(w->id+"."+std::to_string(serverMs/TurnMs));
        jobs::Path r;r.id=w->id+"/r";r.decoded=w->points;r.mode=jobs::PathMode::Pingpong;
        jobs::Object o;o.id=w->id+"/p";o.person=bodyOf(seed,1);o.name=nameOf(seed,2);o.pose="stand";o.looks=true;o.spawn.at=w->points.front();
        o.walks.as="route";o.walks.pace="walk";o.walks.path=r.id;o.walks.wait=unsigned(5+seed%16);
        const char* a=pick(Lines,seed,3);const char* b=pick(Lines,seed,4);o.talk.lines={a};if(b!=a)o.talk.lines.push_back(b);
        o.talk.answers={"What is going on around here?","Can I take something along for you?","Take care"};o.talk.opens="now";if(seed%2)o.talk.call=pick(Calls,seed,5);
        j.paths.push_back(std::move(r));j.objects.push_back(std::move(o));}
    return j;}
}
