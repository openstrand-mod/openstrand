#pragma once
// The one install logic of the co-op mod (../install/README.md): what goes where, the state Setup's one button shows,
// install, update, repair and uninstall with receipts, and finding the game in every Steam library. Portable C++17 on
// std::filesystem, no Windows calls, so it builds and is tested on Linux (install_test.cpp, with mutants). Its two
// callers: the launcher's window (offer to install, About "Remove OpenStrand from the game") and Setup, which runs
// `openstrand.exe --setup status|install|uninstall` (main.cpp) and draws the result (../dist/installer-gui.ps1).
#include <cstdint>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>
namespace launcher::install {
namespace fs=std::filesystem;
// Exit codes every co-op Setup uses (co-op mod standard J9).
enum Exit : int {Ok=0,Failed=1,Usage=2,UnsupportedBuild=3,GameRunning=4};
struct Error : std::runtime_error {int code;Error(const std::string& m,int c=Failed):std::runtime_error(m),code(c){}};
inline constexpr const char* Id="openstrand";
// The id in receipts written before the project was renamed OpenStrand (2026-11): still this mod's, so an install made
// under the earlier name updates and uninstalls like any other.
inline constexpr const char* LegacyId="death-stranding-coop";
// The co-op data folder below %LOCALAPPDATA%, and its earlier name (migrateData moves it).
inline constexpr const char* DataFolder="OpenStrand";
inline constexpr const char* LegacyDataFolder="DeathStrandingCoop";
inline constexpr const char* ManifestName="coop-mod.json";
inline constexpr const char* ReceiptSuffix=".coop-receipt.json";
inline constexpr const char* GameExe="ds.exe";
inline constexpr const char* SteamApp="1850570";
// Every build of the co-op proxy carries this text (the start-ticket keys, ../redirect/startup_policy.h): an avrt.dll
// with it and without a receipt is an older co-op proxy (the launcher installed without receipts before), not another mod's.
inline constexpr const char* ProxyMarker="COOP_REDIRECT_INSTANCE";

// coop-mod.json (../tools/mod_manifest.py, standard J5). `files` names where each file goes: root "game" (the game
// folder) or "data" (%LOCALAPPDATA%\OpenStrand). A data path starting "app/" is the launcher's own folder; its
// file comes from the package without the "app/" (the package is the launcher's folder, so the installed launcher sees
// its own package and the game's proxy and mod compare against it).
struct Entry {std::string root,path,sha256;uint64_t size=0;};
// builds: the executables' SHA-256 (Steam, Epic); packages: the Xbox app packages by full name and version
// (KOJIMAPRODUCTIONSCo.Ltd.DSDC_1.4.1961.0): the Xbox copy's ds.exe is encrypted on disk, so Setup knows its build by the package.
struct Manifest {std::string id,version;std::vector<std::string> builds,packages;std::vector<Entry> files;};
Manifest readManifest(const fs::path& package);   // Error(Usage) when it is missing or not a schema 1 manifest of this mod

// A receipt sits beside every installed file (<file>.coop-receipt.json): schema 1, id, version, the SHA-256 Setup put
// there ("installed") and, while a replacement is under way, the one it is putting there ("pending").
struct Receipt {bool present=false,valid=false;std::string version,installed,pending;};
Receipt readReceipt(const fs::path& target);

// One file of the plan, as found on disk.
enum class File : uint8_t {
    Missing,     // not there
    Current,     // the package's bytes
    Outdated,    // what an earlier Setup put there (its receipt says so): Update replaces it
    Ours,        // no receipt, but ours: an older co-op proxy (ProxyMarker), or a file in the co-op data folder
    Adoptable,   // the package's bytes without a receipt (copied by hand, or by a mod manager)
    Modified,    // has a receipt, but the player (or something) changed it since: never replaced or removed
    Foreign      // another program's file with our name (another mod's avrt.dll): never replaced or removed
};
const char* fileName(File);
File classify(bool exists,const std::string& observed,const Receipt&,const std::string& expected,bool ours);

// What Setup's one button says (standard G2) and `status` reports (J9 state names).
enum class State : uint8_t {NotAGameFolder,UnsupportedBuild,NotInstalled,UpToDate,UpdateAvailable,NeedsRepair,Conflict,ByModManager};
const char* stateName(State);
const char* button(State);   // Install, Update, Repair, Up to date, Needs attention
// `linked`: a file without a receipt has more than one hard link (a mod manager's deployment, Vortex);
// `versions`: a receipt names another version than the package's.
State decide(const std::vector<File>& files,bool linked,bool versions);

// Where things go. `app`: Setup's install also puts the launcher's folder into data/app; the launcher's own window
// leaves it out (the package is the folder it runs from).
struct Layout {fs::path package,game,data;bool app=true;};
struct Item {std::string root,path;fs::path source,target;std::string expected,observed;Receipt receipt;File state=File::Missing;};
struct Report {
    State state=State::NotInstalled;
    fs::path game;
    std::string version,installedVersion,gameSha256,build,installedBy;
    std::vector<Item> items;std::vector<std::string> problems;
};
Report status(const Layout&);   // reads only
std::string reportJson(const Report&);
// Install, update or repair: all or nothing. Refuses (Error with the J9 code) a folder without ds.exe, another build,
// a conflict (a foreign or changed file is never replaced), a running game and a damaged package. Changes nothing
// when the state is up to date or a mod manager's.
Report install(const Layout&,const std::function<bool()>& running);
// The single-file Setup unpacks itself into a new folder of data/setup at every start (../dist/installer.c). After an install: this one's
// stays and the newest other one; an older one goes when all in it is what Setup unpacks. A folder with any other file, a link or a file
// in use is left as it is. Returns how many went. Does nothing for a package that is not in data/setup.
size_t pruneUnpacked(const Layout&);
// Remove what is ours: files whose receipt still matches them, and ours without a receipt (Ours, Adoptable). Changed
// files are kept (`kept`, exit 1); another program's files are left alone (`foreign`). The co-op data (saves,
// settings, logs) stays; only the launcher's folder (data/app) goes when it is empty.
struct Removed {std::vector<std::string> removed,kept,foreign;};
Removed uninstall(const Layout&,const std::function<bool()>& running);

// Finding the game (standard G1). Steam roots come from the registry (SteamPath, InstallPath); every library they list in
// steamapps/libraryfolders.vdf (both the current and the old format) is searched for appmanifest_1850570.acf, whose
// "installdir" names the game folder under steamapps/common. `extra`: folders known otherwise (Steam's uninstall
// entry). Only folders holding ds.exe are returned, each once (Windows paths compare without letter case).
std::vector<std::string> libraryFolders(const std::string& vdf);
std::string installDir(const std::string& acf);
std::vector<fs::path> findGames(const std::vector<fs::path>& steamRoots,const std::vector<fs::path>& extra);
// The folder Steam starts the game from when it is not `game`: the libraries' appmanifest names it (Steam's uninstall
// entry is missing for some libraries and keeps an old folder after a move, so it is asked only when no appmanifest
// names one). Empty when Steam starts `game`, or when Steam names no folder at all (the start is tried, not refused).
fs::path steamStartsElsewhere(const fs::path& game,const std::vector<fs::path>& manifestGames,const fs::path& uninstallEntry);
std::string sha256File(const fs::path&);

// The Epic Games Store copy (docs/design/epic.md): the same game build with its own executable, DeathStranding.exe, and
// the Epic account in place of Steam's. Its install is found in the Epic Games Launcher's manifests
// (<ProgramData>\Epic\EpicGamesLauncher\Data\Manifests\*.item, JSON with AppName and InstallLocation) and in Legendary's
// installed.json (an object keyed by app name, each with install_path), and started through the Epic launcher, which
// hands the game its sign-in.
inline constexpr const char* EpicExe="DeathStranding.exe";
inline constexpr const char* EpicApp="c38f51843fdf4db0b24fc907b8d78221";
inline constexpr const char* EpicNamespace="0a9e3c5ab6684506bd624a849ca0cf39";
inline constexpr const char* EpicItem="202e7a517bac4c278cec2ea3cd4dec05";
enum class Store : uint8_t {None,Steam,Epic,Xbox};
const char* storeName(Store);   // "", "Steam", "Epic Games Store", "Xbox app"
// The game's executable in a folder: ds.exe (Steam) or DeathStranding.exe (Epic), whatever the letter case. A folder
// with both is a Steam folder (the Steam executable is the one Steam starts). A ds.exe beside the Xbox package's
// appxmanifest.xml naming this game is the Xbox copy (below). Empty path and Store::None: neither.
struct FoundExe {fs::path exe;Store store=Store::None;};
FoundExe gameExe(const fs::path& game);
// One Epic launcher manifest: its InstallLocation when it is this game's (AppName or MainGameAppName), else "".
std::string epicInstallLocation(const std::string& itemJson);
// Legendary's installed.json: this game's install_path, else "".
std::string legendaryInstallPath(const std::string& installedJson);
// Every Epic install of the game: each manifest in `manifestsDir` and each Legendary file, only folders that hold
// DeathStranding.exe, each once.
std::vector<fs::path> findEpicGames(const fs::path& manifestsDir,const std::vector<fs::path>& legendaryFiles);
// The Epic launcher's start address for the game (it signs the player in and passes the ownership token).
std::string epicLaunchUri();

// The Xbox app / PC Game Pass copy (docs/design/xbox.md): the Microsoft Store (GDK) package of the game, installed where
// the Xbox app chose: <drive>\<gaming root>\<folder>\Content, each drive's gaming roots named by its .GamingRoot file.
// Its executable is ds.exe, encrypted on disk (only the started game reads it), with the package's appxmanifest.xml
// beside it naming the package and its version. The Xbox app starts it (shell:AppsFolder\<family>!<app>) and signs
// the player in.
inline constexpr const char* XboxPackage="KOJIMAPRODUCTIONSCo.Ltd.DSDC";
inline constexpr const char* XboxFamily="KOJIMAPRODUCTIONSCo.Ltd.DSDC_98qq2hk7wynyj";
inline constexpr const char* XboxAppId="SubmissionMaster";
inline constexpr const char* XboxManifest="appxmanifest.xml";
// The package's version (1.4.1961.0) when the manifest's Identity is this game's package, else "".
std::string xboxPackageVersion(const std::string& appxManifest);
// "<package>_<version>" of the Xbox copy in `game` (the name coop-mod.json lists), "" when it is not one.
std::string xboxPackageOf(const fs::path& game);
// The folders a drive's .GamingRoot file names, relative to the drive ("XboxGames"): "RGBX", a 32-bit count, then
// that many UTF-16 names, each ended by a zero. Empty for anything else.
std::vector<std::string> gamingRoots(const std::string& gamingRootFile);
// Every Xbox install of the game below the gaming roots of these drives (each a drive's root folder, "C:\\"):
// <root>\<folder>\Content holding the package, each once.
std::vector<fs::path> findXboxGames(const std::vector<fs::path>& drives);
// The start address of the Xbox copy (the package's application, through the shell).
std::string xboxLaunchUri();

// The data folder under its earlier name, %LOCALAPPDATA%\DeathStrandingCoop (co-op saves, settings, player key, logs,
// the launcher's folder), moved to %LOCALAPPDATA%\OpenStrand. `local` is %LOCALAPPDATA%. Never deletes or overwrites a
// file, and running it again carries on where it stopped:
//  - no old folder: Nothing (every start after the first);
//  - the old or the new folder is a link or not a folder: Refused, nothing changed;
//  - `running` (the game, the earlier launcher or its server; an exception counts as running): Busy, nothing changed;
//  - no new folder: the old one is renamed in one step (Moved). Windows refuses while a file in it is open: Busy;
//  - both folders (Setup's working folder or a log came first): each entry the new folder lacks is moved in, a folder
//    both have is merged the same way, and an entry both have as a file stays in the old folder (`kept`), as does one
//    Windows will not move. Folders left empty go, the old folder too when empty: Merged, else Partial.
struct Migration {
    enum class Result : uint8_t {Nothing,Moved,Merged,Partial,Busy,Refused};
    Result result=Result::Nothing;
    std::vector<std::string> moved,kept;   // below the old folder, '/' between parts; kept ones with the reason
    std::string message;                   // for the player: what happened, and what to do when it is not done
};
Migration migrateData(const fs::path& local,const std::function<bool()>& running);
}
