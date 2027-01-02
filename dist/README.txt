OpenStrand @VERSION@ (alpha, for testers)

Co-op for DEATH STRANDING DIRECTOR'S CUT on PC. Play the story together, or each your own in the same world. This is an
ALPHA: expect bugs, and keep a backup of anything you care about. OpenStrand keeps its own saves; your ordinary saves
are never written.

First time? Start OpenStrand and press F1: how to play with friends, step by step. The same with more detail:
https://github.com/openstrand-mod/openstrand/blob/main/docs/players/first-time.md

You need
  - DEATH STRANDING DIRECTOR'S CUT on Steam, build 13300582 (the current Steam build; betas: None), and Steam running.
    Experimental: the Epic Games Store copy of the same version, or the Xbox app's PC Game Pass copy (1.4.1961.0).
  - Windows 10 or 11, 64-bit.
  - To join: the invite your friend sends you. To host: nothing else.

Install with Setup (recommended)
  1. Download OpenStrand-Setup.exe from the release page. Optional: check it against
     OpenStrand-Setup.exe.sha256 (PowerShell: Get-FileHash .\OpenStrand-Setup.exe).
  2. Run it. Windows SmartScreen may say "Windows protected your PC" because the alpha is not code-signed:
     choose "More info", then "Run anyway". Setup needs no administrator rights.
  3. Setup lists every copy of the game it finds (Steam, Epic Games Store, Xbox app), with a build check. Pick yours
     (or Browse) and choose Install. The options:
       - Put OpenStrand on my desktop (ticked)
       - Open invite links from friends with OpenStrand (ticked)
       - Let friends join the games I host (not ticked; Windows asks for permission once)
  4. Choose Open OpenStrand. From then on start the game with the OpenStrand icon on your desktop.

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
  Run Setup and choose Remove OpenStrand. It removes the OpenStrand files, the shortcut, the invite links and the firewall rules.
  (In the launcher: More, About and help, "Remove OpenStrand from the game", takes only the mod out of the game.) Your co-op saves and
  settings stay in
  %LOCALAPPDATA%\OpenStrand: delete that folder by hand to remove them too. A file you changed after
  installing, or another program's file, is left where it is and listed.

Updating
  The launcher looks for a newer version once a day and asks before it downloads it. By hand: download the new
  OpenStrand-Setup.exe and run it: the button says Update. Your co-op saves stay. Every player of a group needs the
  same version.

Renamed
  OpenStrand was called Death Stranding Co-op until 2026-11. An install made under that name moves by itself: the
  launcher moves %LOCALAPPDATA%\DeathStrandingCoop to %LOCALAPPDATA%\OpenStrand (close the game and the old launcher
  first; nothing is deleted or overwritten), and Setup's Update replaces the old launcher, server, shortcut, invite
  links and firewall rules. Old invites and invite links still work.

Playing
  One of you hosts: Host a game, Copy invite, send it to your friends, Start the shared story. The launcher asks whether to
  bring your own progress along (a copy of your ordinary save).
  Everyone else, once the host's game runs: Join a friend, paste the invite, Join.
  Friends in other homes: with the Steam version the invite is enough. Otherwise see
  https://github.com/openstrand-mod/openstrand/blob/main/docs/players/friends-elsewhere.md
  Keys in the game: hold F1 for all of them, tap F4 (controller: press both sticks) for the group menu. F2 marks a
  problem (see below).

Known issues (alpha)
  - Supported: Steam build 13300582, the Epic Games Store copy of the same version and the Xbox app's 1.4.1961.0 (both
    experimental). Other builds are refused and the game plays without co-op.
  - Tested mostly as two copies on one PC; two PCs are new. Report what happens.
  - Structures other players built may overlap things in your world (they skip the game's spacing checks).
  - Traffic between players and the server is not encrypted: play with people you trust.
  - Unsigned alpha: SmartScreen and some antivirus programs may warn about it.

Reporting a bug
  1. When something goes wrong in the game, press F2: it marks the moment in the co-op log.
  2. In the launcher: More, About and help, "Send diagnostics". It writes OpenStrand-diagnostics-<time>.zip
     to your Desktop, with user names, computer names, addresses and Steam ids taken out. Look inside before you send it.
  3. Open an issue with the bug form: https://github.com/openstrand-mod/openstrand/issues/new/choose
     and attach the zip. Say what you did, what you expected and what happened.

Privacy
  The mod and the launcher send nothing to the mod's author and have no telemetry. The game talks only to the co-op
  server you choose (the main server, your own, or your group's), which passes on what the other players see; the
  publisher's online service is blocked while co-op runs, unless you turn on "Stay on the game's own online service
  while we play". The launcher asks GitHub once a day for a newer version (you can turn that off). "The normal game" is the game as you bought it, with its own online service and
  your own saves; OpenStrand's part in it (only the comfort switches you turn on) opens no connection. Setup makes no network connection at all. Diagnostics are only what you send.

Licence: MIT (LICENSE.txt); third-party notices: THIRD-PARTY-NOTICES.txt. Not affiliated with Kojima Productions or the
game's publishers. Source: https://github.com/openstrand-mod/openstrand
