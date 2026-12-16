#pragma once
// Test saves: a pack of ready-made co-op saves the player can start from (Saves tab, "Test saves"). The pack is a
// separate download beside each release (openstrand-test-saves-<version>.zip), never part of the repository;
// tools/make_test_saves.py builds it. Portable and game-free; the window and the command line only call it.
//
// The pack: test-saves.json at its root (schema 1, below) and one folder per set holding checkpoint folders
// (<set id>/<autosaveN|manualsaveN|quicksaveN>/checkpoint.dat), nothing else. Read straight from the zip (entries
// stored, not compressed: the saves are encrypted and do not compress) or from an extracted folder. Every file is
// checked against the manifest's size and SHA-256 before it is used.
//
//   {"schema":1,"version":"0.1.0-alpha.1","sets":[{"id":"ep3-28h","title":"...","description":"...","episode":3,
//    "play_time":"28 h","source":"...","files":[{"path":"ep3-28h/manualsave0/checkpoint.dat","sha256":"...",
//    "size":123}]}]}
//
// The first file of a set is the checkpoint Continue should load: it is written last.
#include "saves.h"
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace launcher::testsaves {
inline constexpr const char* Manifest="test-saves.json";
inline constexpr const char* FolderName="test-saves";                       // <launcher folder>\test-saves\ (extracted)
inline constexpr const char* ZipPrefix="openstrand-test-saves-";   // <prefix><version>.zip beside the launcher
inline constexpr const char* LegacyZipPrefix="deathstranding-coop-test-saves-";   // the same, released under the earlier name
inline constexpr const char* ReleasePage="https://github.com/openstrand-mod/openstrand/releases";
inline constexpr size_t ManifestMax=1u<<20,SetsMax=200,FilesMax=64,DescriptionMax=2000;

// A pack that cannot be used as it is (missing pieces, a file that does not match the manifest, a file the manifest
// does not list): the command line's exit code 3.
struct PackError:std::runtime_error {using std::runtime_error::runtime_error;};

std::string sha256(const std::string& bytes);   // lower-case hex

struct File {std::string path,sha256;uint64_t size=0;};
struct Set {std::string id,title,description,playTime,source;int episode=0;std::vector<File> files;};   // episode 0: not given
class Pack {
    struct Entry {uint64_t offset=0,size=0;uint32_t crc=0;};
    std::filesystem::path where;bool zip=false;std::map<std::string,Entry> entries;
    std::string raw(const std::string& path) const;
public:
    std::string version;std::vector<Set> sets;
    // A zip (by its extension) or a folder with test-saves.json. Throws PackError when it is not a usable pack.
    static Pack open(const std::filesystem::path&);
    const std::filesystem::path& location() const {return where;}
    const Set* find(const std::string& id) const;
    std::string read(const File&) const;   // the bytes, size and SHA-256 checked (PackError otherwise)
};
// The manifest alone (also what the pack's files are checked against). Throws PackError.
void parseManifest(const std::string& text,std::string& version,std::vector<Set>& sets);
// Where the pack is: <launcher folder>\test-saves\ with its manifest, else the newest-version
// openstrand-test-saves-*.zip beside the launcher. nullopt: there is none.
std::optional<std::filesystem::path> find(const std::filesystem::path& launcherFolder);
// "0.1.0-alpha.10" after "0.1.0-alpha.9": digit runs compare as numbers.
bool versionBefore(const std::string& a,const std::string& b);

// The co-op account folder test saves go into: <data>\redirect-data\local\KojimaProductions\DeathStrandingDC\<account>, for the Epic copy
// ...\redirect-data\locallow\...\<Epic account id>.
// Never the ordinary saves under %LOCALAPPDATA%\KojimaProductions (`local` is that folder's parent, only for the check).
std::filesystem::path coopAccount(const std::filesystem::path& data,const std::filesystem::path& local,const saves::Account& accountId);

// One set, installed: its checkpoints re-signed for `accountId` replace the co-op saves of `account`, which move to
// `aside` first (never deleted). Every file is read and checked before anything changes. Returns the saves moved.
// A checkpoint that `known` lists as damaged (the end of this file) is installed repaired.
// The two SHA-256s, the hex XOR of the last bytes, the file's size (re-signing between steam_<64-bit id>s keeps it).
struct Damage {const char* damaged;const char* repaired;const char* mask;uint64_t size;};
extern const std::vector<Damage> KnownDamage;                                // testsaves_repairs.inc
int use(const Pack&,const Set&,const std::filesystem::path& account,const saves::Account& accountId,const std::filesystem::path& aside,
        const std::vector<Damage>& known=KnownDamage);

// The command line (and the window's) steps: exit codes 0 done, 1 failed, 3 pack missing or damaged, 4 the game is
// running. `allowed` is backupAllowed(gameRunning) from the caller. `now` names the backup folder.
inline constexpr int ExitOk=0,ExitFailed=1,ExitPack=3,ExitRunning=4;
struct Outcome {int code=ExitFailed;std::string message;std::filesystem::path aside;int moved=0;};
Outcome useCommand(const std::optional<std::filesystem::path>& pack,const std::string& id,const std::filesystem::path& data,
                   const std::filesystem::path& local,const saves::Account& accountId,bool allowed,long long now);
Outcome listCommand(const std::optional<std::filesystem::path>& pack);   // message: "id<TAB>title" lines

// ---- checkpoints the re-sign damaged before 2026-11-24 ----
// Until then the re-sign (saves.cpp, tools/make_test_saves.py) encrypted a block's last n%8 bytes with the first half
// of the key. Re-signed to an id of another length, a checkpoint kept up to seven wrong bytes at its end and the game
// says "Save data is corrupted, and cannot be loaded." The 0.1.0-alpha.1 pack shipped 36 of complete-100's 63
// checkpoints that way; the launcher copied them unchanged to the player's account, and the lobby and the story
// catch-up to a guest's. A file is known by the SHA-256 of it re-signed for the pack's placeholder account
// (saves::userForAccount(0)), and changed only when the repaired file, re-signed the same way, is the rebuilt pack's
// file exactly: a whole file, or any file not in the table, is never touched. The table: testsaves_repairs.inc
// (tools/pack_repairs.py).
// `file` (a checkpoint signed for any account) repaired for the same account, or nullopt.
std::optional<std::string> repaired(const std::string& file,const std::vector<Damage>& known=KnownDamage);
struct Repairs {int count=0;std::filesystem::path aside;std::vector<std::string> lines;};   // lines: "<account>/<folder>: ..."
// Every checkpoint of every co-op account (<data>\redirect-data\local\...\DeathStrandingDC\<account>\<save folder>),
// linked files and folders left alone. Each damaged file is first copied to
// <data>\backups\before-save-repair-<now>[-n]\<account>\<folder>\checkpoint.dat, then the repaired one replaces it.
// The caller runs it only while the game is closed.
Repairs repairCoopSaves(const std::filesystem::path& data,long long now,const std::vector<Damage>& known=KnownDamage);
}
