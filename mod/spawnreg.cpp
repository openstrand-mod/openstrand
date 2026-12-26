#include "spawnreg.h"
#include "formation.h"
#include <algorithm>
#include <cstring>
#include <cmath>
#include <iomanip>
#include <sstream>
namespace mod::spawnreg {
namespace {
std::string where(const Vec3& v){std::ostringstream o;o<<std::fixed<<std::setprecision(1)<<v[0]<<" "<<v[1]<<" "<<v[2];return o.str();}
bool finite(const Vec3& v){return std::all_of(v.begin(),v.end(),[](double x){return std::isfinite(x)&&std::fabs(x)<200000;});}
bool live(State s){return s==State::Queued||s==State::Placing||s==State::Alive||s==State::Releasing;}
std::optional<double> real(const std::string& t){try{size_t used=0;const double v=std::stod(t,&used);if(used!=t.size()||!std::isfinite(v))return std::nullopt;return v;}catch(const std::exception&){return std::nullopt;}}
std::optional<uint32_t> whole(const std::string& t,uint32_t lo,uint32_t hi){
    if(t.empty()||t.size()>9||t.find_first_not_of("0123456789")!=std::string::npos)return std::nullopt;
    const unsigned long v=std::stoul(t);if(v<lo||v>hi)return std::nullopt;return uint32_t(v);}
}
namespace life {
const char* name(Life l){static const char* const n[]={"standing","down","dead","removed","unknown"};return n[size_t(l)];}
Life classify(Body b,const Read& r){
    if(!r.live)return Life::Removed;   // left the world (or its actor is another's now)
    if(b==Body::Other)return Life::Standing;
    if(!r.read)return Life::Unknown;
    if(b==Body::Gazer){
#ifndef MUTANT_LIFE_GAZER_FLAG_ONLY
        if(!(r.life>0))return Life::Dead;   // every kill is life 0 (a NaN reads dead too)
#endif
        return r.flags&GazerDead?Life::Dead:Life::Standing;}
    switch(r.state){
        case 1:case 2:return Life::Standing;
        case 3:return Life::Dead;
        case 4:return Life::Down;
        case 5:return Life::Removed;
        default:return Life::Unknown;}
}
bool fallen(Life l,bool down){
    switch(l){
        case Life::Dead:case Life::Removed:return true;
#ifndef MUTANT_LIFE_DOWN_STANDS
        case Life::Down:return down;
#else
        case Life::Down:(void)down;return false;   // the mutant: a knocked-out member never counts as beaten
#endif
#ifndef MUTANT_LIFE_UNKNOWN_FALLEN
        default:return false;   // standing, or unread: never beaten on a read that failed
#else
        case Life::Unknown:return true;   // the mutant: an unread member counts as beaten
        default:return false;
#endif
    }
}
bool downCounts(const trapopts::Options& o){
#ifndef MUTANT_LIFE_DEAD_OPTION_IGNORED
    return o.get("beaten")!="dead";
#else
    (void)o;return true;
#endif
}
Life seenFirst(Life l,bool& seen){
#ifndef MUTANT_LIFE_UNSEEN_REMOVED
    if(l==Life::Removed&&!seen)return Life::Unknown;
#endif
    if(l!=Life::Unknown)seen=true;
    return l;
}
uint32_t standing(const std::vector<Life>& lives,bool down){uint32_t n=0;for(auto l:lives)n+=!fallen(l,down);return n;}
}
const char* name(State s){static const char* const n[]={"queued","placing","alive","releasing","gone","refused"};return n[size_t(s)];}
std::vector<Vec3> points(const Vec3& at,uint32_t count,double spread){
    std::vector<Vec3> out;for(auto& o:formation::offsets(count,spread))out.push_back({at[0]+o[0],at[1]+o[1],at[2]});
    return out;
}
std::vector<Vec3> points(const Placement& p){
    std::vector<Vec3> out;for(auto& o:formation::offsets(p.count,p.spread<0?0:p.spread,p.options.get("formation"),double(p.yaw)))out.push_back({p.at[0]+o[0],p.at[1]+o[1],p.at[2]});
    return out;
}
std::string status(const std::string& kind){
    const auto* k=spawnkinds::find(kind);
    if(!k)return "no such kind \""+kind+"\"";
    if(!spawnkinds::ready(*k))return spawnkinds::refusal(*k);
    return {};
}
uint32_t poolFor(uint32_t wanted,uint32_t limit){
#ifdef MUTANT_SPAWNREG_POOL_EXACT
    (void)limit;return wanted;
#else
    return std::max(wanted,std::min(limit,std::max(2*wanted,PoolMin)));
#endif
}
std::string ByteWatch::step(const std::vector<uint8_t>& now,size_t most){
    std::ostringstream o;size_t shown=0,more=0;
    auto word=[](const std::vector<uint8_t>& b,size_t at){uint32_t v=0;std::memcpy(&v,b.data()+at,std::min<size_t>(4,b.size()-at));return v;};
    for(size_t at=0;at+4<=now.size();at+=4){
        const uint32_t v=word(now,at);
#ifndef MUTANT_SPAWNREG_WATCH_FIRST
        const bool changed=seen_?(at+4>last_.size()||word(last_,at)!=v):v!=0;
#else
        const bool changed=seen_&&(at+4>last_.size()||word(last_,at)!=v);
#endif
        if(!changed)continue;
        if(shown<most){o<<(shown?" ":"")<<"+0x"<<std::hex<<at<<" ";if(seen_&&at+4<=last_.size())o<<"0x"<<word(last_,at)<<"->";o<<"0x"<<v<<std::dec;++shown;}
        else ++more;}
    if(more)o<<" ("<<more<<" more)";
    last_=now;seen_=true;return o.str();
}
std::string ownerOfTag(uint32_t tag){return "tag:"+std::to_string(tag);}
uint32_t Registry::wanted(const std::string& kind)const{
    uint32_t n=0;
    for(const auto& [key,g]:groups_){if(g.p.kind!=kind||!live(g.state))continue;
        n+=g.state==State::Queued||g.state==State::Placing?g.p.count:g.alive;}
    return n;
}
bool Registry::busy()const{
    for(const auto& [key,g]:groups_)if(live(g.state))return true;
    for(const auto& [kind,l]:loads_)if(!l.idle||l.stale||l.state!=Load::Ready)return true;   // a lingering load is not busy
    return false;
}
bool Registry::hold(const std::string& kind){
    if(!preload(kind,0))return false;
    preloads_[kind]=UINT64_MAX;dropIdle_=false;return true;
}
void Registry::releaseHolds(){
    for(auto it=preloads_.begin();it!=preloads_.end();)it=it->second==UINT64_MAX?preloads_.erase(it):std::next(it);
    dropIdle_=true;
}
bool Registry::preload(const std::string& kind,uint64_t now){
    const auto* k=spawnkinds::find(kind);
    if(!k||!backends_[size_t(k->family)].pooled||!spawnkinds::ready(*k))return false;
    preloads_[kind]=now+PreloadMs;return true;
}
std::vector<uint32_t> Registry::keysOf(const std::string& owner)const{
    std::vector<uint32_t> v;for(const auto& [key,g]:groups_)if(g.p.owner==owner&&live(g.state))v.push_back(key);return v;}
uint32_t Registry::place(const Placement& in,std::string& why){
    const auto* k=spawnkinds::find(in.kind);
    if(!k){why="no such kind \""+in.kind+"\"";return 0;}
#ifndef MUTANT_SPAWNREG_FORCE_ANY
    const bool forced=in.force&&in.owner=="lab";
#else
    const bool forced=in.force;
#endif
    if(!spawnkinds::ready(*k)&&!forced){why=in.kind+" is refused in this build: "+spawnkinds::refusal(*k);return 0;}
    if(!has(k->family)){why=std::string("no ")+spawnkinds::familyName(k->family)+" spawner in this build";return 0;}
    if(in.count<1||in.count>spawnkinds::CountMax){why="count 1.."+std::to_string(spawnkinds::CountMax);return 0;}
#ifndef MUTANT_SPAWNREG_BEHAVIOUR
    if(!spawnkinds::allows(*k,in.behaviour)){why=in.kind+" cannot "+spawnkinds::behaviourName(in.behaviour)+": "+k->what;return 0;}
#endif
    Placement p=in;if(p.spread<0)p.spread=k->spread;
    if(!finite(p.at)||!std::isfinite(p.spread)||p.spread>spawnkinds::SpreadMax||!std::isfinite(p.yaw)){why="the point, spread or yaw is out of range";return 0;}
    if(in.kind=="btarea"&&p.spread<10){why="a BT area's radius (spread) is 10 to 500 m";return 0;}
    // The trap's options (trapopts.h): one of another kind is refused, and so is one whose effect is not built, by name.
    if(auto w=trapopts::check(in.options,in.kind,in.behaviour);!w.empty()){why=w;return 0;}
    if(auto w=trapopts::unbuilt(in.options,in.kind,in.behaviour);!w.empty()){why=w;return 0;}
#ifndef MUTANT_SPAWNREG_ROUTE_EMPTY
    if(in.options.get("move.mode")=="route"&&in.route.size()<1){why="move.route "+in.options.get("move.route")+" came without its points (a job posts them as route.points)";return 0;}
#endif
#ifndef MUTANT_SPAWNREG_LIMIT
    if(wanted(in.kind)+in.count>k->limit){why=std::to_string(wanted(in.kind))+" "+in.kind+" alive or queued: at most "+std::to_string(k->limit)+" at once (the spawner's ceiling)";return 0;}
#endif
    // Waves (wave.count, wave.every): the group again every so many seconds, each its own group under the same owner;
    // respawn (respawn.times, respawn.seconds): each group placed again so long after it is beaten.
    const uint32_t waves=uint32_t(std::max(1,in.options.number("wave.count",1)));
#ifndef MUTANT_SPAWNREG_LIMIT
    if(waves>1&&wanted(in.kind)+in.count*waves>k->limit){why=std::to_string(waves)+" waves of "+std::to_string(in.count)+" "+in.kind+": at most "+std::to_string(k->limit)+" at once (the spawner's ceiling)";return 0;}
#endif
#ifndef MUTANT_SPAWNREG_HIGGS_NONLAB
    // Live multi-unit Higgs behaviour is unverified (research/multi-higgs.md): lab-gated above 1 until verified live.
    if(in.kind=="higgs"&&in.owner!="lab"&&(wanted("higgs")+in.count>1||(waves>1&&wanted("higgs")+in.count*waves>1))){
        why="more than one higgs at once is lab-only until verified live";return 0;}
#endif
    const uint64_t every=uint64_t(in.options.number("wave.every",30))*1000;
    const uint64_t wait=uint64_t(std::max(0,in.options.number("wait",0)))*1000;   // the whole group, and so each of its waves, that much later
    const uint32_t respawns=in.options.has("respawn.times")||in.options.has("respawn.seconds")?uint32_t(in.options.number("respawn.times",1)):0;
    uint32_t first=0;
    for(uint32_t w=0;w<waves;++w){
        uint32_t key=next_++;if(!next_)next_=1;
        while(groups_.count(key)){key=next_++;if(!next_)next_=1;}
        Group g;g.key=key;g.p=p;g.offset=wait+w*every;g.respawns=respawns;groups_[key]=g;
        if(!first)first=key;}
    return first;
}
std::vector<uint64_t> Registry::bossMembers(const std::string& owner)const{
    std::vector<uint64_t> v;
    for(const auto& [key,g]:groups_){if(g.p.owner!=owner)continue;const auto* k=spawnkinds::find(g.p.kind);
        if(k&&k->family==Family::Boss)for(auto m:g.members)v.push_back(m);}
    return v;
}
std::optional<TrapLife> parseTrapLife(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);
    if(w.size()!=5||stamp.empty()||w[0]!="traplife"||w[4]!=stamp)return std::nullopt;
    auto k=whole(w[1],1,TagMax),m=whole(w[2],0,7),p=whole(w[3],0,100);if(!k||!m||!p)return std::nullopt;
    return TrapLife{*k,*m,*p};
}
Registry::TrapState Registry::trapState(const std::string& owner)const{
    TrapState t;
    for(const auto& [key,g]:groups_){if(g.p.owner!=owner)continue;++t.groups;
        t.fallen+=g.beaten?uint32_t(g.members.size()):g.expired||g.despawned?0:g.fallen;
        if(g.state==State::Gone&&g.expired)++t.expired;
        if(g.state==State::Gone&&g.despawned&&!g.expired)++t.despawned;
#ifndef MUTANT_SPAWNREG_CLEARED_RELEASED
        if(live(g.state))++t.pending;else if(g.state==State::Gone&&g.beaten){++t.beaten;t.byLife+=g.byLife;}else ++t.other;}
#else
        if(live(g.state))++t.pending;else ++t.beaten;}   // the mutant: a trap given back counts as cleared
#endif
    return t;
}
bool Registry::release(uint32_t key,std::string& why){
    auto it=groups_.find(key);
    if(it==groups_.end()){why="no group "+std::to_string(key);return false;}
    auto& g=it->second;
    if(g.state==State::Queued){g.state=State::Gone;g.why="released before it was placed";g.despawned=true;return true;}
    if(g.state==State::Placing||g.state==State::Alive){g.state=State::Releasing;g.retry=0;g.releasing=0;g.despawned=true;return true;}
    if(g.state==State::Releasing)return true;
    why="group "+std::to_string(key)+" is "+name(g.state)+" already";return false;
}
size_t Registry::releaseOwner(const std::string& owner){
    size_t n=0;std::string why;
    for(auto& [key,g]:groups_)if(g.p.owner==owner&&live(g.state)&&release(key,why))++n;
    return n;
}
size_t Registry::releaseAll(){size_t n=0;std::string why;for(auto& [key,g]:groups_)if(live(g.state)&&release(key,why))++n;return n;}
void Registry::forget(const std::string& why){
    for(auto& [key,g]:groups_)if(live(g.state)){
#ifndef MUTANT_SPAWNREG_NO_COMEBACK
        // A job's group nobody had beaten yet comes back in the next world, whole and at its place: whoever is knocked out or
        // swallowed finds them there again, and the job can still be finished. fallen stays the most ever seen beaten.
        if(g.state!=State::Releasing&&g.p.owner.compare(0,4,"tag:")==0){
            if(g.state!=State::Queued&&note)note("SPAWNREG group "+std::to_string(key)+" "+g.p.kind+": "+why+", it comes back once the next world settled\n");
            g.state=State::Queued;g.why="comes back: "+why;g.members.clear();g.alive=g.coming=0;g.since=g.retry=g.asked=0;g.told=false;continue;}
#endif
        g.state=g.state==State::Queued?State::Refused:State::Gone;g.why=why;g.members.clear();g.alive=0;
#ifdef MUTANT_SPAWNREG_FORGET_DESPAWNS
        g.despawned=true;   // the mutant: a load or a Game Over in one game despawns the convoy's copies everywhere
#endif
    }
    for(auto& [kind,l]:loads_)l.stale=true;
    preloads_.clear();
}
bool Registry::stepKind(const std::string& kind,const Backend& b,uint64_t now){
    std::string why;
    auto refuseQueued=[&](const std::string& w){for(auto& [key,g]:groups_)if(g.p.kind==kind&&(g.state==State::Queued||g.state==State::Placing)){g.state=State::Refused;g.why=w;}};
    const uint32_t want=wanted(kind);
    uint32_t waiting=0,living=0;
    for(const auto& [key,g]:groups_)if(g.p.kind==kind){if(g.state==State::Queued||g.state==State::Placing)waiting+=g.p.count;else if(g.state==State::Alive||g.state==State::Releasing)living+=g.alive;}
    if(b.pooled){
        auto it=loads_.find(kind);
        Load* L=it==loads_.end()?nullptr:&it->second;
        if(L&&now<L->retry)return false;
        auto unload=[&]{const auto r=b.unload?b.unload(kind,why):Result::Ok;
            if(r==Result::Ok)loads_.erase(kind);else L->retry=now+RetryMs;
            return true;};
#ifndef MUTANT_SPAWNREG_STALE
        if(L&&L->stale)return unload();   // the old world's: given back before anything else of the kind
#endif
        const auto pre=preloads_.find(kind);const bool preloaded=pre!=preloads_.end()&&now<pre->second;
        if(!want&&!preloaded){
            if(!L)return false;
            // Kept a while (LingerMs): the next group of the kind is placed at once, without a new load.
            if(!L->idle)L->idle=now;
#ifndef MUTANT_SPAWNREG_NO_LINGER
            if(L->state==Load::Ready&&now-L->idle<lingerMs&&!dropIdle_)return false;
#endif
            return unload();}
        if(L)L->idle=0;
        if(!L){
            if(!waiting&&!preloaded)return false;
            const auto* k=spawnkinds::find(kind);const uint32_t limit=k?k->limit:std::max<uint32_t>(want,1);
            uint32_t pool=poolFor(std::max<uint32_t>(want,1),limit);
#ifndef MUTANT_SPAWNREG_HOLD_POOL
            if(preloaded&&holdPool)pool=std::max(pool,std::min(holdPool,limit));   // a spawn mode: the pool sized up front
#endif
            const auto r=b.load(kind,pool,why);
            if(r==Result::Refused){refuseQueued("the "+kind+" unit was not loaded: "+why);return true;}
            Load l;l.state=Load::Loading;l.pool=pool;l.since=now;loads_[kind]=l;return true;}
        if(L->state==Load::Loading){
            const auto r=b.loaded(kind,why);
            if(r==Result::Ok){L->state=Load::Ready;return true;}
            if(r==Result::Refused||now-L->since>LoadMs){refuseQueued("the "+kind+" unit did not load: "+why);L->stale=true;return true;}
            L->retry=now+PollMs;return true;}
        if(!waiting)return false;
        if(want>L->pool){
#ifndef MUTANT_SPAWNREG_RELOAD_BUSY
            if(living)return false;   // the pool is raised once none of the kind is alive (a unit reads it once when made)
#endif
            return unload();}
    }
    for(auto& [key,g]:groups_){
        if(g.p.kind!=kind||(g.state!=State::Queued&&g.state!=State::Placing))continue;
#ifndef MUTANT_SPAWNREG_WAVES_AT_ONCE
        if(g.notBefore&&now<g.notBefore)continue;   // a wave or a respawn whose time has not come
#endif
        if(now<g.retry)return false;
        if(g.state==State::Queued){g.state=State::Placing;g.since=now;}
        std::vector<uint64_t> members;const auto r=b.place(g,members,why);
        if(r==Result::Ok){
            if(members.empty()){g.state=State::Refused;g.why="none made: "+why;return true;}
            g.members=members;g.state=State::Alive;
            g.alive=b.alive?std::min<uint32_t>(b.alive(g),uint32_t(members.size())):uint32_t(members.size());
            g.coming=b.coming?std::min<uint32_t>(b.coming(g),uint32_t(members.size())-g.alive):0;
            if(!g.alive&&!g.coming)g.alive=uint32_t(members.size());   // a backend that reads them only from the next tick
            g.why=members.size()<g.p.count?std::to_string(members.size())+" of "+std::to_string(g.p.count)+" made"+(why.empty()?std::string():": "+why):std::string();
            return true;}
        if(r==Result::Refused||now-g.since>PlaceMs){g.state=State::Refused;
#ifndef MUTANT_SPAWNREG_WAIT_WHY
            g.why=why.empty()?"not placed in time":why;
#else
            g.why="not placed in time";
#endif
            return true;}
#ifndef MUTANT_SPAWNREG_SOON_SLOW
        if(r==Result::Soon){g.why=why;g.retry=now;continue;}   // the next step asks again; the other kinds keep this one
#endif
        g.why=why;g.retry=now+RetryMs;return true;}
    return false;
}
void Registry::step(const Look& look,uint64_t now){
    if(look.gameOver||look.loading){
        // The world is going: every group is its, forgotten once; what is placed meanwhile waits for the next world.
#ifndef MUTANT_SPAWNREG_GAME_OVER
        if(!between_)forget(look.gameOver?"world changed (a Game Over)":"world changed (a load)");
        between_=true;seen_=false;
#endif
        settled_=0;return;}
    if(!look.loaded||!look.porter||!look.manager){settled_=0;return;}
    between_=false;
    if(seen_&&(look.porter!=porter_||look.manager!=manager_)){
#ifndef MUTANT_SPAWNREG_WORLD
        forget("another world (a load, a Game Over): its handles name other actors there");
#endif
        settled_=0;}
    porter_=look.porter;manager_=look.manager;seen_=true;
    if(!settled_)settled_=now;
    if(now-settled_<SettleMs)return;
    for(auto& [key,g]:groups_)if(g.offset&&!g.notBefore)g.notBefore=now+g.offset;   // a wave's time, from the first tick that saw it
    // Releases first: every group asked to go, in this tick (despawn is instant), then what became of the groups, then
    // one load or place step.
    bool released=false;
    for(auto& [key,g]:groups_){
        if(g.state!=State::Releasing||now<g.retry)continue;
        if(!g.releasing)g.releasing=now;
#ifndef MUTANT_SPAWNREG_RELEASE_FOREVER
        if(now-g.releasing>ReleaseMs){g.state=State::Gone;g.why="release timed out ("+g.why+")";g.alive=0;continue;}
#endif
        const auto* k=spawnkinds::find(g.p.kind);const Backend& b=backends_[size_t(k->family)];
        std::string why;const auto r=b.release?b.release(g,why):Result::Ok;
        if(r==Result::Ok){g.state=State::Gone;g.why=g.expired?g.why+", released":"released";g.alive=0;
            if(note)note("SPAWNREG group "+std::to_string(key)+" "+g.p.kind+" despawned in "+std::to_string(now-g.releasing)+" ms\n");}
        else{g.retry=now+PollMs;g.why="release waits: "+why;}
        released=true;
#ifdef MUTANT_SPAWNREG_RELEASE_ONE
        return;
#endif
    }
    if(released)return;
    std::vector<Group> again;   // respawns, added after the loop
    const bool lifeNow=now>=lifeAt_;if(lifeNow)lifeAt_=now+lifeEveryMs;   // the members' life, every lifeEveryMs
    for(auto& [key,g]:groups_){
        if(g.state!=State::Alive)continue;
        const auto* k=spawnkinds::find(g.p.kind);const Backend& b=backends_[size_t(k->family)];
        if(!b.alive)continue;
        // Its lifetime (until.seconds from its first member in the world; until.far: the porter farther than R from its
        // point): given back like a despawn, never counted as beaten.
        {const int life=g.p.options.number("until.seconds",0),far=g.p.options.number("until.far",0);std::string over;
#ifndef MUTANT_SPAWNREG_LIFETIME_IGNORED
         if(life>0&&g.born&&now-g.born>=uint64_t(life)*1000)over="its lifetime ("+std::to_string(life)+" s) is over";
         else if(far>0&&look.porterKnown&&std::hypot(look.porterAt[0]-g.p.at[0],look.porterAt[1]-g.p.at[1])>far)over="the porter is farther than "+std::to_string(far)+" m";
#endif
         if(!over.empty()){g.state=State::Releasing;g.expired=true;g.why=over;g.retry=0;g.releasing=0;
            if(note)note("SPAWNREG group "+std::to_string(key)+" "+g.p.kind+": "+over+", given back\n");continue;}}
        const uint32_t before=g.alive+g.coming;
#ifndef MUTANT_SPAWNREG_REFUSED_GONE
        // Every member refused after its place (a boss's arena load refused): the group is refused with why, not "gone".
        if(b.refused){const std::string w=b.refused(g);if(!w.empty()){g.state=State::Refused;g.why=w;continue;}}
#endif
        g.alive=std::min<uint32_t>(b.alive(g),uint32_t(g.members.size()));
        g.coming=b.coming?std::min<uint32_t>(b.coming(g),uint32_t(g.members.size())-g.alive):0;
        g.fallen=std::max(g.fallen,uint32_t(g.members.size())-g.alive-g.coming);   // gone from the world
#ifndef MUTANT_SPAWNREG_COMING_GONE
        if(!g.alive&&!g.coming){g.state=State::Gone;g.why="all gone (beaten, or their fight ended)";g.beaten=true;}
#else
        if(!g.alive){g.state=State::Gone;g.why="all gone (beaten, or their fight ended)";g.beaten=true;}
#endif
        // Beaten in a fight: members still in the world (the spawner holds them), none coming, none standing by its life.
#ifndef MUTANT_SPAWNREG_LIFE_IGNORED
        if(g.state==State::Alive&&lifeNow&&g.alive&&!g.coming&&b.standing)
            if(const auto up=b.standing(g)){
                if(const uint32_t of=uint32_t(g.members.size());*up<=of)g.fallen=std::max(g.fallen,of-*up);
# ifndef MUTANT_SPAWNREG_LIFE_ANY
                const bool all=*up==0;
# else
                const bool all=*up<g.alive;   // the mutant: one member down beats the group
# endif
                if(all){g.state=State::Gone;g.beaten=true;g.byLife=true;g.fellAt=now;
                    g.why=std::string("beaten in a fight (every member ")+(life::downCounts(g.p.options)?"dead or down":"dead")+", "+std::to_string(g.alive)+" still held)";
                    if(note)note("SPAWNREG group "+std::to_string(key)+" "+g.p.kind+": "+g.why+"\n");}}
#endif
        if(g.state==State::Gone&&g.beaten&&g.respawns){   // placed again respawn.seconds after it was beaten
            Group r;r.p=g.p;r.respawns=g.respawns-1;
#ifndef MUTANT_SPAWNREG_RESPAWN_NOW
            r.notBefore=now+uint64_t(g.p.options.number("respawn.seconds",10))*1000;
#endif
            again.push_back(r);g.respawns=0;}
        if(g.alive&&!g.born)g.born=now;
        else if(g.state==State::Alive&&g.alive+g.coming<before)g.why=std::to_string(before-g.alive-g.coming)+" of them gone (beaten, or their fight ended)";}   // a group gone keeps why it went
    for(auto& r:again){uint32_t key=next_++;if(!next_)next_=1;while(groups_.count(key)){key=next_++;if(!next_)next_=1;}
        r.key=key;groups_[key]=r;
        if(note)note("SPAWNREG group "+std::to_string(key)+" "+r.p.kind+": a respawn, placed in "+std::to_string((r.notBefore>now?r.notBefore-now:0)/1000)+" s ("+std::to_string(r.respawns)+" more after it)\n");}
    // Timing: from the first step that saw a group (a wave or respawn: from its time) to its first member in the world.
    for(auto& [key,g]:groups_){
        if(!g.asked&&!(g.notBefore&&now<g.notBefore))g.asked=now;
        if(!g.asked)continue;
        if(g.told||!note)continue;
        if(g.state==State::Alive&&g.alive){g.told=true;note("SPAWNREG group "+std::to_string(key)+" "+g.p.kind+" ready in "+std::to_string(now-g.asked)+" ms ("+std::to_string(g.alive)+" in the world)\n");}
        else if(g.state==State::Refused){g.told=true;note("SPAWNREG group "+std::to_string(key)+" "+g.p.kind+" refused after "+std::to_string(now-g.asked)+" ms\n");}}
    std::vector<std::string> kinds;
    for(const auto& [key,g]:groups_)if(live(g.state)&&std::find(kinds.begin(),kinds.end(),g.p.kind)==kinds.end())kinds.push_back(g.p.kind);
    for(const auto& [kind,until]:preloads_)if(now<until&&std::find(kinds.begin(),kinds.end(),kind)==kinds.end())kinds.push_back(kind);
    for(const auto& [kind,l]:loads_)if(std::find(kinds.begin(),kinds.end(),kind)==kinds.end())kinds.push_back(kind);
    for(const auto& kind:kinds){const auto* k=spawnkinds::find(kind);if(!k)continue;
        if(stepKind(kind,backends_[size_t(k->family)],now))return;}
}
std::string Registry::census()const{
    std::ostringstream o;
    for(const auto& [kind,l]:loads_){static const char* const s[]={"none","loading","ready"};
        uint32_t alive=0;for(const auto& [key,g]:groups_)if(g.p.kind==kind&&live(g.state))alive+=std::max<uint32_t>(g.alive+g.coming,g.state==State::Alive?0u:g.p.count);
        o<<"SPAWNREG "<<kind<<": load "<<s[l.state]<<(l.stale?" (the old world's)":"")<<" pool "<<l.pool<<", "<<wanted(kind)<<" wanted, room "<<(l.pool>alive?l.pool-alive:0)
         <<(preloads_.count(kind)&&preloads_.at(kind)==UINT64_MAX?" (held by the spawn mode)":"")<<"\n";}
    size_t shown=0;
    for(const auto& [key,g]:groups_){
        if(!live(g.state)&&++shown>32)continue;   // the 32 last ended groups at most
        o<<"SPAWNREG "<<key<<" "<<g.p.kind<<" x"<<g.p.count<<" "<<name(g.state);
        if(g.state==State::Alive||g.state==State::Releasing)o<<" "<<g.alive<<"/"<<g.members.size()<<" alive"<<(g.coming?", "+std::to_string(g.coming)+" coming":std::string());
        o<<" at "<<where(g.p.at)<<" ("<<spawnkinds::behaviourName(g.p.behaviour)<<", spread "<<g.p.spread<<trapopts::words(g.p.options)<<(g.p.route.empty()?std::string():" route "+std::to_string(g.p.route.size())+" points")
         <<") owner "<<g.p.owner<<(g.why.empty()?std::string():": "+g.why)<<"\n";}
    if(groups_.empty()&&loads_.empty())o<<"SPAWNREG nothing placed\n";
    if(slotsText)o<<"SPAWNREG "<<slotsText()<<"\n";
    else if(slots){const auto n=slots();o<<"SPAWNREG weapon slots "<<(n<0?std::string("unreadable"):std::to_string(n)+" free of 288")<<" (each armed body takes 2; 24 stay for the game)\n";}
    return o.str();
}
std::optional<bool> parseHandsWatch(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);
    if(w.size()!=3||stamp.empty()||w[2]!=stamp||w[0]!="handswatch")return std::nullopt;
    if(w[1]=="on")return true;if(w[1]=="off")return false;return std::nullopt;
}
bool parseHuntNear(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);
    return w.size()==2&&!stamp.empty()&&w[0]=="huntnear"&&w[1]==stamp;
}
std::array<uint8_t,UnitConfigSize> scaledUnitConfig(const std::array<uint8_t,UnitConfigSize>& original,float factor){
    auto c=original;
    for(uint64_t at:{ConfigMaxLife,ConfigMaxStamina,ConfigMaxSleepiness}){
#ifdef MUTANT_SPAWNREG_LIFE_ONLY
        if(at!=ConfigMaxLife)continue;
#endif
        float v=0;std::memcpy(&v,c.data()+at,4);if(std::isfinite(v)&&v>0)v*=factor;std::memcpy(c.data()+at,&v,4);}
    return c;
}
std::array<float,GazerLives> scaledGazerLives(const std::array<float,GazerLives>& lives,float factor){
    auto l=lives;for(auto& v:l)if(std::isfinite(v)&&v>0)v*=factor;return l;
}
std::optional<RouteMode> routeModeNamed(const std::string& t){
    if(t=="loop")return RouteMode::Loop;if(t=="pingpong")return RouteMode::PingPong;if(t=="once")return RouteMode::Once;return std::nullopt;}
std::optional<Vec3> Patrol::target(const Vec3& at){
    if(nodes.empty())return std::nullopt;
    if(next>=nodes.size())next=nodes.size()-1;
    for(size_t guard=0;guard<nodes.size()*2;++guard){
        const Vec3& n=nodes[next];
#ifndef MUTANT_SPAWNREG_PATROL_STUCK
        if(std::hypot(n[0]-at[0],n[1]-at[1])>ArriveM)break;
#else
        break;
#endif
        if(nodes.size()==1)break;
        if(mode==RouteMode::Loop)next=(next+1)%nodes.size();
        else if(mode==RouteMode::Once){if(next+1<nodes.size())++next;else break;}
        else{if((dir>0&&next+1>=nodes.size())||(dir<0&&next==0))dir=-dir;next=size_t(int64_t(next)+dir);}
        break;}
    return nodes[next];
}
Patrol holdLoop(const Vec3& home,double radius){
    Patrol p;p.mode=RouteMode::Loop;
    for(size_t i=0;i<HoldNodes;++i){const double a=6.283185307179586*double(i)/double(HoldNodes);p.nodes.push_back({home[0]+radius*std::cos(a),home[1]+radius*std::sin(a),home[2]});}
    return p;
}
Patrol routePatrol(const std::vector<Vec3>& route,RouteMode mode,size_t member,size_t count){
    Patrol p;p.mode=mode;p.nodes=route;
    if(route.size()>=2&&count>1){   // each member a little apart, across the first leg
        const double dx=route[1][0]-route[0][0],dy=route[1][1]-route[0][1],l=std::hypot(dx,dy);
        if(l>0){const double off=RouteGapM*(double(member)-double(count-1)/2);
            for(auto& n:p.nodes){n[0]+=-dy/l*off;n[1]+=dx/l*off;}}}
    return p;
}
Vec3 followTarget(const Vec3& porter,size_t member,size_t count){
    const double a=6.283185307179586*double(member)/double(std::max<size_t>(count,1));
    return {porter[0]+FollowRingM*std::cos(a),porter[1]+FollowRingM*std::sin(a),porter[2]};
}
std::vector<Vec3> onGround(std::vector<Vec3> points,const GroundFn& ground){
    if(!ground)return points;
    for(auto& p:points){
#ifndef MUTANT_SPAWNREG_GROUND_CENTRE
        if(const auto z=ground(p[0],p[1],p[2]))p[2]=*z;
#else
        if(const auto z=ground(points[0][0],points[0][1],p[2]))p[2]=*z;
#endif
    }
    return points;
}
bool putThere(double offM,uint64_t refusedSince,uint64_t nowMs){
    if(!std::isfinite(offM))return false;
    if(offM>FarM)return true;
#ifndef MUTANT_SPAWNREG_STUCK_STANDS
    return refusedSince&&nowMs>=refusedSince&&nowMs-refusedSince>=StuckMs&&offM>StuckM;
#else
    (void)refusedSince;(void)nowMs;return false;
#endif
}
Unstick unstick(const UnstickIn& in){
    const double off=in.offM;
    if(!std::isfinite(off))return Unstick::None;
#ifndef MUTANT_SPAWNREG_ROUTE_NUDGED
    if(in.ownPatrol)return in.refused&&!in.nearPorter&&putThere(off,in.refusedSince,in.nowMs)?Unstick::PutThere:Unstick::None;
#endif
#ifndef MUTANT_SPAWNREG_NUDGE_KEPT
    if(in.nudged&&(off<=ArriveM||in.nearPorter))return Unstick::Release;
#endif
#ifndef MUTANT_SPAWNREG_HOME_LOOP
    if(in.homeLoop&&in.canNudge&&!in.nearPorter&&off>StuckM&&(!in.lastNudgeMs||(in.nowMs>=in.lastNudgeMs&&in.nowMs-in.lastNudgeMs>=NudgeEveryMs)))return Unstick::Nudge;
#endif
#ifndef MUTANT_SPAWNREG_STOOD_ON
    if(in.walkOnly&&in.canNudge&&!in.nearPorter&&off>StuckM&&in.stoodMs>=StoodMs&&(!in.lastNudgeMs||(in.nowMs>=in.lastNudgeMs&&in.nowMs-in.lastNudgeMs>=NudgeEveryMs)))return Unstick::Nudge;
#endif
    if(!in.refused||in.nearPorter)return Unstick::None;
#ifndef MUTANT_SPAWNREG_WALKER_PUT
    const bool may=!in.walkOnly;
#else
    const bool may=true;
#endif
    if(!in.canNudge)return may&&putThere(off,in.refusedSince,in.nowMs)?Unstick::PutThere:Unstick::None;
    if(may&&off>LostM)return Unstick::PutThere;
    if(off<=StuckM||!in.refusedSince||in.nowMs<in.refusedSince)return Unstick::None;
    const uint64_t refusing=in.nowMs-in.refusedSince;
#ifndef MUTANT_SPAWNREG_PUT_FIRST
    if(may&&refusing>=GiveUpMs)return Unstick::PutThere;
#else
    if(refusing>=StuckMs)return Unstick::PutThere;   // the old rule: put there before a walk had its time
#endif
#ifndef MUTANT_SPAWNREG_NEVER_NUDGED
    if(refusing>=NudgeAfterMs&&(!in.lastNudgeMs||in.nowMs<in.lastNudgeMs||in.nowMs-in.lastNudgeMs>=NudgeEveryMs))return Unstick::Nudge;
#endif
    return Unstick::None;
}
std::vector<Vec3> wayRound(const Vec3& from,const Vec3& to,double aside){
    const double x=to[0]-from[0],y=to[1]-from[1],far=std::hypot(x,y);if(far<1||!aside)return {from,to};
    const double part=std::min(.5,std::fabs(aside)/far);   // out at about half a right angle, then on to where he goes
    return {from,{from[0]+x*part-y/far*aside,from[1]+y*part+x/far*aside,from[2]+(to[2]-from[2])*part},to};
}
const char* unstickName(Unstick u){
    switch(u){case Unstick::Nudge:return "nudge";case Unstick::PutThere:return "put_there";case Unstick::Release:return "release";default:return "none";}
}
Vec3 leashHome(const Vec3& point,size_t index,size_t count){
    if(count<2)return point;
    const double a=6.283185307179586*double(index)/double(count);
    return {point[0]+LeashRingM*std::cos(a),point[1]+LeashRingM*std::sin(a),point[2]};
}
std::vector<LeashMove> leash(const Vec3& point,const std::vector<std::optional<Vec3>>& at,double radius){
    std::vector<LeashMove> out;
    for(size_t i=0;i<at.size();++i){
        if(!at[i])continue;
        const Vec3 home=leashHome(point,i,at.size());
#ifndef MUTANT_SPAWNREG_LEASH_ANY
        if(std::hypot((*at[i])[0]-home[0],(*at[i])[1]-home[1])<=(radius>0?radius:LeashM))continue;
#endif
        out.push_back({i,home});}
    return out;
}
std::optional<std::vector<std::string>> parsePreload(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);
    if(w.size()!=3||stamp.empty()||w[0]!="spawnpreload"||w[2]!=stamp)return std::nullopt;
    std::vector<std::string> kinds;std::string k;std::istringstream list(w[1]);
    while(std::getline(list,k,','))if(!k.empty()&&std::find(kinds.begin(),kinds.end(),k)==kinds.end())kinds.push_back(k);
    if(kinds.empty())return std::nullopt;
    return kinds;
}
std::optional<bool> parseSpawnMode(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);
    if(w.size()!=3||stamp.empty()||w[0]!="spawnmode"||w[2]!=stamp||(w[1]!="on"&&w[1]!="off"))return std::nullopt;
    return w[1]=="on";
}
std::optional<bool> parseWalkStart(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);
    if(w.size()!=3||stamp.empty()||w[0]!="walkstart"||w[2]!=stamp||(w[1]!="off"&&w[1]!="on"))return std::nullopt;
    return w[1]=="on";
}
std::optional<bool> parseSceneFog(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);
    if(w.size()!=3||stamp.empty()||w[0]!="scenefog"||w[2]!=stamp||(w[1]!="off"&&w[1]!="on"))return std::nullopt;
    return w[1]=="off";
}
std::optional<Command> parse(const std::string& line,const std::string& stamp){
    std::vector<std::string> w;if(!trapopts::splitWords(line,w))return std::nullopt;
    if(w.empty()||stamp.empty()||w.back()!=stamp)return std::nullopt;
    w.pop_back();Command c;
    if(w.size()==1&&w[0]=="spawned"){c.verb=Verb::Census;return c;}
    if(!w.empty()&&w[0]=="despawn"){c.verb=Verb::Despawn;
        if(w.size()==2&&w[1]=="all"){c.all=true;return c;}
        if(w.size()==2){if(auto k=whole(w[1],1,0xffffffffu)){c.key=*k;return c;}return std::nullopt;}
        if(w.size()==3&&w[1]=="tag"){if(auto t=whole(w[2],1,TagMax)){c.tag=*t;return c;}}
        return std::nullopt;}
    if(w.size()<5||w[0]!="spawn")return std::nullopt;
    c.verb=Verb::Spawn;auto& p=c.placement;
    if(!spawnkinds::find(w[1]))return std::nullopt;
    p.kind=w[1];
    auto n=whole(w[2],1,spawnkinds::CountMax);if(!n)return std::nullopt;p.count=*n;
    for(int i=0;i<2;++i){auto v=real(w[size_t(3+i)]);if(!v)return std::nullopt;p.at[size_t(i)]=*v;}
    // Z is optional: without it the point is snapped to the ground under it (groundz.h) by the caller.
    size_t next=5;
    if(w.size()>5){if(auto z=real(w[5])){p.at[2]=*z;next=6;}else p.zGiven=false;}
    else p.zGiven=false;
#ifdef MUTANT_SPAWNREG_Z_REQUIRED
    if(!p.zGiven)return std::nullopt;
#endif
    for(size_t i=next;i<w.size();++i){
        Behaviour b;
        if(spawnkinds::behaviourNamed(w[i],b))p.behaviour=b;
        else if(w[i]=="spread"&&i+1<w.size()){auto v=real(w[++i]);if(!v||*v<0||*v>spawnkinds::SpreadMax)return std::nullopt;p.spread=*v;}
        else if(w[i]=="yaw"&&i+1<w.size()){auto v=real(w[++i]);if(!v||std::fabs(*v)>360)return std::nullopt;p.yaw=float(*v);}
        else if(w[i]=="tag"&&i+1<w.size()){auto t=whole(w[++i],1,TagMax);if(!t)return std::nullopt;c.tag=*t;p.owner=ownerOfTag(*t);}
        else if(w[i]=="force")p.force=true;
        else if(w[i].rfind("route.mode=",0)==0){if(!routeModeNamed(w[i].substr(11)))return std::nullopt;p.routeMode=w[i].substr(11);}
        else if(w[i].rfind("route.points=",0)==0){   // X,Y,Z/X,Y,Z...: the drawn route of move.route, game axes
            std::stringstream pts(w[i].substr(13));std::string one;p.route.clear();
            while(std::getline(pts,one,'/')){std::stringstream xyz(one);std::string v;Vec3 q{};int k=0;
                while(std::getline(xyz,v,',')){if(k>2)return std::nullopt;auto d=real(v);if(!d)return std::nullopt;q[size_t(k++)]=*d;}
                if(k!=3)return std::nullopt;p.route.push_back(q);if(p.route.size()>MaxRoutePoints)return std::nullopt;}
            if(p.route.empty())return std::nullopt;}
        else{bool option=false;   // a trap option, name=value (trapopts.h); yaw=D is the facing as well
            if(!trapopts::word(p.options,w[i],option).empty()||!option)return std::nullopt;
            if(w[i].rfind("yaw=",0)==0)p.yaw=float(p.options.number("yaw",0));}}
    if(!finite(p.at))return std::nullopt;
    return c;
}
}
