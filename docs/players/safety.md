# Is OpenStrand safe?

What OpenStrand puts on your PC, what it sends, why Windows warns about it, how to check all of that yourself, and how
to remove it. For anyone who wonders before installing.

The short answer: it is free, its whole source is public, it adds one file to the game folder and replaces none, it has
no telemetry, and Setup removes it again. It is also an alpha made by fans, its programs are not signed, and you are
trusting us as you trust any mod. Here is what you can check.

- [What it changes on your PC](#what-it-changes-on-your-pc)
- [What it sends, and to whom](#what-it-sends-and-to-whom)
- [Why Windows or your antivirus warns](#why-windows-or-your-antivirus-warns)
- [Check it yourself](#check-it-yourself)
- [Your saves and your account](#your-saves-and-your-account)
- [Playing with strangers](#playing-with-strangers)
- [Remove it](#remove-it)

## What it changes on your PC

- **The game folder gets one file**, `avrt.dll`, and a small text file beside it that says who put it there. No file of
  the game is replaced. Start the game from your game library instead of the launcher and it plays as before.
- **Everything else is in one folder**, `%LOCALAPPDATA%\OpenStrand`: the launcher, the mod, your co-op saves, settings
  and logs.
- **Windows asks for administrator rights only** if you tick **Let friends join the games I host**, which adds a
  firewall rule.
- If you leave them ticked: a shortcut on the desktop, and invite links that open the launcher.

## What it sends, and to whom

- **To the server you play on:** your nickname, where your character is and what it does, what you build and carry, and,
  as with any online game, your IP address. Where you go a few hundred metres on foot, the points of that way are kept without your
  name, for [people](../reference/features/passers.md) to walk there; **People on the way** in the launcher turns that off. That server is the project's main server (**Play online**), a friend's PC,
  or your own. Servers do not show your IP address or Steam name to other players.
- **Of your Steam account:** the main server gets nothing. A friend's server (**Host a game**, **Join a friend**) knows players of the
  Steam version by their Steam id, the number that also finds your Steam profile: it keeps your place and what you built under it, the games of
  the others there can read it, and your game asks it which of your Steam friends play there, by their ids. In a shared story the host's save goes to
  the friends who join, and a save has its owner's Steam id in it. No server gets your password or anything it could sign in to Steam with.
- **To GitHub:** once a day the launcher looks whether there is a new version. You can turn that off under **More**, **About and help**.
- **To us:** nothing. There is no telemetry. Diagnostics are a file on your desktop until you send it yourself.
- **To the game's publisher:** nothing while you play co-op, unless you turn on **Stay on the game's own online
  service**. **The normal game** is the game as you bought it.

The connection to a server is not encrypted yet. On public Wi-Fi, or anywhere else on the way, somebody could read what the game
sends: everything in the first two points above, and the chat. They could also take your place on that OpenStrand server until you are signed in
anew. Play from a network you trust; with friends, a VPN such as Tailscale encrypts all of it.

**Until v0.8.0 the game also sent its Steam session ticket** to the OpenStrand server you played on, unencrypted, and the ids of your Steam
friends. The ticket is a pass that says "this Steam account is playing this game", good for a limited time. It is no password: nobody can sign in to
Steam, buy or trade with it. Somebody who caught it could perhaps have shown it to the game's own online service as you while it was valid; we know of nobody
who did. OpenStrand servers never checked or stored it. Since v0.8.1 it stays on your PC. A player found this by
checking the source as described [below](#check-it-yourself).

## Why Windows or your antivirus warns

- **"Windows protected your PC"** appears because the programs are not code-signed. A certificate costs money every
  year, and new, rarely downloaded programs get this message even with one. Choose **More info**, then **Run anyway**,
  if you decided to trust it.
- **Antivirus programs** may be suspicious of any mod of this kind: it is a library that a game loads and that changes
  what the game does while it runs. Malware does that too, and a scanner cannot see the difference in intention.

A warning is not proof of anything, and neither is its absence. So:

## Check it yourself

1. **Download only from the [Releases page](https://github.com/openstrand-mod/openstrand/releases)** of this
   repository, never from a copy somebody sends you.
2. **Compare the checksum.** Each download has a `.sha256` file beside it. In PowerShell, in your Downloads folder:
   `Get-FileHash OpenStrand-Setup.exe`. The two have to be the same.
3. **Ask other scanners.** Upload the file to [VirusTotal](https://www.virustotal.com). Expect a few of the many
   scanners to say something general such as "suspicious" or "generic" for the reasons above; a well-known one naming a
   specific threat would be a reason to stop and [tell us](../../SECURITY.md).
4. **Look inside without installing.** `openstrand-<version>.zip` holds the same files in plain sight, and
   `OpenStrand-Setup.exe /extract C:\some\new\folder` unpacks Setup without running anything.
5. **Read the source**, or let an AI assistant read this repository for you and ask it what the programs do. Good places
   to start: what may be opened on the network ([`redirect/network_policy.h`](../../redirect/network_policy.h)), what Setup does
   ([installer](../reference/installer.md)).
6. **Build it yourself**: [Building and testing without the game](../../CONTRIBUTING.md#building-and-testing-without-the-game).

## Your saves and your account

- **Your ordinary saves are never written.** Co-op has saves of its own; you can start them from a copy of yours.
- **The game's online service and your Steam account:** co-op does not use the publisher's service, so nothing about it
  reaches them. With the switch that keeps you on that service, your game signs in with your own account while a mod
  is running; that may be against its terms, and it is your account. It is off until you turn it on, and the launcher
  says so first.

## Playing with strangers

On the main server you meet people you do not know. They see your nickname and character. Use a name that is not your
own, and read [Stay safe](testers.md#stay-safe). **Who I see** in the launcher limits who appears in your game to friends, or nobody.

Somebody bothers you? Press **F11**, choose them under **Who is here** and press **Del** (**X** on a controller):

- **Silence them:** their chat, quick chat, calls, pings and invitations are gone from your game, and only from yours. They are not told. The same way lets
  you hear them again. You can still help each other out of trouble and finish a job you are both in. The list is kept in `mod/silenced.txt`.
- **Report what they write**, or **how they play:** the owner of the server gets your name, theirs and, for what they write, their last ten lines in the chat.
  The owner can remove them from the server for good.

**Del** on a job reports the job: words that do not belong there, or something that cannot be finished. The owner can take it off the list. The project
reads the reports of the main server; on a friend's server your friend does, in the launcher under **Server owner**.

## Remove it

Run Setup and choose **Remove OpenStrand**, or use the launcher's **More**, **About and help** page. The file in the game folder, the shortcut
and the links go. Your co-op saves stay in `%LOCALAPPDATA%\OpenStrand` in case you come back; delete that folder and
nothing is left.
