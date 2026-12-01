#include "mstate.h"
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <iomanip>
#include <sstream>
namespace mod::mstate {
namespace {
std::vector<std::string> split(const std::string& line){std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);return w;}
std::optional<uint32_t> key(const std::string& t){
    if(t.empty()||t.size()>9||t.find_first_not_of("0123456789")!=std::string::npos)return std::nullopt;
    const unsigned long v=std::stoul(t);if(!v)return std::nullopt;return uint32_t(v);}
Value ms(std::optional<uint64_t> v){if(!v)return std::nullopt;return std::to_string(*v);}
Value text(const std::string& s){if(s.empty()||s==Unread)return std::nullopt;return s;}
}
std::string clean(const std::string& s){
    std::string o;
    for(char c:s){
#ifndef MUTANT_MSTATE_SPACES
        if(c==' '||c=='\t'||c=='=')o+='_';else if(static_cast<unsigned char>(c)>=0x20&&c!=0x7f)o+=c;
#else
        o+=c;   // the mutant: a value keeps its spaces and '='
#endif
    }
    return o.empty()?std::string(Unread):o;
}
std::string fixed(double v,int decimals){std::ostringstream o;o<<std::fixed<<std::setprecision(decimals)<<v;return o.str();}
Value num(std::optional<double> v,int decimals){if(!v||!std::isfinite(*v))return std::nullopt;return fixed(*v,decimals);}
Value whole(std::optional<int64_t> v){if(!v)return std::nullopt;return std::to_string(*v);}
Words& Words::put(const std::string& k,const Value& v){
#ifndef MUTANT_MSTATE_UNREAD_ZERO
    kv.emplace_back(k,v?clean(*v):std::string(Unread));
#else
    kv.emplace_back(k,v?clean(*v):std::string("0"));   // the mutant: an unread value reads as 0
#endif
    return *this;}
std::string Words::line(const char* prefix)const{
    std::string s=prefix;for(const auto& [k,v]:kv)s+=" "+k+"="+v;return s;}
std::optional<std::vector<std::pair<std::string,std::string>>> parseLine(const std::string& line,const char* prefix){
    auto w=split(line);if(w.empty()||w[0]!=prefix)return std::nullopt;
    std::vector<std::pair<std::string,std::string>> out;
    for(size_t i=1;i<w.size();++i){const size_t eq=w[i].find('=');
        if(eq==std::string::npos||!eq||w[i].find('=',eq+1)!=std::string::npos)return std::nullopt;
        out.emplace_back(w[i].substr(0,eq),w[i].substr(eq+1));}
    return out;
}
const std::vector<std::string>& keys(const std::string& row){
    static const std::map<std::string,std::vector<std::string>> k={
        {"world",{"row","porter_x","porter_y","porter_z","spawnmode","kinds","loaded","preload_ms","first_key","reset","groups_live","godmode","mercy","patrol_paths","mod_paths","paths_made","paths_torn","paths_delta","paths_borrowed"}},
        {"group",{"row","group","kind","owner","state","count","alive","coming","members","x","y","z","behaviour","spread","move","target","aware","opts",
                  "ready_ms","despawn_ms","present","beaten","expired","why"}},
        {"member",{"row","group","member","kind","state","alive","x","y","z","dist","home_dist","porter_dist","life","life_full","life_pct","hp_pct","aware",
                   "ai_alert","ai_wanted","ai_target","move","held","steer","patrol","path","node","visited","speed_pct","weather_off","encounter","dive","fly","ready_ms","despawn_ms","walks","forced","puts","auth","auth_epoch","auth_mine","puppet","puppet_steps","cond","engaged","noticed","suspicion"}},
        {"end",{"row","groups","members"}}};
    static const std::vector<std::string> none;
    auto it=k.find(row);return it==k.end()?none:it->second;
}
std::optional<double> ratioPct(std::optional<double> n,std::optional<double> d){
    if(!n||!d||!std::isfinite(*n)||!std::isfinite(*d)||*d<=0)return std::nullopt;
#ifndef MUTANT_MSTATE_PCT_INVERTED
    return 100.0**n/ *d;
#else
    if(*n<=0)return std::nullopt;return 100.0**d/ *n;
#endif
}
double flat(const Vec3& a,const Vec3& b){
#ifndef MUTANT_MSTATE_DIST_3D
    return std::hypot(a[0]-b[0],a[1]-b[1]);
#else
    return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);
#endif
}
void Timings::observe(const std::map<uint32_t,spawnreg::Group>& groups,uint64_t now,const std::function<uint32_t(const spawnreg::Group&)>& present){
    using S=spawnreg::State;
    for(const auto& [k,g]:groups){
        auto& t=t_[k];
        // Ready: the first member in the world (not only coming), from the registry's first step that saw the group.
#ifndef MUTANT_MSTATE_READY_COMING
        const bool in=g.state==S::Alive&&g.alive>0;
#else
        const bool in=g.state==S::Alive;   // the mutant: a group whose members are only coming counts as ready
#endif
        if(!t.ready&&in&&g.asked)t.ready=now-std::min(now,g.asked);
        // Despawned: released (its release asked at g.releasing) and none of it left in the world.
        if(!t.despawn&&g.releasing&&(g.state==S::Gone||g.state==S::Refused)){
#ifndef MUTANT_MSTATE_DESPAWN_REGISTRY
            const uint32_t left=present?present(g):0;
#else
            const uint32_t left=0;   // the mutant: the registry's Gone is taken as despawned
#endif
            if(!left)t.despawn=now-std::min(now,g.releasing);}}
}
std::optional<uint64_t> Timings::readyMs(uint32_t k)const{auto it=t_.find(k);return it==t_.end()?std::nullopt:it->second.ready;}
std::optional<uint64_t> Timings::despawnMs(uint32_t k)const{auto it=t_.find(k);return it==t_.end()?std::nullopt:it->second.despawn;}
void Timings::mode(bool on,uint64_t since,size_t loaded,size_t kinds,uint64_t now){
    if(!on){modeSince_=0;return;}   // the last mode's time stays readable until the next one starts
    if(since!=modeSince_){modeSince_=since;preload_.reset();}
#ifndef MUTANT_MSTATE_PRELOAD_PARTIAL
    const bool all=kinds&&loaded>=kinds;
#else
    const bool all=loaded>0;
#endif
    if(!preload_&&all)preload_=now-std::min(now,since);
}
std::string worldLine(const World& w,const Timings& t){
    Words o;o.put("row","world");
    for(int i=0;i<3;++i)o.put(i==0?"porter_x":i==1?"porter_y":"porter_z",w.porter?num((*w.porter)[size_t(i)]):std::nullopt);
    o.put("spawnmode",std::string(w.spawnMode?"on":"off")).put("kinds",std::to_string(w.kinds)).put("loaded",std::to_string(w.loaded)).put("preload_ms",ms(t.preloadMs()))
     .put("first_key",std::to_string(w.firstKey)).put("reset",text(w.reset)).put("groups_live",std::to_string(w.groupsLive))
     .put("godmode",w.godmode?Value(*w.godmode?"on":"off"):std::nullopt).put("mercy",w.mercy?Value(*w.mercy?"1":"0"):std::nullopt)
     .put("patrol_paths",whole(w.patrolPaths)).put("mod_paths",std::to_string(w.modPaths))
     .put("paths_made",std::to_string(w.pathsMade)).put("paths_torn",std::to_string(w.pathsTorn)).put("paths_delta",whole(pathsDelta(w)))
     .put("paths_borrowed",std::to_string(w.pathsBorrowed));
    return o.line();
}
std::optional<int64_t> pathsDelta(const World& w){
#ifdef MUTANT_MSTATE_DELTA_UNREAD
    if(w.patrolPaths)return *w.patrolPaths-w.pathsBase.value_or(0);
#endif
    if(!w.patrolPaths||!w.pathsBase)return std::nullopt;
    return *w.patrolPaths-*w.pathsBase;
}
std::string patrolOf(bool ownsPath,bool stalled,bool refused,bool leashed,bool engaged){
#ifndef MUTANT_MSTATE_ENGAGED_PLAN
    if(engaged&&(ownsPath||refused))return "engaged";
#endif
#ifndef MUTANT_MSTATE_STALLED_OURS
    if(ownsPath&&stalled)return "stalled";
#endif
#ifndef MUTANT_MSTATE_LEASHED_OURS
    if(ownsPath&&leashed)return "leashed";
#endif
    if(ownsPath)return "ours";
    if(refused)return "refused";
    return Unread;
}
std::string moveOf(const spawnreg::Placement& p){
    const std::string m=p.options.get("move.mode");
    if(!m.empty())return m;
    return spawnkinds::behaviourName(p.behaviour);
}
std::string groupLine(const spawnreg::Group& g,const Timings& t,uint32_t present){
    Words o;o.put("row","group").put("group",std::to_string(g.key)).put("kind",g.p.kind).put("owner",g.p.owner).put("state",std::string(spawnreg::name(g.state)))
     .put("count",std::to_string(g.p.count)).put("alive",std::to_string(g.alive)).put("coming",std::to_string(g.coming)).put("members",std::to_string(g.members.size()))
     .put("x",num(g.p.at[0])).put("y",num(g.p.at[1])).put("z",num(g.p.at[2])).put("behaviour",std::string(spawnkinds::behaviourName(g.p.behaviour)))
     .put("spread",num(g.p.spread)).put("move",moveOf(g.p)).put("target",g.p.options.get("target")).put("aware",g.p.options.get("aware"));
    std::string opts;for(const auto& [n,v]:g.p.options.set)opts+=(opts.empty()?"":",")+n+":"+v;
    o.put("opts",text(opts)).put("ready_ms",ms(t.readyMs(g.key))).put("despawn_ms",ms(t.despawnMs(g.key))).put("present",std::to_string(present))
     .put("beaten",std::string(g.beaten?"1":"0")).put("expired",std::string(g.expired?"1":"0")).put("why",text(g.why));
    return o.line();
}
std::string memberLine(const Member& m,const Timings& t){
    Words o;o.put("row","member").put("group",std::to_string(m.group)).put("member",std::to_string(m.index)).put("kind",m.kind).put("state",text(m.state))
     .put("alive",std::string(m.alive?"1":"0"));
    for(int i=0;i<3;++i)o.put(i==0?"x":i==1?"y":"z",m.at?num((*m.at)[size_t(i)]):std::nullopt);
    o.put("dist",m.at?num(flat(*m.at,m.point)):std::nullopt).put("home_dist",m.at?num(flat(*m.at,m.home)):std::nullopt)
     .put("porter_dist",m.at&&m.porter?num(flat(*m.at,*m.porter)):std::nullopt)
     .put("life",num(m.life)).put("life_full",num(m.lifeFull)).put("life_pct",num(m.lifePct)).put("hp_pct",num(ratioPct(m.life,m.lifeFull)))
     .put("aware",text(m.aware)).put("ai_alert",whole(m.aiAlert)).put("ai_wanted",whole(m.aiWanted)).put("ai_target",text(m.aiTarget))
     .put("move",text(m.move)).put("held",whole(m.held)).put("steer",whole(m.steer)).put("patrol",text(m.patrol))
#ifndef MUTANT_MSTATE_PATH_UNREAD
     .put("path",text(m.path))
#else
     .put("path",text(m.path)?text(m.path):Value("none"))
#endif
#ifndef MUTANT_MSTATE_NODE_UNREAD
     .put("node",whole(m.node))
#else
     .put("node",m.node?whole(m.node):Value("0"))
#endif
     .put("visited",whole(m.visited)).put("speed_pct",num(m.speedPct))
     .put("weather_off",num(m.weatherOff,0)).put("encounter",num(m.encounter)).put("dive",num(m.dive,0)).put("fly",num(m.fly,0))
     .put("ready_ms",ms(t.readyMs(m.group))).put("despawn_ms",ms(t.despawnMs(m.group)))
     .put("walks",whole(m.walks)).put("forced",whole(m.forced)).put("puts",whole(m.puts))
     .put("auth",whole(m.auth)).put("auth_epoch",whole(m.authEpoch)).put("auth_mine",whole(m.authMine)).put("puppet",whole(m.puppet)).put("puppet_steps",whole(m.puppetSteps)).put("cond",text(m.cond))
     .put("engaged",text(m.engaged)).put("noticed",text(m.noticed)).put("suspicion",num(m.suspicion,2));
    return o.line();
}
std::string endLine(size_t groups,size_t members){
    Words o;o.put("row","end").put("groups",std::to_string(groups)).put("members",std::to_string(members));return o.line();}
Vec3 homeOf(const spawnreg::Placement& p,size_t index){
    const auto pts=spawnreg::points(p.at,p.count,p.spread<0?0:p.spread);
    return index<pts.size()?pts[index]:p.at;
}
std::string json(const std::string& t){
    std::string o="\"";
    for(char c:t){const unsigned char u=static_cast<unsigned char>(c);
        if(c=='"'||c=='\\'){o+='\\';o+=c;}
        else if(u<0x20){char b[8];std::snprintf(b,sizeof b,"\\u%04x",u);o+=b;}
        else o+=c;}
    return o+"\"";
}
namespace {
std::string jnum(std::optional<double> v,int decimals=2){
    if(!v||!std::isfinite(*v))return "null";
    std::string s=fixed(*v,decimals);
    if(s.find('.')!=std::string::npos){while(s.back()=='0')s.pop_back();if(s.back()=='.')s.pop_back();}
    return s=="-0"?"0":s;}
std::string jint(std::optional<int64_t> v){return v?std::to_string(*v):"null";}
std::string jtext(const std::string& s){return s.empty()||s==Unread?"null":json(s);}
std::string jvec(const std::optional<Vec3>& v){return v?"["+jnum((*v)[0])+","+jnum((*v)[1])+","+jnum((*v)[2])+"]":"null";}
std::string jms(std::optional<uint64_t> v){return v?std::to_string(*v):"null";}
}
std::string memberJson(const Member& m,const Timings& t){
    std::string ai="null";
#ifndef MUTANT_MSTATE_AI_UNREAD_AWAKE
    if(m.aware=="calm")ai="\"asleep\"";else if(m.aware=="alert")ai="\"alert\"";else if(m.aware!=Unread&&!m.aware.empty())ai="\"awake\"";
#else
    ai=m.aware=="alert"?"\"alert\"":m.aware=="calm"?"\"asleep\"":"\"awake\"";   // the mutant: an AI not read reads awake
#endif
    std::string o="{";
    auto put=[&](const char* k,const std::string& v){if(o.size()>1)o+=",";o+=json(k)+":"+v;};
    put("id",jint(m.id));put("group",std::to_string(m.group));put("member",std::to_string(m.index));put("kind",json(m.kind));
    put("state",jtext(m.state));put("alive",m.alive?"true":"false");put("position",jvec(m.at));
    put("dist_m",m.at?jnum(flat(*m.at,m.point)):"null");put("home_m",m.at?jnum(flat(*m.at,m.home)):"null");
    put("porter_m",m.at&&m.porter?jnum(flat(*m.at,*m.porter)):"null");put("yaw",jnum(m.yaw));
    put("life",m.life||m.lifeFull?"{\"current\":"+jnum(m.life)+",\"full\":"+jnum(m.lifeFull)+"}":"null");
    put("life_pct",jnum(m.lifePct));put("hp_pct",jnum(ratioPct(m.life,m.lifeFull)));
    put("ai",ai);put("aware",jtext(m.aware));put("ai_alert",jint(m.aiAlert));put("ai_wanted",jint(m.aiWanted));put("ai_target",jtext(m.aiTarget));
    put("move",jtext(m.move));put("held",jint(m.held));put("steer",jint(m.steer));put("patrol",jtext(m.patrol));put("path",jtext(m.path));put("node",jint(m.node));put("visited",jint(m.visited));
    put("speed",m.speedPct?jnum(*m.speedPct/100.0,3):"null");put("speed_pct",jnum(m.speedPct));put("weapon",jint(m.weapon));put("mule_type",jint(m.muleType));
    put("weather_off",jnum(m.weatherOff));put("encounter",jnum(m.encounter));put("dive",jnum(m.dive));put("fly",jnum(m.fly));
    put("ready_ms",jms(t.readyMs(m.group)));put("despawn_ms",jms(t.despawnMs(m.group)));
#ifndef MUTANT_MSTATE_PUTS_UNREAD
    put("walks",jint(m.walks));put("forced",jint(m.forced));put("puts",jint(m.puts));
#else
    put("walks",jint(m.walks));put("forced",jint(m.forced));put("puts",m.puts?jint(m.puts):"0");   // a member not steered reads "never put there"
#endif
    put("auth",jint(m.auth));put("auth_epoch",jint(m.authEpoch));put("auth_mine",jint(m.authMine));put("puppet",jint(m.puppet));put("puppet_steps",jint(m.puppetSteps));put("cond",jtext(m.cond));
    put("engaged",jtext(m.engaged));put("noticed",jtext(m.noticed));put("suspicion",jnum(m.suspicion));
    return o+"}";
}
std::string membersLine(const std::string& ask,const std::vector<uint32_t>& groups,const std::vector<Member>& members,const Timings& t){
    std::string o="SPAWNMEMBERS {\"ask\":"+json(ask)+",\"groups\":[";
    for(size_t i=0;i<groups.size();++i)o+=(i?",":"")+std::to_string(groups[i]);
    o+="],\"members\":[";
    for(size_t i=0;i<members.size();++i)o+=(i?",":"")+memberJson(members[i],t);
    return o+"]}";
}
std::optional<MembersAsk> parseMembers(const std::string& line,const std::string& stamp){
    auto w=split(line);
    if(stamp.empty()||w.empty()||w.back()!=stamp)return std::nullopt;
    w.pop_back();
    if(w.empty()||w[0]!="spawnmembers"||w.size()>3)return std::nullopt;
    MembersAsk a;
    if(w.size()==1||(w.size()==2&&w[1]=="all"))return a;
    if(w.size()==2){auto k=key(w[1]);if(!k)return std::nullopt;a.by=MembersAsk::Key;a.n=*k;return a;}
    if(w[1]!="tag")return std::nullopt;
    auto k=key(w[2]);if(!k||*k>spawnreg::TagMax)return std::nullopt;a.by=MembersAsk::Tag;a.n=*k;return a;
}
bool readsActor(spawnreg::State s){
#ifndef MUTANT_MSTATE_GONE_MEMBERS
    return s!=spawnreg::State::Gone&&s!=spawnreg::State::Refused;
#else
    (void)s;return true;
#endif
}
std::vector<uint32_t> selected(const std::map<uint32_t,spawnreg::Group>& groups,const MembersAsk& a,uint32_t firstKey){
    if(a.by==MembersAsk::All)return selected(groups,Ask{},firstKey);
    if(a.by==MembersAsk::Key){Ask k;k.all=false;k.key=a.n;return selected(groups,k,firstKey);}
    std::vector<uint32_t> v;const std::string owner=spawnreg::ownerOfTag(a.n);
    for(const auto& [k,g]:groups){
#ifndef MUTANT_MSTATE_TAG_ANY
        if(g.p.owner!=owner)continue;
#endif
        v.push_back(k);}
    return v;
}
void PorterWatch::observe(std::optional<bool> caught,std::optional<bool> over,uint64_t now){
    if(!since_)since_=now?now:1;
    if(caught&&*caught)caught_=true;
    if(over){
#ifndef MUTANT_MSTATE_OVER_EVERY_TICK
        if(*over&&!wasOver_)++over_;
#else
        if(*over)++over_;   // the mutant: every tick of one Game Over counts
#endif
        wasOver_=*over;}
}
std::string porterLine(const Porter& p,const PorterWatch& w,uint64_t now){
    auto b=[](std::optional<bool> v){return v?(*v?"true":"false"):"null";};
    std::string o="PORTER {\"position\":"+jvec(p.at)+",\"blood\":"+(p.blood||p.bloodFull?"{\"current\":"+jnum(p.blood)+",\"full\":"+jnum(p.bloodFull)+"}":std::string("null"));
    const std::optional<bool> alive=p.dead?std::optional<bool>(!*p.dead):std::nullopt;
    o+=std::string(",\"alive\":")+b(alive)+",\"down\":"+b(p.dead)+",\"caught\":"+b(p.caught)+",\"caught_seen\":"+(w.caughtSeen()?"true":"false")
       +",\"annihilations\":"+std::to_string(w.annihilations())+",\"since_ms\":"+(w.since()?std::to_string(now-std::min(now,w.since())):std::string("null"))+"}";
    return o;
}
bool parsePorter(const std::string& line,const std::string& stamp){
    auto w=split(line);return !stamp.empty()&&w.size()==2&&w[0]=="porterstate"&&w[1]==stamp;
}
std::optional<Ask> parseState(const std::string& line,const std::string& stamp){
    auto w=split(line);
#ifndef MUTANT_MSTATE_PARSE_STAMP
    if(stamp.empty()||w.empty()||w.back()!=stamp)return std::nullopt;
    w.pop_back();
#else
    if(!w.empty()&&w.back()==stamp)w.pop_back();   // the mutant: an unstamped line is taken too
#endif
    if(w.empty()||w[0]!="mstate"||w.size()>2)return std::nullopt;
    Ask a;if(w.size()==1||w[1]=="all")return a;
    auto k=key(w[1]);if(!k)return std::nullopt;a.all=false;a.key=*k;return a;
}
std::optional<uint64_t> parseReset(const std::string& line,const std::string& stamp){
    auto w=split(line);
    if(stamp.empty()||w.empty()||w.back()!=stamp)return std::nullopt;
    w.pop_back();
    if(w.empty()||w[0]!="mreset"||w.size()>2)return std::nullopt;
    if(w.size()==1)return ResetMs;
    auto s=key(w[1]);if(!s||uint64_t(*s)*1000>ResetMaxMs)return std::nullopt;
    return uint64_t(*s)*1000;
}
std::vector<uint32_t> selected(const std::map<uint32_t,spawnreg::Group>& groups,const Ask& a,uint32_t firstKey){
    std::vector<uint32_t> v;
    if(!a.all){if(groups.count(a.key))v.push_back(a.key);return v;}
    for(const auto& [k,g]:groups){
#ifndef MUTANT_MSTATE_ALL_GROUPS
        if(k<firstKey)continue;
#else
        (void)firstKey;
#endif
        v.push_back(k);}
    return v;
}
uint32_t nextKey(const std::map<uint32_t,spawnreg::Group>& groups){return groups.empty()?1:groups.rbegin()->first+1;}
bool Census::clean()const{
#ifndef MUTANT_MSTATE_RESET_WORLD
    if(!world)return false;
#endif
#ifndef MUTANT_MSTATE_RESET_SPHERES
    if(spheres)return false;
#endif
#ifndef MUTANT_MSTATE_RESET_PATHS
    if(paths)return false;
#endif
    return !groups&&!bosses&&!mules&&!bts&&!humans&&!drops;
}
std::string Census::words()const{
    Words o;o.put("groups",std::to_string(groups)).put("bosses",std::to_string(bosses)).put("mules",std::to_string(mules)).put("bts",std::to_string(bts))
     .put("humans",std::to_string(humans)).put("drops",std::to_string(drops)).put("spheres",std::to_string(spheres)).put("paths",std::to_string(paths)).put("world",std::string(world?"1":"0"));
    return o.line("").substr(1);
}
void Reset::ask(uint64_t now,uint32_t firstKey,uint64_t timeoutMs){active_=true;asked_=now;timeout_=timeoutMs;cleanSince_=0;first_=firstKey;state_="pending";}
std::optional<std::string> Reset::step(const Census& c,uint64_t now){
    if(!active_)return std::nullopt;
    const uint64_t ms=now-std::min(now,asked_);
    if(c.clean()){
        if(!cleanSince_)cleanSince_=now;
#ifndef MUTANT_MSTATE_RESET_UNSTABLE
        if(now-cleanSince_>=StableMs)
#endif
        {active_=false;state_="clean";return "MRESET row=done state=clean ms="+std::to_string(ms)+" first_key="+std::to_string(first_)+" "+c.words();}}
    else cleanSince_=0;
#ifndef MUTANT_MSTATE_RESET_FOREVER
    if(ms>=timeout_){active_=false;state_="timeout";return "MRESET row=done state=timeout ms="+std::to_string(ms)+" first_key="+std::to_string(first_)+" "+c.words();}
#endif
    return std::nullopt;
}
}
