#include "buildmerge.h"
#include "scenejob.h"
#include "../world/json.h"
#include <set>
#include <stdexcept>
namespace mod::buildmerge {
namespace {
using V=json::Value;
bool same(const V* a,const V* b){return a==b||(a&&b&&a->dump()==b->dump());}
const V* field(const V& o,const std::string& k){for(auto& m:o.members())if(m.first==k)return &m.second;return nullptr;}
// What tells the elements of a list apart: their id, else what kind of thing it says (a goal, a condition, an action), with what it names.
std::string keyOf(const V& v){
    if(v.isString())return v.string();
    if(!v.isObject()||v.members().empty())return {};
    if(const V* i=field(v,"id");i&&i->isString())return "#"+i->string();
    const auto& m=v.members().front();return m.first+(m.second.isString()?":"+m.second.string():std::string());}
// What people say, their answers (the triggers name them by number) and the cameras of a scene come one after the other: never put together out of two.
bool ordered(const std::string& k){return k=="lines"||k=="answers"||k=="show";}
bool keyed(const V& a){std::set<std::string> s;for(auto& x:a.items()){const auto k=keyOf(x);if(k.empty()||!s.insert(k).second)return false;}return true;}
const V* element(const V& a,const std::string& k){for(auto& x:a.items())if(keyOf(x)==k)return &x;return nullptr;}
std::optional<V> three(const V* b,const V* m,const V* t){
    auto give=[](const V* v){return v?std::optional<V>(*v):std::nullopt;};
    if(same(m,t))return give(m);
    if(same(m,b))return give(t);
    if(same(t,b))return give(m);
    if(!m||!t)return give(m?m:t);
    // Another kind of thing (an area sets it off here, a checkpoint there): never half of each.
    if(m->isObject()&&t->isObject()&&!m->members().empty()&&!t->members().empty()&&m->members().front().first!=t->members().front().first)return *m;
    if(m->isObject()&&t->isObject()&&m->get("asset").string()!=t->get("asset").string())return *m;   // another thing under a name used before (undone, then something else placed)
    if(m->isObject()&&t->isObject()){
        V o=V::object();auto put=[&](const std::string& k){if(o.has(k))return;const V* was=b&&b->isObject()?field(*b,k):nullptr;if(ordered(k)&&field(*m,k)&&field(*t,k)){o.set(k,same(field(*m,k),was)?*field(*t,k):*field(*m,k));return;}
            if(auto v=three(was,field(*m,k),field(*t,k)))o.set(k,std::move(*v));};
        for(auto& x:t->members())put(x.first);
        for(auto& x:m->members())put(x.first);
        return o;}
    if(m->isArray()&&t->isArray()&&keyed(*m)&&keyed(*t)&&(!b||(b->isArray()&&keyed(*b)))){
        V a=V::array();std::set<std::string> done;auto put=[&](const std::string& k){if(!done.insert(k).second)return;if(auto v=three(b?element(*b,k):nullptr,element(*m,k),element(*t,k)))a.push(std::move(*v));};
        for(auto& x:t->items())put(keyOf(x));
        for(auto& x:m->items())put(keyOf(x));
        return a;}
    return *m;}
// What the two together left empty: a goal of no checkpoints, a trigger that does nothing.
void tidy(V& o){
    auto keep=[](const V& list,auto good){V a=V::array();for(auto& x:list.items())if(good(x))a.push(x);return a;};
    V stages=V::array();for(auto& s:o.get("stages").items()){V x=s;x.set("objectives",keep(s.get("objectives"),[](const V& g){return !g.has("reach")||!g.get("reach").items().empty();}));stages.push(x);}
    o.set("stages",stages);
    V all=V::array();for(auto& t:o.get("triggers").items()){V x=t;const V l=keep(t.get("do"),[](const V& a){return !a.has("place")||!a.get("place").items().empty();});if(l.items().empty())continue;x.set("do",l);all.push(x);}
    o.set("triggers",all);}
}
std::string merge(const std::string& base,const std::string& mine,const std::string& theirs){
    if(mine==base)return theirs;
    if(theirs==base||theirs==mine)return mine;
    const V b=json::Parser::parse(base,jobs::BytesMax),m=json::Parser::parse(mine,jobs::BytesMax),t=json::Parser::parse(theirs,jobs::BytesMax);
    auto v=three(&b,&m,&t);if(!v)return mine;
    tidy(*v);return v->dump();}
std::optional<jobs::Job> together(const std::string& base,const std::string& mine,const std::string& theirs,std::string* why){
    try{auto j=jobs::parse(merge(base,mine,theirs),why,true);if(!j)return std::nullopt;
        // Together they placed more than a job may have: the last ones go.
        for(size_t i=j->objects.size();i-->0;){const auto& o=j->objects[i];
            if((!o.vehicle.empty()&&jobs::vehiclesOf(*j)>vehiclekinds::Most)||(!o.weather.empty()&&jobs::weatherOf(*j)>skykinds::Most)||(!o.force.empty()&&jobs::forcesOf(*j)>forcekinds::Most)||(!o.person.empty()&&jobs::peopleOf(*j)>personkinds::PeopleMax)||(o.camera&&jobs::camerasOf(*j)>shotkinds::Most)||(!o.pick.empty()&&jobs::picksOf(*j)>pickkinds::Most)||(!o.sign.text.empty()&&jobs::signsOf(*j)>signkinds::Most)||(!o.cargo.empty()&&(cargokinds::own(o.cargo)?jobs::gearOf(*j)>cargokinds::GearMost:jobs::ownCargo(*j)>jobs::CasesMax)))j->objects.erase(j->objects.begin()+long(i));}
        scenejob::bringAll(*j);return scenejob::compose(*j,scenejob::objects(*j));}
    catch(const std::exception& e){if(why)*why=e.what();return std::nullopt;}}
}
