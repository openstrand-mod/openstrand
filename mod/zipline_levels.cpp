#include "zipline_levels.h"
#include "own_strand.h"
#include <algorithm>
namespace mod::ziplines {
void Levels::hear(const std::vector<groupevents::Answer>& reads){
    for(auto& a:reads){
        if(!a.read)continue;
        if(a.full)wanted_.clear();
        for(auto& e:a.events){
#ifndef MUTANT_ZIPLEVEL_KIND
            if(e.kind!="level")continue;
#endif
#ifndef MUTANT_ZIPLEVEL_VALUE
            if(e.key<0||e.key>=(int64_t(1)<<52)||e.value<2||e.value>MaxLevel)continue;
#endif
#ifndef MUTANT_ZIPLEVEL_LIMIT
            if(wanted_.size()>=MaxLevelNotices&&!wanted_.count(e.key))continue;
#endif
            auto& level=wanted_[e.key];level=std::max(level,uint32_t(e.value));}
    }
}
std::vector<Raise> Levels::step(const std::vector<Zip>& all){
    std::vector<Raise> out;
    decltype(tries_) next;
    for(auto& z:all){
#ifndef MUTANT_ZIPLEVEL_OWNER
        if(z.owner!=own_strand::Net||!standing(z))continue;
#endif
        if(z.online.empty())continue;
        auto f=wanted_.find(groupevents::levelKey(z.online));if(f==wanted_.end())continue;
#ifndef MUTANT_ZIPLEVEL_DOWNGRADE
        if(f->second<=z.level)continue;
#endif
        const Identity id{z.online,z.record};auto t=tries_[id];
        if(t.first!=f->second)t={f->second,0};
#ifndef MUTANT_ZIPLEVEL_RETRY
        if(t.second>=LevelTries){next[id]=t;continue;}
#endif
#ifndef MUTANT_ZIPLEVEL_CAP
        if(out.size()>=LevelsPerStep){next[id]=t;continue;}
#endif
        out.push_back({z.object,z.online,f->second});++t.second;next[id]=t;
    }
    tries_=std::move(next);
#ifdef MUTANT_ZIPLEVEL_DEFER
    wanted_.clear();
#endif
    return out;
}
}
