#pragma once
// A private server for the game's online layer (opt-in, config key `online_server`; game_offsets.md "Sign-in").
// The game keeps the address it signs in to in one string, and only signs in when its title menu's login message
// arrives, which this build never sends by itself in a modded copy. With `online_server` the mod points that string
// at the players' own server, makes the gateway bodies plain JSON (the game encrypts them under a key of the
// publisher's service, which a private server neither has nor needs) and asks the game's login task to sign in, the
// same call the menu makes. The address is
// numeric and either loopback or the listed server's: the publisher's service is never a valid value, and the proxy's
// network policy refuses anything else whatever this says.
#include "config.h"
#include "discovery.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
namespace mod::online {
// What the game's login task says. taskState 2 = running, 3 = done; step 7 = signed in, 8 = failed.
struct State { bool present=false;uint32_t taskState=0;uint8_t step=0;uint32_t error=0;
    bool signedIn() const {return present&&step==7;} bool busy() const {return present&&taskState==2&&step!=7&&step!=8;}
    // The task's Steam ticket listener (0x34714a0) sets step 3 for ANY ticket answer that reaches this process, also
    // when the task is done: another game on the same Steam account asking for its own ticket (the second of two copies
    // started on one PC) leaves a signed-in game at state 3 step 3, which nothing moves on (the update runs only while
    // the state is 2, a new request is refused while +0x309 is set). The game then counts as signed out for good: no
    // mission, object or like call (each asks the step through 0x346f680, the mission manager's +0x46c).
    bool knocked() const {return present&&taskState==3&&step==3;}
    bool operator==(const State& o) const {return present==o.present&&taskState==o.taskState&&step==o.step&&error==o.error;} };
// When to ask: once the task exists, never while it works or is signed in, at most MaxAsks times, Every apart.
class Requester {
public:
    static constexpr uint64_t Every=30000;static constexpr unsigned MaxAsks=5;
    bool tick(uint64_t now,const State&);   // true: ask the game to sign in now
    unsigned asks() const {return asks_;}
private:
    uint64_t last_=0;unsigned asks_=0;
};
// Puts a signed-in game that a stray ticket answer knocked back (State::knocked) back to signed in, once per knock and at
// most MaxResumes times: its session with the server is unchanged (nothing was sent, the task did not run again).
class Resumer {
public:
    static constexpr unsigned MaxResumes=16;
    bool tick(const State&);   // true: write step 7 back now
    unsigned resumes() const {return resumes_;}
private:
    bool signedIn_=false;unsigned resumes_=0;
};
// The Xbox app's build: its login task's step 1 (the task's virtual function at +0x50) asks Xbox Live for a token made for the
// sign-in address. Xbox Live issues none for a private server's address, and the game then goes offline with its error 10000.
// The group's server needs none (the launcher's address names the player), so for that address the step is done without one:
// the settings byte copied as the game's does, the token text left as it is (empty), the task at step 3, the sign-in request.
// A player's Xbox Live token is so never made for, or sent to, a group's server.
constexpr uint64_t TaskOffline=0x330,TaskStep=0x38,SettingsOffline=0x59;
void skipToken(uint8_t* task,const uint8_t* settings);
// The Steam build: its login task's step 1 asks Steam for a session ticket, and without one (Steam in offline mode, or Steam not handing any out) the game
// says "You are not logged in to Steam ... Error code: 10000" at every sign-in, and the group's shared structures and likes are missing. The group's
// server needs none: its address names the player, or it reads the Steam id out of the ticket's first 20 bytes, and the rest never leaves this PC
// (redirect/steam_private.h). For that address the step is done without asking Steam: those 20 bytes with the id and no token, then the game's own
// handler for a ticket that arrived. False: no valid id, the task is unchanged (the game then asks Steam as it always does).
constexpr uint64_t TaskTicket=0x360,TaskTicketSize=0x760,TaskTicketHandle=0x764;
constexpr uint32_t OwnTicketSize=20,OwnTicketHandle=1,PlayerAccount=0x01100001;   // PlayerAccount: a Steam id's upper half for a player in the public universe
bool ownTicket(uint8_t* task,const uint8_t* settings,uint64_t steamId);
struct Api {
    std::function<State()> state;
    std::function<bool(const std::string&)> point;   // false: the game's address string is not the one this build has
    std::function<bool()> plain;                     // gateway bodies as plain JSON from now on (never undone)
    std::function<std::string()> ticketless;         // the sign-in asks Steam for no ticket from now on; why not, or empty
    std::function<bool()> request;                   // false: no login task yet
    std::function<bool()> resume;                    // step 3 -> 7 while the task is done; false: not in that state
};
// Signature-checked native calls (Windows, pinned build); throws elsewhere or when the image differs.
Api nativeApi(discovery::Sampler&);
}
