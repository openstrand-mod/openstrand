// Game-free tests for what a co-op session may ask of the game's own online service (game_service.h). Each MUTANT_SERVICE_* build must fail.
#include "game_service.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace redirect::service;
int main() {
    Access a = Access::open;
    CHECK(parse(L"", a) && a == Access::closed);
    CHECK(parse(L"loopback", a) && a == Access::loopback);
    CHECK(parse(L"1", a) && a == Access::open);
    CHECK(parse(L"0", a) && a == Access::closed);
    for(auto bad : {L"open", L"true", L"2", L"1 ", L"Loopback"}) CHECK(!parse(bad, a));

    CHECK(host(L"prod-pc-15.wws-gs2.com") && host(L"PROD-PC-15.WWS-GS2.com."));
    CHECK(!host(L"wws-gs2.com") && !host(L"evilwws-gs2.com") && !host(L"prod.wws-gs2.com.example.com") && !host(L"") && !host(L"clientconfig.api.wwsga.me"));

    CHECK(call(L"/auth/ds") == "auth" && call(L"/w77/k/NAME/auth/ds") == "auth" && call(L"/auth/ds?x=1") == "auth");
    CHECK(call(L"/ds/gate/e/createObject") == "createObject" && call(L"/gate/lookup") == "lookup" && call(L"/gate/e/lookup?a=/auth/ds") == "lookup");
    for(auto bad : {L"", L"auth/ds", L"/auth", L"/x/auth", L"/e/", L"/gate/%63reateObject", L"/gate//lookup", L"/gate/../lookup", L"/gate\\lookup", L"/gate/look up"}) CHECK(kind(call(bad)) == Kind::refused);
    CHECK(kind(call(L"/auth/deleteAll")) == Kind::refused);

    // What only asks, what this player did himself, what never goes.
    for(auto c : {"auth", "getVersion", "findQpidObjects", "getQpidObjects", "findMissions", "getLikeHistory", "lookup"}) CHECK(kind(c) == Kind::read);
    for(auto c : {"createObject", "deleteObject", "sendLike", "addMissions", "devoteHighwayResources", "setStrand"}) CHECK(kind(c) == Kind::own);
    for(auto c : {"putRankingRecords", "updateRankingRecords", "deletePlayerRankingRecords", "deleteAll", "createRoad", "reserveRoadUpload", "deleteRoads", "somethingNew", "createobject", ""}) CHECK(kind(c) == Kind::refused);

    const std::wstring real = L"prod-pc-15.wws-gs2.com", create = L"/ds/gate/e/createObject", rank = L"/ds/gate/e/putRankingRecords";
    CHECK(!passes(Access::closed, real, true, create) && !passes(Access::closed, L"127.0.0.1", false, create));
    CHECK(passes(Access::open, real, true, create) && passes(Access::open, real, true, L"/auth/ds"));
    CHECK(!passes(Access::open, real, false, L"/auth/ds"));                  // never in the open
    CHECK(!passes(Access::open, real, true, rank));
    CHECK(!passes(Access::open, L"example.com", true, create));
    // The lab's stand-in: the same list, and the service itself stays closed.
    CHECK(passes(Access::loopback, L"127.0.0.1", false, create) && !passes(Access::loopback, L"127.0.0.1", false, rank));
    CHECK(!passes(Access::loopback, real, true, create) && !passes(Access::loopback, real, true, L"/auth/ds"));
    for(auto odd : {L"127.example.com", L"localhost.example.com", L"127.0.0.1.example.com"}) CHECK(!passes(Access::open, odd, true, create));
    if(failures) return 1;
    std::puts("PASS: the game's own online service in co-op: hosts, calls, the closed door");
    return 0;
}
