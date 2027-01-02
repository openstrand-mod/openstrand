# Security policy

How to report a security problem in OpenStrand, what is in scope and what to expect. For security researchers,
server hosts and players.

## Supported versions

OpenStrand is in alpha, with open public testing. Only the latest alpha release receives security fixes.

| Version | Supported |
|---|---|
| Latest release (`v0.x.y`, alpha) | Yes |
| Earlier alpha releases | No: update with Setup |
| Builds from a branch or a fork | No |

## Reporting a vulnerability

Report privately. Do not open a public issue, pull request or discussion for a vulnerability.

1. Preferred: GitHub private vulnerability reporting. In this repository, open the **Security** tab and choose
   **Report a vulnerability**.
2. Or e-mail openstrand.mod@gmail.com with "Security" in the subject.

Include the affected program and version, the steps to reproduce, what an attacker gains, and any proof of concept.
Do not include personal data of other players. Test only against your own server and your own games.

## Scope

In scope:

- **OpenStrand server** (`openstrand-server`), its strand server (HTTP) and its relay (UDP): authentication or
  player-key bypass, impersonation, crashes or memory errors from crafted requests or datagrams, resource exhaustion,
  path traversal in world files, a player's address or Steam id leaking to other players.
- **OpenStrand link** between servers: objects or players accepted from an unlinked server, filters bypassed.
- **Launcher** (`openstrand.exe`) and **Setup** (`OpenStrand-Setup.exe`): writes outside the game folder or
  `%LOCALAPPDATA%\OpenStrand`, invite parsing, an uninstall that leaves the game modified, unsafe download or update
  handling.
- **Player proxy** (`avrt.dll`) and the mod: the network policy letting a modded game reach an address it should
  refuse (including the publisher's online service), the module or file policy bypassed, memory errors from data sent
  by other players or the server.
- **Diagnostics export**: `OpenStrand-diagnostics-<time>.zip` keeping a user name, computer name, network address,
  Steam id, account number or e-mail address that it should replace.

Out of scope:

- The game itself, Steam, and the publisher's online service. Report those to their owners.
- Modified OpenStrand builds, and attacks that need administrator access to the victim's PC.
- Cheating within a game session by a player who modifies their own client, unless it harms another player's PC,
  saves or privacy.
- The known limits below.

## Known limits

These are documented and planned; a report that shows a new consequence of one is still welcome.

- Traffic to the OpenStrand server and the relay is not encrypted. An OpenStrand sign-in ticket, session or relay token seen on
  the network path can be reused within its lifetime. The game's Steam session ticket is not among them: since v0.8.1 it never
  leaves the PC over plain HTTP ([`redirect/steam_private.h`](redirect/steam_private.h)). Planned: [ROADMAP.md](docs/ROADMAP.md#before-a-public-release).
- A server without player keys hands the game's Steam ids to other players through `lookup`
  ([ROADMAP.md](docs/ROADMAP.md#before-a-public-release)).
- Rate limits apply per address, not per player key.
- The alpha's binaries are not code-signed.

## What to expect

OpenStrand is maintained by volunteers. Response times are best effort, not guarantees.

| Step | Target |
|---|---|
| Acknowledgement of your report | within 7 days |
| First assessment (accepted, needs more information, or out of scope) | within 14 days |
| Fix | depends on severity and effort; you are kept informed |

Coordinated disclosure: give us 90 days, or until a release with the fix, before publishing details. The fix is
announced in the release notes, with credit to the reporter if they want it. There is no bug bounty.
