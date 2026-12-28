#pragma once
// How far a group invite reaches (docs/players/friends-elsewhere.md): an invite is a list of this PC's addresses, and a home network's address leads
// nowhere from another house. What the Host page says about it, and what a join says when nobody answered. Pure: no window, no network.
#include "vendor/coop_invite.h"
#include <cstdint>
#include <string>
#include <vector>
namespace launcher::reach {
enum class Place {Home,Vpn,Internet};                    // where an address leads: inside one home; to members of the same private network (Tailscale and the like); from anywhere
Place placeOf(uint32_t ip);                              // host byte order
struct Reach { bool home=false,vpn=false,internet=false; };
Reach of(const std::vector<ci_route>&);
enum class Router {Off,Asking,Open,Refused};             // the box "open my router's port": not ticked, being asked, open, or it did not work
// The line under the invite on the Host page.
std::string inviteLine(const Reach&,Router,bool steam=false);   // steam: friends with the Steam version come in through Steam
inline bool homeOnly(const Reach& r){return !r.vpn&&!r.internet;}
// Nobody answered at any of the invite's addresses. `mine`: this PC's own addresses.
std::string noAnswer(const std::vector<ci_route>& invite,const std::vector<uint32_t>& mine);
// The same, when the invite also led through Steam: why that did not work for this player.
enum class SteamEnd {NotSteam,NoSteam,Nobody,Refused};   // this copy is not the Steam version; Steam is not there; the host did not answer; the invite is an old one
std::string noSteamAnswer(SteamEnd,const std::string& why);
// The steps, for the button on the Host page.
std::string steps();
inline constexpr const char* Guide="https://github.com/openstrand-mod/openstrand/blob/main/docs/players/friends-elsewhere.md";
// "DSG-... 203.0.113.5": the invite and, behind it, the internet address of a host who forwards the port by hand. The address joins the invite's.
bool addTyped(ci_invite&,const std::string& text);
// The invite on the clipboard is this launcher's own (the host copied it for a friend): nothing to join. `key`: the group's, 0 none yet.
bool own(const ci_invite&,uint32_t key);
}
