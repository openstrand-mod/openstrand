#include "finishflow.h"
#include "core.h"
#include "owner.h"
#include <fstream>
namespace launcher::finishflow {
namespace {
std::string read(const std::filesystem::path& p,size_t max){std::ifstream f(p,std::ios::binary);if(!f)throw std::runtime_error("The staged save is unavailable.");std::string b;char chunk[16384];while(f.read(chunk,sizeof chunk)||f.gcount()){b.append(chunk,size_t(f.gcount()));if(b.size()>max)throw std::runtime_error("The staged save is too large.");}if(!f.eof())throw std::runtime_error("The staged save could not be read.");return b;}
}
json::Value document(const Staged& s,const Session& c){auto v=world::storyfinish::document(s.covered);v.set("instance",c.instance);v.set("playthrough",c.playthrough);v.set("generation",s.generation);v.set("sha256",s.hash);v.set("host",world::storysave::title(s.host));v.set("next_start",true);return v;}
bool authorisedPublisher(strand::Target t,const storysave::Fetch& fetch){
#ifdef MUTANT_HOSTFINISH_PUBLISHER
    (void)t;(void)fetch;return true;
#else
    strand::Policy p;strand::Http h;std::string why;
    return owner::connect(t,fetch,p,why)&&p.hostFinish&&strand::call(t,fetch,"GET",strand::base(t)+"/coop/owner/players","",h)&&h.status==200;
#endif
}
std::optional<saves::Checkpoint> exact(const std::filesystem::path& mod,const std::filesystem::path& account,const Session& c,json::Value& coverage){
    coverage={};try{
        if(!c.shared||!c.publisher)return {};
        const auto v=json::parseFile(read(mod/"story-finish-ready.json",4096),4096);const auto m=world::storyfinish::coverage(v);
#ifndef MUTANT_HOSTFINISH_INSTANCE
        if(m.instance!=c.instance||m.playthrough!=c.playthrough||m.server!=c.server)return {};
#endif
        auto named=saves::named(account,v.get("file").string());if(!named)return {};
#ifndef MUTANT_HOSTFINISH_EXACT_HASH
        if(named->bytes.size()!=size_t(v.get("size").integer())||world::storysave::hash(named->bytes)!=v.get("sha256").string())return {};
#endif
        coverage=world::storyfinish::document(m);coverage.set("host",world::storysave::title(v.get("host").string()));return named;
    }catch(const std::exception&){return {};}
}
bool eligible(const Session& c,const storysave::Meta& m,int64_t last,const std::string& hostPlaythrough){
    if(!c.shared||c.publisher)return false;
#ifndef MUTANT_HOSTFINISH_COVERAGE
    if(m.coverage.isNull())return false;
#endif
#ifndef MUTANT_HOSTFINISH_OLD
    if(m.generation<=last)return false;
#else
    (void)last;
#endif
    try{
#ifdef MUTANT_HOSTFINISH_COVERAGE
        if(m.coverage.isNull())return true;
#endif
        const auto covered=world::storyfinish::coverage(m.coverage);
#ifndef MUTANT_HOSTFINISH_PLAYTHROUGH
        if(covered.server!=c.server||(!hostPlaythrough.empty()&&covered.playthrough!=hostPlaythrough))return false;
#else
        (void)hostPlaythrough;
#endif
        return m.generation>0&&m.size>0&&world::storysave::hashText(m.hash);
    }catch(const std::exception&){return false;}
}
bool offerAtStart(playthroughs::Kind kind,playthroughs::Start start,const storysave::Meta& m,int64_t last,const std::string& server,const std::string& hostPlaythrough){
#ifndef MUTANT_HOSTFINISH_START_OWN
    if(kind!=playthroughs::Kind::Shared||start==playthroughs::Start::Mine)return false;
#else
    (void)kind;(void)start;
#endif
    return eligible({"nextstart","local",server,true,false},m,last,hostPlaythrough);
}
Staged stage(const Session& c,const storysave::Meta& m,const std::string& bytes,uint32_t account,const std::filesystem::path& destination,const std::string& host,playthroughs::Fs* fs){
    if(!eligible(c,m,0,"")||!account||bytes.size()!=size_t(m.size)||world::storysave::hash(bytes)!=m.hash||!saves::inspect(bytes).checkpoint)throw std::runtime_error("The host's finished save could not be verified.");
    auto mine=saves::resign(bytes,saves::userForAccount(account));Staged s;s.generation=m.generation;s.covered=world::storyfinish::coverage(m.coverage);s.hash=world::storysave::hash(mine);s.host=host;
    if(fs)fs->write(destination,mine);else atomicWrite(destination,mine);
#ifndef MUTANT_HOSTFINISH_READBACK
    if(read(destination,world::storysave::MaxBytes)!=mine||saves::inspect(mine).user!=saves::userForAccount(account))throw std::runtime_error("The staged save could not be verified.");
#endif
    return s;
}
}
