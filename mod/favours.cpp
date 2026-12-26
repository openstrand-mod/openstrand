#include "favours.h"
#include "cargokinds.h"
#include "passers.h"
#include <algorithm>
#include <cmath>
namespace mod::favours {
using jobs::Point;
namespace {
constexpr const char* Goods[]={"resins_small","metals","ceramics","chemicals","special_alloys","resins"};
constexpr const char* Thanks[]={"You really brought it. I had stopped looking down the road.","It is not even scratched. Who are you?","I waited three days for this. It was worth every one of them.","All that way, for me? Sit down for a moment.","Now I can finish what I began. Thank you."};
constexpr const char* Byes[]={"Tell them it arrived, if you see them again.","Mind the way back. It is longer than it looks.","If you ever need something, you know where I am.","There are not many who still do this."};
}
std::optional<Goal> choose(const std::vector<Goal>& all,const Point& here,uint64_t seed){
    std::vector<const Goal*> fit;
    for(const auto& g:all){const double d=std::hypot(g.at.x-here.x,g.at.z-here.z);
#ifndef MUTANT_FAVOURS_ANYWHERE
        if(!(d>=NearestM&&d<=FarthestM))continue;
#else
        (void)d;
#endif
        fit.push_back(&g);}
    if(fit.empty())return std::nullopt;
    std::sort(fit.begin(),fit.end(),[](auto* a,auto* b){return a->id<b->id;});
    return *fit[passers::mixed(seed,7)%fit.size()];}
jobs::Job parcel(const std::string& from,const Point& here,const Goal& goal,uint64_t seed,const std::vector<jobs::Object>& there){
    const auto known=[&](const std::string& s,bool looks){
#ifndef MUTANT_FAVOURS_TWICE
        for(const auto& o:there)if((looks?o.person:o.name)==s)return true;
#endif
        return !looks&&s==from;};
    const auto other=[&](auto of,unsigned first,bool looks){auto s=of(seed,first);for(unsigned i=0;i<24&&known(s,looks);++i)s=of(seed,100+first*40+i);return s;};
    const std::string to=other(passers::nameOf,8,false);
    jobs::Job j;j.id=JobId;j.name="A parcel for "+to;j.text=from+" asked you to take it along.";j.modes={jobs::Mode::Coop};
    j.start.at=here;j.start.radius=30;j.start.give={{Goods[passers::mixed(seed,10)%std::size(Goods)],1}};
    j.finish=jobs::Zone{goal.at,12};
    jobs::Object o;o.id="waits";o.person=other(passers::bodyOf,11,true);o.name=to;o.pose="stand";o.looks=true;o.spawn.at=goal.at;
    o.talk.lines={Thanks[passers::mixed(seed,12)%std::size(Thanks)],Byes[passers::mixed(seed,13)%std::size(Byes)]};o.talk.call="Over here!";
    j.objects.push_back(std::move(o));
    jobs::Objective bring;bring.kind=jobs::ObjectiveKind::Deliver;bring.cases=1;bring.to="finish";
    jobs::Objective hear;hear.kind=jobs::ObjectiveKind::Talk;hear.to="waits";
    j.stages={{"bring",false,{bring}},{"hear",false,{hear}}};
    j.format=jobs::formatOf(j);return j;}
}
