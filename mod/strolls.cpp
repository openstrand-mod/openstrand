#include "strolls.h"
#include <algorithm>
#include <cmath>
namespace mod::strolls {
namespace {
constexpr unsigned AboutLegs=64;                                                      // after so many walks about their place it is the same again
constexpr double Pi=3.14159265358979323846,SetsOff=.9;                                // seconds: from standing to walking, and to stand again
double flat(const V3& a,const V3& b){return std::hypot(a[0]-b[0],a[1]-b[1]);}
// The same number in every game: 0 to 1.
double dice(uint32_t seed,unsigned n,unsigned which){uint64_t h=(uint64_t(seed)<<32|n)*0x9e3779b97f4a7c15ull+which*0xbf58476d1ce4e5b9ull;h^=h>>30;h*=0xbf58476d1ce4e5b9ull;h^=h>>27;h*=0x94d049bb133111ebull;h^=h>>31;return double(h>>11)/9007199254740992.;}
}
Way::Way(const walkkinds::Walks& w,std::vector<V3> points,Ends ends,double yaw,uint32_t seed):points_(std::move(points)),ends_(ends),yaw_(yaw),pace_(w.metres()),wait_(w.wait),seed_(seed){
    if(w.as=="about"){within_=w.within;if(points_.size()>1)points_.resize(1);}
    else{double m=0;for(size_t i=1;i<points_.size();++i)m+=flat(points_[i-1],points_[i]);if(m<.5)points_.clear();}   // all of it in one place: no way
    if(points_.empty())return;
    n_=0;leg_={points_[0],points_[0],0,0,rest(0),false};}
V3 Way::stop(unsigned n) const {
    if(within_>0){
        n%=AboutLegs;if(!n)return points_[0];
        const double r=within_*std::sqrt(dice(seed_,n,1)),a=2*Pi*dice(seed_,n,2);return {points_[0][0]+r*std::sin(a),points_[0][1]+r*std::cos(a),points_[0][2]};}
    const unsigned m=unsigned(points_.size());if(ends_==Ends::Loop)return points_[n%m];if(ends_==Ends::Once)return points_[std::min(n,m-1)];
    const unsigned k=n%(2*(m-1));return points_[k<m?k:2*(m-1)-k];}
double Way::rest(unsigned n) const {
    if(within_>0)return 2.5+(n?9:4)*dice(seed_,n,3);
    const unsigned m=unsigned(points_.size());if(ends_==Ends::Loop)return n%m?0:wait_;if(ends_==Ends::Once)return n+1>=m||!n?wait_:0;return n%(m-1)?0:wait_;}
void Way::seek(double t){
    if(t<leg_.begins){n_=0;leg_={points_[0],points_[0],0,0,rest(0),false};}
    while(t>=leg_.until&&!leg_.last){
        ++n_;Leg l;l.from=leg_.to;l.to=stop(n_);l.begins=leg_.until;l.arrives=l.begins+std::max(.05,flat(l.from,l.to)/pace_)+(leg_.until>leg_.arrives||n_==1?SetsOff:0);l.until=l.arrives+rest(n_);
        l.last=within_<=0&&ends_==Ends::Once&&n_+1>=points_.size();if(l.last)l.until=1e18;leg_=l;}}
V3 Way::place(double t){
    if(points_.empty())return {};
    seek(std::max(0.,t));const double k=leg_.arrives>leg_.begins?std::clamp((t-leg_.begins)/(leg_.arrives-leg_.begins),0.,1.):1;V3 p;for(size_t i=0;i<3;++i)p[i]=leg_.from[i]+(leg_.to[i]-leg_.from[i])*k;return p;}
double Way::round() const {
    if(points_.empty()||(within_<=0&&ends_==Ends::Once))return 0;
    Way w=*this;const unsigned m=unsigned(points_.size()),legs=within_>0?AboutLegs:ends_==Ends::Loop?m:2*(m-1);
#ifdef MUTANT_PASSERS_ROUND
    if(legs)return 60;
#endif
    w.n_=0;w.leg_={points_[0],points_[0],0,0,rest(0),false};while(w.n_<legs)w.seek(w.leg_.until);
    return w.leg_.arrives;}
bool Way::over(double t){if(points_.empty())return false;seek(std::max(0.,t));return leg_.last&&t>=leg_.arrives;}
Aim Way::aim(double t,const V3& is){
    Aim a;if(points_.empty())return a;
    const V3 should=place(t);a.to=leg_.to;a.rests=t>=leg_.arrives&&flat(is,leg_.to)<.4;a.passes=!leg_.last&&n_>0&&leg_.until<=leg_.arrives;
    if(n_==0)a.facing=yaw_;
    // A little quicker when they are late, a little slower when they are early: never so that one sees it, but they do not drift apart from game to game.
    const double l=flat(leg_.from,leg_.to);double ahead=0;if(l>.01)for(size_t i=0;i<2;++i)ahead+=(is[i]-should[i])*(leg_.to[i]-leg_.from[i])/l;
    a.pace=pace_*(1-std::clamp(ahead*.22,-.45,.35));
#ifdef MUTANT_STROLLS_DRIFT
    a.pace=pace_*.8;
#endif
    return a;}
void Trail::at(const V3& p,double dt){
    if(!known_){known_=true;leader_=p;crumbs_={p};return;}
    const double d=flat(p,leader_);if(d>25){leader_=p;crumbs_={p};quick_=0;return;}       // put somewhere else: there is no way between
    if(dt>0)quick_+=(std::min(d/dt,40.)-quick_)*(1-std::exp(-dt*3));leader_=p;
    if(crumbs_.empty()||std::hypot(flat(p,crumbs_.back()),p[2]-crumbs_.back()[2])>.45)crumbs_.push_back(p);
    while(crumbs_.size()>4000)crumbs_.pop_front();}
double Trail::behind(const V3& is) const {double m=0;V3 at=is;for(auto& c:crumbs_){m+=flat(at,c);at=c;}return m+flat(at,leader_);}
std::optional<V3> Trail::back(double metres) const {
    if(!known_)return std::nullopt;
    V3 at=leader_;for(size_t i=crumbs_.size();i-->0;){const double d=flat(at,crumbs_[i]);if(d>=metres&&d>0){V3 p;for(size_t n=0;n<3;++n)p[n]=at[n]+(crumbs_[i][n]-at[n])*metres/d;return p;}metres-=d;at=crumbs_[i];}
    return at;}
void Trail::shorten(const V3& is,const Free& free){
    if(crumbs_.size()<4||!free)return;
    std::vector<double> way(crumbs_.size());way[0]=flat(is,crumbs_[0]);for(size_t i=1;i<crumbs_.size();++i)way[i]=way[i-1]+flat(crumbs_[i-1],crumbs_[i]);
    int looks=0;for(size_t i=crumbs_.size();i-->3&&looks<3;){const auto& c=crumbs_[i];const double d=flat(is,c);if(d>6||std::fabs(c[2]-is[2])>1.5||way[i]<d*1.25+1)continue;
        ++looks;if(d<.3||free(is,std::atan2(c[0]-is[0],c[1]-is[1]),d)){crumbs_.erase(crumbs_.begin(),crumbs_.begin()+long(i));return;}
        i-=std::min<size_t>(i-3,4);}}
void Trail::cut(double metres){V3 at=leader_;for(size_t i=crumbs_.size();i-->0;){metres-=flat(at,crumbs_[i]);at=crumbs_[i];if(metres<=0){crumbs_.erase(crumbs_.begin(),crumbs_.begin()+long(i));return;}}}
V3 Detour::to(const V3& is,const V3& to,const Free& free,uint64_t now,bool look){
    const double dx=to[0]-is[0],dy=to[1]-is[1],far=std::hypot(dx,dy),way=std::atan2(dx,dy);if(far<.6||!free){off_=0;return to;}
    if(look&&(now>=looked_+LookMs||now<looked_)){looked_=now;const double m=std::min(LookM,far);
#ifndef MUTANT_STROLLS_STRAIGHT_ON
        if(now<through_)off_=0;
        else if(free(is,way,m)){off_=0;if(!clear_)clear_=now;if(now>=clear_+1500){blocked_=0;side_=0;}}
        else{
            clear_=0;if(!blocked_)blocked_=now;bool found=false;
            // On the side they are on already first, however far round; whoever comes to it takes the one with less of a way.
            for(const int turn:{0,1})for(const double angle:{25.,50.,75.,100.,130.}){if(found)break;const double a=angle*Pi/180;
                if(side_){const int s=turn?-side_:side_;if(free(is,way+s*a,std::min(m,LookM*.8))){off_=s*a;side_=s;found=true;}}
                else if(!turn)for(const int s:{1,-1})if(!found&&free(is,way+s*a,m)){off_=s*a;side_=s;found=true;}}
            if(!found||now>=blocked_+TriesMs){off_=0;through_=now+ThroughMs;blocked_=0;side_=0;}}
#endif
    }
    if(off_==0)return to;
    const double y=way+off_;return {is[0]+1.6*std::sin(y),is[1]+1.6*std::cos(y),is[2]};}
double Guide::rate(const V3& is,const V3& he,const V3& next,double pace,double dt){
    if(known_&&dt>0)quick_+=(std::min(flat(he,was_)/dt,12.)-quick_)*(1-std::exp(-dt*2.5));
    was_=he;known_=true;const double far=flat(is,he);const bool behind=flat(he,next)>flat(is,next)+1;
    waits_=behind&&far>(waits_?GoesOnM:WaitsM);if(waits_)return 0;
    if(behind&&far>AheadM)return 1;
    // On their heels, or past them: as quick as he is, and a little more until there is room between them again.
    const double p=std::max(pace,.5);return std::clamp(std::max(quick_/p,behind?1+(AheadM-far)*.8:1.5),1.,Quickest/p);}
Left::Come Left::at(double far,double up,double quick,uint64_t now){
    const bool left=far>FarM||(std::fabs(up)>HighM&&far<FarM);if(!left){since_=slow_=0;return Come::No;}
    if(!since_)since_=now;
    if(quick>3){slow_=0;return Come::No;}
    if(!slow_)slow_=now;
    return now<since_+2500||now<slow_+800?Come::No:now<slow_+6000?Come::Unseen:Come::Anyhow;}
Aim Trail::aim(const V3& is,double keep){
    Aim a;a.to=is;if(!known_)return a;
    // What of the way is behind them already; and never back to something they are past.
    while(crumbs_.size()>1&&(flat(is,crumbs_[0])<.7||flat(is,crumbs_[1])<flat(crumbs_[0],crumbs_[1])))crumbs_.pop_front();
    const double far=behind(is),straight=flat(is,leader_);a.facing=std::atan2(leader_[0]-is[0],leader_[1]-is[1]);
    // They stay where they are until he is a few steps away: not one step for each of his.
    stands_=straight<keep||far<keep+(stands_?1.1:.2);if(stands_)return a;
    a.rests=false;a.to=crumbs_.empty()?leader_:crumbs_.front();
#ifdef MUTANT_STROLLS_THROUGH_WALLS
    crumbs_={leader_};a.to=leader_;
#endif
    // Not from crumb to crumb with a stop at each: on to where he is, the crumbs only show the way.
    if(crumbs_.size()>2){double m=flat(is,crumbs_[0]);for(size_t i=1;i<crumbs_.size()&&m<1.6;++i){m+=flat(crumbs_[i-1],crumbs_[i]);a.to=crumbs_[i];}a.passes=true;}
    // As quick as he is, quicker when they are far behind; the quicker, the further behind him they stay, or they would run into him when he stops.
    const double over=far-keep-.42*quick_;a.pace=std::clamp(std::min(quick_+over*.8,std::sqrt(5*std::max(0.,far-keep))),.5,Quickest);return a;}
}
