// Game-free tests for what of a player's Steam account goes to the players' own server (steam_private.h). Each MUTANT_STEAM_* build must fail.
// That the server still reads the player out of what is left of a ticket is checked beside its reader, with the same text (world/front_test.cpp).
#include "steam_private.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace redirect::steam;
static std::wstring sent(const std::wstring& path) { return plain(path).path; }
int main() {
    // A ticket as Steam makes one: length 20, the token, the Steam id 76561198265685624, then what proves it.
    const std::wstring head = L"14000000", token = L"aabbccddeeff0011", id = L"7856341201001001", proof = std::wstring(400, L'7');
    const std::wstring ticket = head + token + id + proof, ask = L"?provider=steam&display_name=&code=";

    // A server that knows its players by name gets nothing of it.
    for(auto address : {L"/public/t/Abc123/auth/ds", L"/t/Abc123/auth/ds", L"/w77/k/p5/auth/ds", L"/k/NAME/auth/ds"}) {
        const auto r = plain(address + ask + ticket);
        CHECK(r.signIn && r.named && !r.friends);
        CHECK(r.path == address + ask + L"00");
    }
    // A server that knows them by Steam account reads the same player as before, and gets neither the token nor the proof.
    for(auto address : {L"/auth/ds", L"/w305419896/auth/ds", L"/k/auth/ds", L"/odd//w1/auth/ds"}) {
        const auto r = plain(address + ask + ticket);
        CHECK(r.signIn && !r.named);
        CHECK(r.path == address + ask + head + std::wstring(16, L'0') + id);
        CHECK(r.path.substr(r.path.find(L"code=") + 5) == L"1400000000000000000000007856341201001001");   // world/front_test.cpp reads this one
        CHECK(r.path.find(token) == std::wstring::npos && r.path.find(L"7777") == std::wstring::npos);
    }
    // No Steam ticket (the Epic copy, the Xbox app's): what is empty stays empty, anything else goes out as nothing.
    CHECK(sent(L"/w1/k/p5/auth/ds?provider=steam&display_name=&code=") == L"/w1/k/p5/auth/ds?provider=steam&display_name=&code=");
    for(auto other : {L"1400", L"eyJhbGciOiJSUzI1NiJ9.eyJzdWIiOiJwbGF5ZXIifQ.c2lnbmF0dXJl-and-more", L"x"}) CHECK(sent(L"/auth/ds?code=" + std::wstring(other)) == L"/auth/ds?code=00");
    // Wherever it stands, however often, and on an address nobody knows; what is beside it stays.
    CHECK(sent(L"/auth/ds?code=" + ticket + L"&provider=steam&code=" + ticket) == L"/auth/ds?code=" + head + std::wstring(16, L'0') + id + L"&provider=steam&code=" + head + std::wstring(16, L'0') + id);
    CHECK(sent(L"/elsewhere?code=" + ticket).find(L"7777") == std::wstring::npos);
    CHECK(sent(L"/auth/ds?display_name=code&barcode=77") == L"/auth/ds?display_name=code&barcode=77");
    // Every other request goes out as the game wrote it.
    for(auto same : {L"", L"/", L"/public/gate/e/getVersion", L"/public/gate/e/reverseLookup", L"/a?", L"/a?&", L"/a?x=1&y"}) CHECK(sent(same) == same && !plain(same).signIn);

    // The friends' list: known by its call, its ids blanked in any cut, all else as it was.
    CHECK(plain(L"/public/gate/e/reverseLookup").friends && plain(L"/gate/reverseLookup?x=1").friends && plain(L"reverseLookup").friends);
    CHECK(!plain(L"/gate/e/lookup").friends && !plain(L"/gate/e/reverseLookup/x").friends && !plain(L"/reverseLookup/e/lookup").friends);
    const std::string list = "{\"data\":\"{\"p\":\"steam\", \"bs\":[\"76561198265685624\", \"76561197960265728\"]}\"}";
    const std::string blank = "{\"data\":\"{\"p\":\"steam\", \"bs\":[\"00000000000000000\", \"00000000000000000\"]}\"}";
    for(size_t cut = 0; cut <= list.size(); ++cut) {
        auto a = list.substr(0, cut), b = list.substr(cut);
        blankIds(a.data(), a.size());blankIds(b.data(), b.size());
        CHECK(a + b == blank);
    }
    blankIds(nullptr, 0);
    if(failures) return 1;
    std::puts("PASS: what of a Steam account goes to the players' own server: no ticket, no friends' ids");
    return 0;
}
