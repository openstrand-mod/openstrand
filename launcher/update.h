#pragma once
// Update check: the launcher reads the project's release list, picks a newer version if the player's settings allow
// one, and (on the player's say-so) downloads the Setup asset, checks it against the SHA-256 published beside it and
// hands it back to run. Portable and network-free: the HTTPS call is a `Fetch` the caller supplies (update_win.h in the
// launcher, a stand-in in update_test.cpp). The only address this code lets a Fetch be asked for is the release list
// and the two assets of one release, all on github.com (`allowedUrl`); nothing about the player is sent. See
// ../docs/reference/features/auto-updates.md.
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace launcher::update {
inline constexpr const char* Repository="openstrand-mod/openstrand";
inline constexpr const char* ListUrl="https://api.github.com/repos/openstrand-mod/openstrand/releases?per_page=20";
inline constexpr const char* ReleasePage="https://github.com/openstrand-mod/openstrand/releases";
inline constexpr const char* SetupAsset="OpenStrand-Setup.exe";
inline constexpr const char* SetupHashAsset="OpenStrand-Setup.exe.sha256";
inline constexpr int64_t CheckInterval=24*60*60;        // seconds between automatic checks
inline constexpr size_t MaxListBytes=1024*1024;         // the release list
inline constexpr size_t MaxHashBytes=1024;              // the .sha256 asset
inline constexpr uint64_t MaxSetupBytes=256ull*1024*1024;   // the Setup asset

// A version as semver 2.0 reads it: 1.2.3, optionally -pre.release, +build ignored; a leading "v" is allowed.
struct Version {
    bool valid=false;
    uint64_t major=0,minor=0,patch=0;
    std::vector<std::string> pre;
    bool prerelease() const {return !pre.empty();}
};
Version parseVersion(const std::string&);
// Semver precedence: -1, 0 or 1. A version with a pre-release part is lower than the same without one. An invalid
// version is lower than any valid one.
int compare(const Version&,const Version&);

struct Release {
    std::string tag,page,setupUrl,hashUrl;
    Version version;
    uint64_t setupSize=0;
};
// The release list (GitHub's JSON array, or one release object). Drafts, entries with an unreadable version and
// releases without both assets are left out; a release address or asset address that is not the project's own is
// refused. Throws std::runtime_error when the text is not JSON.
std::vector<Release> parseReleases(const std::string& json);

// The player's settings (launcher.ini [launcher]): update_check (default on), update_prereleases (default off),
// update_last (UTC seconds of the last check), update_skipped (a version tag the player declined).
struct Settings {
    bool check=true,prereleases=false;
    int64_t last=0;
    std::string skipped;
};
Settings settingsFromIni(const std::string& ini);
std::vector<std::pair<std::string,std::string>> settingsPairs(const Settings&);

// Is an automatic check due? Only when switched on and at least a day since the last one (a clock set back counts
// as due).
bool due(const Settings&,int64_t now);
// The newest release newer than `current` that the settings allow: a pre-release version only with
// `prereleases`, and never the one the player skipped. Empty when there is none.
std::optional<Release> choose(const std::vector<Release>&,const std::string& current,const Settings&);

// The one-line hash file of a release: "<64 hex>  <name>" (sha256sum format, a "*" before the name allowed) or the
// bare hash. The name, when present, must be `name`. Returns the lowercase hash, empty when the text is not that.
std::string parseHash(const std::string& text,const std::string& name);
bool hashMatches(const std::string& bytes,const std::string& hex);

// May the launcher ask for this address? The release list, or an asset of a release under the project's own
// download path (https only).
bool allowedUrl(const std::string& url);
// The address of an asset of one release.
std::string assetUrl(const std::string& tag,const std::string& name);
// The file the download is kept in (inside the update folder), from the release tag; empty for a tag that is not a
// plain file name part.
std::string stagedName(const std::string& tag);

// Why an update must wait, one sentence for the player; empty when it can go ahead. Never during a game.
std::string blocked(bool gameRunning);

// One HTTPS GET: true with the final status and body (at most `maxBytes`, more is a failure), false when the
// network or TLS failed.
using Fetch=std::function<bool(const std::string& url,size_t maxBytes,int& status,std::string& body)>;

enum class State {Off,NotDue,Offline,Current,Available,Skipped,Failed};
struct Outcome {
    State state=State::Off;
    Release release;      // Available: the release offered
    std::string message;  // one sentence for the About page
    bool asked=false;     // a request was made (the caller then records the time)
};
// Check once. `force` is About's "Check for updates": it ignores the switch, the day and the skipped version.
// Offline (the request did not complete) and a refused or odd answer are different from "no update": the first is
// silent in the automatic check, the second a message.
Outcome check(const Fetch&,const std::string& current,const Settings&,int64_t now,bool force);
struct Download {
    bool ok=false;
    std::string bytes,message,sha256;   // sha256: the checksum the bytes were verified against (lowercase hex)
};
// Fetch the release's Setup and its hash, and return the Setup only when its size and SHA-256 match.
Download download(const Fetch&,const Release&);
}
