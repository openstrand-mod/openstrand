#include "arena.h"
#include "cards.h"
#include "forceart.h"
#include "icons.h"
#include "signart.h"
#include <cmath>
#include <set>
namespace mod::arena {
std::vector<overlay::Vec3> Rims::of(const std::string& id,const overlay::Vec3& at,double r,unsigned& budget){
    auto& c=rims_[id];const bool here=c.r==r&&c.x==at[0]&&c.y==at[1]&&c.z==at[2]&&!c.points.empty();
    if(here||!ground_)return c.points;
    // At most a few hundred looks at the ground a step: a large zone gets its edge a moment later, and is round and flat until then.
    const unsigned n=r<8?24:r<60?48:72;if(budget<n)return {};
    budget-=n;c={at[0],at[1],at[2],r,{}};double z=at[2];
    for(unsigned i=0;i<n;++i){const double a=i*6.283185307179586/n;const double x=at[0]+r*std::sin(a),y=at[1]+r*std::cos(a);z=ground_(x,y,z);c.points.push_back({x,y,z+0.12});}
    return c.points;}
bool signs(const jobs::Job& j,const overlay::Vec3& eye,overlay::Scene& s,const std::function<std::string(const std::string&)>& live){
    bool any=false;for(auto& o:j.objects){if(o.sign.text.empty())continue;
        const overlay::Vec3 at{o.spawn.at.x,o.spawn.at.z,o.spawn.at.y+o.lift*.1};if(std::hypot(at[0]-eye[0],at[1]-eye[1])>signkinds::far(o.sign.size))continue;
        auto g=o.sign;if(live&&signkinds::live(g.text))g.text=live(g.text);
        s.signs.push_back(signart::of(g,at,double(o.yaw)));any=true;}
    return any;}
bool doors(const jobs::Job& j,const overlay::Vec3& eye,overlay::Scene& s,const std::function<std::string(const std::string&)>& beyond){
    if(!jobs::portalsOf(j))return false;
    bool any=false;const auto d=forceart::placeDoors(j);
    for(size_t i=0;i+1<d.all.size();++i){const auto& p=d.all[i];const double away=std::hypot(p.at[0]-eye[0],p.at[1]-eye[1]);if(away>FarMetres)continue;
        any=true;forceart::portal(s,p,d.tints[i],3.5f);
        std::string name;for(auto& o:j.objects)if(o.id==p.id)name=o.name;
        const bool on=size_t(p.to)+1==d.all.size()&&p.to>=0;std::string to=on&&beyond?beyond(p.id):std::string();if(name.empty())name.swap(to);
        if(!name.empty()&&away<120){overlay::Label l;l.at={p.at[0],p.at[1],p.at[2]+p.radius+.6};l.text=std::move(name);l.sub=std::move(to);l.color=d.tints[i];l.icon=icons::Vortex;s.labels.push_back(std::move(l));}}
    return any;}
bool Painter::paint(const Facts& f,overlay::Scene& s){
    constexpr uint32_t Free=0xffe8dfd6,Next=0xffffe08b,Fought=0xff4db8ff;   // 0xAABBGGRR
    if(!f.job)return false;
    unsigned budget=96;std::set<std::string> alive;const size_t before=s.rings.size()+s.lines.size();
    auto at=[](const jobs::Point& p){return overlay::Vec3{p.x,p.z,p.y};};   // y up to the game's z up
    auto away=[&](const overlay::Vec3& p){return std::hypot(p[0]-f.eye[0],p[1]-f.eye[1]);};
    auto metres=[&](const overlay::Vec3& p,double r){const double d=away(p)-r;return d>15?std::to_string(int(d+.5))+" m":std::string();};
    auto ring=[&](const std::string& id,const overlay::Vec3& p,double r,uint32_t c,float wall,bool strong){
        overlay::Ring g;g.at=p;g.radius=float(r);g.color=c;g.width=strong?3.5f:2.5f;g.wall=wall;g.strong=strong;g.rim=rims_.of(id,p,r,budget);alive.insert(id);s.rings.push_back(std::move(g));};
    auto label=[&](const overlay::Vec3& p,double up,std::string text,std::string sub,uint32_t c,uint16_t icon,int weight){overlay::Label l;l.at={p[0],p[1],p[2]+up};l.text=std::move(text);l.sub=std::move(sub);l.color=c;l.icon=icon;l.weight=weight;s.labels.push_back(std::move(l));};
    // A drawn area has corners and no place of its own: its middle, on the ground there, and its edge along the ground.
    auto middle=[&](const jobs::Area& a){auto m=jobs::middle(a);if(!a.circle&&!a.band)m.y=f.job->start.at.y;auto p=at(m);if(!a.circle&&!a.band&&rims_.ground())p[2]=rims_.ground()(p[0],p[1],p[2]);return p;};
    auto edge=[&](const jobs::Area& a,uint32_t c){
        auto& kept=edges_[a.id];if(kept.empty()){const auto m=middle(a);const size_t n=a.corners.size();
            for(size_t i=0;i<n;++i){const auto &u=a.corners[i],&v=a.corners[(i+1)%n];const int parts=std::clamp(int(std::hypot(v[0]-u[0],v[1]-u[1])/8),1,int(std::max<size_t>(1,160/n)));
                for(int k=0;k<parts;++k){const double q=double(k)/parts,x=u[0]+(v[0]-u[0])*q,y=u[1]+(v[1]-u[1])*q;kept.push_back({x,y,(a.band?a.high:rims_.ground()?rims_.ground()(x,y,m[2]):m[2])+.1});}}}   // (looked at once)
        overlay::Line l;l.color=c;l.width=3;l.closed=true;l.points=kept;s.lines.push_back(std::move(l));};
    unsigned zones=0;for(auto& a:f.job->areas)zones+=a.capture;
    unsigned nth=0;using Who=jobs::ZoneNow::Who;
    for(size_t i=0;i<f.job->areas.size();++i){const auto& a=f.job->areas[i];if(!a.capture)continue;
        const auto p=middle(a);const std::string name=zones>1?"Zone "+std::string(1,char('A'+nth%26)):std::string("Zone");++nth;
        const double r=a.circle?a.radius:0;if(away(p)-r>FarMetres)continue;
        const auto z=i<f.zones.size()?f.zones[i]:jobs::ZoneNow();const bool inside=a.circle&&away(p)<r;
        const uint32_t c=f.ready||z.who==Who::Free?Free:z.who==Who::Fought?Fought:z.teams?cards::sideColor(z.side):z.who==Who::Mine?cards::mineColor():cards::rivalColor();
        if(a.circle)ring("zone"+std::to_string(i),p,r,c,inside?1.2f:5.f,z.who==Who::Fought||z.who==Who::Mine);
        else edge(a,c);
        if(!inside)label(p,3.5,name+(f.ready?"":z.who==Who::Fought?": contested":z.who==Who::Mine?": yours":z.who==Who::Rival?z.teams?std::string(": ")+jobs::SideNames[z.side%jobs::SidesMax]:": taken":": free"),metres(p,r),c,icons::Flag,1);}
    // What sends whoever gets in there back to the last checkpoint: red, so that nobody walks into it unwarned.
    for(auto& t:f.job->triggers)if(t.when.kind==jobs::WhenKind::Enter)for(auto& x:t.actions)if(x.kind==jobs::ActionKind::Back)for(auto& a:f.job->areas){if(a.id!=t.when.ref)continue;
        constexpr uint32_t Red=0xff6a5cff;const auto p=middle(a);if(away(p)-(a.circle?a.radius:0)>FarMetres)continue;
        if(a.circle)ring("back"+a.id,p,a.radius,Red,1.4f,false);
        else edge(a,Red);}
    // The sides' bases, each in its colour.
    for(size_t i=0;i<f.job->areas.size();++i){const auto& a=f.job->areas[i];if(!a.side||!a.circle)continue;
        const auto p=at(a.at);const double r=a.radius;if(away(p)-r>FarMetres)continue;const bool mine=f.base&&f.base->id==a.id,inside=away(p)<r;const uint32_t c=cards::sideColor(a.side-1);
        ring("base"+std::to_string(i),p,r,c,inside?.6f:2.5f,mine);
        if(!inside)label(p,3.5,mine?std::string("Your base"):std::string(jobs::SideNames[(a.side-1)%jobs::SidesMax])+" base",metres(p,r),c,icons::Shield,mine?1:0);}
    // Their crates: which is where, and a light over the one there is something to do about.
    bool isCrate=false,isBase=false;
    for(auto& c:f.crates){const bool next=f.next&&!f.ready&&std::hypot(f.next->second.x-c.at[0],f.next->second.z-c.at[1])<1.5;isCrate|=next;if(c.his||away(c.at)>FarMetres)continue;
        const uint32_t col=cards::sideColor(c.side);const bool gone=c.is!=raid::Is::Home;std::string sub=c.is==raid::Is::Carried?(c.by.empty()?std::string("taken"):c.by+" has it"):c.is==raid::Is::Lies?"goes home in "+std::to_string(c.left)+" s":std::string();
        if(const auto m=metres(c.at,0);!m.empty())sub+=(sub.empty()?"":", ")+m;
        label(c.at,1.2,c.own?std::string("Your crate"):std::string(jobs::SideNames[c.side%jobs::SidesMax])+" crate",sub,col,icons::Crate,gone&&c.own?2:next||gone?1:0);
        if(next||gone){overlay::Line up;up.color=(col&0xffffff)|0x90000000;up.width=3;up.points={{c.at[0],c.at[1],c.at[2]+1.6},{c.at[0],c.at[1],c.at[2]+std::clamp(away(c.at)*.12,8.,45.)}};s.lines.push_back(std::move(up));}}
    if(f.next&&!f.ready&&f.base&&!f.crates.empty()&&f.base->circle&&std::hypot(f.next->second.x-f.base->at.x,f.next->second.z-f.base->at.z)<1.5){   // he has one: that is where it goes
        isBase=true;const auto p=at(f.base->at);overlay::Line up;up.color=(cards::sideColor(f.base->side-1)&0xffffff)|0x90000000;up.width=3;up.points={{p[0],p[1],p[2]+1},{p[0],p[1],p[2]+std::clamp(away(p)*.12,8.,45.)}};s.lines.push_back(std::move(up));}
    // And from everywhere else an arrow at the edge of the picture (overlay.h pointer): whoever fell or turned round finds his way again.
    if(f.next&&!f.ready){const auto p=at(f.next->second);const auto* c=jobs::checkpointAt(*f.job,f.next->second);const bool air=c&&c->gate.on;
        if(away(p)>(air?4.:std::max(6.,double(f.nextRadius))))s.goal=overlay::Goal{{p[0],p[1],p[2]+(air?0:1.5)},f.next->first,metres(p,0),isBase?cards::sideColor(f.base->side-1):Next,
            air?icons::Hoop:isCrate?icons::Crate:isBase?icons::Shield:f.nextTalks?icons::Message:icons::Flag};}
    // The places that pull: each with what it does, its name while he is outside of it.
    if(jobs::portalsOf(*f.job)){const auto d=forceart::doors(*f.job);for(size_t i=0;i<d.all.size();++i){const auto& p=d.all[i];if(away(p.at)>FarMetres)continue;
            forceart::portal(s,p,d.tints[i],3.5f);for(auto& o:f.job->objects)if(o.id==p.id&&!o.name.empty())label(p.at,p.radius+.6,o.name,metres(p.at,0),d.tints[i],icons::Vortex,0);}}
    for(auto& o:f.job->objects){if(o.force.empty())continue;
        const auto l=forceart::look(o);if(l.kind==forcekinds::Id::Portal||away(l.at)-l.radius>FarMetres)continue;
        const auto* k=forcekinds::find(o.force);constexpr uint32_t Force=0xffffa4cb;const bool in=away(l.at)<l.radius;
        ring(o.id,l.at,l.kind==forcekinds::Id::Cannon?field::BarrelReach:l.radius,Force,in?.6f:1.6f,forcekinds::steep(l.kind));
        if(away(l.at)<260)forceart::draw(s,l,(Force&0xffffff)|0xC0000000,2.5f,rims_.ground());
        if(!in)label(l.at,2,o.name.empty()?std::string(k->title):o.name,metres(l.at,l.radius),Force,l.kind==forcekinds::Id::Pad?icons::Launch:l.kind==forcekinds::Id::Cannon?icons::Mortar:icons::Vortex,0);}
    if(f.next&&!f.ready&&f.nextTalks){const auto p=at(f.next->second);if(away(p)<=FarMetres&&away(p)>personkinds::CallMetres){   // somebody to talk to: no ring around them, and their own name when he is near
            overlay::Line up;up.color=(Next&0xffffff)|0x90000000;up.width=3;up.points={{p[0],p[1],p[2]+2.2},{p[0],p[1],p[2]+std::clamp(away(p)*.12,8.,45.)}};s.lines.push_back(std::move(up));label(p,2.1,f.next->first,metres(p,0),Next,icons::Message,1);}}
    else if(f.next&&!f.ready&&!isCrate&&!isBase){const auto p=at(f.next->second);const double r=std::max(2u,f.nextRadius);
        bool isZone=false;for(auto& a:f.job->areas)isZone|=a.capture&&route::ground(a.at,f.next->second)<1;
        const auto* ahead=jobs::checkpointAt(*f.job,f.next->second);const auto* then=f.then?jobs::checkpointAt(*f.job,f.then->first):nullptr;const bool air=ahead&&ahead->gate.on,airThen=then&&then->gate.on;
        if(air){forceart::gate(s,ahead->at,r,ahead->gate,Next,4.f,&f.eye);label(p,0,f.next->first,metres(p,0),Next,icons::Hoop,2);
            if(airThen)forceart::gate(s,then->at,std::max(2u,f.then->second),then->gate,(Next&0xffffff)|0x58000000,2.5f);
            if(f.then){const auto q=at(f.then->first);const double n=std::sqrt((q[0]-p[0])*(q[0]-p[0])+(q[1]-p[1])*(q[1]-p[1])+(q[2]-p[2])*(q[2]-p[2]));   // the way on from it, through the air
                if(n>2*r&&away(p)<=1500){const double from=r*1.3/n,to=std::min(.9,(r*1.3+std::clamp(n*.15,6.,40.))/n);auto part=[&](double k){return overlay::Vec3{p[0]+(q[0]-p[0])*k,p[1]+(q[1]-p[1])*k,p[2]+(q[2]-p[2])*k};};
                    overlay::Line w;w.color=(Next&0xffffff)|0xc0000000;w.width=3.5f;w.arrow=true;w.points={part(from),part(to)};s.lines.push_back(std::move(w));}}}
        else if(airThen)forceart::gate(s,then->at,std::max(2u,f.then->second),then->gate,(Next&0xffffff)|0x58000000,2.5f);
        if(!isZone&&!air&&away(p)-r<=FarMetres){ring("next",p,r,Next,away(p)<r?1.f:3.f,true);
            // A light over it, to be seen from behind a hill.
            overlay::Line up;up.color=(Next&0xffffff)|0x90000000;up.width=3;up.points={{p[0],p[1],p[2]+r*.2},{p[0],p[1],p[2]+std::clamp(away(p)*.12,8.,45.)}};s.lines.push_back(std::move(up));}
        if(!isZone&&!air&&!airThen&&f.then){const auto q=at(f.then->first);const double x=q[0]-p[0],y=q[1]-p[1],n=std::hypot(x,y),r2=std::max(2u,f.then->second);
            if(away(q)-r2<=FarMetres){ring("then",q,r2,(Next&0xffffff)|0x58000000,0,false);}
            if(n>r+r2+4&&away(p)-r<=200){const double l=std::clamp(n*.12,4.,14.),a=r+1.2,z=(q[2]-p[2])/n;overlay::Line w;w.color=(Next&0xffffff)|0xc0000000;w.width=3.5f;w.arrow=true;
                w.points={{p[0]+x/n*a,p[1]+y/n*a,p[2]+.4+std::clamp(z*a,-2.,2.)},{p[0]+x/n*(a+l),p[1]+y/n*(a+l),p[2]+.4+std::clamp(z*(a+l),-5.,5.)}};s.lines.push_back(std::move(w));}}}
    if(f.tour){size_t n=0;for(auto& c:f.job->checkpoints){const auto p=at(c.at);++n;if(away(p)>FarMetres*(c.gate.on?3:1))continue;
            if(c.gate.on){forceart::gate(s,c.at,std::max(2u,c.radius),c.gate,Next,3.f);label(p,c.gate.up,jobs::callName(c,n-1),"",Next,icons::Hoop,1);continue;}
            ring("cp"+std::to_string(n),p,std::max(2u,c.radius),Next,3.f,false);label(p,4,jobs::callName(c,n-1),"",Next,icons::Pin,1);}
        if(f.job->finish){const auto p=at(f.job->finish->at);if(away(p)<=FarMetres){ring("finish",p,std::max(2u,f.job->finish->radius),0xff7ee08a,3.f,true);label(p,4,"Finish","",0xff7ee08a,icons::Flag,1);}}
        for(auto& o:f.job->objects){if(o.cargo.empty()||cargokinds::own(o.cargo))continue;const auto p=at(o.spawn.at);if(away(p)<=FarMetres)label(p,1.5,"Cargo","",0xff66c9ff,icons::Crate,0);}}
    if(f.ready){const auto p=at(f.job->start.at);const double r=std::max(2u,f.job->start.radius);if(away(p)-r<=FarMetres)ring("start",p,r,Next,away(p)<r?1.f:3.f,true);}
    rims_.keep(alive);return s.goal||s.rings.size()+s.lines.size()>before;}
}
