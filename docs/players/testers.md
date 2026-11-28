# Testing OpenStrand (closed alpha)

For testers of the closed alpha: how to install, join the test server, report a problem, and what is recorded. The
alpha is unfinished: expect bugs, crashes and features that do not work yet. The project was called Death Stranding
Co-op until 2026-11; [install.md](install.md#renamed-from-death-stranding-co-op) says what moved.

- [What you need](#what-you-need)
- [Install](#install)
- [Join the test server](#join-the-test-server)
- [Keys in the game](#keys-in-the-game)
- [Test mode](#test-mode)
- [Test a task](#test-a-task)
- [Report a problem](#report-a-problem)
- [What is recorded](#what-is-recorded)
- [Other programs inside the game](#other-programs-inside-the-game)
- [Stay safe](#stay-safe)

## What you need

- DEATH STRANDING DIRECTOR'S CUT on Steam (Windows), kept up to date by Steam. The launcher checks the game's build
  and tells you if it is not the supported one.
- The alpha's files from the link the organiser sent you: `OpenStrand-Setup.exe` (or the zip package) and,
  optionally, the test saves.
- The group invite for the test server, a code starting with `DSG-`, sent to you privately.

## Install

1. Run `OpenStrand-Setup.exe` and choose **Install**. If Windows warns that it is not signed, choose **More
   info**, then **Run anyway**. Setup adds one file (`avrt.dll`) to the game folder, puts the launcher and the mod in
   `%LOCALAPPDATA%\OpenStrand\` and adds the desktop shortcut **OpenStrand**.
2. The co-op game keeps its own saves in that folder; your normal saves are not changed.
3. On the first start the game asks about the publisher's telemetry (Cancel is fine) and shows notices; the first
   load shows several "New additional content found" notices. Press OK through them. On a slow PC, lower the graphics
   once in the game (Options, Graphics Settings); the co-op game keeps its own settings.

To remove it, run Setup again and choose **Uninstall**, or use the launcher's **About**, **Remove OpenStrand from the
game**. Starting the game from Steam then plays without the mod.

## Join the test server

1. Start **OpenStrand**. In **Play**, set your name. Use a nickname: it is shown over your character.
2. If the organiser named a test save for the session (for example *Episode 3: Lake Knot distribution centre*),
   choose it in **Saves**, **Use this test save**, so everyone starts in the same place. Your own co-op saves are
   kept in a backups folder.
3. Choose **Join a friend**, paste the `DSG-...` invite and choose **Join group**.
4. The launcher shows the server's rules and asks two things: whether to share what you build there, and whether the
   server may take the structures already in your save. Choose, then **Join with these choices**. The game starts.

In the game you see the players near you, with their nicknames. Structures other testers build appear in your world
within a few seconds, once the organiser has accepted them. On a server with public rules you see only the server's
structures: the ones in your save are hidden while you play there and return when you play without the server.

Use only the test server's `DSG-` invite. Do not use **Host a game** or a `DS-...` invite with people you do not
know: a two-player lobby connects your PC directly to the other player's, and each of you can see the other's IP
address. Through the test server, only the server sees your address.

The launcher creates a **player key** on first start (`player.key` in the co-op folder). It identifies you on the
server, so nobody else can play or build in your name. Do not share the file. If you lose it, you start as a new
player.

## Keys in the game

| Key | Action |
|---|---|
| Hold F1 | The co-op keys that work in your session |
| P | The server, who is online, who is near, the server's rules |
| Y | Text chat, where the rules allow it: type, Enter sends to everyone on the server, Esc cancels |
| F2 | Mark a problem in the logs |

Where the rules allow it, the game's map shows the other players on the same part of the world.

## Test mode

The test server may run in test mode, so you can try features without gathering materials or resting. The rules
shown before you join say so, and the game confirms it once in its message feed.

- **U** puts a set of material crates on the ground two metres behind you: one crate each of chiral crystals,
  metals, ceramics, chemicals, special alloys and resins. Pick them up as any cargo. One set every 5 seconds; at most
  20 of your crates on the ground at once. Crates are never removed.
- **Blood, stamina and your own battery stay full**, except during cutscenes, while you are down and while BTs hold
  you. **F3** switches each of them on or off: **Switch** changes the marked line, **Next** moves the mark, **Close**
  or Esc leaves.
- Not covered: your vehicle's battery, cargo damage, equipment wear and timefall work as in the normal game.

Test mode changes your co-op save (the crates you pick up stay in it), not your normal saves. To use it in your own
games: launcher **Settings**, **Test mode (alpha)**.

## Test a task

The list of open tasks, [docs/TASKS.md](../TASKS.md), names what needs testing, each task with an id. Pick one, try
it as it describes, and report the result with the
[test result form](https://github.com/openstrand-mod/openstrand/issues/new?template=test-result.yml): the task id, the
version, the mode, the players, PCs, network and server, and pass, partly or fail. A pass is as useful as a failure.
Attach the diagnostics zip (below) for partly and fail. For a whole session rather than one task, use the playtest
report form.

## Report a problem

1. Press **F2** in the game when something goes wrong. It marks the moment in your logs, in the logs of nearby
   players who can see you and in the server's log. One press every 2 seconds counts, at most 30 an hour.
2. In the launcher, **About**, **Send diagnostics**. This saves `OpenStrand-diagnostics-...zip` on your
   Desktop and shows it in Explorer. Your Windows user and computer names, network addresses, Steam ids and account
   numbers and e-mail addresses are replaced before it is saved. The launcher sends nothing; you send the zip.
3. Open a [bug report](https://github.com/openstrand-mod/openstrand/issues/new/choose) and attach the zip, with
   what you did, what you expected, what happened, and roughly when. If you cannot use GitHub, send the same to the
   organiser.

Questions that are not bug reports go to the [OpenStrand Discord](https://discord.gg/cXVDf3dfSt): #bug-help for quick help, #test-results to
share a test session.

## What is recorded

On your PC, in `%LOCALAPPDATA%\OpenStrand\`:

- logs of the mod, the launcher and the game's co-op parts: what the mod did, errors, and where your character was;
- after a crash, a crash report and possibly a memory dump of the game, which can contain whatever was in the game's
  memory. Send it only with the diagnostics, to the organiser;
- your settings, your player key and the co-op saves.

Nothing is uploaded automatically.

On the test server, run by the organiser:

- your nickname, your player key (a random number made by your launcher, not your Steam account), what you build and
  like there, and your choices for that server;
- while you play: your position in the game and what you carry and wear, so nearby players can see it;
- your IP address, in the server's log for 14 days, so the organiser can block an address that attacks the server.
  Other players never see it.

The game sends its Steam sign-in data to the server it is given. The test server does not store your Steam id and
never shows it to other players.

## Other programs inside the game

Antivirus programs, overlays and capture tools often load themselves into running games. The mod lets the game
continue, records the file in its log and holds it to the mod's limits on network and file access, so such a tool may
not work fully inside the game. If the game misbehaves with one of them, try without it and mention it in your
report.

## Stay safe

- Do not share personal information with other testers: your real name, age, where you live, social media or Steam
  profile. Other players see only your nickname, your character and what you build; never your IP address, Steam
  name or Steam id.
- **Text chat** is off on the test server unless the organiser turns it on (P shows the rules). When it is on,
  everyone on the server reads what you type, the organiser can read it in the server's log, and there are no
  private messages.
- **Players on the map** is off on the test server unless the organiser turns it on. When it is on, everyone on the
  server can see where you are in the game.
- **Voice chat** is off in every server preset.
- Tell the organiser about anyone who makes you uncomfortable. The organiser can remove and ban a player.
- You do not have to move a conversation to Discord, Steam or social media because someone asks.
- Do not pass the invite on: anyone who has it can join the server.
- The connection to the test server is not encrypted. Someone on the same network (for example public Wi-Fi) could
  read what the game sends. Prefer your home network.
