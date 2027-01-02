# Friends come in through Steam

Status: built and played through by two PCs with two Steam accounts, each as host and as friend; released in v0.12.0. Players' page: [Friends who are not at your home](../players/friends-elsewhere.md).

## Why

A group's server runs on the host's PC. A friend in another home reaches it only when the host's router lets them in or when both use a VPN. For players who all
have the game on Steam neither is needed: Steam already knows both of them and carries connections between their PCs, directly where it can and through its own relays
where it cannot.

## How

The game and the server know nothing of it. On the friend's PC the launcher opens a door at `127.0.0.1:49140` (or the next free port, TCP and UDP), and the game is told
that the group's server is there. Everything that comes in at the door crosses one Steam connection to the host's PC, where it is handed to the real server.

```
friend's game --> 127.0.0.1:49140 (door) ==== Steam ====> link on the host's PC --> 127.0.0.1:49100 (the group's server)
```

- **The tunnel** (`launcher/steamlink.h`, `.cpp`; portable, tested without Steam by `launcher/steamlink_test.cpp`): TCP connections are numbered streams with a window
  each, so that one slow reader neither fills the memory nor stops the others; UDP datagrams keep the sender's port and are lost when the line is full, as on any line.
- **The link** (`launcher/steamlink_win.h`) is a process of its own: the launcher's file with `--steam-link`. Steam counts every program that speaks to it under the game's
  number as the running game until that program has *ended*, and it starts no game while one runs. So the link ends just before Steam is asked for the game, a new one
  waits at the same port, and it takes Steam again once the game is there. Friends who are playing notice a pause of some seconds when the host starts their game.
- **Steam's side** is used as [Stranded Together](https://github.com/TrollTaylor/stranded-together) uses it: the game's own `steam_api64.dll` gives the client, the client gives
  `SteamNetworkingSockets012` and `SteamNetworkingUtils004` by name.
- **The invite** (`DSG-...`) carries the host's Steam number in the place the format has had for a Steam lobby. The addresses stay in it and are tried first: at home, or
  over a VPN, nothing changes.
- **Who may come in:** a friend shows a proof made of the group's key (which is in the invite) and the host's Steam number; without it nothing reaches the server. The
  server's own rules (identity, bans, passwords in the path) apply as for everybody.
- **Who a friend is:** the game reaches a server at `127.0.0.1`, which otherwise means "on the host's PC, with the host's Steam account". `Session::steam` says that
  it is not so: the friend signs in as their own account.

## When it runs

| | the host's side | the friend's side |
|---|---|---|
| begins | when the host starts the game on the page Host a game | when no address of the invite answers |
| goes on while | the game runs, a friend is connected, or the launcher is open | the game runs, or the launcher still has something to hand in |
| ends | two minutes after that, or when the box is cleared | two minutes after that |

While it runs, Steam shows the player as playing.

The process ends itself without running Steam's clean-up. An ordinary end was seen to wait inside it for a thread that no longer existed (once in about a dozen ends,
2026-12-28): the process stayed, Steam counted the game as running, and would have started it no more until the PC was restarted.

## What it does not do

- The Epic and Xbox versions have no Steam: those friends need an address in the invite.
- Steam shows friends' addresses to each other only as far as the player's own Steam settings allow; OpenStrand does not change them.
- It is no way to the public server, which has an address of its own.
