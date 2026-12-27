#include "../core/api.h"
#include "finishflow.h"
#include "core.h"
#include "swallow.h"
#include "owner.h"
#include <fstream>
#include <ctime>
namespace launcher::finishflow {
namespace {
std::string read(const std::filesystem::path& p,size_t max){std::ifstream f(p,std::ios::binary);if(!f)throw std::runtime_error("The staged save is unavailable.");std::string b;char chunk[16384];while(f.read(chunk,sizeof chunk)||f.gcount()){b.append(chunk,size_t(f.gcount()));if(b.size()>max)throw std::runtime_error("The staged save is too large.");}if(!f.eof())throw std::runtime_error("The staged save could not be read.");return b;}
}
json::Value document(const Staged& s,const Session& c){auto v=world::storyfinish::document(s.covered);v.set("other_story",s.otherStory);v.set("instance",c.instance);v.set("playthrough",c.playthrough);v.set("generation",s.generation);v.set("sha256",s.hash);v.set("host",world::storysave::title(s.host));v.set("next_start",true);return v;}
bool authorisedPublisher(strand::Target t,const storysave::Fetch& fetch){
#ifdef MUTANT_HOSTFINISH_PUBLISHER
    (void)t;(void)fetch;return true;
#else
    strand::Policy p;strand::Http h;std::string why;
    return owner::connect(t,fetch,p,why)&&p.hostFinish&&strand::call(t,fetch,"GET",strand::base(t)+api::OwnerPlayers,"",h)&&h.status==200;
#endif
}
std::optional<saves::Checkpoint> exact(const std::filesystem::path& mod,const std::filesystem::path& account,const Session& c,json::Value& coverage){
    coverage={};try{
        if(!c.shared||!c.publisher)return {};
        const auto v=json::parseFile(read(mod/"story-finish-ready.json",4096),4096);const auto m=world::storyfinish::coverage(v);
#ifndef MUTANT_HOSTFINISH_INSTANCE
        if(m.playthrough!=c.playthrough||m.server!=c.server)return {};
#endif
        auto named=saves::named(account,v.get("file").string());if(!named)return {};
#ifndef MUTANT_HOSTFINISH_EXACT_HASH
        if(named->bytes.size()!=size_t(v.get("size").integer())||world::storysave::hash(named->bytes)!=v.get("sha256").string())return {};
#endif
        coverage=world::storyfinish::document(m);coverage.set("host",world::storysave::title(v.get("host").string()));return named;
    }catch(const std::exception&){return {};}
}
Start planStart(const Session& c,const std::optional<world::storyfinish::Coverage>& server,const std::optional<world::storyfinish::Coverage>& ready){
    Start out;
    const bool mine=c.shared&&c.publisher;
    auto other=[&](const world::storyfinish::Coverage& v){return v.playthrough!=c.playthrough||v.server!=c.server;};
#ifdef MUTANT_HOSTFINISH_FORGET_LAUNCH
    out.forget=server.has_value();
#else
    if(server&&(!mine||other(*server)))out.forget=true;
#endif
    if(ready&&(!mine||other(*ready)))out.dropReady=true;
    if(!mine)return out;
    if(ready&&!out.dropReady)out.covered=ready;else if(server&&!out.forget)out.covered=server;
    return out;
}
Taken readTaken(const std::function<std::string(const std::string&)>& field){
    Taken t;try{t.generation=std::stoll(field("finish_generation"));}catch(const std::exception&){}
    try{t.sequence=std::stoll(field("finish_sequence"));}catch(const std::exception&){}
    t.hash=field("finish_hash");t.timeline=field("finish_timeline");return t;}
bool newerThan(const Taken& taken,const storysave::Meta& m){
#ifdef MUTANT_HOSTFINISH_TAKEN
    (void)taken;(void)m;return true;
#else
    if(!taken.hash.empty()&&m.hash==taken.hash)return false;
    if(m.generation>taken.generation)return true;
    try{auto c=world::storyfinish::coverage(m.coverage);return !taken.timeline.empty()&&c.timeline==taken.timeline&&c.sequence>taken.sequence;}catch(const std::exception&){return false;}
#endif
}
Offer eligible(const Session& c,const storysave::Meta& m,const Taken& taken,const std::string& hostPlaythrough,int64_t next){
    if(!c.shared||c.publisher)return Offer::None;
#ifndef MUTANT_HOSTFINISH_COVERAGE
    if(m.coverage.isNull())return Offer::None;
#endif
#ifndef MUTANT_HOSTFINISH_NEXT
    if(m.generation>=next)return Offer::None;
#else
    (void)next;
#endif
#ifndef MUTANT_HOSTFINISH_OLD
    if(!newerThan(taken,m))return Offer::None;
#else
    (void)taken;
#endif
    try{
#ifdef MUTANT_HOSTFINISH_COVERAGE
        if(m.coverage.isNull())return Offer::Continue;
#endif
        const auto covered=world::storyfinish::coverage(m.coverage);
        if(covered.server!=c.server||m.generation<=0||m.size<=0||!world::storysave::hashText(m.hash))return Offer::None;
#ifndef MUTANT_HOSTFINISH_PLAYTHROUGH
        if(!hostPlaythrough.empty()&&covered.playthrough!=hostPlaythrough)return Offer::OtherStory;
#else
        (void)hostPlaythrough;
#endif
        return Offer::Continue;
    }catch(const std::exception&){return Offer::None;}
}
Offer offerAtStart(playthroughs::Kind kind,playthroughs::Start start,const storysave::Meta& m,const Taken& taken,const std::string& server,const std::string& hostPlaythrough,int64_t next){
#ifndef MUTANT_HOSTFINISH_START_OWN
    if(kind!=playthroughs::Kind::Shared||start==playthroughs::Start::Mine)return Offer::None;
#else
    (void)kind;(void)start;
#endif
    return eligible({"nextstart","local",server,true,false,"",{},""},m,taken,hostPlaythrough,next);
}
std::string offerText(Offer o){
    if(o==Offer::OtherStory)return "The host now plays another story playthrough. Continue from its save?";
    return "The host finished a story order. Continue from their save, keeping your present save set in history?";
}
bool offerInstead(playflow::Plan& plan,Offer offer){
    if(offer==Offer::None)return false;
#ifndef MUTANT_HOSTFINISH_INSTEAD_ANY
    if(plan.start!=playthroughs::Start::HostFirst||plan.act!=playflow::Plan::Mine)return false;
#endif
    plan.act=playflow::Plan::Ask;plan.serverStory=true;plan.decision.reason=offerText(offer);return true;
}
Record recordAfter(const playflow::Plan& plan,playflow::Answer answer,bool finishedOffer){
    if(answer==playflow::Answer::Cancel)return Record::None;
    if(plan.act==playflow::Plan::Take||((plan.act==playflow::Plan::Ask||plan.act==playflow::Plan::Warn)&&answer==playflow::Answer::Take))return Record::Taken;
#ifndef MUTANT_HOSTFINISH_DECLINE
    if(finishedOffer&&plan.act==playflow::Plan::Ask&&answer==playflow::Answer::Mine)return Record::Declined;
#else
    (void)finishedOffer;
#endif
    return Record::None;
}
Fields recordFields(Record r,const storysave::Meta& m){
    Fields out;if(r==Record::None)return out;
    std::string timeline;int64_t sequence=0;std::string host;
    try{auto c=world::storyfinish::coverage(m.coverage);timeline=c.timeline;sequence=c.sequence;host=c.playthrough;}catch(const std::exception&){}
#ifdef MUTANT_HOSTFINISH_RECORD_UNCOVERED
    if(host.empty())return out;
#endif
    out.push_back({"finish_generation",std::to_string(m.generation)});out.push_back({"finish_hash",m.hash});out.push_back({"finish_timeline",timeline});out.push_back({"finish_sequence",std::to_string(sequence)});
    if(r==Record::Taken&&!host.empty())out.push_back({"finish_host_playthrough",host});
    return out;
}
std::filesystem::path partFile(const std::filesystem::path& folder){
    std::error_code ec;std::filesystem::create_directories(folder,ec);
#ifndef MUTANT_HOSTFINISH_PART
    for(std::filesystem::directory_iterator it(folder,ec),end;!ec&&it!=end;it.increment(ec))if(it->path().extension()==".part"&&it->is_regular_file(ec))std::filesystem::remove(it->path(),ec);
#endif
    return folder/"finished.part";
}
std::optional<Staged> loadStaged(const std::filesystem::path& folder,const saves::Account& account){
    std::error_code none;if(!std::filesystem::exists(folder/"offer.json",none))return {};   // nothing staged: no failure, and no line in the log
    try{
        const auto v=json::parseFile(read(folder/"offer.json",8192),8192);Staged s;s.covered=world::storyfinish::coverage(v);s.generation=v.get("generation").integer();s.hash=v.get("sha256").string();s.host=world::storysave::title(v.get("host").string());s.otherStory=v.get("other_story").boolean();
        if(s.generation<=0||!world::storysave::hashText(s.hash))return {};
        const auto bytes=read(folder/"checkpoint.dat",world::storysave::MaxBytes);
#ifndef MUTANT_HOSTFINISH_STAGED_HASH
        if(world::storysave::hash(bytes)!=s.hash||saves::inspect(bytes).user!=saves::userFor(account))return {};
#endif
        return s;
    }catch(const std::exception& e){logSwallow("finished story: the staged save cannot be used",e);return {};}
}
Staged stage(const Session& c,const storysave::Meta& m,const std::string& bytes,const saves::Account& account,const std::filesystem::path& destination,const std::string& host,playthroughs::Fs* fs){
    if(eligible(c,m,{},"",m.generation+1)==Offer::None||!account.known()||bytes.size()!=size_t(m.size)||world::storysave::hash(bytes)!=m.hash||!saves::inspect(bytes).checkpoint)throw std::runtime_error("The host's finished save could not be verified.");
#ifdef MUTANT_HOSTFINISH_EPIC_USER
    auto mine=saves::resign(bytes,saves::userForAccount(account.steam));Staged s;   // (mutant) an Epic account is signed as Steam account 0
#else
    auto mine=saves::resign(bytes,saves::userFor(account));Staged s;
#endif
    s.generation=m.generation;s.covered=world::storyfinish::coverage(m.coverage);s.hash=world::storysave::hash(mine);s.host=host;
    if(fs)fs->write(destination,mine);else atomicWrite(destination,mine);
#ifndef MUTANT_HOSTFINISH_READBACK
    if(read(destination,world::storysave::MaxBytes)!=mine||saves::inspect(mine).user!=saves::userFor(account))throw std::runtime_error("The staged save could not be verified.");
#endif
    return s;
}
playflow::PublishResult sharingRound(storysave::Publisher& pub,strand::Target t,const storysave::Fetch& fetch,const Session& context,const std::filesystem::path& mod,
    const std::filesystem::path& account,const std::optional<saves::Checkpoint>& mine,const std::filesystem::path& file,int64_t now,bool running,bool exit,
    int64_t offset,std::string& resetSeen,std::string& coveredNote){
    coveredNote.clear();
    if(context.shared&&context.publisher){
        // The mod asks for the forget (its covered orders are no longer completed, or it saw an older timeline).
        std::ifstream f(mod/"story-finish-reset.json");std::string text((std::istreambuf_iterator<char>(f)),{});
        if(!text.empty())try{auto v=json::parseFile(text,4096);auto c=world::storyfinish::session(v);std::string why;
            if(text!=resetSeen&&v.get("reset").boolean()&&c.instance==context.instance&&c.playthrough==context.playthrough&&c.server==context.server&&storysave::forgetFinished(t,fetch,why))resetSeen=text;
        }catch(const std::exception& e){logSwallow("finished story: the mod's reset request",e);}
    }
    json::Value covered;
    auto named=exact(mod,account,context,covered);
    if(named){strand::Policy rules;if(strand::fetchPolicy(t,fetch,rules)!=strand::Fetch::Ok||!rules.hostFinish)named.reset();}
    if(named){
        storysave::Description d;std::string why;
        if(storysave::describe(t,fetch,d,why)&&d.finished){
            if(d.finished->hash==world::storysave::hash(named->bytes)&&d.finished->coverage.dump()==covered.dump()){
                // Already there: the mod may not have heard (the launcher quit before it wrote the file).
                try{atomicWrite(mod/"story-finish-published.json",world::storyfinish::publishedDocument(world::storyfinish::coverage(covered),d.finished->hash,d.finished->generation).dump());}catch(const std::exception& e){logSwallow("finished story: writing story-finish-published.json (already on the server)",e);}
                named.reset();}
            else if(d.finished->coverage.get("timeline").string()!=covered.get("timeline").string())storysave::forgetFinished(t,fetch,why);
        }
    }
    if(named){
        auto r=playflow::publishRound(pub,t,fetch,named,account/named->folder/"checkpoint.dat",now,running,exit,offset,covered);
        if(r.what==playflow::Shared::Uploaded||r.what==playflow::Shared::Unchanged){
            try{atomicWrite(mod/"story-finish-published.json",world::storyfinish::publishedDocument(world::storyfinish::coverage(covered),world::storysave::hash(named->bytes),r.meta.generation).dump());}catch(const std::exception& e){logSwallow("finished story: writing story-finish-published.json",e);}
        }else if(r.what==playflow::Shared::Failed)coveredNote=r.message;
#ifdef MUTANT_HOSTFINISH_SETTLE_COVERED
        if(r.what==playflow::Shared::Uploaded)return r;
#endif
#ifdef MUTANT_HOSTFINISH_BLOCK
        if(r.what==playflow::Shared::Failed)return r;
#endif
    }
    return playflow::publishRound(pub,t,fetch,mine,file,now,running,exit,offset);
}
}
