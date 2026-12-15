// The notice the launcher shows after the game crashed: which files count as evidence of a crash, which one is newest,
// and whether the player has not been told about it yet. The decision is a pure function of file names, times and sizes
// (no window, no game); `scan` only lists the folders. main.cpp shows the card and keeps the acknowledged time in launcher.ini
// (crash_seen_ms). Adapted from Stranded Together's FindCrashEvidence and UpdateCrashNotice (see CREDITS.md).
#pragma once
#include <filesystem>
#include <string>
#include <vector>
namespace launcher::crashcard {
// One file in a folder that may hold crash evidence. modifiedMs is UTC milliseconds since 1970.
struct File {
    std::string name;
    long long modifiedMs=0,size=0;
    bool inGameFolder=false;   // beside ds.exe (only there is error.txt the game's crash report)
};
// The newest evidence of a crash. newestMs 0 = none.
struct Evidence {
    long long newestMs=0;
    std::string what;          // "the game's crash report (error.txt)" or "a crash record of the game with the mod (<file>)"
    std::string file;          // the evidence's file name
};
// A file name of OpenStrand's own that records a crash of the game or of the proxy inside it: a `.crash` marker or a `.dmp`
// beside the session logs (<UTC date>-<time>_game|proxy_p<pid>), or a legacy `crash-*.dmp` in redirect-data. Not the
// launcher's or the server's own crash, and not a test file.
bool isGameCrashRecord(const std::string& name);
// A file made by a test (a name with a "test" part, such as crash-1234-test.dmp): never a crash the player saw.
bool isTestName(const std::string& name);
// Empty files, test files, other names and a game-folder file other than error.txt do not count.
Evidence newest(const std::vector<File>& files);
struct Card {
    bool show=false;
    long long newestMs=0;      // what Dismiss or Send diagnostics acknowledges
    std::string text;
};
// The card, or none: there is newer evidence than the acknowledged time, the game is not running (it may still be
// writing its report), and the evidence is not older than maxAgeMs (a crash from a long time ago, found by a launcher that
// has no acknowledged time yet, is not news). utcOffsetSeconds is local time minus UTC, for the time in the sentence.
constexpr long long DefaultMaxAgeMs=7LL*24*3600*1000;
Card decide(const Evidence&,long long acknowledgedMs,long long nowMs,bool gameRunning,long long utcOffsetSeconds,long long maxAgeMs=DefaultMaxAgeMs);
// The game's process id in a crash record's name (<stamp>_game|proxy_p<pid>.crash|.dmp, crash-<pid>-<id>.dmp): its proxy log is
// <stamp>_proxy_p<pid>.log in data\logs. Empty for error.txt and other names.
std::string pidOf(const std::string& name);
// The modules the proxy refused (MODULE_REFUSE lines of its log), each once, in order, at most `limit`. A third-party
// file in the game folder (a dxgi.dll of a frame limiter, say) can ask for one of its own from elsewhere, take the refusal
// badly and bring the game down (a tester, 2026-12-15): the card then names it and the player's way to allow it.
std::vector<std::string> refusedModules(const std::string& proxyLog,size_t limit=3);
// The card's added sentence for those modules; empty for none.
std::string refusedNote(const std::vector<std::string>& modules);
// "2026-12-09 14:03" for UTC milliseconds shifted by an offset.
std::string clockText(long long utcMs,long long utcOffsetSeconds);
// The files that can hold evidence: data\logs, data\redirect-data (names only; nothing is read) and the game folder's
// error.txt. A folder that is missing or unreadable contributes nothing. Links are skipped.
std::vector<File> scan(const std::filesystem::path& dataDir,const std::filesystem::path& gameDir);
}
