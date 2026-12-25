#include "scene.h"
#include <algorithm>
#include <cmath>
namespace mod::scene {
const char* kindName(Kind k){static const char* const n[]={"start","finish","checkpoint","area","enemy","structure","cargo","vehicle","patrol","weather","force","person","camera","pick","sign"};return n[size_t(k)];}
bool Object::operator==(const Object& o) const {
    return id==o.id&&kind==o.kind&&asset==o.asset&&name==o.name&&at.x==o.at.x&&at.y==o.at.y&&at.z==o.at.z&&yaw==o.yaw&&lift==o.lift&&tilt==o.tilt&&radius==o.radius
        &&count==o.count&&group==o.group&&options==o.options&&behaviour==o.behaviour&&corners==o.corners&&band==o.band&&low==o.low&&high==o.high;}
float turned(float yaw,float degrees){float v=std::fmod(yaw+degrees,360.f);if(v<0)v+=360.f;return v>=360.f?0.f:v;}
namespace {
std::string things(size_t n){return n==1?"1 thing":std::to_string(n)+" things";}
// The number of "o12", and of "o12b" (one of someone who builds along: tail).
uint64_t numberOf(const std::string& id){uint64_t n=0;if(id.size()<2||id.size()>19)return 0;size_t i=1;for(;i<id.size()&&id[i]>='0'&&id[i]<='9';++i)n=n*10+uint64_t(id[i]-'0');for(;i<id.size();++i)if(id[i]<'a'||id[i]>'z')return 0;return n;}
}
std::string& tail(){static std::string t;return t;}
const Object* Scene::find(const std::string& id) const {auto it=index_.find(id);return it==index_.end()?nullptr:&objects_[it->second];}
std::vector<std::string> Scene::known(const std::vector<std::string>& ids) const {
    std::vector<std::string> v;std::set<std::string> seen;for(auto& id:ids)if(index_.count(id)&&seen.insert(id).second)v.push_back(id);return v;}
void Scene::reindex(size_t from){
    if(!from)index_.clear();
    for(size_t i=from;i<objects_.size();++i)index_[objects_[i].id]=i;}
// One object put as the edit says: its after (forward) or its before.
void Scene::put(const Change& c,bool forward){
    const auto& to=forward?c.after:c.before;auto it=index_.find(c.id);
    if(!to){if(it==index_.end())return;
        const size_t at=it->second;index_.erase(it);objects_.erase(objects_.begin()+long(at));reindex(at);
        selected_.erase(std::remove(selected_.begin(),selected_.end(),c.id),selected_.end());return;}
    // An id another player used is never given out here.
    lastId_=std::max(lastId_,numberOf(to->id));if(!to->group.empty())lastGroup_=std::max(lastGroup_,numberOf(to->group));
    if(it!=index_.end()){objects_[it->second]=*to;return;}
    const size_t at=std::min(c.index,objects_.size());objects_.insert(objects_.begin()+long(at),*to);reindex(at);
}
void Scene::commit(Edit e){
    ++revision_;redo_.clear();
    if(open_){
        // A drag moves the same object many times: the step keeps its first before and its last after.
        for(auto& c:e.changes){
            auto it=std::find_if(open_->changes.begin(),open_->changes.end(),[&](const Change& o){return o.id==c.id;});
            if(it==open_->changes.end())open_->changes.push_back(std::move(c));else it->after=std::move(c.after);}
        return;}
    undo_.push_back(std::move(e));if(undo_.size()>HistoryMax)undo_.pop_front();
}
void Scene::begin(){if(!open_)open_=Edit{};}
bool Scene::end(const std::string& what){
    if(!open_)return false;
    Edit e=std::move(*open_);open_.reset();
    e.changes.erase(std::remove_if(e.changes.begin(),e.changes.end(),[](const Change& c){return c.before==c.after;}),e.changes.end());
    if(e.changes.empty())return false;
    e.what=what;undo_.push_back(std::move(e));if(undo_.size()>HistoryMax)undo_.pop_front();return true;
}
void Scene::cancel(){
    if(!open_)return;
    const Edit e=std::move(*open_);open_.reset();
    for(auto it=e.changes.rbegin();it!=e.changes.rend();++it)put(*it,false);
    ++revision_;
}
std::string Scene::undo(){
    if(!canUndo())return {};
    Edit e=std::move(undo_.back());undo_.pop_back();
#ifndef MUTANT_SCENE_UNDO_ORDER
    for(auto it=e.changes.rbegin();it!=e.changes.rend();++it)put(*it,false);
#else
    for(auto& c:e.changes)put(c,false);
#endif
    ++revision_;auto what=e.what;redo_.push_back(std::move(e));return what;
}
std::string Scene::redo(){
    if(!canRedo())return {};
    Edit e=std::move(redo_.back());redo_.pop_back();for(auto& c:e.changes)put(c,true);
    ++revision_;auto what=e.what;undo_.push_back(std::move(e));return what;
}
void Scene::apply(const Edit& e){for(auto& c:e.changes)put(c,true);++revision_;}
void Scene::load(std::vector<Object> l){
    objects_=std::move(l);selected_.clear();undo_.clear();redo_.clear();open_.reset();lastId_=lastGroup_=0;reindex();++revision_;
    for(auto& o:objects_){lastId_=std::max(lastId_,numberOf(o.id));if(!o.group.empty())lastGroup_=std::max(lastGroup_,numberOf(o.group));}
}
namespace {
std::string idFor(Kind k,uint64_t n){return k==Kind::Start?"start":k==Kind::Finish?"finish":(k==Kind::Checkpoint?"c":k==Kind::Area?"a":"o")+std::to_string(n)+tail();}
}
std::string Scene::place(Object o){
    if((o.kind==Kind::Start||o.kind==Kind::Finish)&&find(kindName(o.kind))){   // a job has one of each: it goes there
        const std::string id=kindName(o.kind);moveTo(id,o.at);selected_={id};return id;}
#ifndef MUTANT_SCENE_ID_REUSED
    o.id=idFor(o.kind,++lastId_);
#else
    o.id="o"+std::to_string(objects_.size()+1);
#endif
    o.yaw=turned(o.yaw,0);Change c{o.id,std::nullopt,o,objects_.size()};put(c,true);selected_={o.id};
    commit({std::string("Placed ")+(o.asset.empty()?kindName(o.kind):o.asset),{c}});return o.id;
}
bool Scene::remove(const std::vector<std::string>& ids){
    Edit e;for(auto& id:known(ids)){Change c{id,*find(id),std::nullopt,index_.at(id)};put(c,true);e.changes.push_back(std::move(c));}
    if(e.changes.empty())return false;
    e.what="Deleted "+things(e.changes.size());commit(std::move(e));return true;
}
bool Scene::change(const std::vector<std::string>& ids,const std::string& what,const std::function<void(Object&)>& f){
    Edit e;e.what=what;
    for(auto& id:known(ids)){const Object was=*find(id);Object now=was;f(now);now.id=was.id;now.kind=was.kind;now.yaw=turned(now.yaw,0);
        if(now==was)continue;
        Change c{id,was,now,index_.at(id)};put(c,true);e.changes.push_back(std::move(c));}
    if(e.changes.empty())return false;
    commit(std::move(e));return true;
}
bool Scene::move(const std::vector<std::string>& ids,Point by){
    return change(ids,"Moved "+things(known(ids).size()),[&](Object& o){o.at.x+=by.x;o.at.y+=by.y;o.at.z+=by.z;});}
bool Scene::moveTo(const std::string& id,Point to){return change({id},"Moved 1 thing",[&](Object& o){o.at=to;});}
bool Scene::turn(const std::vector<std::string>& ids,float degrees){
    const auto k=known(ids);if(k.empty())return false;
    double cx=0,cz=0;for(auto& id:k){const auto& at=find(id)->at;cx+=at.x;cz+=at.z;}
    cx/=double(k.size());cz/=double(k.size());
    const double r=double(degrees)*3.14159265358979323846/180,s=std::sin(r),c=std::cos(r);
    return change(k,"Turned "+things(k.size()),[&](Object& o){
#ifndef MUTANT_SCENE_TURN_IN_PLACE
        if(k.size()>1){const double x=o.at.x-cx,z=o.at.z-cz;o.at.x=decltype(o.at.x)(cx+x*c-z*s);o.at.z=decltype(o.at.z)(cz+x*s+z*c);}
#endif
        for(auto& k2:o.corners){const double x=k2[0],z=k2[1];k2={x*c-z*s,x*s+z*c};}
        o.yaw=turned(o.yaw,degrees);});
}
std::vector<std::string> Scene::copy(const std::vector<std::string>& ids,Point by){
    std::vector<std::string> made;Edit e;std::map<std::string,std::string> groups;
    for(auto& id:known(ids)){Object o=*find(id);
        if(o.kind==Kind::Start||o.kind==Kind::Finish||o.kind==Kind::Patrol)continue;   // a job has one of each; a route goes with who walks it
        o.id=idFor(o.kind,++lastId_);o.at.x+=by.x;o.at.y+=by.y;o.at.z+=by.z;
#ifndef MUTANT_SCENE_COPY_SAME_GROUP
        if(!o.group.empty()){auto& g=groups[o.group];if(g.empty())g="g"+std::to_string(++lastGroup_)+tail();o.group=g;}
#endif
        Change c{o.id,std::nullopt,o,objects_.size()};put(c,true);e.changes.push_back(c);made.push_back(o.id);}
    if(made.empty())return made;
    e.what="Copied "+things(made.size());commit(std::move(e));selected_=made;return made;
}
bool Scene::group(const std::vector<std::string>& ids){
    const auto k=known(ids);if(k.size()<2)return false;
    const std::string g="g"+std::to_string(++lastGroup_)+tail();return change(k,"Grouped "+things(k.size()),[&](Object& o){o.group=g;});}
bool Scene::ungroup(const std::vector<std::string>& ids){return change(ids,"Ungrouped",[](Object& o){o.group.clear();});}
void Scene::select(const std::string& id,bool add){
    const Object* o=find(id);if(!o){if(!add)selected_.clear();return;}
    std::vector<std::string> with{id};
    if(!o->group.empty()){with.clear();for(auto& x:objects_)if(x.group==o->group)with.push_back(x.id);}
    if(!add){selected_=with;return;}
    const bool out=std::find(selected_.begin(),selected_.end(),id)!=selected_.end();
    for(auto& w:with){auto it=std::find(selected_.begin(),selected_.end(),w);
        if(out){if(it!=selected_.end())selected_.erase(it);}else if(it==selected_.end())selected_.push_back(w);}
}
size_t Scene::selectWithin(Point p,double metres){
    selected_.clear();for(auto& o:objects_)if(route::ground(o.at,p)<=metres)selected_.push_back(o.id);return selected_.size();}
std::string Scene::pick(Point from,Point to,double metres) const {
    const double dx=double(to.x)-from.x,dy=double(to.y)-from.y,dz=double(to.z)-from.z,len=std::sqrt(dx*dx+dy*dy+dz*dz);
    if(!(len>1e-6))return {};
    std::string best;double bestAlong=0;
    for(auto& o:objects_){
        const double x=double(o.at.x)-from.x,y=double(o.at.y)+(o.kind==Kind::Pick||o.kind==Kind::Sign?o.lift*.1:0)-from.y,z=double(o.at.z)-from.z,along=(x*dx+y*dy+z*dz)/len;   // (what floats is pointed at up there)
#ifndef MUTANT_SCENE_PICK_BEHIND
        if(along<=0)continue;
#endif
        const double off=std::sqrt(std::max(0.0,x*x+y*y+z*z-along*along));
        if(o.kind==Kind::Camera&&x*x+y*y+z*z<9)continue;                          // the one he looks out of
        if(off<=std::max(metres,std::fabs(along)/25)&&(best.empty()||along<bestAlong)){best=o.id;bestAlong=along;}}
    return best;
}
std::string Scene::next(const std::string& id,int step) const {
    if(objects_.empty())return {};
    auto it=index_.find(id);const long n=long(objects_.size());
    if(it==index_.end())return objects_[step<0?size_t(n-1):0].id;
    return objects_[size_t(((long(it->second)+step)%n+n)%n)].id;
}
}
