#include "crashcard.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
namespace launcher::crashcard {
namespace {
std::string lower(std::string s){for(auto& c:s)c=char(std::tolower(static_cast<unsigned char>(c)));return s;}
bool digits(const std::string& s,size_t from,size_t count){
    if(from+count>s.size())return false;
    for(size_t i=from;i<from+count;++i)if(!std::isdigit(static_cast<unsigned char>(s[i])))return false;
    return true;
}
bool endsWith(const std::string& s,const std::string& tail){return s.size()>=tail.size()&&s.compare(s.size()-tail.size(),tail.size(),tail)==0;}
bool startsWith(const std::string& s,const std::string& head){return s.compare(0,head.size(),head)==0;}
}
bool isTestName(const std::string& name){
    // a "test" part between separators: crash-1234-test.dmp, test_crash.dmp, 20261209-010101_game_p1-test.crash
    auto n=lower(name);
    size_t from=0;
    while(from<=n.size()){
        size_t to=n.find_first_of("-_. ",from);
        if(to==std::string::npos)to=n.size();
        if(n.compare(from,to-from,"test")==0&&to>from)return true;
        from=to+1;
    }
    return false;
}
bool isGameCrashRecord(const std::string& name){
    auto n=lower(name);
    // <8 digits>-<6 digits>_<component>_p<pid>.<crash|dmp>
    if(digits(n,0,8)&&n.size()>9&&n[8]=='-'&&digits(n,9,6)&&n.size()>15&&n[15]=='_'){
        size_t c=n.find('_',16);
        if(c==std::string::npos)return false;
        auto component=n.substr(16,c-16);
#ifdef MUTANT_CRASHCARD_ANY_COMPONENT
        if(component.empty())return false;
#else
        if(component!="game"&&component!="proxy")return false;
#endif
        if(c+2>=n.size()||n[c+1]!='p')return false;
        size_t dot=n.find('.',c+2);
        if(dot==std::string::npos||dot==c+2||!digits(n,c+2,dot-(c+2)))return false;
        auto ext=n.substr(dot);
        return ext==".crash"||ext==".dmp";
    }
    return startsWith(n,"crash-")&&endsWith(n,".dmp");
}
Evidence newest(const std::vector<File>& files){
    Evidence ev;
    for(const auto& f:files){
        bool report=f.inGameFolder&&lower(f.name)=="error.txt";
#ifdef MUTANT_CRASHCARD_ERROR_ANYWHERE
        report=lower(f.name)=="error.txt";
#endif
        if(!report&&(f.inGameFolder||!isGameCrashRecord(f.name)))continue;
#ifndef MUTANT_CRASHCARD_TEST_FILES
        if(isTestName(f.name))continue;
#endif
#ifndef MUTANT_CRASHCARD_EMPTY
        if(f.size<=0)continue;   // a writer the process end cut off, or a marker with nothing in it: not a crash the player saw
#endif
#ifdef MUTANT_CRASHCARD_OLDEST
        if(ev.newestMs&&f.modifiedMs>=ev.newestMs)continue;
#else
        if(f.modifiedMs<=ev.newestMs)continue;
#endif
        ev.newestMs=f.modifiedMs;
        ev.what=report?"the game's crash report (error.txt)":"a crash record of the game with the mod ("+f.name+")";
        ev.file=f.name;
    }
    return ev;
}
std::string pidOf(const std::string& name){
    auto digits=[](const std::string& t){return !t.empty()&&t.find_first_not_of("0123456789")==std::string::npos;};
    if(name.rfind("crash-",0)==0){auto end=name.find('-',6);auto pid=name.substr(6,end==std::string::npos?std::string::npos:end-6);return digits(pid)?pid:"";}
    auto at=name.rfind("_p");if(at==std::string::npos)return "";
    auto dot=name.find('.',at);auto pid=name.substr(at+2,dot==std::string::npos?std::string::npos:dot-at-2);
    return digits(pid)?pid:"";
}
std::vector<std::string> refusedModules(const std::string& log,size_t limit){
    std::vector<std::string> out;const std::string mark=" MODULE_REFUSE\t";   // "<line> <ms> <id> MODULE_REFUSE\t<path>\t..."
    for(size_t at=log.find(mark);at!=std::string::npos&&out.size()<limit;at=log.find(mark,at+1)) {
        auto from=at+mark.size(),end=log.find_first_of("\t\r\n",from);
        auto path=log.substr(from,end==std::string::npos?std::string::npos:end-from);
#ifndef MUTANT_CRASHCARD_REFUSED_REPEATS
        if(path.empty()||std::find(out.begin(),out.end(),path)!=out.end())continue;
#endif
        out.push_back(path);
    }
    return out;
}
std::string refusedNote(const std::vector<std::string>& modules){
    if(modules.empty())return "";
    std::string list;for(auto& m:modules)list+=(list.empty()?"":", ")+m;
    return " Before it crashed the game asked for "+list+", which OpenStrand does not load (not part of the game, Windows or Steam). "
           "If a tool of yours needs it (a frame limiter or overlay that put its own dxgi.dll or similar in the game folder), "
           "add its full path to extra-modules.txt in the OpenStrand folder, or remove that tool from the game folder.";
}
std::string clockText(long long utcMs,long long utcOffsetSeconds){
#ifdef MUTANT_CRASHCARD_UTC
    utcOffsetSeconds=0;
#endif
    long long t=utcMs/1000+utcOffsetSeconds;
    long long days=t>=0?t/86400:-((-t+86399)/86400),rest=t-days*86400;
    // civil date from days since 1970-01-01 (Howard Hinnant's algorithm)
    long long z=days+719468,era=(z>=0?z:z-146096)/146097,doe=z-era*146097,yoe=(doe-doe/1460+doe/36524-doe/146096)/365,y=yoe+era*400,doy=doe-(365*yoe+yoe/4-yoe/100),mp=(5*doy+2)/153;
    long long d=doy-(153*mp+2)/5+1,m=mp<10?mp+3:mp-9;
    if(m<=2)++y;
    char out[96];
    std::snprintf(out,sizeof(out),"%04lld-%02lld-%02lld %02lld:%02lld",y,m,d,rest/3600,rest%3600/60);
    return out;
}
Card decide(const Evidence& ev,long long acknowledgedMs,long long nowMs,bool gameRunning,long long utcOffsetSeconds,long long maxAgeMs){
    Card card;
    if(!ev.newestMs)return card;
#ifndef MUTANT_CRASHCARD_SEEN
    if(ev.newestMs<=acknowledgedMs)return card;
#endif
#ifndef MUTANT_CRASHCARD_RUNNING
    if(gameRunning)return card;
#endif
#ifndef MUTANT_CRASHCARD_STALE
    if(nowMs-ev.newestMs>maxAgeMs)return card;
#endif
    card.show=true;
    card.newestMs=ev.newestMs;
    card.text="DEATH STRANDING crashed ("+clockText(ev.newestMs,utcOffsetSeconds)+": "+ev.what+"). Press Send diagnostics and attach the zip to your bug report; it helps find the cause.";
    return card;
}
std::vector<File> scan(const std::filesystem::path& dataDir,const std::filesystem::path& gameDir){
    namespace fs=std::filesystem;
    std::vector<File> out;
    auto millis=[](const fs::path& p,std::error_code& ec)->long long{
        auto ft=fs::last_write_time(p,ec);if(ec)return 0;
        auto sys=std::chrono::time_point_cast<std::chrono::milliseconds>(ft-fs::file_time_type::clock::now()+std::chrono::system_clock::now());
        return sys.time_since_epoch().count();
    };
    auto add=[&](const fs::path& p,bool game){
        std::error_code ec;
        auto st=fs::symlink_status(p,ec);
        if(ec||!fs::is_regular_file(st))return;   // folders, links and what cannot be read
        File f;f.name=p.filename().string();f.inGameFolder=game;
        f.size=static_cast<long long>(fs::file_size(p,ec));if(ec)return;
        f.modifiedMs=millis(p,ec);if(ec)return;
        out.push_back(std::move(f));
    };
    for(auto folder:{dataDir/"logs",dataDir/"redirect-data"}){
        std::error_code ec;
        for(fs::directory_iterator it(folder,ec),end;!ec&&it!=end;it.increment(ec)){
            auto name=it->path().filename().string();
            if(isGameCrashRecord(name))add(it->path(),false);
        }
    }
    if(!gameDir.empty())add(gameDir/"error.txt",true);
    return out;
}
}
