# Steam sign-in guard (`login_ticket_guard`)

The game's Steam login asks Steam for a session ticket, and the handler that receives the answer treats ANY successful answer as
its own: it checks neither the ticket's handle nor whether the game waits for a ticket. Steam hands that answer to every game
process signed in to the same account, so a second game on one account (a laptop test, two copies on one PC) moves the other
game's finished login back to the ticket step. Its next online call never finishes and the HUD's "connecting" icon stays on.

The guard lets the game's handler run only when the login asks for a ticket (login state 2) and the answer carries the handle the
game's own request got. Every other answer is ignored, as a game alone on its account would see it. A game alone on its account
is never held back: its answers carry its own handle while it waits for one, and anything the guard cannot read (not the Steam
login manager, a handle not stored yet) goes to the game's own handler.

- Key `login_ticket_guard`, on by default. It does not need `online_server`: it covers every game, with or without a group server.
- A pin that fails (another game build) turns off only the guard, with the reason in the log (`LOGIN Steam ticket guard off: ...`)
  and in the mod status (F5, "Steam sign-in guard").
- The earlier repair stays as the fallback (`strand-server-client.md`): a game that is already knocked back is put back to signed in.

Log lines: `LOGIN Steam ticket guard on`, `LOGIN ignored a Steam ticket answer (...) #N`.

## Live checks

Two games on one Steam account (the laptop run), one of them signed in. Start a sign-in in the other (a load or a teleport asks
for a ticket again). Expect `LOGIN ignored a Steam ticket answer (this game is not waiting for a ticket ...)` in the first game's
log and no stuck "connecting" icon there. A game alone on its account must show no `ignored` line and sign in as before; an
`ignored` line with `handle` equal to `ours` in state 2 would disprove the rule. Code: `loginticket.*`; test `loginticket_test.cpp`
(4 `LOGINTICKET_*` mutants), `CONFIG_LOGIN_TICKET_OFF`.
