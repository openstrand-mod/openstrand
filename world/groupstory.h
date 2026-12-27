#pragma once
// The group's story save on the server (docs/design/group-story-save.md; calls in docs/reference/server-api.md): any trusted player's
// launcher uploads the save it captured after a finished order, and whoever is behind can go on from it. A store of its own beside the
// world file (.group-story), so a host's launcher that uploads its newest save every two minutes (storysave.h) cannot push it out.
// The server compares the completed orders and never reads the save.
#include "world.h"
#include "api.h"
#include "storysave.h"
#include "groupstory_format.h"
#include "../common/fileio.h"
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
namespace world::groupstory {
constexpr size_t Kept=3,MostStaged=4,HeaderBytes=512*1024;
constexpr int64_t StageIdle=600,Hour=3600,UploadsAnHour=30;
class Store {
    struct Save { Meta meta;std::string bytes; };
    struct Staged { Save save;int64_t epoch=0,touched=0; };
    struct State { std::vector<Save> kept;std::optional<Save> split;int64_t epoch=1,high=0; };   // kept: newest first
    std::mutex lock_;std::filesystem::path path_;State s_;std::map<std::string,Staged> staged_;std::map<std::string,std::vector<int64_t>> uploads_;bool available_=true;
    static Reply reply(int status,const std::string& message,const char* verdict=nullptr){auto v=json::Value::object();v.set("message",message);if(verdict)v.set("verdict",verdict);return {status,v.dump()};}
    static bool may(World& w,const std::string& who,const std::string& person){const auto rule=w.policy().groupStory;
#ifdef MUTANT_GROUPSTORY_WHO
        return rule!="off";
#endif
        return who==w.owner()?rule!="off":rule=="everyone"||(rule=="members"&&w.apiMe(person).get("member").boolean());}
    // who: the key that signed. person: the player that key says it is: the same where players are known by their keys, the account their game
    // signs in with on a server without keys.
    Reply state(World& w,const std::string& who,const std::string& person,int64_t now,const char* verdict=nullptr,int64_t offset=0) const {
        auto v=json::Value::object();v.set("epoch",s_.epoch);v.set("rule",w.policy().groupStory);v.set("may_publish",!who.empty()&&may(w,who,person));
        if(!s_.kept.empty())v.set("save",document(s_.kept.front().meta,now));
        v.set("from_owner",!s_.kept.empty()&&!w.owner().empty()&&s_.kept.front().meta.by==w.owner());
        auto older=json::Value::array();for(size_t i=1;i<s_.kept.size();++i)older.push(document(s_.kept[i].meta,now,false));
        v.set("older",older);
        if(s_.split)v.set("split",document(s_.split->meta,now,false));
        if(verdict)v.set("verdict",verdict);
        v.set("offset",offset);return {200,v.dump()};}
    bool persist(const State& next){
#ifdef MUTANT_GROUPSTORY_PERSIST
        (void)next;return true;
#endif
        if(path_.empty())return true;
        auto doc=json::Value::object(),list=json::Value::array();doc.set("format",1);doc.set("epoch",next.epoch);doc.set("high",next.high);
        for(auto& s:next.kept)list.push(document(s.meta,s.meta.created));
        doc.set("saves",list);if(next.split)doc.set("split",document(next.split->meta,next.split->meta.created));
        const auto head=doc.dump()+"\n";if(head.size()>HeaderBytes)return false;
        std::vector<std::string_view> parts{head};for(auto& s:next.kept)parts.push_back(s.bytes);
        if(next.split)parts.push_back(next.split->bytes);
        std::string why;return common::replaceFileParts(path_,parts,why);}
    // On disk first, then in memory: a full disk leaves both as they were.
    bool become(State next){
#ifndef MUTANT_GROUPSTORY_SPLIT_STALE
        // A split is over once the group's save holds everything the other one has.
        if(next.split&&!next.kept.empty()){auto r=relation(next.kept.front().meta.done,next.split->meta.done);if(r==Relation::Same||r==Relation::Behind)next.split.reset();}
#endif
#ifndef MUTANT_GROUPSTORY_KEEP
        if(next.kept.size()>Kept)next.kept.resize(Kept);
#endif
        if(!persist(next))return false;
        s_=std::move(next);return true;}
    std::optional<Reply> refusedAs(const std::string& who,int64_t epoch,Relation r) const {
#ifndef MUTANT_GROUPSTORY_EPOCH
        if(epoch!=s_.epoch)return reply(409,"The group went on from another save. Take the group's save, or stay on your own.","moved");
#endif
        if(r==Relation::Same)return reply(409,"The group's save has the same finished orders already.","same");
        if(r==Relation::Behind)return reply(409,"The group's save is further on than this one.","behind");
#ifndef MUTANT_GROUPSTORY_SPLIT_ANYONE
        // One open split at a time; whoever made it may bring a newer save of the same side.
        if(r==Relation::Split&&s_.split&&s_.split->meta.by!=who)return reply(409,"The group's story is split already. The owner has to choose first.","split-open");
#endif
        return std::nullopt;}
    Relation stands(const Orders& mine) const {return s_.kept.empty()?Relation::Ahead:relation(s_.kept.front().meta.done,mine);}
    void forget(int64_t now){for(auto it=staged_.begin();it!=staged_.end();)it=now-it->second.touched>StageIdle?staged_.erase(it):std::next(it);}
    Reply begin(World& w,const json::Value& in,const std::string& who,const std::string& person,int64_t now){
        Staged up;auto& m=up.save.meta;m.size=in.get("size").integer();m.hash=in.get("sha256").string();m.title=storysave::title(in.get("title").string());m.store=in.get("store").string();m.by=who;m.created=now;
        if(!in.get("size").isInt()||m.size<=0||!storysave::hashText(m.hash)||!in.get("title").isString()||m.store.size()>StoreBytes||m.store!=storysave::title(m.store)||!in.get("epoch").isInt())return reply(400,"size, checksum, title and epoch required");
#ifndef MUTANT_GROUPSTORY_SIZE
        if(m.size>int64_t(storysave::MaxBytes))return reply(413,"story save exceeds 16 MiB");
#endif
        m.done=orders(in.get("orders"));m.cases=cases(in.get("cases"));m.name=cut(w.apiMe(person).get("name").string(),NameBytes);up.epoch=in.get("epoch").integer();up.touched=now;
        const auto r=stands(m.done);if(auto no=refusedAs(who,up.epoch,r))return *no;
        forget(now);
        if(auto had=staged_.find(who);had!=staged_.end()&&had->second.save.meta.hash==m.hash&&had->second.save.meta.size==m.size&&had->second.save.meta.done==m.done&&had->second.epoch==up.epoch){
            had->second.touched=now;return state(w,who,person,now,word(r),int64_t(had->second.save.bytes.size()));}   // the same one goes on where it stopped
#ifndef MUTANT_GROUPSTORY_STAGE_CAP
        if(!staged_.count(who)&&staged_.size()>=MostStaged)return reply(429,"Too many saves are on their way to this server. Try again in a minute.");
#endif
        auto& times=uploads_[who];times.erase(std::remove_if(times.begin(),times.end(),[&](int64_t t){return now-t>=Hour;}),times.end());
#ifndef MUTANT_GROUPSTORY_RATE
        if(int64_t(times.size())>=UploadsAnHour)return reply(429,"Too many story saves from you in an hour.");
#endif
        times.push_back(now);staged_[who]=std::move(up);return state(w,who,person,now,word(r));}
    Reply chunk(World& w,const json::Value& in,const std::string& who,const std::string& person,int64_t now){
        forget(now);auto it=staged_.find(who);
        if(it==staged_.end()||in.get("sha256").string()!=it->second.save.meta.hash)return reply(409,"begin the upload again","begin");
        auto& up=it->second;auto& have=up.save.bytes;std::string bytes;const auto at=in.get("offset").integer();
        if(!in.get("offset").isInt()||at<0||!in.get("bytes").isString()||!storysave::unhex(in.get("bytes").string(),bytes)||bytes.empty())return reply(400,"bounded story save chunk required");
        if(at<int64_t(have.size())){if(at+int64_t(bytes.size())>int64_t(have.size())||have.compare(size_t(at),bytes.size(),bytes)!=0)return reply(409,"story save chunk differs","begin");}
        else {if(at!=int64_t(have.size())||int64_t(bytes.size())>up.save.meta.size-at)return reply(409,"story save chunk offset differs","begin");have+=bytes;}
        up.touched=now;
        if(int64_t(have.size())!=up.save.meta.size)return state(w,who,person,now,nullptr,int64_t(have.size()));
#ifndef MUTANT_GROUPSTORY_HASH
        if(storysave::hash(have)!=up.save.meta.hash){staged_.erase(it);return reply(400,"story save checksum differs","begin");}
#endif
        // Another player may have been quicker: compared again now that it is whole.
        auto r=stands(up.save.meta.done);
#ifndef MUTANT_GROUPSTORY_COMMIT_CHECK
        if(auto no=refusedAs(who,up.epoch,r)){staged_.erase(it);return *no;}
#endif
        auto next=s_;auto save=up.save;save.meta.generation=++next.high;save.meta.created=now;
        // What the group did not have yet, for whoever reads the journal later. The first save of all tells nothing: it is where the group begins.
        const auto name=save.meta.name;std::vector<int64_t> fresh;if(!s_.kept.empty())for(auto o:save.meta.done)if(const auto& had=s_.kept.front().meta.done;std::find(had.begin(),had.end(),o)==had.end())fresh.push_back(o);
        if(r==Relation::Split)next.split=std::move(save);else next.kept.insert(next.kept.begin(),std::move(save));
        if(!become(std::move(next))){have.resize(have.size()-bytes.size());return reply(507,"story save storage unavailable");}   // the last piece may be sent again
        staged_.erase(who);
#ifndef MUTANT_GROUPSTORY_JOURNAL
        if(!fresh.empty())w.journalStory(r==Relation::Split?"split":"story",person,name,fresh,now);
#endif
        return state(w,who,person,now,r==Relation::Split?"split":"current");}
    Reply decide(World& w,const json::Value& in,const std::string& who,int64_t now){
        const auto op=in.get("op").string();const auto gen=in.get("generation").integer(-1);auto next=s_;
        if(op=="remove"){next.kept.clear();next.split.reset();}
        else if(op=="choose"){
            if(!next.split||next.kept.empty())return reply(409,"there is no split to settle");
            if(gen==next.split->meta.generation)next.kept.insert(next.kept.begin(),*next.split);
            else if(gen!=next.kept.front().meta.generation)return reply(409,"the split changed: look again");   // the owner answers what was shown
#ifndef MUTANT_GROUPSTORY_CHOICE_FINAL
            else next.kept.insert(next.kept.begin()+1,*next.split);   // a wrong choice can be taken back: the other one stays in the list
#endif
            next.split.reset();}
        else if(op=="rollback"){
            auto it=std::find_if(next.kept.begin(),next.kept.end(),[&](const Save& s){return s.meta.generation==gen;});
            if(it==next.kept.end()||it==next.kept.begin())return reply(409,"that save is not kept here");
#ifndef MUTANT_GROUPSTORY_BACK_FINAL
            std::rotate(next.kept.begin(),it,it+1);if(next.split)next.kept.push_back(*next.split);   // the ones after it stay in the list, so that going back can be taken back
#else
            next.kept.erase(next.kept.begin(),it);
#endif
            next.split.reset();}
        else return reply(400,"unknown group story operation");
        // A launcher that still holds the other progress played from the old epoch and cannot put it back by itself.
#ifndef MUTANT_GROUPSTORY_EPOCH_RAISED
        ++next.epoch;
#endif
        const bool moved=op=="remove"?!s_.kept.empty():next.kept.front().meta.generation!=s_.kept.front().meta.generation;
        if(!become(std::move(next)))return reply(507,"story save storage unavailable");
#ifndef MUTANT_GROUPSTORY_JOURNAL
        if(moved)w.journalStory("moved",who,w.apiMe(who).get("name").string(),{},now);
#endif
        staged_.clear();return state(w,who,who,now);}
public:
    // An empty path is the in-memory test store. A damaged file fails closed and is never replaced silently.
    void open(const std::filesystem::path& worldPath){
        std::lock_guard<std::mutex> g(lock_);available_=false;path_=worldPath;path_+=".group-story";s_={};staged_.clear();uploads_.clear();
        const auto bad=[]{throw std::runtime_error("invalid group story store");};std::error_code ec;
        if(!std::filesystem::exists(path_,ec)){if(ec)throw std::runtime_error("group story storage unavailable");available_=true;return;}
        if(std::filesystem::file_size(path_,ec)>(Kept+1)*storysave::MaxBytes+HeaderBytes||ec)bad();
        std::ifstream f(path_,std::ios::binary);std::string head;char c;while(f.get(c)&&c!='\n'){head+=c;if(head.size()>HeaderBytes)bad();}
        const auto doc=json::parseFile(head,HeaderBytes);State s;s.epoch=doc.get("epoch").integer();s.high=doc.get("high").integer();const auto saves=doc.get("saves");
        if(doc.get("format").integer()!=1||s.epoch<=0||s.high<0||s.high==INT64_MAX||!saves.isArray()||saves.items().size()>Kept||(doc.has("split")&&saves.items().empty()))bad();
        const auto read=[&](const json::Value& v){Save x;x.meta=metadata(v);if(x.meta.generation>s.high)bad();x.bytes.resize(size_t(x.meta.size));f.read(x.bytes.data(),std::streamsize(x.bytes.size()));
            if(!f||storysave::hash(x.bytes)!=x.meta.hash)bad();
            return x;};
        for(auto& v:saves.items())s.kept.push_back(read(v));
        if(doc.has("split"))s.split=read(doc.get("split"));
        if(f.get(c))bad();
        s_=std::move(s);available_=true;}
    // call: group-story, group-story-range or owner/group-story. signer: whose key signed it ("" nobody's).
    Reply api(World& w,const std::string& method,const std::string& call,const std::string& player,const std::string& body,const std::string& signer,int64_t now,
              const std::string& generation={},const std::string& offset={},const std::string& count={}){
        const bool owner=call=="owner/group-story",post=method=="POST";
        if((owner&&!post)||(call=="group-story-range"&&post)||(!post&&method!="GET"))return reply(404,"not found");
        // Without keys a player's game signs in with an account, and the launcher's key is nobody the server knows: `player` names who that is, as
        // everywhere on such a server. The key still tells the uploads apart, and from the owner's.
        bool named=w.policy().identity!="keys"&&!signer.empty()&&signer!=player&&accountKeyText(player)&&!identity::accountIsKey(player);
#ifdef MUTANT_GROUPSTORY_NAMED
        named=false;
#endif
        if(!post){if(auto no=storysave::readRefused(w,player,named?std::string():signer))return *no;}
        else {
#ifndef MUTANT_GROUPSTORY_SIGNED
            if(signer.empty())return reply(401,"a story save is signed by the player it comes from");
#endif
#ifndef MUTANT_GROUPSTORY_OWNER
            if(owner&&(w.owner().empty()||signer!=w.owner()))return reply(403,"only the server's owner decides this");
#endif
            }
        const auto who=signer.empty()?player:signer;
        const auto person=named?player:who;
#ifndef MUTANT_GROUPSTORY_BANNED
        if(w.banned(who)||w.banned(person))return reply(403,"this player is banned");
#endif
        std::lock_guard<std::mutex> g(lock_);
        if(!available_)return reply(503,"group story storage unavailable");
        try{
            json::Value in;if(post){if(body.size()>2*storysave::ChunkBytes+HeaderBytes)return reply(413,"story save request too large");in=json::parseFile(body,2*storysave::ChunkBytes+HeaderBytes);if(!in.isObject())return reply(400,"story save request must be an object");}
            if(owner&&in.get("op").string()=="remove")return decide(w,in,who,now);   // also with the rule off
            const auto p=w.policy();
#ifndef MUTANT_GROUPSTORY_RULE
            if(p.groupStory=="off"||p.storySave!="on")return reply(403,"the group's story save is switched off here");
#endif
            if(owner)return decide(w,in,who,now);
            if(post){
                if(!may(w,who,person))return reply(403,p.groupStory=="owner"?"only the server's owner shares story saves here":"story saves come from members here");
                const auto op=in.get("op").string();return op=="begin"?begin(w,in,who,person,now):op=="chunk"?chunk(w,in,who,person,now):reply(400,"unknown group story operation");}
            if(call=="group-story")return state(w,signer,person,now);
            const auto number=[](const std::string& s)->int64_t{if(s.empty()||s.size()>18||s.find_first_not_of("0123456789")!=std::string::npos)throw std::runtime_error("number");return std::stoll(s);};
            const auto gen=number(generation),at=number(offset),n=number(count);
            // Only what the group goes on from. A split's other save is its owner's until it is chosen.
            if(s_.kept.empty()||gen!=s_.kept.front().meta.generation)return reply(409,"the group's save changed","begin");
            const auto& save=s_.kept.front();
#ifndef MUTANT_GROUPSTORY_RANGE
            if(!n||n>int64_t(storysave::ChunkBytes)||at>save.meta.size||n>save.meta.size-at)return reply(416,"story save range out of bounds");
#endif
            Reply r;r.body=save.bytes.substr(size_t(at),size_t(n));r.contentType="application/octet-stream";return r;
        }catch(const std::exception&){return reply(400,"invalid group story request");}
    }
};
}
