#pragma once
// A bounded, atomic sidecar beside the world file. Never interprets checkpoint contents or writes them to logs.
#include "world.h"
#include "api.h"
#include "storysave_format.h"
#include "../common/fileio.h"
#include <filesystem>
#include <fstream>
#include <optional>
namespace world::storysave {
inline Reply refusal(int status,const std::string& message){auto v=json::Value::object();v.set("message",message);return {status,v.dump()};}
// Who may read a story save here (this store's and the group's, groupstory.h): nothing when they may.
inline std::optional<Reply> readRefused(World& w,const std::string& player,const std::string& signer){
#ifndef MUTANT_STORYSAVE_IDENTITY
    if((w.policy().identity=="keys"&&signer.empty())||(!signer.empty()&&player!=signer)||(signer.empty()&&identity::accountIsKey(player)))return refusal(403,"story saves follow the player's identity policy");
#endif
    if(!accountKeyText(player))return refusal(400,"player account required");
#ifndef MUTANT_STORYSAVE_MEMBER
    // The group's key (and with identity=keys the player's signature) is the way in, also before the first game start: a player
    // needs the save to start with. Where only marked members are trusted to build, only they get it.
    if(w.policy().build!="everyone"&&!w.apiMe(player).get("member").boolean()&&player!=w.owner())return refusal(403,"story saves are for members here");
#endif
    return std::nullopt;}
class Store {
    struct Save { Meta meta;std::string bytes; };
    std::mutex lock_;std::filesystem::path path_,worldPath_;std::vector<Save> kept_;Save pending_;int64_t high_=0;bool available_=true;bool hostShared_=false;   // what the host's launcher said about the host's play style (op shared_story); not kept across a server restart: the launcher says it at every host start
    static Reply reply(int status,const std::string& message){auto v=json::Value::object();v.set("message",message);return {status,v.dump()};}
    Reply state(int64_t now,bool complete) const {auto v=kept_.empty()?document(Meta{},now):document(kept_.front().meta,now);size_t at=pending_.bytes.size();
        for(auto& s:kept_)if(!s.meta.coverage.isNull()){v.set("finished",document(s.meta,now));break;}
        if(at&&int64_t(at)==pending_.meta.size)at-=std::min(at,ChunkBytes); // retry the final chunk after a failed disk commit
        v.set("host_shared",hostShared_);v.set("complete",complete);v.set("offset",int64_t(complete?0:at));v.set("next_generation",high_+1);return {200,v.dump()};}
    bool persist(const std::vector<Save>& saves,int64_t high){
#ifdef MUTANT_STORYSAVE_PERSIST
        (void)saves;(void)high;return true;
#endif
        if(path_.empty())return true;
        auto doc=json::Value::object(),list=json::Value::array();doc.set("format",1);doc.set("high",high);
        size_t bytes=0;for(auto& s:saves){list.push(document(s.meta,s.meta.created));bytes+=s.bytes.size();}doc.set("saves",list);
        auto head=doc.dump()+"\n";std::error_code ec;uintmax_t used=0;
        for(auto& p:{worldPath_,path_})if(!p.empty()&&std::filesystem::exists(p,ec)){auto n=std::filesystem::file_size(p,ec);if(ec)return false;used+=n;}
#ifndef MUTANT_STORYSAVE_DISK
        if(!saves.empty()&&used+head.size()+bytes>MaxWorldFileBytes)return false;
#endif
        // One file, written whole or not at all (common/fileio.h); the old one stays when anything fails.
        std::vector<std::string_view> parts{head};for(auto& s:saves)parts.push_back(s.bytes);
        std::string why;return common::replaceFileParts(path_,parts,why);
    }
public:
    // An empty path is the in-memory test store. A corrupt sidecar fails closed; never silently replaces it.
    void open(const std::filesystem::path& worldPath){std::lock_guard<std::mutex> g(lock_);available_=false;worldPath_=worldPath;path_=worldPath;path_+=".story-save";kept_.clear();pending_={};high_=0;
        std::error_code ec;if(!std::filesystem::exists(path_,ec)){if(ec)throw std::runtime_error("story save storage unavailable");available_=true;return;}
        if(std::filesystem::file_size(path_,ec)>3*MaxBytes+3*HeaderBytes||ec)throw std::runtime_error("invalid story save store");
        std::ifstream f(path_,std::ios::binary);std::string head;char c;
        while(f.get(c)&&c!='\n'){head+=c;if(head.size()>3*HeaderBytes)throw std::runtime_error("invalid story save store");}
        auto doc=json::parseFile(head,3*HeaderBytes);high_=doc.get("high").integer();
        if(doc.get("format").integer()!=1||high_<0||high_==INT64_MAX||!doc.get("saves").isArray()||doc.get("saves").items().size()>3)throw std::runtime_error("invalid story save store");
        int64_t before=high_+1;for(auto& v:doc.get("saves").items()){Save s;s.meta=metadata(v);if(!s.meta.generation||s.meta.generation>=before)throw std::runtime_error("invalid story save store");before=s.meta.generation;s.bytes.resize(size_t(s.meta.size));f.read(s.bytes.data(),std::streamsize(s.bytes.size()));
            if(!f||hash(s.bytes)!=s.meta.hash)throw std::runtime_error("invalid story save store");
            kept_.push_back(std::move(s));}
        if(f.get(c))throw std::runtime_error("invalid story save store");
        available_=true;
    }
    Reply api(World& w,const std::string& method,const std::string& call,const std::string& player,const std::string& body,const std::string& signer,int64_t now,
              const std::string& generation={},const std::string& offset={},const std::string& count={}){
        const bool owner=call=="owner/story-save";
        if((owner&&method!="POST")||(!owner&&method!="GET"))return reply(404,"not found");
        if(owner){if(signer.empty())return reply(401,"the owner's call must be signed");
#ifndef MUTANT_STORYSAVE_OWNER
            if(w.owner().empty()||signer!=w.owner())return reply(403,"only the owner's key publishes story saves");
#endif
        }else{
            if(auto no=readRefused(w,player,signer))return *no;
        }
#ifndef MUTANT_STORYSAVE_BANNED
        if(w.banned(owner?signer:player))return reply(403,"this player is banned");
#endif
        std::lock_guard<std::mutex> g(lock_);
        if(!available_)return reply(503,"story checkpoint storage unavailable");
        try{
            json::Value in;if(owner){if(body.size()>2*ChunkBytes+1024)return reply(413,"story save request too large");in=json::parseFile(body,2*ChunkBytes+1024);if(!in.isObject())return reply(400,"story save request must be an object");}
            if(owner&&in.get("op").string()=="remove"){
                if(!persist({},high_))return reply(507,"story save storage unavailable");
                kept_.clear();pending_={};return state(now,true);}
            if(owner&&in.get("op").string()=="forget_finished"){
                auto next=kept_;
#ifndef MUTANT_HOSTFINISH_FORGET
                for(auto& s:next)s.meta.coverage={};
#endif
                if(!persist(next,high_))return reply(507,"story save storage unavailable");
                kept_=std::move(next);pending_={};return state(now,true);}
#ifndef MUTANT_STORYSAVE_POLICY
            if(w.policy().storySave!="on")return reply(403,"story saves are switched off");
#endif
            if(owner&&in.get("op").string()=="shared_story"){
                // The host's launcher says whether the host plays the group's one shared story (true) or each player their own (false), so a
                // first-time joiner can join the group's playthrough before the host has any save here (a New Game together).
                if(in.get("shared").kind()!=json::Value::Bool)return reply(400,"shared must be true or false");
#ifndef MUTANT_STORYSAVE_HOSTSTYLE
                hostShared_=in.get("shared").boolean();
#endif
                return state(now,true);}
            if(!owner){
                if(call=="story-save")return state(now,true);
                auto number=[](const std::string& s)->int64_t{if(s.empty()||s.size()>19||s.find_first_not_of("0123456789")!=std::string::npos)throw std::runtime_error("number");return std::stoll(s);};
                auto gen=number(generation),at=number(offset),n=number(count);
                if(kept_.empty())return reply(409,"story save changed");
#ifndef MUTANT_STORYSAVE_GENERATION
                const Save* selected=nullptr;for(auto& s:kept_)if(gen==s.meta.generation&&(&s==&kept_.front()||!s.meta.coverage.isNull())){selected=&s;break;}
                if(!selected)return reply(409,"story save changed");
#else
                (void)gen;const Save* selected=&kept_.front();
#endif
#ifndef MUTANT_STORYSAVE_RANGE
                if(!n||n>int64_t(ChunkBytes)||at>selected->meta.size||n>selected->meta.size-at)return reply(416,"story save range out of bounds");
#endif
                Reply r;r.body=selected->bytes.substr(size_t(at),size_t(n));r.contentType="application/octet-stream";return r;}
            auto op=in.get("op").string();auto gen=in.get("generation").integer();
            if(!in.get("generation").isInt()||gen<=0||gen==INT64_MAX)return reply(400,"positive story save generation required");
            if(op=="begin"){
                Meta m;m.generation=gen;m.size=in.get("size").integer();m.hash=in.get("sha256").string();m.title=title(in.get("title").string());m.created=now;
                if(in.has("coverage")){
#ifndef MUTANT_HOSTFINISH_COVERAGE_BOUND
                    if(!in.get("coverage").isObject()||in.get("coverage").dump().size()>storyfinish::MaxCoverage)return reply(400,"bounded completion coverage required");
#endif
                    m.coverage=in.get("coverage");}
#ifdef MUTANT_STORYSAVE_TITLE
                m.title=in.get("title").string();
#endif
                if(!in.get("size").isInt()||m.size<=0||!hashText(m.hash)||!in.get("title").isString())return reply(400,"story save size, hash and title required");
#ifndef MUTANT_STORYSAVE_SIZE
                if(m.size>int64_t(MaxBytes))return reply(413,"story save exceeds 16 MiB");
#endif
#ifndef MUTANT_STORYSAVE_STALE
                if(gen<high_||(gen==high_&&(kept_.empty()||m.hash!=kept_.front().meta.hash))||gen<pending_.meta.generation)return reply(409,"stale story save generation");
#endif
                if(!kept_.empty()&&m.hash==kept_.front().meta.hash&&m.coverage.dump()==kept_.front().meta.coverage.dump()){if(m.size!=kept_.front().meta.size)return reply(400,"story save size differs");return state(now,true);}
                if(pending_.meta.generation==gen){if(pending_.meta.hash!=m.hash||pending_.meta.size!=m.size||pending_.meta.coverage.dump()!=m.coverage.dump())return reply(409,"generation already uploading");return state(now,false);}
                pending_={m,{}};
#ifdef MUTANT_STORYSAVE_ATOMIC
                kept_.clear();
#endif
                return state(now,false);}
            if(op!="chunk")return reply(400,"unknown story save operation");
            auto h=in.get("sha256").string();if(!kept_.empty()&&gen==kept_.front().meta.generation&&h==kept_.front().meta.hash)return state(now,true);
            if(gen!=pending_.meta.generation||h!=pending_.meta.hash)return reply(409,"story save upload changed");
            auto at=in.get("offset").integer();std::string bytes;if(!in.get("offset").isInt()||at<0||!in.get("bytes").isString()||!unhex(in.get("bytes").string(),bytes)||bytes.empty())return reply(400,"bounded story save chunk required");
            if(at<int64_t(pending_.bytes.size())){if(at+int64_t(bytes.size())>int64_t(pending_.bytes.size())||pending_.bytes.compare(size_t(at),bytes.size(),bytes)!=0)return reply(409,"story save chunk differs");}
            else {if(at!=int64_t(pending_.bytes.size())||int64_t(bytes.size())>pending_.meta.size-at)return reply(409,"story save chunk offset differs");pending_.bytes+=bytes;}
            if(int64_t(pending_.bytes.size())!=pending_.meta.size)return state(now,false);
#ifndef MUTANT_STORYSAVE_HASH
            if(hash(pending_.bytes)!=pending_.meta.hash){pending_={};return reply(400,"story save checksum differs");}
#endif
            auto next=kept_;next.insert(next.begin(),pending_);
#ifndef MUTANT_STORYSAVE_KEEP
            if(next.size()>3){
#ifndef MUTANT_HOSTFINISH_COVERED_KEEP
                auto finished=std::find_if(next.begin(),next.end(),[](const auto& s){return !s.meta.coverage.isNull();});
                if(finished>=next.begin()+3&&finished!=next.end())next[2]=*finished;
#endif
                next.resize(3);}
#endif
            if(!persist(next,gen))return reply(507,"story save storage unavailable");
            kept_=std::move(next);high_=gen;pending_={};return state(now,true);
        }catch(const std::exception&){return reply(400,"invalid story save request");}
    }
};
}
