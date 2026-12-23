// Game-free oracle of the install core (install.h) in fake game, package and data folders: states, receipts, update,
// repair, rollback, uninstall keeping foreign and changed files, the move of the data folder from its earlier name and an
// install made under it, Steam library parsing. Every protection has a mutant in
// test_mutants.py that must make this fail ("install oracle:" on stderr, exit 1).
#include "install.h"
#include "../common/json.h"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sys/stat.h>
#include <unistd.h>
#define TEST_LABEL "install"
#include "../common/test_support.h"
namespace fs=std::filesystem;
using namespace launcher::install;
static std::string get(const fs::path& p){std::ifstream f(p,std::ios::binary);return std::string((std::istreambuf_iterator<char>(f)),{});}
static int code(const std::function<void()>& f){try{f();}catch(const Error& e){return e.code;}catch(...){return -1;}return 0;}
static std::string message(const std::function<void()>& f){try{f();}catch(const std::exception& e){return e.what();}return {};}
// Every file below a folder with its bytes: "the folder is byte-for-byte what it was".
static std::map<std::string,std::string> tree(const fs::path& d){std::map<std::string,std::string> m;std::error_code ec;
    for(fs::recursive_directory_iterator it(d,ec),end;!ec&&it!=end;it.increment(ec))m[it->path().lexically_relative(d).generic_string()+(it->is_directory()?"/":"")]=it->is_directory()?"":get(it->path());
    return m;}
static const std::string Game="ds.exe of build 13300582";
// A release package: the files coop-mod.json lists, under the paths tools/mod_manifest.py gives them.
static void package(const fs::path& p,const std::string& v,bool extra=false) {
    fs::remove_all(p);
    std::vector<std::pair<std::string,std::string>> files={{"avrt.dll","proxy COOP_REDIRECT_INSTANCE "+v},{"redirect-data/mod/mod.dll","mod "+v},
        {"openstrand.exe","launcher "+v},{"openstrand-server.exe","server "+v},{"README.txt","readme "+v}};
    if(extra)files.push_back({"extra.txt","only in "+v});
    json::Value list=json::Value::array();
    for(auto& [rel,bytes]:files) {
        testsup::write_file(p/rel,bytes);
        auto add=[&](const std::string& root,const std::string& path){json::Value e=json::Value::object();e.set("path",path);e.set("sha256",sha256File(p/rel));e.set("size",uint64_t(bytes.size()));e.set("root",root);list.push(e);};
        if(rel=="avrt.dll")add("game",rel);
        if(rel=="redirect-data/mod/mod.dll")add("data",rel);
        add("data","app/"+rel);
    }
    testsup::write_file(p/"build.tmp",Game);
    json::Value build=json::Value::object();build.set("name","Steam build 13300582");build.set("sha256",sha256File(p/"build.tmp"));fs::remove(p/"build.tmp");
    json::Value builds=json::Value::array();builds.push(build);
    // The Xbox copy's build: the hash of its code (the mod's identity) and the package Setup knows it by.
    json::Value xbox=json::Value::object();xbox.set("name","Xbox app 1.4.1961.0");xbox.set("sha256",std::string(64,'7'));xbox.set("package","KOJIMAPRODUCTIONSCo.Ltd.DSDC_1.4.1961.0");builds.push(xbox);
    json::Value game=json::Value::object();game.set("name","DEATH STRANDING DIRECTOR'S CUT");game.set("steam_appid",1850570);game.set("builds",builds);
    json::Value m=json::Value::object();m.set("schema",1);m.set("id",Id);m.set("name","OpenStrand");m.set("version",v);m.set("game",game);m.set("files",list);
    testsup::write_file(p/"coop-mod.json",m.dump());
}
static bool none(){return false;}
int main(int argc,char** argv) {
    if(argc!=2){std::cerr<<"usage: install-test <empty temporary folder>\n";return 2;}
    fs::path root=argv[1];
    {   // the pure decisions
        Receipt no,yes;yes.present=yes.valid=true;yes.installed="a";yes.pending="b";
        require_exit_msg(classify(false,"",yes,"x",true)==File::Missing,"a missing file is missing");
        require_exit_msg(classify(true,"x",no,"x",false)==File::Adoptable&&classify(true,"x",yes,"x",false)==File::Current,"the package's bytes");
        require_exit_msg(classify(true,"y",no,"x",false)==File::Foreign&&classify(true,"y",no,"x",true)==File::Ours,"no receipt: foreign unless ours");
        require_exit_msg(classify(true,"a",yes,"x",false)==File::Outdated&&classify(true,"b",yes,"x",false)==File::Outdated,"what an earlier Setup put there, or was putting there");
        require_exit_msg(classify(true,"c",yes,"x",true)==File::Modified,"a receipted file changed since is modified, even when it looks like ours");
        Receipt bad;bad.present=true;require_exit_msg(classify(true,"x",bad,"x",false)==File::Modified,"an unreadable receipt is never trusted");
        require_exit_msg(decide({File::Missing,File::Missing},false,false)==State::NotInstalled&&decide({File::Current,File::Foreign},false,false)==State::Conflict,"install, conflict");
        require_exit_msg(decide({File::Current,File::Outdated},false,false)==State::UpdateAvailable&&decide({File::Current,File::Missing},false,false)==State::NeedsRepair,"update, repair");
        require_exit_msg(decide({File::Current,File::Current},false,false)==State::UpToDate&&decide({File::Current},false,true)==State::UpdateAvailable,"up to date unless a receipt names another version");
        require_exit_msg(decide({File::Adoptable},true,false)==State::ByModManager&&decide({File::Adoptable},false,false)==State::NeedsRepair,"a mod manager's links, or a copy by hand");
        require_exit_msg(std::string(button(State::NotInstalled))=="Install"&&std::string(button(State::Conflict))=="Needs attention"&&std::string(button(State::UnsupportedBuild))=="Needs attention","the button");
    }
    auto pkg=root/"pkg",game=root/"game",data=root/"data";
    Layout l{pkg,game,data,true};
    package(pkg,"v1",true);
    {   // folders that cannot take it
        fs::create_directories(game);
        require_exit_msg(status(l).state==State::NotAGameFolder&&code([&]{install(l,none);})==Failed&&!fs::exists(data),"no ds.exe: not a game folder, nothing written");
        testsup::write_file(game/"ds.exe","another build");
        require_exit_msg(status(l).state==State::UnsupportedBuild&&code([&]{install(l,none);})==UnsupportedBuild&&!fs::exists(data)&&!fs::exists(game/"avrt.dll"),"another build: exit 3, nothing written");
        testsup::write_file(game/"ds.exe",Game);testsup::write_file(game/"other.dll","theirs");testsup::write_file(game/"Saves"/"x.sav","save");
        require_exit_msg(status(l).state==State::NotInstalled&&std::string(button(status(l).state))=="Install","a fresh game shows Install");
        require_exit_msg(code([&]{install(l,[]{return true;});})==GameRunning&&!fs::exists(game/"avrt.dll")&&!fs::exists(data),"the game running: exit 4, nothing written");
    }
    {   // Setup's own unpacked folders: this one's and the newest other stay, older ones go when nothing else is in them
        const auto d2=root/"data2",setups=d2/"setup";auto make=[&](const char* name,int age,bool more=false){const auto at=setups/name;for(auto f:{"avrt.dll","coop-mod.json","openstrand.exe","comfort/comfort.dll","redirect-data/mod/mod.dll"})testsup::write_file(at/f,name);
            if(more)testsup::write_file(at/"redirect-data"/"notes.txt","mine");
            fs::last_write_time(at,fs::file_time_type::clock::now()-std::chrono::hours(age));};
        make("v0.1",50);make("v0.2",40,true);make("v0.3",30);make("v0.4",20);make("v0.5",10);testsup::write_file(setups/"readme.txt","a file");
        const Layout here{setups/"v0.4",game,d2,true};
        require_exit_msg(pruneUnpacked(Layout{pkg,game,d2,true})==0&&fs::exists(setups/"v0.1"),"a package from elsewhere: nothing is touched");
        require_exit_msg(pruneUnpacked(here)==2&&!fs::exists(setups/"v0.1")&&!fs::exists(setups/"v0.3")&&fs::exists(setups/"v0.4"/"avrt.dll")&&fs::exists(setups/"v0.5"/"avrt.dll"),"two older ones gone, this one and the newest other stay");
        require_exit_msg(get(setups/"v0.2"/"redirect-data"/"notes.txt")=="mine"&&get(setups/"v0.2"/"avrt.dll")=="v0.2"&&get(setups/"readme.txt")=="a file","a folder with something of the player's is left whole");
        require_exit_msg(pruneUnpacked(here)==0,"again: nothing");
        const auto was=tree(setups);std::error_code e;fs::create_directory_symlink(setups/"v0.2",setups/"v0.0",e);if(!e){require_exit_msg(pruneUnpacked(here)==0&&fs::exists(setups/"v0.2"/"avrt.dll"),"a link is not followed");fs::remove(setups/"v0.0");}
        require_exit_msg(tree(setups)==was,"nothing else changed");
    }
    auto before=tree(game);
    {   // install: every file in its place with its receipt; nothing of the game changes
        auto r=install(l,none);
        require_exit_msg(r.state==State::UpToDate&&r.installedBy=="setup"&&r.installedVersion=="v1","installed and up to date");
        require_exit_msg(get(game/"avrt.dll")==get(pkg/"avrt.dll")&&get(data/"redirect-data/mod/mod.dll")==get(pkg/"redirect-data/mod/mod.dll"),"the proxy into the game, the mod into the data folder");
        for(auto f:{"openstrand.exe","openstrand-server.exe","avrt.dll","redirect-data/mod/mod.dll","README.txt","extra.txt","coop-mod.json"})
            require_exit_msg(get(data/"app"/f)==get(pkg/f)&&fs::exists(data/"app"/(std::string(f)+ReceiptSuffix)),std::string("the launcher's folder with receipts: ")+f);
        for(auto f:{game/"avrt.dll",data/"redirect-data/mod/mod.dll"}){auto rc=readReceipt(f);require_exit_msg(rc.valid&&rc.installed==sha256File(f)&&rc.pending.empty()&&rc.version=="v1","a receipt beside "+f.string());}
        auto now=tree(game);now.erase("avrt.dll");now.erase(std::string("avrt.dll")+ReceiptSuffix);require_exit_msg(now==before,"nothing of the game changed");
        require_exit_msg(install(l,[]{return true;}).state==State::UpToDate,"up to date: nothing to do, even while the game runs");
        auto j=json::parse(reportJson(status(l)));require_exit_msg(j.get("state").string()=="up-to-date"&&j.get("button").string()=="Up to date"&&j.get("files").items().size()==9,"status --json");
    }
    {   // repair: a missing file comes back
        fs::remove(data/"redirect-data/mod/mod.dll");
        require_exit_msg(status(l).state==State::NeedsRepair&&std::string(button(State::NeedsRepair))=="Repair","a missing mod needs repair");
        require_exit_msg(install(l,none).state==State::UpToDate&&get(data/"redirect-data/mod/mod.dll")=="mod v1","repaired");
    }
    {   // update: v2 replaces v1, and the file v2 no longer ships goes
        testsup::write_file(data/"redirect-data/mod/mod.json","{\"role\":\"host\"}");testsup::write_file(data/"redirect-data/local/save.bin","a co-op save");
        package(pkg,"v2");
        auto s=status(l);require_exit_msg(s.state==State::UpdateAvailable&&s.installedVersion=="v1"&&s.version=="v2","v2 over v1: Update");
        auto r=install(l,none);
        require_exit_msg(r.state==State::UpToDate&&get(game/"avrt.dll")==get(pkg/"avrt.dll")&&get(data/"app/openstrand.exe")=="launcher v2","updated");
        require_exit_msg(!fs::exists(data/"app/extra.txt")&&!fs::exists(data/"app/extra.txt.coop-receipt.json"),"a file the new version does not ship is removed");
        require_exit_msg(get(data/"redirect-data/mod/mod.json")=="{\"role\":\"host\"}"&&get(data/"redirect-data/local/save.bin")=="a co-op save","settings and saves untouched");
        require_exit_msg(!fs::exists(game/"avrt.dll.coop-old")&&!fs::exists(game/"avrt.dll.coop-stage"),"no leftovers");
    }
    {   // an update interrupted after the journal: the receipt names the bytes it was putting there, so it is not a conflict
        auto r=readReceipt(game/"avrt.dll");auto v2=get(game/"avrt.dll");
        testsup::write_file(game/"avrt.dll","proxy COOP_REDIRECT_INSTANCE v1.5");
        testsup::write_file(game/(std::string("avrt.dll")+ReceiptSuffix),"{\"schema\":1,\"id\":\"openstrand\",\"version\":\"v2\",\"installed\":\""+r.installed+"\",\"pending\":\""+sha256File(game/"avrt.dll")+"\"}");
        require_exit_msg(status(l).state==State::UpdateAvailable,"a half-finished update reads as Update, not Needs attention");
        require_exit_msg(install(l,none).state==State::UpToDate&&get(game/"avrt.dll")==v2,"and finishes");
    }
    {   // the player changed a file: Needs attention, never replaced
        auto changed=std::string("proxy COOP_REDIRECT_INSTANCE patched by the player");testsup::write_file(game/"avrt.dll",changed);
        require_exit_msg(status(l).state==State::Conflict&&code([&]{install(l,none);})==Failed&&get(game/"avrt.dll")==changed,"a changed proxy is never replaced");
        auto u=uninstall(l,none);
        require_exit_msg(get(game/"avrt.dll")==changed&&u.kept.size()==1&&fs::exists(game/(std::string("avrt.dll")+ReceiptSuffix)),"nor removed: kept with its receipt");
        require_exit_msg(!fs::exists(data/"redirect-data/mod/mod.dll")&&!fs::exists(data/"app"),"everything else of ours is gone, the launcher's folder too");
        require_exit_msg(get(data/"redirect-data/mod/mod.json")=="{\"role\":\"host\"}"&&get(data/"redirect-data/local/save.bin")=="a co-op save","the co-op data stays");
        fs::remove(game/"avrt.dll");fs::remove(game/(std::string("avrt.dll")+ReceiptSuffix));
        require_exit_msg(tree(game)==before,"the game folder is what it was");
    }
    {   // another mod's avrt.dll, any letter case: refused with a clear message, left alone by uninstall
        testsup::write_file(game/"AVRT.dll","another mod's avrt");
        auto s=status(l);require_exit_msg(s.state==State::Conflict&&std::string(button(s.state))=="Needs attention","a foreign avrt.dll needs attention");
        auto why=message([&]{install(l,none);});
        require_exit_msg(why.find("not from OpenStrand")!=std::string::npos&&why.find("cannot load another")!=std::string::npos,"the refusal says why: "+why);
        require_exit_msg(get(game/"AVRT.dll")=="another mod's avrt"&&!fs::exists(game/"avrt.dll")&&!fs::exists(data/"redirect-data/mod/mod.dll"),"nothing changed");
        auto u=uninstall(l,none);require_exit_msg(get(game/"AVRT.dll")=="another mod's avrt"&&u.foreign.size()==1&&u.kept.empty(),"uninstall keeps another program's file");
        fs::remove(game/"AVRT.dll");
    }
    {   // an older co-op proxy the launcher put there without a receipt: ours, Update replaces it
        testsup::write_file(game/"avrt.dll","proxy COOP_REDIRECT_INSTANCE from an old launcher");
        require_exit_msg(status(l).state==State::UpdateAvailable,"an old co-op proxy without a receipt is an update");
        require_exit_msg(install(l,none).state==State::UpToDate&&get(game/"avrt.dll")==get(pkg/"avrt.dll"),"replaced, with a receipt now");
        uninstall(l,none);require_exit_msg(tree(game)==before,"uninstalled");
    }
    {   // copied by hand: Repair writes the receipts only; hard-linked by a mod manager: left to the mod manager
        fs::copy_file(pkg/"avrt.dll",game/"avrt.dll");
        auto hand=l;hand.app=false;
        fs::create_directories(data/"redirect-data/mod");fs::copy_file(pkg/"redirect-data/mod/mod.dll",data/"redirect-data/mod/mod.dll");
        require_exit_msg(status(hand).state==State::NeedsRepair,"copied by hand: Repair");
        require_exit_msg(install(hand,none).state==State::UpToDate&&readReceipt(game/"avrt.dll").valid,"adopted with receipts");
        uninstall(hand,none);require_exit_msg(!fs::exists(game/"avrt.dll")&&!fs::exists(data/"redirect-data/mod/mod.dll"),"and removed again");
        fs::create_hard_link(pkg/"avrt.dll",game/"avrt.dll");fs::create_hard_link(pkg/"redirect-data/mod/mod.dll",data/"redirect-data/mod/mod.dll");
        require_exit_msg(status(hand).state==State::ByModManager,"hard links: a mod manager's");
        require_exit_msg(install(hand,none).state==State::ByModManager&&!fs::exists(game/(std::string("avrt.dll")+ReceiptSuffix)),"Setup leaves a mod manager's files alone");
        fs::remove(game/"avrt.dll");fs::remove(data/"redirect-data/mod/mod.dll");
    }
    {   // the launcher's own window: the game and the mod only, the launcher's folder is the package
        auto own=l;own.app=false;
        require_exit_msg(install(own,none).state==State::UpToDate&&!fs::exists(data/"app")&&fs::exists(game/"avrt.dll"),"the launcher installs the proxy and the mod only");
        uninstall(own,none);require_exit_msg(tree(game)==before&&!fs::exists(data/"redirect-data/mod/mod.dll"),"and removes them");
    }
    if(geteuid()!=0) {   // a failure part-way undoes everything: the game folder refuses the proxy (written last)
        chmod(game.c_str(),0555);
        auto c=code([&]{install(l,none);});
        chmod(game.c_str(),0755);
        require_exit_msg(c!=0&&!fs::exists(data/"app")&&!fs::exists(data/"redirect-data/mod/mod.dll")&&tree(game)==before,"rolled back after a failure part-way");
    }
    if(geteuid()!=0) {   // a file that cannot be deleted (in use on Windows) is kept and said, with its receipt
        install(l,none);
        chmod((data/"app").c_str(),0555);
        auto u=uninstall(l,none);
        chmod((data/"app").c_str(),0755);
        bool said=false;for(auto& k:u.kept)said|=k.find("in use")!=std::string::npos;
        require_exit_msg(said&&fs::exists(data/"app"/"openstrand.exe")&&fs::exists(data/"app"/(std::string("openstrand.exe")+ReceiptSuffix)),"a file that cannot be removed is reported, not counted as removed");
        uninstall(l,none);require_exit_msg(!fs::exists(data/"app")&&tree(game)==before,"and goes on the next uninstall");
    }
    {   // a damaged package: refused before anything is written
        testsup::write_file(pkg/"openstrand-server.exe","truncated");
        auto why=message([&]{install(l,none);});
        require_exit_msg(why.find("package is damaged")!=std::string::npos&&!fs::exists(data/"app")&&tree(game)==before,"a damaged package is refused: "+why);
        package(pkg,"v2");
    }
    {   // a linked folder is never written through
        fs::create_directories(root/"elsewhere");fs::create_directory_symlink(root/"elsewhere",data/"app");
        require_exit_msg(code([&]{install(l,none);})!=0&&fs::is_empty(root/"elsewhere"),"a linked launcher folder is refused");
        fs::remove(data/"app");
    }
    {   // a manifest path that leaves its folder
        auto m=get(pkg/"coop-mod.json");auto at=m.find("app/README.txt");testsup::write_file(pkg/"coop-mod.json",m.substr(0,at)+"app/../../README.txt"+m.substr(at+14));
        require_exit_msg(code([&]{readManifest(pkg);})==Usage,"a manifest path with .. is refused");
        package(pkg,"v2");
    }
    {   // the data folder under the project's earlier name moves to the new one, once, losing nothing
        using R=Migration::Result;
        auto local=root/"local",old=local/LegacyDataFolder,now=local/DataFolder;
        fs::create_directories(local);
        require_exit_msg(migrateData(local,none).result==R::Nothing&&!fs::exists(now),"no earlier folder: nothing happens");
        testsup::write_file(old/"launcher.ini","[launcher]\nname=Porter\n");testsup::write_file(old/"player.key","key");testsup::write_file(old/"logs"/"launcher-1.log","log");
        testsup::write_file(old/"redirect-data"/"local"/"KojimaProductions"/"DeathStrandingDC"/"1"/"profile"/"checkpoint.dat","a co-op save");
        testsup::write_file(old/"app"/"deathstranding-coop.exe","old launcher");
        auto was=tree(old);
        require_exit_msg(migrateData(local,[]{return true;}).result==R::Busy&&tree(old)==was&&!fs::exists(now),"the game or the old launcher running: nothing changed");
        require_exit_msg(migrateData(local,[]()->bool{throw std::runtime_error("no process list");}).result==R::Busy&&tree(old)==was,"a running check that fails counts as running");
        auto m=migrateData(local,none);
        require_exit_msg(m.result==R::Moved&&tree(now)==was&&!fs::exists(old),"moved whole, byte for byte");
        require_exit_msg(migrateData(local,none).result==R::Nothing&&tree(now)==was,"running it again changes nothing");
        // Setup's working folder (or a log) made the new folder first: merged entry by entry
        testsup::write_file(old/"launcher.ini","[launcher]\nname=Old\n");testsup::write_file(old/"setup"/"0.1.0"/"a.txt","old setup");testsup::write_file(old/"logs"/"launcher-0.log","older log");
        testsup::write_file(old/"redirect-data"/"roaming"/"r.txt","roaming");testsup::write_file(now/"setup"/"0.2.0"/"b.txt","new setup");
        auto newBefore=tree(now);
        m=migrateData(local,none);
        require_exit_msg(m.result==R::Partial&&get(now/"launcher.ini")=="[launcher]\nname=Porter\n"&&get(old/"launcher.ini")=="[launcher]\nname=Old\n","a file both have: the new one stays, the old one is kept where it was");
        require_exit_msg(get(now/"setup"/"0.1.0"/"a.txt")=="old setup"&&get(now/"setup"/"0.2.0"/"b.txt")=="new setup"&&get(now/"logs"/"launcher-0.log")=="older log"&&get(now/"logs"/"launcher-1.log")=="log","folders both have are merged");
        require_exit_msg(get(now/"redirect-data"/"roaming"/"r.txt")=="roaming"&&get(now/"redirect-data"/"local"/"KojimaProductions"/"DeathStrandingDC"/"1"/"profile"/"checkpoint.dat")=="a co-op save","saves merged in, none lost");
        require_exit_msg(m.kept.size()==1&&m.kept[0].rfind("launcher.ini",0)==0&&m.message.find("launcher.ini")!=std::string::npos,"what stayed is said: "+m.message);
        require_exit_msg(tree(old)==std::map<std::string,std::string>{{"launcher.ini","[launcher]\nname=Old\n"}},"the old folder keeps only what stayed, nothing else");
        auto after=tree(now);
        require_exit_msg(migrateData(local,none).result==R::Partial&&tree(now)==after&&get(old/"launcher.ini")=="[launcher]\nname=Old\n","again: nothing changed, nothing lost");
        fs::remove(old/"launcher.ini");
        require_exit_msg(migrateData(local,none).result==R::Merged&&!fs::exists(old)&&tree(now)==after,"once the player removed it, the empty old folder goes");
        (void)newBefore;
        if(geteuid()!=0) {   // an entry Windows will not move (in use): kept, said, the rest moved
            testsup::write_file(old/"locked"/"f.txt","in use");testsup::write_file(old/"free.txt","free");chmod((old/"locked").c_str(),0555);
            m=migrateData(local,none);
            chmod((old/"locked").c_str(),0755);
            bool said=false;for(auto& k:m.kept)said|=k=="locked (in use)";
            require_exit_msg(m.result==R::Partial&&said&&get(old/"locked"/"f.txt")=="in use"&&get(now/"free.txt")=="free","an entry that cannot be moved stays and is said");
            require_exit_msg(migrateData(local,none).result==R::Merged&&get(now/"locked"/"f.txt")=="in use"&&!fs::exists(old),"and moves on the next start");
        }
        // a link is never followed: neither the old folder nor the new one
        fs::remove_all(local);fs::create_directories(local);
        testsup::write_file(root/"elsewhere-data"/"launcher.ini","linked");fs::create_directory_symlink(root/"elsewhere-data",old);
        require_exit_msg(migrateData(local,none).result==R::Refused&&!fs::exists(now)&&fs::is_symlink(old)&&get(root/"elsewhere-data"/"launcher.ini")=="linked","an old folder that is a link: refused, nothing changed");
        fs::remove(old);testsup::write_file(old/"launcher.ini","real");fs::create_directories(root/"elsewhere-new");fs::create_directory_symlink(root/"elsewhere-new",now);
        require_exit_msg(migrateData(local,none).result==R::Refused&&fs::is_empty(root/"elsewhere-new")&&get(old/"launcher.ini")=="real","a new folder that is a link: refused, nothing written through it");
        fs::remove(now);fs::remove_all(local);
    }
    {   // an install made under the earlier name (receipts with the earlier id, the launcher and server under their earlier
        // names): Update replaces it and removes the earlier programs; Uninstall removes all of it
        auto g=root/"legacy-game",d=root/"legacy-data",p=root/"legacy-pkg";
        package(p,"v3");testsup::write_file(g/"ds.exe",Game);
        auto receipted=[&](const fs::path& f,const std::string& bytes){testsup::write_file(f,bytes);
            testsup::write_file(fs::path(f.string()+ReceiptSuffix),"{\"schema\":1,\"id\":\""+std::string(LegacyId)+"\",\"version\":\"0.1.1-alpha.1\",\"installed\":\""+sha256File(f)+"\",\"pending\":null}\n");};
        auto old=[&]{receipted(g/"avrt.dll","proxy COOP_REDIRECT_INSTANCE 0.1.1");receipted(d/"redirect-data/mod/mod.dll","mod 0.1.1");
            receipted(d/"app"/"deathstranding-coop.exe","launcher 0.1.1");receipted(d/"app"/"coop-world.exe","server 0.1.1");receipted(d/"app"/"coop-mod.json","{}");};
        old();
        Layout ll{p,g,d,true};
        auto s=status(ll);require_exit_msg(s.state==State::UpdateAvailable&&s.installedVersion=="0.1.1-alpha.1","an install under the earlier name reads as Update, not Needs attention");
        require_exit_msg(install(ll,none).state==State::UpToDate&&get(d/"app"/"openstrand.exe")=="launcher v3"&&get(g/"avrt.dll")==get(p/"avrt.dll"),"updated to the new names");
        require_exit_msg(!fs::exists(d/"app"/"deathstranding-coop.exe")&&!fs::exists(d/"app"/"coop-world.exe")&&!fs::exists(d/"app"/(std::string("coop-world.exe")+ReceiptSuffix)),"the launcher and server under their earlier names are gone");
        uninstall(ll,none);fs::remove_all(d);fs::remove(g/"avrt.dll");
        old();
        auto u=uninstall(ll,none);
        require_exit_msg(u.kept.empty()&&!fs::exists(g/"avrt.dll")&&!fs::exists(d/"app")&&!fs::exists(d/"redirect-data/mod/mod.dll"),"Uninstall removes an install made under the earlier name");
        fs::remove_all(g);fs::remove_all(d);fs::remove_all(p);
    }
    {   // Steam libraries
        auto lf=libraryFolders("// comment\n\"LibraryFolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"C:\\\\Program Files (x86)\\\\Steam\"\n\t\t\"apps\" { \"1850570\" \"1\" }\n\t}\n"
                               "\t\"1\"\n\t{\n\t\t\"path\"\t\t\"D:\\\\Games\\\\Steam \\\"Lib\\\"\"\n\t}\n}\n");
        require_exit_msg(lf.size()==2&&lf[0]=="C:\\Program Files (x86)\\Steam"&&lf[1]=="D:\\Games\\Steam \"Lib\"","libraryfolders.vdf: every library, escapes read");
        auto old=libraryFolders("\"LibraryFolders\"\n{\n\t\"TimeNextStatsReport\"\t\t\"1\"\n\t\"ContentStatsID\"\t\t\"-1\"\n\t\"1\"\t\t\"E:\\\\SteamLibrary\"\n\t\"2\"\t\t\"F:\\\\Steam\"\n}\n");
        require_exit_msg(old.size()==2&&old[0]=="E:\\SteamLibrary"&&old[1]=="F:\\Steam","the old libraryfolders.vdf format");
        require_exit_msg(installDir("\"AppState\"\n{\n\t\"appid\"\t\t\"1850570\"\n\t\"installdir\"\t\t\"DEATH STRANDING DIRECTORS CUT\"\n}\n")=="DEATH STRANDING DIRECTORS CUT","appmanifest installdir");
        require_exit_msg(installDir("\"AppState\" { \"installdir\" \"..\\\\..\\\\x\" }").empty(),"an installdir that leaves steamapps/common is ignored");
        auto steam=root/"Steam",lib2=root/"lib two",lib3=root/"lib3";
        testsup::write_file(steam/"steamapps"/"libraryfolders.vdf","\"libraryfolders\" { \"0\" { \"path\" \""+steam.string()+"\" } \"1\" { \"path\" \""+lib2.string()+"\" } \"2\" { \"path\" \""+lib3.string()+"\" } }");
        testsup::write_file(lib3/"steamapps"/"appmanifest_1850570.acf","\"AppState\" { \"installdir\" \"Death Stranding Custom\" }");
        testsup::write_file(lib3/"steamapps"/"common"/"Death Stranding Custom"/"ds.exe",Game);
        testsup::write_file(lib2/"steamapps"/"common"/"Other"/"ds.exe","not listed by Steam");
        auto found=findGames({steam,steam/""},{lib3/"steamapps"/"common"/"Death Stranding Custom"});
        require_exit_msg(found.size()==1&&found[0]==lib3/"steamapps"/"common"/"Death Stranding Custom","the game in the third library, by its appmanifest, once");
        require_exit_msg(findGames({steam},{}).size()==1,"found through the appmanifest alone");
        require_exit_msg(findGames({root/"no steam"},{}).empty(),"no Steam: nothing found");
        // Steam starts the copy its appmanifest names; its uninstall entry (missing for some libraries, stale after a move)
        // is asked only without one; a Steam that names no folder is not a reason to refuse.
        auto manifest=lib3/"steamapps"/"common"/"Death Stranding Custom",other=root/"W"/"SteamLibrary"/"steamapps"/"common"/"DS";
        require_exit_msg(steamStartsElsewhere(manifest,{manifest},{}).empty(),"the appmanifest's folder, no uninstall entry: Steam starts it");
        require_exit_msg(steamStartsElsewhere(manifest,{manifest},other).empty(),"the appmanifest's folder wins over a stale uninstall entry");
        require_exit_msg(steamStartsElsewhere(fs::u8path([](std::string t){for(auto& c:t)c=char(std::toupper(static_cast<unsigned char>(c)));return t;}(manifest.generic_u8string())+"/"),{manifest},{}).empty(),"letter case and a trailing slash do not matter");
        require_exit_msg(steamStartsElsewhere(other,{manifest},other)==manifest,"another folder than the appmanifest's: Steam's folder is named");
        require_exit_msg(steamStartsElsewhere(other,{},other).empty()&&steamStartsElsewhere(manifest,{},other)==other,"no appmanifest: the uninstall entry decides");
        require_exit_msg(steamStartsElsewhere(other,{},{}).empty(),"Steam names no folder: the start is tried");
    }
    {   // The Epic Games Store copy (docs/design/epic.md): its executable, its launcher's manifests and Legendary's list
        auto epic=root/"Games"/"DS Epic",both=root/"both",none=root/"none";
        testsup::write_file(epic/"DeathStranding.exe","the Epic executable");
        testsup::write_file(both/"ds.exe",Game);testsup::write_file(both/"DeathStranding.exe","the Epic executable");
        fs::create_directories(none);
        require_exit_msg(gameExe(epic).store==Store::Epic&&gameExe(epic).exe.filename()=="DeathStranding.exe","DeathStranding.exe: an Epic folder");
        require_exit_msg(gameExe(both).store==Store::Steam&&gameExe(both).exe.filename()=="ds.exe","a folder with both executables is Steam's (Steam starts ds.exe)");
        require_exit_msg(gameExe(none).store==Store::None&&gameExe(none).exe.empty(),"neither executable: no game");
        const std::string item="{\"FormatVersion\":0,\"DisplayName\":\"DEATH STRANDING DIRECTOR'S CUT\",\"InstallLocation\":\""+epic.generic_u8string()+
                               "\",\"AppName\":\"c38f51843fdf4db0b24fc907b8d78221\",\"MainGameAppName\":\"c38f51843fdf4db0b24fc907b8d78221\"}";
        require_exit_msg(epicInstallLocation(item)==epic.generic_u8string(),"an Epic manifest of this game: its install folder");
        require_exit_msg(epicInstallLocation("{\"AppName\":\"Fortnite\",\"InstallLocation\":\"C:/Fortnite\"}").empty(),"another game's manifest is ignored");
        require_exit_msg(epicInstallLocation("{\"AppName\":\"x\",\"MainGameAppName\":\"c38f51843fdf4db0b24fc907b8d78221\",\"InstallLocation\":\"C:/DLC\"}")=="C:/DLC","a manifest whose main game is this one counts");
        require_exit_msg(epicInstallLocation("not json").empty()&&epicInstallLocation("[1]").empty(),"an unreadable manifest is ignored");
        const std::string legendary="{\"c38f51843fdf4db0b24fc907b8d78221\":{\"title\":\"DEATH STRANDING DIRECTOR'S CUT\",\"install_path\":\""+epic.generic_u8string()+"\"},\"other\":{\"install_path\":\"C:/x\"}}";
        require_exit_msg(legendaryInstallPath(legendary)==epic.generic_u8string()&&legendaryInstallPath("{}").empty(),"Legendary's installed.json: this game's folder only");
        auto manifests=root/"Manifests";
        testsup::write_file(manifests/"A.item",item);testsup::write_file(manifests/"B.item","{\"AppName\":\"Other\",\"InstallLocation\":\""+both.generic_u8string()+"\"}");
        testsup::write_file(manifests/"C.item","{\"AppName\":\"c38f51843fdf4db0b24fc907b8d78221\",\"InstallLocation\":\""+none.generic_u8string()+"\"}");
        testsup::write_file(manifests/"notes.txt",item);
        testsup::write_file(root/"legendary"/"installed.json",legendary);
        auto games=findEpicGames(manifests,{root/"legendary"/"installed.json",root/"missing.json"});
        require_exit_msg(games.size()==1&&games[0]==epic,"the Epic install once: the launcher and Legendary name the same folder, a folder without the executable and other games are skipped");
        require_exit_msg(findEpicGames(root/"no manifests",{}).empty(),"no Epic launcher, no Legendary: nothing found");
        require_exit_msg(epicLaunchUri()=="com.epicgames.launcher://apps/0a9e3c5ab6684506bd624a849ca0cf39%3A202e7a517bac4c278cec2ea3cd4dec05%3Ac38f51843fdf4db0b24fc907b8d78221?action=launch&silent=true",
                         "the Epic launcher's start address names the game's namespace, item and app");
        fs::remove_all(epic);fs::remove_all(both);fs::remove_all(none);fs::remove_all(manifests);fs::remove_all(root/"legendary");
    }
    {   // The Xbox app copy (docs/design/xbox.md): ds.exe beside the package's appxmanifest.xml, found under the gaming roots
        // each drive's .GamingRoot names, started through the shell, its build known by the package (its ds.exe is encrypted).
        auto manifest=[](const std::string& name,const std::string& version){return "<?xml version=\"1.0\"?>\n<Package xmlns=\"x\">\n  <Identity Name=\""+name+
            "\" Publisher=\"CN=DCE84364-03E2-477E-AF13-373A77578E28\" Version=\""+version+"\" ProcessorArchitecture=\"x64\" />\n  <Dependencies>\n"
            "    <PackageDependency Name=\"Microsoft.VCLibs.140.00.UWPDesktop\" MinVersion=\"14.0.33728.0\" />\n  </Dependencies>\n</Package>\n";};
        require_exit_msg(xboxPackageVersion(manifest("KOJIMAPRODUCTIONSCo.Ltd.DSDC","1.4.1961.0"))=="1.4.1961.0","the package's own identity and version");
        require_exit_msg(xboxPackageVersion(manifest("Other.Game","1.4.1961.0")).empty(),"another package is not this game");
        require_exit_msg(xboxPackageVersion(manifest("KOJIMAPRODUCTIONSCo.Ltd.DSDC","1.4.x.0")).empty()&&xboxPackageVersion(manifest("KOJIMAPRODUCTIONSCo.Ltd.DSDC","1.4")).empty()
                         &&xboxPackageVersion("<IdentityX Name=\"KOJIMAPRODUCTIONSCo.Ltd.DSDC\" Version=\"1.0.0.0\"/>").empty()&&xboxPackageVersion("").empty(),"no version, or not an Identity: nothing");
        auto drive=root/"C",content=drive/"XboxGames"/"DSDC"/"Content",other=drive/"XboxGames"/"Other"/"Content",gone=drive/"XboxGames"/"Half"/"Content";
        testsup::write_file(content/"ds.exe","encrypted on disk");testsup::write_file(content/"appxmanifest.xml",manifest("KOJIMAPRODUCTIONSCo.Ltd.DSDC","1.4.1961.0"));
        testsup::write_file(other/"ds.exe","another game's ds.exe");testsup::write_file(other/"appxmanifest.xml",manifest("Other.Game","2.0.0.0"));
        testsup::write_file(gone/"appxmanifest.xml",manifest("KOJIMAPRODUCTIONSCo.Ltd.DSDC","1.4.1961.0"));
        require_exit_msg(gameExe(content).store==Store::Xbox&&gameExe(content).exe.filename()=="ds.exe"&&std::string(storeName(Store::Xbox))=="Xbox app","ds.exe beside this game's package: the Xbox copy");
        require_exit_msg(gameExe(other).store==Store::Steam&&xboxPackageOf(other).empty(),"another package's manifest beside a ds.exe does not make an Xbox copy");
        require_exit_msg(xboxPackageOf(content)=="KOJIMAPRODUCTIONSCo.Ltd.DSDC_1.4.1961.0","the package's full name and version");
        const std::string gr=std::string("RGBX\x01\0\0\0",8)+std::string("X\0b\0o\0x\0G\0a\0m\0e\0s\0\0\0",20);
        require_exit_msg(gamingRoots(gr)==std::vector<std::string>{"XboxGames"},"a drive's .GamingRoot: its gaming root");
        require_exit_msg(gamingRoots("RGBY"+gr.substr(4)).empty()&&gamingRoots(gr.substr(0,12)).empty()&&gamingRoots(std::string("RGBX\x01\0\0\0",8)+std::string(".\0.\0\0\0",6)).empty(),"another file, a cut one, a name leaving the drive: nothing");
        testsup::write_file(drive/".GamingRoot",gr);
        auto found=findXboxGames({drive,root/"D",drive});
        require_exit_msg(found.size()==1&&found[0]==content,"the Xbox install once: other packages, a folder without ds.exe and a drive without a gaming root are skipped");
        require_exit_msg(xboxLaunchUri()=="shell:AppsFolder\\KOJIMAPRODUCTIONSCo.Ltd.DSDC_98qq2hk7wynyj!SubmissionMaster","the shell starts the package's application");
        // Setup on the Xbox copy: the package version is the build; ds.exe is never read (it cannot be, outside the game).
        auto data2=root/"xdata";Layout x{pkg,content,data2,true};
        auto s=status(x);require_exit_msg(s.state==State::NotInstalled&&s.build=="Xbox app 1.4.1961.0"&&s.gameSha256.empty(),"a supported Xbox package: Install, known by its package");
        require_exit_msg(code([&]{install(x,none);})==Ok&&fs::exists(content/"avrt.dll")&&status(x).state==State::UpToDate,"installed beside the Xbox copy's ds.exe");
        uninstall(x,none);require_exit_msg(!fs::exists(content/"avrt.dll"),"and removed again");
        testsup::write_file(content/"appxmanifest.xml",manifest("KOJIMAPRODUCTIONSCo.Ltd.DSDC","1.4.2000.0"));
        require_exit_msg(status(x).state==State::UnsupportedBuild&&code([&]{install(x,none);})==UnsupportedBuild&&!fs::exists(content/"avrt.dll"),"another package version: exit 3, nothing written");
        fs::remove_all(drive);fs::remove_all(data2);
    }
    std::cout<<"PASS: install states, receipts beside every file, update, repair, interrupted update, rollback, uninstall keeps foreign and changed files and the co-op data, mod-manager and by-hand installs, the data folder and install under the earlier name, Steam libraries, the Epic copy, the Xbox copy\n";
}
