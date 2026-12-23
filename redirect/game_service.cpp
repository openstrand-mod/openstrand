#include "game_service.h"
#include <algorithm>
#include <cstring>
#include <iterator>

namespace redirect::service {
namespace {
std::wstring lower(std::wstring s) { for(auto& c : s) if(c >= L'A' && c <= L'Z') c = wchar_t(c - L'A' + L'a'); return s; }
struct Row { const char* call; Kind kind; };
// Every call the game can make (its own descriptors, "otgc://gateway/…"; docs/design/online-coop.md has the table with the reasons).
const Row Rows[] = {
    {"auth", Kind::read},                                   // the player's own sign-in
    {"getVersion", Kind::read}, {"findQpidObjects", Kind::read}, {"getQpidObjects", Kind::read}, {"findMissions", Kind::read},
    {"getMissionsInProgress", Kind::read}, {"getOrderedMissions", Kind::read}, {"getHighwayResources", Kind::read},
    {"getLikeHistory", Kind::read}, {"getPlayerProfile", Kind::read}, {"getRelationships", Kind::read}, {"getWastedBaggages", Kind::read},
    {"getLatestRank", Kind::read}, {"getPlayerRankingRecords", Kind::read}, {"getRankingSchedules", Kind::read},
    {"findRoads", Kind::read}, {"getRoadData", Kind::read}, {"lookup", Kind::read}, {"reverseLookup", Kind::read},
    {"createObject", Kind::own}, {"updateObject", Kind::own}, {"deleteObject", Kind::own}, {"refreshObject", Kind::own},
    {"updateObjectsTag", Kind::own}, {"setConstructionMaterials", Kind::own}, {"setRecycleMaterials", Kind::own},
    {"devoteHighwayResources", Kind::own}, {"deleteHighwayResources", Kind::own}, {"sendLike", Kind::own}, {"sendHighwayLikes", Kind::own},
    {"addMissions", Kind::own}, {"addMissionOrder", Kind::own}, {"setMissionProgress", Kind::own}, {"deleteMissions", Kind::own},
    {"putWastedBaggages", Kind::own}, {"deleteWastedBaggages", Kind::own}, {"setPlayerProfile", Kind::own}, {"setStrand", Kind::own},
    // Refused on purpose, listed so that a reader sees they were not forgotten.
    {"putRankingRecords", Kind::refused}, {"updateRankingRecords", Kind::refused}, {"deletePlayerRankingRecords", Kind::refused},
    {"deleteAll", Kind::refused},
    {"createRoad", Kind::refused}, {"reserveRoadUpload", Kind::refused}, {"refreshRoad", Kind::refused}, {"deleteRoads", Kind::refused},
};
}
bool parse(const std::wstring& s, Access& out) {
    if(s.empty() || s == L"0") { out = Access::closed; return true; }
    if(s == L"loopback") { out = Access::loopback; return true; }
    if(s == L"1") { out = Access::open; return true; }
    return false;
}
bool host(const std::wstring& name) {
    auto h = lower(name);
    if(h.size() > 1 && h.back() == L'.') h.pop_back();
#if defined(SERVICE_PROBE_TAIL)
    const std::wstring tail = SERVICE_PROBE_TAIL;   // build/service-outside.dll only (Makefile): never shipped, never beside a game
#elif !defined(MUTANT_SERVICE_HOST_LOOSE)
    const std::wstring tail = L".wws-gs2.com";
#else
    const std::wstring tail = L"wws-gs2.com";
#endif
    return h.size() > tail.size() && h.compare(h.size() - tail.size(), tail.size(), tail) == 0;
}
std::string call(const std::wstring& raw) {
    std::string path;
    for(auto c : raw) {
        if(c == L'?' || c == L'#') break;
        if(c < 33 || c > 126 || c == L'%' || c == L'\\') return {};   // an escaped or foreign spelling is not read, so not passed
        path += char(c);
    }
    if(path.empty() || path[0] != '/') return {};
    if(path.find("//") != std::string::npos || path.find("/.") != std::string::npos) return {};
    const std::string signIn = "/auth/ds";
#ifndef MUTANT_SERVICE_AUTH_ANYWHERE
    if(path.size() >= signIn.size() && path.compare(path.size() - signIn.size(), signIn.size(), signIn) == 0) return "auth";
#else
    if(path.find("/auth") != std::string::npos) return "auth";
#endif
    auto name = path.substr(path.find_last_of('/') + 1);
    return name == "auth" ? std::string() : name;
}
Kind kind(const std::string& name) {
    auto at = std::find_if(std::begin(Rows), std::end(Rows), [&](const Row& r) { return name == r.call; });
#ifndef MUTANT_SERVICE_UNKNOWN_PASSES
    return at == std::end(Rows) ? Kind::refused : at->kind;
#else
    return at == std::end(Rows) ? Kind::read : at->kind;
#endif
}
bool passes(Access access, const std::wstring& name, bool https, const std::wstring& path) {
    if(access == Access::closed) return false;
    const auto h = lower(name);
    const bool here = h == L"localhost" || (h.compare(0, 4, L"127.") == 0 && h.find_first_not_of(L"0123456789.") == std::wstring::npos);
#ifndef MUTANT_SERVICE_LOOPBACK_OPENS
    const bool there = access == Access::open && host(name);
#else
    const bool there = host(name);
#endif
    if(!here && !there) return false;
#ifndef MUTANT_SERVICE_PLAIN
    if(there && !https) return false;   // the account's sign-in never travels in the open
#else
    (void)https;
#endif
#ifndef MUTANT_SERVICE_ALL_CALLS
    return kind(call(path)) != Kind::refused;
#else
    return true;
#endif
}
const wchar_t* name(Access a) { return a == Access::open ? L"open" : a == Access::loopback ? L"loopback" : L"closed"; }
const wchar_t* name(Kind k) { return k == Kind::read ? L"read" : k == Kind::own ? L"own" : L"refused"; }
}
