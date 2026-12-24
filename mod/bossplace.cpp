// The spawn registry's boss family on the Director (bossplace.h).
#include "bossplace.h"
namespace mod::bossplace {
namespace ba=mod::bossapi;namespace sr=mod::spawnreg;
std::optional<ba::Placement> of(const sr::Group& g,std::string& why){
    const auto k=ba::kindNamed(g.p.kind);if(!k){why="not a boss API kind";return std::nullopt;}
    ba::Placement p;p.kind=*k;p.at=g.p.at;p.count=g.p.count;p.spread=g.p.spread;
    if(const int r=g.p.options.number("move.radius",0);r>0)p.radius=r;   // a trap's hold radius (the clamps')
    {std::vector<ba::Vec3> pts;for(const auto& q:g.p.route)pts.push_back({q[0],q[1],q[2]});   // move.mode=route: the drawn route (a titan's own path)
     if(!pts.empty())p.route=ba::titanRoute(pts,g.p.routeMode=="loop");
     p.routeMode=g.p.routeMode=="pingpong"?1:g.p.routeMode=="once"?2:0;}
    p.follow=g.p.options.get("move.mode")=="follow";
    {auto& o=p.opts;const auto& q=g.p.options;   // the trap's boss options (bossapi TrapOptions)
     o.life=q.number("life",100);o.encounter=q.number("tar.encounter",0);o.engage=q.number("move.engage",0);
     if(q.has("weather"))o.weather=q.get("weather")=="off"?1:0;
     o.calm=q.get("aware")=="calm";
     if(q.get("lead")=="ride"||q.get("lead")=="boss"){o.led=o.calm=true;o.engage=0;}
#ifndef MUTANT_BOSSPLACE_DIVE_IGNORED
     if(q.has("kind.dive"))o.dive=q.get("kind.dive")=="true"?1:0;
#endif
     if(q.has("kind.fly"))o.fly=q.get("kind.fly")=="true"?1:0;}
    p.behaviour=p.opts.led?ba::Behaviour::Roam:g.p.behaviour==sr::Behaviour::Hold?ba::Behaviour::Hold:g.p.behaviour==sr::Behaviour::Toward?ba::Behaviour::Toward:ba::Behaviour::Roam;
    return p;
}
sr::Backend backend(Director d){
    using R=sr::Result;sr::Backend b;
    b.place=[d](const sr::Group& g,std::vector<uint64_t>& m,std::string& why){
        const auto p=of(g,why);if(!p)return R::Refused;
        for(auto key:d.place(*p,why))m.push_back(key);
        return m.empty()?R::Refused:R::Ok;};
    // In the world: a boss whose fight has its entity (the Director checks its record every tick); coming: queued
    // behind its arena load or asked (live sc3: two queued titans were counted alive).
    b.alive=[d](const sr::Group& g){uint32_t n=0;for(auto key:g.members)n+=d.present(uint32_t(key));return n;};
    b.coming=[d](const sr::Group& g){uint32_t n=0;for(auto key:g.members)n+=d.coming(uint32_t(key));return n;};
    b.release=[d](const sr::Group& g,std::string&){std::string why;for(auto key:g.members)d.release(uint32_t(key),why);return R::Ok;};   // the Director ends them
    b.refused=[d](const sr::Group& g){std::string w;for(auto key:g.members){const auto r=d.refusedWhy(uint32_t(key));if(r.empty())return std::string();w=r;}return w;};
    return b;
}
}
