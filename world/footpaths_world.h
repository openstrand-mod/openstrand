// Footpaths walked together: the World's part (README "Footpaths walked together"; the logic is footpaths.h).
// Included once, at the end of world.cpp (its helpers ok, refuse and fnv are this file's too); not a header for others.
namespace world {
// Whose walks the others get: the rule `footpaths` (everyone, members or nobody); a banned player's never.
bool World::walksShared(const Player& p) const {
#ifndef MUTANT_FOOTPATH_POLICY
    if(p.banned||policy_.footpaths=="nobody")return false;
    if(policy_.footpaths=="members"&&!p.member)return false;
#else
    (void)p;
#endif
    return true;
}
// May this player be handed this road now: never his own (his game has it), a walk of someone whose walks are shared,
// not faded.
bool World::roadFor(const footpaths::Road& r,const std::string& player,int64_t now) const {
#ifndef MUTANT_FOOTPATH_OWN
    if(r.creator==player)return false;
#endif
    const Player* p=playerById(r.creator);
    return p&&walksShared(*p)&&footpaths::fresh(r,now,policy_.footpathDays);
}
void World::footpathsPrune(int64_t now){
    for(auto it=roads_.begin();it!=roads_.end();){
        if(footpaths::fresh(it->second,now,policy_.footpathDays)){++it;continue;}
        it=roads_.erase(it);dirty_=true;++changes_;}
}
std::string World::roadId(const std::string& creator){
    std::string id;
    while(id.empty()||roads_.count(id)){
        id="o";uint64_t h=common::fnv1a64Seeded(creator,nextObject_++*0x9e3779b97f4a7c15ull);
        for(int i=1;i<int(footpaths::IdChars);++i){id+=Digits62[h%62];h/=62;if(i%10==0)h=common::fnv1a64Seeded(id,h^nextObject_);}}
    return id;
}
json::Value World::footpathAnswer(const Player& me,const footpaths::Ask& ask,int64_t now){
    footpathsPrune(now);
    std::vector<const footpaths::Road*> candidates;
    for(auto& k:roads_)if(roadFor(k.second,me.id,now)&&footpaths::touches(k.second,ask))candidates.push_back(&k.second);
    Value list=Value::array();
    for(auto* r:footpaths::choose(candidates,ask,now,policy_.footpathDays))list.push(footpaths::response(*r));
    if(!list.items().empty())note("footpaths for "+me.name+": "+std::to_string(list.items().size())+" of "+std::to_string(candidates.size())+" near area "+std::to_string(ask.q));
    return list;
}
// The game's road calls; `handled` false for any other name.
Reply World::footpathGateway(const Player& me,const std::string& name,const json::Value& in,int64_t now,bool& handled){
    handled=true;
    if(name=="createRoad"){
        footpaths::Road r;const std::string why=footpaths::parse(in,r);
        if(!why.empty()){note("refused createRoad from "+me.name+": "+why);return refuse(400,"bad-road",why);}
        footpathsPrune(now);
        r.creator=me.id;r.made=now;r.id=roadId(me.id);r.stamp=++stamps_;
        for(auto& id:footpaths::overflow(roads_,r))roads_.erase(id);
        roads_[r.id]=r;dirty_=true;++changes_;
        note("footpath "+r.id+" walked by "+me.name+" from "+std::to_string(r.sid)+" to "+std::to_string(r.eid)+" ("+std::to_string(r.len)+" m)");
        return ok(footpaths::response(r));}
    if(name=="getRoadData"){
        auto found=roads_.find(in.get("id").string());
#ifndef MUTANT_FOOTPATH_GET_UNSHARED
        if(found==roads_.end()||(found->second.creator!=me.id&&!roadFor(found->second,me.id,now)))return refuse(404,"no-road","no such footpath for you");
#else
        if(found==roads_.end())return refuse(404,"no-road","no such footpath");
#endif
        Value out=Value::object();out.set("data",found->second.data);return ok(out);}
    if(name=="deleteRoads"){
        // The game takes back walks of its own that a newer one replaced. The key it sends them under was not read
        // (game_offsets.md), so every text in the body's lists counts as an id (or an entry's `id`); only his own go.
        std::set<std::string> ids;
        for(auto& m:in.members())for(auto& e:m.second.items()){
            if(e.isString())ids.insert(e.string());else if(e.get("id").isString())ids.insert(e.get("id").string());
            if(ids.size()>=footpaths::MaxPerPlayer)break;}
        size_t gone=0;
        for(auto& id:ids){auto found=roads_.find(id);
#ifndef MUTANT_FOOTPATH_DELETE_ANY
            if(found==roads_.end()||found->second.creator!=me.id)continue;
#else
            if(found==roads_.end())continue;
#endif
            roads_.erase(found);++gone;}
        if(gone){dirty_=true;++changes_;note(std::to_string(gone)+" footpaths of "+me.name+" taken back by their game");}
        return ok(Value::object());}
    handled=false;return ok(Value::object());
}
// The mod's read (group_footpaths): how many walks of others he may be handed came after `since`, and their areas, so
// his game can be asked to look for them at once instead of at its next arrival somewhere.
Reply World::footpathRead(const std::string& token,const std::string& since,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    auto* me=chatPlayer(token,now);
#ifndef MUTANT_FOOTPATH_READ_TOKEN
    if(!me)return noticeTokenRefused();
#endif
    const std::string myId=me?me->id:std::string();
    uint64_t after=0;bool full=true;const std::string mark=epoch_+"-";
    if(since.size()>mark.size()&&since.size()<=mark.size()+19&&since.compare(0,mark.size(),mark)==0){
        uint64_t n=0;bool digits=true;for(size_t i=mark.size();i<since.size();++i){digits=digits&&since[i]>='0'&&since[i]<='9';if(digits)n=n*10+uint64_t(since[i]-'0');}
        if(digits&&n<=stamps_){after=n;full=false;}}
    const bool on=policy_.footpaths!="nobody";
    int64_t count=0;std::set<int64_t> areas;
    for(auto& k:roads_){
        const footpaths::Road& r=k.second;
#ifndef MUTANT_FOOTPATH_READ_OWN
        if(!roadFor(r,myId,now))continue;
#else
        if(r.creator!=myId&&!roadFor(r,myId,now))continue;
#endif
        if(!full&&r.stamp<=after)continue;
        ++count;
        for(auto q:{r.sq,r.eq})if(q>=0&&areas.size()<footpaths::MaxVia)areas.insert(q);}
    Value list=Value::array();for(auto q:areas)list.push(q);
    Value out=Value::object();out.set("format",1);out.set("on",on);out.set("version",epoch_+"-"+std::to_string(stamps_));out.set("full",full);
    out.set("wait_ms",timers().footpathWaitMs);out.set("count",count);out.set("areas",list);
    return ok(out);
}
void World::footpathsSave(json::Value& out) const {
#ifndef MUTANT_FOOTPATH_SAVE_LOST
    Value list=Value::array();for(auto& k:roads_)list.push(footpaths::save(k.second));
    if(!list.items().empty())out.set("footpaths",list);
#else
    (void)out;
#endif
}
void World::footpathsLoad(const json::Value& v){
    roads_.clear();
    if(v.has("footpaths")&&v.get("footpaths").kind()!=Value::Array)throw std::runtime_error("world file: bad footpaths");
    for(auto& e:v.get("footpaths").items()){
        footpaths::Road r;
        if(!footpaths::load(e,r)||!playerById(r.creator)||roads_.count(r.id))throw std::runtime_error("world file: bad footpaths");
        roads_[r.id]=r;}
}
size_t World::footpathsDrop(const std::string& player){
    size_t n=0;
    for(auto it=roads_.begin();it!=roads_.end();)if(it->second.creator==player){it=roads_.erase(it);++n;}else ++it;
    if(n){dirty_=true;++changes_;note(std::to_string(n)+" footpaths of "+player+" taken back");}
    return n;
}
}
