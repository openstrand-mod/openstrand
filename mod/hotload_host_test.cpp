// Feature-module hot reload in a real process (hotload_host.h, modfeat.cpp; docs/design/hot-reload.md): the resident
// host loads the feature module through the native loader (dlopen here; LoadLibrary/FreeLibrary when built with MinGW
// and run on Windows), reloads it 20 times between two builds while a timer runs and a patch of "game code" (a buffer
// of this process) jumps into the module, then a broken build, a module that refuses to attach, and an unload.
// Usage: hotload-host-test WORK_FOLDER BUILD_FOLDER EXT   (EXT .so or .dll; the four test modules are copied in)
#include "hotload_host.h"
#include "builds.h"
#include "hotload_name.h"
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <map>
#include <string>
#include <vector>
#include "../common/test_support.h"
namespace fs=std::filesystem;
using namespace mod::hotload;
namespace {
alignas(64) uint8_t code[256];          // "game code" the module patches
uint8_t pristine[256];
std::vector<std::string> lines;std::deque<std::string> posted;uint64_t clockMs=1000;
bool has(const std::string& s,size_t from=0){for(size_t i=from;i<lines.size();++i)if(lines[i].find(s)!=std::string::npos)return true;return false;}
size_t staged(const fs::path& folder){size_t n=0;for(const auto& e:fs::directory_iterator(folder))if(anyStaged(e.path().filename().string()))++n;return n;}
std::string hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"%llx",static_cast<unsigned long long>(v));return b;}
void dispatch(Host& h){   // what the resident's puppet.cargo handler does with lines the module posted
    while(!posted.empty()){auto l=posted.front();posted.pop_front();h.command(l);}
}
}
int main(int argc,char** argv) {
    if(argc!=4){std::fprintf(stderr,"usage: hotload-host-test WORK BUILD EXT\n");return 2;}
    const fs::path work=argv[1],build=argv[2];const std::string ext=argv[3];
    std::error_code e;fs::remove_all(work,e);fs::create_directories(work);
    for(const char* n:{"a","b","badabi","noattach"})fs::copy_file(build/("modfeat-test-"+std::string(n)+ext),work/("modfeat-test-"+std::string(n)+ext));
    for(size_t i=0;i<sizeof code;++i)code[i]=uint8_t(0x40+i%64);
    std::memcpy(pristine,code,sizeof code);
    const uint64_t lo=reinterpret_cast<uint64_t>(code),hi=lo+sizeof code;
    Services s;
    s.log=[](const std::string& l){lines.push_back(l);std::fputs(l.c_str(),stdout);};
    s.post=[](const std::string& file,const std::string& l){if(file!="puppet.cargo"||posted.size()>=16)return false;posted.push_back(l);return true;};
    s.read=[lo,hi](uint64_t a,void* out,size_t n){if(a<lo||a+n>hi)return false;std::memcpy(out,reinterpret_cast<void*>(a),n);return true;};
    s.now=[]{return clockMs;};
    auto loader=nativeLoader();auto memory=processMemory(s.read);
    Host host(*loader,*memory,s,work,"4242-0123456789abcdef");
    const std::string a="modfeat-test-a"+ext,b="modfeat-test-b"+ext;

    // copies an earlier process left (a crash, a pid reused): swept once a module is loaded
    for(const char* n:{"modfeat-1111-00000000000000aa-3.dll","modfeat-4242-0123456789abcdef-9.dll"}){FILE* f=std::fopen((work/n).string().c_str(),"wb");if(f)std::fclose(f);}
    CHECK(staged(work)==2);
    CHECK(!host.command("feat ver"));                       // no module yet: not taken
    CHECK(host.command("reload "+a));CHECK(has("FEAT loaded generation 1"));CHECK(host.phase()==Phase::Running);
    size_t mark=lines.size();CHECK(host.command("feat ver"));CHECK(has("ver build A generation 1",mark));
    CHECK(staged(work)==1);
    // a timer: three posts of `feat ver`, one a second, the first at once
    CHECK(host.command("feat every 1 3 feat ver"));host.tick(clockMs);mark=lines.size();dispatch(host);CHECK(has("build A",mark));
    // 20 reloads, A and B in turn; before each the module hooks the "game code" (a jump into itself)
    for(int i=0;i<20;++i){
        const bool toB=i%2==0;
        mark=lines.size();CHECK(host.command("feat hook "+hex(lo+16)));CHECK(std::memcmp(code,pristine,sizeof code)!=0);
        CHECK(host.patches().count(Owner::Module)==1);
        mark=lines.size();CHECK(host.command("reload "+(toB?b:a)));
        CHECK(has("FEAT reloaded generation "+std::to_string(i+2),mark));
        CHECK(std::memcmp(code,pristine,sizeof code)==0);     // the module's patch was put back before its image went
        CHECK(host.patches().count(Owner::Module)==0);
        CHECK(staged(work)==1);                                // the old staged copy is gone (unloaded, deleted)
        mark=lines.size();CHECK(host.command("feat ver"));
        CHECK(has(std::string("ver build ")+(toB?"B":"A")+" generation "+std::to_string(i+2),mark));
    }
    // the timer kept its count across the reloads: two posts left
    mark=lines.size();host.command("feat timers");CHECK(has("2 left: `feat ver`",mark));
    clockMs+=1000;host.tick(clockMs);dispatch(host);clockMs+=1000;host.tick(clockMs);dispatch(host);
    mark=lines.size();host.command("feat timers");CHECK(has("timers 0",mark));
    // a build of another ABI: refused before the running module is touched
    const auto file=host.currentFile();mark=lines.size();
    CHECK(host.command("reload modfeat-test-badabi"+ext));CHECK(has("FEAT reload failed: stage-failed",mark));
    CHECK(host.phase()==Phase::Running);CHECK(host.currentFile()==file);CHECK(staged(work)==1);
    mark=lines.size();CHECK(host.command("feat ver"));CHECK(has("ver build A generation 21",mark));
    // names outside the mod folder or not a feature module's
    mark=lines.size();host.command("reload ../modfeat-test-a"+ext);CHECK(has("stage-failed",mark));
    mark=lines.size();host.command("reload mod.dll");CHECK(has("stage-failed",mark));
    mark=lines.size();host.command("reload modfeat-missing"+ext);CHECK(has("stage-failed",mark));
    // a module that refuses to attach: the old one has gone, its timer waits in the hand-over for the next one
    host.command("feat after 60 feat ver");
    mark=lines.size();CHECK(host.command("reload modfeat-test-noattach"+ext));CHECK(has("FEAT reload failed: attach-failed",mark));
    CHECK(host.phase()==Phase::Empty);CHECK(staged(work)==0);CHECK(host.handOver().size()==2);   // the timer and the id counter
    CHECK(!host.command("feat ver"));
    mark=lines.size();CHECK(host.command("reload "+b));CHECK(has("FEAT loaded generation 22",mark));CHECK(has("1 timer(s) taken over",mark));
    CHECK(host.handOver().size()==0);
    // unload: patches back, nothing staged, nothing taken any more
    host.command("feat hook "+hex(lo+64));CHECK(std::memcmp(code,pristine,sizeof code)!=0);
    mark=lines.size();CHECK(host.command("featunload"));CHECK(has("FEAT unloaded; patches put back 1",mark));
    CHECK(std::memcmp(code,pristine,sizeof code)==0);CHECK(host.phase()==Phase::Empty);CHECK(staged(work)==0);
    CHECK(!host.command("feat ver"));
    mark=lines.size();CHECK(host.command("featstatus"));CHECK(has("FEAT status phase empty generation 22",mark));
    // A mapped host (the Xbox app's build, image.h) and a pinned one: the module is handed the game's real load address and the
    // build's name, and forms every RVA of `feat peek` / `feat patch` (a Steam RVA) through the build's map. A fake image whose
    // byte at an address is the address's low byte tells which place was read: the map's, or the raw offset.
    {
        constexpr uint64_t fake=0x7ff600000000ull,span=0x10000000ull;
        struct Image : Memory {
            size_t reads=0,writes=0;uint64_t wroteAt=0;std::vector<uint8_t> wrote;std::map<uint64_t,uint8_t> over;   // what was written
            bool read(uint64_t a,void* out,size_t n) override {
                if(a<fake||a+n>fake+span)return false;
                ++reads;
                for(size_t i=0;i<n;++i){const auto it=over.find(a+i);static_cast<uint8_t*>(out)[i]=it!=over.end()?it->second:uint8_t(a+i);}
                return true;}
            bool write(uint64_t a,const void* in,size_t n) override {
                if(a<fake||a+n>fake+span)return false;
                ++writes;wroteAt=a;wrote.assign(static_cast<const uint8_t*>(in),static_cast<const uint8_t*>(in)+n);
                for(size_t i=0;i<n;++i)over[a+i]=wrote[i];return true;}
        } image;
        Services m=s;
        m.read=[&image](uint64_t a,void* out,size_t n){return image.read(a,out,n);};
        auto settle=[&](Host& h){h.command("featunload");};
        {   // Xbox: Steam RVA 0x12f9610 is at 0x12e1848 there
            m.imageBase=mod::ImageBase(fake,&mod::image::XboxMap);
            Host mh(*loader,image,m,work,"4343-0123456789abcdef");
            mark=lines.size();CHECK(mh.command("reload "+a));CHECK(has("game build xbox",mark));
            mark=lines.size();CHECK(mh.command("feat peek 12f9610 4"));CHECK(has("peek 12f9610 48494a4b",mark));
            size_t reads=image.reads;
            mark=lines.size();CHECK(mh.command("feat peek 26368a0 4"));CHECK(has("peek 26368a0 refused: RVA 26368a0 has no place on the xbox build",mark));   // RequestAreaChange: not a function there
            mark=lines.size();CHECK(mh.command("feat peek 1941aac 4"));CHECK(has("peek 1941aac refused: RVA 1941aac +4 runs over a gap of the xbox build's map",mark));
            mark=lines.size();CHECK(mh.command("feat peek 13076ec 4"));CHECK(has("peek 13076ec refused",mark));
            CHECK(image.reads==reads);                     // none of the three refusals read the game
            mark=lines.size();CHECK(mh.command("feat patch 26368a0 00 90"));CHECK(has("patch 26368a0 refused: RVA 26368a0 has no place",mark));
            mark=lines.size();CHECK(mh.command("feat patch 1941aac 00000000 90909090"));CHECK(has("patch 1941aac refused",mark));
            CHECK(image.writes==0);
            mark=lines.size();CHECK(mh.command("feat patch 12f9610 48494a4b 90909090"));CHECK(has("patch 1 at 12f9610: 48494a4b -> 90909090",mark));
            CHECK(image.writes==1&&image.wroteAt==fake+0x12e1848&&image.wrote==std::vector<uint8_t>(4,0x90));
            mark=lines.size();CHECK(mh.command("feat patch 12f9610 10111213 90909090"));CHECK(!has("patch 2 at",mark));   // the raw offset's bytes are not there
            CHECK(image.writes==1);
            settle(mh);CHECK(image.writes==2&&image.wrote==std::vector<uint8_t>({0x48,0x49,0x4a,0x4b}));   // put back where it was written
        }
        image.writes=0;
        {   // the pinned build: an RVA is the offset itself
            m.imageBase=mod::ImageBase(fake);
            Host ph(*loader,image,m,work,"4444-0123456789abcdef");
            mark=lines.size();CHECK(ph.command("reload "+a));CHECK(has("game build steam",mark));
            mark=lines.size();CHECK(ph.command("feat peek 12f9610 4"));CHECK(has("peek 12f9610 10111213",mark));
            mark=lines.size();CHECK(ph.command("feat peek 26368a0 4"));CHECK(has("peek 26368a0 a0a1a2a3",mark));
            settle(ph);
        }
    }
    if(failures){std::fprintf(stderr,"hotload host: %d failure(s)\n",failures);return 1;}
    std::puts("hotload host: 22 loads, 20 reloads under a running timer and a patch into the module, a refused build, a refused attach, an unload, and a mapped (Xbox) and a pinned host pass");
    return 0;
}
