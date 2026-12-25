#pragma once
// What of a player's Steam account goes to the players' own server: as little as that server needs.
//
// The game signs in with ?provider=steam&display_name=&code=<its Steam session ticket>, and asks reverseLookup with the Steam ids of the player's Steam
// friends. Both are meant for the publisher's service, over HTTPS. The mod points the game at the players' own server (mod/online.h), over plain HTTP, so
// without this file the ticket could be read on the way and by whoever runs that server, and shown to the publisher's service as the player while it is valid.
//
// - The ticket never travels over plain HTTP. A server that knows its players by name (/t/TICKET of the launcher, /k/NAME) reads nothing in its place. A
//   server that knows them by Steam account (a friend's, without player keys) reads the Steam id out of the ticket's first bytes: those are kept, with the
//   token among them blanked, so a player stays who he was there and any server reads it as before.
// - The friends' Steam ids are blanked where the server knows its players by name: it finds nobody by a Steam id, so its answer is the same.
//
// The publisher's own service (HTTPS, the normal game and co-op with that service on) is never touched.
// Pure code (no Windows headers): redirect.cpp asks it from its WinHTTP hooks.
#include <cstddef>
#include <string>

namespace redirect::steam {
// How a request opened over plain HTTP is sent.
struct Request {
    std::wstring path;          // as it goes out
    bool signIn = false;        // it carried a sign-in's code
    bool named = false;         // the address names the player: the server needs no Steam account
    bool friends = false;       // its body lists the player's Steam friends
};
Request plain(const std::wstring& path);
// A part of a friends' list on its way out: every digit becomes 0, in place. The length, the quotes and so the JSON stay as they are, and a list sent in
// several parts needs no knowledge of the others.
void blankIds(char* body, size_t size);
}
