#include "story.h"
#include "../launcher/saves_vectors.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <random>
using namespace mod::story;
namespace fs=std::filesystem;namespace saves=launcher::saves;
static int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"story oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
#define VEC(v) std::string(v,sizeof(v)-1)
// A valid checkpoint of any size (as launcher/saves_test.cpp makes them): the vector's block followed by more bytes.
static std::string big(size_t extra,unsigned seed){
    std::string a=VEC(VectorA);size_t meta=std::stoul(a.substr(0,8)),picture=std::stoul(a.substr(8,8));
    std::string block=a.substr(24+meta+picture);std::mt19937 r(seed);for(size_t i=0;i<extra;++i)block+=char(r());
    std::string out;for(size_t v:{meta,picture,block.size()}){auto t=std::to_string(v);t.resize(8,'\0');out+=t;}
    return out+a.substr(24,meta+picture)+block;
}
static void write(const fs::path& p,const std::string& b){fs::create_directories(p.parent_path());std::ofstream f(p,std::ios::binary);f.write(b.data(),std::streamsize(b.size()));}
template<class F> static bool throws(F f){try{f();}catch(const std::exception&){return true;}return false;}
int main(){
    // Files: the one account of the copy's own tree, and its newest checkpoint.
    { auto root=fs::temp_directory_path()/("ds-story-test-"+std::to_string(std::random_device{}()));fs::remove_all(root);
      auto modFolder=root/"redirect-data"/"mod";fs::create_directories(modFolder);
      CHECK(throws([&]{account(modFolder);}));
      auto game=root/"redirect-data"/"local"/"kojimaproductions"/"deathstrandingdc";const uint32_t id=39734272;
      auto mine=game/std::to_string(id);fs::create_directories(mine);
      auto acc=account(modFolder);CHECK(acc.id==id&&fs::equivalent(acc.folder,mine));
      CHECK(!newest(acc.folder));
      const std::string A=VEC(VectorA),userMine=saves::userForAccount(id);
      write(mine/"autosave0"/"checkpoint.dat",saves::resign(A,userMine));write(mine/"manualsave0"/"checkpoint.dat",saves::resign(big(100,3),userMine));
      write(mine/"notasave"/"checkpoint.dat","x");
      fs::last_write_time(mine/"autosave0"/"checkpoint.dat",fs::file_time_type::clock::now()+std::chrono::hours(1));
      auto n=newest(acc.folder);CHECK(n&&n->folder=="autosave0"&&n->size==A.size());
      fs::create_directories(game/"777");CHECK(throws([&]{account(modFolder);}));        // two accounts: which one is unknown
      fs::remove_all(root); }
    // The game's save state, read-only: no game at the title screen; a pending save and a running request tell "busy".
    { const uint64_t base=0x140000000ull,module=0x20000000,holder=0x30000000,manager=0x40000000;
      std::map<uint64_t,std::vector<uint8_t>> memory;bool deny=false;
      auto put=[&](uint64_t at,uint64_t v,size_t n){std::vector<uint8_t> b(n);std::memcpy(b.data(),&v,n);memory[at]=b;};
      mod::discovery::Sampler s([&](uint64_t a,void* p,size_t n){auto it=memory.find(a);if(deny||it==memory.end()||it->second.size()!=n)return false;std::memcpy(p,it->second.data(),n);return true;},base);
      auto st=readSaveState(s,base);CHECK(!st.readable&&!st.inGame);                    // nothing readable: unknown
      put(base+0x7be6318,0,8);st=readSaveState(s,base);CHECK(st.readable&&!st.inGame&&!st.requests&&!st.pending);
      put(base+0x7be6318,module,8);st=readSaveState(s,base);CHECK(!st.readable);          // a module whose fields cannot be read
      put(module+0x2a0+0x88,0,4);put(module+0x450,0,1);put(base+0x7c0d6b0,holder,8);put(holder+8,manager,8);put(manager+0xc8,0xff,1);
      st=readSaveState(s,base);CHECK(st.readable&&st.inGame&&!st.requests&&!st.pending&&st.pendingType==0xff);
      put(manager+0xc8,4,1);st=readSaveState(s,base);CHECK(st.pending&&st.pendingType==4);
      put(manager+0xc8,0xff,1);put(module+0x2a0+0x88,1,4);put(module+0x450,3,1);st=readSaveState(s,base);CHECK(st.requests&&!st.pending&&st.module==3);
      deny=true;CHECK(!readSaveState(s,base).readable); }
    if(!failures)std::puts("story saves checks passed");
    return failures?1:0;
}
