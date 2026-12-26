#include "tour.h"
#include <algorithm>
#include <cmath>
namespace mod::tour {
namespace {
using flycam::Vec3;using flycam::View;
constexpr double Behind=34,Above=21,Ahead=26,Clear=9,Step=6;
double flat(const Vec3& a,const Vec3& b){return std::hypot(a[0]-b[0],a[1]-b[1]);}
Vec3 of(const jobs::Point& p){return {p.x,p.z,p.y};}
double spline(double a,double b,double c,double d,double u){return .5*(2*b+(c-a)*u+(2*a-5*b+4*c-d)*u*u+(3*b-a-3*c+d)*u*u*u);}
double ease(double u){u=std::clamp(u,0.,1.);return u*u*(3-2*u);}
}
std::vector<Vec3> places(const jobs::Job& j){
    std::vector<Vec3> v;if(j.start.anywhere)return v;
    v.push_back(of(j.start.at));auto add=[&](const jobs::Point& p){const Vec3 q=of(p);if(flat(q,v[0])<=ReachMetres&&std::none_of(v.begin(),v.end(),[&](const Vec3& o){return flat(o,q)<18;}))v.push_back(q);};
    // The checkpoints in their order; everything else where it is met: the nearest one next.
    std::vector<jobs::Point> rest;for(auto& a:j.areas)if(a.capture&&a.circle)rest.push_back(a.at);
    for(auto& o:j.objects)if(!o.cargo.empty()&&!cargokinds::own(o.cargo))rest.push_back(o.spawn.at);
    for(auto& o:j.objects)if(o.cargo.empty()&&!o.fixed()&&o.vehicle.empty()&&o.weather.empty())rest.push_back(o.spawn.at);
    if(j.checkpoints.empty())while(!rest.empty()&&v.size()<10){const Vec3 last=v.back();auto n=std::min_element(rest.begin(),rest.end(),[&](const jobs::Point& a,const jobs::Point& b){return flat(of(a),last)<flat(of(b),last);});add(*n);rest.erase(n);}
    else for(auto& c:j.checkpoints)if(v.size()<14)add(c.at);
    if(j.finish)add(j.finish->at);
    return v;}
Flight::Flight(const jobs::Job& j,const View& from,const Ground& ground):from_(from){
    const auto p=places(j);if(p.size()<2)return;
    // A curve through the places, on the ground, a point every few metres; round corners by smoothing it twice.
    for(size_t i=0;i+1<p.size();++i){const auto &a=p[i?i-1:0],&b=p[i],&c=p[i+1],&d=p[std::min(i+2,p.size()-1)];const int n=std::max(1,int(flat(b,c)/Step));
        for(int k=0;k<n;++k){const double u=double(k)/n;Vec3 q{spline(a[0],b[0],c[0],d[0],u),spline(a[1],b[1],c[1],d[1],u),b[2]+(c[2]-b[2])*u};way_.push_back(q);}}
    way_.push_back(p.back());
    if(way_.size()>400){std::vector<Vec3> fewer;const double by=double(way_.size()-1)/399;for(int i=0;i<400;++i)fewer.push_back(way_[size_t(i*by+.5)]);way_=std::move(fewer);}
    if(ground)for(size_t i=0;i<way_.size();i+=std::max<size_t>(1,way_.size()/60)){const double z=ground(way_[i][0],way_[i][1],way_[i][2]);if(std::isfinite(z))way_[i][2]=std::max(way_[i][2]-30,std::min(z,way_[i][2]+60));}
    for(int pass=0;pass<3;++pass){auto was=way_;for(size_t i=1;i+1<way_.size();++i)for(size_t k=0;k<3;++k)way_[i][k]=(was[i-1][k]+2*was[i][k]+was[i+1][k])/4;}
    to_.push_back(0);for(size_t i=1;i<way_.size();++i)to_.push_back(to_.back()+flat(way_[i-1],way_[i]));
    all_=to_.back();if(all_<25){way_.clear();to_.clear();return;}
    // Where the way turns back on itself the view would swing round in a moment: every turn is spread over what lies before and after it.
    constexpr int N=240;for(int i=0;i<=N;++i){auto v=along(all_*i/N);if(i)v.yaw=views_.back().yaw+std::remainder(v.yaw-views_.back().yaw,2*3.14159265358979323846);views_.push_back(v);}
    // Over what stands in the way (scenery): it climbs before it and comes down behind it.
    {std::vector<double> up(size_t(N)+1,0);bool any=false;
     for(auto& o:j.objects)if(const auto* k=scenerykinds::find(o.structure)){const Vec3 at=of(o.spawn.at);const double top=at[2]+(o.lift+k->h)*.1+4,r=std::hypot(k->w,k->d)*.05+8;
        if(k->h>60)for(size_t i=0;i<up.size();++i)if(flat(views_[i].at,at)<r&&views_[i].at[2]<top){up[i]=std::max(up[i],std::min(80.,top-views_[i].at[2]));any=true;}}
     if(any){auto wide=up;for(int i=0;i<=N;++i)for(int d=-24;d<=24;++d)if(i+d>=0&&i+d<=N)wide[size_t(i)]=std::max(wide[size_t(i)],up[size_t(i+d)]);
        for(int pass=0;pass<80;++pass){auto was=wide;for(size_t i=1;i<size_t(N);++i)wide[i]=(was[i-1]+was[i]+was[i+1])/3;}
        for(size_t i=0;i<up.size();++i){views_[i].at[2]+=wide[i];views_[i].pitch=std::min(1.1,views_[i].pitch+std::atan2(wide[i],Behind+Ahead));}}}
    for(int pass=0;pass<60;++pass){auto was=views_;for(int i=1;i<N;++i){auto& v=views_[size_t(i)];v.yaw=(was[size_t(i-1)].yaw+was[size_t(i)].yaw+was[size_t(i+1)].yaw)/3;v.pitch=(was[size_t(i-1)].pitch+was[size_t(i)].pitch+was[size_t(i+1)].pitch)/3;}}
    const double each=std::clamp(all_/PaceMetres*1000,ShortestMs,LongestMs)/N;when_.push_back(0);for(int i=1;i<=N;++i)when_.push_back(when_.back()+std::max(each,std::fabs(views_[size_t(i)].yaw-views_[size_t(i-1)].yaw)/TurnPerSecond*1000));
    fly_=when_.back();over_=LeaveMs+fly_+BackMs;}
Vec3 Flight::way(double m) const {
    if(m<=0||m>=all_){const auto &a=m<=0?way_[0]:way_[way_.size()-2],&b=m<=0?way_[1]:way_.back();const double n=std::max(.01,flat(a,b)),over=m<=0?m:m-all_;const auto& e=m<=0?way_[0]:way_.back();return {e[0]+(b[0]-a[0])/n*over,e[1]+(b[1]-a[1])/n*over,e[2]};}   // straight on, before and after it
    const size_t i=size_t(std::upper_bound(to_.begin(),to_.end(),m)-to_.begin());const double span=to_[i]-to_[i-1],u=span>0?(m-to_[i-1])/span:0;const auto &a=way_[i-1],&b=way_[i];
    return {a[0]+(b[0]-a[0])*u,a[1]+(b[1]-a[1])*u,a[2]+(b[2]-a[2])*u};}
View Flight::along(double m) const {
    Vec3 eye{0,0,0},look{0,0,0};for(int k=-2;k<=2;++k){const Vec3 a=way(m-Behind+k*7),b=way(m+Ahead+k*9);for(size_t i=0;i<3;++i){eye[i]+=a[i]/5;look[i]+=b[i]/5;}}   // no corner is taken at once
    double ground=eye[2];for(double d=-Behind;d<=Ahead;d+=10)ground=std::max(ground,way(m+d)[2]-4);
    eye[2]=std::max(eye[2]+Above,ground+Clear);
    View v;v.at=eye;const double x=look[0]-eye[0],y=look[1]-eye[1],z=look[2]+1.5-eye[2],n=std::max(.5,std::hypot(x,y));v.yaw=std::atan2(x,y);v.pitch=std::clamp(std::atan2(-z,n),-.2,1.1);return v;}
View Flight::at(double ms) const {
    if(over_<=0)return from_;
    if(ms<LeaveMs)return flycam::between(from_,views_.front(),ms/LeaveMs);
    const double t=ms-LeaveMs;
    if(t<fly_){const double u=t/fly_;const double due=(.55*u+.45*ease(u))*fly_;const size_t i=std::clamp<size_t>(size_t(std::upper_bound(when_.begin(),when_.end(),due)-when_.begin()),1,when_.size()-1)-1;
        const auto &a=views_[i],&b=views_[i+1];const double w=when_[i+1]>when_[i]?std::clamp((due-when_[i])/(when_[i+1]-when_[i]),0.,1.):0;View v;for(size_t k=0;k<3;++k)v.at[k]=a.at[k]+(b.at[k]-a.at[k])*w;v.yaw=a.yaw+(b.yaw-a.yaw)*w;v.pitch=a.pitch+(b.pitch-a.pitch)*w;return v;}                                                       // it is under way at once and slows down towards the end
    return flycam::between(views_.back(),from_,(t-fly_)/BackMs);}
std::string facts(const jobs::Job& j,jobs::Mode m){
    std::string s=m==jobs::Mode::Hostile?jobs::shoots(j)?"Shoot-out":"Hostile race":m==jobs::Mode::Race?jobs::pointsOf(j)?"Match":"Race":"For a convoy";
    if(j.checkpoints.size())s+=", "+std::to_string(j.checkpoints.size())+(j.checkpoints.size()==1?" checkpoint":" checkpoints");
    unsigned zones=0;for(auto& a:j.areas)zones+=a.capture;
    if(zones)s+=", "+std::to_string(zones)+(zones==1?" zone":" zones");
    if(const unsigned n=jobs::givenOf(j))s+=", "+std::to_string(n)+(n==1?" crate each":" crates each");
    const auto p=places(j);double all=0;if(!zones)for(size_t i=1;i<p.size();++i)all+=flat(p[i-1],p[i]);
    if(all>=100){char b[24];if(all>=1000)std::snprintf(b,sizeof b,"%.1f km",all/1000);else std::snprintf(b,sizeof b,"%d m",int(all/10+.5)*10);s+=std::string(", ")+b;}
    return s;}
}
