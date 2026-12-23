#pragma once
// The Public servers list on the Play page: the launcher reads the server directory's list (docs/reference/server-directory.md,
// "Launcher list format"), pings each server itself and joins the one the player picks. Portable and window-free: the
// directory request is a `Fetch` the caller supplies (publiclist_win.h in the launcher, a socket one in the test), and the
// ping is a `Probe` over the same plain HTTP the launcher uses for a group server's rules (strand.h). See
// ../docs/reference/features/public-servers-list.md.
//
// Everything the directory sends is untrusted. Rows are checked with the limits the directory enforces on a heartbeat
// (directory/protocol.cpp `listing`); a row that fails is dropped, never repaired. A row can name only the server to join:
// its address, ports and prefix. Nothing in it reaches any other setting.
#include "core.h"
#include "update.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace launcher::publiclist {
inline constexpr size_t MaxBytes=1024*1024;   // one list; the directory keeps at most 1024 servers of about 460 bytes
inline constexpr size_t MaxRows=1024;         // the directory's own cap: a longer list is not from a directory
inline constexpr size_t MaxPinged=64;         // servers pinged (and offered) at once
inline constexpr unsigned PingTimeoutMs=2000; // one server's answer
inline constexpr int MaxPingMs=9999;
inline constexpr size_t MaxSetting=200;       // the directory address
inline constexpr size_t MaxPlaceBytes=16*1024;  // one placement answer: a listing row of about 460 bytes in a small envelope
inline constexpr size_t MaxRegions=64;        // regions offered for a quick join

using Fetch=update::Fetch;

struct Server {
    std::string id,name,address,prefix,region,preset,version,ownerKey;   // as listed; ownerKey is 64 hex digits
    unsigned port=0,relayPort=0;                                         // HTTP and UDP relay ports
    int players=0,capacity=0;
    int64_t expiresAt=0;                                                 // on the directory's clock
    bool reached=false;                                                  // its own answer arrived and named this server
    int pingMs=-1;                                                       // round trip of that answer
};
struct Options {bool loopback=false;};   // loopback addresses are only for a directory run on this PC in development
struct List {
    std::vector<Server> servers;
    int64_t time=0;                      // the directory's clock
    size_t refused=0,expired=0,total=0;  // rows dropped as invalid, as expired or duplicated, and rows read
};

// The directory address setting (launcher.ini [launcher] `directory`, no default): "http://HOST[:PORT][/PATH]" or https,
// no user name, query or fragment. Returns the address without a trailing slash; empty with `why` set when it is not one.
std::string directoryAddress(const std::string& setting,std::string& why);
// The only address the launcher asks the directory for.
std::string listUrl(const std::string& directory);
// The setting in launcher.ini ("" when none), and what to write back.
std::string settingFromIni(const std::string& ini);
std::vector<std::pair<std::string,std::string>> settingPairs(const std::string& directory);

// Is `address` a numeric IPv4 address a public server can have (not local, shared, reserved or multicast)?
bool publicAddress(const std::string& address,bool loopback=false);
// The list as the directory sends it. Throws std::runtime_error (one sentence) for text that is not a list: not JSON,
// another format, no `servers` array, more than MaxRows rows.
List parseList(const std::string& body,const Options& = {});

// One request for the list: the address the setting names, at most MaxBytes, status 200. Throws with a sentence for the
// player (no setting, the network, a refusal, a list that cannot be read).
List fetchList(const Fetch&,const std::string& setting,const Options& = {});

// One server's answer: true when the server at its address and port answered the rules request (GET
// /PREFIX/coop/policy), with the id it names itself. Called from several threads at once.
using Probe=std::function<bool(const Server&,std::string& answeredId)>;
using Clock=std::function<int64_t()>;   // milliseconds, monotonic
// The launcher's own Probe: plain HTTP to the listed address (strand.h), PingTimeoutMs for each step.
Probe policyProbe(unsigned timeoutMs=PingTimeoutMs);
// Ping one server: reached only when it answered and named the id the list gave it.
void ping(Server&,const Probe&,const Clock&);
// Ping the first MaxPinged servers one after another (the launcher runs `ping` on several threads instead) and drop
// the rest; returns how many were dropped.
size_t pingAll(std::vector<Server>&,const Probe&,const Clock&);
// Nearest first; servers that did not answer last; ties by name, then id.
void order(std::vector<Server>&);

// The regions the servers name, each once, sorted by name, at most MaxRegions. The region a quick join starts on: the
// player's `previous` choice when still listed, else the nearest server that answered (`ordered` is `order`'s result),
// else the first region; empty when there is none.
std::vector<std::string> regions(const std::vector<Server>&);
std::string defaultRegion(const std::vector<Server>& ordered,const std::vector<std::string>& regions,const std::string& previous);

// Quick join (docs/reference/server-directory.md "Placement"): ask the directory which server of a region a new player
// should join, with this launcher's release as `version`. The answer is as untrusted as the list.
// "ADDRESS/v1/place?region=R&version=V", both percent-encoded. Throws std::runtime_error for a region or version outside
// the directory's limits (1 to 32 and 1 to 64 bytes, UTF-8 without control characters).
std::string placeUrl(const std::string& directory,const std::string& region,const std::string& version);
struct Place {
    bool found=false;    // false: the directory has no server of the region with a free place
    Server server;       // a validated row, not yet pinged
    int64_t time=0;
};
// The directory's answer: a JSON object with `format` 1, an integer `time`, the `region` asked for and `server`, null or a
// row checked like a list row, live at `time`, of that region and of that version. Anything else throws one sentence.
Place parsePlace(const std::string& body,const std::string& region,const std::string& version,const Options& = {});
// The whole quick join up to the session: request, validate, ping the one server, refuse one that did not answer or is
// full. Returns the server for `join`, which checks it again. Throws a sentence for the player.
Server quickPlace(const Fetch&,const Probe&,const Clock&,const std::string& setting,const std::string& region,const std::string& version,const Options& = {});

// The project's own public server: Play online joins it with no invite and no directory. Its name in the address is known to everyone
// (openstrand-server --public-prefix); players are told apart by their keys. `reached`, `pingMs` and `players` are of the last look.
Server mainServer();
bool useMain(const std::string& addressPortPrefixId);   // a test copy (--dev-direct): "ADDRESS:PORT:PREFIX:SERVERID" stands for it; false: not that form
struct Day {std::string id,name,best;};   // the job of the day there, and who does it best today ("Bea, 31 points"; "" nobody yet)
struct MainNow {Server server;int online=-1;bool openPlay=false;std::string why;Day day;};   // day.id: "" none; online: -1 not known; why: "" when it can be joined
MainNow lookAtMain(const Clock&,unsigned timeoutMs=PingTimeoutMs);
MainNow readMain(Server,const std::string& policyBody,int64_t ms);                    // the same from its answer
Day readDay(const std::string& jobsBody);                                           // from its list of jobs; nothing in it when there is none, or it cannot be read
std::string mainLine(const MainNow&);                                               // "3 playing now, 24 ms"
// A link to a job there: openstrand://job/ID, or the web page's ...#job=ID. Its id (12 of 0-9a-z), "" when it is not one.
std::string jobLink(const std::string& text);
std::string jobLinkOf(const std::string& id);                                       // the web link to post

// One line for the list box: name, region, players/capacity, preset, version, ping.
std::string rowText(const Server&);
// Why this server cannot be joined now; empty when it can. Not answered, or full.
std::string cannotJoin(const Server&);
// The session for joining `server`, from the player's own session `mine`: the server's address, ports and prefix, and
// nothing else (name, colour, settings and keys stay the player's). Throws std::runtime_error with the reason when the
// server cannot be joined or its fields are not those of a public server.
Session join(const Server& server,Session mine,const Options& = {});
}
