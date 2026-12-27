#pragma once
#include "core.h"
#include "install.h"
#include "../mod/builds.h"
#include "../mod/comfort.h"
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <bcrypt.h>
#include <fstream>
#include <functional>
#include <vector>
#include <ctime>
#include <tlhelp32.h>
namespace launcher {
namespace fs=std::filesystem;
inline std::wstring wtext(const std::string& s) {
    if(s.empty())return {};
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0);
    if(!n)throw std::runtime_error("Invalid UTF-8 text.");
    std::wstring v(n,0);MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),v.data(),n);return v;
}
// A path as the start ticket and the proxy's environment carry it: UTF-8 (../common/utf8.h), any folder name.
inline std::string pathText(const fs::path& p) {std::string s;if(!unicode::encode(p.wstring(),s))throw std::runtime_error("A folder name is not valid Unicode. Choose another folder.");return s;}
inline fs::path environment(const wchar_t* key) {wchar_t b[32768];auto n=GetEnvironmentVariableW(key,b,32768);return n&&n<32768?fs::path(b):fs::path();}
inline fs::path known(REFKNOWNFOLDERID key) {PWSTR s=nullptr;if(FAILED(SHGetKnownFolderPath(key,KF_FLAG_DONT_VERIFY,nullptr,&s)))throw std::runtime_error("Windows could not locate a required user folder.");fs::path p=s;CoTaskMemFree(s);return p;}
inline fs::path registryPath(HKEY hive,const wchar_t* subkey,const wchar_t* value) {wchar_t b[32768];DWORD bytes=sizeof(b);return RegGetValueW(hive,subkey,value,RRF_RT_REG_SZ,nullptr,b,&bytes)==ERROR_SUCCESS?fs::path(b):fs::path();}
inline fs::path steamRoot() {return registryPath(HKEY_CURRENT_USER,L"Software\\Valve\\Steam",L"SteamPath");}
// Every Steam root the registry names (install.h findGames reads their library lists): the user's SteamPath and the
// machine's InstallPath, 32- and 64-bit views.
inline std::vector<fs::path> steamRoots() {
    return {steamRoot(),registryPath(HKEY_LOCAL_MACHINE,L"Software\\WOW6432Node\\Valve\\Steam",L"InstallPath"),registryPath(HKEY_LOCAL_MACHINE,L"Software\\Valve\\Steam",L"InstallPath")};
}
inline fs::path steamGame() {return registryPath(HKEY_LOCAL_MACHINE,L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 1850570",L"InstallLocation");}
// The folder Steam starts the game from (its libraries' appmanifest, else its uninstall entry): the default game folder.
inline fs::path steamInstalledGame() {auto found=install::findGames(steamRoots(),{steamGame()});return found.empty()?steamGame():found.front();}
// The Epic Games Launcher's install manifests, and Legendary's list of installs (install.h findEpicGames).
inline fs::path epicManifests() {auto p=environment(L"ProgramData");return p.empty()?fs::path():p/L"Epic"/L"EpicGamesLauncher"/L"Data"/L"Manifests";}
inline std::vector<fs::path> legendaryLists() {
    std::vector<fs::path> out;
    if(auto c=environment(L"LEGENDARY_CONFIG_PATH");!c.empty())out.push_back(c/L"installed.json");
    if(auto h=environment(L"USERPROFILE");!h.empty())out.push_back(h/L".config"/L"legendary"/L"installed.json");
    return out;
}
// The root folder of every fixed drive: where the Xbox app keeps its .GamingRoot (install.h findXboxGames).
inline std::vector<fs::path> fixedDrives() {
    std::vector<fs::path> out;const DWORD mask=GetLogicalDrives();
    for(int i=0;i<26;++i)if(mask&(1u<<i)) {
        const wchar_t root[]={wchar_t(L'A'+i),L':',L'\\',0};
        if(GetDriveTypeW(root)==DRIVE_FIXED)out.push_back(root);
    }
    return out;
}
// Every copy of the game this PC has: Steam's first (the default game folder), then the Epic Games Store's, then the
// Xbox app's.
inline std::vector<fs::path> installedGames() {
    auto all=install::findGames(steamRoots(),{steamGame()});
    for(auto& e:install::findEpicGames(epicManifests(),legendaryLists()))all.push_back(e);
    for(auto& x:install::findXboxGames(fixedDrives()))all.push_back(x);
    return all;
}
inline fs::path defaultGame() {auto all=installedGames();return all.empty()?steamGame():all.front();}
// The folder no game file is written into (the proxy's COOP_REDIRECT_STEAM, ../redirect/path_map.cpp): Steam's when this
// PC has Steam; else the Epic Games folder (the launcher's, beside the Epic Online Services). Neither: the game folder's
// parent, which a player's game never writes to. The Xbox app's copy is outside both: its own folder (docs/design/xbox.md).
inline fs::path protectedRoot(const fs::path& game) {
    std::error_code ec;
    if(install::gameExe(game).store==install::Store::Xbox)return game;
    if(auto s=steamRoot();!s.empty()&&fs::is_directory(s,ec))return s;
    if(auto p=environment(L"ProgramFiles(x86)");!p.empty()&&fs::is_directory(p/L"Epic Games",ec))return p/L"Epic Games";
    return game.parent_path();
}
inline bool equalPath(const fs::path& a,const fs::path& b) {return redirect::canonical(a.wstring())==redirect::canonical(b.wstring())&&!redirect::canonical(a.wstring()).empty();}
// The file a path names after every link (the Xbox app runs its copy from a WindowsApps junction to the install folder);
// "" when it cannot be opened.
inline std::wstring finalPath(const fs::path& p) {
    HANDLE h=CreateFileW(p.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr);
    if(h==INVALID_HANDLE_VALUE)return L"";
    std::vector<wchar_t> out(32768);DWORD n=GetFinalPathNameByHandleW(h,out.data(),DWORD(out.size()),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);CloseHandle(h);
    if(!n||n>=out.size())return L"";
    std::wstring f(out.data(),n);if(f.compare(0,4,L"\\\\?\\")==0)f.erase(0,4);
    return redirect::canonical(f);
}
inline bool samePlace(const fs::path& a,const fs::path& b) {
    if(equalPath(a,b))return true;
    auto x=finalPath(a);return !x.empty()&&x==finalPath(b);
}
// any: every copy counts (the Steam path: Steam starts nothing while it counts the app as running, whatever copy). Both
// executables are looked for: ds.exe (Steam) and DeathStranding.exe (Epic Games Store).
inline bool gameRunning(const fs::path& game,bool any=false) {
    auto snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snap==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot check whether the game is running. Close the game and try again.");
    PROCESSENTRY32W process{};process.dwSize=sizeof(process);bool found=false;
    if(!Process32FirstW(snap,&process)){CloseHandle(snap);throw std::runtime_error("Cannot enumerate game processes.");}
    do {
        const bool steam=!_wcsicmp(process.szExeFile,L"ds.exe"),epic=!_wcsicmp(process.szExeFile,L"DeathStranding.exe");
        if(!steam&&!epic)continue;
        auto h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,process.th32ProcessID);
        wchar_t path[32768];DWORD count=32768;
        // An unreadable game process is not proof that backing up or starting another copy is safe.
        if(!h||!QueryFullProcessImageNameW(h,0,path,&count))found=true;
        else found=found||any||samePlace(path,game/(steam?L"ds.exe":L"DeathStranding.exe"));
        if(h)CloseHandle(h);
    }while(Process32NextW(snap,&process));
    CloseHandle(snap);return found;
}
// A process with this image name is running (any copy).
inline bool processRunning(const wchar_t* image) {
    auto snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snap==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot list the running programs.");
    PROCESSENTRY32W process{};process.dwSize=sizeof(process);bool found=false;
    if(Process32FirstW(snap,&process))do{found|=!_wcsicmp(process.szExeFile,image);}while(Process32NextW(snap,&process));
    CloseHandle(snap);return found;
}
// What keeps the data folder under its earlier name in use (install.h migrateData): the game, the earlier launcher, its
// server.
inline bool earlierProgramsRunning() {return gameRunning({},true)||processRunning(L"deathstranding-coop.exe")||processRunning(L"coop-world.exe");}
inline std::string fileHash(const fs::path& path) {
    BCRYPT_ALG_HANDLE alg=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0))throw std::runtime_error("Cannot open Windows SHA-256.");
    auto cleanup=[&]{if(hash)BCryptDestroyHash(hash);BCryptCloseAlgorithmProvider(alg,0);};
    if(BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)){cleanup();throw std::runtime_error("Cannot create SHA-256.");}
    std::ifstream f(path,std::ios::binary);std::vector<char> bytes(1024*1024);bool ok=bool(f);
    while(f){f.read(bytes.data(),bytes.size());auto n=f.gcount();if(n&&BCryptHashData(hash,reinterpret_cast<PUCHAR>(bytes.data()),ULONG(n),0)){ok=false;break;}}
    unsigned char result[32];ok=ok&&f.eof()&&!BCryptFinishHash(hash,result,sizeof(result),0);cleanup();
    if(!ok)throw std::runtime_error("Cannot read the game executable. Check the game folder and try again.");
    std::string out;for(auto b:result){out+="0123456789abcdef"[b>>4];out+="0123456789abcdef"[b&15];}return out;
}
// world: openstrand-server.exe (beside the launcher). hostServer (a test's --dev-host-server): with prepareOnly, a host's group
// server is still started as for a game.
struct LaunchOptions {fs::path game,data,world;bool direct=false,prepareOnly=false,hostServer=false;std::function<void(const Session&)> handOver;std::function<void(const Session*)> beforeStore;};   // handOver: before every start, once the session and its server are known. beforeStore: Steam is asked for the game next (nullptr: the normal game)
inline release_startup::Values launchValues(const LaunchOptions& o,const Session& s) {
    release_startup::Values v;
    auto put=[&](const char* key,const fs::path& fallback) {auto p=o.direct?environment(release_startup::wide(key).c_str()):fs::path();v[key]=pathText(p.empty()?fallback:p);};
    put("COOP_MODULE_INSTANCE",o.data);put("COOP_REDIRECT_INSTANCE",o.data/"redirect-data");
    if(!equalPath(release_startup::wide(v.at("COOP_MODULE_INSTANCE")),o.data))throw std::runtime_error("The data folder differs from COOP_MODULE_INSTANCE. Choose the test copy's data folder.");
    put("COOP_REDIRECT_STEAM",protectedRoot(o.game));
    put("COOP_REAL_LOCAL",known(FOLDERID_LocalAppData));put("COOP_REAL_ROAMING",known(FOLDERID_RoamingAppData));put("COOP_REAL_DOCUMENTS",known(FOLDERID_Documents));put("COOP_REAL_SAVEDGAMES",known(FOLDERID_SavedGames));
    v["COOP_MODULE_POLICY"]="allowlist";v["COOP_NETWORK_POLICY"]="enforce";v["COOP_NETWORK_PEERS"]=networkPeers(s);   // the group's server (127.0.0.1 when playing solo)
    if(serviceOn(s))v[release_startup::GameService]="1";   // and the game's own online service, under the proxy's list (docs/design/online-coop.md)
    return v;
}
// The group's server for a host session: nothing for a joiner or a solo game. A second one cannot take the port and leaves.
inline void startWorldServer(const LaunchOptions& o,const Session& s) {
    auto arguments=worldArguments(s,"world.json");if(arguments.empty())return;
    if(!fs::is_regular_file(o.world))throw std::runtime_error("The group server (openstrand-server.exe) is missing beside the launcher. Repair the package.");
    fs::create_directories(o.data/"world");
    std::wstring command=L"\""+o.world.wstring()+L"\"";for(auto& a:arguments)command+=L" \""+wtext(a)+L"\"";
    STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION process{};
    if(!CreateProcessW(o.world.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,(o.data/"world").c_str(),&startup,&process))throw std::runtime_error("Windows could not start the shared-world server.");
    CloseHandle(process.hThread);CloseHandle(process.hProcess);
}
// An earlier server of this install (the same openstrand-server.exe) still holds the port with another group's key: stop it
// and start one with this session's key. Only processes running this launcher's own server file are touched. Its world
// is saved in the background two seconds after a change, so it is given that long first. false: none of ours ran.
inline bool replaceWorldServer(const LaunchOptions& o,const Session& s) {
    auto snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(snap==INVALID_HANDLE_VALUE)return false;
    std::vector<DWORD> ours;PROCESSENTRY32W process{};process.dwSize=sizeof(process);
    if(Process32FirstW(snap,&process))do{
        if(_wcsicmp(process.szExeFile,o.world.filename().c_str()))continue;
        auto h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,process.th32ProcessID);if(!h)continue;
        wchar_t path[32768];DWORD count=32768;if(QueryFullProcessImageNameW(h,0,path,&count)&&equalPath(path,o.world))ours.push_back(process.th32ProcessID);
        CloseHandle(h);
    }while(Process32NextW(snap,&process));
    CloseHandle(snap);
    if(ours.empty())return false;
    Sleep(2500);
    bool stopped=false;
    for(auto pid:ours)if(auto h=OpenProcess(PROCESS_TERMINATE|SYNCHRONIZE,FALSE,pid)){stopped|=TerminateProcess(h,0)&&WaitForSingleObject(h,5000)==WAIT_OBJECT_0;CloseHandle(h);}
    if(!stopped)return false;
    Sleep(300);startWorldServer(o,s);return true;
}
// The game in the chosen folder: one this version supports, not running, and the one its store starts. Throws the reason.
inline install::FoundExe theGame(const LaunchOptions& o) {
    const auto found=install::gameExe(o.game);
    const bool epic=found.store==install::Store::Epic,xbox=found.store==install::Store::Xbox;
    if(found.store==install::Store::None)throw std::runtime_error("No ds.exe (Steam) or DeathStranding.exe (Epic Games Store) in the game folder chosen in Settings. Choose the game's folder.");
    const auto exe=found.exe;
    if(gameRunning(o.game))throw std::runtime_error("This game copy is already running. Close it before starting a new session.");
    // Steam starts nothing while any copy of the app runs ("WaitingPrevProcess"), so the Steam path refuses them all;
    // the Epic launcher likewise starts one copy of a game.
    if(!o.direct&&gameRunning(o.game,true))throw std::runtime_error(std::string("Death Stranding is already running (another copy). Close it first: ")+(epic?"the Epic Games Launcher":xbox?"the Xbox app":"Steam")+" will not start a second one.");
    if(xbox) {
        // The Xbox copy's ds.exe is encrypted on disk (docs/design/xbox.md): its package names the build here, and the mod
        // checks the running game's code before it starts.
        const auto package=install::xboxPackageOf(o.game);const std::string supported=mod::image::XboxPackage;
        if(package!=supported)throw std::runtime_error("This game version ("+(package.empty()?std::string("unknown"):package)+") is unsupported. "
            "OpenStrand supports the Xbox app's "+supported+". Let the Xbox app finish updating the game, then check for a newer OpenStrand.");
    } else if(!mod::image::identify(fileHash(exe)).known)throw std::runtime_error(epic?"This game build is unsupported. Use the Epic Games Store Director's Cut 4027081.179."
                                                                            :"This game build is unsupported. Use Steam Director's Cut build 13300582.");
    // Steam (or the Epic launcher) starts the copy it has installed: another folder would start without OpenStrand. One
    // that names no folder (registry or manifests unreadable) is not a reason to refuse: the start is tried.
    // The Xbox app starts the one package Windows has registered, whatever Steam has installed beside it.
    if(!o.direct&&!epic&&!xbox)if(auto steam=install::steamStartsElsewhere(o.game,install::findGames(steamRoots(),{}),steamGame());!steam.empty())
        throw std::runtime_error("Steam starts Death Stranding from "+pathText(steam)+", not from the game folder chosen in Settings ("+pathText(o.game)+"). Choose Steam's folder in Settings and install OpenStrand there.");
    if(!o.direct&&epic)if(auto other=install::steamStartsElsewhere(o.game,install::findEpicGames(epicManifests(),{}),{});!other.empty())
        throw std::runtime_error("The Epic Games Launcher starts Death Stranding from "+pathText(other)+", not from the game folder chosen in Settings ("+pathText(o.game)+"). Choose that folder in Settings and install OpenStrand there.");
    return found;
}
// Its store starts it (Steam, the Epic launcher, the Xbox app), or with `direct` its own file. A start that fails takes the ticket back.
inline void openGame(const LaunchOptions& o,const install::FoundExe& found,const fs::path& ticketFile) {
    const bool epic=found.store==install::Store::Epic,xbox=found.store==install::Store::Xbox;
    if(xbox) {
        // The Xbox app's package starts through the shell: it signs the player in and checks the licence.
        if(reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",wtext(install::xboxLaunchUri()).c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32) {
            std::error_code ec;fs::remove(ticketFile,ec);throw std::runtime_error("The Xbox app could not start the game. Open the Xbox app, sign in and try again.");
        }
    } else if(o.direct) {
        std::wstring command=L"\""+found.exe.wstring()+L"\"";STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION process{};
        if(!CreateProcessW(found.exe.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,o.game.c_str(),&startup,&process))throw std::runtime_error("Windows could not start the test copy. Check the folder and try again.");
        CloseHandle(process.hThread);CloseHandle(process.hProcess);
    } else if(epic) {
        // The Epic launcher starts the game with the player's sign-in and ownership token (it never runs without them).
        if(reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",wtext(install::epicLaunchUri()).c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32) {
            std::error_code ec;fs::remove(ticketFile,ec);throw std::runtime_error("The Epic Games Launcher could not open. Start it, sign in and try again.");
        }
    } else if(reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",L"steam://run/1850570",nullptr,nullptr,SW_SHOWNORMAL))<=32) {
        std::error_code ec;fs::remove(ticketFile,ec);throw std::runtime_error("Steam could not open. Start Steam and try again.");
    }
}
// Where a game started by its store looks for its ticket. The Xbox app starts its copy itself, with its own environment: that proxy reads the
// player's own data folder (../redirect/release_startup_win.h), also for a test copy with its own data.
inline fs::path ticketPlace(const LaunchOptions& o,const install::FoundExe& found) {
    return (found.store==install::Store::Xbox?known(FOLDERID_LocalAppData)/install::DataFolder:o.data)/"launcher-session.ini";
}
// `ready`: called after the group's server is started (when this launcher starts one) and before the game's config is
// written; the host's launcher takes his game's sign-in ticket and relay token there on a server that takes keys.
inline void launchGame(const LaunchOptions& o,Session s,const std::function<void(Session&)>& ready={}) {
    const auto found=theGame(o);const bool xbox=found.store==install::Store::Xbox;const auto exe=found.exe;
    if(!fs::is_regular_file(o.data/"redirect-data/mod/mod.dll"))throw std::runtime_error("OpenStrand is missing. Install or repair the package first.");
    // Solo is isolated too: no server, no peer. Ordinary Steam starts remain pass-through.
    auto values=launchValues(o,s);
    // Group play: the host's launcher runs the group's server (a second start cannot take the port
    // and leaves; the one already running keeps serving). It starts first: on a server that takes keys the host's own
    // game needs a ticket from it before its config is written.
    // The server runs in the data folder's world folder and is given its file by name there: its narrow file names then
    // never spell the data folder (a user name outside the ANSI code page).
    if(!o.prepareOnly||o.hostServer)startWorldServer(o,s);
    if(ready)ready(s);
    if(auto why=serviceRefusal(s);!why.empty())throw std::runtime_error(why);
    values=launchValues(o,s);   // again: a host's own token came just now, and with it whether the game's own online service is on (serviceOn)
    auto bytes=ticket(values,pathText(exe),uint64_t(std::time(nullptr)));   // the proxy's start ticket: good for 120 s from here
    writeConfig(o.data,s);
    if(o.handOver)o.handOver(s);
    for(auto name:{"local","locallow","roaming","documents","savedgames","profile"})fs::create_directories(o.data/"redirect-data"/name);
    const auto ticketFile=ticketPlace(o,found);
    if(o.direct&&!xbox) {
        for(auto& e:values)if(!SetEnvironmentVariableW(wtext(e.first).c_str(),wtext(e.second).c_str()))throw std::runtime_error("Cannot set the isolated child environment.");
    } else {fs::create_directories(ticketFile.parent_path());atomicWrite(ticketFile,bytes);}
    if(o.prepareOnly)return;
    if(!o.direct&&found.store==install::Store::Steam&&o.beforeStore)o.beforeStore(&s);
    openGame(o,found,ticketFile);
}
// The normal game with only the comfort switches (docs/design/comfort-mode.md): its own saves and its own online service, comfort.dll and nothing
// else of OpenStrand. No server, no mod.json, no redirect: the four-field ticket says so to the proxy.
inline void launchComfort(const LaunchOptions& o,const mod::comfort::Settings& on) {
    if(!on.any())throw std::runtime_error("Turn on at least one of the switches first. Without one, start the game from Steam as always.");
    const auto found=theGame(o);const auto folder=o.data/"comfort";
    if(!fs::is_regular_file(folder/"comfort.dll"))throw std::runtime_error("comfort.dll is missing. Install or repair the package first.");
    if(o.direct)throw std::runtime_error("The normal game is started by its store.");
    const auto bytes=comfortTicket(pathText(o.data),pathText(found.exe),uint64_t(std::time(nullptr)));
    std::error_code ec;fs::remove(folder/"comfort-status.txt",ec);atomicWrite(folder/"comfort.json",mod::comfort::text(on));
    const auto ticketFile=ticketPlace(o,found);fs::create_directories(ticketFile.parent_path());atomicWrite(ticketFile,bytes);
    if(o.prepareOnly)return;
    if(found.store==install::Store::Steam&&o.beforeStore)o.beforeStore(nullptr);
    openGame(o,found,ticketFile);
}
// What the game said about the switches of this start (../redirect/comfort_win.h): "on: ...", "off: why", or nothing yet.
inline std::string comfortStatus(const fs::path& data) {
    std::ifstream f(data/"comfort"/"comfort-status.txt",std::ios::binary);std::string line;std::getline(f,line);return line;
}
// Invite links for this Windows user: openstrand://, and the earlier name's deathstranding-coop:// so links made before
// the rename still open this launcher.
inline void registerHandler(const fs::path& executable) {
    for(const std::wstring base:{L"Software\\Classes\\openstrand",L"Software\\Classes\\deathstranding-coop"}) {
    auto put=[](const std::wstring& sub,const wchar_t* name,const std::wstring& value){HKEY key{};if(RegCreateKeyExW(HKEY_CURRENT_USER,sub.c_str(),0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS)throw std::runtime_error("Cannot register invite links for this Windows user.");auto code=RegSetValueExW(key,name,0,REG_SZ,reinterpret_cast<const BYTE*>(value.c_str()),DWORD((value.size()+1)*sizeof(wchar_t)));RegCloseKey(key);if(code!=ERROR_SUCCESS)throw std::runtime_error("Cannot write invite registration.");};
    put(base,nullptr,L"URL:OpenStrand");put(base,L"URL Protocol",L"");
    put(base+L"\\shell\\open\\command",nullptr,L"\""+executable.wstring()+L"\" \"%1\"");
    }
}
}
