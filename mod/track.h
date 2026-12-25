#pragma once
// A route as something large goes along it (docs/design/moving.md): through its points, round where they turn, at an even pace, the same in every player's game for the same time. Header-only and pure.
// Axes: the game's (x and y on the ground, z up), metres and seconds.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>
namespace mod::track {
using Vec3=std::array<double,3>;
enum class Ends : unsigned char { Loop,Back,Once };                    // at its last point: on to the first; back the way it came; it stays
constexpr double SampleM=1.5,GainS=2;                                 // how finely it is measured; so long until it is as quick as it gets, and to stand again
class Track {
public:
    Track()=default;
    Track(const std::vector<Vec3>& given,Ends ends):ends_(ends){
        std::vector<Vec3> p;for(auto& q:given)if(p.empty()||apart(p.back(),q)>.25)p.push_back(q);
        if(ends==Ends::Loop&&p.size()>2&&apart(p.front(),p.back())<=.25)p.pop_back();
        if(p.size()<2)return;
        const size_t n=p.size(),legs=ends==Ends::Loop&&n>2?n:n-1;const bool round=legs==n;if(!round&&ends==Ends::Loop)ends_=Ends::Back;   // two points make no round
        const auto point=[&](long i){if(round)return p[size_t((i%long(n)+long(n))%long(n))];return i<0?mirrored(p[0],p[1]):i>=long(n)?mirrored(p[n-1],p[n-2]):p[size_t(i)];};
        for(size_t i=0;i<legs;++i){const auto a=point(long(i)-1),b=point(long(i)),c=point(long(i)+1),d=point(long(i)+2);const int m=std::max(2,int(std::ceil(apart(b,c)/SampleM)));
            for(int k=0;k<m;++k)add(curve(a,b,c,d,double(k)/m));}
        add(point(long(legs)));}
    bool any() const {return points_.size()>1;}
    double length() const {return any()?far_.back():0;}
    Ends ends() const {return ends_;}
    struct At { Vec3 at{},ahead{0,1,0}; };
    // So many metres along it, and which way it leads there. Before its beginning and after its end it goes straight on, for what comes behind or goes ahead.
    At at(double m) const {
        At o;if(!any())return o;
        o.at=place(m);
        // Its way as an even mean of what lies a little before and after: nothing jerks round at a corner.
        const auto x=place(m-2.5),y=place(m+2.5);Vec3 d{y[0]-x[0],y[1]-x[1],y[2]-x[2]};const double n=std::sqrt(d[0]*d[0]+d[1]*d[1]+d[2]*d[2]);if(n>1e-6)for(size_t k=0;k<3;++k)o.ahead[k]=d[k]/n;
        return o;}
    // t seconds after it set out, at so many metres a second, with a rest at each end: how far along it is, and whether it goes back. Round and round it never stops.
    struct Now { double metres=0;bool back=false; };
    Now now(double t,double pace,double rest) const {
        Now o;if(!any()||t<=0||pace<=0)return o;
        const double l=length();
        if(ends_==Ends::Loop){const double g=std::min(t,GainS);o.metres=pace*(g*g/(2*GainS)+std::max(0.,t-GainS));return o;}
        // One way: quicker, even, slower. A short one is over before it is as quick as it could be.
        const double gain=std::min(GainS,std::sqrt(l*GainS/pace)),top=pace*gain/GainS,even=(l-top*gain)/top,one=2*gain+std::max(0.,even);
        const auto way=[&](double s){s=std::clamp(s,0.,one);if(s<gain)return top*s*s/(2*gain);if(s<=one-gain)return top*gain/2+top*(s-gain);const double r=one-s;return l-top*r*r/(2*gain);};
        if(ends_==Ends::Once){o.metres=way(t);return o;}
        const double turn=std::fmod(t,2*(one+rest));o.back=turn>=one+rest;o.metres=o.back?l-way(turn-one-rest):way(turn);return o;}
private:
    static double apart(const Vec3& a,const Vec3& b){return std::sqrt((a[0]-b[0])*(a[0]-b[0])+(a[1]-b[1])*(a[1]-b[1])+(a[2]-b[2])*(a[2]-b[2]));}
    static Vec3 mirrored(const Vec3& a,const Vec3& b){return {2*a[0]-b[0],2*a[1]-b[1],2*a[2]-b[2]};}
    // Through b and c, led by its neighbours; centripetal, so that it makes no loop of its own where two points lie close to each other.
    static Vec3 curve(const Vec3& a,const Vec3& b,const Vec3& c,const Vec3& d,double u){
        const double t0=0,t1=t0+std::sqrt(std::max(1e-6,apart(a,b))),t2=t1+std::sqrt(std::max(1e-6,apart(b,c))),t3=t2+std::sqrt(std::max(1e-6,apart(c,d))),t=t1+(t2-t1)*u;Vec3 o;
        for(size_t k=0;k<3;++k){const double a1=(t1-t)/(t1-t0)*a[k]+(t-t0)/(t1-t0)*b[k],a2=(t2-t)/(t2-t1)*b[k]+(t-t1)/(t2-t1)*c[k],a3=(t3-t)/(t3-t2)*c[k]+(t-t2)/(t3-t2)*d[k],b1=(t2-t)/(t2-t0)*a1+(t-t0)/(t2-t0)*a2,b2=(t3-t)/(t3-t1)*a2+(t-t1)/(t3-t1)*a3;o[k]=(t2-t)/(t2-t1)*b1+(t-t1)/(t2-t1)*b2;}
        return o;}
    void add(const Vec3& p){far_.push_back(points_.empty()?0:far_.back()+apart(points_.back(),p));points_.push_back(p);}
    Vec3 place(double m) const {
        const double l=length();if(ends_==Ends::Loop){m=std::fmod(m,l);if(m<0)m+=l;}
        else if(m<0||m>l){const bool low=m<0;const auto &a=low?points_[0]:points_.back(),&b=low?points_[1]:points_[points_.size()-2];const double w=std::max(1e-6,apart(a,b)),u=(low?-m:m-l)/w;return {a[0]+(a[0]-b[0])*u,a[1]+(a[1]-b[1])*u,a[2]+(a[2]-b[2])*u};}
        const size_t i=std::clamp<size_t>(size_t(std::upper_bound(far_.begin(),far_.end(),m)-far_.begin()),1,far_.size()-1);const auto &a=points_[i-1],&b=points_[i];const double w=far_[i]-far_[i-1],u=w>0?(m-far_[i-1])/w:0;return {a[0]+(b[0]-a[0])*u,a[1]+(b[1]-a[1])*u,a[2]+(b[2]-a[2])*u};}
    Ends ends_=Ends::Loop;std::vector<Vec3> points_;std::vector<double> far_;
};
// The land along a route. It is drawn from point to point, and between them the land goes its own way: what follows the route on wheels goes over that, neither through a rise nor in the air over a dip.
// Where the land is further away from it the route itself counts: a bridge, the sky, a tunnel. Looked at bit by bit as something comes near; the same land in every game gives the same.
class Bed {
public:
    static constexpr double CellM=1.5,WithM=2.2,NoneM=3.6;               // how finely; so near the land is followed all the way, and so far away no more
    // The land from so far along to so far, at most `most` places of it now. ground: how high the land is near a place, nothing where it is not known yet.
    template<class Ground> unsigned look(const Track& t,double from,double to,const Ground& ground,unsigned most){
        if(!t.any())return 0;
        if(cells_.empty())cells_.resize(size_t(std::ceil(t.length()/CellM))+1);
        unsigned n=0;for(double m=from;m<=to&&n<most;m+=CellM){const auto i=cell(t,m);if(i<0||cells_[size_t(i)].known)continue;
            const auto p=t.at((double(i)+.5)*CellM).at;++n;if(const auto z=ground(p)){auto& c=cells_[size_t(i)];c.known=true;const double d=*z-p[2],far=std::fabs(d);c.over=float(far>=NoneM?0:far<=WithM?d:d*(NoneM-far)/(NoneM-WithM));}}
        return n;}
    // How much higher than the route the land is there, evened out over a few metres.
    double over(const Track& t,double m) const {
        if(cells_.empty())return 0;
        double sum=0,all=0;for(int k=-2;k<=2;++k){const double at=m+k*CellM;const auto i=cell(t,at);if(i<0||!cells_[size_t(i)].known)continue;
            const double w=std::max(0.,1-std::fabs(middle(t,i,m)-m)/(2.4*CellM));sum+=w*double(cells_[size_t(i)].over);all+=w;}
        return all>0?sum/all:0;}
private:
    struct Cell { bool known=false;float over=0; };
    long cell(const Track& t,double m) const {const double l=t.length();if(t.ends()==Ends::Loop){m=std::fmod(m,l);if(m<0)m+=l;}return m<0||m>l?-1:std::min(long(m/CellM),long(cells_.size())-1);}
    double middle(const Track& t,long i,double near) const {double c=(double(i)+.5)*CellM;if(t.ends()==Ends::Loop){const double l=t.length();c+=std::round((near-c)/l)*l;}return c;}
    std::vector<Cell> cells_;
};
}
