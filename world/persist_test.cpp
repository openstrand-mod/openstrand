// Writing the world file (persist.h): the old file stays whole when a write fails, is cut short or is too large; it is
// never missing while the new one is moved in; a change made while the file is written is saved by the next save.
#include "persist.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <unistd.h>
using namespace world;
unsigned failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"persist oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
static std::string read(const std::string& path){std::ifstream f(path,std::ios::binary);if(!f)return "<missing>";std::stringstream s;s<<f.rdbuf();return s.str();}
static bool exists(const std::string& path){return std::ifstream(path).good();}
static std::string tokenOf(const Reply& r){return json::parse(r.body).get("session").get("token").string();}
int main(){
    char folder[]="/tmp/persist-test-XXXXXX";if(!mkdtemp(folder)){std::perror("mkdtemp");return 2;}
    const std::string path=std::string(folder)+"/world.json";
    std::string why;
    // A new file, then a replaced one; nothing is left beside it.
    CHECK(persist::replaceFile(path,"first",100,why)&&read(path)=="first");
    CHECK(persist::replaceFile(path,"second",100,why)&&read(path)=="second"&&!exists(path+".tmp"));
    // A full disk: the write stops part way. The old file stays as it was.
    persist::testFaults.writeAfter=3;
    CHECK(!persist::replaceFile(path,"a longer third text",100,why)&&!why.empty()&&read(path)=="second"&&!exists(path+".tmp"));
    persist::testFaults.writeAfter=SIZE_MAX;
    // The move fails: the old file is still there, whole (it is never removed before the move).
    persist::testFaults.rename=true;
    CHECK(!persist::replaceFile(path,"fourth",100,why)&&read(path)=="second");
    persist::testFaults.rename=false;
    // Over the size a start reads: not written.
    CHECK(!persist::replaceFile(path,std::string(101,'x'),100,why)&&why.find("101")!=std::string::npos&&read(path)=="second");
    CHECK(persist::replaceFile(path,std::string(100,'x'),100,why)&&read(path)==std::string(100,'x'));
    // A folder that is not there: refused, nothing made.
    CHECK(!persist::replaceFile(std::string(folder)+"/no/such/world.json","x",100,why));
    {   // The world file: a change made while it is written is not marked saved; the next save writes it.
        unsigned n=0;World w([&n]{return "t"+std::to_string(++n);});
        auto ann=tokenOf(w.signIn("steam-a","Ann","g"));
        uint64_t extraChanges=1,extraSaved=0;   // a part beside the world (as jobs and challenges are)
        std::vector<persist::Part> parts{{"extra",[&]{return extraChanges!=extraSaved;},
            [&](uint64_t& g){g=extraChanges;auto v=json::Value::object();v.set("n",int64_t(extraChanges));return v;},
            [&](uint64_t g){if(g>extraSaved)extraSaved=g;}}};
        auto first=persist::saveWorld(path,w,parts);
        CHECK(first.tried&&first.written&&!w.dirty()&&extraSaved==1);
        CHECK(json::parse(read(path)).get("players").items().size()==1&&json::parse(read(path)).get("extra").get("n").integer()==1);
        CHECK(!persist::saveWorld(path,w,parts).tried);   // nothing changed: nothing written
        std::string made;
        persist::testFaults.duringSave=[&]{made=json::parse(w.call(ann,"createObject","{\"t\":\"l\",\"q\":1}",1).body).get("id").string();++extraChanges;};
        w.signIn("steam-b","Bob","g");
        auto second=persist::saveWorld(path,w,parts);persist::testFaults.duringSave=nullptr;
        CHECK(second.written&&!made.empty());
        CHECK(read(path).find(made)==std::string::npos);    // the snapshot was taken before the object
        CHECK(w.dirty()&&extraChanges!=extraSaved);         // so it is still to be saved
        auto third=persist::saveWorld(path,w,parts);
        CHECK(third.written&&read(path).find(made)!=std::string::npos&&!w.dirty()&&extraChanges==extraSaved);
        // A failed write leaves the changes unsaved and the last file in place.
        w.signIn("steam-c","Cid","g");const auto before=read(path);
        persist::testFaults.writeAfter=10;auto failed=persist::saveWorld(path,w,parts);persist::testFaults.writeAfter=SIZE_MAX;
        CHECK(failed.tried&&!failed.written&&w.dirty()&&read(path)==before);
        CHECK(persist::saveWorld(path,w,parts).written&&!w.dirty());
        // The size of what was written decides whether the world takes new objects (FullWorldFileBytes).
        CHECK(!w.full());}
    std::remove(path.c_str());rmdir(folder);
    if(failures)return 1;
    std::puts("persist checks passed");return 0;
}
