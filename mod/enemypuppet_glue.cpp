#include "enemypuppet_glue.h"
#include <stdexcept>
namespace mod::enemypuppet {
Glue::Glue(Factory f,GlueSettings s,std::function<void(const std::string&)> log)
    :factory_(std::move(f)),settings_(s),log_(log?std::move(log):[](const std::string&){}),
     fleet_([this](uint64_t key)->std::optional<Ops>{auto it=slots_.find(key);if(it==slots_.end()||!it->second.ops)return std::nullopt;return it->second.ops;},log_){}
Glue::Glue(discovery::Sampler& s,GlueSettings g,std::function<void(const std::string&)> log)
    :Glue([&s](uint64_t,uint64_t actor,uint64_t entity){return nativeOps(s,actor,entity);},g,std::move(log)){}
void Glue::tick(const std::vector<GlueMember>& ms,uint64_t now,bool cutscene,bool off){
    // The calls of each member's actor: made once per (actor, entity); a member whose actor changed gets new ones, one the build refuses is left alone.
    std::vector<Member> members;
    for(const auto& g:ms){
        auto& sl=slots_[g.key];
        if(sl.actor!=g.actor||sl.entity!=g.entity){sl=Slot{};sl.actor=g.actor;sl.entity=g.entity;}
        if(!sl.ops&&!sl.failed&&g.actor){
            try{sl.ops=factory_(g.key,g.actor,g.entity);}
            catch(const std::exception& e){sl.failed=true;broken_=true;log_(std::string("PUPPET member ")+std::to_string(g.key)+": no native calls: "+e.what()+"\n");}
        }
        Member m;m.key=g.key;m.distM=g.distM;m.mine=g.mine;m.noPlace=g.noPlace;m.loaded=g.entity!=0;
        m.frame.have=g.heard;m.frame.ageMs=g.heard?0:-1;m.frame.pos=g.at;m.frame.yaw=g.yaw;
        members.push_back(m);
    }
#ifdef MUTANT_GLUE_EARLY_ERASE
    for(auto it=slots_.begin();it!=slots_.end();){bool listed=false;for(const auto& m:ms)if(m.key==it->first){listed=true;break;}if(listed)++it;else it=slots_.erase(it);}
#endif
    FleetEnv fe;fe.now=double(now);fe.cutscene=cutscene;fe.off=off;fe.cap=settings_.cap;fe.hideWhenOwnerHidden=settings_.hideWhenOwnerHidden;
    fleet_.tick(members,fe);
    // Only now: the fleet gave back what it still held of the members no longer listed, through their calls.
    for(auto it=slots_.begin();it!=slots_.end();){bool listed=false;for(const auto& m:ms)if(m.key==it->first){listed=true;break;}if(listed)++it;else it=slots_.erase(it);}
}
void Glue::releaseAll(uint64_t now,const char* why){fleet_.releaseAll(double(now),why);}
std::string Glue::text() const {
    const auto& c=fleet_.counters();
    return "puppets: "+std::to_string(fleet_.frozen())+" frozen, "+std::to_string(fleet_.followed())+" followed; "+std::to_string(c.freezes)+" frozen in all, "
        +std::to_string(c.releases)+" given back, "+std::to_string(c.forgotten)+" forgotten, "+std::to_string(c.failed)+" failed"+(broken_?"; the game's calls differ":"");
}
}
