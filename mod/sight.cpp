#include "sight.h"
#include <algorithm>
#include <cmath>
#include <vector>
namespace mod::sight {
namespace { double apart(const Vec3& a,const Vec3& b){return std::sqrt(std::pow(a[0]-b[0],2)+std::pow(a[1]-b[1],2)+std::pow(a[2]-b[2],2));} }
bool blocked(const Vec3& eye,const Vec3& place,const groundz::RayCast& ray){
    const Vec3 to{place[0],place[1],place[2]+LiftM};const double all=apart(eye,to);if(!ray||all<FromM+ShortM||all>FarM)return false;
    const auto hits=ray(eye,to,groundz::WalkLayer);if(!hits)return false;
    return std::any_of(hits->begin(),hits->end(),[&](const groundz::Hit& h){const double d=apart(eye,h.at);return d>=FromM&&d<=all-ShortM;});
}
float Board::of(const Vec3& p,uint64_t now,float yet){
    auto& e=seen_[{int(std::lround(p[0]*4)),int(std::lround(p[1]*4)),int(std::lround(p[2]*4))}];if(!e.asked)e.shown=yet;
    e.at=p;e.asked=now;return e.shown;}
unsigned Board::look(const Vec3& eye,const groundz::RayCast& ray,uint64_t now,unsigned budget){
    std::vector<Entry*> due;
    for(auto i=seen_.begin();i!=seen_.end();){auto& e=i->second;if(now>e.asked+ForgetMs){i=seen_.erase(i);continue;}
        e.shown+=std::clamp(e.goal-e.shown,-.2f,.2f);if(!e.cast||now>=e.cast+AgainMs)due.push_back(&e);++i;}
    const size_t n=std::min<size_t>(budget,due.size());std::partial_sort(due.begin(),due.begin()+long(n),due.end(),[](const Entry* a,const Entry* b){return a->cast<b->cast;});
    for(size_t i=0;i<n;++i){auto& e=*due[i];const bool first=!e.cast;e.goal=blocked(eye,e.at,ray)?Through:1.f;e.cast=std::max<uint64_t>(now,1);if(first)e.shown=e.goal;}
    return unsigned(n);
}
size_t Board::hidden() const {return size_t(std::count_if(seen_.begin(),seen_.end(),[](const auto& e){return e.second.goal<1;}));}
void Board::paint(overlay::Scene& s,uint64_t now,bool hides){
    for(auto& g:s.gems){const float v=of({g.at[0],g.at[1],g.at[2]-LiftM},now,hides?Through:1.f);g.open=hides?std::clamp((v-Through)/(1-Through),0.f,1.f):v;}   // (it is looked at itself, not over it)
    for(auto& g:s.signs){const float v=of(g.at,now,hides?Through:1.f);g.open=hides?std::clamp((v-Through)/(1-Through),0.f,1.f):v;}
    for(auto& r:s.rings){r.open.clear();if(r.rim.empty())r.open.push_back(of(r.at,now));else{const size_t n=r.rim.size(),step=n>=24&&n%2==0?2:1;r.open.resize(n);for(size_t i=0;i<n;i+=step)r.open[i]=of(r.rim[i],now);if(step>1)for(size_t i=1;i<n;i+=2)r.open[i]=(r.open[i-1]+r.open[(i+1)%n])/2;}}
    for(auto& l:s.lines){l.open.clear();if(l.points.size()==2&&std::hypot(l.points[0][0]-l.points[1][0],l.points[0][1]-l.points[1][1])<.1)continue;   // the light over a place: there to be seen past a hill
        for(auto& p:l.points)l.open.push_back(of(p,now));}
}
}
