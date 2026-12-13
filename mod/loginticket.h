#pragma once
// Steam sign-in answers meant for another game on the same Steam account (their GitHub issue 32: a stuck "connecting" icon).
// The game's Steam login manager registers a GetAuthSessionTicketResponse callback, and its handler turns the login state into
// "ticket ready" on ANY successful answer: it looks neither at the ticket handle (its own is stored in the manager) nor at whether
// it is waiting for a ticket at all. Steam hands that answer to every game process signed in to the account, so a second game on
// the account (a laptop test, two copies of the game) moves a signed-in game's login back to the ticket step, and its next
// online call never finishes. The guard lets the handler run only when this game's login asks for a ticket (state 2) and the
// answer carries this game's own handle; every other answer is ignored, as a game alone on its account would see it.
//
// A game alone on its account always passes: its answers carry its own handle while it waits for one, and anything the guard
// cannot read (a manager that is not the Steam one, a handle not stored yet) goes to the game's own handler.
// Independent of online_server. config key `login_ticket_guard`, on by default; a pin that fails turns off this guard only.
// The rule and the detour are Stranded Together's (TrollTaylor/stranded-together@781ee2a, native/mod/online_gate.cpp, world_rules.hpp
// TicketCheck), re-made here (CREDITS.md). The Resumer in online.h stays as the fallback for a game already knocked back.
#include "discovery.h"
#include <cstdint>
#include <string>
namespace mod::loginticket {
enum class Verdict : uint8_t { Pass, NotWaiting, Foreign };
// What the guard knows when an answer arrives.
struct Facts {bool readable=false;uint8_t login=0;uint32_t handle=0,own=0;};
Verdict check(const Facts&);
const char* name(Verdict);
// What the hook did, for the status and the log (the last ignored answer is what the runtime says).
struct Counts {unsigned passed=0,ignored=0;Verdict last=Verdict::Pass;uint32_t lastHandle=0,lastOwn=0;uint8_t lastLogin=0;};
// Checks the handler's bytes and the manager's vtables, then detours the handler. False and why on any refusal (nothing changed).
bool install(discovery::Sampler&,std::string& why);
bool installed();
bool uninstall(std::string& why);
Counts counts();
// The words for the log line of an ignored answer (n: how many so far).
std::string ignoredLine(Verdict,uint32_t handle,uint32_t own,uint8_t login,unsigned n);
}
