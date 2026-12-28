#include "runtime.h"
#include "board.h"
#include "body.h"
#include "environment.h"
#include "groupreplay.h"
#include "hotload_host.h"
#include "lostcargo.h"
#include "othervehicles.h"
#include "serverinfo.h"
#include "../common/utf8.h"
#include "../common/random.h"
#include "../common/hash.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif

const diag::Host* diagnosticHost=nullptr;
std::string error;
std::mutex lifecycle;
void checksum(uint8_t* b,size_t n) {
    const uint32_t h=common::fnv1a32Masked(b,n,120,4);
    for(unsigned i=0;i<4;++i)b[120+i]=uint8_t(h>>(8*i));
}
void checksum(ds::Bytes& b) {checksum(b.data(),b.size());}
// No config-specified write paths. All writes are exclusive files beside config.
void safePath(const std::filesystem::path& p) {
    if(!p.is_absolute()) throw std::runtime_error("absolute config path required");
    for(auto q=p;!q.empty();q=q.parent_path()) {
#ifdef _WIN32
        auto attr=GetFileAttributesW(q.c_str());
        if(attr!=INVALID_FILE_ATTRIBUTES && (attr&FILE_ATTRIBUTE_REPARSE_POINT)) throw std::runtime_error("reparse path refused");
#else
        if(std::filesystem::is_symlink(std::filesystem::symlink_status(q))) throw std::runtime_error("symlink path refused");
#endif
        if(q==q.parent_path()) break;
    }
    if(std::filesystem::exists(p)&&std::filesystem::hard_link_count(p)!=1) throw std::runtime_error("hard-linked config/log refused");
}
std::string readConfig(const std::filesystem::path& p,size_t most) {
    safePath(p);
#ifdef _WIN32
    // Another program may be renaming or writing the file this instant (a command file put in place): an open that does not
    // share, or one failed try, threw out of the tick and the proxy then ended the game (2026-11-30).
    HANDLE f=INVALID_HANDLE_VALUE;
    for(int tries=0;tries<5&&f==INVALID_HANDLE_VALUE;++tries){
        if(tries)Sleep(2);
        f=CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f==INVALID_HANDLE_VALUE&&GetLastError()!=ERROR_SHARING_VIOLATION&&GetLastError()!=ERROR_ACCESS_DENIED)break;
    }
    if(f==INVALID_HANDLE_VALUE) throw std::runtime_error("cannot read mod config");
    std::string s(most+1,'\0');DWORD n=0;BOOL ok=ReadFile(f,s.data(),DWORD(s.size()),&n,nullptr);CloseHandle(f);
    if(!ok||n>most) throw std::runtime_error("config read/size failure");
    s.resize(n);return s;
#else
    std::ifstream f(p);std::string s((std::istreambuf_iterator<char>(f)),{});
    if(!f || s.size()>most) throw std::runtime_error("config read/size failure");
    return s;
#endif
}
uint64_t nonce() {return common::random64();}   // the system's generator; throws when it gives nothing
uint32_t currentThread() {
#ifdef _WIN32
    return GetCurrentThreadId();
#else
    return uint32_t(syscall(SYS_gettid));
#endif
}
// Process-lifetime pad state shared with the proxy's input-thread wrapper; never destroyed with a Runtime.

PadShared padShared;
// One of the mod's own keys (like, ping): held by the player (focused window only), or by a running pad script, so an
// unattended test presses it like any other scripted key.
std::atomic<bool> chatTyping{false};   // text is being typed: letters are not the mod's keys (chat.h)
std::atomic<unsigned> flyingKey{0};      // building from the air: its own key, the only one of the mod's that counts then (0: not flying)
std::atomic<unsigned> listKey{0};     // the job finder is open and takes what is typed: only its own key counts, or its search for "box" would ping (B) and open the quick chat (X)
std::atomic<bool> digitsNow{false};   // the quick chat is open: a digit picks a line, also where somebody put a key of ours on it
std::atomic<unsigned> writesNow{0};   // the job finder (1) or the editor (2) takes letters: a key of ours that somebody put on a letter is that letter then
std::atomic<bool> talkingNow{false};    // somebody of a job speaks to him: the script's keys are the mod's then too
std::atomic<bool> spectatingNow{false}; // spectating another player: mod hotkeys are held back (spectate.h)
std::atomic<bool> menuOpenNow{false};   // the debug menu (F7) has the keyboard: the mod's own keys are held back
// A debug-menu Press (debugmenu.h): one of the mod's keys held for the player from..until (ms), read like a held key.
std::atomic<unsigned> menuKey{0};std::atomic<uint64_t> menuKeyFrom{0},menuKeyUntil{0};
bool rawKeyDown(unsigned vk) {
    if(mod::marker::keyDown(vk))return true;
    if(!vk||!padShared.enabled.load(std::memory_order_acquire))return false;
    std::lock_guard<std::mutex> l(padShared.lock);mod::pad::Gamepad g;mod::pad::Keys k;
    if(!padShared.player.sample(mod::nowMs(),g,&k))return false;
    for(size_t i=0;i<k.count;++i)if(k.vk[i]==vk)return true;
    return false;
}
// One of the mod's own keys, by the code it usually has: read from where the player put it (ownkeys.h).
bool ownKey(unsigned vk) {
    if(vk&&vk==menuKey.load(std::memory_order_acquire)){const uint64_t now=mod::nowMs();if(now>=menuKeyFrom.load()&&now<menuKeyUntil.load())return true;}
    return rawKeyDown(common::ownkeys::physical(vk));
}
bool modKey(unsigned vk) {
#ifndef MUTANT_CHAT_KEYS
    if(chatTyping.load(std::memory_order_relaxed))return false;
#endif
#ifndef MOD_MUTANT_SPECTATE_KEYS
    if(spectatingNow.load(std::memory_order_relaxed))return false;
#endif
    if(menuOpenNow.load(std::memory_order_relaxed))return false;
    // Building from the air has the whole keyboard: only its own key counts (live ow1: K kept a thing and began to record a line as well).
    if(const unsigned own=flyingKey.load(std::memory_order_relaxed);own&&vk!=own)return false;
    if(const unsigned own=listKey.load(std::memory_order_relaxed);own&&vk!=own)return false;
    if(digitsNow.load(std::memory_order_relaxed)){const unsigned on=common::ownkeys::physical(vk);if(on>='0'&&on<='9')return false;}
    if(writesNow.load(std::memory_order_relaxed)){const unsigned on=common::ownkeys::physical(vk);if(on!=vk&&((on>='0'&&on<='9')||(on>='A'&&on<='Z')))return false;}
    return ownKey(vk);
}


// Deliberately no static Runtime destructor: Windows process detach is under
// loader lock. Explicit shutdown owns cleanup; process exit lets the OS reclaim.
Runtime* runtime=nullptr;
#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime

using namespace mod_runtime;

extern "C" {
// The proxy hosts file IO so save redirection never moves player diagnostics.
// diag::HostBind: the name follows the Host layout, so a proxy of another layout finds nothing to bind.
MOD_API void mod_diag_bind2(const diag::Host* host) {diagnosticHost=host;}
#ifdef MOD_FAKE_NETWORK
// Test-only datagram boundary. Production DLLs never export these functions.
// Move the fake player (game axes, z up; rotation row-major) and enter the world; menu=1 returns to the main menu.
MOD_API uint32_t mod_test_thread_id() {return currentThread();}
MOD_API uint64_t mod_test_frame_caller() {return mod::dispatch::FixtureSites.framePattern+16;}
MOD_API const char* mod_test_run_stamp() {static std::string stamp=mod::runStamp();return stamp.c_str();}
MOD_API void mod_test_set_event(int on) {std::lock_guard<std::mutex> lock(lifecycle);if(runtime)runtime->fakeEvent=on!=0;}
// A feature (its name in the tick: "tickRoute", "controls") throws on its next tick; and the mod log made unwritable. Both
// must cost that feature (or nothing) and never the mod (test_feature_faults.py).
MOD_API void mod_test_fault_feature(const char* name) {std::lock_guard<std::mutex> lock(lifecycle);if(runtime&&name){std::lock_guard<std::timed_mutex> g(runtime->mutex);runtime->faultFeature=name;}}
MOD_API void mod_test_break_log() {std::lock_guard<std::mutex> lock(lifecycle);if(runtime){std::lock_guard<std::timed_mutex> g(runtime->mutex);runtime->breakLogForTest();}}
// A feature refused to start (the health table, modstatus.h): the status screen and the notice show it. why "" takes the refusal back.
MOD_API void mod_test_health_unavailable(const char* key,const char* why) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;if(why&&*why)runtime->health.unavailable(key,why,mod::nowMs());else runtime->health.available(key,mod::nowMs());}
MOD_API void mod_test_set_ui_flags(uint64_t flags) {std::lock_guard<std::mutex> lock(lifecycle);if(runtime)runtime->fakeUiFlags=flags;}
MOD_API void mod_test_set_photo(int on) {std::lock_guard<std::mutex> lock(lifecycle);if(runtime)runtime->fakePhotoMode=on!=0;}
// Fake construction state, read back by test_ziplines_world.py; production exports none of these.
MOD_API void mod_test_zipline(unsigned slot,const char* online,unsigned owner,unsigned level,double x,unsigned state){
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    r.fakeZips.put(slot,online?online:"",owner,level,x,state);
}
MOD_API unsigned mod_test_zipline_level(unsigned slot){
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    auto* z=r.fakeZips.find(mod::ziplines::Sandbox::record(slot));return z?z->level:0;
}
MOD_API int mod_test_zipline_link(unsigned from,unsigned to){
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    auto* z=r.fakeZips.find(mod::ziplines::Sandbox::record(from));if(!z)return 0;
    return std::find(z->links.begin(),z->links.end(),mod::ziplines::Sandbox::record(to))!=z->links.end();
}
// Delivery board in the fake world: one standard order (state, resource cargo count) in a fake mission table.
MOD_API void mod_test_board(int state,int cases) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    if(!r.fake||cases<0||cases>64)return;
    r.fake->mutate([&]{auto& m=*r.fake;auto b=m.base;m.boardSystem=b+0xd000;
        m.put<uint64_t>(0xd108,b+0xd200);m.put<int32_t>(0xd200,1);m.put<uint64_t>(0xd208,b+0xd400);
        std::memset(m.data.data()+0xd400,0,0xa0);m.put<uint64_t>(0xd400,b+0xd600);m.put<uint16_t>(0xd42c,uint16_t(state));m.put<uint64_t>(0xd438,0xab);
        m.put<uint8_t>(0xd646,2);m.put<uint32_t>(0xd640,12);m.put<uint32_t>(0xd430,1u<<9);
        m.put<int32_t>(0xd6c0,1);m.put<uint64_t>(0xd6c8,b+0xd800);m.put<uint64_t>(0xd800,b+0xd900);m.put<int32_t>(0xd970,4);m.put<uint16_t>(0xd968,226);
        m.put<int32_t>(0xd6d0,cases);m.put<uint64_t>(0xd6d8,b+0xda00);
        for(int i=0;i<cases;++i)m.put<uint64_t>(0xda00+8*i,b+0xdd00);
        m.put<uint64_t>(0xdd20,b+0xde00);m.put<uint8_t>(0xde3e,2);});
}
// Test mode in the fake world: the porter's state (dead, caught by BTs), his status block's two gauges (value, maximum)
// and the crates asked for; take_crate removes one, as a pick-up would.
// Fake-world struggle state; the real reader/writer guards are exercised by rescue_test.cpp.
MOD_API void mod_test_struggle(int active,float progress) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    r.fakeStruggle.reset();if(active){auto next=mod::rescue::assisted(progress,100,25,1);
        if(next)r.fakeStruggle=mod::rescue::Struggle{1,1,progress,*next,100};}}
MOD_API float mod_test_struggle_progress() {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return -1;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    return r.fakeStruggle?r.fakeStruggle->before:-1;}
MOD_API void mod_test_set_vitals(int dead,int caught) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    r.fakeVitals=mod::vitals::State{true,dead!=0,caught!=0,false};r.fakeVitalsSet=true;}
// Deliveries made together in the fake world: one order of the fake mission system (state 1 available, 4 under way,
// 16 completed), its number, its cases (rows while under way) and whether it is premium.
MOD_API void mod_test_set_order(uint64_t id,unsigned number,unsigned cases,unsigned state,int premium) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    mod::orders::Order o;o.id=id;o.state=uint16_t(state);o.result=state==mod::together::SuccessState?mod::orders::Completed:state==mod::orders::Progress?2:1;o.detail=2;
    bool found=false;for(auto& e:r.fakeOrders)if(e.id==id){e=o;found=true;}if(!found)r.fakeOrders.push_back(o);
    r.fakeUnits.erase(std::remove_if(r.fakeUnits.begin(),r.fakeUnits.end(),[&](const mod::orders::Unit& u){return u.mission==id;}),r.fakeUnits.end());
    if(state==mod::orders::Progress)for(unsigned i=0;i<cases;++i){mod::orders::Unit u;u.mission=id;u.unit=uint8_t(i);u.state=mod::orders::NotDelivered;r.fakeUnits.push_back(u);}
    r.fakeFacts[id]=mod::together::Facts{premium?mod::together::PremiumFlag:0u,uint16_t(number)};}
// The fake porter calls out (the shout key held) while on is set.
// Jobs in the fake world: the game's state flags the job runner reads (ui.h bits: 3 PrivateRoom, 13 GameOver, 15 BossBattle, 16 AfterBeatBoss).
MOD_API void mod_test_set_job_flags(uint64_t flags,int known) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;runtime->fakeJobFlags=flags;runtime->fakeJobFlagsKnown=known!=0;}
// A catcher fight for the job runner's boss trap in the fake world: 1 runs, 0 none, -1 not read.
MOD_API void mod_test_set_job_fight(int on) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;runtime->fakeJobFight=on;}
// The fake world's arena for a titan or whale trap (bosstrap.h Sandbox): 1 the world loaded (v 0/1), 2 another world
// (a load: the fight's actor gone), 3 the boss's life (percent), 4 the fight runs (0/1), 5 a fight can start (0/1),
// 6 the polls a load takes, 7 a load can be asked (0/1), 8 the arena's look lags the job's (1: the Game Over flag unseen).
static void fakeArenaOp(mod::bosstrap::Sandbox& a,int op,double v){
    switch(op){case 1:a.loaded=v!=0;break;case 2:a.worldChange();break;case 3:a.life=float(v);break;case 4:a.fight=v!=0;break;case 5:a.spawnable=v!=0;break;case 6:a.pollsToLoad=unsigned(v);break;case 7:a.loadable=v!=0;break;case 8:a.late=v!=0;break;default:break;}}
MOD_API void mod_test_arena_trap(int op,double v) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    for(size_t i=0;i<2;++i)fakeArenaOp(r.fakeArena(i),op,v);}   // both bosses' arenas (one world)
// The same for one boss's arena (0 titan, 1 whale): its life, its fight, ...
MOD_API void mod_test_arena_trap_boss(int boss,int op,double v) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||boss<0||boss>1)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    fakeArenaOp(r.fakeArena(size_t(boss)),op,v);}
MOD_API void mod_test_set_call(int on) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeCall=on!=0;}
// The fake porter's Odradek scan (group_scan): his scan counter (pulse; -1 unreadable), the scanner's range (0: unknown) and
// what the scan found, `count` rows of five numbers: kind (1 a BT, 2 cargo), x, y, z (the core's State axes, y up), and a
// seed for the BT's UUID (its sixteen bytes seed*16+i) or the cargo's item hash.
MOD_API void mod_test_scan(long long pulse,unsigned range,const double* rows,unsigned count) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    if(pulse<0)r.fakeScanPulse.reset();else r.fakeScanPulse=uint32_t(pulse);r.fakeScanRange=uint16_t(range);r.fakeScanFound.clear();
    for(unsigned i=0;i<count&&rows;++i){const double* w=rows+5*i;mod::groupscan::Found f;f.kind=ds::broadcast::ScanMarkKind(uint8_t(w[0]));f.at={w[1],w[2],w[3]};
        const uint32_t seed=uint32_t(w[4]);
        if(f.kind==ds::broadcast::ScanMarkKind::Bt)for(unsigned j=0;j<16;++j)f.id[j]=uint8_t(seed*16+j);else std::memcpy(f.id.data(),&seed,4);
        r.fakeScanFound.push_back(f);}}
MOD_API void mod_test_set_gauges(float blood,float bloodMax,float stamina,float staminaMax) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!runtime->fake)return;auto* f=runtime->fake.get();
    f->mutate([&]{f->put<float>(0xf800+mod::testmode::BloodValue,blood);f->put<float>(0xf800+mod::testmode::BloodMax,bloodMax);
        f->put<float>(0xf800+mod::testmode::StaminaValue,stamina);f->put<float>(0xf800+mod::testmode::StaminaMax,staminaMax);});}
MOD_API void mod_test_set_battery(float value,float maximum){
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!runtime->fake)return;auto* f=runtime->fake.get();
    f->mutate([&]{f->put<uint64_t>(0x6000+mod::testmode::EntityBattery,f->base+0xa000);
        f->put<float>(0xa000+mod::testmode::BatteryValue,value);f->put<float>(0xa000+mod::testmode::BatteryMax,maximum);});}
MOD_API float mod_test_battery(){
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!runtime->fake)return -1;auto* f=runtime->fake.get();float value=0;
    f->mutate([&]{std::memcpy(&value,f->data.data()+0xa000+mod::testmode::BatteryValue,4);});return value;}
MOD_API void mod_test_gauges(float* four) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!runtime->fake||!four)return;auto* f=runtime->fake.get();
    f->mutate([&]{for(int i=0;i<4;++i){uint64_t at=0xf800+(i==0?mod::testmode::BloodValue:i==1?mod::testmode::BloodMax:i==2?mod::testmode::StaminaValue:mod::testmode::StaminaMax);std::memcpy(&four[i],f->data.data()+at,4);}});}
// The fake dialogue's body, as UTF-8 for ASCII text (other characters as '?'); returns its length.
MOD_API unsigned mod_test_dialog_body(char* out,unsigned cap){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    unsigned n=0;for(char16_t c:r.fakeDialogBody){if(n+1<cap)out[n]=c<0x80?char(c):'?';++n;}if(cap)out[std::min(n,cap-1)]=0;return n;}
MOD_API unsigned mod_test_map(char* out,unsigned cap){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    std::ostringstream o;if(r.mapBoard){mod::mapicons::Board::Picture p;r.mapBoard->read(p);for(uint32_t i=0;i<p.count;++i)o<<p.icons[i].x<<","<<p.icons[i].y<<","<<p.icons[i].z<<","<<p.icons[i].area<<";";}
    auto s=o.str();unsigned n=unsigned(s.size());if(cap){std::memcpy(out,s.data(),std::min(n,cap-1));out[std::min(n,cap-1)]=0;}return n;}
// Map markers shared in the fake world: the user-marker block ("x,y,z,group,point[,s];...": s = the mod's own fingerprinted
// place; "none": no block, as in a menu), the porter's area, and the others' pins as the map would draw them ("x,y,z,area,label;").
MOD_API int mod_test_set_user_markers(const char* spec){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!spec)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    if(std::string(spec)=="none"){r.fakeUserMarkers.reset();return 1;}
    std::vector<mod::marker::Record> v(mod::marker::Records);for(unsigned i=0;i<v.size();++i)v[i].index=i;
    std::istringstream in(spec);std::string one;unsigned i=0;
    while(std::getline(in,one,';')&&i<v.size()){if(one.empty())continue;std::istringstream f(one);std::string x,y,z,g,p,mark;
        if(!std::getline(f,x,',')||!std::getline(f,y,',')||!std::getline(f,z,',')||!std::getline(f,g,',')||!std::getline(f,p,','))return 0;
        std::getline(f,mark,',');
        auto& m=v[i];m.used=true;m.id=100+i;m.group=uint8_t(std::stoul(g));m.point=uint8_t(std::stoul(p));
        if(mark=="s")m.position=mod::marker::stamp({std::stod(x),std::stod(y),std::stod(z)});else m.position={std::stof(x),std::stof(y),std::stof(z)};++i;}
    r.fakeUserMarkers=std::move(v);return 1;}
MOD_API void mod_test_set_area(unsigned area){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeArea=area;}
MOD_API unsigned mod_test_pins(char* out,unsigned cap){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    std::ostringstream o;mod::mapicons::Board::Picture p;r.pinsBoard().read(p);
    for(uint32_t i=0;i<p.count;++i){o<<p.icons[i].x<<","<<p.icons[i].y<<","<<p.icons[i].z<<","<<p.icons[i].area<<",";for(const char16_t* c=p.icons[i].name;*c;++c)o<<(*c<0x80?char(*c):'?');o<<";";}
    auto s=o.str();unsigned n=unsigned(s.size());if(cap){std::memcpy(out,s.data(),std::min(n,cap-1));out[std::min(n,cap-1)]=0;}return n;}
MOD_API unsigned mod_test_telop(char* out,unsigned cap){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    unsigned n=0;for(char16_t c:r.fakeTelop){if(n+1<cap)out[n]=c<0x80?char(c):'?';++n;}if(cap)out[std::min(n,cap-1)]=0;return n;}
MOD_API int mod_test_camera_pose(double* position,float* rotation){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!runtime->sampler||!runtime->fake||!position||!rotation)return 0;
    auto& r=*runtime;auto p=mod::puppet::readEntityPose(*r.sampler,r.fake->base+0xa000);if(!p.available||!p.coherent)return 0;
    memcpy(position,p.position.data(),24);memcpy(rotation,p.rotation.data(),36);return 1;}
MOD_API void mod_test_set_camera_pose(const double* position,const float* rotation){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!runtime->fake||!position||!rotation)return;
    runtime->fake->setEntityPose(0xa000,position,rotation);}
MOD_API int mod_test_spectate_watch(uint64_t relay_id,const char* name){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    return r.spectateWatch(relay_id,name?std::string(name):std::string())?1:0;}
MOD_API void mod_test_spectate_stop(){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    r.spectateStop("api");}
MOD_API void mod_test_dialog_answer(unsigned row) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeDialogAnswer=row;}
MOD_API int mod_test_take_crate(unsigned index) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    if(index>=r.fakeDrops.size())return 0;
    r.fakeDrops.erase(r.fakeDrops.begin()+index);return 1;}
// What the fake porter shows of his gear (bit 0 the backpack, bit 1 the wrist cuff) and what he carries (the
// coop-partner --carry form, "hash[:slot[:count]],..." or "none").
// Vehicles in the fake world (parked.h): the porter rides `entity` (0: on foot) of `kind` standing at `position` (game
// axes); a copy's entity rides that copy. mod_test_parked lists the copies made: "id,entity,kind,x,y,z;" each.
MOD_API void mod_test_set_ride(uint64_t entity,int kind,const double* position) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    bool copy=false;for(auto& c:r.fakeCopies)if(entity&&c.entity==entity){copy=true;c.used=true;}   // the game marks a vehicle driven
    if(entity&&!copy&&position){auto& w=r.fakeOwn[entity];w.kind=uint8_t(kind);w.look={0,71};w.at.position={position[0],position[1],position[2]};}
    r.fakeRiding=entity;}
MOD_API unsigned mod_test_parked(char* out,unsigned cap){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    std::ostringstream o;for(auto& c:r.fakeCopies)o<<c.id<<","<<c.entity<<","<<int(c.kind)<<","<<c.at.position[0]<<","<<c.at.position[1]<<","<<c.at.position[2]<<";";
    auto t=o.str();unsigned n=unsigned(t.size());if(cap){std::memcpy(out,t.data(),std::min(n,cap-1));out[std::min(n,cap-1)]=0;}return n;}
MOD_API void mod_test_set_held(unsigned wire) {std::lock_guard<std::mutex> lock(lifecycle);if(runtime)runtime->fakeHands=wire;}
MOD_API unsigned mod_test_held_props() {std::lock_guard<std::mutex> lock(lifecycle);return runtime?unsigned(runtime->fakeHandProps.load()):0;}
MOD_API void mod_test_set_gear(unsigned shown) {std::lock_guard<std::mutex> lock(lifecycle);if(runtime)runtime->fakeGear=shown;}
MOD_API int mod_test_set_carry(const char* spec) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!spec)return 0;
    auto summary=mod::carry::parseSpec(spec);if(!summary)return 0;
    auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeCarried=*summary;return 1;
}
// The fake porter's load for cargo handed over: "hash[,hash...]" (a trailing "o": an order's case), "none" for nothing.
// "hash gCASE" is his own gear of that case type, kind 0, or kind K with "kK" after it (live PCCs and ladders are 1); "@SLOT" after any item puts it in that carrier slot (then
// the carrier is readable, the others in slot 1).
MOD_API int mod_test_hand_set(const char* spec) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!spec)return 0;
    std::vector<mod::cargo::Record> load;std::map<uint32_t,uint8_t> slots;std::string all(spec);uint32_t index=1;
    if(all!="none"){std::istringstream in(all);std::string item;
        while(std::getline(in,item,',')){
            mod::cargo::Record x;x.index=index++;x.state=uint32_t(mod::cargo::OnPorter)<<8|mod::cargo::SharedKind;
            try{
                if(auto at=item.find('@');at!=std::string::npos){slots[x.index]=uint8_t(std::stoul(item.substr(at+1)));item.resize(at);}
                uint8_t kind=mod::cargo::KindNormal;
                if(auto k=item.find('k');k!=std::string::npos){kind=uint8_t(std::stoul(item.substr(k+1)));item.resize(k);}
                if(auto g=item.find('g');g!=std::string::npos){x.state=uint32_t(mod::cargo::OnPorter)<<8|kind;x.caseType=uint8_t(std::stoul(item.substr(g+1)));item.resize(g);}
                if(!item.empty()&&item.back()=='o'){x.mission=77;item.pop_back();}
                x.hash=uint32_t(std::stoul(item));}catch(const std::exception&){return 0;}
            if(!x.hash)return 0;
            load.push_back(x);}}
    auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeHand=load;r.fakeHandSlots=slots;return 1;
}
// The fake porter's cargo for the case ledger (case_ledger): "add HASH ground X Y Z" (game axes), "add HASH carried", "pick HASH",
// "drop HASH", "reload" (new slot handles, as after a load), "clear". 1 when it was done.
MOD_API int mod_test_cases(const char* command) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!command)return 0;
    auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);return r.fakeLedgerCommand(command);
}
// The camera the fake HUD projects with, for a held ping key: its place (game axes) and rotation (3 x 3, rows); a null
// place: none.
MOD_API int mod_test_set_camera(const double* at,const float* rows) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;
    auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    if(!at||!rows){r.fakeCamera.reset();return 1;}
    mod::hudmarkers::Camera c;for(int i=0;i<3;++i)c.at[size_t(i)]=at[i];for(int i=0;i<9;++i)c.rot[size_t(i)]=rows[i];r.fakeCamera=c;return 1;
}
// The fake porter's own carriers for loads onto his vehicles: "id,type,x,y,z,slot[,full];..." (type 2 cart, 3 truck,
// 4 bike; full: the game loads nothing onto it), "none" for none.
MOD_API int mod_test_load_set(const char* spec) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!spec)return 0;
    std::vector<mod::vehicleload::Carrier> all;std::set<uint32_t> full;std::string text(spec);
    if(text!="none"){std::istringstream in(text);std::string one;
        while(std::getline(in,one,';')){
            std::istringstream f(one);std::string v;std::vector<std::string> parts;while(std::getline(f,v,','))parts.push_back(v);
            if(parts.size()<6||parts.size()>7)return 0;
            mod::vehicleload::Carrier c;
            try{c.id=uint32_t(std::stoul(parts[0]));c.type=uint32_t(std::stoul(parts[1]));for(int i=0;i<3;++i)c.at[size_t(i)]=std::stod(parts[size_t(2+i)]);c.slot=uint8_t(std::stoul(parts[5]));}
            catch(const std::exception&){return 0;}
            c.placed=true;c.slots={c.slot};all.push_back(c);if(parts.size()==7&&parts[6]=="full")full.insert(c.id);}}
    auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeCarriers=all;r.fakeFull=full;return 1;
}
// The fake porter rides a vehicle of `kind` (ds::Truck 2...) at `offset` from him (game axes), 0: on foot.
MOD_API void mod_test_set_ride_offset(int kind,double dx,double dy,double dz) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    r.fakeRide.kind=uint8_t(kind);r.fakeRide.offset={dx,dy,dz};
}
MOD_API void mod_test_set_pose(const double* position,const float* rotation,int menu) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!runtime->fake)return;
    auto* f=runtime->fake.get();
    f->mutate([&]{f->pose(position[0],position[1],position[2],rotation);if(menu)f->menu();else f->game();});
}
// The fake world's vehicles (others_vehicles, passenger.h): this porter drives a vehicle of `kind` (0: on foot) under
// him; the ground the game's placement finds (NaN: none) and the cliff beyond which it finds none; a roof a held
// porter cannot pass down through while above it (NaN: none).
MOD_API void mod_test_set_ride_kind(int kind) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    r.fakeRideKind=uint8_t(kind);if(!kind)r.localVehicle.riding=false;}
MOD_API void mod_test_set_spawn_needs_promote(int on) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    r.fakeSpawnNeedsPromote=on!=0;}
MOD_API void mod_test_seed_fake_copy(const char* id,int kind,int withEntity) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime||!id)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    const uint64_t a=(r.fakeNextEntity+=0x1000);mod::parked::Place p;p.position={10,20,30};
    r.fakeCopies.push_back({id,a,withEntity?a:0,uint8_t(kind),p,false});}
MOD_API void mod_test_set_ground(double z,double cliffX) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    r.fakeGround=z;r.fakeCliffX=cliffX;}
MOD_API void mod_test_set_roof(double z) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeRoof=z;}
MOD_API void mod_test_set_rest(int part) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);   // the part of the rest state that runs; -1: he does not rest
    r.fakeRest=part<0?std::nullopt:std::optional<uint8_t>(uint8_t(part));}
MOD_API void mod_test_set_save(int job) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;runtime->fakeSaveJob.store(job);}   // a prepared save capture job (1) or none (0)
// The test is the relay socket (crowd.h). One datagram from the relay for the client, and the client's
// next datagram for the relay (returns its size, 0 when there is nothing).
MOD_API void mod_test_relay_deliver(const unsigned char* bytes,unsigned size) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;
    auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    if(r.crowd&&bytes){++r.relayIn;r.crowd->receive(bytes,size,mod::nowMs());}
}
MOD_API unsigned mod_test_relay_drain(unsigned char* bytes,unsigned capacity) {
    std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;
    auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    while(!r.relayOutgoing.empty()){
        auto d=std::move(r.relayOutgoing.front());r.relayOutgoing.pop_front();
        if(d.empty()||d.size()>capacity)continue;
        memcpy(bytes,d.data(),d.size());return unsigned(d.size());
    }
    return 0;
}
// The fake world's structures for group_materials (groupsupply.h Sandbox): add one, put materials or repairs in as this
// porter, wear it, and read it back (level, durability, levels queued, then own, net and repair counts: 21 numbers).
MOD_API void mod_test_supply_add(int64_t key,int owner,unsigned level,unsigned top,const int32_t* need,float durability){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    mod::groupsupply::Set n{};for(int k=0;k<mod::groupsupply::Kinds;++k)n[size_t(k)]=need[k];r.fakeSupply.add(key,uint8_t(owner),level,top,n,durability);}
MOD_API int mod_test_supply_put(int64_t key,int repair,const int32_t* counts){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    mod::groupsupply::Set c{};for(int k=0;k<mod::groupsupply::Kinds;++k)c[size_t(k)]=counts[k];return repair?r.fakeSupply.repairHere(key,c):r.fakeSupply.deliver(key,c);}
MOD_API int mod_test_supply_wear(int64_t key,float durability){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);return r.fakeSupply.wear(key,durability);}
MOD_API int mod_test_supply_state(int64_t key,double* out){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    auto* t=r.fakeSupply.find(key);if(!t)return 0;out[0]=t->s.level;out[1]=t->s.durability;out[2]=r.fakeSupply.levelUps;
    for(int k=0;k<mod::groupsupply::Kinds;++k){out[3+k]=t->s.own[size_t(k)];out[9+k]=t->s.net[size_t(k)];out[15+k]=t->s.repair[size_t(k)];}return 1;}
// The fake world's BTs (fights.h Sandbox): a catcher fight that starts or ends by itself, this porter's own hits, gazers.
// The fake world's MULEs (worldmules.h Herd): one put at a place (game axes; standing or down), and where one is now.
MOD_API void mod_test_mule(uint64_t key,double x,double y,double z,int standing){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeHerd.set(key,{x,y,z},standing!=0);}
MOD_API int mod_test_mule_at(uint64_t key,double* out){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    auto at=r.fakeHerd.at(key);if(!at)return 0;for(int i=0;i<3;++i)out[i]=(*at)[size_t(i)];return 1;}
// The fake world's world-MULE authority (worldmules.h, group_enemy_authority) for the herd's MULE `key`: out = followed, holder (a
// player id, 0 nobody), epoch, asleep, handled, puppet steps, herd sleeps, herd wakes. 0 when the herd has no such MULE.
MOD_API int mod_test_world(uint64_t key,uint64_t* out){std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return 0;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
    if(!r.fakeHerd.at(key))return 0;for(int i=0;i<8;++i)out[i]=0;
    r.testWorldMule(key,out);
    out[3]=r.fakeHerd.asleep(key)?1:0;out[6]=r.fakeHerd.sleeps;out[7]=r.fakeHerd.wakes;return 1;}
MOD_API void mod_test_bts_start(unsigned catchers) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBts.start(catchers);}
MOD_API void mod_test_bts_hit(unsigned ordinal,float percent) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBts.hit(ordinal,percent);}
MOD_API void mod_test_bts_end(int cleared) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBts.end(cleared!=0);}
MOD_API void mod_test_bts_gazer(uint64_t key,float life) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBts.gazer(key,life);}
MOD_API void mod_test_bts_kill(uint64_t key) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBts.kill(key);}
MOD_API float mod_test_bts_gazer_life(uint64_t key) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return -1;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);return r.fakeBts.life(key);}
// The fake world's story bosses (storyboss.h Sandbox): BT, human, or unknown boss, hits, stagger, boss position.
MOD_API void mod_test_boss_start(unsigned kind,unsigned parts,int hasStagger) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBoss.start(uint8_t(kind),parts,true,hasStagger!=0);}
MOD_API void mod_test_boss_start_unknown(const char* reason) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBoss.startUnknown(reason?reason:"unknown boss");}
MOD_API void mod_test_boss_hit(unsigned part,float percent) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBoss.hit(part,percent);}
MOD_API void mod_test_boss_stagger(unsigned part,float percent) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBoss.addStagger(part,percent);}
MOD_API void mod_test_boss_end(int defeated) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBoss.end(defeated!=0);}
MOD_API void mod_test_boss_pos(double x,double y,double z) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBoss.setBossPos({x,y,z});}
MOD_API void mod_test_boss_dead(int dead) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBoss.dead=dead!=0;}
MOD_API void mod_test_boss_replay(int replay) {std::lock_guard<std::mutex> lock(lifecycle);if(!runtime)return;auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);r.fakeBoss.isReplay=replay!=0;}
#endif
int mod_pad(mod_pad_state* s) {
    if(!s||s->size!=sizeof(mod_pad_state))return -1;
    const uint32_t size=s->size;*s={};s->size=size;
    if(!padShared.enabled.load(std::memory_order_acquire))return 0;
    ++padShared.calls;
    // The game's input thread must never wait: skip this poll when a script is being swapped in.
    std::unique_lock<std::mutex> l(padShared.lock,std::try_to_lock);if(!l)return 0;
    mod::pad::Gamepad g;mod::pad::Keys k;if(!padShared.player.sample(mod::nowMs(),g,&k))return 0;
    // While a watch runs the script's input is the mod's, not the game's (spectate.h ScriptedHold).
    padShared.spectateHold.filter(spectatingNow.load(std::memory_order_relaxed)||talkingNow.load(std::memory_order_relaxed),g,k);
    s->buttons=g.buttons;s->left_trigger=g.leftTrigger;s->right_trigger=g.rightTrigger;s->lx=g.lx;s->ly=g.ly;s->rx=g.rx;s->ry=g.ry;
    static_assert(sizeof s->keys==mod::pad::MaxKeys,"key slots");
    memcpy(s->keys,k.vk,sizeof s->keys);s->key_count=k.count;s->mouse_buttons=k.mouseButtons;s->mouse_x=k.mouseX;s->mouse_y=k.mouseY;
    s->mouse_wheel=k.wheel;s->wheel_seq=k.wheel?k.wheelStep:0;
    s->pointer=k.point?1:0;s->pointer_x=k.point?k.pointX:0;s->pointer_y=k.point?k.pointY:0;
    ++padShared.active;return 1;
}
int mod_init(const char* path) {
    std::lock_guard<std::mutex> lock(lifecycle);
    try {if(runtime) throw std::runtime_error("mod already initialized");if(!path) throw std::runtime_error("null config path");auto r=std::make_unique<Runtime>();r->init(unicode::path(path));runtime=r.release();error.clear();return 1;}
    catch(const std::exception& e) {error=e.what();std::cerr<<"mod_init FAILED: "<<error<<'\n';return 0;}
}
int mod_tick(double dt) {
    std::lock_guard<std::mutex> lock(lifecycle);
    if(!runtime || !std::isfinite(dt)||dt<0||dt>1) {error="invalid tick or uninitialized mod";return 0;}
    auto& r=*runtime;
    if(r.config.selfTick||r.config.gameThread) {   // the mod ticks itself; an external tick is a validated no-op, never a second tick source
        std::lock_guard<std::timed_mutex> guard(r.mutex);
        if(r.failed) {error=r.failure;return 0;}
        return 1;
    }
    std::string err;
    if(!r.tickOnce(err)) {error=err;return 0;}
    return 1;
}
namespace {
// What goes on in every frame of the game, whether the mod's main step is due in it or not. The step runs 20 times a second: on a computer that draws
// fewer frames than that every frame has one, and nothing here would move if it were left to the frames between them.
bool everyFrame(Runtime& r){
    ++r.framesSeen;
    try{
        try{r.moversFrame();}catch(const std::exception& e){r.noteLimited("movers-frame",10000,std::string("MOVES stopped: ")+e.what());}   // first: whoever stands on something that moves is shown on it
        try{r.picksFrame();}catch(const std::exception& e){r.noteLimited("picks-frame",10000,std::string("PICKS stopped: ")+e.what());}
        try{r.raidFrame();}catch(const std::exception& e){r.noteLimited("raid-frame",10000,std::string("RAID stopped: ")+e.what());}
        try{r.peopleFrame();}catch(const std::exception& e){r.noteLimited("people-frame",10000,std::string("PEOPLE stopped: ")+e.what());}
        r.movePassenger();r.moveCarried();r.ridersFrame();r.peopleSeats();r.othersFrame();r.charactersFrame();r.selfViewFrame();r.menuFigureFrame();r.packLooksFrame();r.applySpectateFrame();r.flycamFrame();r.placesFrame();r.groupMenuFrame();r.askFrame();r.wildFrame();r.enemyAnimFrame();r.animCopyFrame();r.btProbeFrame();return r.sampleControls();}catch(...){return false;}
}
}
int mod_game_thread_frame(const mod_game_thread_context* context) {
    std::unique_lock<std::mutex> lock(lifecycle,std::try_to_lock);if(!lock)return 0;
    if(!runtime||!context)return 0;
    auto& r=*runtime;
    if(!r.config.gameThread||!r.dispatchVerified||!r.gameGate.accept(*context,currentThread()))return 0;
    if(r.failed)return 0;
    try{r.sampleCutscene(mod::cutscene::Callback::Frame);
        {std::unique_lock<std::timed_mutex> guard(r.mutex,std::try_to_lock);if(guard)r.tickCutvote(mod::nowMs());}
    }catch(...){return 0;}
    return everyFrame(r)?1:0;
}
int mod_game_thread_tick(const mod_game_thread_context* context) {
    // A hook must never wait for bootstrap or shutdown to release lifecycle.
    std::unique_lock<std::mutex> lock(lifecycle,std::try_to_lock);if(!lock)return 0;
    if(!runtime||!context)return -1;
    auto& r=*runtime;
    if(!r.config.gameThread||!r.dispatchVerified)return -1;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
    // Independently attest the actual stack; C ABI fields alone are not proof.
    void* raw[32]{};auto count=CaptureStackBackTrace(0,32,raw,nullptr);uint64_t frames[32]{};
    for(unsigned i=0;i<count;++i)frames[i]=reinterpret_cast<uint64_t>(raw[i]);
    uint64_t size=0;for(auto section:r.sampler->sections)size=std::max(size,r.sampler->base.offset(section.address)+section.size);
    if(!mod::dispatch::frameStack(frames,count,r.sampler->base,size)){
        // The proxy already matched this stack: a mod that rejects every one of them never ticks. Said once, with the places seen.
        if(++r.gameRejected==200&&!r.gameGate.thread())try{
            std::string m="STALL the game-thread callback was rejected 200 times, the mod is not running: stack";
            for(unsigned i=0,n=0;i<count&&n<8;++i)if(frames[i]>=r.sampler->base&&r.sampler->base.offset(frames[i])<size){char t[24];std::snprintf(t,sizeof t," 0x%llx",(unsigned long long)r.sampler->base.offset(frames[i]));m+=t;++n;}
            r.note((m+"\n").c_str());}catch(...){}
        return 0;}
#endif
    if(!r.gameGate.accept(*context,currentThread())){++r.gameRejected;return 0;}
    std::string err;
    if(!r.tickOnce(err,true)) {
        std::lock_guard<std::timed_mutex> guard(r.mutex);r.failed=true;r.failure=err;r.running=false;error=err;
        try{r.note(err.c_str());}catch(...){}return -1;
    }
    everyFrame(r);
    return 1;
}
void mod_shutdown() {std::lock_guard<std::mutex> lock(lifecycle);auto* r=runtime;runtime=nullptr;delete r;mod::setFastTimers(false);}
const char* mod_last_error() {
    thread_local std::string copy;
    std::lock_guard<std::mutex> lock(lifecycle);
    if(runtime) {std::lock_guard<std::timed_mutex> guard(runtime->mutex);copy=runtime->discovery&&runtime->discovery->failed()?"read-only discovery failed; inspect discovery JSONL and debug output":runtime->failed?runtime->failure:error;} else copy=error;
    return copy.c_str();
}
unsigned mod_status(char* out,unsigned cap) {
    std::lock_guard<std::mutex> lock(lifecycle);std::string s="{}";
    if(runtime && runtime->discovery) {
        s=std::string("{\"discovery\":true,\"failed\":")+(runtime->discovery->failed()?"true":"false")+"}";
    } else if(runtime) {auto& r=*runtime;std::lock_guard<std::timed_mutex> guard(r.mutex);
        std::ostringstream o;o<<"{\"failed\":"<<(r.failed?"true":"false")<<",\"stopped_features\":"<<r.stoppedFeatures.size()<<",\"log_dropped\":"<<r.logDropped()<<",\"self_tick\":{\"enabled\":"<<(r.config.selfTick?"true":"false")<<",\"ticks\":"<<r.ticks<<"},\"pose\":{\"available\":"<<(r.poseAvailable?"true":"false")<<",\"reason\":\""<<r.poseReason<<"\"}";
        o<<",\"game_thread\":{\"enabled\":"<<(r.config.gameThread?"true":"false")<<",\"verified\":"<<(r.dispatchVerified?"true":"false")<<",\"thread_id\":"<<r.gameGate.thread()<<",\"rejected\":"<<r.gameRejected<<",\"frames\":"<<r.framesSeen.load()<<"},\"puppet\":{\"enabled\":"<<(r.puppet?"true":"false")<<",\"stage\":\""<<(r.puppet?r.puppet->stage():"disabled")<<"\",\"actor\":"<<(r.puppet?r.puppet->actor():0)<<"}";
        o<<",\"pad\":{\"enabled\":"<<(r.config.virtualPad?"true":"false")<<",\"running\":"<<(r.padRunning?"true":"false")<<",\"calls\":"<<padShared.calls.load()<<",\"active_calls\":"<<padShared.active.load()<<"}";
        o<<",\"event\":"<<(r.inEvent?"true":"false");
        {mod::others::Counters k;if(r.others)k=r.others->counters();
         o<<",\"others\":{\"on\":"<<(r.others?"true":"false")<<",\"mode\":\""<<"broadcast"<<"\",\"near\":"<<(r.others?r.others->size():0)<<",\"connected\":"<<(r.others?r.others->connected():0)
          <<",\"bodies\":"<<(r.otherBodies?r.otherBodies->made():0)<<",\"shown\":"<<(r.otherBodies?r.otherBodies->driving():0)<<",\"removes\":"<<(r.otherBodies?r.otherBodies->removes():0)<<",\"troubled\":"<<(r.otherBodies?r.otherBodies->troubled():0)
          <<",\"sent\":"<<k.sent<<",\"received\":"<<k.received<<",\"accepted\":"<<k.accepted<<",\"refused\":"<<k.refused<<",\"unknown\":"<<k.unknown<<",\"malformed\":"<<k.malformed<<"}";
         o<<",\"own_look\":{\"on\":"<<(r.ownLook?"true":"false")<<",\"remembered\":"<<(r.ownLook&&r.ownLook->mine().valid?"true":"false")<<",\"restores\":"<<(r.ownLook?r.ownLook->counters().restores:0)
          <<",\"writes\":"<<(r.ownLook?r.ownLook->counters().writes:0)<<",\"gave_up\":"<<(r.ownLook?r.ownLook->counters().gaveUp:0)<<",\"snapshots\":"<<(r.ownLook?r.ownLook->counters().snapshots:0)<<"}";
         o<<",\"death_pose\":{\"on\":"<<(r.config.othersDeathPose?"true":"false")<<",\"collapses\":"<<r.deathPose.collapses()<<",\"respawns\":"<<r.deathPose.respawns()<<",\"stages\":{";
         {bool first=true;for(const auto& [id,st]:r.deathPose.stages()){o<<(first?"":",")<<"\""<<id<<"\":\""<<mod::deathpose::stageName(st)<<"\"";first=false;}}
         o<<"},\"actions\":{";
#ifdef MOD_FAKE_NETWORK
         if(r.otherBodies){bool first=true;for(auto id:r.otherBodies->keys()){auto e=r.otherBodies->entity(id);auto it=r.fakeOtherActions.find(e);if(it!=r.fakeOtherActions.end()){o<<(first?"":",")<<"\""<<id<<"\":"<<it->second;first=false;}}}
#endif
         o<<"}}";
         {auto nowMs=mod::nowMs();
          o<<",\"photo_mode\":{\"paused\":"<<(r.photoGuard.paused()?"true":"false")<<",\"grace\":"<<(r.photoGuard.inGrace(nowMs)?"true":"false")
           <<",\"pauses\":"<<r.photoGuard.pauses()<<",\"frozen\":"<<r.photoGuard.frozen()<<",\"kept_pause\":"<<r.photoGuard.keptPause()<<",\"kept_grace\":"<<r.photoGuard.keptGrace()<<"}";}
         o<<",\"labels_shown\":"<<(r.nameTags?r.nameTags->shown():0);
         // What is shown on the bodies: gear copies and case meshes that exist now, in all and per key (0: the partner).
         o<<",\"gear_shown\":{\"pieces\":"<<(r.gears?r.gears->made():0)<<",\"by\":{";
         if(r.gears){bool first=true;for(auto key:r.gears->keys()){o<<(first?"":",")<<"\""<<key<<"\":"<<r.gears->made(key);first=false;}}
         o<<"},\"sets\":"<<k.gear<<"},\"cases_shown\":{\"cases\":"<<(r.stacks?r.stacks->shown():0)<<",\"by\":{";
         if(r.stacks){bool first=true;for(auto key:r.stacks->keys()){o<<(first?"":",")<<"\""<<key<<"\":"<<r.stacks->shown(key);first=false;}}
         o<<"},\"sets\":"<<k.carried<<",\"dropped_events\":"<<k.events<<"}";}
        {mod::fights::Counters k;if(r.fights)k=r.fights->counters();auto role=r.fights?r.fights->role():mod::fights::Role::None;
         o<<",\"fights\":{\"on\":"<<(r.fights?"true":"false")<<",\"role\":\""<<(role==mod::fights::Role::Owner?"owner":role==mod::fights::Role::Visitor?"visitor":"none")
          <<"\",\"owner\":"<<(r.fights?r.fights->owner():0)<<",\"fight\":"<<(r.fights?r.fights->fight():0)<<",\"joined\":"<<(r.fights&&r.fights->joined()?"true":"false")
          <<",\"shown\":"<<(r.fights&&r.fights->shown()?"true":"false")<<",\"visitors\":"<<(r.crowd?unsigned(r.crowd->client().visitors()):0u)
          <<",\"hosted\":"<<k.hosted<<",\"visits\":"<<k.joined<<",\"released\":"<<k.released<<",\"states\":"<<k.states<<",\"reports\":"<<k.reports
          <<",\"states_taken\":"<<k.statesTaken<<",\"reports_taken\":"<<k.reportsTaken<<",\"damage_applied\":"<<k.damageApplied<<",\"gazers_applied\":"<<k.gazersApplied
          <<",\"kills_taken\":"<<k.killsTaken<<",\"kills_refused\":"<<k.killsRefused<<",\"own_first\":"<<k.ownFirst<<",\"commands\":"<<k.commands<<",\"writes\":"<<k.writes<<",\"sent_back\":"<<k.sentBack<<",\"catch_defeats\":"<<k.catchDefeats<<",\"catch_annihilates\":"<<k.catchAnnihilates<<"}";}
        {mod::storyboss::Counters k;if(r.storyBoss)k=r.storyBoss->counters();auto role=r.storyBoss?r.storyBoss->role():mod::storyboss::Role::None;
         o<<",\"group_bosses\":{\"on\":"<<(r.storyBoss?"true":"false")<<",\"replays\":"<<(r.config.groupBossReplays?"true":"false")
          <<",\"higgs\":"<<(r.config.groupBossHiggs?"true":"false")<<",\"cliff\":"<<(r.config.groupBossCliff?"true":"false")
          <<",\"higgs_unit_rva\":"<<r.config.groupBossHiggsUnitRva<<",\"cliff_unit_rva\":"<<r.config.groupBossCliffUnitRva
          <<",\"role\":\""<<(role==mod::storyboss::Role::Owner?"owner":role==mod::storyboss::Role::Visitor?"visitor":"none")
          <<"\",\"owner\":"<<(r.storyBoss?r.storyBoss->owner():0)<<",\"fight\":"<<(r.storyBoss?r.storyBoss->fight():0)<<",\"kind\":"<<(r.storyBoss?unsigned(r.storyBoss->kind()):0u)
          <<",\"joined\":"<<(r.storyBoss&&r.storyBoss->joined()?"true":"false")<<",\"visitors\":"<<(r.crowd?unsigned(r.crowd->client().visitors()):0u)
          <<",\"hosted\":"<<k.hosted<<",\"visits\":"<<k.joined<<",\"released\":"<<k.released<<",\"states\":"<<k.states<<",\"reports\":"<<k.reports
          <<",\"states_taken\":"<<k.statesTaken<<",\"reports_taken\":"<<k.reportsTaken<<",\"damage_applied\":"<<k.damageApplied<<",\"stagger_applied\":"<<k.staggerApplied
          <<",\"writes\":"<<k.writes<<",\"mirror_writes\":"<<k.mirrorWrites<<",\"mirror_skipped_rate\":"<<k.mirrorSkippedRate<<",\"mirror_skipped_threshold\":"<<k.mirrorSkippedThreshold
          <<",\"hand_offs_sent\":"<<k.handOffsSent<<",\"hand_offs_taken\":"<<k.handOffsTaken<<",\"merges\":"<<k.merges
          <<",\"refused_unknown\":"<<k.refusedUnknown<<",\"start_waits\":"<<k.startWaits<<",\"kind_mismatch\":"<<k.kindMismatch<<",\"phase_mismatch\":"<<k.phaseMismatch<<",\"misreads\":"<<k.misreads<<",\"malformed\":"<<k.malformed<<",\"finishes\":"<<k.finishes<<",\"finish_failed\":"<<k.finishFailed<<",\"catch_defeats\":"<<k.catchDefeats<<",\"catch_annihilates\":"<<k.catchAnnihilates<<"}";}
        o<<",\"route\":{\"on\":"<<(r.routeRun?"true":"false")<<",\"state\":\""<<(r.routeRun?mod::route::phaseName(r.routeRun->phase()):"none")<<"\",\"elapsed_ms\":"<<(r.routeRun?r.routeRun->elapsed():0)
         <<",\"progress_m\":"<<(r.routeRun?r.routeRun->progress():0)<<",\"outside_m\":"<<(r.routeRun?r.routeRun->outside():0)<<",\"reason\":\""<<(r.routeRun?r.routeRun->reason():std::string())
         <<"\",\"recording\":"<<(r.routeRecorder.on()?"true":"false")<<",\"recorded_samples\":"<<r.routeRecorder.samples()
         <<",\"together\":"<<(r.routeRun&&r.routeRun->together()?"true":"false")<<",\"held\":"<<(r.routeRun&&r.routeRun->held()?"true":"false")
         <<",\"together_from\":\""<<Runtime::routeJson(r.routeTogetherFrom)<<"\"}";
        o<<",\"bossstate_sample_ms\":"<<r.bossStateSampled<<",\"bossstate\":"<<r.bossStateJson;
        o<<",\"godmode\":"<<r.godmodeJson;
        o<<",\"achievements\":"<<r.achievementsJson();
        o<<",\"job\":"<<(r.jobGlue?r.jobGlue->statusJson():std::string("{\"on\":false,\"state\":\"off\"}"))<<",\"people\":"<<r.peopleStatus()<<",\"party\":"<<r.partyStatus();
        o<<r.arenaStatusJson();   // the active driver (the titan's first) and both
        o<<",\"job_caption\":{\"up\":"<<(r.jobCaption.up()?"true":"false")<<",\"shows\":"<<r.fakeJobShows<<",\"hides\":"<<r.fakeJobHides<<"}";
        o<<",\"strandbox\":"<<r.strandboxStatus();
        o<<",\"job_board\":"<<r.jobBoardStatus();
        o<<",\"test_mode\":{\"on\":"<<(r.config.testMode.on?"true":"false")<<",\"sets\":"<<r.testSets<<",\"crates\":"<<r.testCrates<<",\"refused\":"<<r.testRefused
         <<",\"on_ground\":"<<r.testDropper.onGround()<<",\"blood_writes\":"<<r.testBloodWrites<<",\"stamina_writes\":"<<r.testStaminaWrites<<",\"battery_writes\":"<<r.testBatteryWrites<<",\"gauges\":\""<<r.testGaugeWhy<<"\""
         <<",\"keep\":{\"stamina\":"<<(r.testStamina?"true":"false")<<",\"blood\":"<<(r.testBlood?"true":"false")<<",\"battery\":"<<(r.testBattery?"true":"false")<<"}"
         <<",\"menu\":{\"ready\":"<<(r.debugMenu?"true":"false")<<",\"open\":"<<(r.debugMenu&&r.debugMenu->open()?"true":"false")<<",\"opens\":"<<(r.debugMenu?r.debugMenu->opens():0)<<",\"switches\":"<<(r.debugMenu?r.debugMenu->switches():0)<<",\"selected\":"<<(r.debugMenu?r.debugMenu->selected():0)<<"}}";
        o<<",\"debug_menu\":{\"on\":"<<(mod::debugmenu::enabled(r.config)?"true":"false")<<",\"ready\":"<<(r.debugPanel?"true":"false")<<",\"open\":"<<(r.debugPanel&&r.debugPanel->isOpen()?"true":"false")
         <<",\"level\":"<<(r.debugPanel?r.debugPanel->level():0)<<",\"category\":"<<(r.debugPanel?r.debugPanel->category():0)<<",\"action\":"<<(r.debugPanel?r.debugPanel->action():0)
         <<",\"runs\":"<<(r.debugPanel?r.debugPanel->runs():0)<<",\"refused\":"<<(r.debugPanel?r.debugPanel->refused():0)<<",\"draws\":"<<(r.debugPanel?r.debugPanel->draws():0)
         <<",\"posted\":"<<r.commandInbox.posted()<<",\"taken\":"<<r.commandInbox.taken()<<",\"queued\":"<<r.commandInbox.size()<<"}";
        {mod::chat::Link::Counters k;if(r.chatLink)k=r.chatLink->counters();
         o<<",\"chat\":{\"ready\":"<<(r.chatBox?"true":"false")<<",\"on\":"<<(k.on?"true":"false")<<",\"typing\":"<<(r.chatBox&&r.chatBox->typing()?"true":"false")<<",\"reads\":"<<k.reads<<",\"sent\":"<<k.sent<<",\"refused\":"<<k.refused<<",\"received\":"<<k.received<<"}";}
        o<<",\"quick_chat\":{\"on\":"<<(r.quickWheel?"true":"false")<<",\"open\":"<<(r.quickWheel&&r.quickWheel->open()?"true":"false")<<",\"selected\":"<<(r.quickWheel?r.quickWheel->selected():0)
         <<",\"sent\":"<<r.quickChatSent<<",\"signals_sent\":"<<r.quickChatSignalsSent<<",\"signals_shown\":"<<r.quickChatSignalsShown<<",\"active_bubbles\":"<<r.quickBubbles.shown(mod::nowMs())<<"}";
        {mod::mapicons::Link::Counters k;if(r.mapLink)k=r.mapLink->counters();auto s=mod::mapicons::stats();
         o<<",\"player_map\":{\"ready\":"<<(r.mapLink?"true":"false")<<",\"on\":"<<(k.on?"true":"false")<<",\"reads\":"<<k.reads<<",\"shown\":"<<k.shown<<",\"area\":"<<r.gameArea<<",\"updates\":"<<s.updates<<",\"taken\":"<<s.taken<<",\"refused\":"<<s.refused<<",\"shown_area\":"<<s.shownArea<<",\"mode\":"<<s.mode<<"}";}
        {mod::groupmarkers::Link::Counters k;if(r.pinsLink)k=r.pinsLink->counters();
         o<<",\"group_markers\":{\"ready\":"<<(r.pinsLink?"true":"false")<<",\"hooked\":"<<(r.pinsHooked?"true":"false")<<",\"on\":"<<(k.on?"true":"false")<<",\"own\":"<<r.pinsMine<<",\"reads\":"<<k.reads<<",\"said\":"<<k.posts<<",\"refused\":"<<k.refused<<",\"shown\":"<<k.shown<<",\"players\":"<<k.players<<"}";}
        {auto s=mod::serverworld::stats();o<<",\"server_world\":{\"on\":"<<(r.serverWorld?"true":"false")<<",\"listed\":"<<(r.serverWorld?r.serverWorld->listed():0)<<",\"reads\":"<<(r.serverWorldLink?r.serverWorldLink->reads():0)<<",\"asked\":"<<s.asked<<",\"refused\":"<<s.refused<<",\"loads\":"<<s.loads<<",\"saves\":"<<s.saves<<",\"left_out\":"<<s.leftOut<<"}";}
        o<<",\"server_info\":{\"ready\":"<<(r.infoScreen?"true":"false")<<",\"open\":"<<(r.infoScreen&&r.infoScreen->open()?"true":"false")<<",\"opens\":"<<(r.infoScreen?r.infoScreen->opens():0)
         <<",\"page\":"<<(r.infoScreen?r.infoScreen->page():0)<<",\"pages\":"<<(r.infoScreen?r.infoScreen->pageCount():0)<<",\"answered\":"<<(r.infoScreen&&r.infoScreen->answered()?"true":"false")<<"}";
        o<<",\"travel\":{\"on\":"<<(r.config.travel?"true":"false")<<",\"server_on\":"<<(r.travelAnswer.read&&r.travelAnswer.on?"true":"false")<<",\"players\":"<<r.travelAnswer.players.size()
         <<",\"menu\":"<<(r.travelMenu&&r.travelMenu->active()?"true":"false")<<",\"stage\":"<<(r.travelMover?int(r.travelMover->stage()):0)<<"}";
        o<<",\"parked_vehicles\":{\"on\":"<<(r.parkedCourier?"true":"false")<<",\"reads\":"<<r.parkedReads<<",\"listed\":"<<(r.parkedPlan?r.parkedPlan->listed():0)
         <<",\"copies\":"<<(r.parkedPlan?r.parkedPlan->copies():0)<<",\"parked_here\":"<<(r.parkedPlan?r.parkedPlan->parkedHere():0)<<",\"made\":"<<r.parkedMade<<",\"removed\":"<<r.parkedRemoved
         <<",\"parks\":"<<r.parkedParks<<",\"takes\":"<<r.parkedTakes<<",\"backs\":"<<r.parkedBacks<<",\"lost\":"<<(r.parkedCourier?r.parkedCourier->lost():0)<<"}";
        {auto safe=[](const std::string& t){std::string s;for(unsigned char ch:t)if(ch>=0x20&&ch<0x7f&&ch!='"'&&ch!='\\')s.push_back(char(ch));return s;};
         std::string stage;if(!r.driveSlots.empty())stage=safe(r.driveSlots.begin()->second.stageNote);
         o<<",\"vehicle_drive\":{\"apply\":"<<(r.config.vehicleDriveApply?"true":"false")
          <<",\"parked_ready\":"<<(r.parkedApi?"true":"false")<<",\"drive_ready\":"<<(r.driveApi?"true":"false")
          <<",\"said\":"<<r.driveSaid<<",\"unread\":"<<r.driveUnread<<",\"heard\":"<<r.driveHeard<<",\"refused\":"<<r.driveRefused
          <<",\"followers\":"<<r.driveSlots.size()<<",\"spawns\":"<<r.driveSpawns<<",\"spawn_refusals\":"<<r.driveSpawnRefusals
          <<",\"would_attach\":"<<r.driveWouldAttach<<",\"attached\":"<<r.driveAttaches<<",\"detached\":"<<r.driveDetaches
          <<",\"velocity_sets\":"<<r.driveSets<<",\"teleports\":"<<r.driveTeleports<<",\"stage\":\""<<stage<<"\"}";}
        o<<",\"vehicle_tackle\":"<<r.vehicleTackleStatusJson();
        {auto safe=[](const std::string& t){std::string s;for(unsigned char ch:t)if(ch>=0x20&&ch<0x7f&&ch!='"'&&ch!='\\')s.push_back(char(ch));return s;};
         o<<",\"spectate\":{\"on\":"<<(r.config.spectate?"true":"false")<<",\"ready\":"<<(r.spectator?"true":"false")
          <<",\"active\":"<<(r.spectator&&r.spectator->active()?"true":"false")
          <<",\"input_held\":"<<(r.spectator&&r.spectator->inputHeld()?"true":"false")
          <<",\"target\":"<<(r.spectator?r.spectator->target():0)
          <<",\"target_body\":"<<(r.spectator?r.spectator->targetBody():0)
          <<",\"target_name\":\""<<(r.spectator?safe(r.spectator->targetName()):std::string())<<"\""
          <<",\"writes\":"<<(r.spectator?r.spectator->writes():0)
          <<",\"starts\":"<<(r.spectator?r.spectator->starts():0)
          <<",\"stops\":"<<(r.spectator?r.spectator->stops():0)
          <<",\"refusals\":"<<(r.spectator?r.spectator->refusals():0)
          <<",\"camera_overridden\":"<<(r.spectator&&r.spectator->cameraOverridden()?"true":"false")
          <<",\"last_reason\":\""<<(r.spectator?safe(r.spectator->lastReason()):std::string())<<"\""
          // The camera-stack route: which route shows the watch, the pushed camera, the stack as last read on the game
          // thread (depth, top camera entity), pushes/pops and why a push was refused.
          <<",\"stack_ready\":"<<(r.spectateStackApi.available()?"true":"false")
          <<",\"route\":\""<<(r.spectator?r.spectator->route():"")<<"\""
          <<",\"pushed\":"<<(r.spectator&&r.spectator->pushed().held()?"true":"false")
          <<",\"camera\":"<<(r.spectator?r.spectator->cameraEntity():0)
          <<",\"stack_depth\":"<<(r.spectator?r.spectator->pushed().depth():0)
          <<",\"stack_top\":"<<(r.spectator?r.spectator->pushed().top():0)
          <<",\"pushes\":"<<(r.spectator?r.spectator->pushed().pushes():0)
          <<",\"pops\":"<<(r.spectator?r.spectator->pushed().pops():0)
          <<",\"pop_skipped\":"<<(r.spectator?r.spectator->pushed().popSkipped():0)
          <<",\"retargets\":"<<(r.spectator?r.spectator->retargets():0)
          <<",\"push_refusal\":\""<<(r.spectator?safe(r.spectator->pushRefusal()):std::string())<<"\"}";}
        o<<",\"free_build\":\""<<mod::freebuild::label(r.freeBuild)<<"\"";
        o<<",\"received_structures\":{\"on\":"<<(r.receivedOn?"true":"false")<<",\"answers\":\""<<mod::received::label(r.receivedEarly)<<"\",\"built\":"<<r.receivedBuilder.changed()<<",\"skipped\":"<<r.receivedBuilder.skipped()<<"}";
        {mod::strand::Poller::Counters k;if(r.strandPoller)k=r.strandPoller->counters();
         o<<",\"strand\":{\"on\":"<<(r.strandPoller?"true":"false")<<",\"reads\":"<<k.reads<<",\"answers\":"<<k.answers<<",\"failures\":"<<k.failures<<",\"told\":"<<k.told
          <<",\"known\":"<<k.known<<",\"refused\":"<<(k.refused?"true":"false")<<",\"pending\":"<<(r.notices?r.notices->pending():0)
          <<",\"offer_old\":\""<<(r.strandPoller?r.strandPoller->offerOld():std::string())<<"\"}";}
        {mod::hudmarkers::Board::Picture hud;r.pingBoard().read(hud);
         o<<",\"group_pings\":{\"on\":"<<(r.config.groupPings&&r.crowd?"true":"false")<<",\"pings_sent\":"<<r.groupPingsSent<<",\"pings_shown\":"<<r.groupPingsShown
          <<",\"likes_sent\":"<<r.groupLikesSent<<",\"likes_given\":"<<r.groupLikesGiven<<",\"aimed\":"<<r.groupPingsAimed<<",\"hud\":[";
         for(uint32_t i=0;i<hud.count;++i)o<<(i?",":"")<<"{\"id\":"<<hud.marks[i].id<<",\"at\":["<<hud.marks[i].x<<","<<hud.marks[i].y<<","<<hud.marks[i].z<<"]}";
         o<<"]}";}
        o<<",\"group_scan\":{\"on\":"<<(r.config.groupScan&&r.crowd?"true":"false")<<",\"sent\":"<<r.groupScansSent<<",\"told\":"<<r.groupScansTold
         <<",\"shown\":"<<(r.groupScans?r.groupScans->shown(mod::nowMs()):0)<<",\"hud_marks\":"<<r.scanMarksNoted
         <<",\"last_sent\":{\"bts\":"<<r.groupScanLast[0]<<",\"cargo\":"<<r.groupScanLast[1]<<",\"range\":"<<r.groupScanLast[2]<<"}}";
        {mod::hudmarkers::Board::Picture help;r.helpBoard().read(help);
         o<<",\"group_help\":[";
         for(uint32_t i=0;i<help.count;++i)o<<(i?",":"")<<"{\"id\":"<<help.marks[i].id<<",\"tag\":"<<(help.marks[i].id>>48)<<",\"at\":["<<help.marks[i].x<<","<<help.marks[i].y<<","<<help.marks[i].z<<"]}";
         o<<"]";}
        o<<",\"group_signals\":{\"on\":"<<(r.config.groupSignals&&r.crowd?"true":"false")<<",\"told\":"<<r.groupSignalsTold<<",\"dropped\":"<<r.groupWatch.dropped()
         <<",\"watched\":"<<r.groupWatch.watched()<<",\"voices\":"<<r.groupVoices<<",\"gauges\":["<<unsigned(r.groupGauges.first)<<","<<unsigned(r.groupGauges.second)<<"],\"voiced\":[";
        for(size_t i=0;i<r.groupVoiced.size();++i)o<<(i?",":"")<<r.groupVoiced[i];
        o<<"]}";
        o<<",\"handover_prompt\":{\"on\":"<<(r.config.groupHandover&&r.config.handoverPrompt?"true":"false")
         <<",\"showing\":"<<(r.handPrompt.showing()?"true":"false")<<",\"last_refusal\":"<<json::Value(r.handPrompt.lastRefusal()).dump()<<"}";
        {mod::handover::Desk::Counts k;if(r.handDesk)k=r.handDesk->counts();
         o<<",\"group_handover\":{\"on\":"<<(r.handDesk?"true":"false")<<",\"offered\":"<<k.offered<<",\"handed\":"<<k.handed<<",\"kept\":"<<k.kept<<",\"received\":"<<k.received
          <<",\"restored\":"<<k.restored<<",\"refused\":"<<k.refused<<",\"dropped\":"<<k.dropped<<",\"under_way\":\""<<(r.handDesk?r.handDesk->describe():std::string())<<"\"";
#ifdef MOD_FAKE_NETWORK
         auto both=r.fakeHand;both.insert(both.end(),r.fakeLedger.begin(),r.fakeLedger.end());
         o<<",\"load\":[";bool first=true;for(auto& x:both)if(mod::cargo::location(x)==mod::cargo::OnPorter){o<<(first?"":",")<<x.hash;first=false;}
         o<<"],\"ground\":[";first=true;for(auto& x:both)if(mod::cargo::location(x)==mod::cargo::InWorld){o<<(first?"":",")<<x.hash;first=false;}
         o<<"]";
#endif
         o<<"}";}
        o<<",\"story_state\":"<<r.storyStateDocument().dump();   // the group story state (../world/storystate.h), read now
        {o<<",\"group_cases\":{\"on\":"<<(r.caseCore?"true":"false")<<",\"account\":\""<<r.caseAccount<<"\",\"mapped\":"<<(r.caseCore?r.caseCore->mapped():0)
          <<",\"sent\":"<<r.caseCount.sent<<",\"fed\":"<<r.caseCount.fed<<",\"created\":"<<r.caseCount.created<<",\"added\":"<<r.caseCount.added
          <<",\"deleted\":"<<r.caseCount.deleted<<",\"unapplied\":"<<r.caseCount.unapplied<<",\"notices\":"<<r.caseCount.notices<<",\"failed\":"<<r.caseCount.failed<<",\"vetoes\":"<<r.caseCount.vetoes<<",\"moves\":"<<r.caseCount.moves
          <<",\"setlife\":"<<r.caseCount.setlife<<",\"setamount\":"<<r.caseCount.setamount<<",\"arrived\":"<<r.caseCount.arrived<<",\"pokes_sent\":"<<r.casePokesSent<<",\"pokes_heard\":"<<r.casePokesGot<<",\"poked_reads\":"<<(r.caseCourier?r.caseCourier->pokedReads():0);
#ifdef MOD_FAKE_NETWORK
         o<<",\"records\":[";bool first=true;
         for(auto& x:r.fakeLedger){o<<(first?"":",")<<"{\"hash\":"<<x.hash<<",\"index\":"<<x.index<<",\"slot\":"<<x.slot<<",\"mission\":"<<x.mission<<",\"unit\":"<<unsigned(x.unit)<<",\"carried\":"<<(mod::cargo::location(x)==mod::cargo::OnPorter&&x.carrier==mod::cargo::CarrierPlayer?"true":"false")<<",\"carrier\":"<<unsigned(x.carrier)<<",\"carrier_id\":"<<x.carrierId
                                   <<",\"origin\":\""<<mod::worldcargo::id(x.origin)<<"\",\"at\":["<<x.position[0]<<","<<x.position[1]<<","<<x.position[2]<<"],\"life\":["<<x.life[0]<<","<<x.life[1]<<"],\"amount\":"<<x.amount
                                   <<",\"case\":\""<<(r.caseCore?r.caseCore->caseOf(x.slot):std::string())<<"\"}";first=false;}
         o<<"]";
#endif
         o<<"}";}
        {auto ascii=[](const std::u16string& n){std::string t;for(auto ch:n)t+=(ch>=0x20&&ch<0x7f&&ch!='"'&&ch!='\\')?char(ch):'?';return t;};
         o<<",\"status_screen\":{\"on\":"<<(r.config.statusScreen?"true":"false")<<",\"key\":"<<r.config.statusKey<<",\"open\":"<<(r.statusScreen.open?"true":"false")<<",\"page\":"<<r.statusScreen.page
          <<",\"pages\":"<<r.statusPages.size()<<",\"rows\":[";
         bool first=true;if(r.statusPanel)for(auto& t:r.statusPanel->shown())if(!t.empty()){o<<(first?"":",")<<"\""<<ascii(t)<<"\"";first=false;}
         o<<"]}";}
        o<<",\"health\":"<<r.health.json(mod::nowMs());   // the feature health table (modstatus.h): state, reason, since, failures, what it does now
        o<<",\"features_off\":"<<r.featuresOff.json();   // what this build's game functions turned off, and why (featureoff.h)
        {   // The story cases' markers and pins (casemarkers.h, config case_markers): what is drawn, with its label.
            auto text=[](const std::u16string& w){std::string s;for(char16_t c:w)s.push_back(c>=0x20&&c<0x7f&&c!='"'&&c!='\\'?char(c):'?');return s;};
            o<<",\"case_markers\":{\"on\":"<<(r.config.caseMarkers&&r.caseCore?"true":"false")<<",\"marks\":[";
            for(size_t i=0;i<r.caseMarksNow.size();++i)o<<(i?",":"")<<"{\"key\":"<<r.caseMarksNow[i].key<<",\"at\":["<<r.caseMarksNow[i].at[0]<<","<<r.caseMarksNow[i].at[1]<<","<<r.caseMarksNow[i].at[2]<<"],\"label\":\""<<text(r.caseMarksNow[i].label)<<"\"}";
            o<<"],\"pins\":[";
            for(size_t i=0;i<r.casePinsNow.size();++i)o<<(i?",":"")<<"{\"key\":"<<r.casePinsNow[i].key<<",\"at\":["<<r.casePinsNow[i].at[0]<<","<<r.casePinsNow[i].at[1]<<","<<r.casePinsNow[i].at[2]<<"],\"area\":"<<r.casePinsNow[i].area<<",\"label\":\""<<text(r.casePinsNow[i].label)<<"\"}";
            o<<"],\"friends\":[";
            for(size_t i=0;i<r.caseFriendNames.size();++i)o<<(i?",":"")<<"{\"key\":"<<r.caseFriendNames[i].key<<",\"label\":\""<<text(r.caseFriendNames[i].name)<<"\"}";
            o<<"]}";}
        {auto& k=r.wearCount;
         o<<",\"group_wear\":{\"on\":"<<(r.config.groupWear&&r.wearApi?"true":"false")<<",\"said\":"<<k.said<<",\"heard\":"<<k.heard<<",\"set\":"<<k.set<<",\"held\":"<<k.held<<"}";}
        {mod::vehicleload::Desk::Counts k;if(r.loadDesk)k=r.loadDesk->counts();
         o<<",\"group_load\":{\"on\":"<<(r.loadDesk?"true":"false")<<",\"offered\":"<<k.offered<<",\"handed\":"<<k.handed<<",\"kept\":"<<k.kept<<",\"restored\":"<<k.restored
          <<",\"refused\":"<<k.refused<<",\"accepted\":"<<k.accepted<<",\"received\":"<<k.received<<",\"loaded\":"<<k.loaded<<",\"beside\":"<<k.beside
          <<",\"under_way\":\""<<(r.loadDesk?r.loadDesk->describe():std::string())<<"\"";
#ifdef MOD_FAKE_NETWORK
         auto both=r.fakeHand;both.insert(both.end(),r.fakeLedger.begin(),r.fakeLedger.end());
         o<<",\"onto\":[";bool first=true;for(auto& x:both){auto f=r.fakeOnto.find(x.index);if(f!=r.fakeOnto.end()){o<<(first?"":",")<<"["<<x.hash<<","<<f->second<<"]";first=false;}}
         o<<"]";
#endif
         o<<"}";}
        {auto& k=r.supplyCount;
         o<<",\"group_materials\":{\"on\":"<<(r.config.groupMaterials&&r.supplyApi?"true":"false")<<",\"said\":"<<k.said<<",\"heard\":"<<k.heard<<",\"given\":"<<k.given
          <<",\"repaired\":"<<k.repaired<<",\"level_ups\":"<<k.levelUps<<",\"credits\":"<<k.credits<<",\"players\":"<<r.supply.parties()<<"}";}
        {auto& k=r.rideCount;auto v3=[](const std::array<double,3>& a){std::ostringstream x;x<<std::setprecision(9)<<"["<<a[0]<<","<<a[1]<<","<<a[2]<<"]";return x.str();};
         o<<",\"rider\":{\"riding\":"<<(r.rider.riding()?"true":"false")<<",\"seated\":"<<(r.riderSeated?"true":"false")<<",\"place\":"<<r.riderPlace<<",\"vehicle_type\":"<<r.riderType
          <<",\"place_seat\":"<<(r.heldSeat?"true":"false")<<",\"seated_count\":"<<k.seated<<",\"stood\":"<<k.stood<<",\"reseats\":"<<k.reseats<<",\"set_downs\":"<<k.setDowns
          <<",\"set_down_tries\":"<<k.setDownTries<<",\"last_resorts\":"<<k.lastResorts<<",\"set_down_at\":"<<v3(k.setDownAt)<<",\"kept_out\":"<<k.keptOut
          <<",\"pushes\":"<<k.pushes<<",\"push_refused\":"<<k.pushRefused<<",\"porter\":"<<v3(r.riderHere)<<",\"vehicles\":"<<(r.fleet?r.fleet->size():0);
#ifdef MOD_FAKE_NETWORK
         o<<",\"fake_is_vehicle\":"<<(r.fakeIsVehicle?"true":"false")<<",\"fake_vehicle_type\":"<<r.fakeVehicleType<<",\"fake_pack_flags\":"<<int(r.fakePackFlags)<<",\"fake_states\":"<<r.fakeStates<<",\"fake_rest\":"<<(r.fakeRest?int(*r.fakeRest):-1)<<",\"fake_legs\":"<<r.fakeLegs<<",\"fake_not_solid\":"<<r.fakeNotSolid.size()<<",\"fake_mover\":"<<int(r.fakeMover)<<",\"fake_vehicles\":"<<r.fakeVehicles.size();
#endif
         o<<"}";}
        {const auto cn=r.collide?r.collide->counters():mod::collide::Counters{};
         o<<",\"collision\":{\"on\":"<<(r.config.othersCollision&&r.collideApi?"true":"false")<<",\"made\":"<<(r.collide?r.collide->made():0)<<",\"in_world\":"<<(r.collide?r.collide->inWorld():0)
          <<",\"standing_m\":"<<(r.collide?r.collide->standing():0.0f)<<",\"radius_m\":"<<(r.collide?r.collide->radius():0.0f)
          <<",\"attaches\":"<<cn.attaches<<",\"attach_failures\":"<<cn.attachFailures<<",\"enables\":"<<cn.enables<<",\"disables\":"<<cn.disables<<",\"places\":"<<cn.places;
#ifdef MOD_FAKE_NETWORK
         size_t fw=0;for(auto& k:r.fakeCapsules)fw+=k.second.second;o<<",\"fake_in_world\":"<<fw;
#endif
         o<<"}";}
        o<<",\"ride_camera\":{\"on\":"<<(r.config.rideCamera&&r.rideCamApi?"true":"false")<<",\"active\":"<<(r.rideCam.active()?"true":"false")<<",\"parameter\":"<<r.rideCam.lastParameter()
         <<",\"feeds\":"<<r.rideCam.counters().feeds<<",\"write_failures\":"<<r.rideCam.counters().writeFailures<<",\"vehicle\":"<<r.rideCamPub.vehicle.load()
#ifdef MOD_FAKE_NETWORK
         <<",\"fake_writes\":"<<r.fakeCamWrites<<",\"fake_parameter\":"<<r.fakeCamParam
#endif
         <<"}";
        o<<",\"save_guard\":{\"on\":"<<(r.config.saveGuard&&r.saveGuardApi?"true":"false")<<",\"ride_ends\":"<<r.saveGuardOffs<<",\"boarding_refused\":"<<r.saveGuardRefusals
#ifdef MOD_FAKE_NETWORK
         <<",\"fake_kicks\":"<<r.fakeKicks<<",\"fake_holds\":"<<r.fakeKickHolds<<",\"fake_job\":"<<r.fakeSaveJob.load()
#endif
         <<"}";
        o<<",\"group_pull_free\":{\"on\":"<<(r.config.groupPullFree&&r.crowd?"true":"false")<<",\"asked\":"<<r.pullAsked<<",\"received\":"<<r.pullReceived<<",\"helped\":"<<r.pullHelped<<"}";
        o<<",\"group_rescue\":{\"on\":"<<(r.config.groupRescue&&r.crowd?"true":"false")<<",\"asked\":"<<r.rescueAsked<<",\"given\":"<<r.rescueGiven
         <<",\"received\":"<<r.rescueReceived<<",\"refused\":"<<r.rescueRefused<<"}";
        o<<",\"gestures\":{\"on\":"<<(r.config.gestures?"true":"false")<<",\"asked\":"<<r.gesturesRequested<<",\"refused\":"<<r.gesturesRefused
         <<",\"played\":"<<r.gesturesPlayed<<",\"not_played\":"<<r.gesturesMissed<<",\"last_type\":"<<r.gestureLastType<<",\"seen\":"<<r.gesturesSeen<<"}";
        o<<",\"group_together\":{\"on\":"<<(r.config.groupTogether&&r.deliveryCourier?"true":"false")<<",\"said\":"<<r.deliverySaid<<",\"credited\":"<<r.deliveryCredited
         <<",\"heard\":"<<r.deliveryHeard<<",\"near\":"<<r.deliveryWatch.near()<<"}";
        {o<<",\"story_panel\":{\"on\":"<<(r.config.storyPanel?"true":"false")<<",\"up\":"<<(r.storyPanelUp?"true":"false")<<",\"key\":"<<r.config.storyPanelKey<<",\"facts\":{\"held\":"<<r.storyFacts.held<<",\"paused\":"<<r.storyFacts.paused<<",\"in_world\":"<<r.storyFacts.inWorld<<",\"cutscene\":"<<r.storyFacts.cutscene<<",\"terminal\":"<<r.storyFacts.terminal<<",\"vote_scene\":"<<r.storyFacts.voteScene<<"}"<<",\"cards\":{\"terminal\":"<<r.config.storyCardTerminal<<",\"cutscene\":"<<r.config.storyCardCutscene<<"}"<<",\"taps\":"<<r.storyTaps.load()<<",\"updates\":"<<r.storyPanelSets;
         auto ascii=[](const std::u16string& n){std::string t;for(auto ch:n)t+=(ch>=0x20&&ch<0x7f&&ch!='"'&&ch!='\\')?char(ch):'?';return t;};
         auto panel=[&](const char* name,const mod::hudtext::Panel* p){
             o<<",\""<<name<<"\":{";if(!p){o<<"\"rows\":[]}";return;}
             auto st=p->stats();o<<"\"made\":"<<st.made<<",\"sets\":"<<st.sets<<",\"shows\":"<<st.shows<<",\"hides\":"<<st.hides<<",\"rebuilds\":"<<st.rebuilds<<",\"gone\":"<<st.gone<<",\"refused\":"<<st.refused<<",\"multi\":"<<st.multi<<",\"rows\":[";
             bool first=true;for(auto& t:p->shown()){   // a block is lines joined with <br>: the status lists the lines
                 for(size_t at=0;!t.empty()&&at<=t.size();){const size_t br=t.find(u"<br>",at);const std::u16string line=t.substr(at,br==std::u16string::npos?std::u16string::npos:br-at);
                     o<<(first?"":",")<<"\""<<ascii(line)<<"\"";first=false;if(br==std::u16string::npos)break;at=br+4;}}
             o<<"]}";};
         panel("strip",r.storyStrip.get());panel("panel",r.storyBoard.get());panel("panel_side",r.storyBoardSide.get());panel("hand",r.storyHand.get());panel("hand_low",r.storyHandLow.get());panel("vote",r.storyVote.get());
         if(!r.storyPanelWhy.empty())o<<",\"why\":\""<<ascii(unicode::units(r.storyPanelWhy))<<"\"";
         o<<"}";}
        {o<<",\"group_roster\":{\"on\":"<<(r.config.groupRoster&&r.crowd&&r.roster?"true":"false");
         if(r.roster){auto& k=r.roster->counters();o<<",\"shown\":"<<(r.roster->shown()?"true":"false")<<",\"watching\":"<<r.roster->watching()<<",\"rows\":"<<r.rosterRows.size()<<",\"left\":"<<r.rosterLeft<<",\"page\":"<<r.roster->page()
             <<",\"opens\":"<<k.opens<<",\"draws\":"<<k.draws<<",\"picks\":"<<k.picks<<",\"stops\":"<<k.stops;
             auto lines=[](const std::u16string& n){std::string t="[\"";for(auto ch:n){if(ch=='\n')t+="\",\"";else t+=(ch>=0x20&&ch<0x7f&&ch!='"'&&ch!='\\')?char(ch):'?';}return t+"\"]";};
             o<<",\"title\":"<<lines(r.roster->lastTitle())<<",\"body\":"<<lines(r.roster->lastBody());
             if(auto m=r.rosterMark())o<<",\"mark\":{\"id\":"<<m->id<<",\"at\":["<<m->x<<","<<m->y<<","<<m->z<<"]}";
#ifdef MOD_FAKE_NETWORK
             o<<",\"telop_up\":"<<(r.fakeTelopUp?"true":"false");
#endif
         }
         o<<"}";}
        {auto& k=r.carryLink.counts();auto vec=[&](const std::optional<std::array<double,3>>& v){if(!v){o<<"[]";return;}o<<"["<<(*v)[0]<<","<<(*v)[1]<<","<<(*v)[2]<<"]";};
         o<<",\"group_carry\":{\"on\":"<<(r.config.groupCarry&&r.crowd?"true":"false")<<",\"role\":\""<<mod::carryplayer::roleName(r.carryLink.role())<<"\",\"other\":"<<r.carryLink.other()
          <<",\"asked\":"<<k.asked<<",\"carried\":"<<k.carried<<",\"been_carried\":"<<k.beenCarried<<",\"ended\":"<<k.ended<<",\"refused\":"<<k.refused<<",\"dropped\":"<<k.dropped
          <<",\"sends_held\":"<<r.carrySendsHeld<<",\"told\":"<<r.carryTold<<",\"held\":"<<(r.carryHeld?"true":"false")<<",\"moves\":"<<r.carryMoves<<",\"body_placed\":"<<r.carryBodyPlaced
          <<",\"key_to_carry\":"<<r.handKeyToCarry<<",\"key_to_handover\":"<<r.handKeyToHandover<<",\"held_at\":";
         std::optional<std::array<double,3>> held;if(r.carryAt)held=r.carryAt->position;
#ifdef MOD_FAKE_NETWORK
         if(!r.fakeCarryAt)held.reset();   // the fake world: only what its hold took
#endif
         vec(held);o<<",\"body_at\":";vec(r.config.groupCarry&&r.carryLink.role()==mod::carryplayer::Role::Carrying?r.carryBodyAt:std::nullopt);o<<"}";}
        {o<<",\"player_colours\":{\"on\":"<<(r.config.playerColours&&r.playerColours?"true":"false")<<",\"players\":{";bool first=true;
         if(r.playerColours)for(auto& [id,c]:r.playerColours->roster()){o<<(first?"":",")<<"\""<<id<<"\":"<<c;first=false;}
         o<<"}}";}
        {auto& k=r.offerer.counters();
         o<<",\"offer_strand\":{\"on\":"<<(k.on?"true":"false")<<",\"asked\":"<<k.asked<<",\"uploaded\":"<<k.uploaded<<",\"sent_again\":"<<k.recreated<<",\"refused\":"<<k.refused
          <<",\"no_answer\":"<<k.timedOut<<",\"not_queued\":"<<k.unqueued<<",\"gone\":"<<k.gone<<",\"left_out\":"<<k.left<<",\"stopped\":"<<(k.broken?"true":"false")<<"}";}
        o<<",\"sound\":"<<r.soundStatusJson();
#ifdef MOD_FAKE_NETWORK
        {auto ascii=[](const std::u16string& n){std::string t;for(auto ch:n)t+=(ch>=0x20&&ch<0x7f&&ch!='"'&&ch!='\\')?char(ch):'?';return t;};
         o<<",\"label_names\":[";bool first=true;for(auto& [id,l]:r.fakeLabels){o<<(first?"":",")<<"\""<<ascii(l.name)<<"\"";first=false;}
         o<<"],\"notices_shown\":[";first=true;for(auto& n:r.fakeNotices){o<<(first?"":",")<<"\""<<ascii(n)<<"\"";first=false;}
         o<<"],\"notices_rgb\":[";first=true;for(auto c:r.fakeNoticeColours){o<<(first?"":",")<<c;first=false;}
         o<<"],\"fake_drops\":[";first=true;for(auto& d:r.fakeDrops){o<<(first?"":",")<<"{\"item\":"<<d.hash<<",\"at\":["<<d.at[0]<<","<<d.at[1]<<","<<d.at[2]<<"]}";first=false;}
         o<<"],\"labels\":[";first=true;for(auto& [id,l]:r.fakeLabels){o<<(first?"":",")<<"{\"name\":\""<<ascii(l.name)<<"\",\"at\":["<<l.at[0]<<","<<l.at[1]<<","<<l.at[2]<<"]}";first=false;}
         o<<"]";
         // The fake engine's tables: every gear piece (the body it hangs on, where that body is) and every case mesh.
         o<<",\"pieces\":[";first=true;
         for(auto& [id,x]:r.fakePieces){auto pose=mod::puppet::readEntityPose(*r.sampler,x.parent);
             o<<(first?"":",")<<"{\"helper\":\""<<x.helper<<"\",\"visible\":"<<(x.visible?"true":"false")<<",\"at\":["<<pose.position[0]<<","<<pose.position[1]<<","<<pose.position[2]<<"]}";first=false;}
         o<<"],\"pieces_orphaned\":"<<r.fakeOrphaned<<",\"cases\":[";first=true;
         for(auto& [id,x]:r.fakeCases){o<<(first?"":",")<<"{\"item\":"<<x.item<<",\"at\":["<<x.at[0]<<","<<x.at[1]<<","<<x.at[2]<<"]}";first=false;}
         o<<"]";
         // The fake world's catcher manager and gazers, and everything the mod did to them.
         auto& b=r.fakeBts;o<<",\"fake_bts\":{\"active\":"<<(b.active()?"true":"false")<<",\"cleared\":"<<b.cleared()<<",\"lives\":[";first=true;
         for(float l:b.lives()){o<<(first?"":",")<<l;first=false;}
         o<<"],\"commands\":[";first=true;for(auto c:b.commands){o<<(first?"":",")<<int(c);first=false;}
         o<<"],\"writes\":"<<b.writes<<",\"sent_back\":"<<b.sentBack<<",\"unkillable\":"<<b.unkillable<<",\"destroyed\":[";first=true;for(auto k:b.destroyed){o<<(first?"":",")<<k;first=false;}
         o<<"]}";
         auto& sb=r.fakeBoss;o<<",\"fake_boss\":{\"active\":"<<(sb.active()?"true":"false")<<",\"defeated\":"<<(sb.defeated()?"true":"false")<<",\"kind\":"<<unsigned(sb.kind())<<",\"lives\":[";first=true;
         for(float l:sb.lives()){o<<(first?"":",")<<l;first=false;}
         o<<"],\"staggers\":[";first=true;for(float g:sb.staggers()){o<<(first?"":",")<<g;first=false;}
         o<<"],\"writes\":"<<sb.writes<<",\"stagger_writes\":"<<sb.staggerWrites<<",\"unkillable\":"<<sb.unkillable<<",\"heals\":"<<sb.heals<<"}";}
#endif
        o<<",\"double\":{\"stage\":\""<<(r.twin?r.twin->name():"disabled")<<"\",\"entity\":"<<(r.twin?r.twin->entity():0)<<"}";
        o<<",\"timing\":{\"clock\":\""
#ifdef _WIN32
        <<"QueryPerformanceCounter"
#else
        <<"steady_clock"
#endif
        <<"\",\"frequency_hz\":"<<mod::clockFrequency()<<",\"clock_quantum_us\":"<<1000000./mod::clockFrequency()<<",\"observed_step_us\":"<<r.observedClockStep<<",\"wire_quantum_us\":1000,\"extrapolation_cap_ms\":150,\"bucket_upper_us\":[";
        for(size_t i=0;i<mod::Histogram::limits.size();++i)o<<(i?",":"")<<mod::Histogram::limits[i];
        o<<"],\"network_tick\":"<<r.networkTick.json()<<",\"provider_tick\":"<<r.providerTick.json()<<"}}";s=o.str();}
    if(out&&cap>=s.size()+1)memcpy(out,s.c_str(),s.size()+1);
    return unsigned(s.size()+1);
}
}
