#pragma once
// The game's own online service in a co-op session (docs/design/online-coop.md): what may go out, and to whom.
//
// Off (the default) nothing reaches that service from a co-op session (network_policy.h). A player can turn it on for himself: his game
// then signs in with his own account, as it does without the mod, and this file decides about every single request the game makes. Only calls on
// the list below pass, only over HTTPS to the service's own hosts. What co-op would distort is refused: the leaderboards (a delivery made with friends
// is no fair entry), wiping calls, and the upload of walked paths, whose second half goes to a host nobody has named here. A call that is not on the list is refused, so a
// call of a later game version is never let through unread.
//
// Pure code (no Windows headers): redirect.cpp asks it from its WinHTTP hooks.
#include <string>

namespace redirect::service {
// closed: as ever, nothing passes. loopback: the lab's stand-in on this PC is asked under the same list, the service's hosts stay closed.
// open: the service's hosts, under the list.
enum class Access { closed, loopback, open };
// "" and "0" closed, "loopback", "1" open; anything else is an error.
bool parse(const std::wstring&, Access&);
// A host of the service: a name under its domain (never the domain's look-alikes).
bool host(const std::wstring& name);
// What a request is for: the sign-in, or the gateway call's name; empty when the path is neither. The game asks "…/auth/ds" and "…/NAME" or "…/e/NAME".
std::string call(const std::wstring& path);
enum class Kind { read, own, refused };   // read: only asks. own: says something this player did himself.
// Of one call by name; an unknown name is refused.
Kind kind(const std::string& call);
// The whole decision: the request may be sent.
bool passes(Access, const std::wstring& host, bool https, const std::wstring& path);
const wchar_t* name(Access);
const wchar_t* name(Kind);
}
