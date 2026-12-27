#include "ownthings.h"
#include "core.h"
#include "saves.h"
#include "swallow.h"
#include <algorithm>
#include <fstream>
#include <iterator>
namespace launcher::ownthings {
namespace {
namespace gs=world::groupstory;namespace fs=std::filesystem;
using json::Value;
// One take. Waiting: owed; Settled: the server has given it; Replaced: another take came before anybody played this one, whose things went over to
// that one; Undone: the save of before is back.
enum class Is {Waiting,Settled,Replaced,Undone};
struct Entry {std::string batch,server,host,choice;int64_t at=0;std::string replaced,taken;Is is=Is::Waiting;Gear gear;};
struct Owed {std::vector<Entry> takes;std::vector<std::pair<std::string,std::string>> undo;};   // undo: server and batch the server still has to take back
const char* const Words[]={"waiting","settled","replaced","undone"};
std::string slurp(const fs::path& p,size_t most){std::ifstream f(p,std::ios::binary);if(!f)return {};std::string b((std::istreambuf_iterator<char>(f)),{});return b.size()>most?std::string():b;}
constexpr size_t OwedBytes=4u<<20;
Owed read(const Places& p){
    const auto text=slurp(p.story/OwedFile,OwedBytes);if(text.empty())return {};
    try{
        const auto v=json::parseFile(text,OwedBytes);Owed o;if(v.get("format").integer()!=1)throw std::runtime_error("not the list of what is owed");
        const auto takes=v.get("takes"),undo=v.get("undo");
        for(auto& x:takes.items()){Entry e;e.batch=x.get("batch").string();e.server=x.get("server").string();e.host=x.get("host").string();e.choice=x.get("choice").string();e.at=x.get("at").integer();
            e.replaced=x.get("replaced").string();e.taken=x.get("taken").string();e.gear.items=gs::things(x.get("items"));e.gear.apart=x.get("apart").boolean();
            const auto is=x.get("is").string();const auto w=std::find(std::begin(Words),std::end(Words),is);
            if(w==std::end(Words)||!gs::batchName(e.batch)||!gs::gearChoice(e.choice)||!world::storysave::hashText(e.taken)||!world::storysave::hashText(e.replaced))throw std::runtime_error("not a take");
            e.is=Is(w-std::begin(Words));o.takes.push_back(std::move(e));}
        for(auto& x:undo.items()){const auto batch=x.get("batch").string();if(!gs::batchName(batch))throw std::runtime_error("not a take");o.undo.push_back({x.get("server").string(),batch});}
        return o;
    }catch(const std::exception& e){logSwallow("what is owed to the player",e);return {};}}
void write(const Places& p,Owed o){
    if(o.takes.size()>EntriesMax)o.takes.erase(o.takes.begin(),o.takes.end()-std::ptrdiff_t(EntriesMax));
    auto v=Value::object(),takes=Value::array(),undo=Value::array();v.set("format",1);
    for(auto& e:o.takes){auto x=Value::object();x.set("batch",e.batch);x.set("server",e.server);x.set("host",e.host);x.set("choice",e.choice);x.set("at",e.at);x.set("replaced",e.replaced);x.set("taken",e.taken);
        x.set("is",Words[int(e.is)]);x.set("apart",e.gear.apart);x.set("items",e.gear.items);takes.push(x);}
    for(auto& u:o.undo){auto x=Value::object();x.set("server",u.first);x.set("batch",u.second);undo.push(x);}
    v.set("takes",takes);v.set("undo",undo);fs::create_directories(p.story);atomicWrite(p.story/OwedFile,v.dump());}
// The take whose save the player plays from now: the newest that was not undone.
Entry* current(Owed& o){for(auto i=o.takes.rbegin();i!=o.takes.rend();++i)if(i->is!=Is::Undone)return &*i;return nullptr;}
std::string name(int64_t now,const std::string& save,const Owed& o){
    auto n=[&](int64_t t){return "t"+std::to_string(t)+"-"+save.substr(0,12);};
    const auto used=[&](const std::string& b){return std::any_of(o.takes.begin(),o.takes.end(),[&](auto& e){return e.batch==b;})||std::any_of(o.undo.begin(),o.undo.end(),[&](auto& u){return u.second==b;});};
    while(used(n(now)))++now;
    return n(now);}
std::string newestHash(const Places& p){const auto c=saves::newest(p.account);return c?world::storysave::hash(c->bytes):std::string();}
}
Before before(const Places& p){
    Before b;const auto save=saves::newest(p.account);if(!save)return b;
    b.save=world::storysave::hash(save->bytes);
    auto owed=read(p);
    // Nobody played the save of the last take yet: his things are not in it, they are still owed (or the group has them already).
#ifndef MUTANT_OWNTHINGS_UNPLAYED
    if(const auto* e=current(owed);e&&e->taken==b.save){
        if(e->is==Is::Settled){b.settled=true;b.gear=Gear{};}else b.gear=e->gear;
        return b;}
#endif
    try{const auto text=slurp(p.mod/gs::GearFile,gs::GearBytes);if(!text.empty())if(const auto all=gs::gears(json::parseFile(text,gs::GearBytes));const auto* g=gs::find(all,b.save)){b.gear=*g;return b;}}
    catch(const std::exception& e){logSwallow("the record of the player's things",e);}
    // A save put back by Undo has its things in the take that had replaced it.
    for(auto i=owed.takes.rbegin();i!=owed.takes.rend();++i)if(i->replaced==b.save&&i->is!=Is::Settled){b.gear=i->gear;return b;}
    // The game ended before it could look at the file it had just written: the record made when that save began, by the times of the two files.
    std::error_code a,c;const auto now=p.mod/gs::GearNowFile,file=p.account/save->folder/"checkpoint.dat";
    const auto began=fs::last_write_time(now,a),wrote=fs::last_write_time(file,c);
#ifndef MUTANT_OWNTHINGS_ANY_RECORD
    if(a||c||wrote+std::chrono::seconds(1)<began||wrote>began+std::chrono::seconds(NowSeconds))return b;
#else
    if(a||c)return b;
#endif
    try{auto g=gs::gearNow(json::parseFile(slurp(now,gs::GearBytes),gs::GearBytes));if(g.of==p.playthrough)b.gear=std::move(g);}catch(const std::exception& e){logSwallow("the record of the player's things",e);}
    return b;}
bool taken(const Places& p,const Before& b,const std::string& host,const std::string& choice,int64_t now){
    if(!b.gear||!b.shared)return false;
    const auto save=newestHash(p);if(save.empty()||save==b.save)return false;
    auto o=read(p);
    if(auto* e=current(o);e&&e->taken==b.save&&e->is==Is::Waiting){
        // The server may have carried it out although its answer was lost: it takes that back before it gives the same things for this one.
        e->is=Is::Replaced;
#ifndef MUTANT_OWNTHINGS_REPLACED_TWICE
        o.undo.push_back({e->server,e->batch});
#endif
    }
    Entry e;e.batch=name(now,save,o);e.server=p.server;e.host=host;e.choice=gs::gearChoice(choice)?choice:"own";e.at=now;e.replaced=b.save;e.taken=save;e.gear=*b.gear;
    o.takes.push_back(std::move(e));write(p,std::move(o));return true;}
void undone(const Places& p,const std::string& host,int64_t now){
    auto o=read(p);auto* e=current(o);if(!e||e->host!=host)return;
#ifndef MUTANT_OWNTHINGS_UNDO_KEPT
    o.undo.push_back({e->server,e->batch});
#endif
    e->is=Is::Undone;
    // The save that is back is one nobody had played: what was owed for it is owed again, as a take the server has not heard of.
    if(auto* was=current(o);was&&was->is==Is::Replaced&&was->taken==e->replaced){was->is=Is::Waiting;was->batch=name(now,was->taken,o);}
    write(p,std::move(o));}
void settle(const Places& p){
    const auto text=slurp(p.mod/gs::OwnDoneFile,64u<<10);if(text.empty())return;
    try{
        const auto d=gs::ownDone(json::parseFile(text,64u<<10));auto o=read(p);bool changed=false;
        for(auto& e:o.takes)if(e.batch==d.batch&&e.is==Is::Waiting){e.is=Is::Settled;changed=true;}
        const auto end=std::remove_if(o.undo.begin(),o.undo.end(),[&](auto& u){return std::find(d.undo.begin(),d.undo.end(),u.second)!=d.undo.end();});
        if(end!=o.undo.end()){o.undo.erase(end,o.undo.end());changed=true;}
        if(changed)write(p,std::move(o));
    }catch(const std::exception& e){logSwallow("the game's answer about the player's things",e);}}
void handOver(const Places& p){
    settle(p);std::error_code ec;fs::remove(p.mod/gs::OwnDoneFile,ec);
    auto o=read(p);gs::Own own;own.of=p.playthrough;
#ifndef MUTANT_OWNTHINGS_OTHER_SERVER
    const auto here=[&](const std::string& server){return !p.server.empty()&&server==p.server;};
#else
    const auto here=[&](const std::string&){return true;};
#endif
    for(auto& u:o.undo)if(here(u.first)&&own.undo.size()<16)own.undo.push_back(u.second);
    // The take he plays from: until the server has given what is owed, and after that while his save is still the one that was put in place (a game
    // that ended before it saved has the other player's things in it once more).
    if(const auto* e=current(o);e&&here(e->server)&&(e->is==Is::Waiting||(e->is==Is::Settled&&newestHash(p)==e->taken))){own.batch=e->batch;own.choice=e->choice;own.taken=e->taken;own.items=e->gear.items;own.apart=e->gear.apart;}
    fs::create_directories(p.mod);atomicWrite(p.mod/gs::OwnFile,gs::document(own).dump());}
std::string words(const Before& b,const std::string& choice){
    if(!b.any())return {};
    if(!b.shared)return "This server does not share cargo, so you play with the gear of that save. Yours stays in your own save.";
    if(!b.gear)return "What you carry and what is in your lockers was not noted for your save, so you play with the gear of that save. Yours stays in your own save.";
    const auto n=b.gear->items.items().size();
    if(b.settled)return "Your own gear and your lockers stay yours.";
    if(!n)return choice=="own"?"":"You play with the gear of that save.";
    const auto many=std::to_string(n)+".";
    if(choice=="save")return "You play with the gear of that save. Things of yours that are kept for you: "+many+" F9 in the game gives them to you.";
    if(choice=="both")return "You get the gear of that save and your own besides. Things of yours that come along: "+many;
    return "Your own gear and your lockers stay yours. Things of yours that come along: "+many+" What that save has instead is put aside.";}
}
