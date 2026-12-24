# OpenStrand <version> (alpha)

Release notes for OpenStrand <version>: eight more languages, meeting other players on the main server, and faster building. For players and
testers. Install, join and reporting instructions are in
[Testing OpenStrand](https://github.com/openstrand-mod/openstrand/blob/main/docs/players/testers.md); the full list of changes is in the
[changelog](https://github.com/openstrand-mod/openstrand/blob/main/CHANGELOG.md).

Requirements: DEATH STRANDING DIRECTOR'S CUT on Steam (build 13300582), on the Epic Games Store (the same game version) or,
experimental, from the Xbox app / PC Game Pass (1.4.1961.0), and 64-bit Windows 10 or 11.

## Updating

Close the game and the launcher, run the new `OpenStrand-Setup.exe` and choose **Update**. Co-op saves, settings and
keys are kept. Everyone in a group needs this version, and a server of your own has to be updated too.

## Downloads

| File | Description |
|---|---|
| `OpenStrand-Setup.exe` (+ `.sha256`) | Single-file Setup installer. Not code-signed; in Windows SmartScreen choose **More info**, then **Run anyway**. |
| `openstrand-<version>.zip` (+ `.sha256`) | Portable zip for manual install (run `openstrand.exe` from the extracted folder). |

## New

- **In your own language.** German, French, Spanish, Brazilian Portuguese, Russian, Japanese, Korean and Simplified Chinese, in Setup, the launcher and the game. The launcher follows Windows and the mod follows
  your game; the globe at the lower left of the launcher changes both. These are first translations: if a line sounds wrong, [correct it](https://github.com/openstrand-mod/openstrand/blob/main/docs/contributing/translating.md),
  you need no tools for it.
- **Names and jobs in your own letters**, and **Ctrl** and **V** pastes wherever you type in the game.
- **Who is here, and go to them.** **F11** shows everyone on the server. One press sets you down beside them, **Go back** brings you back.
- **Say something to strangers.** Hold **X** for eight ready lines. Everyone reads them in the language of their own game. On the main server you can type too (**Y**).
- **Silence or report somebody.** **Del** on a player in **F11** leaves out all they say and send, for you alone, or tells the owner of the server. **Del** on a job reports the job.
- **Trouble for the others.** In a race or a match, enemies can come to everyone but the one who set them off.
- **Enemies that find you.** While you build, an enemy's settings say when it comes (after a time, or the moment BTs catch someone) and where: at its place, around whoever it is, or up to 200 m ahead on their way. MULEs, Homo Demens and soldiers can also **come for you**, on foot, from wherever they are.
  [Job recipes](https://github.com/openstrand-mod/openstrand/blob/main/docs/players/job-recipes.md) shows what to do with it, and six other jobs to build step by step.
- **A row in two clicks.** Place one thing, hold **Ctrl** and click where its row ends: a fence, a wall, checkpoints, enemies. On a controller hold **Y**.
- **Building is calmer.** The game's own display makes room, only the keys that matter are shown, **H** shows all of them, **+** and **-** change the size of the words, and **Ctrl** and **Enter** tries only the enemies you chose.
- **The job of the day** stands on the **Play online** card of the launcher, with today's best. One click, and it waits for you in the game.
- **Welcome** and **First steps:** small cards for the first visits to an open server or a group's story, and for the first flights with **F6**.
- **The three best porters of the week** wear their place on their name tag.

## Fixed

- **Going to another area during a job froze the game,** in every version until now: a still picture without Sam, and no way out of it. It no longer does.
- What a job brings when BTs catch you, or when you go down, waits until you are up again. It came while they still had you, or not at all.
- The rings and zones of a job go behind Sam, his cargo and other people. They were drawn over them.
- Enemies on a drawn route no longer turn back halfway when the next point is far.
- The questions before you join a server are back: since v0.6.0 the answers stood there without them.
- A game that signs in to its server again, after a lost connection or from the title screen, is let in.

The rest is in the [changelog](https://github.com/openstrand-mod/openstrand/blob/main/CHANGELOG.md).

## Known issues

- Nobody who speaks the new languages has read them through yet. German, Chinese and Russian were looked at in the game, the others only in the launcher and in pictures.
- Meeting others, the quick chat, silencing and reporting were tested with two copies of the game on one PC. Tell us what breaks with more players.
- A name has room for 32 Latin letters, 16 Cyrillic or 10 Chinese, Japanese or Korean ones.
- The new parts were not tested on the Epic Games Store and Xbox app versions. On Xbox there is no building from the air.
- The cards and the building screens are drawn over the game. If they do not show, the picture flickers or the game stops at the start,
  turn off **Drawing over the game** in the launcher (**Settings**, **Group settings**, **Show every setting**) and tell us your graphics card and whether HDR is on.
