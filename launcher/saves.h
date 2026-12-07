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

// ---- folders ----
// <local>/KojimaProductions/DeathStrandingDC, whatever the letter case on disk (the co-op tree is lower case).
std::filesystem::path gameFolder(const std::filesystem::path& local);
std::vector<uint32_t> accounts(const std::filesystem::path& gameFolder);
struct Checkpoint { std::string folder,bytes,title; };
std::optional<Checkpoint> newest(const std::filesystem::path& account);   // by the checkpoint's last write time
// That one folder's checkpoint, or nullopt with the reason (never another folder's: the caller asked for this one).
std::optional<Checkpoint> named(const std::filesystem::path& account,const std::string& folder,std::string* why=nullptr);
// Copy the ordinary saves (read only) into the co-op account folder; what was there moves to `aside`. The profile
// (settings and key bindings) is copied only when the co-op side has none. Returns the checkpoints copied.
int importOrdinary(const std::filesystem::path& from,const std::filesystem::path& to,const std::filesystem::path& aside);
}
