#include "places.h"
#include "forcekinds.h"
#include <algorithm>
#include <cmath>
namespace mod::places {
namespace {
bool no(std::string* why,const std::string& text){if(why)*why=text;return false;}
}
bool stays(const jobs::Object& o){const auto* f=forcekinds::find(o.force);return !o.structure.empty()||!o.person.empty()||!o.sign.text.empty()||(f&&f->id==forcekinds::Id::Portal);}
std::optional<Made> of(const jobs::Job& draft,double metres,std::string* why){
    Made m;auto& j=m.job;j.name=draft.name;j.text=draft.text;j.start.at=draft.start.at;j.start.region=draft.start.region;j.start.radius=10;j.modes={jobs::Mode::Coop};j.objects.clear();
    jobs::Stage s;s.id="s1";j.stages={s};
    unsigned people=0;
    for(const auto& from:draft.objects){
        if(!stays(from)){++m.left;continue;}
        if(std::hypot(from.spawn.at.x-j.start.at.x,from.spawn.at.z-j.start.at.z)>metres){no(why,(from.name.empty()?std::string("Something"):from.name)+" stands more than "+std::to_string(int(metres))+" m from the start");return std::nullopt;}
        auto o=from;o.group.clear();o.moves={};people+=!o.person.empty();
        // People may walk about there, or to and fro on a route that lies in it: by the server's clock (strolls.h `round`). After nobody, and not only once somebody has talked to them.
        if(o.walks.any()){const jobs::Path* way=nullptr;for(const auto& p:draft.paths)if(p.id==o.walks.path)way=&p;
            bool inside=o.walks.as=="about";if(way&&o.walks.as=="route"){inside=way->decoded.size()>1;for(const auto& q:way->decoded)inside&=std::hypot(q.x-j.start.at.x,q.z-j.start.at.z)<=metres;}
            if(!inside)o.walks={};else{o.walks.told=o.walks.guides=false;o.walks.answer=0;
                if(o.walks.as=="route"&&std::none_of(j.paths.begin(),j.paths.end(),[&](const auto& p){return p.id==way->id;}))j.paths.push_back(*way);}}

        j.objects.push_back(std::move(o));}
    if(j.objects.empty()){no(why,"There is nothing in it yet that can stay: buildings, scenery, signs, portals or people");return std::nullopt;}
    if(j.objects.size()>ThingsMost){no(why,"At most "+std::to_string(ThingsMost)+" things in one place, this has "+std::to_string(j.objects.size()));return std::nullopt;}
    if(people>PeopleMost){no(why,"At most "+std::to_string(PeopleMost)+" people in one place, this has "+std::to_string(people));return std::nullopt;}
    if(j.name.empty()){no(why,"It needs a name");return std::nullopt;}
    // As anybody reads it: nothing is left in it that only this game understands.
    std::string bad;auto again=jobs::parse(jobs::canonical(j),&bad,true);if(!again){no(why,bad);return std::nullopt;}
    j=std::move(*again);return m;}
std::optional<Made> read(const std::string& document,double metres,std::string* why){
    const auto job=document.compare(0,5,"DSJ1-")==0?jobs::decodePaste(document,why):jobs::parse(document,why,true);
    if(!job)return std::nullopt;
    return of(*job,metres,why);}
bool free(double x,double z,double metres,double otherX,double otherZ,double otherMetres){return std::hypot(x-otherX,z-otherZ)>=metres+otherMetres+GapMetres;}
std::vector<const Listed*> near(const std::vector<Listed>& all,const jobs::Point& me,unsigned region,const std::vector<std::string>& shown){
    std::vector<std::pair<double,const Listed*>> v;
    for(const auto& p:all){if(p.region&&region&&p.region!=region)continue;   // on another map of the game, which has its own numbers
        const double d=std::hypot(p.at.x-me.x,p.at.z-me.z);
        if(d<=(std::find(shown.begin(),shown.end(),p.id)!=shown.end()?DropMetres:ShowMetres))v.push_back({d,&p});}
    std::sort(v.begin(),v.end(),[](auto& a,auto& b){return a.first!=b.first?a.first<b.first:a.second->id<b.second->id;});
    std::vector<const Listed*> out;for(size_t i=0;i<v.size()&&i<ShownMost;++i)out.push_back(v[i].second);
    return out;}
const Listed* beyond(const std::vector<Listed>& all,const std::string& from,unsigned region,int64_t clockMs,const std::function<bool(const std::string&)>& hidden){
    const Listed* here=nullptr;std::vector<const Listed*> to;for(const auto& p:all)if(p.id==from)here=&p;
    if(!here)return nullptr;
    for(const auto& p:all){if(p.hub==here->hub)continue;
#ifndef MUTANT_PLACE_BEYOND_MAP
        if(p.region&&region&&p.region!=region)continue;   // another map of the game: nobody walks there
#endif
        if(!hidden||!hidden(p.id))to.push_back(&p);}
    if(to.empty())return nullptr;
    std::sort(to.begin(),to.end(),[](auto* a,auto* b){return a->id<b->id;});return to[size_t(std::max<int64_t>(0,clockMs)/BeyondMs)%to.size()];}
jobs::Job together(const std::vector<std::pair<std::string,const jobs::Job*>>& places){
    jobs::Job all;for(const auto& [id,job]:places){for(auto p:job->paths){p.id=id+"/"+p.id;all.paths.push_back(std::move(p));}for(auto o:job->objects){o.id=id+"/"+o.id;if(!o.leads.empty())o.leads=id+"/"+o.leads;if(!o.walks.path.empty())o.walks.path=id+"/"+o.walks.path;all.objects.push_back(std::move(o));}}
    return all;}
bool inTheWay(const jobs::Job& place,const jobs::Job& played){
    struct Spot { double x,z,wide; };std::vector<Spot> at;const auto put=[&](const jobs::Point& p,double wide){if(std::hypot(p.x-place.start.at.x,p.z-place.start.at.z)<HubMetres+wide+WayMetres+40)at.push_back({p.x,p.z,wide+WayMetres});};   // (40: the widest thing)
    if(!played.start.anywhere)put(played.start.at,played.start.radius);
    if(played.finish)put(played.finish->at,played.finish->radius);
    for(const auto& c:played.checkpoints)put(jobs::middle(c),0);
#ifndef MUTANT_PLACE_WAY_AREAS
    for(const auto& a:played.areas){if(a.capture||a.side)put(jobs::middle(a),a.circle?a.radius:0);if(!a.circle)for(const auto& c:a.corners)put({c[0],0,c[1]},0);}   // (an area only for a trigger may be as wide as the land)
#endif
    if(played.line)for(const auto& p:played.line->decoded)put(p,0);
#ifndef MUTANT_PLACE_WAY_THINGS
    for(const auto& o:played.objects)put(o.spawn.at,jobs::standingRadius(o.structure));
#endif
    for(const auto& o:place.objects){const double wide=jobs::standingRadius(o.structure);for(const auto& s:at)if(std::hypot(o.spawn.at.x-s.x,o.spawn.at.z-s.z)<wide+s.wide)return true;}
    return false;}
}
