# Strandbox

Strandbox, the in-game job editor: how it is opened, its pages and keys, and what it saves, copies, dry-runs and
publishes. For contributors and testers (engineering reference). The job format and the editor's interfaces are in
[jobs.md](jobs.md#strandbox-as-built); the config keys `strandbox` and `strandbox_key` in
[configuration.md](../configuration.md#jobs-and-strandbox).

Strandbox makes and edits a job in the game (config `strandbox`: off by default; on in test mode when `jobs` is on).
The draft is one job document: every edit changes it and checks it again with the job parser, so what is saved,
copied, dry-run or published is what the runner and the server read (`mod/jobeditor.h`, pure). Every edit is one line
for `puppet.job`, `edit VERB ARGS` ([the edit lines](jobs.md#strandbox-as-built)); the telop's rows post those lines
through the command path and a test driver writes the same ones.

## Using it

- **Open:** **F7**, category **Strandbox (job editor)**: a new job where the porter stands, the last draft, or a
  `DSJ1-` string from the clipboard; also `strandbox_key` (a virtual-key code; **F6**, 117, by default when `strandbox`
  is on), which needs no debug menu: it shows or hides Strandbox, or opens the last or a new draft. With a draft open, **F7**
  (or the key) shows and hides the editor instead of the debug menu. **Close Strandbox** on the Job page gives **F7**
  back.
- **Pages:** Job (name, description, modes, team size, open a saved draft or a server job, fork, undo, close), Line
  (record, stop, undo the last 50 m, clear; corridor width, must follow, grace, finish radius), Points (start,
  checkpoints, move, reorder, rename, delete), Areas (circles; polygons corner by corner with a height band), Traps (a catcher boss trap or a MULE trap here or at a
  checkpoint, fired on entering or leaving an area, a checkpoint, after N s, down or caught; the boss a catcher, an
  octopus, a quad, the whale or the titan; a spawn trap of any [spawn registry](spawn-registry.md) kind, count,
  behaviour and spread, its refused kinds shown with their reason; an arena), Triggers (a message, timefall, who, once or every N s, the condition), Rules (no vehicles, time limit, cases, no
  death, never down, not caught, no fast travel: off, warn, fail or penalty; allowed hostile actions: shove and
  battery drain, with team friendly fire off; the unreadable rules listed with why), Dry run, Share (save, publish,
  copy), Stages (stages and their objectives), Actions (several to a trigger), Story (a catalogue entry as a job). Modes include convoy, race, both, race and hostile, or all three.
- **Keys:** as the debug menu: arrows or the D-pad, **Enter** (A), **Esc** (B); text rows take typed characters. While
  a draft is open, **K** records its line instead of a route challenge, and its places (start, finish, checkpoints,
  areas, traps, the nearest 16) are HUD markers.
- **What it shows:** the page, the draft's summary (modes, team, counts, line length, action tier), its problems
  ("! trigger t1: area a1 does not exist") and the last edits.

## Building from the air

**F6** leaves Sam's body: fly with WASD, E and Q (or the sticks and triggers), look with the mouse. The screen shows the job and
whether it can be played (top left), what is at hand (the bar at the bottom) and the settings of what is chosen (right).

| | Controller | Keyboard and mouse |
|---|---|---|
| Place what is in the hand; pick up what is pointed at, hold to drag | A | left mouse |
| The catalogue: every thing by shelf, or by its name | Back | Tab, then type |
| Along the bar | LB, RB | 1 to 9 |
| The settings of what is chosen; nothing chosen: the job's rules | D-pad | arrows |
| Turn, copy, delete | LB RB, Y, X | Z X, C, right mouse |
| An area or a checkpoint chosen, an enemy pointed at: it comes when someone gets there; enemies chosen: it comes once they are beaten | Y | C |
| Its name, an area's message, the job's name | | N |
| While writing: a ready one that fits (`creator::ideas`), keep it, empty, leave it | D-pad, A, X, B | Up and Down, Enter, -, Esc |
| Choose one more, or leave it out | | Ctrl and left mouse |
| Choose everything within 20 m, again: 40, 80, 160 m | | V |
| Join what is chosen, so it moves as one; or take it apart | | J |
| Keep what is chosen as a thing of your own | | K |
| Undo, redo | L3 | Backspace or Ctrl+Z, Ctrl+Y |
| Publish, save, copy as text, open copied text, a new job, the saved ones | Back, last shelf | P |
| Play it, and come back to the same view | Start | Enter |
| Play it from the point you look at; checkpoints before it count as done | | Ctrl and Enter |
| With enemies chosen: only these, at once | | Ctrl and Enter |
| Leave Sam, and while you try it: back to building at once | Both sticks pressed (not where they open the debug menu); with the [group menu](group-menu.md) on, both held to open it | F6 |
| All of the job from above, and back to the view before | R3, not moving | M |
| The next thing, the one before: chosen and looked at | | PgDn, PgUp |
| One step back: the choice, the rules, then to Sam | B | Esc (F6: to Sam at once) |

- **Sam meanwhile** is held where he stands (`flycamPin`) and kept from sitting down to rest by the rest state's own gate
  (`passenger.h` `AwakeHold`): left alone he fell asleep after about six minutes, and a job played then began with him asleep.
  Who sat down before the flight gets up when a job is played (`Rise`).
- **Not from a vehicle.** F6 at the wheel, on a trike, or while riding along is remembered (`flyedit::Wish`): a line says to get off, and the view leaves him by itself once he has, within 30 seconds of the key, or within five minutes after a
  job of his own that he tried. The older menu stays away meanwhile, for it takes the key he gets off with.
- **Not in the middle of a job with others.** F6 opens the finder's page of that job then, and a flight ends when such a job begins (`Runtime::amongOthers`): from the air one would see where the others hide.
- **Short presses count** (`mod/keytaps.h`): the keys and mouse buttons are looked at about every 55 ms, later while files
  come in; a press that began and ended between two looks is known from the window's messages and counts once, at the next look.
- **A ready job is played at once** with Ctrl and Enter on its card or with it in the hand (on a controller Start, while the draft is empty): `Hand::begin`, `Runtime::flyNow`. An open draft that is ready to play is saved first and a new one begun;
  one that is not is kept open and the ready job set into it.
- **Under a roof** the floor counts: `groundz::floorAt` takes the surface at the height given when there is room for a man between it and what is above; a rock is solid all the way up, and there its top is the ground.
- **On a hillside** only the place you look at has a known height. For everything around it (the parts of a ready job, a row, the edge of a ring) the height is a guess, and `groundz::floorOn` then lets nothing under the land count:
  rocks buried in the hill have faces too, and the space between two of them passed for a room. Whoever builds from inside a tunnel or a cellar (`Runtime::insideHill`) keeps the rule for a known height. A flat portal ring is also
  raised over the highest land under it (`creator::overLand`), or whoever drops towards it falls past it.
- **A ready job finds its room.** What is level in it (platforms, gates in the air, a ship's route) needs land that does not rise into it or fall away from its lowest step. `creator::room` keeps the way the camera looks where that fits,
  else turns the whole job in steps of 15 degrees to the nearest way that does, in the hand as well as where it is put down (`Runtime::flyLies`). Where none fits it takes the best one and says that flat, open ground suits it better.
  What is built counts too (`creator::Built`, one ray per place): no part of it stands inside a building, under its roof or up on it, and from the start the first goal is not behind one (within 60 m). Whoever stands under a roof
  himself keeps what is within 20 m of him, and the job leads out into the open the short way, not through a wall (`Lie::under`).
  What is level only with itself (the strongroom of the treasure hunt) stands on the lowest ground under it (a part's `apart`).
- An empty draft opens the catalogue on **Begin with**: a delivery, a race, a team battle, a capture match, an ambush, a last stand, a heist, a way through BTs, a boss fight or one of the [wild ones](#wild), placed whole
  around the point you look at, each part on its own ground, as one step of undo.
- **It comes** (an enemy linked with two or more): with each of them, or once all have happened (a trigger's `also`). **Comes once:** all, half or one of those before it is beaten.
  **Comes after:** so many seconds after it is
  called (the option `wait`). Without a link **It comes** says what brings it (`scenejob::coming`, `set comes near|after|caught|down`, `set after SECONDS`): someone near, a time after the start, BTs that
  catch a runner, a runner who goes down. A link replaces it.
- **Where it comes** (the option `near`): at its place, around whoever brings it, or so far ahead of them, towards the job's next place (`jobrunner.cpp` `toRunner`). What a trigger places while the porter is
  held by BTs, down or in a cutscene waits until he is up (`JOB trap spawn: waits until he is up and about`, then `he is up now`).
- While a draft is tried from the air, the line at the top says for 8 s what was set off and why (`creator::because`; `STRANDBOX set off` in the log).
- **Try it with others** (**Save and share**; a server with `open_play`): the draft goes to the server for three hours (`job-trial`), the others are asked through the
  [job finder](job-finder.md), and it is played as any job (`jobmatch_smoke.py`, part `trial`).
- <a id="building-together"></a>**Building together** (**Save and share**; a server of the same version): the server keeps one draft and its revision (`job-build`, `world/buildrooms.h`); a game sends its
  draft only on top of the newest one, and whoever is behind gets that and puts his own changes on it (`mod/buildmerge.h`: thing by thing, field by field; what both changed is as the later one has
  it; what one deleted and the other changed stays; a link to something gone makes the enemies come by themselves). Every step of the undo gets the others' changes too, so it takes back only his own. The
  others' ids end in a letter of their own (`scene::tail`). What he drags is neither sent nor changed until he lets go. While he plays the draft nothing is exchanged. `mod/buildalong.h` is the
  game's side; `buildalong-test` runs four builders with slow and lost answers against the server's own code; `jobmatch_smoke.py`, part `together`, two games.
- **Show it as it will be** (the rules; `set shown 0|1` with nothing chosen): cargo, vehicles and the enemies that can be asleep (`jobaction::shown`, `standing`: up to 60, within 250 m) stand there while
  he builds, in this game only, under tags of their own. With a group chosen, **Show it now** shows that one alone.
- **Songs** (`mod/music.h`): the game's music player's tracks, played through the game's own sound manager as a race plays them; a trigger's `song`. `probe_strandfly.py`, step `songs`.
- **Only one of these comes** (`set pick 1`): one trigger that places them all and picks one (`pick`); whoever sets it off picks and tells the others.
- **Has to be beaten** (an enemy, not in a match for points): the job is done only once they are beaten (a `defeat` of the trigger that brings them, kept when what brings them
  changes: `scenejob::goal`). **Stay alive for** (the rules): so many minutes (`survive`).
- **They stand** (a group of two or more): in a circle, side by side, in rows or scattered (`formation`, `mod/formation.h`); **Spread** is the circle's radius or the distance
  between two. Side by side and in rows the group can be turned.
- <a id="your-own-things"></a>**Your own things:** choose a camp, a gate or a whole arena, press **K** and give it a name. It is on the shelf **My things** from then on, in
  every job, and is put down whole, each part on its own ground. **Delete** on its card, pressed twice, removes it. The files are `jobs/kits/*.json`
  (`mod/kits.h`). The start, the finish and patrol routes are the job's and are not kept in one.
- <a id="wild"></a>**The wild things** ([design](../../design/wild.md)). With nothing chosen: `set leap 0|10..1000`, `set again 0..5`, `set glide 0|1`, `set body 25..600` (everyone's size, percent), `set giant 0|150..800` (whoever starts it),
  `set tar 0|ground|rises|spreads` with `tarwait`, `tarrise`, `tarfrom`, `tarspread`, and `set outlast 0|1`. A force is placed as any thing (`put launch_pad X Z Y`) and has `size`, `strength`, `yaw` and `tilt`; a vehicle takes `set jets`, `wings`, `hover`,
  `wheels`, `train` and `changes`; `put gate X Z Y YAW` is a checkpoint in the air (`set air 0|1`, `airto X Y Z UP`); a titan, whale, lion or octopus takes `set opt.lead ride|boss`. A job with any of it is written as format 5. `dskit probe wild` plays them on one copy,
  `jobmatch_smoke.py`, parts `wild`, `giant` and `powers`, on two.
- <a id="arms"></a>**Arms and gear** (`mod/cargokinds.h`, shelves **Arms** and **Gear**): `put rifle X Z Y`, `set count 1..8`, `set refill 0|10..600` (seconds until another lies there). They are in the document as cargo with `count` and `back`, which makes it
  format 5. Every game makes its own with `CreateBaggage` (`mod/cargoset.h`, `jobGearSet`), follows them by their record, and deletes them when the run is over, wherever they are; the case ledger never sees them (`mod_runtime_cases.cpp`), so nobody else does. How the
  game's list of items is read: [game_offsets.md](../../../mod/game_offsets.md#every-item-of-the-game-live-2026-12-24). `jobmatch_smoke.py`, part `arms`, checks it with two copies.
- **Only the chosen enemies** (`jobeditor.h` `dryChosen`, `scenejob.h` `only`): one run of a job made of them and of what stands there. They come as the run begins, all of them also where only one of several would; no rule, song, message, checkpoint or
  other enemy is in it, and it is over when they are beaten. Sam begins 25 m (a boss: 55 m) beyond the group's edge, on the side the camera looked from. The draft does not change and need not be ready.
- **Unhurt while you try it** (`set unhurt 1`) is the player's, not the job's: a dry run then keeps him from harm; the document does not change.
- **Compete:** a capture zone gives a point a second to whoever holds it alone; checkpoints give 10, beaten enemies 25, a boss 100.
  The rules set the points to win, the time, two to four teams or the [sides of the server](factions.md), and race or hostile race.
- Only settings that work on the thing are listed (`flyedit-test` turns every one of them both ways).
- A job with a name of its own is saved when you land or play it.
- **Save and share** is the catalogue's last shelf. A card that cannot be used yet says why; publishing or saving a job without a name asks for it
  first, and goes on by itself. A saved job is deleted there with X or Delete pressed twice; its file goes to `jobs/deleted`. What the server answered is shown at the top of the screen (`jobmatch_smoke.py`, part `publish`).
- The game's own HUD stays on screen; no switch for it is known (`mod/game_offsets.md`, the game-state flags).

The interface is `mod/creator.*` (what there is and what is shown), `mod/flyedit.*` (what the buttons do) and `mod/overlay_ui.*` (how it
looks). `make -C mod build/overlay-shot` draws its screens into files without the game.

## Saving, sharing and the dry run

- **Kept by itself:** within 2 s of a change the draft is written to `jobs\autosave.dsjob.json` (on a thread of its own;
  only while it has no problem, so the last good one stays); the draft worked on before it is `autosave-previous`.
  In a new game `strandbox_key` (or `edit open last`) opens it again.
- **Files:** save writes `jobs\draft-NAME.dsjob.json` beside the config (so `puppet.job load draft-NAME` runs it), or
  `draft-NAME-2` and so on when another draft has that file; a file is replaced in one step (`common/fileio.h`);
  copy puts the `DSJ1-` string on the clipboard, in `jobs\draft-NAME.dsj1.txt` and in the log (`STRANDBOX copied`).
- **Dry run:** the draft alone (team 1) in the runner, traps included, started with a 5 s countdown once the porter is
  at its start; the editor comes back 3 s after it ends with the result. The draft can be saved, copied and published
  while its dry run runs. In test mode **Go to the start** teleports there.
- **Publish:** needs `job_token` (with publishing) and `online_server`; the server's id is kept, so publishing again
  makes a new version. A job opened from someone else's id is published after **fork**.

## Status and tests

`mod_status` has `strandbox` (shown, page, level, counts including polygons and stages, a polygon being placed, managed or story, valid, errors, digest, dry run, the last edits). The lab
read `jobdoc` (puppet.cargo, stamped; `puppet_probe`; refused in a release build) prints the open draft as one `JOBDOC
{json}` line: `open` (false and nothing else when no draft is open), `name`, `id`, `valid`, `errors`, `format` (the
document's own), `digest` (the rules digest of the document read back; `null` when it cannot be read), `tier`, and
`doc`, the canonical document itself (`null` when it cannot be written; its places are presence axes, `[x, height,
z]`); `mod/labreads_test.cpp` checks it over a real draft (mutant `JOBDOC_FORMAT`). Tests:
`make -C mod jobeditor-test` (four mutants), `mod/test_strandbox_world.py` (the fake world through `openstrand-server`:
opened from the debug menu, a line walked, checkpoints, an area with a message, a MULE trap, save, copy, dry run to the
finish, publish; off without `strandbox`, with a mutant build), the config's default in `mod/unit.cpp` (mutant
`CONFIG_STRANDBOX_DEFAULT_ON`).
