// The spawn registry and the catcher bosses' Director across real reloads of the feature module (spawnfront.h,
// bossfront.h, modfeat.cpp; docs/design/hot-reload.md steps 5 and 6): a resident host (the real Host and loader, its own Registry with fake spawners, the Front) places groups,
// lends the registry to the module, reloads it 20 times between two builds while the groups live, a patch of "game
// code" jumps into the module and the groups are stepped, placed and despawned through the module; then a module that
// refuses to attach (the resident takes the registry back) and an unload. The groups' keys, members and states never
// change by a reload, and no spawned actor is placed again or released by one.
// Usage: hotload-spawn-test WORK_FOLDER BUILD_FOLDER EXT   (EXT .so or .dll; modfeat-test-{a,b,noattach}EXT are copied in)
#include "hotload_host.h"
#include "hotload_name.h"
#include "bossfront.h"
#include "bossplace.h"
#include "spawnfront.h"
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <set>
#include <string>
#include <vector>
namespace fs=std::filesystem;
using namespace mod::hotload;
namespace sr=mod::spawnreg;
static int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"hotload spawn oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
namespace {
alignas(64) uint8_t code[256];
uint8_t pristine[256];
std::vector<std::string> lines;uint64_t clockMs=100000;
bool has(const std::string& s,size_t from=0){for(size_t i=from;i<lines.size();++i)if(lines[i].find(s)!=std::string::npos)return true;return false;}
std::string hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"%llx",static_cast<unsigned long long>(v));return b;}
size_t staged(const fs::path& folder){size_t n=0;for(const auto& e:fs::directory_iterator(folder))if(anyStaged(e.path().filename().string()))++n;return n;}
// The game the resident's spawners act on: actors made, released; every call kept.
struct Game {
    std::vector<std::string> calls;std::set<uint64_t> actors;std::map<std::string,int> streaming;uint64_t next=500;
    size_t count(const std::string& c)const{size_t n=0;for(const auto& x:calls)if(x.rfind(c,0)==0)++n;return n;}
    sr::Backend make(sr::Family f){sr::Backend b;b.pooled=f==sr::Family::Human;
        b.load=[this](const std::string& k,uint32_t n,std::string&){calls.push_back("load "+k+" "+std::to_string(n));streaming[k]=2;return sr::Result::Ok;};
        b.loaded=[this](const std::string& k,std::string& why){auto it=streaming.find(k);if(it==streaming.end())return sr::Result::Refused;
            if(it->second>0){--it->second;why="streaming";return sr::Result::Waiting;}return sr::Result::Ok;};
        b.unload=[this](const std::string& k,std::string&){calls.push_back("unload "+k);streaming.erase(k);return sr::Result::Ok;};
        b.place=[this](const sr::Group& g,std::vector<uint64_t>& m,std::string&){calls.push_back("place "+std::to_string(g.key));
            for(uint32_t i=0;i<g.p.count;++i){m.push_back(next);actors.insert(next++);}return sr::Result::Ok;};
        b.alive=[this](const sr::Group& g){uint32_t n=0;for(auto a:g.members)n+=actors.count(a)?1:0;return n;};
        b.release=[this](const sr::Group& g,std::string&){calls.push_back("release "+std::to_string(g.key));for(auto a:g.members)actors.erase(a);return sr::Result::Ok;};
        return b;}
};
// The Director's executor: arena loads, keyed fights with their entities, ends; every call kept.
struct Arena {
    std::vector<std::string> calls;std::set<uint32_t> fights;std::array<bool,mod::bossapi::Kinds> ready{};
    size_t count(const std::string& c)const{size_t n=0;for(const auto& x:calls)if(x.rfind(c,0)==0)++n;return n;}
    mod::bossapi::Exec exec(){namespace ba=mod::bossapi;ba::Exec x;
        x.load=[this](ba::Kind k,uint32_t,std::string&){calls.push_back(std::string("load ")+ba::name(k));ready[size_t(k)]=true;return ba::Result::Ok;};
        x.loaded=[this](ba::Kind k,std::string&){return ready[size_t(k)]?ba::Result::Ok:ba::Result::Refused;};
        x.unload=[this](ba::Kind k,std::string&){calls.push_back(std::string("unload ")+ba::name(k));ready[size_t(k)]=false;return ba::Result::Ok;};
        x.spawn=[this](uint32_t key,ba::Kind,const ba::Vec3&,ba::Behaviour,std::string&){calls.push_back("spawn "+std::to_string(key));fights.insert(key);return ba::Result::Ok;};
        x.entity=[this](uint32_t key)->uint64_t{return fights.count(key)?0x7000+key:0;};
        x.fighting=[this](uint32_t key){return fights.count(key)>0;};
        x.end=[this](uint32_t key,std::string&){calls.push_back("end "+std::to_string(key));fights.erase(key);return ba::Result::Ok;};
        x.log=[](const std::string& l){lines.push_back(l);std::fputs(l.c_str(),stdout);};
        return x;}
};
sr::Placement at(const std::string& kind,uint32_t n,const std::string& owner="lab"){sr::Placement p;p.kind=kind;p.count=n;p.at={10,20,30};p.owner=owner;return p;}
}
int main(int argc,char** argv){
    if(argc!=4){std::fprintf(stderr,"usage: hotload-spawn-test WORK BUILD EXT\n");return 2;}
    const fs::path work=argv[1],build=argv[2];const std::string ext=argv[3];
    std::error_code e;fs::remove_all(work,e);fs::create_directories(work);
    for(const char* n:{"a","b","noattach"})fs::copy_file(build/("modfeat-test-"+std::string(n)+ext),work/("modfeat-test-"+std::string(n)+ext));
    for(size_t i=0;i<sizeof code;++i)code[i]=uint8_t(0x90-i%32);
    std::memcpy(pristine,code,sizeof code);
    const uint64_t lo=reinterpret_cast<uint64_t>(code),hi=lo+sizeof code;
    // The resident: its registry with the families' spawners, the front door.
    sr::Registry local;Game game;
    for(auto f:{sr::Family::Boss,sr::Family::Human,sr::Family::Mule,sr::Family::Bt})local.backend(f,game.make(f));
    local.lingerMs=0;local.note=[](const std::string& l){lines.push_back(l);std::fputs(l.c_str(),stdout);};
    mod::spawnfront::Front front(local);front.note=local.note;
    // The Director and its front door; the registry's boss family on it (bossplace.h), as mod.cpp does.
    mod::bossapi::Director director;director.lingerMs=0;Arena arena;mod::bossfront::Front bossFront(director);bossFront.note=local.note;
    {mod::bossplace::Director d;
     d.place=[&](const mod::bossapi::Placement& p,std::string& why){return bossFront.place(p,why);};
     d.present=[&](uint32_t k){return director.present(k);};d.coming=[&](uint32_t k){return director.coming(k);};
     d.release=[&](uint32_t k,std::string& why){return bossFront.release(k,why);};d.refusedWhy=[&](uint32_t k){return director.refusedWhy(k);};
     local.backend(sr::Family::Boss,mod::bossplace::backend(d));}
    front.companion=[&](const std::string& st){bossFront.restored(st);};
    Host* hostPtr=nullptr;
    Services s;
    s.log=[](const std::string& l){lines.push_back(l);std::fputs(l.c_str(),stdout);};
    s.post=[](const std::string&,const std::string&){return false;};
    s.read=[lo,hi](uint64_t a,void* out,size_t n){if(a<lo||a+n>hi)return false;std::memcpy(out,reinterpret_cast<void*>(a),n);return true;};
    s.now=[]{return clockMs;};
    s.world=[](modfeat_world& w){w.lab=1;w.thread=1;w.settled=0;return true;};   // not settled: unitcensus refuses
    s.spawnerHas=[&local](uint32_t f){return mod::spawnfront::spawnerHas(local,f);};
    s.spawner=[&local](uint32_t f,uint32_t op,const std::string& in,std::string& out){return mod::spawnfront::serveSpawner(local,f,op,in,out);};
    s.weaponSlots=[]{return int64_t(INT64_MIN);};
    s.slotsText=[](std::string& t){t="weapon slots: test";return true;};
    local.slotsText=[]{return std::string("weapon slots: test");};
    s.boss=[&](uint32_t op,const std::string& in,std::string& out){return mod::bossfront::serveExec(bossFront.exec(),op,in,out);};
    s.beforeChange=[&]{
        bossFront.beforeChange([&](const std::string& st){Entry x;x.kind=mod::bossfront::Kind;x.schema=mod::bossfront::Schema;x.data=st;std::string why;return hostPtr->park(x,why);});
        front.beforeChange([&](const std::string& st){Entry x;x.kind=sr::wire::Kind;x.schema=sr::wire::Schema;x.data=st;std::string why;return hostPtr->park(x,why);});};
    s.afterChange=[&]{
        {std::optional<std::string> left;for(auto& x:hostPtr->claim(mod::bossfront::Kind,mod::bossfront::Schema))left=x.data;
         const auto l=bossFront.afterChange(left,hostPtr->running(),[&](const std::string& svc,const std::string& in,std::string& out){return hostPtr->call(svc,in,out);});
         if(!l.empty()){lines.push_back(l);std::fputs(l.c_str(),stdout);}}
        std::optional<std::string> left;for(auto& x:hostPtr->claim(sr::wire::Kind,sr::wire::Schema))left=x.data;
        const auto l=front.afterChange(left,hostPtr->running(),[&](const std::string& svc,const std::string& in,std::string& out){return hostPtr->call(svc,in,out);});
        if(!l.empty()){lines.push_back(l);std::fputs(l.c_str(),stdout);}};
    auto loader=nativeLoader();auto memory=processMemory(s.read);
    Host host(*loader,*memory,s,work,"4343-0123456789abcdef");hostPtr=&host;
    const std::string a="modfeat-test-a"+ext,b="modfeat-test-b"+ext;
    sr::Look look{true,0x1000,0x2000};
    const mod::bossapi::Look blook{true,0x1000,0x2000};
    auto steps=[&](int n){for(int i=0;i<n;++i){front.step(look,clockMs);bossFront.step(blook,arena.exec(),clockMs);clockMs+=100;}};
    auto alive=[&](uint32_t key){auto it=local.groups().find(key);return it!=local.groups().end()&&it->second.state==sr::State::Alive;};
    std::string why;

    // The resident places before any module: it runs the registry itself.
    const uint32_t titans=front.place(at("titan",2),why),soldiers=front.place(at("soldier",3,"tag:5"),why);
    CHECK(titans&&soldiers);steps(80);CHECK(alive(titans));CHECK(alive(soldiers));CHECK(!front.lent());
    const auto members=local.groups().at(titans).members;const size_t madeBefore=game.count("place ");CHECK(madeBefore==1);   // the soldiers; the titans on the Director
    CHECK(arena.count("spawn ")==2);for(auto m:members)CHECK(director.present(uint32_t(m)));
    // The first load takes the registry.
    size_t mark=lines.size();CHECK(host.command("reload "+a));CHECK(has("FEAT loaded generation 1",mark));
    CHECK(front.lent());CHECK(has("the spawn registry with 2 group(s)",mark));
    CHECK(bossFront.lent());CHECK(has("the boss Director with 2 boss(es)",mark));CHECK(has("SPAWNREG lent to the feature module (2 live group(s))",mark));
    std::vector<uint32_t> placed{titans,soldiers};
    for(int i=0;i<20;++i){
        const bool toB=i%2==0;
        CHECK(host.command("feat hook "+hex(lo+32)));CHECK(std::memcmp(code,pristine,sizeof code)!=0);
        if(i%5==1){const uint32_t k=front.place(at(i%2?"mule":"soldier_ww2",2),why);CHECK(k);placed.push_back(k);}   // placed through the module
        steps(12);
        const auto before=local.save();const size_t calls=game.calls.size();const auto bossesBefore=director.save();const size_t arenaCalls=arena.calls.size();
        mark=lines.size();CHECK(host.command("reload "+(toB?b:a)));
        CHECK(has("FEAT reloaded generation "+std::to_string(i+2),mark));
        CHECK(std::memcmp(code,pristine,sizeof code)==0);          // the module's patch put back before its image went
        CHECK(staged(work)==1);
        CHECK(front.lent());CHECK(host.handOver().size()==0||!host.handOver().has(sr::wire::Kind));   // claimed by the new one
        CHECK(local.save()==before);                               // nothing of the registry changed by the reload
        CHECK(game.calls.size()==calls);                           // and no spawner was called by it (nothing placed again, nothing released)
        CHECK(director.save()==bossesBefore);CHECK(arena.calls.size()==arenaCalls);CHECK(bossFront.lent());   // nor the Director, nor its executor
        CHECK(has("labfeat detached",mark)&&has("the spawn registry with "+std::to_string(local.groups().size())+" group(s)",mark));
        for(auto k:placed)CHECK(local.groups().count(k));
        mark=lines.size();CHECK(host.command("feat ver"));CHECK(has(std::string("ver build ")+(toB?"B":"A"),mark));}
    steps(40);
    for(auto k:placed)CHECK(alive(k));
    CHECK(local.groups().at(titans).members==members);CHECK(game.count("place ")==placed.size()-1);CHECK(game.count("release ")==0);
    CHECK(arena.count("spawn ")==2);for(auto m:members)CHECK(director.present(uint32_t(m)));   // the titans fight on, never asked again
    // The census and a despawn through the module.
    {const auto c=front.census();CHECK(c.find("SPAWNREG "+std::to_string(titans)+" titan x2 alive 2/2 alive")!=std::string::npos);CHECK(c.find("weapon slots: test")!=std::string::npos);}
    CHECK(front.release(titans,why));steps(4);CHECK(local.groups().at(titans).state==sr::State::Gone);
    for(auto m:members){CHECK(arena.count("end "+std::to_string(m))==1);CHECK(!arena.fights.count(uint32_t(m)));}   // ended once each, by the module's Director
    for(auto m:members)CHECK(director.bosses().at(uint32_t(m)).state==mod::bossapi::State::Gone);   // and the resident's copy says so
    // A spawn line is parsed by the module (its trap options): the same command as the resident's parser makes.
    {const auto c=front.parse("spawn soldier 2 1 2 3 hold life=200 tag 9 S","S");CHECK(c&&c->placement.options.get("life")=="200"&&c->tag==9u);}
    // unitcensus is the module's while it is loaded (the world is not settled here: refused, by the module).
    mark=lines.size();CHECK(host.command("unitcensus"));CHECK(has("UNITCENSUS refused",mark));
    // A module that refuses to attach: the resident takes the registry back and runs it; nothing lost.
    const auto keep=local.save();
    mark=lines.size();CHECK(host.command("reload modfeat-test-noattach"+ext));CHECK(has("attach-failed",mark));
    CHECK(!front.lent());CHECK(local.save()==keep);CHECK(has("SPAWNREG the resident runs the spawn registry again",mark));
    CHECK(!bossFront.lent());CHECK(has("BOSSAPI the resident runs the Director again",mark));
    CHECK(!host.handOver().has(sr::wire::Kind));
    CHECK(front.release(soldiers,why));steps(2);CHECK(game.count("release "+std::to_string(soldiers))==1);   // despawn by the resident
    // Lent again, then featunload: back with the resident.
    mark=lines.size();CHECK(host.command("reload "+b));CHECK(front.lent());
    const uint32_t late=front.place(at("gazer",1),why);steps(60);CHECK(alive(late));
    mark=lines.size();CHECK(host.command("featunload"));CHECK(has("FEAT unloaded",mark));CHECK(!front.lent());CHECK(alive(late));
    CHECK(std::memcmp(code,pristine,sizeof code)==0);CHECK(staged(work)==0);
    CHECK(front.releaseAll()>=1);steps(3);
    for(const auto& [k,g]:local.groups())CHECK(g.state==sr::State::Gone);
    CHECK(game.actors.empty());
    // Every group was placed once and released once: the reloads placed and released nothing.
    CHECK(game.count("place ")==placed.size());CHECK(game.count("release ")==placed.size());   // the titans' group on the Director
    CHECK(arena.count("spawn ")==2);
    if(failures){std::fprintf(stderr,"hotload spawn: %d failure(s)\n",failures);return 1;}
    std::printf("hotload spawn: %zu registry groups (two titans on the Director) live through 20 reloads of the module that holds the registry and the Director (placed once, released once), "
                "patches put back, a refused attach and an unload hand the registry back to the resident\n",placed.size()+1);
    return 0;
}
