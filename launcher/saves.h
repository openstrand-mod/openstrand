#pragma once
// Co-op saves the launcher moves around: a player can copy the ordinary saves into the co-op data once, and the save
// format is read here (the host's save of a shared story, the test saves). Portable and game-free.
//
// Save container and stream cipher: after mi5hmash/DeathStrandingSaveDataResigner (MIT), re-implemented here.
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace launcher::saves {
inline constexpr size_t MaxSave=16u<<20,ChunkBytes=1024,TitleMax=160;
inline constexpr const char* InstallFolder="manualsave0";
uint32_t crc32(const std::string& bytes);

// ---- the file ----
// A checkpoint is three decimal sizes, a text header, a picture and the encrypted block; a profile is the block alone.
// The block names the account it belongs to ("steam_<64-bit id>") and the game refuses another account's file.
struct Info { bool checkpoint=false;std::string user,title; };   // title: the header's Title, decoded, at most TitleMax bytes
Info inspect(const std::string& file);                            // throws when this is not a save
std::string resign(const std::string& file,const std::string& user);
std::string userForAccount(uint32_t account);                     // the folder name under DeathStrandingDC is the account
bool saveFolder(const std::string& name);                         // autosaveN, manualsaveN, quicksaveN

// ---- the player's account (docs/design/epic.md, docs/design/xbox.md) ----
// Which store the game copy is from decides the account: Steam's is the 32-bit number that names the folder under
// <Local>\KojimaProductions\DeathStrandingDC; the Epic copy's is the 32 hex digits of the Epic account id, a folder
// under <LocalLow>\KojimaProductions\DeathStrandingDC (the co-op tree has `local` and `locallow` beside each other).
// The Xbox app's copy keeps its saves in its package's folder under Local, in one named <user>_<title> (16 and 32 hex
// digits); the save user is another name, "ms_" and 32 hex digits, that only a file in there tells (the profile).
// A number converts to a Steam account, so a Steam caller can pass the number.
enum class Store {Steam,Epic,Xbox};
inline constexpr const char* XboxSaves="Packages/KOJIMAPRODUCTIONSCo.Ltd.DSDC_98qq2hk7wynyj/SystemAppData/xgs";
struct Account {
    Store store=Store::Steam;uint32_t steam=0;std::string epic,xbox,xboxUser;   // epic: 32 lower-case hex digits; xbox: the folder name; "" while not known
    Account()=default;
    Account(uint32_t number):steam(number) {}
    static Account unknownEpic() {Account a;a.store=Store::Epic;return a;}
    static Account unknownXbox() {Account a;a.store=Store::Xbox;return a;}
    bool known() const {return store==Store::Steam?steam!=0:store==Store::Epic?!epic.empty():!xbox.empty()&&!xboxUser.empty();}
    std::string folder() const;        // the folder name in the store's game folder: the number, the Epic id, or the Xbox folder's name
    std::string user() const;          // the save user string (userFor)
    const char* root() const;          // "local" (Steam, Xbox) or "locallow" (Epic): the folder of the co-op tree, and of the real profile
};
bool operator==(const Account&,const Account&);
inline bool operator!=(const Account& a,const Account& b) {return !(a==b);}
bool validEpicId(const std::string&);                // exactly 32 hex digits
bool validXboxFolder(const std::string&);            // <16 hex digits>_<32 hex digits>
std::optional<Account> epicAccount(const std::string& id);   // validated, lower-cased; nullopt when it is not an Epic id
// The folder name and save user of an Xbox copy's saves, validated and lower-cased; nullopt when they are not.
std::optional<Account> xboxAccount(const std::string& folder,const std::string& user);
// The save user string the game checks a save against. Steam: "steam_<64-bit id>". Epic: "epic_<account id>" (the 32 hex digits
// of the folder name), seen in the Epic copy's profile. Xbox: what the profile names. Keep the rule in this one function.
std::string userFor(const Account&);
// Where the account's game folder is: the real profile (`localAppData` is %LOCALAPPDATA%; the Epic copy's is its sibling
// LocalLow) or the co-op tree (<data>\redirect-data\<root>).
std::filesystem::path profileRoot(const Account&,const std::filesystem::path& localAppData);
std::filesystem::path coopRoot(const Account&,const std::filesystem::path& data);
// Why the account is not known, in player words (the store decides what to tell the player to do).
std::string unknownWhy(Store);

// ---- folders ----
// <local>/KojimaProductions/DeathStrandingDC, whatever the letter case on disk (the co-op tree is lower case).
std::filesystem::path gameFolder(const std::filesystem::path& local);
// The folder that holds a store's account folders, under its profileRoot or coopRoot: gameFolder, or the Xbox package's.
std::filesystem::path gameFolder(Store,const std::filesystem::path& root);
std::vector<uint32_t> accounts(const std::filesystem::path& gameFolder);
// The Epic account ids in a game folder: sub-folders named by 32 hex digits, nothing else (the game made them).
std::vector<std::string> epicAccounts(const std::filesystem::path& gameFolder);
// The most recently written of those over several game folders (the first folder that has any wins; within it the newest).
std::optional<Account> newestEpicAccount(const std::vector<std::filesystem::path>& gameFolders);
// The Xbox save folders in a game folder, by name, and the account of the one whose profile was written last over several
// game folders (as above). A folder without a readable profile names no save user, so it is no account yet.
std::vector<std::string> xboxFolders(const std::filesystem::path& gameFolder);
std::optional<Account> newestXboxAccount(const std::vector<std::filesystem::path>& gameFolders);
struct Checkpoint { std::string folder,bytes,title; };
std::optional<Checkpoint> newest(const std::filesystem::path& account);   // by the checkpoint's last write time
// That one folder's checkpoint, or nullopt with the reason (never another folder's: the caller asked for this one).
std::optional<Checkpoint> named(const std::filesystem::path& account,const std::string& folder,std::string* why=nullptr);
// Copy the ordinary saves (read only) into the co-op account folder; what was there moves to `aside`. The profile
// (settings and key bindings) is copied only when the co-op side has none. Returns the checkpoints copied.
int importOrdinary(const std::filesystem::path& from,const std::filesystem::path& to,const std::filesystem::path& aside);
}
