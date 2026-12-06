// The mod log file (modlog.h) without a game: lines reach the file at once (a reader sees them before close, so a crash
// keeps them), nothing is flushed to the disk per line, only at close; a lost line never throws, is counted, and the next
// line written says how many were lost. Built for Linux and for Windows (run through the Windows interop when there is one).
#include "modlog.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"modlog: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
namespace fs=std::filesystem;
static std::string read(const fs::path& p){
#ifdef _WIN32
    // As the kit and a player's editor do: while the mod still has the file open for writing.
    HANDLE h=CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE)return "<unreadable>";
    std::string out;char b[4096];DWORD n=0;while(ReadFile(h,b,sizeof b,&n,nullptr)&&n)out.append(b,n);CloseHandle(h);return out;
#else
    std::ifstream f(p,std::ios::binary);std::stringstream s;s<<f.rdbuf();return s.str();
#endif
}
int main(){
    auto dir=fs::temp_directory_path()/("modlog-test-"+std::to_string(
#ifdef _WIN32
        GetCurrentProcessId()
#else
        getpid()
#endif
    ));
    fs::remove_all(dir);fs::create_directories(dir);
    {
        mod::modlog::File log;const auto path=dir/"mod-1.log";
        CHECK(!log.ready()&&!log.write("x\n",2));
        CHECK(log.open(path)&&log.ready());
        {mod::modlog::File again;CHECK(!again.open(path));}   // the stamp's file is never reused
        std::string expected;
        for(int i=0;i<100;++i){auto line="line "+std::to_string(i)+"\n";expected+=line;CHECK(log.write(line.data(),line.size()));}
        CHECK(read(path)==expected);    // in the file before any flush or close: a reader (and a crash) has them
        CHECK(log.flushes()==0);        // never the disk per line
        CHECK(log.dropped()==0);
        log.close();
        CHECK(log.flushes()==1);        // once, at close
        CHECK(!log.write("x\n",2)&&read(path)==expected);
        log.close();CHECK(log.flushes()==1);
    }
#ifndef _WIN32
    {
        mod::modlog::File log;const auto path=dir/"mod-2.log";CHECK(log.open(path));
        CHECK(log.write("a\n",2));
        log.adoptForTest(::open("/dev/null",O_RDONLY));   // writes fail now
        bool threw=false;
        try{CHECK(!log.write("b\n",2));CHECK(!log.write("c\n",2));}catch(...){threw=true;}
        CHECK(!threw&&log.dropped()==2);
        const auto next=dir/"mod-2b.log";
        log.adoptForTest(::open(next.c_str(),O_CREAT|O_WRONLY,0600));
        CHECK(log.write("d\n",2)&&log.write("e\n",2));
        CHECK(read(next)=="LOG 2 lines were lost: the log could not be written\nd\ne\n");
        CHECK(log.dropped()==2);
        CHECK(read(path)=="a\n");
    }
#endif
    fs::remove_all(dir);
    if(failures){std::fprintf(stderr,"modlog: %u failures\n",failures);return 1;}
    std::puts("modlog test passed");return 0;
}
