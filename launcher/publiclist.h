#pragma once
// The server Play online joins: the project's own, looked at before it is offered, the links to its jobs and the session
// built for joining it. Portable and window-free. See ../docs/players/launcher.md#playing-on-the-main-server.
#include "core.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace launcher::publiclist {
inline constexpr unsigned PingTimeoutMs=2000; // the server's answer

struct Server {
    std::string id,name,address,prefix;
    unsigned port=0,relayPort=0;                                         // HTTP and UDP relay ports
    int players=0,capacity=0;
    bool reached=false;                                                  // its own answer arrived and named this server
    int pingMs=-1;                                                       // round trip of that answer
};
struct Options {bool loopback=false;};   // loopback addresses are only for a server run on this PC in development

// Is `address` a numeric IPv4 address a public server can have (not local, shared, reserved or multicast)?
bool publicAddress(const std::string& address,bool loopback=false);
using Clock=std::function<int64_t()>;   // milliseconds, monotonic

// The project's own public server: Play online joins it with no invite. Its name in the address is known to everyone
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

// Why this server cannot be joined now; empty when it can. Not answered, or full.
std::string cannotJoin(const Server&);
// The session for joining `server`, from the player's own session `mine`: the server's address, ports and prefix, and
// nothing else (name, colour, settings and keys stay the player's). Throws std::runtime_error with the reason when the
// server cannot be joined or its fields are not those of a public server.
Session join(const Server& server,Session mine,const Options& = {});
}
