#include "codepins.h"
#include "image.h"
#include "story.h"
#include "gamelayout.h"
#include "../common/fileio.h"
#include <cstring>
#include <fstream>
#include <stdexcept>
namespace fs=std::filesystem;
// launcher/saves.cpp writes its files through this; the mod links that file without the launcher's core.
namespace launcher {
void atomicWrite(const fs::path& path,const std::string& bytes){
    fs::create_directories(path.parent_path());
    common::replaceFileOrThrow(path,bytes);   // flushed to the disk, moved over the old file in one step (also on Windows)
}
}
namespace mod::story {
namespace saves=launcher::saves;
saves::Store storeOf(mod::ImageBase base){
    const auto* map=base.map();const std::string name=map&&map->name?map->name:"";
    return name=="epic"?saves::Store::Epic:name=="xbox"?saves::Store::Xbox:saves::Store::Steam;
}
Account account(const fs::path& modFolder,saves::Store store){
    saves::Account of;of.store=store;
#ifdef MUTANT_STORY_STORE
    store=of.store=saves::Store::Steam;
#endif
    auto game=saves::gameFolder(store,modFolder.parent_path()/of.root());
    if(store!=saves::Store::Steam){
        auto names=store==saves::Store::Epic?saves::epicAccounts(game):saves::xboxFolders(game);
        if(names.empty())throw std::runtime_error("no account folder in the copy's save tree");
        if(names.size()!=1)throw std::runtime_error("more than one account folder in the copy's save tree");
        return {game/names[0],0};
    }
    auto ids=saves::accounts(game);
    if(ids.empty())throw std::runtime_error("no account folder in the copy's save tree");
    if(ids.size()!=1)throw std::runtime_error("more than one account folder in the copy's save tree");
    return {game/std::to_string(ids[0]),ids[0]};
}
std::optional<Stamp> newest(const fs::path& account){
    std::optional<Stamp> best;std::error_code ec;
    for(fs::directory_iterator it(account,ec),end;!ec&&it!=end;it.increment(ec)){
        auto name=it->path().filename().string();if(!saves::saveFolder(name))continue;
        auto file=it->path()/"checkpoint.dat";std::error_code e;
        if(fs::is_symlink(fs::symlink_status(it->path(),e))||fs::is_symlink(fs::symlink_status(file,e))||!fs::is_regular_file(file,e))continue;
        auto t=fs::last_write_time(file,e);if(e)continue;auto size=fs::file_size(file,e);if(e)continue;
        Stamp s{name,int64_t(t.time_since_epoch().count()),uint64_t(size)};
        if(!best||s.time>best->time)best=s;
    }
    return best;
}
// The game. GameModule G = *(image+0x7be6318) (null at the title screen); its save system is G+0x2a0 with the count of
// requests at +0x88; G+0x450 is the module's state byte (3 while a restore runs). The DS save manager is
// M = *(*(image+0x7c0d6b0)+8); M+0xc8 is the type of the save it is waiting to make (0xff: none).
SaveState readSaveState(const discovery::Sampler& s,mod::ImageBase base){
    SaveState out;uint64_t module=0,holder=0,manager=0;int32_t count=0;
    if(!s.read(base+game::GameModule::Slot,&module,8))return out;
    out.readable=true;if(!module)return out;
    out.inGame=true;
    if(!s.read(module+game::GameModule::SaveSystem+0x88,&count,4)||!s.read(module+0x450,&out.module,1)){out.readable=false;return out;}
    out.requests=count>0;
    if(s.read(base+0x7c0d6b0,&holder,8)&&holder&&s.read(holder+8,&manager,8)&&manager&&s.read(manager+0xc8,&out.pendingType,1))out.pending=out.pendingType!=0xff;
    return out;
}
// The game functions the native save and load requests reach, each checked by its first bytes (the Xbox app's build has
// its own: docs/design/xbox.md). The Xbox compile inlined the save manager's one-jump thunk (0x3411580) and the load
// request (0x2636990) into their callers: the pinned-only tables are not read there. The Xbox build's "load the slot"
// function 0x3290140 holds that request itself (same ESaveGameType and ESaveGameSlot checks, the existence call, the
// restore request 0x3245770 with reason Manual, the same app flags).
namespace {
const mod::codepins::Table SaveSites={
    {"story save node",0x365c560,{0x48,0x83,0xec,0x58,0x48,0x8d,0x44,0x24,0x40,0x48,0xc7,0x44,0x24,0x40,0x00,0x00},{{"xbox",{0x48,0x83,0xec,0x58,0x48,0x8d,0x44,0x24,0x40,0x48,0xc7,0x44,0x24,0x40,0x00,0x00,0x00,0x00}}}},
    {"story save common body",0x365c770,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57},{{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x81,0xec,0x20,0x01,0x00,0x00}}}},
    {"story save request",0x3411590,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x8d,0x6c,0x24},{{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x48,0x8d,0x6c,0x24,0xa0,0x48,0x81,0xec,0x60,0x01,0x00,0x00}}}}};
const mod::codepins::Table SaveSitesPinnedOnly={
    {"story save thunk",0x3411580,{0x48,0x8b,0x49,0x08,0xe9,0x07,0x00,0x00,0x00,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc},{{"xbox",{}}}}};
const mod::codepins::Table LoadSites={
    {"story load slot",0x3668f00,{0x40,0x53,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,0x23,0x81,0x8f,0x01,0x48,0x33,0xc4},{{"xbox",{0x4c,0x8b,0xdc,0x53,0x48,0x83,0xec,0x70,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4}}}},
    {"story restore request",0x362d750,{0x48,0x89,0x5c,0x24,0x20,0x88,0x54,0x24,0x10,0x55,0x57,0x41,0x54,0x41,0x55,0x41},{{"xbox",{0x44,0x88,0x4c,0x24,0x20,0x88,0x54,0x24,0x10,0x53,0x55,0x56,0x41,0x54,0x41,0x55}}}},
    {"story save exists",0x26376e0,{0x48,0x83,0xec,0x68,0x48,0x8b,0x05,0x45,0x99,0x92,0x02,0x48,0x33,0xc4,0x48,0x89},{{"xbox",{0x48,0x89,0x4c,0x24,0x08,0x48,0x83,0xec,0x58,0x80,0xfa,0xff,0x0f,0x84,-1,-1,-1,-1}}}}};
const mod::codepins::Table LoadSitesPinnedOnly={
    {"story load request",0x2636990,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x48,0x83,0xec,0x40,0x41},{{"xbox",{}}}}};
bool xboxBuild(const discovery::Sampler& s){
#ifndef MUTANT_STORY_XBOX_AS_PINNED
    return mod::codepins::buildName(s)=="xbox";
#else
    (void)s;return false;
#endif
}
std::string sitesWhy(const discovery::Sampler& s,const mod::codepins::Table& both,const mod::codepins::Table& pinnedOnly){
    if(auto why=mod::codepins::check(s,both);!why.empty())return why;
#ifndef MUTANT_STORY_PINNED_ONLY_EVERYWHERE
    if(xboxBuild(s))return {};
#endif
    return mod::codepins::check(s,pinnedOnly);
}
}
const mod::codepins::Table& saveSites(bool pinnedOnly){return pinnedOnly?SaveSitesPinnedOnly:SaveSites;}
const mod::codepins::Table& loadSites(bool pinnedOnly){return pinnedOnly?LoadSitesPinnedOnly:LoadSites;}
std::string saveSitesWhy(const discovery::Sampler& s){return sitesWhy(s,SaveSites,SaveSitesPinnedOnly);}
std::string loadSitesWhy(const discovery::Sampler& s){return sitesWhy(s,LoadSites,LoadSitesPinnedOnly);}
#ifdef _WIN32
namespace {
void pinned(discovery::Sampler& s,const std::string& why,const char* what){if(!why.empty())throw std::runtime_error(std::string(what)+": "+why);}
}
#endif
std::function<void()> nativeSave(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native save API requires Windows");
#else
    // The node DSCreateSaveGame (0x365c560) -> its common body (0x365c770) -> the DS save manager's request
    // (0x3411580 -> 0x3411590). The manager makes the save by itself once no "unsave reason" holds.
    pinned(s,saveSitesWhy(s),"save request function differs");
    const mod::ImageBase base=s.base;auto* sp=&s;
    return [base,sp]{
        uint64_t module=0,holder=0;
        if(!sp->read(base+game::GameModule::Slot,&module,8)||!module||!sp->read(base+0x7c0d6b0,&holder,8)||!holder)return;
        // (type 4 = Automatic, three flag words 0, no demo flag, no activity): the game's own autosave, next slot.
        reinterpret_cast<void(*)(uint8_t,uint16_t,uint16_t,uint16_t,uint8_t,void*)>(base+0x365c560)(4,0,0,0,0,nullptr);
    };
#endif
}
std::function<int(uint8_t,uint8_t)> nativeLoad(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native load API requires Windows");
#else
    // The save dialog's "load this slot" while a game runs (0x3668f00): checks the type and slot against their enums,
    // that the save exists (0x26376e0) and asks the application to restore it (0x2636990 -> the save system's
    // restore request 0x362d750 with reason Manual).
    pinned(s,loadSitesWhy(s),"load request function differs");
    const mod::ImageBase base=s.base;auto* sp=&s;
    return [base,sp](uint8_t type,uint8_t slot)->int{
        uint64_t module=0;
        if(!sp->read(base+game::GameModule::Slot,&module,8)||!module)return 0;                    // no game running
        if((type!=1&&type!=2&&type!=4)||slot>22)return 0;                             // a named type and a numbered slot only
        auto* app=reinterpret_cast<void*>(base+0x7be6330);
        if(!reinterpret_cast<uint8_t(*)(void*,uint8_t,uint8_t)>(base+0x26376e0)(app,type,slot))return 1;   // the game does not list that save
        reinterpret_cast<void(*)(void*,uint8_t,uint8_t)>(base+0x3668f00)(nullptr,type,slot);
        return 2;
    };
#endif
}
}
