OpenStrand @VERSION@ (alpha, for testers)

Co-op for DEATH STRANDING DIRECTOR'S CUT on PC. Each player plays their own save and story; players on the same
server see each other, ride along and share what they build. This is an ALPHA: expect bugs, and keep a backup of
anything you care about. OpenStrand keeps its own saves; your ordinary saves are never written.

You need
  - DEATH STRANDING DIRECTOR'S CUT on Steam, build 13300582 (the current Steam build; betas: None), and Steam running.
    Experimental: the Epic Games Store copy of the same version, or the Xbox app's PC Game Pass copy (1.4.1961.0).
  - Windows 10 or 11, 64-bit.
  - The other players' invite, or a server address from the person running the group's server.

Install with Setup (recommended)
  1. Download OpenStrand-Setup.exe from the release page. Optional: check it against
     OpenStrand-Setup.exe.sha256 (PowerShell: Get-FileHash .\OpenStrand-Setup.exe).
  2. Run it. Windows SmartScreen may say "Windows protected your PC" because the alpha is not code-signed:
     choose "More info", then "Run anyway". Setup needs no administrator rights.
  3. Setup lists every DEATH STRANDING it finds in your Steam libraries, with a build check. Pick yours (or Browse)
     and choose Install. The options:
       - Desktop shortcut to the OpenStrand launcher (ticked)
       - Open invite links (openstrand://) in the OpenStrand launcher (ticked)
       - Allow hosting through Windows Firewall (not ticked; asks for administrator permission once)
  4. Choose Play. The OpenStrand launcher opens.

What Setup changes
  - The game folder gets one file, avrt.dll (the game loads it; the game does not ship a file of that name, so no game
    file is replaced), and avrt.dll.coop-receipt.json beside it.
  - %LOCALAPPDATA%\OpenStrand\ gets the launcher (app\), the mod (redirect-data\mod\mod.dll), co-op saves,
    settings and logs. Every installed file has a .coop-receipt.json beside it, so Uninstall removes exactly those.
  - Another mod's avrt.dll is never replaced: Setup stops and says so (the OpenStrand proxy cannot load another avrt.dll yet).
  - Steam starts the game as usual: without the OpenStrand launcher it plays as before, co-op off.

Without Setup
  Extract the whole zip anywhere, keep the files together and start openstrand.exe from that folder. It offers
  to install the mod into your game (the same install as Setup, without the shortcut, firewall and link options).
  OpenStrand-Setup.exe in the zip also works from the extracted folder.
  For scripts: OpenStrand-Setup.exe status [--json] [<game folder>] | install <game folder> --yes |
  uninstall <game folder> --yes. Exit codes: 0 done, 1 failed, 2 usage, 3 unsupported game build, 4 the game is running.

Uninstall
  Run Setup and choose Uninstall. It removes the OpenStrand files, the shortcut, the invite links and the firewall rules.
  (The launcher's About tab, "Remove OpenStrand from the game", takes only the mod out of the game.) Your co-op saves and
  settings stay in
  %LOCALAPPDATA%\OpenStrand: delete that folder by hand to remove them too. A file you changed after
  installing, or another program's file, is left where it is and listed.

Updating (manual for now)
  Download the new OpenStrand-Setup.exe and run it: the button says Update. Your co-op saves stay. Every player
  of a group needs the same version.

Renamed
  OpenStrand was called Death Stranding Co-op until 2026-11. An install made under that name moves by itself: the
  launcher moves %LOCALAPPDATA%\DeathStrandingCoop to %LOCALAPPDATA%\OpenStrand (close the game and the old launcher
  first; nothing is deleted or overwritten), and Setup's Update replaces the old launcher, server, shortcut, invite
  links and firewall rules. Old invites and invite links still work.

Playing
  First time: Saves, "Copy my saves into co-op", so co-op continues your story.
  A group: one player hosts the group's server (Play, Host a game), the others paste the invite (Play, Join a friend).
  Keys in the game: F2 marks a problem (see below), J rides along on another player's vehicle, B pings the map.

Known issues (alpha)
  - Supported: Steam build 13300582, the Epic Games Store copy of the same version and the Xbox app's 1.4.1961.0 (both
    experimental). Other builds are refused and the game plays without co-op.
  - Tested mostly as two copies on one PC; two PCs are new. Report what happens.
  - Structures other players built may overlap things in your world (they skip the game's spacing checks).
  - Traffic between players and the server is not encrypted: play on a LAN, a VPN, or a server you trust.
  - Unsigned alpha: SmartScreen and some antivirus programs may warn about it.

Reporting a bug
  1. When something goes wrong in the game, press F2: it marks the moment in the co-op log.
  2. In the launcher: About, "Send diagnostics". It writes OpenStrand-diagnostics-<time>.zip
     to your Desktop, with user names, computer names, addresses and Steam ids taken out. Look inside before you send it.
  3. Open an issue with the bug form: https://github.com/openstrand-mod/openstrand/issues/new/choose
     and attach the zip. Say what you did, what you expected and what happened.

Privacy
  The mod and the launcher send nothing to the mod's author and have no telemetry. The game talks only to the co-op
  server you choose (your own, or your group's) and to the other players in your session; the publisher's online
  service is blocked while co-op runs. "The normal game" is the game as you bought it, with its own online service and
  your own saves; OpenStrand's part in it (only the comfort switches you turn on) opens no connection. Setup makes no network connection at all. Diagnostics are only what you send.

Licence: MIT (LICENSE.txt); third-party notices: THIRD-PARTY-NOTICES.txt. Not affiliated with Kojima Productions or the
game's publishers. Source: https://github.com/openstrand-mod/openstrand
