# Testing OpenStrand

How to test OpenStrand: install it, find people to play with, pick a task, report the result and stay safe. For
anyone who owns DEATH STRANDING DIRECTOR'S CUT on PC; testing is open to the public and needs no invitation. OpenStrand
is an alpha: expect bugs, crashes and features that do not work yet. The project was called Death Stranding Co-op
until 2026-11; [install.md](install.md#renamed-from-death-stranding-co-op) says what moved.

- [Test session checklist](#test-session-checklist)
- [What you need](#what-you-need)
- [Install](#install)
- [Find people to test with](#find-people-to-test-with)
- [Choose a task](#choose-a-task)
- [Start a session](#start-a-session)
- [Keys in the game](#keys-in-the-game)
- [Test mode](#test-mode)
- [Report the result](#report-the-result)
- [What is recorded](#what-is-recorded)
- [Other programs inside the game](#other-programs-inside-the-game)
- [Stay safe](#stay-safe)

## Test session checklist

About 10 minutes, apart from the testing itself.

Before:

1. In the launcher, **More**, **About and help**: note the version. Compare it with the newest on the
   [Releases page](https://github.com/openstrand-mod/openstrand/releases). If it is older, run the new
   `OpenStrand-Setup.exe` and choose **Update**. Everyone in a group needs the same version.
2. Choose one or more tasks in [docs/TASKS.md](../TASKS.md) and write down their ids
   ([Choose a task](#choose-a-task)).
3. Agree the task, the time and who hosts with the other players
   ([Find people to test with](#find-people-to-test-with)).
4. Read what the task needs: a test save, a server, a second PC.

During:

1. Follow the task's steps. Note what each player sees.
2. Press **F2** at once when something goes wrong, on every PC that sees it. It marks the moment in the logs.

After:

1. Fill in one [Test result](https://github.com/openstrand-mod/openstrand/issues/new?template=test-result.yml) per
   task, also when it worked.
2. For Partly and Fail: **More**, **About and help**, **Send diagnostics** on every PC, look inside each zip, attach them
   ([Report the result](#report-the-result)).
3. A real bug gets its own [bug report](https://github.com/openstrand-mod/openstrand/issues/new?template=bug.yml).
4. Optional: one post for the whole session in the **#test-results** forum on Discord.

## What you need

- DEATH STRANDING DIRECTOR'S CUT on Steam (Windows, build 13300582, betas: None), kept up to date by Steam, or
  (experimental) the Epic Games Store copy or the Xbox app's PC Game Pass copy (1.4.1961.0). The
  launcher checks the build and tells you if it is not the supported one.
- `OpenStrand-Setup.exe` from the [Releases page](https://github.com/openstrand-mod/openstrand/releases) and,
  optionally, the test saves from the same page.
- Other players, for almost every task ([Find people to test with](#find-people-to-test-with)). Some tasks need only
  your own copy of the game, and some need no game at all.

## Install

1. Run `OpenStrand-Setup.exe` and choose **Install**. If Windows warns that it is not signed, choose **More
   info**, then **Run anyway**. Setup adds one file (`avrt.dll`) to the game folder, puts the launcher and the mod in
   `%LOCALAPPDATA%\OpenStrand\` and adds the desktop shortcut **OpenStrand**.
2. The co-op game keeps its own saves in that folder; your normal saves are not changed.
3. On the first start the game asks about the publisher's telemetry (Cancel is fine) and shows notices; the first
   load shows several "New additional content found" notices. Press OK through them. On a slow PC, lower the graphics
   once in the game (Options, Graphics Settings); the co-op game keeps its own settings.

To remove it, run Setup again and choose **Remove OpenStrand**, or use the launcher's **More**, **About and help**, **Remove OpenStrand from the
game**. Starting the game from Steam then plays without the mod. Full steps, update and repair:
[install.md](install.md).

## Find people to test with

The main server is open to everyone: **Play online** in the launcher, no invite. In the game **F11** shows what there is to play and who is on. For everything about the story, play with friends on a server
one of you hosts.

- Ask in the [OpenStrand Discord](https://discord.gg/cXVDf3dfSt), channel **#looking-for-group**: name the task, the
  part (story or post-story) and your time zone. **#how-to-test** explains the channels.
- **Two or more players, the way to test:** a group server. One player hosts it from the launcher, or on a rented machine, and sends
  the `DSG-...` invite. Hosting from the launcher: **Play**, **Host a game**, **Shared story** or **Each our own story**, then
  **Start the shared story**; the host's Windows Firewall must allow the server's port, and players in other
  homes need a route to the host (**Friends can join through Steam** when all have the Steam version, the box **My friends are not at my home: open my router's port while I host** on **Host a game**, a port forwarded by hand,
  or a VPN: [friends who are not in your home](friends-elsewhere.md)). A rented machine avoids this:
  [group-server.md](../hosting/group-server.md#hosting-from-the-launcher),
  [rented-server.md](../hosting/rented-server.md).
- **One PC, one copy of the game:** many tasks need one copy only (see **Needs** in the task list), and you can test
  them alone.

Use only a group server run by someone you know. The host sees every player's IP address.

## Choose a task

[docs/TASKS.md](../TASKS.md) lists the open work. Each task has a title in bold, its id (such as `other-homes`), its status, what it **needs**, and
under **Live tests wanted** the steps and the expected result.

- **By group.** Start with **New — please test**: the story co-op tasks of this release, most important first. Play
  the story together on a group server and check cargo (set down, picked up, handed over, story cargo, cargo lying in the
  world and MULE cargo, finishing an order early), the group menu (F4), its mod status page (F5), story cases on the map, cutscenes together, fights and bosses, signals, rescue, lockers and vehicles. **The main server and the Strandbox** are for testing too: matches, races and jobs with **F11**, building with **F6**, several people building one job, and above all more than two players
  at once, which nobody has tried yet. **Working** lists
  features that already pass; a run on another PC or in another home is still useful. **In development — not ready for
  testing** (voice and the server directory) is not for testers yet: do not report these as bugs. The two-player lobby was retired on 2026-12-07. Terms:
  [GLOSSARY.md](../GLOSSARY.md#the-two-parts). The features of **New — please test** are on by default; the first start of a
  new version turns on any your launcher had off and says which, so there is nothing to switch on before a test.
- **By what you have.** **One copy of the game:** you alone. **Two PCs:** two players, each in their own game, on
  one home network or in different homes. **No game:** reading, research and design, and the tasks of
  [CONTRIBUTING.md](../../CONTRIBUTING.md).
- **By test saves.** A task that starts at a place in the story names the test save to use
  ([test-saves.md](test-saves.md)), which also says how to install it.

Only the live tests are for testers. The Test result form asks for the task id: copy it from the list. A feature that is not in the list can still be tested; give its name from [STATUS.md](../../STATUS.md).

### Wanted now: jobs that tell a story, with others

New in v0.9.0 and seen with two copies of the game on one PC only. Two of you, or more, each in your own home, on one server. Each of these is a whole job on the shelf **Begin with** (**F6**; **P** publishes it, and everyone chooses it in **F11**):

1. **Bring them home.** One of you talks to whoever sits out there and takes them along. Do all of you see them get up, walk behind that player and keep up? Then somebody else goes to them and presses **J**: do they come with that one now, on every screen? Drive up with a truck: do they get in, and out again? Is the job done for everybody once they are home?
2. **Follow the light.** Send the guide off and stay back, then run close behind him. Does he wait and hurry, and is he at the same place for all of you? Does his light fall where he is?
3. **A favour.** One of you gives the answer. Do the others get what follows from it too, and is nobody asked twice?
4. **Shoot-out** and **Steal the crate**, two against two if you can. Does every hit count that you saw hit, on both screens? Is the crate over the head of whoever carries it? Are you unhurt in your own base?
5. **Crystal rush** and **Treasure hunt.** Is a crystal gone for everyone the moment one of you has it, and does the count agree?
6. **Obstacle course.** Do you stand on the lift where the others see you stand?
7. Anything that looked different on two screens is what we want to know: send both reports.

### Wanted now: the wild things, with others

New in v0.8.0 and seen with two copies of the game on one PC only. Two of you, or more, each in your own home, on one server:

1. One of you presses **F6** and takes one of these from the shelf **Begin with**: **One giant against all**, **The floor is tar**, **One of you is the titan** or **Ride the whale**. **P** publishes it, and everyone chooses it in **F11**.
2. The giant: is it the same one for all of you, does it walk where you see it, and is whoever gets under those feet thrown?
3. The titan and the whale: do they stand and move at the same place on every screen? Can the others hurt the titan, does the bar at the top say the same on every screen, and is the job over when it is down? Does whoever sits behind on the whale see the same flight?
4. The arms: do all of you find launchers and grenades of your own at the start of the titan's job, does every hit count whoever made it, and has nobody any of them left when it is over?
5. The tar: does it come for everyone at the same moment, and is the last one on dry ground the winner?
6. Anything that looked different on two screens is what we want to know: send both reports.

### Wanted now: meet somebody on the main server

New in v0.7.0 and seen with two copies of the game on one PC only. Two of you, or more, each in your own home:

1. All choose **Play online**. Say when: the server is often empty.
2. When the second one arrives, does the first game say so? Press **F11**, **Who is here**: is everyone there, with the right distance?
3. Choose somebody and press **Enter**. Do you stand on the ground beside them? Then **F11** and **Go back**.
4. Hold **X** and say something. Does everyone read it, in the language of their own game?
5. Play one of the matches together. With three or more, does everybody see the same score?

### Wanted now: get caught

New in v0.7.0: a job can bring something the moment BTs catch you. Alone is fine, in **Play solo**.

1. Press **F6**, begin with **Through the BTs**, and place **Soldier, WW1** anywhere.
2. In its settings: **How many** 4, **Spread** 25 m, **It comes** **When BTs catch someone**, **Where it comes** **Around whoever it is**.
3. Press **Enter** and walk into the BTs without holding your breath. Struggle free.
4. Do four soldiers stand around you once you are free, on the ground and not in a rock? Or none, or too early, or twice?
5. Let them pull you down once: the game's own catcher comes as always. Do the soldiers still come afterwards?

### Wanted now: read what it says in your language

Do you speak German, French, Spanish, Portuguese, Russian, Japanese, Korean or Chinese? Nobody who does has read these lines yet. Write down what sounds wrong or does not fit on its button, with a picture if you can, or
[correct it yourself](../contributing/translating.md#correct-a-line).

### Wanted now: two friends on the game's own online service

New in v0.6.1 and tried with one account only. It needs two players on Steam who each have an ordinary story far enough to build things (Episode 2 or later). What it is: [Staying on the game's own online
service](launcher.md#staying-on-the-games-own-online-service). It uses your own account on that service; read the launcher's question before you say yes.

1. One of you chooses **Host a game**, turns on **Stay on the game's own online service while we play** and starts. The other joins with the invite and the same switch on. Both let the launcher copy their ordinary saves.
2. Meet, for example at a distribution centre. Are strangers' structures and signs there as always?
3. One builds a ladder or a post. It should stand in the friend's game within a minute, once, not twice.
4. The friend gives it a like. Does it arrive?
5. The builder takes it down. It should go in both games.
6. Save, leave and load again, both. Is anything there twice, or missing?
7. **Send diagnostics** from both PCs, also when all went well: the logs say which calls went to the service, by name only.

## Start a session

1. Start **OpenStrand**. In **Play**, set your name. Use a nickname: it is shown over your character.
2. If the task names a test save, [install it](test-saves.md#using-test-saves), so every player starts in the same
   place. Your own co-op saves are kept in a backups folder.
3. To join a group server, choose **Join a friend**, paste the `DSG-...` invite and choose **Join**.
4. **Your friend's game is ready** says whose story you play. **Join** again starts the game. **All the rules, and what
   I share...** shows the server's rules and two choices: whether to share what you build there, and whether the server
   may take the structures already in your save. A server with test mode or **More to play** shows them first: choose,
   then **Join with these choices** ([details](launcher.md#joining-a-group-server)).

In the game you see the players near you, with their nicknames. Structures other players build appear in your world
within a few seconds, once the server's host has accepted them. On a server with public rules you see only the
server's structures: the ones in your save are hidden while you play there and return when you play without the
server.

The launcher creates a **player key** on first start (`player.key` in the co-op folder). It identifies you on a
server, so nobody else can play or build in your name. Do not share the file. If you lose it, you start as a new
player.

## Keys in the game

| Key | Action |
|---|---|
| Hold F1 | The co-op keys that work in your session |
| F11 | On a server open to everyone: what there is to play and who is here; **Del** there silences or reports somebody |
| F6 | On such a server and in **Play solo**: build a job from the air |
| F4 | The group menu: what happened while you were away, everyone's cargo, the story, who is here, the history, the settings and what does not work. A press, not held. On a controller: both sticks |
| P or O | The group menu's **Players** page: who is near and on the server, the deliveries under way, the server's rules and statistics |
| Y or Enter | Text chat, where the rules allow it: type, Enter sends to everyone on the server, Esc cancels. The lines stand at the left |
| Hold X | Eight ready lines to say, also where there is no text chat; move the mouse or press 1 to 8, let go to send |
| F2 | Mark a problem in the logs |
| F5 | The group menu's **Mod status** page: what OpenStrand does in your game and what is not working. A screenshot of it helps a report |

With **Group menu** off, F4 is held for the group panel of a shared story order, P opens the server page, O is held for
the player list, and F5 turns the pages of the status screen (Esc closes it).

Where the rules allow it, the game's map shows the other players on the same part of the world.

## Test mode

Test mode lets you try features without gathering materials or resting. A group server's rules show whether it is on,
and the game confirms it once in its message feed. The launcher has no switch for it: on a server, the owner turns it on.

- **U** puts a set of material crates on the ground two metres behind you: one crate each of chiral crystals,
  metals, ceramics, chemicals, special alloys and resins. Pick them up as any cargo. One set every 5 seconds; at most
  20 of your crates on the ground at once. Crates are never removed.
- **Blood, stamina and your own battery stay full**, except during cutscenes, while you are down and while BTs hold
  you. **F3** switches each of them on or off: **Switch** changes the marked line, **Next** moves the mark, **Close**
  or Esc leaves.
- Not covered: your vehicle's battery, cargo damage, equipment wear and timefall work as in the normal game.

Test mode changes your co-op save (the crates you pick up stay in it), not your normal saves.

## Report the result

**One Test result per task.** Open the
[Test result form](https://github.com/openstrand-mod/openstrand/issues/new?template=test-result.yml) and give the task,
the version, the mode, the players and PCs, the network, the server and the result: pass, partly or fail. A pass counts
as much as a failure: most features have been checked on one PC only, and a pass on a second PC or in another home is
new information. For a whole session rather than one task, use the
[playtest form](https://github.com/openstrand-mod/openstrand/issues/new?template=playtest.yml).

**A real bug** (a crash, a wrong state, something that cannot be repeated by changing your steps) also gets a
[bug report](https://github.com/openstrand-mod/openstrand/issues/new?template=bug.yml).

1. Press **F2** in the game when something goes wrong. It marks the moment in your logs, in the logs of nearby
   players who can see you and in the server's log. One press every 2 seconds counts, at most 30 an hour.
2. In the launcher, **More**, **About and help**, **Send diagnostics**. This saves `OpenStrand-diagnostics-...zip` on your
   Desktop and shows it in Explorer. Use this button; do not zip your logs by hand. Only the button replaces your
   Windows user and computer names, network addresses, Steam ids, account numbers and e-mail addresses before the zip
   is saved. The launcher sends nothing; you send the zip.
3. Open the zip and look inside before you attach it ([contents](troubleshooting.md#what-the-diagnostics-zip-contains)).
   Do not attach it if something private is left in it.
4. Attach the zip to the Test result for Partly and Fail, and to the bug report, with what you did, what you
   expected, what happened and roughly when. Ask the other players to attach theirs.

Discord ([invite](https://discord.gg/cXVDf3dfSt)):

- **#how-to-test**: how testing works and where to start.
- **#test-results**: a forum; one post per session, with what you played and how it went.
- **#bug-help**: quick help with a problem. Bugs are still reported on GitHub.
- **#looking-for-group**: find players to test with.

Do not report a security problem in a public issue or on Discord: follow [SECURITY.md](../../SECURITY.md), which
describes how to report it privately.

## What is recorded

On your PC, in `%LOCALAPPDATA%\OpenStrand\`:

- logs of the mod, the launcher and the game's co-op parts: what the mod did, errors, and where your character was;
- after a crash, a crash report and possibly a memory dump of the game, which can contain whatever was in the game's
  memory. Send it only with the diagnostics, and only to people you trust;
- your settings, your player key and the co-op saves.

Nothing is uploaded automatically.

On a group server, kept by whoever runs it:

- your nickname, your player key (a random number made by your launcher, not your Steam account), what you build and
  like there, and your choices for that server;
- while you play: your position in the game and what you carry and wear, so nearby players can see it;
- your IP address, in the server's log, so the host can block an address that attacks the server. Other players never
  see it. How long the log is kept depends on the host; the OpenStrand server keeps it 14 days.

With **Stay on the game's own online service** on, the game sends its sign-in data to that service, as without the mod, and not to the group's server. Otherwise the game sends its Steam sign-in data to the server it is given. The OpenStrand server does not store your Steam id and
never shows it to other players. The README's [Privacy](../../README.md#privacy) section has the full list.

## Other programs inside the game

Antivirus programs, overlays and capture tools often load themselves into running games. The mod lets the game
continue, records the file in its log and holds it to the mod's limits on network and file access, so such a tool may
not work fully inside the game. If the game misbehaves with one of them, try without it and mention it in your
report. More: [troubleshooting.md](troubleshooting.md#other-programs-in-the-game).

## Stay safe

- Do not share personal information with other players: your real name, age, where you live, social media or Steam
  profile. Other players see only your nickname, your character and what you build; never your IP address, Steam
  name or Steam id.
- **Text chat** is off on a server unless its host turns it on (P shows the rules). When it is on, everyone on the
  server reads what you type, the host can read it in the server's log, and there are no private messages.
- **Players on the map** is off on a server unless its host turns it on. When it is on, everyone on the server can see
  where you are in the game.
- **Voice chat** is off in every server preset.
- Play on a group server only with people you know and a host you trust. The host can see your IP address and can
  remove and ban a player.
- A person you meet through **#looking-for-group** is a stranger. You do not have to move a conversation to Discord,
  Steam or social media because someone asks, and you do not have to play with anyone who makes you uncomfortable.
  Report conduct problems as [CODE_OF_CONDUCT.md](../../CODE_OF_CONDUCT.md) describes.
- Do not pass an invite on: anyone who has it can join the server.
- The connection to a server is not encrypted. Someone on the same network (for example public Wi-Fi) could read what
  the game sends. Prefer your home network or a VPN.
