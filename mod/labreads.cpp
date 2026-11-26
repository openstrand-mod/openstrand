#include "labreads.h"
#include "mstate.h"
#include <algorithm>
#include <cstdio>
#include <sstream>
namespace mod::labreads {
namespace {
std::vector<std::string> split(const std::string& s){std::istringstream in(s);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);return w;}
std::optional<uint32_t> whole(const std::string& t,uint32_t lo,uint32_t hi){
    if(t.empty()||t.size()>10||t.find_first_not_of("0123456789")!=std::string::npos)return std::nullopt;
    const unsigned long long v=std::stoull(t);if(v<lo||v>hi)return std::nullopt;return uint32_t(v);}
std::string q(const std::string& s){return mstate::json(s);}
const char* tf(bool b){return b?"true":"false";}
std::string mb(const std::optional<uint64_t>& b){if(!b)return "null";char t[32];std::snprintf(t,sizeof t,"%.1f",double(*b)/1048576.0);return t;}
}
const char* refusal(const Gate& g){
#ifndef MUTANT_LABREADS_RELEASE
    if(g.release)return "refused in a release build (lab only)";
#endif
    if(!g.lab)return "needs puppet_probe (the lab's command files)";
    return "";
}
bool parseWord(const std::string& line,const std::string& stamp,const char* verb){
    auto w=split(line);return !stamp.empty()&&w.size()==2&&w[0]==verb&&w[1]==stamp;
}

// ---- killgroup ----
namespace {
std::optional<KillAsk> parseAsk(const std::string& line,const std::string& stamp,const char* verb){
    auto w=split(line);
    if(stamp.empty()||w.size()<3||w.size()>4||w[0]!=verb||w.back()!=stamp)return std::nullopt;
    KillAsk a;
    if(w.size()==3){auto k=whole(w[1],1,UINT32_MAX);if(!k)return std::nullopt;a.by=KillAsk::Key;a.n=*k;return a;}
    if(w[1]=="tag"){auto k=whole(w[2],1,spawnreg::TagMax);if(!k)return std::nullopt;a.by=KillAsk::Tag;a.n=*k;return a;}
    if(w[1]=="trap"){if(w[2].size()>32||w[2].find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=std::string::npos)return std::nullopt;
        a.by=KillAsk::Trap;a.trap=w[2];return a;}
    return std::nullopt;
}
}
std::optional<KillAsk> parseKill(const std::string& line,const std::string& stamp){return parseAsk(line,stamp,"killgroup");}
std::optional<KillAsk> parseLife(const std::string& line,const std::string& stamp){return parseAsk(line,stamp,"lifestate");}
std::string askText(const KillAsk& a){
    return a.by==KillAsk::Key?std::to_string(a.n):a.by==KillAsk::Tag?"tag "+std::to_string(a.n):"trap "+a.trap;
}
std::optional<uint32_t> trapTag(const jobs::Job& j,const std::vector<std::pair<unsigned,uint32_t>>& traps,const std::string& id){
    for(unsigned t=0;t<j.triggers.size();++t){if(j.triggers[t].id!=id)continue;
        for(const auto& [trigger,tag]:traps)if(trigger==t)return tag;}
    return std::nullopt;
}
std::vector<uint32_t> killKeys(const std::map<uint32_t,spawnreg::Group>& groups,const KillAsk& a,uint32_t tag){
    std::vector<uint32_t> v;
    if(a.by==KillAsk::Key){if(groups.count(a.n))v.push_back(a.n);return v;}
    const std::string owner=spawnreg::ownerOfTag(tag);
    for(const auto& [key,g]:groups)if(g.p.owner==owner)v.push_back(key);
    return v;
}
std::vector<Killed> kill(const spawnreg::Registry& r,const std::vector<uint32_t>& keys){
    std::vector<Killed> out;
    for(const uint32_t key:keys){
        auto it=r.groups().find(key);if(it==r.groups().end())continue;
        const auto& g=it->second;Killed k;k.key=key;k.kind=g.p.kind;k.owner=g.p.owner;k.state=spawnreg::name(g.state);k.members=g.members.size();
        const auto* kind=spawnkinds::find(g.p.kind);
        if(g.state!=spawnreg::State::Alive){k.result="skipped";k.why="not alive ("+k.state+")";out.push_back(k);continue;}
        if(!kind||!r.has(kind->family)||!r.backendOf(kind->family).release){k.result="skipped";k.why="no spawner for its family";out.push_back(k);continue;}
#ifndef MUTANT_KILLGROUP_DESPAWN
        std::string why;const auto res=r.backendOf(kind->family).release(g,why);
        if(res==spawnreg::Result::Ok)k.result="released";else{k.result="waits";k.why=why.empty()?std::string("the release waits"):why;}
#else
        // The mutant: a despawn (the registry's own release), which never counts as beaten.
        std::string why;const_cast<spawnreg::Registry&>(r).release(key,why);k.result="released";
#endif
        out.push_back(k);}
    return out;
}
std::vector<std::string> killLines(const std::string& ask,const std::vector<Killed>& v){
    std::vector<std::string> lines;size_t killed=0;
    for(const auto& k:v){mstate::Words w;
        w.put("row",std::string("group")).put("key",std::to_string(k.key)).put("kind",k.kind).put("owner",k.owner).put("state",k.state)
         .put("members",std::to_string(k.members)).put("result",k.result).put("why",k.why.empty()?std::nullopt:std::optional<std::string>(k.why));
        lines.push_back(w.line("KILLGROUP"));killed+=k.result=="released";}
    mstate::Words e;e.put("row",std::string("end")).put("ask",ask).put("groups",std::to_string(v.size())).put("killed",std::to_string(killed))
        .put("method",std::string("released_as_beaten")).put("death",std::string("not_native"));
    lines.push_back(e.line("KILLGROUP"));
    return lines;
}

// ---- lifestate ----
std::vector<std::string> lifeLines(const std::string& ask,const std::vector<LifeGroup>& v){
    namespace lf=spawnreg::life;std::vector<std::string> lines;
    auto hex=[](uint64_t x){char t[24];std::snprintf(t,sizeof t,"0x%llx",(unsigned long long)x);return std::string(t);};
    for(const auto& lg:v){if(!lg.group)continue;const auto& g=*lg.group;const bool down=lf::downCounts(g.p.options);uint32_t standing=0,fallen=0;
        for(const auto& m:lg.members){const auto l=lf::classify(m.body,m.read);const bool f=lf::fallen(l,down);(f?fallen:standing)++;
            mstate::Words w;
            w.put("row",std::string("member")).put("key",std::to_string(g.key)).put("id",std::to_string(m.id)).put("actor",hex(m.actor))
             .put("body",std::string(m.body==lf::Body::MuleClass?"mule":m.body==lf::Body::Gazer?"gazer":"other"))
             .put("live",std::string(m.read.live?"1":"0")).put("read",std::string(m.read.read?"1":"0"))
             .put("state",m.read.read&&m.body==lf::Body::MuleClass?std::optional<std::string>(std::to_string(m.read.state)):std::nullopt)
             .put("flags",m.read.read?std::optional<std::string>(hex(m.read.flags)):std::nullopt)
             .put("hp",m.hp?std::optional<std::string>(std::to_string(*m.hp)):std::nullopt)
             .put("life",std::string(lf::name(l))).put("fallen",std::string(f?"1":"0"));
            lines.push_back(w.line("LIFESTATE"));}
        mstate::Words w;
        w.put("row",std::string("group")).put("key",std::to_string(g.key)).put("kind",g.p.kind).put("owner",g.p.owner).put("state",std::string(spawnreg::name(g.state)))
         .put("lives",std::string(lg.lives?"read":"none")).put("standing",std::to_string(standing)).put("fallen",std::to_string(fallen))
         .put("down",std::string(down?"beaten":"standing")).put("beaten",std::string(g.beaten?"1":"0"))
         .put("by",std::string(!g.beaten?"none":g.byLife?"life":"gone")).put("why",g.why.empty()?std::nullopt:std::optional<std::string>(g.why));
        lines.push_back(w.line("LIFESTATE"));}
    mstate::Words e;e.put("row",std::string("end")).put("ask",ask).put("groups",std::to_string(v.size()));
    lines.push_back(e.line("LIFESTATE"));
    return lines;
}

// ---- jobdoc ----
std::string jobdocJson(const jobeditor::Editor* e){
    if(!e||!e->active())return "{\"open\":false}";
    const auto& d=e->draft();const std::string doc=e->document();
    std::optional<jobs::Job> back;if(!doc.empty())back=jobs::parse(doc);
#ifndef MUTANT_JOBDOC_FORMAT
    const unsigned format=back?back->format:d.format;
#else
    const unsigned format=jobs::Format;   // the mutant: the build's newest format, not the document's
#endif
    std::string o="{\"open\":true,\"name\":"+q(d.name)+",\"id\":"+q(d.id)+",\"valid\":"+tf(e->valid())+",\"errors\":[";
    for(size_t i=0;i<e->errors().size();++i)o+=std::string(i?",":"")+q(e->errors()[i]);
    o+="],\"format\":"+std::to_string(format)+",\"digest\":"+(back?q(jobs::digestHex(*back)):std::string("null"))+",\"tier\":"+q(jobs::tierName(jobs::tier(d)));
    o+=",\"doc\":"+(doc.empty()?std::string("null"):doc)+"}";
    return o;
}

// ---- boardstate ----
std::string modeOf(const jobboard::Row& r){
#ifndef MUTANT_BOARDSTATE_MODE
    return r.convoy&&r.race?"both":r.race?"race":r.convoy?"convoy":"none";
#else
    return r.convoy?"convoy":"race";   // the mutant: a row with both modes said as convoy only
#endif
}
std::string boardJson(const jobboard::Board* b,bool drawn){
    if(!b)return "{\"on\":false}";
    const auto rows=b->visible();const auto sel=b->selected();
    const size_t at=rows.empty()?0:std::min(b->row(),rows.size()-1);
    auto row=[](const jobboard::Row& r){
        return "{\"id\":"+q(r.id)+",\"name\":"+q(r.name)+",\"mode\":"+q(modeOf(r))+",\"source\":"+q(jobboard::sourceName(r.source))+",\"tier\":"+q(r.tier)
              +",\"version\":"+std::to_string(r.version)+",\"why\":"+q(r.why)+"}";};
    std::string o="{\"on\":true,\"open\":"+std::string(tf(b->shown()))+",\"drawn\":"+tf(drawn)+",\"source\":"+q(jobboard::sourceName(b->source()))
        +",\"filter\":"+q(jobboard::filterName(b->filter()))+",\"level\":"+std::to_string(b->level())+",\"row\":"+(rows.empty()?std::string("null"):std::to_string(at));
    o+=",\"selected\":"+(sel?row(*sel):std::string("null"))+",\"rows\":[";
    for(size_t i=0;i<rows.size();++i)o+=std::string(i?",":"")+row(rows[i]);
    o+="],\"community\":"+std::to_string(b->communityRows())+",\"story\":"+std::to_string(b->storyRows())+"}";
    return o;
}

// ---- memstate ----
std::optional<bool> parseMem(const std::string& line,const std::string& stamp){
    auto w=split(line);
    if(stamp.empty()||w.size()<2||w.size()>3||w[0]!="memstate"||w.back()!=stamp)return std::nullopt;
    if(w.size()==3&&w[1]!="mark")return std::nullopt;
    return w.size()==3;
}
std::string MemMark::json(const Memory& m,uint64_t now,double spawnModeMb) const {
    std::string since="null";
    if(bytes_&&m.privateBytes){char t[32];std::snprintf(t,sizeof t,"%.1f",(double(*m.privateBytes)-double(*bytes_))/1048576.0);since=t;}
    char sm[32];std::snprintf(sm,sizeof sm,"%.1f",spawnModeMb);
    return "{\"working_set_mb\":"+mb(m.workingSet)+",\"private_mb\":"+mb(m.privateBytes)+",\"peak_mb\":"+mb(m.peak)+",\"mark_mb\":"+mb(bytes_)
        +",\"since_mark_mb\":"+since+",\"mark_ago_ms\":"+(bytes_?std::to_string(now>at_?now-at_:0):std::string("null"))
        +",\"spawn_mode_mb\":"+(spawnModeMb>0?std::string(sm):std::string("null"))+"}";
}
}
