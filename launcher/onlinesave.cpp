// The save for Play online (onlinesave.h).
#include "onlinesave.h"
#include "../dist/sha256.h"
#include <fstream>
#include <iterator>
namespace launcher::onlinesave {
namespace pt=playthroughs;namespace fs=std::filesystem;
const File TheFile{"openstrand-online-save-1.dat","v0.11.0","aaed2bb5e7c47b8b5312f417b21f8440d31bd89c65ec84daaed6fc08adc5b1f7",1602634};
size_t wayOf(const std::string& key){for(size_t i=0;i<std::size(Ways);++i)if(key==Ways[i].key)return i;return 0;}
const char* text(Pick p){return p==Pick::Ready?"ready":"own";}
Pick pick(const std::string& kept,bool hasStory){
    if(kept=="ready")return Pick::Ready;
    if(kept=="own")return Pick::Own;
#ifdef MUTANT_ONLINESAVE_FIRST
    hasStory=false;
#endif
    return hasStory?Pick::Own:Pick::Ready;}
bool isReady(const pt::Store& s){return s.field(s.active(),Field)=="1";}
Plan ready(const pt::Store& s){
    if(isReady(s))return {};
#ifndef MUTANT_ONLINESAVE_AGAIN
    for(auto& p:s.list())if(s.field(p.id,Field)=="1")return {Plan::Switch,p.id};
#endif
    return {Plan::Make,{}};}
Plan back(const pt::Store& s){
    const auto before=s.field(s.active(),Before);
#ifndef MUTANT_ONLINESAVE_CHOSEN
    if(!isReady(s)||before.empty())return {};   // his own choice in the Playthroughs window stays
#else
    if(!isReady(s))return {};
#endif
    if(s.get(before)&&s.field(before,Field)!="1")return {Plan::Switch,before};
    std::string id;int64_t newest=-1;
    for(auto& p:s.list())if(s.field(p.id,Field)!="1"&&p.lastPlayed>newest){newest=p.lastPlayed;id=p.id;}
    return id.empty()?Plan{Plan::Make,{}}:Plan{Plan::Switch,id};}
void borrow(pt::Store& s,const std::string& id){
    // Kept before the switch: a launcher that ends in the middle of it, or an index that can no longer be written, leaves the way back known.
#ifndef MUTANT_ONLINESAVE_FORGETS
    s.setField(id,Before,s.active());
#endif
    try{s.activate(id);}
    catch(...){try{if(s.active()!=id)s.setField(id,Before,"");}catch(const std::exception&){}throw;}   // the first reason is the one to tell
    }
bool lacks(const pt::Store& s,const std::string& id,const saves::Account& account){return !saves::newest(s.setFolder(id)/account.folder());}
void make(pt::Store& s,const saves::Account& account,const std::string& file){
    const auto id=s.create("Online: everything unlocked",pt::Kind::Own);
    try{s.takeHostSave(id,account,file);s.setField(id,Field,"1");borrow(s,id);}
    catch(...){
#ifndef MUTANT_ONLINESAVE_LEFT
        if(s.active()!=id)try{s.remove(id);}catch(const std::exception&){}   // the first reason is the one to tell
#endif
        throw;}}
bool giveBack(pt::Store& s){
    const auto p=back(s);if(p.what==Plan::Stay)return false;
    const auto was=s.active();auto to=p.id;if(p.what==Plan::Make)to=s.create("My co-op story",pt::Kind::Own);
    s.activate(to);s.setField(was,Before,"");return true;}
Got get(const std::vector<fs::path>& folders,const update::Fetch& fetch,const File& f){
    auto right=[&](const std::string& b){
#ifdef MUTANT_ONLINESAVE_ANY_FILE
        return !b.empty();
#else
        return b.size()==f.size&&update::hashMatches(b,f.sha256);
#endif
        };
    Got g;
    for(auto& folder:folders){std::ifstream in(folder/f.name,std::ios::binary);if(!in)continue;std::string b((std::istreambuf_iterator<char>(in)),{});if(right(b)){g.bytes=std::move(b);return g;}}
    int status=0;std::string b;g.asked=true;
    if(!fetch(update::assetUrl(f.tag,f.name),size_t(f.size),status,b)){g.why="The ready-made save could not be downloaded: no connection to github.com. Try again, or choose your own save.";return g;}
    if(status!=200){g.why="The ready-made save could not be downloaded (github.com answered "+std::to_string(status)+"). Try again later, or choose your own save.";return g;}
    if(!right(b)){g.why="The ready-made save arrived damaged and was not used. Try again.";return g;}
    g.bytes=std::move(b);return g;}
}
