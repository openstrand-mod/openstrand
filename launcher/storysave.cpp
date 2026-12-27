#include "../core/api.h"
#include "storysave.h"
#include "owner.h"
#include <fstream>
#include <iterator>
namespace launcher::storysave {
namespace {
namespace wire=world::storysave;
using json::Value;
#ifndef MUTANT_STORYCLIENT_RETRY
constexpr unsigned Attempts=3;
#else
constexpr unsigned Attempts=1;
#endif
bool metadata(const std::string& text,Meta& m){try{m=wire::metadata(json::parseFile(text,wire::HeaderBytes));return true;}catch(const std::exception&){return false;}}
std::string query(const strand::Target& t){return "?player="+t.account;}
bool same(const Meta& a,const Meta& b){return a.generation==b.generation&&a.size==b.size&&a.hash==b.hash&&a.coverage.dump()==b.coverage.dump();}
bool stillPresent(const strand::Target& t,const Fetch& f,const Meta& m){Description d;std::string why;if(!describe(t,f,d,why))return false;return same(d.save,m)||(d.finished&&same(*d.finished,m));}
std::string read(const std::filesystem::path& p){std::ifstream f(p,std::ios::binary);if(!f)throw std::runtime_error("checkpoint unavailable");std::string bytes;char buffer[65536];
    while(f.read(buffer,sizeof buffer)||f.gcount()){bytes.append(buffer,size_t(f.gcount()));if(bytes.size()>wire::MaxBytes)throw std::runtime_error("checkpoint too large");}
    if(!f.eof())throw std::runtime_error("checkpoint read failed");
    return bytes;}
}
bool exchange(const strand::Target& t,const Fetch& fetch,const std::string& method,const std::string& call,const std::string& body,strand::Http& h,std::string& why){
    for(unsigned i=0;i<Attempts;++i){h={};if(strand::call(t,fetch,method,strand::base(t)+std::string(api::Coop)+call,body,h)){
            if(h.status==200)return true;
            if(h.status!=429&&h.status<500){why=strand::message(h);return false;}}}
    why="The story checkpoint transfer did not complete.";return false;}
bool describe(const strand::Target& t,const Fetch& fetch,Description& out,std::string& why){
    strand::Http h;if(!exchange(t,fetch,"GET","story-save"+query(t),"",h,why))return false;
    Description d;if(!metadata(h.body,d.save)){why="Invalid story checkpoint description.";return false;}
    try{auto v=json::parseFile(h.body,wire::HeaderBytes);d.nextGeneration=v.get("next_generation").integer();d.hostShared=v.get("host_shared").boolean();if(v.has("finished"))d.finished=wire::metadata(v.get("finished"));}catch(const std::exception&){return false;}
    if(d.nextGeneration<=d.save.generation||d.nextGeneration<=0){why="Invalid story checkpoint generation.";return false;}
    out=std::move(d);return true;}
bool describe(const strand::Target& t,const Fetch& fetch,Meta& out,std::string& why){Description d;if(!describe(t,fetch,d,why))return false;out=d.save;return true;}
Download download(const strand::Target& t,const Fetch& fetch,const Meta& m,const std::filesystem::path& temp,int64_t minimum,const std::function<bool(int64_t,int64_t)>& progress){
    Download no;
    try{(void)wire::metadata(wire::document(m,m.created));}catch(const std::exception&){no.message="Invalid story checkpoint or temporary file.";return no;}
#ifndef MUTANT_STORYCLIENT_STALE
    if(!m.generation||m.generation<minimum){no.message="The story checkpoint generation is stale.";return no;}
#else
    (void)minimum;
#endif
    return ranged(t,fetch,{"story-save-range",m.generation,m.size,m.hash,[&]{return stillPresent(t,fetch,m);}},temp,progress);
}
Download ranged(const strand::Target& t,const Fetch& fetch,const Ranged& m,const std::filesystem::path& temp,const std::function<bool(int64_t,int64_t)>& progress){
    Download out;std::string bytes;auto fail=[&](const char* why){out.message=why;return out;};
    try{
        if(m.size<=0||m.size>int64_t(wire::MaxBytes)||!wire::hashText(m.hash))return fail("Invalid story checkpoint or temporary file.");
        if(!m.present())return fail("The server's story checkpoint changed.");
        std::error_code ec;auto status=std::filesystem::symlink_status(temp,ec);
        if(!ec&&std::filesystem::exists(status)){
            if(!std::filesystem::is_regular_file(status)||std::filesystem::file_size(temp)>uintmax_t(m.size))return fail("Invalid story checkpoint temporary file.");
            bytes=read(temp);}
#ifdef MUTANT_STORYCLIENT_RESUME
        bytes.clear();std::ofstream clear(temp,std::ios::binary|std::ios::trunc);clear.close();
#endif
        {std::ofstream f(temp,std::ios::binary|std::ios::app);if(!f)return fail("The story checkpoint temporary file cannot be opened.");
            while(bytes.size()<size_t(m.size)){
                const size_t n=std::min(wire::ChunkBytes,size_t(m.size)-bytes.size());bool got=false;strand::Http h;
                auto call=m.call+query(t)+"&generation="+std::to_string(m.generation)+"&offset="+std::to_string(bytes.size())+"&size="+std::to_string(n);
                for(unsigned i=0;i<Attempts&&!got;++i){h={};if(!strand::call(t,fetch,"GET",strand::base(t)+std::string(api::Coop)+call,"",h))continue;
                    if(h.status==409||h.status==403)return fail("The server's story checkpoint changed or is no longer available.");
                    got=h.status==200&&h.body.size()==n;}
                if(!got)return fail("The story checkpoint download did not complete; it can resume.");
                f.write(h.body.data(),std::streamsize(h.body.size()));f.flush();if(!f)return fail("The story checkpoint temporary file cannot be written.");bytes+=h.body;
                if(progress&&bytes.size()<size_t(m.size)&&!progress(int64_t(bytes.size()),m.size))return fail("Cancelled.");
            }}
#ifndef MUTANT_STORYCLIENT_HASH
        if(bytes.size()!=size_t(m.size)||wire::hash(bytes)!=m.hash){std::ofstream clear(temp,std::ios::binary|std::ios::trunc);return fail("The story checkpoint checksum differs.");}
#endif
#ifndef MUTANT_STORYCLIENT_CHANGED
        if(!m.present())return fail("The server's story checkpoint changed.");
#endif
#ifndef MUTANT_STORYCLIENT_CHECKPOINT
        if(!saves::inspect(bytes).checkpoint)return fail("The story save is not a checkpoint.");
#endif
        out.ok=true;out.bytes=std::move(bytes);return out;
    }catch(const std::exception&){return fail("Invalid story checkpoint or temporary file.");}
}
bool put(strand::Target t,const Fetch& fetch,const saves::Checkpoint& c,int64_t gen,Meta& out,std::string& why,const json::Value& coverage){
    try{if(c.bytes.empty()||c.bytes.size()>wire::MaxBytes||!saves::inspect(c.bytes).checkpoint){why="The story save is not a checkpoint.";return false;}}
    catch(const std::exception&){why="The story save is not a checkpoint.";return false;}
    strand::Policy p;if(!owner::connect(t,fetch,p,why))return false;
    const auto hash=wire::hash(c.bytes);Value begin=Value::object();begin.set("op","begin");begin.set("generation",gen);begin.set("size",int64_t(c.bytes.size()));begin.set("sha256",hash);begin.set("title",saves::inspect(c.bytes).title);
    if(!coverage.isNull()){if(!coverage.isObject()||coverage.dump().size()>world::storyfinish::MaxCoverage){why="Invalid completion coverage.";return false;}begin.set("coverage",coverage);}
    strand::Http h;if(!exchange(t,fetch,"POST",api::callOf(api::OwnerStorySave),begin.dump(),h,why))return false;
    for(;;){
        Value state;try{state=json::parseFile(h.body,wire::HeaderBytes);}catch(const std::exception&){why="Invalid story upload answer.";return false;}
        if(state.get("complete").boolean()){
            if(!metadata(h.body,out)||out.hash!=hash||out.size!=int64_t(c.bytes.size())){why="Invalid story upload confirmation.";return false;}return true;}
        auto at=state.get("offset").integer();if(!state.get("offset").isInt()||at<0||at>=int64_t(c.bytes.size())){why="Invalid story upload offset.";return false;}
        Value chunk=Value::object();chunk.set("op","chunk");chunk.set("generation",gen);chunk.set("sha256",hash);chunk.set("offset",at);chunk.set("bytes",wire::hex(c.bytes.substr(size_t(at),wire::ChunkBytes)));
        if(!exchange(t,fetch,"POST",api::callOf(api::OwnerStorySave),chunk.dump(),h,why))return false;
        try{auto next=json::parseFile(h.body,wire::HeaderBytes);if(!next.get("complete").boolean()&&next.get("offset").integer()<=at){why="The story upload made no progress.";return false;}}catch(const std::exception&){return false;}
    }
}
bool remove(strand::Target t,const Fetch& fetch,std::string& why){strand::Policy p;strand::Http h;return owner::connect(t,fetch,p,why)&&exchange(t,fetch,"POST",api::callOf(api::OwnerStorySave),"{\"op\":\"remove\"}",h,why);}
bool forgetFinished(strand::Target t,const Fetch& fetch,std::string& why){strand::Policy p;strand::Http h;return owner::connect(t,fetch,p,why)&&p.hostFinish&&exchange(t,fetch,"POST",api::callOf(api::OwnerStorySave),"{\"op\":\"forget_finished\"}",h,why);}
bool announceStyle(strand::Target t,const Fetch& fetch,bool shared,std::string& why){
    strand::Policy p;strand::Http h;if(!owner::connect(t,fetch,p,why))return false;
    if(p.value("story_save")!="on")return true;
#ifdef MUTANT_STORYCLIENT_STYLE
    shared=false;
#endif
    return exchange(t,fetch,"POST",api::callOf(api::OwnerStorySave),std::string("{\"op\":\"shared_story\",\"shared\":")+(shared?"true":"false")+"}",h,why);}
std::optional<saves::Checkpoint> Publisher::newestToPublish(const saves::Checkpoint& c,const std::filesystem::path& file,const Meta& server,int64_t now,bool running,bool exit){
    try{
        if(!std::filesystem::is_regular_file(std::filesystem::symlink_status(file))){observed_=false;return {};}
        auto size=std::filesystem::file_size(file);auto time=std::filesystem::last_write_time(file);if(!size||size>wire::MaxBytes){observed_=false;return {};}
        auto bytes=read(file);auto h=wire::hash(bytes);
        const bool stable=observed_&&file==previous_&&size==size_&&time==time_&&h==hash_;
        previous_=file;size_=size;time_=time;hash_=h;observed_=true;
#ifndef MUTANT_STORYCLIENT_STABLE
        if(!stable||bytes.size()!=size||bytes!=c.bytes||std::filesystem::file_size(file)!=size||std::filesystem::last_write_time(file)!=time)return {};
#else
        (void)stable;
#endif
        if(!saves::inspect(bytes).checkpoint||h==server.hash)return {};
#ifndef MUTANT_STORYCLIENT_INTERVAL
        if(running&&!exit&&attempted_&&(now<last_||now-last_<UploadInterval))return {};
#else
        (void)running;(void)exit;
#endif
        attempted_=true;last_=now;return saves::Checkpoint{c.folder,std::move(bytes),saves::inspect(c.bytes).title};
    }catch(const std::exception&){observed_=false;return {};}
}
}
