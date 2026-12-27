#pragma once
// The way between two launchers through Steam, the Windows half (docs/design/steam-link.md; the tunnel itself: steamlink.h).
// Steam counts every program that speaks to it under the game's number as the running game, until that program has ended. So the link is a small process of
// its own (this launcher's file with --steam-link): it holds Steam, it ends just before Steam is asked to start the game, and a new one takes over at the same
// port once the game runs. The launcher and that process share one named block of memory (Control).
// Steam's networking is reached as Stranded Together (native/include/stcoop/steam_net_abi.hpp, see CREDITS.md) reaches it: the game's own steam_api64.dll gives
// the client, the client gives the newer interfaces by name, and their functions are called by their place in the table.
#include "launch_win.h"
#include "steamlink.h"
#include <memory>
extern "C" __declspec(dllimport) unsigned __stdcall timeBeginPeriod(unsigned);   // winmm (its header needs the word "far", which this program uses)
namespace launcher::steamlink {
enum class State:LONG {Starting,NoSteam,Ready,Calling,Linked,Refused,Waiting,Ended};   // Ready: the host's side is open. Calling: the friend's side looks for the host. Waiting: the game is being started
struct Control {
    uint32_t size;LONG host;uint32_t secret,serverPort;uint64_t target;LONG launcher;wchar_t dll[1024];   // asked. target: the host's Steam number (the friend's side)
    LONG stop;                                                                                              // told to end
    LONG pid,here,state,friends,port,tries;uint64_t me;char why[240];                                            // answered. here: the process has opened this block. port: the friend's side's door on this PC
};
inline constexpr unsigned DoorFirst=49140,DoorLast=49199;
inline constexpr int64_t LeaveAfterMs=120000,NoGameYetMs=900000,StartMs=240000;
inline bool alive(DWORD pid){if(!pid)return false;auto h=OpenProcess(SYNCHRONIZE,FALSE,pid);if(!h)return false;const bool on=WaitForSingleObject(h,0)==WAIT_TIMEOUT;CloseHandle(h);return on;}

// ---- Steam
class Steam {
    template<class R,class...A> static R at(void* o,unsigned slot,A...a){return reinterpret_cast<R(*)(void*,A...)>((*reinterpret_cast<void***>(o))[slot])(o,a...);}
#pragma pack(push,1)
    struct Identity {int32_t type=0,size=0;uint8_t data[128]={};};
#pragma pack(pop)
    static_assert(sizeof(Identity)==136);
    struct Changed {uint32_t conn,pad;Identity who;uint8_t between[0xB0-136];int32_t state,reason;char words[128];uint8_t rest[0x2B8-0xB8-128];int32_t before;};
    static_assert(offsetof(Changed,state)==8+0xB0&&offsetof(Changed,before)==8+0x2B8);
    static constexpr int VirtualPort=1;
    HMODULE m_=nullptr;void *sockets_=nullptr,*utils_=nullptr;void(*pump_)()=nullptr;
    static inline Steam* one=nullptr;
    static void changed(Changed* c){if(one&&one->event)one->event(c->conn,c->state,c->reason,c->words);}
public:
    enum {Connecting=1,Finding=2,Connected=3,ClosedByPeer=4,Problem=5};
    std::function<void(uint32_t conn,int state,int reason,const char* words)> event;
    uint64_t me=0;
    bool open(const wchar_t* dll,std::string& why){
        SetEnvironmentVariableA("SteamAppId","1850570");SetEnvironmentVariableA("SteamGameId","1850570");
        if(!m_)m_=LoadLibraryExW(dll,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
        if(!m_){why="The game's Steam file (steam_api64.dll) is missing. Let Steam check the game's files.";return false;}
        auto f=[&](const char* n){return reinterpret_cast<void*>(GetProcAddress(m_,n));};
        auto running=reinterpret_cast<bool(*)()>(f("SteamAPI_IsSteamRunning"));auto init=reinterpret_cast<bool(*)()>(f("SteamAPI_Init"));auto client=reinterpret_cast<void*(*)()>(f("SteamClient"));
        auto user=reinterpret_cast<int(*)()>(f("SteamAPI_GetHSteamUser")),pipe=reinterpret_cast<int(*)()>(f("SteamAPI_GetHSteamPipe"));
        auto generic=reinterpret_cast<void*(*)(void*,int,int,const char*)>(f("SteamAPI_ISteamClient_GetISteamGenericInterface"));auto id=reinterpret_cast<uint64_t(*)(void*)>(f("SteamAPI_ISteamUser_GetSteamID"));
        pump_=reinterpret_cast<void(*)()>(f("SteamAPI_RunCallbacks"));
        if(!running||!init||!client||!user||!pipe||!generic||!id||!pump_){why="The game's Steam file (steam_api64.dll) is not the one this version knows.";return false;}
        if(!running()){why="Steam is not running. Start Steam and sign in.";return false;}
        if(!init()){why="Steam did not answer. Is it signed in, with an account that has the game?";return false;}
        auto get=[&](const char* v){return generic(client(),user(),pipe(),v);};
        sockets_=get("SteamNetworkingSockets012");utils_=get("SteamNetworkingUtils004");void* who=get("SteamUser020");
        if(!sockets_||!utils_||!who){why="This Steam is too old, or too new, for the way through Steam. Let Steam update itself.";return false;}
        me=id(who);one=this;
        void* call=reinterpret_cast<void*>(&changed);set(201,5,&call);                       // the connections' changes
        const int32_t buffer=4<<20,rate=1<<20;set(9,1,&buffer);set(10,1,&rate);set(11,1,&rate);   // a save of some MB goes in seconds, and leaves an ordinary line room
        at<bool>(utils_,7,1e10f);                                                           // measure the way to Steam's relays now, not at the first friend
        return true;}
    void set(int key,int type,const void* v){at<bool>(utils_,16,key,1,intptr_t(0),type,v);}
    void listen(){at<uint32_t>(sockets_,2,VirtualPort,0,static_cast<const void*>(nullptr));}
    uint32_t call(uint64_t id){Identity who;who.type=16;who.size=8;std::memcpy(who.data,&id,8);return at<uint32_t>(sockets_,3,static_cast<const Identity*>(&who),VirtualPort,0,static_cast<const void*>(nullptr));}
    bool accept(uint32_t c){return at<int>(sockets_,4,c)==1;}
    void close(uint32_t c,bool finish=false){at<bool>(sockets_,5,c,0,static_cast<const char*>(nullptr),finish);}
    Sent send(uint32_t c,const uint8_t* d,size_t n,bool reliable){const int r=at<int>(sockets_,11,c,static_cast<const void*>(d),uint32_t(n),reliable?9:1,static_cast<int64_t*>(nullptr));return r==1?Sent::Yes:r==25?Sent::Full:Sent::Gone;}
    template<class F> void receive(uint32_t c,F f){
        void* got[64];for(int n;(n=at<int>(sockets_,14,c,static_cast<void**>(got),64))>0;){
            for(int i=0;i<n;++i){auto* p=static_cast<uint8_t*>(got[i]);const uint8_t* data;int32_t size;std::memcpy(&data,p,8);std::memcpy(&size,p+8,4);if(data&&size>0)f(data,size_t(size));void(*release)(void*);std::memcpy(&release,p+0xB8,8);release(got[i]);}
            if(n<64)break;}}
    void run(){pump_();at<void>(sockets_,41);}
};

// ---- The process
inline int serve(const std::wstring& name,bool afterGame){
    auto map=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name.c_str());if(!map)return 1;
    auto* c=static_cast<Control*>(MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,sizeof(Control)));if(!c||c->size!=sizeof(Control))return 1;
    WSADATA ws;if(WSAStartup(MAKEWORD(2,2),&ws))return 1;
    timeBeginPeriod(1);
    c->pid=c->here=LONG(GetCurrentProcessId());c->friends=0;
    auto tell=[&](State s,const std::string& why={}){c->state=LONG(s);const auto n=std::min(why.size(),sizeof(c->why)-1);std::memcpy(c->why,why.data(),n);c->why[n]=0;};
    auto now=[]{return int64_t(GetTickCount64());};
    auto game=[]{try{return gameRunning({},true);}catch(...){return true;}};
    Door door;
    if(!c->host){
        const unsigned kept=unsigned(c->port);
        for(int i=0;kept&&i<50&&!door.port();++i)if(!door.open(kept,kept))Sleep(100);   // the port the game was told
        if(!door.port()&&!door.open(DoorFirst,DoorLast)){tell(State::Ended,"No free port on this PC.");return 1;}
        c->port=LONG(door.port());}
    std::vector<LinkPoll> polls;
    if(afterGame){   // the game is on its way: hands off Steam until it is there
        tell(State::Waiting);
        for(const auto from=now();!c->stop&&now()-from<StartMs&&!game();){door.step(nullptr);Sleep(100);}
        for(int i=0;i<10&&!c->stop;++i){door.step(nullptr);Sleep(100);}}
    Steam steam;std::string why;tell(State::Starting);
    for(auto told=now();!c->stop&&!steam.open(c->dll,why);){   // Steam may still be starting
        tell(State::NoSteam,why);
        if(now()-told>LeaveAfterMs){tell(State::Ended,why);return 2;}
        for(int i=0;i<20&&!c->stop;++i){door.step(nullptr);Sleep(100);}}
    if(c->stop){tell(State::Ended);return 0;}
    c->me=steam.me;
    struct Friend {std::unique_ptr<Tunnel> t;int64_t since=0;};
    std::map<uint32_t,Friend> friends;std::vector<uint32_t> gone;uint32_t line=0;bool up=false;int64_t again=0,pause=1000;
    auto tunnel=[&](uint32_t conn,uint64_t host){return std::make_unique<Tunnel>(c->host!=0,c->serverPort,proof(c->secret,host),[&steam,conn](const uint8_t* d,size_t n,bool r){return steam.send(conn,d,n,r);});};
    steam.event=[&](uint32_t conn,int state,int,const char* words){
        if(c->host){
            if(state==Steam::Connecting){if(steam.accept(conn)){friends[conn]={tunnel(conn,steam.me),now()};}else steam.close(conn);}
            else if(state==Steam::ClosedByPeer||state==Steam::Problem)gone.push_back(conn);
            return;}
        if(conn!=line)return;
        if(state==Steam::Connected){friends[conn]={tunnel(conn,c->target),now()};friends[conn].t->begin();up=true;}
        else if(state==Steam::ClosedByPeer||state==Steam::Problem){gone.push_back(conn);if(!up)tell(State::Calling,words);}};
    if(c->host){steam.listen();tell(State::Ready);}else tell(State::Calling);
    int64_t needed=now(),looked=0;const auto began=now();bool played=afterGame;
    while(!c->stop){
        const auto t=now();
        if(!c->host&&!line&&t>=again){line=steam.call(c->target);up=false;}
        steam.run();
        int open=0;
        for(auto& [conn,f]:friends){
            if(!f.t)continue;
            auto& tun=*f.t;steam.receive(conn,[&](const uint8_t* d,size_t n){tun.received(d,n);});
            if(!c->host)door.step(&tun);
            tun.step(t);open+=tun.open();
            if(!tun.open()&&t-f.since>(tun.refused()?1000:15000))gone.push_back(conn);
            if(!c->host){if(tun.open()){if(c->state!=LONG(State::Linked))tell(State::Linked);pause=1000;}else if(tun.refused()){tell(State::Refused);c->stop=1;}}}
        if(!c->host&&friends.empty())door.step(nullptr);
        for(auto conn:gone){friends.erase(conn);steam.close(conn);if(conn==line){line=0;again=t+pause;pause=std::min<int64_t>(pause*2,8000);++c->tries;if(up)tell(State::Calling);}}
        gone.clear();c->friends=open;
        if(t-looked>=1000){
            looked=t;const bool playing=game();played|=playing;
            size_t busy=0;for(auto& [conn,f]:friends)if(f.t)busy+=f.t->streams();
            if(playing||(c->host?open>0||alive(DWORD(c->launcher)):busy>0||(!played&&t-began<NoGameYetMs)))needed=t;
            if(t-needed>LeaveAfterMs)break;}
        polls.clear();if(!c->host)door.collect(polls);
        for(auto& [conn,f]:friends)if(f.t)f.t->collect(polls);
        wait(polls,friends.empty()?20:1);}
    for(auto& [conn,f]:friends)steam.close(conn,true);
    for(int i=0;i<10;++i){steam.run();Sleep(20);}                                          // the goodbyes go out
    if(c->state!=LONG(State::Refused))tell(State::Ended);
    return 0;}
// An ordinary end calls Steam's own clean-up while its threads are already gone: seen to wait for one of them for ever (2026-12-28). The process then stays, and
// Steam counts the game as running and starts it no more. So it ends without any of that; everything of it is the system's to take back.
inline int run(const std::wstring& name,bool afterGame){
    const int code=serve(name,afterGame);TerminateProcess(GetCurrentProcess(),UINT(code));return code;}

// ---- The launcher's side of it
class Link {
    HANDLE map_=nullptr;Control* c_=nullptr;std::wstring name_;
    bool spawn(bool after){
        wchar_t self[32768];if(!GetModuleFileNameW(nullptr,self,32768))return false;
        std::wstring line=L"\""+std::wstring(self)+L"\" --steam-link "+name_+(after?L" after-game":L"");
        STARTUPINFOW s{};s.cb=sizeof s;PROCESS_INFORMATION p{};c_->stop=c_->here=0;c_->state=LONG(after?State::Waiting:State::Starting);c_->pid=0;c_->tries=0;c_->why[0]=0;
        if(!CreateProcessW(self,line.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&s,&p)){c_->state=LONG(State::Ended);return false;}
        c_->pid=LONG(p.dwProcessId);CloseHandle(p.hThread);
        for(int i=0;i<200&&c_->here!=LONG(p.dwProcessId)&&WaitForSingleObject(p.hProcess,25)==WAIT_TIMEOUT;++i){}   // the block lives as long as somebody holds it: this launcher may end right away
        CloseHandle(p.hProcess);return c_->here==LONG(p.dwProcessId);}
    void forget(){if(c_)UnmapViewOfFile(c_);if(map_)CloseHandle(map_);c_=nullptr;map_=nullptr;}
public:
    ~Link(){forget();}
    Link()=default;Link(const Link&)=delete;Link& operator=(const Link&)=delete;
    // One link per server on the host's side, one per host on the friend's: another launcher window finds the one that runs.
    static std::wstring hostName(unsigned port){return L"Local\\OpenStrandLink-host-"+std::to_wstring(port);}
    static std::wstring friendName(uint64_t host,uint32_t secret){return L"Local\\OpenStrandLink-to-"+wtext(proof(secret,host).substr(0,24));}
    bool open(const std::wstring& name,bool host,uint32_t secret,unsigned serverPort,uint64_t target,const fs::path& dll,bool gameComes=false){   // gameComes: the game is being started just now
        if(name!=name_)forget();
        name_=name;
        if(!map_){map_=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Control),name.c_str());if(!map_)return false;c_=static_cast<Control*>(MapViewOfFile(map_,FILE_MAP_ALL_ACCESS,0,0,sizeof(Control)));if(!c_){forget();return false;}}
        const auto file=dll.wstring();if(file.size()>=1024)return false;
        const bool same=c_->size==sizeof(Control)&&c_->secret==secret&&c_->serverPort==serverPort&&c_->target==target;
        c_->launcher=LONG(GetCurrentProcessId());
        if(running()){if(same&&!c_->stop)return true;end();}
        c_->size=sizeof(Control);c_->host=host;c_->secret=secret;c_->serverPort=serverPort;c_->target=target;std::wmemcpy(c_->dll,file.c_str(),file.size()+1);
        return spawn(gameComes);}
    bool running() const {return c_&&c_->size==sizeof(Control)&&alive(DWORD(c_->pid));}
    State state() const {return running()||(c_&&c_->state==LONG(State::Refused))?State(c_->state):State::Ended;}
    std::string why() const {return c_?std::string(c_->why,strnlen(c_->why,sizeof c_->why)):std::string();}
    int friends() const {return running()?int(c_->friends):0;}
    unsigned port() const {return c_?unsigned(c_->port):0;}
    int tries() const {return c_?int(c_->tries):0;}
    uint64_t me() const {return c_?c_->me:0;}
    bool end(){
        if(!running())return true;
        auto h=OpenProcess(SYNCHRONIZE|PROCESS_TERMINATE,FALSE,DWORD(c_->pid));c_->stop=1;if(!h)return true;
        bool done=WaitForSingleObject(h,4000)==WAIT_OBJECT_0;if(!done)done=TerminateProcess(h,0)&&WaitForSingleObject(h,3000)==WAIT_OBJECT_0;   // it hangs inside Steam: Steam would not start the game
        CloseHandle(h);return done;}
    // Steam is about to be asked to start the game: let go of it, and come back once the game runs.
    void makeWay(){if(!running())return;end();spawn(true);}
    bool again(){return !running()&&c_&&c_->size==sizeof(Control)&&c_->state!=LONG(State::Refused)&&spawn(false);}   // it ended by itself (a crash) and is still needed: the same way, the same port
    void close(){end();forget();name_.clear();}
};
// Waits until Steam no longer counts the game as running: it notices some seconds (2 to 6 were seen) after the last program that held it has ended.
inline bool steamFree(int ms){
    for(;;){DWORD v=0,z=sizeof v;if(RegGetValueW(HKEY_CURRENT_USER,L"Software\\Valve\\Steam",L"RunningAppID",RRF_RT_REG_DWORD,nullptr,&v,&z)!=ERROR_SUCCESS||v!=1850570)return true;
        if(ms<=0)return false;
        MSG m;PeekMessageW(&m,nullptr,0,0,PM_NOREMOVE);   // Windows would call the window "not responding"
        Sleep(100);ms-=100;}}
}
