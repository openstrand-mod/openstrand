# dskit: group feature smokes

For mod developers: how the group feature smokes of `dskit` run, what each one asserts and the game facts they depend
on. Part of the dskit documentation (index: [README](../README.md#group-features)). Paths are relative to `tools/dskit`.

- [Running a group smoke](#running-a-group-smoke)
- [What the smokes assert](#what-the-smokes-assert)
- [Config keys and the feature guard](#config-keys-and-the-feature-guard)
- [Readers and evidence](#readers-and-evidence)
- [Setup shared by the smokes](#setup-shared-by-the-smokes)
- [The four small group-play smokes](#the-four-small-group-play-smokes)
- [Second batch: fights2, wasted, contracts, groupextras](#second-batch-fights2-wasted-contracts-groupextras)
- [bosses](#bosses)
- [Finding the shared locker in the terminal](#finding-the-shared-locker-in-the-terminal)
- [vehfollow](#vehfollow)
- [orderhide](#orderhide)
- [ordertimers](#ordertimers)
- [looks](#looks)
- [gearlooks](#gearlooks)
- [deliver](#deliver)
- [vehicles2](#vehicles2)
- [Case ledger smokes](#case-ledger-smokes)
- [Convoy and job smokes](#convoy-and-job-smokes)
- [hostile](#hostile)
- [MULE authority: mulesam](#mule-authority-mulesam)
- [Cutscene vote: cutvote](#cutscene-vote-cutvote)
- [Title flow: titleflow](#title-flow-titleflow)
- [Named-save startup, logo skip and room wake: titleboot](#named-save-startup-logo-skip-and-room-wake-titleboot)
- [Order gate: ordergate](#order-gate-ordergate)
- [Setting match: settingmatch](#setting-match-settingmatch)
- [Native garage: garagenative](#native-garage-garagenative)
- [Backlog smokes and the live-proof backlog](#backlog-smokes-and-the-live-proof-backlog)

## Running a group smoke

All of them use two group-play copies, their own loopback `openstrand-server` with friends rules, and the baseline
`ep3-28h` in both copies, unless a row below names another. Each name is registered in `kit/dskit`.

```sh
dskit smoke handover --help
dskit smoke handover example --dry   # --plan is the same; game-free
dskit smoke handover live1           # live: the settings file and a deployed feature build are required
```

The same interface works directly: `python3 kit/NAME_smoke.py --help` or `python3 kit/NAME_smoke.py TAG --dry`. Help and
plans run before `kitenv`, baselines, slot configs, the live lock or any Windows tool; they do not read or write the
copies. The JSON plan lists the config expressions, the symbolic `ds` calls, the assertions and the ending, and describes
the scenario without executing those expressions.

- Set `DS_MOD` to the mod checkout under test when it is not the checkout the kit is in.
- Use a fresh tag each time (a tag is used once) and deploy the same mod and proxy build to both copies first
  (`dskit deploy TAG`; `dskit smoke` does not deploy).
- The group smokes are opt-in. They are not in the `dskit prepush` defaults.
- The default timeout is 45 minutes (`DSKIT_SMOKE_TIMEOUT` overrides it), with time to finish the cleanup on termination.
- A smoke built on `group_live.Live` has stages and a warm mode: see [Warm sessions](warm-and-fast.md#warm-sessions).

## What the smokes assert

| Smoke | What it asserts, from process and server state |
|---|---|
| `handover` | H offers and accepts a carried case; the giver loses exactly one and the receiver gains one in their carrier chains; the offer is in the game's info queue and that server handover finishes |
| `lockers` | A seeded shared-locker mission reaches game memory; a real menu deposit reaches the visitor, a take wins once (the second take answers 409), and the depositor receives its server like |
| `lostcargo` | Seeded lost-mission ids reach the visitor's handed list after a restart with a fresh tag; a simulated delivery reaches the owner's info queue once |
| `lostsource` | Exploratory, not judged: which real actions make the game itself POST a lost-cargo mission (`addMissions`). Case ledger off. Per action (`LOSTSOURCE_ACTIONS`, default A,B,C,D1,D2,D3,E; F optional) s0 makes and picks up a Resins crate, acts, and the server trace is watched for `LOSTSOURCE_WINDOW_S` (300 s): A crate left, s0 teleports 1.4 km away; B the same plus save, title screen and Continue far away; C deep water (needs `LOSTSOURCE_WATER=x,y,z`, none known); D1/D2/D3 a lower fall, the 80 m fall, the 80 m fall with the crate set down beside s0; E a test voidout crater with the crate on the back; F a loaded truck left far behind (unverified recipe). The report lists per action the posts (bodies, item hash, place, pot), the crate's records in s0, the server's own mission notes and s1's `handed` ids after it asks again. Hard: both signed in, both alive, no fault record |
| `mappins` | Three own pins (a single and a route) reach the server and the visitor map's state counters; the visitor's user-marker block stays empty; removing the route leaves one pin |
| `supply` | Construction memory counts the giver's 50 metals in the correct own and net sets, then a stand-in's 30 in both; repair durability gains match and neither effect repeats |
| `parked` | The visitor's online vehicle actor matches the parked truck's id, type and place; it goes when reclaimed; the visitor then takes the next copy and drives it over 3 m |
| `garagenative` | One cold `ep3-28h` copy at Lake Knot, no server: the terminal `Garage` row opens the `Vehicle` sub-page. No `GARAGE_NATIVE_STORE_LABEL`: bounded read-only discovery, the focused rows are recorded in `discovery.vehicle_rows` and the run is a documented skip. With the store and retrieve labels it selects only exact whole text nodes, confirms only exact dialogs, and passes only when the `lift -> declared storing` and `storing -> lift` `garage_accept` receipts both name the same truck |
| `vehfollow` | With `vehicle_drive_apply` on both copies, the visitor makes the real follower `ydrive-<player>` for the host's debug truck or bike, logs `attached`, `heard` and `velocity sets`, and paired pose reads show it moved with the host and stopped after the brake; opt-in `VEHFOLLOW_SCENARIO` (`turn`, `handover`, `turn_handover`) adds steering/yaw tracking and driver dismount plus parked-owner handover checks with exact local GameActor ids |
| `orderhide` | Two games with the validated standard order `0x372d7` under way (its live display number and category are read and recorded): the leader hides and shows it through the native `SetShown` setter with the lab verb, the visitor's follow calls the same setter and reads the hidden bit back, the server hands the change only to the other game (party, fresh age, name), a bad key/value is 400 and the flood window 429; an absent order or setter is a read-only capture and a skip |
| `ordertimers` | Two games in the only validated timed order (native `0x10e`, display no. 38): both timer rows exist and are Running, the follower's elapsed follows the leader's within 1 s through `TIMERS set ... (SetCurTime called)`, both timers reach the server (`GET /coop/events`, fresh age and party), and neither order ends early; when the starting order or its timer is absent, a read-only census and the exact blocker are reported and the run is skipped |
| `ordergate` | Two copies on the C1 Port Knot order (native 120, display 14; default `lease` mode): the guest Continue/Load is refused through `pad.script` while the host holds the titleflow gate, one copy claims the shared order and the other follows, the stopped holder's 40 s lease expires to the follower, and apply off shows the detours absent. `ORDERGATE_MODE=wide` reuses the `order16` recipe and follower staging on `story-25-order15-done` to verify the followed-cutscene wide lock and native story-order suppression (`ORDERGATE_APPLY=on` vs `off`), or records guarded diagnostics and skips naming the missing checkpoint state |
| `settingmatch` | Two games read their native difficulty read-only (`settingmatch_read.py`): different values make each log name the other player and its value in `SETTINGS setting 1 differs ...`, and each receives the other's fresh token-authenticated `setting` event; equal values run the same relay with no warning; the difficulty and its whole source are unchanged, no refusal is logged; a bounded subtitle observe-only stage records the relayed lines, zero shown lines with apply off and the exact gap to native replay, or names the missing native cutscene/talk proof |
| `deliver` | With `case_ledger`, `group_orders` and `share_story_cases` on both copies and the server rule `cargo=on`, the target copy's order is under way with all four rows open while the server world says the other porters delivered units 1+2; the ledger makes their arrived copies, `puppet.cargo deliver` completes the order through the terminal's chain, the cargo is deleted, the six save-gate lists end below 1 and no ledger case stays live |
| `rescue` | A real BT-caught porter gains blood, the helper pays (native readback plus memory gauges), the caught state remains, and a second transfusion within 10 s is refused without a second payment |
| `signs` | A served sign appears once in both sign managers with the same owner, kind, place and phrases; its like update is observed; deletion removes it without touching own signs |
| `zipline` | Two other builders' and the host's new ziplines stand and link both ways in both games; deleting one removes it from every link list |
| `gestures` | At least one requested gesture plays; each played type reaches the visitor body's animation controls and ends; repeated input is paced and the visitor initiates none |
| `deathphoto` | Photo Mode freezes one shown body for at least 15 s and resumes with zero body removals and no relay LEAVE; B's real fatal fall yields ordered DEATH stages, death-pose counters and collapsing, lying, hidden and alive body flags and controls |
| `spectate` | A watches B through the mod's camera pushed on A's camera stack (route `stack`): the stack is one deeper with the pushed camera on top, 4.5 m behind B, never overridden; Esc during the watch pops it once and restores the stack top and input; a second watch pops when B leaves relay range |
| `pullfree` | A capture and shadow recipe; N within 3 m adds one native kick bounded by the quarter-threshold cap, matching the progress memory with unchanged blood; a second N within 10 s adds no assist; the native release is only observed |
| `together` | Both copies ready on the same generated DSR1 challenge; K on A starts both countdowns to the end; both run with `route.together`; the paired elapsed clocks agree within 300 ms |
| `wasted` | Seeded wasted cargo reaches a native game's gateway answer before scripted gets, is handed only to the other player and is removed by a scripted take; halving one served generator's durability reaches the other game's construction memory through `group_wear` |
| `contracts` | Server-only fallback: A's `setStrand` add of B is read by `getRelationships`, both calls are traced and `/coop/contracts?player=hostsam` lists B |
| `groupextras` | Optional substeps: X-wheel Ready in the other's quick-chat log and both copies' `mod_status` counters; held-B aimed coordinates in the other's ping and queue; a stand-in's board order answered to both games' GETs; matching COLOURS rosters; the H carry and H vehicle load substeps are skipped here (`groupcarry`, `groupload`) |
| `groupcarry` | s0 brought down for real (`GROUPCARRY_DOWN=catch` uses the pullfree catch, `fall` the deathphoto fatal fall): s1's help-marker line and `group_help` entry; s1's H carries them (`CARRY carrying`, `carried by`, `held at the back`); their mover holds them (state 2) within 0.6 m of a point 0.35 m behind and 0.25 m above s1; H again lets go (mover 0); the marker count returns to 0 |
| `groupload` | The visitor's crate (handover's create and E) and the host's garage truck driven out (as `vehicles2`): beside it, H offers the crate onto the vehicle; the owner accepts, makes the case once and reads it back on their carrier; the visitor carries one fewer; `group_load` counts |
| `fights2` | One owner and one visitor; component and record catcher health 100, 75, 60, each reached once; stopping only the owner promotes the same visitor catcher under a new fight id, without a clear or a health reset; its next hit reaches 50 once |
| `launcherjobs` | See [Convoy and job smokes](#convoy-and-job-smokes) |
| `collide` | With `others_collision` on, the capsule's mover resource holds a keeper height at least 3.2 m; walking into the body neither climbs it nor passes through it; the body moved out of range or disconnected in a cold run leaves no capsule in the world and the old place can be walked across (`standing_m`, `in_world` in mod_status; poses from `vehicles2_read.py`). Opt-in `COLLIDE_VEHICLE=1` adds vehicle entry: s0 spawns the debug-menu truck, s1 stands 2 m outside the left door with its capsule in the world, and s0 boards with the game's own F, at each door spot in turn (`vehicle_entry_next_to_body`). When no spot boards, s1 moves away and s0 tries again: boarding then is a failure of the body, not boarding is a skip. Ladder use is not covered: `ep3-28h` has no ladder and the ladder checkpoints are in another region |
| `held` | Receiver-only `others_held_apply` (E5): both copies draw the anti-BT handgun with the existing exact weapon-wheel pad; the sender's `HELD sending right ITEM (CLASS)` is the transport readback, the receiver logs `making`/`is in the hand`, and `held_read.py` names the exact `ds/entities/cinematics/` film-prop path on `MTP_R_Hand_a`, visible, within 1.5 m of the verified hand helper and 2 m of the body. The apply-off copy logs `would draw; others_held_apply is off` and holds no film prop; moving the sender far away removes the prop. An item with no film prop (a tool) is reported as the exact unsupported item/class, never substituted |
| `throwprops` | Two copies with `shot_sync` and `throw_send` on and `throw_props_apply` on the receiver only (D7): both copies equip a known supported grenade or multi-rod with the held/storyplay weapon-wheel recipes and the exact `HELD this porter holds right ITEM (CLASS)` readback; a probe first proves the held `key 1` reached the game (a `WeaponSelector` UI line; a resting porter is stood up first), then all eight wheel directions are tried, one page turn to the grenade page first; the sender's `HELD sending` readback agrees; a fresh `THROWSEND ejects .. sent ..` sender receipt and `THROWS sent .. heard ..` receiver receipt arrive; the receiver's bounded `THROWPROPS active .. ready .. begun .. realized .. placed .. ended ..` snapshots show placement within `MaxProps` and cleanup (`active 0 ready 0`) with no failed/lost/unsupported/bad-owner/cap-full increment; `held_read.py` finds no attached film prop on the sender's body; and the apply-off control receives the wire yet has no `THROWPROPS` line. Unknown throwable setup is an explicit skip, never a substitute; no destruction, blast or damage test is made |
| `gearlooks` | Two-copy native gear appearance acceptance (`others_gearlooks`, E7): preserves `others_gearlooks_apply=False` by default for a bounded passive inventory/reference comparison (`looks_read.py gearlooks` and `bbwatch`, zero native writes); opt-in `GEARLOOKS_APPLY=1` verifies receiver ArtParts variations and internal `LightColor`/`LightIntensity` (keeping `BottomLight*` untouched) and reports exact missing inputs or baselines if a physical stress change cannot be verified |

For a cold `throwprops` run with no throwable in either copy's inventory, set `THROWPROPS_FABRICATE=1`.
Both copies walk the native Fabricate Equipment menus for Hematic Grenade (Lv. 1), reading every row of every
catalog tab; if fabrication fails, a guarded alternative takes exactly one exact Hematic Grenade (Lv. 1) out of the
Private Locker, reads the exact take action label before pressing, and equips it through the same weapon wheel;
`THROWPROPS_LOCKER=1` forces that source alone. The smoke still requires the exact equipped item and fresh transport
and placement receipts.

Set `HELD_SHOTS=1` to check captured, delivered and replayed shot counts after the equip step. The shooter must see no
return echo. It then checks the tracer alignment from the mod's bounded `SHOTCAP`/`SHOTR` lines (`shots_align.py`): the replay
origin must be the drawn body root + the sent anchor in the body's yaw frame, within 1.5 m (a replay that used the real root
fails). Native hit suppression is left for a run with a target on the line of fire: the report records `hits dropped`, and no
target means there is nothing to suppress.

The remaining smokes have their own sections: [`bosses`](#bosses), [`vehicles2`](#vehicles2),
[the case ledger family](#case-ledger-smokes), [`jobconvoy` and `convoytraps`](#convoy-and-job-smokes),
[`hostile`](#hostile), [`mulesam`](#mule-authority-mulesam) and [`cutvote`](#cutscene-vote-cutvote). The smokes written
for features that had none are in [Backlog smokes](#backlog-smokes-and-the-live-proof-backlog).

## Config keys and the feature guard

`feature_smoke.py` checks the config key guard in the selected mod checkout before it reads a slot config or launches
a helper. A smoke refuses a checkout whose feature parser does not know its keys, before any launch. Do not rename a key
to get past the refusal. Keys keep the feature parser's spelling:

| Smoke | Keys |
|---|---|
| `handover` | `group_handover` |
| `lockers` | `group_cargo` |
| `lostcargo` | `lost_cargo_notices` |
| `lostsource` | `lost_cargo_notices` (`case_ledger` off; `LOSTSOURCE_LEDGER=1` turns it on as a control) |
| `mappins` | `group_markers` |
| `supply` | `group_materials` |
| `parked` | `parked_vehicles` |
| `vehfollow` | `vehicle_drive_apply`, `vehicle_drive`, `others_vehicles`, `parked_vehicles`, `strand_notices`, `debug_menu` |
| `deliver` | `case_ledger`, `group_orders`, `share_story_cases` |
| `rescue` | `group_rescue` |
| `signs` | `group_signs` |
| `zipline` | `group_ziplines` |
| `gestures` | `gestures` |
| `vehicles2` | `rider_pose`, `vehicle_push`, `others_vehicles`; with `VEHICLES2_CAMERA_GUARD=1` also `ride_camera`, `save_guard` |
| `collide` | `others_collision` |
| `deathphoto`, `spectate`, `pullfree`, `together` | `others_death_pose`, `spectate`, `group_pull_free`, `route_together` |

All config expressions are visible in `--dry`.

## Readers and evidence

- `groupstate.py` reads carrier chains, user pins, blood, caught state, animation controls, construction materials and
  repairs and the info queue. `lockers_read.py` reads online missions and facilities. `zipline_records.py` reads zipline
  records and links. Other assertions use the server's state or the mod's game-thread state reports.
- Screenshots are not evidence. Only `vehicles2` and the lockers smoke's discovery mode take them, for the record.
- The shared ending stops only the recorded games and this run's helper, restores the configs, checks the exact process
  crash records, compares the real saves, verifies both slots and restores `ep1`. Missing or failed evidence fails the
  smoke. Server traces are deleted at the end.
- `python3 kit/enemypose.py AUTH_LOG PUPPET_LOG [--from T] [--to T] [--lag-max 600] [--clock t|wall]` (offline; any two
  mod logs with `puppet_probe` lines) pairs each puppet `ENEMYPOSE` line with the authority copy's `mine` line of the
  same member (epoch bits 40-47 of the key cleared). It interpolates the authority's pose at T minus the lag for lags
  0..lag-max in 50 ms steps, over the joints that move more than 15 degrees and are not `MTP_*`, and prints per member the
  best lag, the mean, median and p90 angle, the sample count and the 8 worst joints (JSON). Time is the line's `t`
  (shared by both copies on one PC), or with a `SEQ WALLCLOCK_MS HASH` prefix `--clock wall`. Test:
  `tests/test_enemypose.py`.

## Setup shared by the smokes

Both shared setups (`group_play_smoke.py`, `group_live.py`) start the server with `--policy friends --policy-set
rankings=off` (`server_policy`). A copy signed in to the server asks for its ranking records after the save loads. A
world without the ten-medal answer (before the server answered it) sent an empty `rw.ms`, and the game crashed reading it
(`ds.exe+0x34598a0`, about 2.5 s after `AUTO in game`; the relay then showed the other copy `left` and `frames 0`).
`signals_smoke.py` never signs in, so it does not meet this. Pass `rankings=True` to `setup` only for a rankings smoke on
a fixed world.

## The four small group-play smokes

`deathphoto`, `spectate`, `pullfree` and `together` share `group_play_smoke.py` for setup, the `ep3-28h` baseline and the
standard `Runtime.cleanup` ending. They take no screenshots; `--dry` includes the shared setup and the config keys.

`group_play_read.py` adds its own folder to `sys.path` for Windows Python in isolated mode. Its camera, body and struggle
modes only read memory. Its status mode calls the loaded `mod.dll`'s public `mod_status` export on a short remote thread.
That needs CREATE_THREAD, VM_OPERATION and VM_WRITE rights on the process, verifies the recorded process's creation time,
resolves the export in the loaded PE and writes only temporary thunk and JSON storage. A denied call, a timeout, a changed
process identity, a short read or an oversized JSON fails the smoke; a timed-out call's scratch storage remains until the
recorded game is stopped. No gameplay state is written. Paired status calls open both processes before sampling; the route
clock comparison compensates the observation time and includes both calls' measured uncertainty. The body and struggle
watches run at 50 ms, write state changes to the run's evidence and stop through an owned stop file.

**deathphoto.** Photo Mode first, then death and respawn, so the photo check requires `others.removes == 0`.

- F8 is the assumed PC Photo Mode toggle. `DEATHPHOTO_OPEN_PAD` and `DEATHPHOTO_CLOSE_PAD` override the semicolon-separated
  pad lines (defaults `key F8 200;wait 1000` and `key F8 200;wait 500`). The report records the UI page and flags (slot 16
  expected), `event`, frozen body samples and pause counters.
- B is dropped 80 m above the level test spot with `puppet.ride place`; the fall must produce a real Down state, not a
  reload that bypasses the collapse. The assumed Seam recovery is `key LMB 5000;wait 1000`; `DEATHPHOTO_REVIVE_PAD`
  overrides it. If the game needs swimming back to B's body first, the default fails at `death_alive_logged`. No synthetic
  Down or respawn is substituted.
- A fast body watch checks `Is_Dead`, `Temporary_Bool0` and visible flag bit 1 through collapse, lying, hide and alive.

**spectate.** Needs the mod's camera-stack route.

- Before the watch the status says `stack_ready` and the stack's top (`Player+0xe8`, top entry minus 0x20) is the porter's
  camera. During it: route `stack`, `pushed`, no `push_refusal`, the status camera on top in memory with the stack one
  deeper, and the pushed camera (not the porter's, which stays still) 4.5 m from B's raised focus and behind them,
  `camera_overridden` false.
- Esc is pressed only while the watch is active (an Esc before the watch opens the pause menu): `pops` 1, `pop_skipped` 0,
  stack and camera back. B then goes 300 m away during a second watch: a target-loss stop, `pops` 2.
- A refused push without the mod's clean refusal fails at `*_stack_route` with `route: free fallback: ...` and the stack's
  entries (vtable, mode) in the report. When the mod refuses cleanly (no safe camera exists to push in play), the line is
  `SPECTATE refused: camera push refused (no plain camera to copy)`, the status is inactive with input free, the route
  empty, no pushes, pops or writes, `camera_overridden` set (the roster's map marker), the stack and the porter camera
  unchanged. That is `outcome: refused (map marker fallback)`, a pass; Esc, range and the roster marker are `skipped`.

**pullfree.** A BT capture and a usable native phase 3 must last long enough for the watcher and the first N.

- s1 shadows s0 at 2 m, as in `rescue`; the capture is bounded by `PULLFREE_CATCH_SECONDS` (600). Blood fallback and test
  refills are off.
- The fast watch correlates the logged V to W with process progress, the native kick, scale and threshold, and no receiver
  blood change across that write; the helper's blood stays unchanged. Sampling must catch the write before another native
  kick changes it. The second press comes after 4 s (past the helper cooldown) and inside 10 s, with no second accepted
  assist. Natural later progress is not taken for another assist.
- The native release is observed for up to 120 s: Caught and Is_Drag clear, an invalid drag handle, the phases seen and
  death or void-out evidence are reported. If a clean release is not established, `release_result` says `skipped`; the
  release is never required. A far-away third press and blood-fallback permutations are skipped.
- `PULLFREE_PROBE=1` replaces the assist with a read-only probe (`group_play_read.py watchprobe`, 0.2 s while caught). It
  reads every derived chain to the drag state (porter `+0x5460` controller `+0x54a0` DSPlayerState `+0x8a0`; porter
  `+0x520`; the `+0x54c8` inventory's `0x800..0x900` pointers), the sub-state, phase and progress, and the caught controls.
  No N is pressed, pull and rescue are off and s0's pad is replaced by a wait at the catch. Up to `PULLFREE_PROBE_CATCHES`
  (2) catches of `PULLFREE_PROBE_SECONDS` (150) each; rows go to a `*-watchprobe-s0.jsonl` file in the evidence.

**together.** Both baselines must reach the generated challenge's 10 m start zone near game coordinates 1145,295,165, and
the relay must support RaceStart and RaceGo. `route_record_key` is the numeric VK 75 (K). The clock polling must complete
accurately enough for the 300 ms bound, and both full countdowns are required in each mod log. The run ends at the shared
start; the game's own races and rankings are optional and normally `skipped`. If the game issues `putRankingRecords`,
the report keeps the call count and the numeric fields only. The account-bearing raw trace is deleted by the standard ending.

## Second batch: fights2, wasted, contracts, groupextras

These use `group_live.py` for the two-copy and server setup and the same `Runtime` ending. Deploy matching rebuilt
proxies and mods and the wire identity to both copies first.

```sh
dskit smoke fights2 TAG
dskit smoke wasted TAG
dskit smoke contracts TAG
dskit smoke groupextras TAG
dskit smoke fights2 --dry   # plans without a Windows tool or DS_MOD
```

- **fights2.** Both porters reach the 668,252 BT area and the test commands start a single catcher. Reads validate the
  component's owner and both life fields, not the manager's cached percent. The native lab hit subtracts N for `catcher
  100+N`: 125, 115 and 110 give 75, 60 and 50; an incidental native hit can fail these exact checks. The visitor must have a
  live, eligible copy at the owner's exit, and the server stays running. The relay offers a fight only within the fight's
  map area, so the mod must set the catcher fight's area (each porter reports MAP area 200); otherwise the smoke fails at
  `visitor_joins` within 20 s, before the catcher kills the owner's porter (about 75 s). `linked_servers` says `skipped`;
  several real visitors and saved-game consequences are outside this two-copy smoke.
- **wasted.** The mission id the baseline's spawn asks for (qid 226) must be fetched at startup; a different seeded id gets
  no answer. A reflected `putWastedBaggages` is seeded before launch (so the smoke refuses a warm session), and the trace
  must show the case in a native `getWastedBaggages` answer before any scripted get. Server-only gets and a delete then
  check owner exclusion, exactly one case and removal. Unknown, and reported `skipped`: the upload action, the coordinate
  units, native case realization and native pickup and delete. The wear fixture is the supply smoke's third-party
  generator near Lake Knot. Both copies must build it and read a positive full durability. With its builder absent, the
  lower server player number (s0) wins; only s0 is halved by a lab command, and s1 must log WEAR and converge in memory
  within 2 % (at least 1). Load and repair grace can delay this up to 100 s. Natural timefall's rate and the game's reaction
  beyond the durability field are not established by this controlled step.
- **groupcarry.** The catch lasts seconds, so s1's H is pressed at once and again every 0.3 s for up to 8 s. The carried
  game accepts only while its porter is down or caught and in play: a catch that ends first, or a fall that takes s0 to the
  Seam, ends the carry. The report keeps both copies' CARRY lines.
- **groupload.** The truck is the host's own garage truck, shown at the visitor (`RIDE partner vehicle made kind=2`); the
  visitor stands 2.8 m to its right.
- **contracts.** The game's menu path is not established, so the smoke reports `scope: server API only` and `game_menu:
  skipped`. It uses each game's current login token from `world.json` afresh: a token kept from before the launch is
  invalid once the native game signs in. It claims no menu interaction, cancellation or native contract display.
- **groupextras.** Each substep records `passed`, `failed` or `skipped` with a reason; a failure after sending an action
  fails the smoke. It never forces death or a terminal or garage sequence. Carry needs a down or caught porter and a ready
  native hold; board needs an existing active order; loading needs a readable shown truck or bike plus carried resins, and
  places the giver beside its outline. These three commonly skip on the untouched baseline. Quick chat depends on X+1
  selecting Ready. An aimed ping needs a real HUD camera row (the fallback to the porter's feet fails that step). The colour
  check compares the two 201 and 202 rosters; the visible native tint is not implemented and not claimed. A loaded crate
  counts only after the native holder readback, not after a load request.

`group_features_read.py` adds fail-closed readers for catcher and component state and for structure maximum durability
(build 13300582). It adds its own folder to `sys.path` for Windows Python in isolated mode and takes no screenshot. Offline
coverage, including missing MULE ids and double-damage and reset fight oracles: `tests/test_feature_smokes.py`.

## bosses

`dskit smoke bosses TAG` runs a boss fight with an owner and a visitor in two copies. The campaign mode needs a story
boss fight (`BossBattle` bit 15 with fact 12 clear). The private room's Boss Battle replays set fact 12 and are excluded
from the campaign mode by design, and no lab command starts a campaign boss. The smoke has three modes.

**Campaign candidates.** `BOSSES_SAVE` is a comma list of up to three checkpoint names from the `full` baseline
(default `quicksave21,quicksave22`; tags a, b, c). Each is loaded in both copies (`savebase.py SLOT full --only SAVE`),
pictured in the world and after the wait (`SAVE-inworld`, `SAVE-after`, for the record) and its state bits named. If no
boss comes within `BOSSES_WAIT` s (150), both copies walk toward s0's nearest catcher, or forward with W for
`BOSSES_WALK_MS` (8000), then wait 90 s more. `candidates` in the report has each try; the first with `BossBattle` and a
catcher in both is fought. A checkpoint after the boss lands in state `M650Beach` with no `BossBattle` and no catcher.
Checkpoint headers (`[Slot]` Title and Detail, readable without decrypting) tell which order a save is at. Unknown: whether
`quicksave21` loads and whether its order holds the boss.

**Replay mode** (the default, `BOSSES_REPLAY=CODE`, default 287; `group_boss_replays` with `group_bosses`). Both copies load
`BOSSES_ROOM_SAVE` (default `autosave6`: after the story, inside the distribution centre west of Capital Knot City, beside
its terminal, so every boss is beaten and every row open), enter the private room, and send the replay code.

- Both copies go to the room the game's way (`BOSSES_ROOM_PATH=terminal`, the default; `mod` keeps the mod's `privateroom 1`
  request, which sets the PrivateRoom state but leaves Sam at the terminal with no replay started): settle and hold F at
  the terminal, the first page's last entry Private Room or Firing Range (`BOSSES_ROOM_ENTRY=up`: UP once, the list wraps;
  `down`: 9 DOWNs), ENTER, `BOSSES_ROOM_SUB` DOWNs (0) and ENTER, then the load. A picture `room-NN-...` and the `UI state:`
  line follow each step (`room_steps`).
- The room opens with a cutscene (`cutscene flags=PrivateRoom+Cutscene`, a Skip prompt bottom right). While the UI says
  cutscene (up to 17 tries, about 60 s) the smoke clicks the prompt (`point 0.855 0.845 MS LMB`, 1500 and 3000 ms in turn)
  and then waits for `UI state: gameplay` with PrivateRoom (`05-controllable`; `skips` lists the tries). The room counts as
  entered only then.
- In the controllable room (`busy flags=PrivateRoom+StayPrivateRoom`), the key `4` (Examine Figures) opens the figures; then
  `replaycode CODE+256` starts the replay (the plain code does nothing). So `BOSSES_ROOM_STEPS` defaults to `tap 4;wait
  3000` in every launch, and each code is sent as CODE+256 first and plain as the fallback. The replay's loading screen
  waits at 100 % on a Resume Game prompt. After a start the smoke waits for the load, clicks Resume Game (`point 0.51 0.866
  1500 LMB`) while the UI says loading and Skip on a cutscene, up to 40 tries, until play (`load_clicks`, `play_state`,
  `in_play`). Only then are the catchers read (retried while the reader says `active catcher has no entity`), then `codeN`
  and, 8 s later, `codeN-fight` are pictured.
- `BOSSES_REPLAY=CODE` runs both copies: `privateroom 1` on both, 25 s, the code on both back to back. A copy whose replay
  has not begun (fact 12 or its loading screen) within 20 s is sent CODE+256, then the plain code, alone (each send in
  `replay.sends`); the begun copy waits at its loading screen meanwhile. Play means out of the room. A copy dead (GameOver,
  PlayerDied, Annihilation) after the loads is `died_waiting`: ENTER on Return to Private Room, back to the controllable
  room, and it starts again once, the slower copy first (`retried`, `fight_kept` for a copy still in its fight).
  `send_to_play_s` has each copy's time from its last send to play; `replay_began_both` fails a copy that never began.
- Checks: catchers up in both, fact 12 set in both (`replay_fact_12_both`, in place of the campaign's fact-12-clear check),
  kind 111 or 112, `group_bosses.replays` true in both, then the shared owner and visitor and hits-once checks (one owner
  and one joined visitor of the same fight and kind (110-112) in `mod_status`; the first boss part's life equal in both
  games; the owner's hit (10) and the visitor's (15) reach both once; the owner applied damage and the visitor took states).
  Cliff and Higgs (`BOSSES_REPLAY=292`-`294`, `290`): the visitor's copy is frozen and keeps the owner's life
  (`group_boss_mirror`), so a life write there is not damage. The visitor's hit is `bossstrike 500` (the game's hit path on
  the copy): `visitor_hit_caught` (the copy's applier caught it), `visitor_hit_applied_once` (the owner applied it once) and a
  drop of the pinned attack's raw damage times `damageScale(2)` in both games. `BOSSES_GODMODE=1` (`lab_godmode`, the
  default for these replays; Higgs's fire otherwise ends both games before the hits) and `0` to leave it off.
- `BOSSES_STRIKE=1` (a catcher, the whale or the titan): the visitor's hit is `bossstrike 500` (the hematic finishing attack through
  the game's hit path, on the visitor's asleep copy) instead of the life writer; both games must then agree on one lower life
  and keep it (`visitor_strike_delivered`, `hit_once_sN`). For the titan, each game must log a delivered hit with
  a porter and model part (`titan_attacker_sN`). The owner must apply the visitor’s hit once (`titan_owner_hit_once`).
  With `BOSSES_REPLAY=289 BOSSES_WATCH_S=90`, compare `BOSSMIRROR titan tar` lines during the watch. Match each
  captured hunter request number to one replay on the visitor. Check the actual crowd and pool in both processes.
  A watch with no hunter request leaves the spawn path unverified.
- `BOSSES_DEFEAT=1` (Cliff or Higgs) adds the stage `defeat` after `hits`: each round the owner's life goes to the floor with
  the dev aid `storybosshit 200` (0.05 %), the visitor's copy follows, and the visitor's `bossstrike 500` is the blow, relayed
  and applied in the owner's game through its hit path (Higgs: a round per phase; at most `BOSSES_DEFEAT_ROUNDS`, 8). Then
  up to `BOSSES_DEFEAT_WAIT` s (90) of reads once a second, latching the first time each game shows each sign
  (`defeat.seen`). Checks: `defeat_last_blow_relayed`, `defeat_owner_boss` (Cliff's state 2, Higgs's phase 3 or
  AfterBeatBoss in the owner's game), `defeat_counted_owner` and `defeat_counted_visitor` (AfterBeatBoss in each game),
  `defeat_visitor_copy_real` (the visitor's mod began its copy's real defeat), `defeat_visitor_copy_ran` (the game's own
  death ran on the copy, as the mod read it), `defeat_no_game_over`.
  Both copies in `BossBattle` with an active catcher and fact 12 clear is the campaign form of the check (`REPLAY boss
  replay runs 0, BossBattle 1`, the mod's `replay 0` watcher).
- `BOSSES_APPLIER=1` on a Cliff (`BOSSES_REPLAY=292`-`294`) or Higgs (`290`) replay (`BOSSES_REPLAY=292 BOSSES_APPLIER=1
  dskit smoke bosses TAG`, and `BOSSES_APPLIER=control` for the baseline) replaces the `hits` stage with the A4 native
  applier damage acceptance. On the exact owner with its one visitor (2 players) it sends one `bossstrike 500`, whose
  pinned attack (0x47 Cliff, 0x104 Higgs) makes the native applier take 505 or 1190 life whatever the DamageInfo amount
  (game_offsets.md). It reads the entry at the pinned detour with `bossapplier` (attack, raw life damage, output, armed
  target) and the owner's life drop, and requires the drop to be `raw*damageScale(2)` (Cliff 336.67, Higgs 793.33) and not
  the solo/disabled raw drop; a different attack or raw damage is a structural failure first. `BOSSES_APPLIER=control`
  writes `group_boss_scale=false` and expects the raw drop (the same delta a solo fight gives). The stage never sets a
  health value and never names an attack the mod did not pin.
- A UI read that is not taken reads as loading (`group_live.NOT_TICKING`): a long load can leave the mod not ticking, and a
  `puppet.ui` request then stays pending. Pads and code sends that are not taken are recorded, not fatal, and the load
  waits through up to 18 such reads (about 3 min; `not_ticking_reads` per copy). The warm `alive` checks are Windows' answer
  for the recorded process (`Runtime.process_alive`: `ds.py alive` asked up to three times, then `tasklist` by pid), beside
  the crash-record check; never a mod command.
- Discovery of the room's controls: `BOSSES_ROOM_DISCOVER=1` adds pictures in the room at each of
  `BOSSES_ROOM_DISCOVER_STEPS` (`|` between steps, `;` between pad lines) in the first launch. The default turns right four
  times, walks forward twice, then holds F, holds E and clicks the middle of the screen, a picture after each; it stops at the
  first step after which the UI shows a menu and pictures `BOSSES_ROOM_MENU` as `room-N-menu-J`; `menu_at` names the step.
  The figurines are on the shelf behind the bed, to Sam's right.

**Map mode** (`BOSSES_MAP=1`; s0 alone, one launch per code of `BOSSES_MAP_CODES`, commas and ranges, default 36-45, at
most 16 codes, 31..63). It finds which Boss Battle menu code is which boss. Per code: `replaylog 1`, `replay 0`,
`bosslife 1`, `privateroom 1`, 25 s, `replaycode CODE`, and `CODE+256` (the game's flag call first) when fact 12 does not
come in 60 s. `map` in the report has per code the code that started it, the REPLAY and BOSSLIFE lines, the catcher types
read from memory, the kind name and a picture (`codeN`); `codes` is the summary.

| Code | Boss |
|---|---|
| 31 (287) | octopus |
| 32 (288) | quad |
| 33 (289) | titan (a golden BT with no catcher) |
| 34 (290) | Higgs (Game Over in about 10 s) |
| 35 (291) | whale |
| 36-38 (292-294) | Cliff |

Codes 31 to 35 are mapped; the 256 form is the one that starts the replay. The titan (289), Higgs (290) and Cliff
(292-294) are read through `group_features_read.py boss`: the titan as a catcher through its damage component, Higgs as
`higgs`, Cliff as `cliff` (life on their actors). The hits are the mod's `storybosshit 100+N` (the story-boss writer).
Code 290 also sets `group_boss_higgs`, codes 292-294 `group_boss_cliff` (`BOSSES_HIGGS=1` and `BOSSES_CLIFF=1` force them
for another code). This needs a mod with `storybosshit`.

**Probe options** (map mode; read-only). `BOSSES_PROBE=1` runs `bossprobe_read.py` per code: `actors` (every live actor of
the actor manager: unit vtable and class, id, LOD, entity class, place and distance to the porter, the destructibility
candidate `full`, `damage`, `bonus` and `percent`, component classes) at 3 s and 10 s after play; a memory `scan` for
classed entities within `BOSSES_PROBE_SCAN` m (150; 0 off; at most 60 s) begun beside the second; `after_pad_hit` after the
pad lines of `BOSSES_PROBE_HIT` (default two punches and an aimed shot attempt; empty: none); `t30` 30 s after play;
`after_hit` after `catcher 110` on a catcher boss. Every probe has Sam's blood (`porter_blood`), every active catcher record
(`catcher_records`, with the record percent) and, for each near body, `boss_health`: the titan's damage component and
state block (life `+0x50`, full `+0x54`, 18 parts), Higgs's actor (phase `+0x154`, life `+0x158`, phase full lives
`+0x160..`, the game's ratio), Cliff's actor (life `+0x160`, MaxLife `*(+0xb8)+0x20`) and each damage component's first
0x200 bytes in hex. `probe_summary` per code has the states, the units of unknown kind (`vtable:class:live/count`), the top
three `boss_candidates`, `bosses` and `blood`; the scan's `outside_actor_manager` lists bodies no actor holds. Example:
`BOSSES_MAP=1 BOSSES_PROBE=1 BOSSES_MAP_CODES=33,34 dskit smoke bosses TAG`.

The further `bosses` options (`BOSSES_SPAWNFAR*`, `BOSSES_ARENAKEEP*`, `BOSSES_WARRIORS`, `BOSSES_HIGGS=world`,
`BOSSES_MISSIONSTART`, `BOSSES_MISSIONCHECK`) are described in [BTs, carts and the wheel](bts-carts.md).

## Finding the shared locker in the terminal

The terminal's first page lists Take on Orders, Make Delivery, Claim Materials, Recycle, Private Locker, Garage, Fabricate
Equipment and Private Room or Firing Range. The shared locker exists only when the player is signed in to a server.
`LOCKER_DISCOVER=1 dskit smoke lockers TAG` runs the lockers setup (server, both copies signed in, the stand-in's deposit,
the host at the terminal with a crate on their back, the terminal opened by `TerminalOperation`), then takes screenshots
instead of the put and the take, in the evidence folder as `PREFIXTAGb-disc-...png`:

- `top-00-first`: the first page as opened.
- per entry of `LOCKER_DISCOVER_ENTRIES` (default `private:4,delivery:1`, `NAME:DOWNS` from the top): `NN-top` (UP x12),
  `NN-pick` (DOWN n), `NN-enter` (ENTER), `NN-down1..8` (`LOCKER_DISCOVER_DOWNS`), `NN-tabE`, `NN-tabQ`, `NN-tabRB`,
  `NN-tabLB` (`LOCKER_DISCOVER_TABS`, `;`-separated pad lines), `NN-back` (ESC up to 3 times until the first page's `page=`
  token is back; the terminal is reopened if it closed).

The report's `discovery` lists every shot with the pad lines since the previous one and the mod's `UI state:` line read
after them; `discovery_reader_s0` says whether the host has handed online missions. `LOCKER_DISCOVER_SLOTS=0,1` repeats
the sequence at the visitor's terminal (`disc-s1-...`; the stand-in's case is handed to them). `LOCKER_DISCOVER=1 dskit
smoke lockers --dry` prints the sequence. Write `LOCKER_PUT_PAD`, `LOCKER_TAKE_PAD` and `LOCKER_VIEW_PAD` (semicolon-separated
pad scripts) from the shots.

Unknown: the shared-locker menu navigation on the default pad scripts, the seeded lost cargo's world spawning and pickup (only
handed missions and a simulated delivery are asserted), BT capture and rescue timing, native gesture message availability
and the native readers' layouts on other builds. Zipline riding is a separate live check; the zipline smoke proves its
network and cleanup. Game-free coverage proves none of these: `tests/test_feature_smokes.py`, `tests/test_kit.py`.

## vehfollow

`vehfollow` is the live acceptance harness for native remote vehicle followers (F1). Both copies run `vehicle_drive`,
`vehicle_drive_apply`, `others_vehicles` and `parked_vehicles`; the host also runs `debug_menu`. The host spawns a
debug-menu truck (or `VEHFOLLOW_KIND=bike`) as `vehdrive` does, mounts it with pad.script only, and the visitor never
drives. The visitor should make the real follower vehicle `ydrive-<player>`, attach the game's NPC drive controller and
report `VEHICLE-DRIVE heard`, `attached` and `velocity sets`; the host reports `said`.

`VEHFOLLOW_SCENARIO` selects the run mode (default `straight`, preserving the baseline drive-and-stop test):

- `straight`: drives straight (`key W` for `VEHFOLLOW_DRIVE_MS`), brakes (`key S` for `VEHFOLLOW_BRAKE_MS`), and waits
  until the host stays stationary for `VEHFOLLOW_HOLD_S` (5 s, up to `VEHFOLLOW_STOP_WAIT_S` 20 s).
- `turn`: drives lead-in `W` (`VEHFOLLOW_LEAD_MS`), steering leg(s) `W+A` / `W+D` (`VEHFOLLOW_TURN_DIR` `left`,
  `right`, or `both`, `VEHFOLLOW_TURN_MS`), exit `W` (`VEHFOLLOW_EXIT_MS`), then brakes and holds for the same measured
  stationary host window. Judges host and follower steering inputs (`[entity+0x528]+0x0c`), same-sign steering
  alignment, unwrapped yaw turn span and direction agreement, and whole-run/pre-hold/end yaw error under
  `VEHFOLLOW_MAX_YAW_ERROR_DEG` (25 deg).
- `handover`: runs the straight drive-and-stop sequence, then starts a transition capture with
  `vehfollow_read.py --all-online`, dismounts the host (`key F 300` until `RIDE local kind=0`), waits up to
  `VEHFOLLOW_HANDOVER_WAIT_S` (45 s) for `VEHICLE-DRIVE` detach, server parked registration (`PARKED left vehicle ...
  is <id>`, `/coop/vehicles` entry owned by `pid=201` with matching kind, `events.log` `left by`) and visitor parked
  copy promotion, and holds `VEHFOLLOW_HANDOVER_HOLD_S` (4 s) for a measured stationary post-handover window
  (`VEHFOLLOW_HANDOVER_TAIL_S` 2.5 s). Judges host dismount, follower detach without reappearance, no duplicate live
  copy beside `ydrive-<player>`, exact local GameActor identity (`GameActor::Id +0x8 == Entity::ActorId +0x314`,
  both valid 21-bit non-sentinel ids, `VehicleEntity::Actor +0x8a8` backreference match, stable across the tail),
  unoccupied parked seat (`has_driver == 0`, `driver_id == 0x1fffff`, `used == false`), parked pose/yaw match
  (`VEHFOLLOW_HANDOVER_POS_M` 5 m, `VEHFOLLOW_HANDOVER_YAW_DEG` 25 deg), and no duplicate copy in the host's world.
- `turn_handover`: runs the `turn` drive followed by the `handover` transition in one run.

`vehfollow_read.py HOST_PID HOST_ENTITY VISITOR_PID --follower ydrive-N --seconds S [--stop-on-stdin] [--all-online] [--host-online]`
reads the host vehicle's pose, yaw, steering input (`[+0x528]+0x0c`), driver state (`+0x63c`, `+0x4cc`, `+0x8b0`) and
local actor identity (`+0x314`, `+0x8a8`, `actor+0x8`) alongside the visitor's follower (and, with `--all-online`, every
live online vehicle in the visitor's world). It reports both paths and speeds, whole-run and pre-hold mean/max/end
position error, steering/yaw metrics, and the observed post-brake stationary host and follower tail movement.
`follower_followed` needs both whole-run and pre-hold mean error under `VEHFOLLOW_MAX_ERROR_M` (10 m);
`stop_window_observed` and `host_stopped` require a continuous post-brake tail of `VEHFOLLOW_TAIL_S` (3 s) with host
movement under `VEHFOLLOW_HOST_STOP_M` (1 m); `follower_stopped` requires `host_stopped` and follower tail movement
under `VEHFOLLOW_STOP_M` (3 m). In `straight`, the GameActor id (`0x1fffff` is the game's "no actor", the F3
display-vehicle blocker) is reported in `f3_actor` as evidence only: this harness does not use the follower for native
boarding. Passing needs the straight checks, any selected opt-in scenario checks, and the standard ending (save
comparison, both slots verified, ep1 restored).
Switches: `VEHFOLLOW_SCENARIO` (`straight`, `turn`, `handover`, `turn_handover`), `VEHFOLLOW_KIND` (truck, bike),
`VEHFOLLOW_TURN_DIR` (`left`, `right`, `both`), `_AT`, `_VISITOR_AT` (X,Y,Z), `_DRIVE_MS`, `_BRAKE_MS`, `_LEAD_MS`,
`_TURN_MS`, `_EXIT_MS`, `_MIN_M`, `_MAX_ERROR_M`, `_STOP_M`, `_HOST_STOP_M`, `_TAIL_S`, `_HOLD_S`, `_STOP_WAIT_S`,
`_ATTACH_S`, `_INTERVAL`, `_SETTLE`, `_MIN_TURN_DEG`, `_MAX_YAW_ERROR_DEG`, `_MIN_STEER`, `_HANDOVER_WAIT_S`,
`_HANDOVER_HOLD_S`, `_HANDOVER_TAIL_S`, `_HANDOVER_POS_M`, `_HANDOVER_YAW_DEG`.
Test: `tests/test_vehfollow_smoke.py`.

## orderhide

`orderhide` is the acceptance harness for shared cuff order visibility (`order_hide`, `order_hide_apply`,
[order-hide.md](../../../docs/reference/features/order-hide.md)). It is a cold two-copy run: both games on one
loopback `openstrand-server` (friends rules, `cargo` on), `order_hide` and `order_hide_apply` on, both on `ep3-28h`.
The one order it uses is native `0x372d7`, a standard delivery: `mod/orders_test.cpp` records it as a standard delivery
under way (its synthetic record uses display 414, detail 2) and `jobs_smoke.py` records it as available on `ep3-28h`.
The smoke reads the order's live display number and category from both order tables before it accepts them: the
category must be a standard order (2 delivery or 3 collection) and the display number must be readable, and the number
is recorded as the observed key rather than assumed (a mismatch is a skip, never a write). It then starts it in each
copy with the lab entry point `puppet.cargo order 226007` and waits for state Progress.

The cuff's own hide/show input binding is not established, so the smoke does not pretend to press it. It uses the
validated lab verb `puppet.cargo orderhide 226007 1|0`, which calls the same native `SetShown` setter (`0x143344CE0`)
the cuff's toggle ends in. The leader hides the order; the smoke waits for the leader's `ORDERHIDE order N hidden here:
said to the group`, the visitor's `ORDERHIDE hid order N`, and then reads the hidden bit (`DSMissionInfo +0x30` bit 19)
back in both processes with `orderhide_read.py PID --mission 372D7` (read-only). It then shows it again and reads the
bit back as 0. The server side is checked from each game's own `GET /coop/events`: the visitor is handed the leader's
event (kind `orderhide`, key, value, party, age under 5 s, name) and the leader is not handed its own. Direct posts
check a bad key/value (400) and the flood window (429 `orderflag-flood`). The cargo-off 403, the 64-entry per-player
limit and the one-hour expiry are not waited out live: `world/story_events_test.cpp` `claimLimits()` and `hides()` cover
them (the latter keeps 3500 s and drops 3700 s), and the smoke records the expiry constant and the observed event age.

When the order is absent or not Available/Progress, the observed display/category key differs, the setter does not
verify (`ORDERHIDE unavailable`), or the lab verb refuses, the smoke makes no further write: it records a read-only
capture (`orderhide_read.py` in both processes, the readiness and `ORDERHIDE` lines, the server's event view) and ends
with `outcome: skipped` and the exact blocker. A skip never sets `live_verified`. The ending is the standard one.

Switches: `ORDERHIDE_ORDER` (only `order-372d7`), `ORDERHIDE_SAVE`, `_READ_WAIT_S`, `_START_WAIT_S`,
`_RECEIVE_WAIT_S`, `_SERVER_WAIT_S`, `_CENSUS_WAIT_S`.
Test: `tests/test_orderhide_smoke.py`.

## ordertimers

`ordertimers` is the acceptance harness for order timers (`story_timers`, [order-timers.md](../../../docs/reference/features/order-timers.md)).
It is a cold two-copy run: both games on one loopback `openstrand-server` (friends rules, `cargo` on), both with
`group_orders`, `share_story_cases` (the case ledger) and `story_timers`, and both entering the same timed order. The
only order it starts is native mission `0x10e` (270), display no. 38, `[URGENT] Emergency Provisions Delivery: South Knot City`,
a 20-minute main story order. The smoke checks the native ID and display number before it accepts the order. A story order is shared through the case
ledger, not the group-order party (that party is only for standard orders), so both copies start it themselves. The
default start is the lab entry point `puppet.cargo order 270`; `ORDERTIMERS_START=native` opts into the game's terminal
UI (below).

The default baseline `ep3-28h` offers the order as Available. `ORDERTIMERS_SAVE` selects another
(`NAME` or `NAME --only SAVE`). Before requesting the order, the smoke reads both order tables, timer managers,
unit (case) rows and order cargo with `ordertimers_read.py PID --mission 10E`. If the order is unavailable,
the timer never appears, or its countdown stays StandBy, paused or ended, the smoke records a bounded census (both timer managers, both
`TIMERS` lines, the order rows, the unit/cargo rows, the order's goal point, the other player's `caseready`
announcements and the server's event view and rules) and ends with `outcome: skipped` and the exact blocker. A skip never
sets `live_verified`.

**Why the countdown needs the native stage.** The game creates the order's mission event timer when the order starts, but
the countdown starts only when the order's mission graph runs its `StartMissionEventTimer` command (0x33c9780), which
calls the timer's `Start` virtual (vtable +0x8, 0x3350e80). The lab entry point `puppet.cargo order` uses the game's
start request (0x33b80a0), which queues the order and runs no graph, so the timer is left StandBy and the order never
gets the countdown. The smoke does not force a start or a `SetCurTime` of its own: it names the missing stage and skips.

**Opt-in native UI start (`ORDERTIMERS_START=native`).** The default stays the lab request. The opt-in path uses the
game's own terminal UI at the order's confirmed sender, Lake Knot City, on the confirmed checkpoint `ep3-28h` (the
read-only ordertimers census of 2026-12-11 read display no. 38's table state as Available there). The order table's
Available state is not takeability: only the terminal's own order list decides what it offers. A live walk of
2026-12-12 found the Distribution Center south of Lake Knot City, the first fixture, holding only display nos. 36 and
37, so the fixture moved to Lake Knot City itself. Both copies run the guarded sequence
`Take on Orders` -> `Orders for Sam` -> the exact `[Order No. 38] Emergency Provisions Delivery: South Knot City` row ->
summary -> Select -> `Accept Order(s)` -> Delivery Preparation -> `Head out?`. Every ENTER is taken only after the UI
line names the exact row or the exact order; other rows are scanned past and never selected.

The terminal position is static. `data/story/places.txt` has `lake-knot 200 2587.29 2013.84 208.63`, which is delivery
point 225's WorldTransform in `ds/location/area02/225` (locator `dp_db_city_2e`; position 2587.294,2013.842,208.632,
Orientation.Col0 (0,-1,0) = 270 degrees). The three delivery-base stances proven live in the kit (Capital Knot City,
Port Knot City and the DC) stand 1.5-2.55 m from their point, within 35 degrees of its +Col0 axis and facing it, so
+Col0 is the approach side. The walk starts 2.2 m and 1.4 m along Lake Knot City's +Col0, with and without a nudge, then tries a bounded ring
of seven directions at each radius. Every stance it visits, its nudge and the UI line are recorded, so one live run
names the stance that opened the terminal.

The scan is monotonic and bounded. A list row is remembered by its focus element and shown text; a repeated read of
the last row is a stall (a dialog closing back or a key not yet applied), and a repeat of an earlier row is the
list's positive wrap. DOWN wraps at the native list's last row, so a short list would otherwise cycle forever; the
walk never scans the same row twice. At a wrap it pages the Mission page's tabs with the shoulder buttons (`RB` next,
then `LB`) and scans the next list, up to the page's four tab slots. When neither key moves the page, or every list
has wrapped, the run stops with `order_not_in_list` and the rows and tab keys it saw, not a scroll timeout. A tab key
that leaves the Mission page stops with `order_list_tab_lost`.

A native Mission row is `itm_mission_menu_list_item#N`; its decorative panels and cursor variants precede its text
panel, so the screen reader's per-line budget covers the whole row. If a build still shows `text=""`, such a row is
opened, not selected: its own Select dialog must name the exact order number and title before Select is pressed, and a
dialog naming another order (or nothing) is cancelled with ESC and the next row is opened. The open-once guard is per
list tab. A missing terminal, menu, row in any tab, summary (its `Delivery Volume` label), Select or Head out stops
with a `skipped` outcome and the exact UI state, and the reader checks that native mission `0x10e` reached Progress
while no other order newly did. The fixture still writes no timer: if the countdown has not started after Head out,
the read-only census and the missing-stage skip are recorded. It refuses a different `ORDERTIMERS_SAVE`, because the
sender and checkpoint are only confirmed for `ep3-28h`.

**Story sharing prerequisites.** The order is shared through `share_story_cases`, not a group-order party: each game needs
at least two case rows of the order, one goal point, and a fresh `caseready` announcement from another player. The
read-only census records all three (and the server's `story_cases` rule), so a missing prerequisite is named instead of
being filled in by the harness.

Stages: **readiness** (`TIMERS on` or the exact `TIMERS unavailable`/`TIMERS idle` refusal, a `TIMERS census` line,
a readable timer manager); **start** (the leader first, a natural stagger of `ORDERTIMERS_STAGGER_S` 3 s, then the
follower); **stage** (both timer rows must be Running; a StandBy timer is the missing native start above and skips with its
census); **admit** (each game's own `GET /coop/events` must contain the other's timer with its party and an age under
2 s; a missing `caseready` roster is named in the skip); **follow** (`ORDERTIMERS_OBSERVE_S` 12 s of paired samples: both
timers Running, elapsed within `ORDERTIMERS_TOLERANCE_S` 1 s, neither at its limit, both orders still Progress). When the first pair is more than the
feature's 0.5 s threshold apart, the follower must log `TIMERS set ... (SetCurTime called)`; when the game made both
timers start in step, no write is needed and that is recorded as a skip of that evidence. The smoke never writes a timer:
the only write is the mod's own `SetCurTime`, gated by `TIMERS on`. The ending is the standard one (stop, configs
restored, crash records, real-save comparison, both slots verified, ep1 restored, server trace deleted).

Switches: `ORDERTIMERS_ORDER` (only `order-38`), `ORDERTIMERS_START` (`lab`, the default, or `native`), `ORDERTIMERS_SAVE`,
`_STAGGER_S`, `_OBSERVE_S`, `_TOLERANCE_S`, `_STEP_S`, `_START_WAIT_S`, `_TIMER_WAIT_S`, `_ADMIT_WAIT_S`, `_SET_WAIT_S`,
`_READ_WAIT_S`, `_CENSUS_WAIT_S`. `ORDERTIMERS_START=native` requires `ORDERTIMERS_SAVE=ep3-28h`.
Test: `tests/test_ordertimers_smoke.py`.


## looks

`looks` is the two-copy E1 acceptance harness for other players' cap and glasses colours (`others_looks`,
[others.md](../../../docs/reference/features/others.md), `mod/looks.h`). It runs two copies on one loopback
`openstrand-server` (friends rules) with `others_gear` and `others_looks` on (`others_gearlooks` stays off so the
smoke isolates the native `0x284aa30` cap setter and `0x284abf0` glasses setter).

**Reproducible two-colour scenario.** Both copies must load checkpoints at the same facility (within relay near range)
where copy 0 equips colour A and copy 1 equips colour B (`A != B`) on the same colourable head item (`cap00` with cap
byte `1..14`, and/or `glasses_a` or `glasses_b` with lens and frame bytes in `0..22`, never `0xff`, `0` for cap, or the
special mesh-swap bytes `0x17`/`0x18`). Non-colourable head items (`cap01`, `cap02`, `glasses_c`, `glasses_d`) are not
coloured by `0x284CEB0`. To capture a validated two-save pair from an existing baseline (such as `ep3-28h` or `full`),
enter the Private Room wardrobe on a test copy, equip `cap00` (and/or `glasses_a`/`glasses_b`) in colour A, exit the
room, save, and run `dskit savebase.py capture s0 looks-e1`; repeat with colour B and capture `looks-e1-s1`. Then run:

```sh
LOOKS_SAVE="looks-e1 --per-slot" dskit smoke looks TAG
# or with two explicit baselines/checkpoints:
LOOKS_SAVE_S0="looks-a --only manualsave0" LOOKS_SAVE_S1="looks-b --only manualsave0" dskit smoke looks TAG
```

**Read-only premise and zero-mutation skip.** The default baseline is `ep3-28h`. No validated local two-colour baseline
pair is assumed to be present, so before judging the receiver the smoke runs a read-only census with
`looks_read.py PID snapshot` on both copies and never writes memory (never calls `looks_read.py set` or
`WriteProcessMemory`). If `LOOKS unavailable` is logged, if either porter lacks a visible colourable head item or valid
colour byte, if an explicit `LOOKS_EXPECT_*` colour does not match, or if both copies wear the same colour, the smoke
records the full read-only census (porters, `HLP_Head` children, tags/roles, partner body if present, `LOOKS` lines)
and ends with `outcome: skipped`, `live_verified: false` and the exact blocker.

**Opt-in lab sender prep (`LOOKS_PREP=1`) is the cheapest same-baseline route.** When no save pair carries two
distinct equipped accessory colours, `LOOKS_PREP=1` writes two distinct valid colours into the running senders with
the existing lab reader `looks_read.py PID set` (one `cap=N` or `lens0`/`frame0`/`lens1`/`frame1` `=N` per copy),
then re-reads and judges the receiver as below. It writes only on a copy that already carries the colourable head
item; a missing or uncolourable item is still reported with the exact blocker, because the prep cannot equip one. The
game is not told, so the sender's own head item does not render from these bytes; only the partner copy matters here.
Values come from `LOOKS_PREP_CAP=A,B`, `LOOKS_PREP_GLASSES_A=L0:F0,L1:F1`, `LOOKS_PREP_GLASSES_B=...` (defaults
`3,7`, `1:2,4:5`, `6:7,2:3`; `LOOKS_EXPECT_*` are reused when given). Without `LOOKS_PREP=1` the smoke stays
zero-mutation, as above.

**Receiver checks.** When both copies hold two distinct equipped colours (`A != B`): both copies must log
`LOOKS sending ...` (without `outfit cannot be read`); read-only `puppet.cargo gear 9` discovers each partner body
address (`GEARBODY player ID body DEC`); each receiver must log `LOOKS player ID cap colour N set` and/or
`LOOKS player ID glasses A|B lens L frame F set`; `looks_read.py PID snapshot BODY_HEX` must find the `HLP_Head` copy
with its colourable role and non-empty live `ArtPartsShaderVariableComponent` entries (ignoring camera dither
`0x42a726aa`) or applied `ArtPartsVariation` components; the two receivers' appearance signatures (colour A on s1's
copy of s0 vs colour B on s0's copy of s1) must differ, match each sender's porter on shared keys, not match the
receiver's own local porter when the two porters differ (catching a `0x284CEB0` overwrite), and hold unchanged over
`LOOKS_HOLD_S` (default 15 s). Standard ending; no pictures taken or judged.

Switches: `LOOKS_SAVE` (`NAME`, `NAME --only SAVE`, or trailing `--per-slot`), `LOOKS_SAVE_S0`, `LOOKS_SAVE_S1`,
`LOOKS_ACCESSORY` (`any`, `cap`, `glasses_a`, `glasses_b`, `both`), `LOOKS_EXPECT_CAP` (`A,B`),
`LOOKS_EXPECT_GLASSES_A` / `LOOKS_EXPECT_GLASSES_B` (`L0:F0,L1:F1`), `LOOKS_PREP` (`0` default, `1` lab sender set),
`LOOKS_PREP_CAP` (`A,B`), `LOOKS_PREP_GLASSES_A` / `LOOKS_PREP_GLASSES_B` (`L0:F0,L1:F1`), `LOOKS_WAIT_S`,
`LOOKS_HOLD_S`, `LOOKS_STEP_S`.
Tests: `tests/test_looks_read.py`, `tests/test_looks_smoke.py`.


## gearlooks

`gearlooks` is the two-copy E7 acceptance harness for native gear appearance (`others_gearlooks`,
`others_gearlooks_apply`; `mod/gearlook.*`,
[others.md](../../../docs/reference/features/others.md#gear-looks-and-the-bb-pod-light)). It runs two group-play copies
on one loopback `openstrand-server` (friends rules) with `others_gear` and `others_gearlooks` on (`others_looks` stays
off to isolate `mod/gearlook.*` from E1).

**Apply defaults preserved (passive mode).** By default (`GEARLOOKS_APPLY=0`), both copies run with
`others_gearlooks_apply=False`, matching the mod default in `mod/config.cpp`. The smoke discovers both partner bodies
with read-only `puppet.cargo gear 9`, reads `looks_read.py PID gearlooks BODY_HEX` on both copies and
`looks_read.py PID bbwatch` on `s0`, and performs a bounded passive inventory/reference comparison: worn pieces matched
by `(helper, ordinal)`, applied `ArtPartsVariation` GUID ids, receiver `resourcesOf({copy, source, porter})`
resolvability, non-dither/non-suit live shader variables, BB stress/tier, the game's `visual` table vs local pod
ArtParts vs partner `body_pod` `LightColor`/`LightIntensity` (`0x4358c509`/`0x381eb25b`) and static
`BottomLightColor`/`BottomLightIntensity` (`0x0978e0a1`/`0x2b11751d`), and apply-off controls (`would apply;
others_gearlooks_apply is off` with zero native writes).

**Control staging and inconclusive controls.** The first snapshots after both copies finish loading are transient, so
the smoke waits for a stable identified partner body (the expected address, readable, with helper-named gear children)
and a semantically stable native appearance before the passive baseline and before each distinct control snapshot. Log
reads are cumulative, so send and would-apply receipts are matched to the settled sender's exact piece, variation and
variable counts; a row from an earlier load is not treated as this baseline's receipt. Zero native writes and any
change between two settled views remain failures. A body or appearance that never settles is reported `inconclusive`
(the game changing on its own while apply is off): the run is neither passed nor called a mod failure, and is never
reused as a green run. The BB reference is tied to the exact pod guard (`isPodEntity`'s component count/vtable test plus
`readBb`'s parameter/inventory vtable and owner checks) and reports `pod_guard`, `pod_component_count`,
`inventory_verified` and the porter's verified loaded `gear_pod`; the inventory pointer at `+0x4d48` is unverified
(`mod/game_offsets.md`).

**Guarded opt-in receiver verification (`GEARLOOKS_APPLY=1`).** Setting `GEARLOOKS_APPLY=1` (or `receiver`) enables
`others_gearlooks_apply=True` on `s1` only while keeping `s0` apply-off as a live control on the same wire (`both`
enables both slots). After confirming `GEARLOOK native calls checked` (skipping cleanly on `GEARLOOK unavailable`), the
smoke verifies:

- **ArtParts variations and shader variables:** when `s0` and `s1` load distinct gear checkpoints (backpack paint, rain
  cover level, or shield variation via `GEARLOOKS_SAVE="NAME --per-slot"` or `GEARLOOKS_SAVE_S0` / `GEARLOOKS_SAVE_S1`),
  verifies that resolvable variations and non-dither shader vars match the sender on `s1`'s copy and differ from `s1`'s
  local porter, and that unresolved variations outside `resourcesOf` are logged without stripping existing variations.
  Identical baselines skip with the exact missing two-checkpoint blocker.
- **Internal BB inside light:** verifies `s1`'s `body_pod` copy holds `LightColor` (`0x4358c509`, part `511`, 3 floats)
  and `LightIntensity` (`0x381eb25b`, part `511`, 1 float) matching the sender's half-float tier values while
  `BottomLightColor`/`BottomLightIntensity` stay strictly untouched, and holds over `GEARLOOKS_HOLD_S` (default 10 s).
- **Physical BB stress change (no stress setter invented):** never mutates memory or invents a stress setter. Verifies
  a stress transition only via an explicit validated `GEARLOOKS_STRESS_PAD` (`pad.script` lines for a physical fall, BT
  encounter, or sustained timefall observed by `bbwatch` moving `visual` `LightColor`/`LightIntensity` without moving
  `BottomLight*`) or two known baselines at distinct physical BB stress tiers (`<35%` calm vs `>=35%` uneasy / `>=70%`
  stressed). When neither is present, reports the exact missing input and known baseline and skips the stress-change
  check without claiming `live_verified`.

**Live route and what a real change needs.** The current baselines (`ep3-28h` and the story saves) hold identical
worn-gear ArtParts variations, so an ArtParts apply change cannot be proven with a single shared baseline. Use two
checkpoints from the same facility: the first candidate pair is `story-24-order15-taken` and
`story-25-order15-done` (both at Capital Knot City; order 15's equipment trial may leave the BB at a different stress
tier). Pass `GEARLOOKS_SAVE_S0="story-24-order15-taken" GEARLOOKS_SAVE_S1="story-25-order15-done"` together with
`GEARLOOKS_APPLY=1 GEARLOOKS_REQUIRE_ART=1 GEARLOOKS_REQUIRE_STRESS_CHANGE=1`; the run then proves the ArtParts and
pod-light changes or fails/skips naming the exact missing pair. If the pair is identical, capture two same-facility
checkpoints whose Private Room backpack customization differs (paint, rain cover level or shield variation) and pass
them the same way; there is no lab writer for a worn-gear ArtParts variation, so the save pair is the cheapest route.

Switches: `GEARLOOKS_SAVE` (`NAME`, `NAME --only SAVE`, or trailing `--per-slot`), `GEARLOOKS_SAVE_S0`,
`GEARLOOKS_SAVE_S1`, `GEARLOOKS_APPLY` (`0`/`off`/`passive` default, `1`/`receiver`, `both`), `GEARLOOKS_STRESS_PAD`,
`GEARLOOKS_REQUIRE_ART`, `GEARLOOKS_REQUIRE_STRESS_CHANGE`, `GEARLOOKS_BBWATCH_S`, `GEARLOOKS_WAIT_S`,
`GEARLOOKS_HOLD_S`, `GEARLOOKS_STEP_S`.
Tests: `tests/test_looks_read.py`, `tests/test_gearlooks_smoke.py`.


## deliver

`deliver` is the minimal live acceptance harness for C1, the terminal's delivery chain run with no terminal
(`deliver ID`, [group-cargo.md](../../../docs/reference/features/group-cargo.md#delivering-an-order-with-no-terminal)).
It is a cold run (it completes the order): both copies start from `story-20-order14-split` (copy 1 from its `-s1`
save) and one loopback server is seeded with the `story-22-order14-friends-done` `server-world.json`, where the host's
units 0+3 are on its porter and units 1+2 were delivered by the other accounts. Both copies run `case_ledger`,
`group_orders` and `share_story_cases`; the server runs `--policy-set cargo=on`.

The target copy reads order 14's **story-order key** with `missions.py`: the category-detail 0/1 row (mission 120,
`0x78`). The mission system also holds native mission instances that carry the same display number with another
category detail (a live dump: `0x3d30d9` and `0x3eb779`, detail 9); they are not ledger order keys and have no goal.
The game names an order's goal point only once the area has streamed in, and the ledger makes arrived copies only
within 60 m of the order's destination, so the harness first travels to the order's established destination stance
(`port-kc` in the kit's `story-stances.json`, written by `storyplay.py stance`) with the same repeated
`puppet.ride place` that `storyplay.py travel` uses. It then reads `puppet.cargo goal <mission>` as the safety check
(the game must name a loaded goal point), places Sam at it, and waits until the ledger has made the arrived copies:
four pieces and all four unit rows open. Then it writes `puppet.cargo deliver <mission>`. Passing needs `DELIVERY
done` after `DELIVERY done: ... counts 0 0 0 0 0 0 (saves open)`, order 14 completed, no cargo record of it left, the
six save-gate list counts at mission system `+0x814f0..+0x81540` all 0 (read-only), the server's `u<mission>.0..3`
all `delivered`, and the standard ending (real-save comparison, both slots verified, ep1 restored). The harness never
writes the save-gate fields or any other game memory: it sends lab verbs and reads the log and process memory. Missing
seed saves or a missing destination stance are named exactly and nothing is launched.

After the six lists read zero, the harness observes the game's own normal checkpoint/autosave: before the chain it
reads the newest save with the pinned `puppet.story state 0`, then runs `puppet.story watch` for `DELIVER_SAVE_S`
(default 60 s, at most 600) and requires a watch line whose save request and pending type are clear and whose newest
save changed. It then rereads `missions.py`: order 120 still completed, no cargo record of it, the six lists still
zero. `DELIVER_SAVE_STIMULUS=1` is an opt-in fallback: when no automatic save is seen it asks the pinned native
checkpoint `puppet.story save 1`; the report marks that evidence limited (it proves the save path and the reread after
the job, not that the game saves by itself after a delivery), and the run is not reported live-verified on it. The
save verbs act only in the copy's redirected save tree; the standard ending still compares the real saves and verifies
both slots. Switches: `DELIVER_ORDER`, `DELIVER_MISSION`, `DELIVER_BASELINE`, `DELIVER_WORLD`, `DELIVER_DEST`,
`DELIVER_TRAVEL_S`, `DELIVER_AREA`, `DELIVER_ARRIVE_S`, `DELIVER_RUN_S`, `DELIVER_SAVE_S`, `DELIVER_SAVE_STIMULUS`.
Test: `tests/test_deliver_smoke.py`.

## vehicles2

`vehicles2` covers the mod's seated rider and solid vehicles, in about 15 minutes. The host drives the garage truck out as
`vehicles_smoke.py` does and sits in it. The visitor's state is read with `vehicles2_read.py`: `rider` gives the porter
pose, the mover state, the `Is_Vehicle` byte, `Vehicle_Type` and the entity poses and classes; `watch SECONDS` samples the
same every few ms in the background while the smoke acts, so "within a tick" is judged from samples, not from log lines.
Its geometry (keep-out box, cab seat, separating axes) copies the mod's rules and is unit-tested. The report keeps every
measured distance and time beside each verdict; the picture `TAG-seated.png` is for the record only.

Checks: placed inside the host's shown truck, the visitor is outside its box within a tick; J seats them (mover held,
`Is_Vehicle` bit 4, `Vehicle_Type` 1.0, cab seat within 0.2 m); they are carried 30 m on the seat; put back from 6 m above it;
J sets them down on the ground, not falling. Step 6, the push, uses the visitor's own garage truck (no bike is established
for them on `ep3-28h`): placed where the host stood to get in, F, out of the garage, then W in 1.5 s steps toward the host's
parked truck 30 m ahead. `VEHICLES2_PUSH=try` (default) reports it without counting it, `required` counts it, `skip` leaves
it out. A counted push means the truck driven into the host's parked one is pushed out within a tick and stays upright.

`VEHICLES2_NATIVE_PROMPT=1` boards through the game's own Use Vehicle input (F), not the passenger key J. The visitor's
copy then also runs `vehicle_drive`, `vehicle_drive_apply` and `parked_vehicles`, so `vehicle_drive` promotes the host's
driven truck to the local actor-backed follower `ydrive-201`. Before F, the smoke waits for that follower's DriveSlot
(`VEHICLE-DRIVE attached a follower to ydrive-201`, its `following` stage with `apply=1 parked=1 drive=1
copy=entity_live`) and reads the bounded `RIDEPROMPT` line: the copy's own local GameActor id and entity, whether the id
is a valid local actor (never the display's `0x1fffff` sentinel), the porter-to-follower distance against the 4.5 m
reach, and the game's own ride icon match (slot 3/6, icon 5, the same actor and a fresh offer). It then tries the current
spot and the follower's doors, presses F through `pad.script`, and requires `PASSENGER board pressed through Use Vehicle`
before accepting the board; the seat, capsule and release checks are the same. When no follower attaches, no target is
published, the game offers no icon, its start call
does not match, or the board does not hold, the report keeps the exact `VEHICLE-DRIVE`/`RIDEPROMPT` line and the reason.
`VEHICLES2_ATTACH_S` (60) and `VEHICLES2_OFFER_S` (20) bound those waits.

`VEHICLES2_KIND=bike` runs the F3 bike staging: the host spawns a debug-menu bike (the F1 bike run's recipe) and mounts
it at its door instead of driving the garage truck out; the seat is `passenger.h`'s motorbike seat
(`BIKE_SEAT`, 1.17 m behind and 0.1 m up), `Vehicle_Type` is 0.0 and the Use Vehicle target kind is 1. It needs the
native F staging for the boarding check and leaves the push out.

`VEHICLES2_CAMERA_GUARD=1` adds the visitor-only passenger camera and save guard acceptance, on the native staging above
or on the unchanged J fallback. The host keeps the mod's defaults. The visitor's config gets `ride_camera` and
`save_guard`, and the smoke reads the mod's own status through the kit's read-only status reader: `ride_camera.on`,
`active`, the truck's parameter `0x2B`, the published vehicle entity equal to the exact follower (native) or display
truck (J) it verified and boarded, `feeds` at least 1 and `write_failures` 0; after the ride, `active` false, `vehicle`
0 and `parameter` 0 with no further feed. The save guard is judged only through an established normal save path: the
kit's `puppet.story save 1` (the game's `DSCreateSaveGame` automatic save through the DS save manager, as the ledger and
debug-menu lab verbs use). Asked while riding, it must log `PASSENGER off: the game is saving` before the `STORY watch`
lines show the save job finished, and `save_guard.ride_ends` must rise. If that path reports unavailable, the report keeps
the exact readiness/counters and names the missing UI recipe and the seat checks finish with J.

`VEHICLES2_SAVE_FLOW=1` (with `VEHICLES2_CAMERA_GUARD=1`) adds the game's own pause-menu Save while the visitor rides,
through the story driver's established map > System > Save recipe (`storyplay.save`): `pause_save_completed`, the
`PASSENGER off: the game is saving` line, a rising `save_guard.ride_ends`, the camera reset, and the newest save's pinned
type/index (`pause_save_checkpoint_readable`). It then loads that exact checkpoint at the next launch through the mod's
`auto_load` (a visitor relaunch) and requires the porter back within 1 m across the ground and 2 m up of the set-down
place the save captured (`reload_position_restored`, `reload_not_in_vehicle`): a save that captured the cab seat is
metres away and fails. A natural autosave is not staged: `ep3-28h` has no established game event that autosaves the
seated copy's own game (an order completion in the passenger's game or a pinned autosave trigger on the route would be
needed).

Assumptions: `puppet.ride place` moves a porter the mover holds (step 4; if the hold puts them straight back,
`height_lifted_seen` is false and the reseat is untested). The mod's `PASSENGER riding at ... seat at ...` lines compare a
tick-start pose with the previous tick's target, so at speed one frame of lag (about 0.3 m at 10 m/s) can exceed 0.3 m
(`carried_seat_gaps_m`; the at-rest check is separate). The host's 30 m in 3 s of W holds is clear ground. The visitor's
truck follows the host's line closely enough to meet the parked truck from behind (`push_approach` lists its place in the
host truck's axes after each step). `VEHICLES2_TICK_S` (0.1 s) is a tick at the copies' frame rate.

## Case ledger smokes

The case ledger (`case_ledger` in the mod config; server rule `cargo=on`) tracks each case's holder across both games.
Terms in the checks: `CASES` lines are the mod's ledger log lines; a record `rec` has a location (`loc`), a carrier
and `holder84` and `slot90` fields.

| Smoke | What it asserts |
|---|---|
| `caseledger` | s0 creates a Resins crate on the ground; the server lists one ground case and s1's game makes exactly one copy (`CASES create`). With s0 standing at it (it holds the lease), s1's E leaves the copy on the ground (`CASES veto record`, `rec` loc 1, `+0x204` bit 31). With s0 20 m away, s1's E carries it, s0's copy is deleted and the server's porter holder is s1's account. The end has one record, one live ledger case, no CASES refusal and no fault |
| `storyledger` | Story units in the ledger (`case_ledger`, `group_orders`, `share_story_cases`; always cold; baseline `ep1 --only autosave1`). Both copies carry order 10's four cases. Within 40 s one game holds all four (server: `u10.0`..`u10.3` porter, their account) and the other none. The holder sets one down (grip `key LMB+RMB 5000` then `puppet.cargo hand 7`, the top of their back), the other shows it lying and the server says ground; the other picks it up (0.9 m, E), the holder's copy goes, the server shows the new porter. The holder's partial hand-in of the three turns them delivered; the other game keeps its rows open with arrived copies at the terminal (`CASES arrive`). The other completes the order with their unit and the three, then the first with the arrived copy (result 4, order 20). No CASES refusal, no fault |
| `ledgerstorage` | A ledger case in the porter's own storage (always cold). s0 makes a Resins crate and picks it up (server: one case, porter, their account; s1's copy gone). The truck part (garage truck driven out; `LEDGERSTORAGE_LOAD_PAD` loads the crate, `LEDGERSTORAGE_TAKE_PAD` takes it back) and the locker part (terminal; `LEDGERSTORAGE_LOCKER_PAD` puts it in the private locker; save, title screen, Continue) run the cargo menu and terminal scripts in `DEFAULT_PADS`: F held beside the truck, Load onto Truck or Carry on Back, Private Locker then Place in Private Locker, each page's Confirm clicked at 0.234 0.80 (ESC would undo the changes; the row counts are `ep3-28h`'s). `LEDGERSTORAGE_*_PAD` overrides one; empty skips it (`optional`). Observed, never judged (`observations`): s0's record (`rec`: loc, carrier, holder84, slot90), the `CASES put` and `take` lines, the server's place (vehicle or shelf, carrier). Hard: one new ledger case at every look, no copy in s1's game while it is stored, after the reload the hello is answered and the server's case unchanged, no CASES refusal, no fault |
| `shelfmoves` | An exact ledger cargo record at the Lake Knot private locker (always cold). `shelfmove verify` checks the native pins. With `shelfmove veto locker`, native feasibility probes omit **Place in Private Locker** from that record's popup; require veto counters, unchanged record handle and ledger holder, no case move and a usable menu. With `shelfmove off`, follow native row pointers to the same record, require its sole selection and enabled action `0x73`, then select **Place in Private Locker** and Confirm. Require the same native handle in private slot `0x13`, carrier 7 or 14, the same case on a ledger shelf and no copy in the other game. UI text alone never identifies cargo. Collapsed native section/pages need the explicit `SHELFMOVES_EXPAND_PAD` binding for SwitchBaggageList (unknown by default); missing binding stops before moving cargo. `SHELFMOVES_LOCKER_PAD` explicitly overrides staging with a raw pad. Read-only MULE-post records must agree between games; the MULE veto installs and removes, but no post move is scripted. No save is requested. |
| `ledgerplaces` | A ledger case in more places (always cold). s0 makes a Resins crate and picks it up, then stages that each skip with a reason when their pad variable is empty or their precondition fails. `cart`: a real Floating Carrier set down as a cargo record (`puppet.cargo cart 2`, 8 s, `cartlink 1` names the cart id), the crate put on it by `puppet.cargo tocart 1` (record loc 2, carrier 2, holder84 = the cart's id; server place cart, carrier = that id), `LEDGERPLACES_CART_PAD` (`tap E`, never F: a short F detaches the cart) takes it back (server porter), then `cartdel`. `room`: at the Lake Knot terminal (walked, never placed), `LEDGERPLACES_ROOM_PAD` (Private Room DOWN x9, three ENTERs) enters the room with the crate on their back (record carrier 1, no `CASES put`, `take` or `make`, server case unchanged); the room is left by `leave_room` (real mouse look via `ds keys look:300:0`, then `1`, until the UI loses PrivateRoom; `puppet.cargo roomexit` only as a soft fallback). The room's own storage is untested. `share`: `LEDGERPLACES_SHARE_PAD` donates the crate (Share Locker DOWN x5, Donate, crate DOWN x9, Place in Share Locker, Confirm, OK): the ledger marks the case gone and the server stores a share-locker mission; the other game gets it only at its next start, so the claim is not part of the smoke. Observed, never judged: `observations`. Hard: at most one live new ledger case at every look, no copy in s1's game, the room crate still carried and the ledger silent, the share case gone, no CASES refusal, no fault |
| `ledgerdeath` | A ledger case through its porter's death. s0 makes a Resins crate and picks it up (server: one case, porter, their account; s1 shows no copy), then dies by deathphoto's fatal fall carrying it (placed 80 m up; `DEATHPHOTO_REVIVE_PAD` brings them back) and respawns. The fall destroys the crate, the ledger marks it `gone` and no copy exists anywhere. Observed, never judged (`observations.died`, `respawned`, `final`): s0's `CASES put`, `lose` and `gone` lines, the server's case (where, holder, place), s0's and s1's records of it near the fall and respawn places, what s0 carries. Hard: at most one live ledger case, neither game has two records, when the server lists it on the ground or lost s1 has at most one copy within 40 s, both alive, no CASES refusal, no fault |
| `voidoutcargo` | A ledger case carried through a voidout. As ledgerdeath, then the lab's own crater (`puppet.cargo voidout 1075`: 75 m, 70 m ahead, so the porter is inside it; `group_voidouts` stays off, the case ledger reads the crater table by itself) is added and listed (`voidout 0`), a control wait shows a crater alone changes nothing (server still `porter`, no voidout line), then deathphoto's fatal fall frees the carried case. Hard: at most one live case, neither game has two records, s1 at most one copy in 40 s, both alive, no refusal, no fault; when the game freed the record the server says `lost` and s0's log has exactly one `CASES a carried case was lost in a voidout` line; when the game kept the case that is recorded (`observations.game_kept_it`). Recorded, never judged: the crater table before and after, the CASES lines, both games' records, seconds from crater to death, and every `addMissions` the server saw and the ones naming LostObject (`observations.game_missions`: did the game itself send lost cargo). The crater and the fall are two staged halves of a voidout, not a real catch |
| `mulesteal` | A MULE takes a ledger case and it reaches its post (by default the game's own take call makes the theft; `MULESTEAL_RECIPES=natural` waits for the AI; two copies, `case_ledger`, `share_world_cargo`, `group_enemies`, `group_enemy_authority`, lab godmode; always cold; read its docstring for the research note). s0 makes a Resins crate 3 m from the central MULE of the Lake Knot camp (`MULESTEAL_CAMP_AT`, default 1370,216,150) and stands `MULESTEAL_STANDOFF_M` (90) away, s1 behind him (`MULESTEAL_S1_M` 150). A ladder of rungs (`MULESTEAL_RECIPES`, default `gather`; `natural` is `calm,near`: the AI alone, a chance, so run it several times and count `natural.acted`, and a run in which no MULE took the crate has `outcome` `ai_did_not_act`; `alert` and `carried` are opt-in, carried: godmode off, the porter's own load, risk of death) waits for the record to leave the ground: calm `MULESTEAL_CALM_S` 240, alert (`mule 9`) `MULESTEAL_ALERT_S` 300, near (35 m, godmode on) `MULESTEAL_NEAR_S` 180 then 120 s back, gather (the game's own MULE take call by the standing MULE nearest the crate, so the ledger's whole path runs every time; reported as `left_by` `gather`, the AI rungs as `ai`). Hard: the same handle on carrier 8, the mod's MULE census names the record, the server says `mule` held by the MULE's uuid, s0 no second record, s1 no copy; then within `MULESTEAL_DELIVER_S` (900) the server says `post` (no holder, carrier `post-CONSTRUCTION-SLOT`, a camp post; the post row's own when the MULE delivered by itself), s0 has one record at the post (in it, or the copy made there when the game that runs the MULE took it home after the ledger's 4 minutes) and s1 its copy there; s1 picks its copy up (server `porter` held by s1's account, s0's record gone); no duplicate over the trail (census of both games every third read, 45 s grace for the server's changes), no CASES refusal, no fault. Observed: which rung, seconds to the MULE and to the post, `delivered_by` (native or home), the MULE's place, phase, target and flags and its distance to the post every `MULESTEAL_TRAIL_S` (15), `worldmules` rows, the CASES, MULECARGO and WORLDMULE lines, s1's post rows. `MULESTEAL_LAUNCHER_KEYS=1` adds the launcher's three authority keys, `MULESTEAL_GATE=1` the baggage gate's detour |
| `muleapply` | The camp MULEs' two native writes (`group_baggage_gate_apply`, `group_corpse_apply`; two copies at the Lake Knot camp, `group_enemies`, `group_enemy_authority`, lab godmode). setup: s0 8 m from the camp's nearest MULE (within 100 m of the centre: they patrol), s1 50 m west of that MULE at the camp's height; that MULE (the anchor) must be s0's own and a puppet in s1 (the gate is per MULE); s0's game runs the camp, s1's follows it as puppets (`worldmules`, the `BAGGAGE ... puppets yes/no` line). gate: s1 makes a crate and asks the game's own MULE take (`wcargo gather`): refused, the crate on the ground, the refused counter grew; the same take in s0's game puts the crate on the MULE and refuses nothing; s1 picks its crate up (optional). Each game's own crate is told from the other's copy by place. corpse: s0 kills the nearest MULE (`mule 3`), both list it dead, s0 tries to pick the corpse up (E, recorded, not judged; when the pad misses it, as on every run so far, the smoke says s0's carried news through the server, `carried_by` records which): s1 hides its copy (`CORPSE carried elsewhere: hide`, `muleat`'s `hidden yes`); lying again shows it (`hidden no`), gone hides it for good. `MULEAPPLY_GATE=off` / `MULEAPPLY_CORPSE=off` are the mutants. |
| `joinercargo` | The host's cargo in a joining player's game. Slot 1's config names `joiner_origin` and a generation; the server rule is `ask`. The first hello of s1 is asked about (the baseline's porter must carry loose cargo: the run stops with that reason otherwise); the pad answers the dialog's first row (Story cargo only: UP twice from the focused last row, then ENTER); the stash on the server holds the asked count, confirmed, and s1's game holds that many fewer; a restart asks nothing and stashes nothing more; F9 gives the stash back. Not verified live: the baseline's loose cargo, the pad keys, the notice texts. |
| `handprompt` | The native hand-over prompt (`handover_prompt` with `group_handover`; `case_ledger` off). Stages: apart (s1 20 m away, s0 carries a crate: no `HANDPROMPT shows giver`), near (s1 2.5 m in front: `HANDPROMPT shows giver Visiting Sam` within 15 s, status `handover_prompt.showing`), offer (s0's H: `shows withdraw` in s0, `shows taker Host Sam` in s1), take (s1's H: handed and received, the crate on s1, `shows none` in both), clean (alive, no fault, no HANDPROMPT `refused`, no `hook not installed`). Observed, never judged: a picture of s0 (near) and s1 (offer) with the HUD corner cropped (`*-hud.png`, the region is a guess), the status at each look, whether s1 shows giver again. The keyboard source of the prompt reports 1 and 2, not 0 |

## Convoy and job smokes

These run a job (see the mod's job documentation) in two copies.

**jobconvoy.** A convoy job of two. s0 sets off a catcher boss trap in the 668,252 BT area, offers its fight and s1 joins
as a visitor without a fight of its own. At the stage's end both post `catcherat_end 101`. At the camp both post
`mulereinforce 2` (s1's from the convoy), both release their MULEs and finish.

**convoytraps.** A convoy job of two with spawn traps, per the option `games`, stage by stage. It is a `group_live.Live`
smoke: cold or `--warm`, `--from STAGE`. Each stage resets the registry (`mreset`), writes and loads its own job
`jobs/ct*.dsjob.json`, and s0 sets the trap off 40 m east of `CONVOYTRAPS_AT` (1145,295,165). Nicknames are HostSam and
VisitSam (a trap's `player` takes no space); `lab_godmode` is on. `--dry` prints each stage's job, commands and checks.
Warm: `dskit warm up TAG --for convoytraps`.

| Stage | What it asserts |
|---|---|
| `games_all` | Both copies list the MULE group (`mstate all`, the tag from each copy's `JOB action spawn ... tag K`); a `who=each` message appears once in each |
| `games_trigger` | s0 only |
| `games_player` | VisitSam (s1) only |
| `possync` | A follow MULE: s0 steps 20 m, s1's copy comes within 3 m within 2 s (`spawnmembers`). With `CONVOYTRAPS_ENEMIES=off` (server `--policy-set enemies=off`, mode `enemies_off`, `possync` alone) it is never within 3 m |
| `shared_life` | An octopus (`CONVOYTRAPS_BOSS`): `traplife K0 0 55` in s0, s1 at most 61 % within 2 s |
| `cleared` | `killgroup tag K0` in s0 (the mod's `despawn` is used, and the check skipped, when the build has no `killgroup`); none alive in s1 within 2 s. With s0 150 m away, its `until.far` copy expires (TrapGone) and s1's goes |
| `handover` | A follow MULE with `sync=authority` forced (`CONVOYTRAPS_HANDOVER_KIND`, default `mule`; `CONVOYTRAPS_POSSYNC_OPTS` merged). Last in the default set. Needs `puppet_probe` from the lab config |

The `handover` stage in detail: `authority tag K` in both copies once the MULE walks beside s0 (s0 `mine yes`, s1 `puppet yes
asleep yes`, one epoch). s1's porter is put 3 m and s0's 40 m east of the member as s0 reads it, polled each second
(`CONVOYTRAPS_HANDOVER_S`, 20) until s1 reads `mine yes`, s0 `puppet yes` and the epoch is one up. Then both porters hold
for `CONVOYTRAPS_HOLD_S` (20) s with a picture at each end: s1's ENEMYANIM `said` and s0's `heard`, `writes` and `places` grow.
`enemypose.py` runs over the hold (s1's log is the authority, s0's the puppet; the reverse over the start; the ENEMYPOSE `t`
clock) and gives a MULE puppet median angle under 5 degrees (`handover_pose_follows`; another kind is only recorded in
`values.handover`). `CONVOYTRAPS_STAGES=handover` runs it alone; warm `--from handover`.

**jobs.** `dskit smoke jobs TAG` (one copy; it WRITES the game and needs a mod with the job runner and the spawner
commands). It is described with the other one-copy spawner smokes in [BTs, carts and the wheel](bts-carts.md#jobs).

**launcherjobs.** The launcher's Jobs tab. The real launcher window of s0 (`--dev-direct --prepare-only --group-host`,
minimized, never focused) is driven by window messages only (`launcher_ui.py`: the control ids from `launcher/main.cpp`'s
enum, a press as its WM_COMMAND, the tab by TCM_SETCURFOCUS, texts and rows read back) against the checkout's server on
loopback (port 49100, `job_actions=message`, `job_board=off`). Steps: the published job is listed, filtered, liked (the
server lists 1 like) and copied (the clipboard holds the server's `DSJ1-` string; the user's clipboard text is put back); a
cut string is refused with its reason; a job of a higher tier is shown with the rule and without a mode list or Queue; the
job is queued (s0's `launcher.ini`). Then, as `launchergroup`, the launcher writes both configs (s0's has `jobs`, `job`,
`job_mode`; s1's no `job`), both copies launch and s0's log has `JOB loaded ID vN` exactly once. Window-only facts are
soft steps (`steps`, `soft_failed`); server, clipboard, ini, config and log facts are checks. Gap: the launcher clears its
queue only when it starts the game itself, so consumption and the following launch are not checked. Both `launcher.ini`
files are put back.

## hostile

Hostile mode: `hostile` in both copies, the server with `--policy-set hostile=on`. A hostile race is written to both copies,
loaded (`load hostile hostile`) and started together by s0 (`go`): both running, one convoy, mode hostile.

- At 2 m apart and 8 m out of the start, each shows the other, `field` 2 and a place.
- `puppet.job shove` on s0: s1's `JOB hostile shove from Host Sam landed`, `hits_landed` 1, its stamina (`ui_game.py`) down by
  at least 30 % of the maximum and not below 20 %; s0's `Your shove landed on Visiting Sam`; a second shove 3 s later is
  refused (`hits_landed` still 1).
- Soft steps with a picture of each copy. A failed run keeps `last_lines` (60 JOB and HOSTILE lines of each copy).
- `HOSTILE_PARTS` (default all; `shove` alone runs the first part with a job file in both copies) adds: the job with
  `"pvp": {"actions": ["shove", "battery"], "friendly_fire": false}` published by s0 and fetched by both with a job token
  (`online_server`, `job_token`; accounts hostsam, visitsam).
  - `battery`: the immunity waited out, `puppet.job battery` on s0 (`JOB hostile battery asked`, `... SERIAL at Visiting
    Sam`); s1's `JOB hostile battery from Host Sam landed: battery B -> A` with the drop 40 % of the maximum (floor 20 %;
    `ui_game.py`'s battery), its stamina not lower; a second drain 2 s later `refused`.
  - `score`: both to the finish in 8 m gotos, `JOB hostile score {...}` in both logs (s0 2 landed and 0 taken, s1 0 and 2,
    `ms`), s0 told `Hostile result: 2 hits landed, 0 taken.`, the caption's last line read from the telop's lines (soft),
    `GET job-board` rows with `score` (`ms` = the row's), `puppet.job board`: `JOB board score`.
  - `rules`: a job with `"pvp": null` on s0: `JOB hostile battery not sent: action disabled by this job` (soft).
  - `gunfire` (opt in: `HOSTILE_PARTS=gunfire`, never part of `all`): the `full manualsave16` outdoor rifle save, both copies with
    `shot_sync` and `hostile_damage=full`, the server with `--policy-set hostile_damage=full`; the job is the server's (published, fetched with
    a job token), because the mod's level is the server's rule and it reads that only from the server's policy (without `online_server` the
    level stays `stamina` and the aim never switches on: the first live run). In the running race s0 draws the
    rifle and fires a first burst, s1 is moved 2.5 m onto the measured line of fire and s0 fires up to three bursts at it.
    Checks: `gunfire_fired`, `aim_on_s0` (`SHOTAIM on:`), `reaimed_at_s1` (a `SHOTAIM re-aimed at ID ...: turned D deg onto the
    body` line), `stamina_largest_fall_s1` (soft: the rounds' own effect is on stamina, read as a fall between two reads of it while it recharges). The step also records s0's `SHOTS ...; aim re-aimed N not at a body ...` counters, s1's
    `on our Sam dropped N` and s1's blood before and after (`blood_lowered_s1` is soft: rounds that reach the gear they carry
    lower nothing). s1 is placed on the camera ray as it is while aiming, not on the muzzle line or the idle camera: one pad reloads, holds RMB for 28 s with
    no mouse movement and then fires with RMB still held; both copies first go east out of the start zone (`gunfire_out_of_start_zone`: s0's `HOSTILE state` says `safe zone no`), s0 turned to face east (`puppet.ride place` heading 90, from north toward east) so the camera looks away from the zone, and the run stops with `gunfire_target_outside_start_zone` (and the sentence in `gunfire_target_in_zone_why`) when the camera-ray target for s1 is still inside it; during the hold s0's mod log has a `SHOTAIM camera at X Y Z fwd A B C frame N` line each second while the aim has a camera (a command would not do: `puppet.map` is served only with `player_map`),
    s1 goes 8 m along it (the aiming camera is about 4 m behind the muzzle), 1 m lower, and the report keeps `gunfire_camera`, `gunfire_target_at` and `gunfire_hold_left_s` (negative: the hold ran out first). The step records `near_misses` (`SHOTAIM not at a body: the nearest is ID, its axis M m from the camera
    ray ...`, every fifth round). `not along the camera` for every round: the camera's forward row is not the one the mod reads; no `SHOTAIM`
    line, or `no camera`: the camera block was never read. Passed live 2026-12-13 (29 rounds re-aimed, 7 landed, stamina fell 140).
    `HOSTILE_ROUND_BLOOD=N` (1..1000) also sets the server's `hostile_round_blood` rule; then s1's `HOSTILE round blood: A -> B`
    line and a lowered blood reading are hard checks (`round_blood_line_s1`, `round_blood_lowered_s1`).

## MULE authority: mulesam

`dskit smoke mulesam TAG [--warm [--from STAGE]]` (warm: `dskit warm up --for mulesam`). Two copies, one server, and one
job per stage whose spawn trap makes MULEs with `games=all owner=trigger sync=authority` (the mod's job documentation,
"Authority"). `MULESAM_STAGES` picks stages. Everything is judged from `authority tag K`, `spawnmembers`, `porterstate`,
`animvars`, `lifestate` and `mstate` reads, never from a picture. Targeting stages keep the Sam that is not targeted at least
25 m from the fight, asserted from process state (`<stage>_far_ge_25m`); the `relay` stage's damage check keeps the client and
host at least 150 m apart. `--dry` prints the jobs, commands and checks. Ports
48020 and 48021. Game-free: `python3 kit/runtests.py -k mulesam` (a fake pair of copies with the mod's authority rule and 21
mutants). The pure helpers of `convoytraps_smoke.py` are reused through `smokehead.load_head`. Env: `MULESAM_STAGES`,
`MULESAM_GODMODE`, `MULESAM_KIND`, `MULESAM_AT`, `MULESAM_AGREE_S`, `MULESAM_SETTLE`, `MULESAM_SPREAD_M`, `MULESAM_HIT_THREAT`,
`MULESAM_HIT_KO`, `MULESAM_PUNCH_BUTTON`, `MULESAM_CAMP`, `MULESAM_CAMP_RETURN`, `MULESAM_CAMP_AT`, `MULESAM_NATIVE` and
`MULESAM_RESTRAIN` (the relay stage's two host config keys, on by default; off is the host-only mutant), `MULESAM_PERCEIVE` and
`MULESAM_PERCEIVE_PICK` (the perceive stage's host keys, on by default; off is the host-only control), `MULESAM_DISCONNECT`.

| Stage | What it asserts |
|---|---|
| `engage_s0`, `engage_s1` | The near Sam's game owns the member and the other holds a sleeping puppet, with the copies within 1.5 m for 10 s; attack records or blood |
| `switch` | The far Sam walks to 6 m: authority within 4 s, the woken copy fights, pose median at most 6 degrees |
| `threat` | A simulated hit by s1 on its puppet: authority to s1 within 2 s |
| `hit` | A knock-out: s0's copy is down within 2 s, both are down, one is beaten |
| `spread` | 4 MULEs, both Sams among them: split, at most 6 hand-overs in 30 s, no double claim over 1 s, polled at 5 Hz |
| `unable` | The `authority able` rule |
| `punch` | s1's porter is put 1.4 m from the member's current place, facing it, and 12 presses of `MULESAM_PUNCH_BUTTON` (V, the game's Melee key) 500 ms apart follow; s1 is stood up first when they rest; each press is read back from their action flags. `mulehit stats` captured grows in s1 and replayed in s0, `ENEMYHIT replayed` from s1's id, the member is hurt, threat in both. Skipped unless `MULEHIT installed yes` in both |
| `swing` | s1 1.5 m beside a MULE fighting s0, 20 s, authority pinned on s0, `godmode off` in s1: blood kept, swings cut |
| `camp` | `MULESAM_CAMP=1` checks both copies' camp actors through `worldmules`. Every copy another game holds that is a sleeping puppet here must also read `frozen yes` (the game's own Occupied message; D1), a puppet that is not frozen fails, and after s1's 400 m departure no copy it followed is still frozen. Add `MULESAM_CAMP_RETURN=1` for an actor-range exit and return before the final 400 m departure: the guest goes 200 m east of the camp while staying near the host, a previously followed actor must disappear only from the guest's tracked list, and two consecutive readings after return must show it following the host's unchanged epoch |
| `relay` | D2, hit relay to the enemy's owner. The host (`s0`, player 201) is pinned the member's authority while 150 m from it; the client (`s1`) stands 25 m from the member and 175 m from the host. `s0` is told `mulehit replay off` (a lab control that makes the authority refuse the native record queue), then `s1` sends an ordinary native hit (`enemyhit ... attack 0x47`) and a tied one (`attack 0x1e`, a bola): the host's `ENEMYHIT damageapply` receipt must name the client and a nonzero attacker actor id different from the host's own porter, the awake copy's life must fall, and the tied hit must fill the tie gauge (`ENEMYHIT restrain ... tie gauge X -> Y`, `mulehit stats restrain_applied` grew). The client and host at least 150 m apart and the host at least 25 m from the member are asserted from the porters' own places every read (LAB RULE). `MULESAM_NATIVE=off` and `MULESAM_RESTRAIN=off` are the host-only mutants: the same run must fail `relay_native_answered`/`relay_native_attributed` or `relay_restrain_applied`. The client's copy must also read `frozen yes` (the native puppet freeze, D1) |
| `perceive` | D3 stage 1, the notice. The host (`s0`) is pinned the member's authority and runs it awake 130 m from its own Sam; the client's drawn body (`s1`) stands 25 m from the member, 155 m from the host. The host's `PERCEIVE` lines must show an everlasting stimulus resource, a stimulus made for the client body, and the game's player channel holding a record attributed to the client (player 202) whose raw GameActorID is a player id, not the create's "no actor". Read while the body is held; the client and host at least 150 m apart every read (LAB RULE). `MULESAM_PERCEIVE=off` is the host-only control (no stimulus, no bucket); `MULESAM_PERCEIVE_PICK=off` leaves the sensor detour out. The client's copy must read `frozen yes` (D1) |
| `lost` | Last: s1 leaves. Skips unless `MULESAM_DISCONNECT='FILE LINE'` names a lab verb that drops s1's relay link (the kit has none that stops no game) |

The far-Sam rule is not applied to `punch` and `swing`, which are about damage delivery.

The camp window also records the frozen puppets and the camp gate's alert reason. A fighting camp is by rule not handed to a merely
nearer Sam (`authority_camp.h`), so the calm-only copy and nearness verdicts are skipped there; `camp_alert_gate_logged` requires the
gate's own `a member is in caution or alert` line when a read was not calm, and is a documented skip on a calm camp. The camp return
checks ownership and adoption, with no targeting or damage assertion. Its porters start 30 m apart.
A 400 m departure makes both games release camp ownership because neither has another player within the 280 m
presence limit; it cannot prove adoption of an active owner's unchanged epoch. The return route records its before,
departed and followed keys separately. Camp samples retain both copies' keyed positions and epochs, read times and
the bounded adoption grace; copy distance and nearness exclude a newly adopting actor for at most two reads.

- The `threat`, `hit` and `unable` stages use the lab verbs `enemyhit tag K member M LIFE STAMINA KIND` and `authority able
  no|yes`. They skip, with the reason, when the mod answers unknown or nothing. The hit's arguments are `MULESAM_HIT_THREAT`
  and `MULESAM_HIT_KO`. `lifestate`'s field names are read as `key=value` words and its first answer is kept in the report.
- `spread` at 6 m cannot split by the mod's 8 m rule (two Sams 6 m apart differ by at most 6 m in distance to a member):
  `MULESAM_SPREAD_M=20` gives a reachable split. `MULESAM_GODMODE=off` lets the target's blood fall (default on:
  `lab_godmode` in both copies, attack evidence from `animvars` only).
- `threat_authority_in_2s` needs both games' rows to agree but takes its time from the games' own lines, watched in the mod
  logs every 0.05 s from the command (s1's threat claim and s0's `player P took it`; the reads' time when a line is
  missing). Measured polling: `ask()` reads the log every 0.05 s (a read costs 0.11 s, not 0.35 s) and the spread poll runs
  at 5 Hz (p90 0.26-0.5 s). The authority rows carry `sams pP:D,..`, the Sams and distances each game decides with.
- Hand-over in the mod: the copy a game wakes at a hand-over starts from the old authority's last said life and stamina
  (`ENEMYHIT carried ...`, checked by `threat_damage_carried`); without that the woken copy kept its own puppet pools and
  every blow the old authority's copy took was undone. A trap started again makes the same member keys, so a member of a new
  spawn starts over at (owner, epoch 0); otherwise one game kept the last spawn's authority while the other had forgotten it.
- `punch_member_hurt` reads the authority's copy: each read's `mine yes` row compared within one owner and epoch (rows carry
  `stamina` now and full), or an `ENEMYHIT settled` fall in either game. After the threat hand-over s1's fists hit their own
  awake copy.

Game facts behind `punch`:

- The scripted GAMEPAD does not reach a copy that is not the foreground window (a 4 s `stick 0 1` moved s1 0.00 m, `key W`
  walked them), so pad buttons never strike; the keyboard and mouse path does (raw input on the game thread).
- The copies' `bindings.cfg` binds `Action_kDSFunctionAction_Melee` to V (Mouse_Button4). `tap V 120` gives
  COMBO_ATTACK_STATE and COMBO_STATE at +0.25 s and COMBO_ATTACKING for about 0.15 s. LMB is Fire and the left hand's side
  action (TRY_GUARD_MODE and TRY_GUARD_IS_LEFT).
- An idle porter sits down and naps by themselves within a few minutes (action flags 91 TAKE_A_BREAK, 93 _SLEEPING, 94 _NAP). A
  `place` keeps them asleep and the Melee key does nothing then. Sitting (flag 91 only), `key W 800` stands them up (`key W 150`
  does not). Asleep, W does nothing and `tap C 150` wakes them to sitting first. The flags are read with
  `group_features_read.py PID porter_action` (bit N of `*(porter+0x54c0)+0x5b0`, EDSPlayerActionFlagExported).
- The `place` facing is exact: the forward row of `entity+0xe0` reads back the asked heading and matches the walking
  direction.
- Whether a replayed fist hurts the awake copy varies: the MULE's own reject predicate (DSMuleDamageComponent vfunc_21,
  `0x2afd7a0`) refuses fists in some AI and animation windows of a fight. Of 3 to 4 replays, between 0 and 3 landed. The mod
  hands the authority to s1 after about 4 presses (threat), and s1's own fists then knock its copy out.

## Cutscene vote: cutvote

`dskit smoke cutvote TAG [--rule majority|all|host|each] [--dry|--plan]` (`cutvote_smoke.py`, a `group_live.Live` smoke,
always cold: it completes order 1 and plays its cutscene chain, so it refuses `--warm`). The server rule is `cutscene_skip`
(default `all`). Two copies start on `ep1 --only autosave1` (both at order 1's terminal with all four cases;
`share_story_cases` off, `group_orders` on), and the server starts with `--policy-set cutscene_skip=RULE`. The games' own
setting stays `each`, so the rule is the server's.

The cutscene driver and helpers come from `storydrive.py` (`classify`, `action_for`, `parse_orders`, the Skip click and the
pause dialog's Skip). The terminal recipe is `storyledger`'s (a copy of its constants). Judged from process state: UI state
lines (flags, page), the mod's own `CUTVOTE` and `CUTSCENE` lines, the answer to `puppet.ui cutvote state` (`CUTVOTE source=
id= occurrence= active= skippable= each= allow= attempts=`), `missions.py` rows and the recorded pids' crash records. Times
are this script's clock when it read a line (0.5 s resolution; the mod log has none). Pictures are never judged.

| Stage | Passes when |
|---|---|
| `see` | Both show each other, rows and cases as at the start (order 10 Progress, four open rows, four cases carried); `cutvote state` answers in both and says `each=0` (`each=1` under rule each) within `CUTVOTE_RULE_WAIT_S` (40): the server rule reached the mod |
| `hand_in` | One confirm press per game (more open the animation's pause page; a terminal list still up is pressed again, at most twice). The hand-in animation (about 40 s, a scene the mod counts) and the Results screens are waited for (90 s), stray pause pages closed with ESC. s0 confirms Complete Order; s1 starts its terminal at once (`CUTVOTE_START_GAP_S` 10) and confirms within `CUTVOTE_HANDIN_GAP_S` (30) s. The Results screens are clicked away in both together (s0 waits up to 40 s for s1's). Both reach the first real cutscene (flags Cutscene, no TerminalOperation, no SystemPause) within 180 s |
| `identity` | No state answer says `each=1` and no log says `menu interception unavailable` while the rule is not each. In a skippable scene both name the same id and source (identity lines and state answers; every id with its time and origin in `values.identity.ids`); a mismatch fails. `clean.id_reuse` lists every scene per game (occurrence, id, source, time), the ids that came back for another occurrence, and whether the two chains are equal |
| `blocked` | (majority, all, host) s0 (host rule: the non-host copy) asks as a player does (click on Skip, then the pause dialog's Skip if it opens). For 10 s no UI state leaves the Cutscene flags (the DemoPause page opening and closing is neutral), no new identity, `allow=0`; the planner says `you voted to skip`; s1 has no decided line and is still in the scene. Pictures `cutvote-blocked-s0` and `-s1` |
| `agree` | The other player asks too: both leave within 15 s of the press sequence |
| `hold` | In the next scene (both in one, skippable) the first asker holds F10 for 3.5 s (`key F10 3500`; the mod's `keyFree(0x79)&&modKey(0x79)`, `Vote::holdSkip` 3 s): it leaves within 10 s with the planner line `skip held: skipping alone`; s1 stays in the scene, no decided line, still answering, no crash record |
| `each` | (rule each, instead of blocked, agree and hold) The first asker's press ends the scene in that game within 10 s; the other game is not taken along |
| `rest` | Both driven to gameplay with ordinary skips, both pressing in the same round; order 10 result 4 and order 20 under way in both. When neither game leaves a scene for 60 s (`CUTVOTE_NOBODY_S`) that is recorded (`values.rest.nobody_could_skip`; the check `nobody_could_skip_never` fails) and F10 is held in both |
| `clean` | Alive, no CRASH or HANG record, no error line among CUTVOTE and CUTSCENE lines (error, exception, assert, fatal, crash, abort, unavailable, did not skip, not answering), and the two games' chains name the same ids |

Under rule each the stages are `see`, `hand_in`, `identity`, `each`, `rest`, `clean`; otherwise `see`, `hand_in`, `identity`,
`blocked`, `agree`, `hold`, `rest`, `clean`. A vote does not skip, the other player's agreement does, and a held F10 skips
alone.

Every wait has a timeout. The whole run is bounded by `CUTVOTE_TOTAL_S` (2400); a scene that stays unchanged for
`CUTVOTE_STUCK_S` (240) s with the skips pressed fails `rest`. The ending is the normal one (games stopped by recorded pids,
configs restored, crash records read). Other knobs: `CUTVOTE_BLOCK_S`, `CUTVOTE_AGREE_S`, `CUTVOTE_HOLD_S`,
`CUTVOTE_EACH_S`, `CUTVOTE_SCENE_S`, `CUTVOTE_REST_S`, `CUTVOTE_IDENT_S`, `CUTVOTE_RESULTS_HOLD_S`, and `CUTVOTE_HOST_SLOT`
(0: the first account's copy is assumed to be the server's owner, the host of rule host).

Unknown: the timing numbers above (10 s, 15 s, 10 s, 60 s, 3.5 s); that the DemoPause page string contains `demo_pause` (the
MovieMenu one is guessed as `movie_menu`) and that a pause page keeps the Cutscene flag or is at least recognised by its
page; that the virtual pad's Skip click (`point 0.855 0.845`) and the pause dialog's `tap RIGHT, tap ENTER` reach the
interception and become a vote; that the planner's `1 of 2` count appears only on the HUD (the log has `you voted to skip`,
the state answer has `allow=0`; a `1 of 2` text in any line is recorded when seen); that F10 is free in the game's own key
config; that the planner's hex id in `CUTSCENE` lines equals the decimal `id=` of `CUTVOTE`; that the second porter can open
the terminal while the first one's body stands there (tries at the stance and 1.2 m either side are recorded); that the
first account's copy is the host.

Tests: `tests/test_cutvote_smoke.py` covers the log-line readers, every stage's decision with negatives (the skip went through
while blocked, the count missing, the other player affected, only one game leaving, different ids, a hold that does nothing or
drags the other game, a stuck scene, nobody able to skip), and the whole scenario against a fake pair of games with a
terminal, Results screens, a four-scene chain with a reused id and the planner's rules, with mutants for each.

## Title flow: titleflow

The shared-story title flow on the **default config** ([title-flow.md](../../../docs/reference/features/title-flow.md)).
Both copies get `story_shared: true` and no `title_flow`, `title_flow_apply` or `title_flow_session` key in any mode (the
launcher writes `story_shared` in a group that plays one shared story, and the mod turns the flow and the Continue/Load
gate on by itself, session 1). The server is always the owned keys server (`identity=keys`, the host's key is the owner,
as a launcher-hosted group has it), the friends preset with `story_save=on` and `cargo=on` set explicitly. `auto_continue`
is off and `auto_load` empty, so both copies stop on the title menu (page 8 `TitleMenu`). Every Continue is pressed
through `pad.script` (`ENTER` on the first row), never the lab `titleload` verb, which is a mod-initiated load and passes
the detour through the thread-local Bypass.

Every mode first requires `default_config_sN` (story_shared true, no title_flow key in the written config; only
`title_flow_newgame_lab` in the lab New Game modes), `title_flow_on_sN` (`TITLEFLOW on: shared-story title flow (session 1,
apply on)`), `gate_installed_sN` (`TITLEFLOW Continue/Load gate detour installed`), `host_is_leader` (`leader=1` in the
host's `titleflow status`) and `guest_owner_seen` (`owner_seen=1` in the guest's).

**Default run (no env): the automatic flow, no lab verb.** The guest presses Continue while the host is on the title too:
refused (`TITLEFLOW refused title load slot 15 255: waiting for the host to release Continue/Load`:
`guest_continue_refused`, `refusal_is_continue_slot`, `refusal_waits_for_leader`) and it stays on the title. The HOST then
presses Continue itself: the host logs `TITLEFLOW the host loads slot 15 255: the guests are released (nonce N, their games
continue too)` (`host_release_logged`, `host_release_is_continue_slot`, `host_continue_not_refused`), the guest logs
`TITLEFLOW synchronized load nonce N slot 15 255: asked the game to load` with the same nonce (`guest_synchronized_load`,
`guest_load_is_continue_slot`, `release_nonce_matches`), and both copies reach `UI state: gameplay ... world=1`
(`in_world_s0`, `in_world_s1`).

**`TITLEFLOW_RELEASE=lab-continue` / `lab-any`** (renamed from `continue` / `any`; the old names are refused) keep the lab-verb
scenario: the host sends `titleflow gate` (`guest_hears_gate`: `directive=gate_load#N`), the guest's Continue is refused,
then `titleflow allow continue` makes the guest's coordinator log the synchronized load and reach the world
(`guest_release_load`, `guest_in_world_after_allow`). `lab-any` sends `titleflow allow any` and presses Continue a second
time through `pad.script`, so the game's own call is what the gate lets through and no synchronized load is triggered.

**`TITLEFLOW_NEWGAME_TOGETHER=1`** (never together with `TITLEFLOW_NEWGAME`, `..._DIRECT` or `..._PAIRED`; it arms the same
title-instance observation) is the automatic synchronized New Game, with no lab verb and nothing started by the mod. The
host walks its own native panels (the staged, fail-closed walk below) and accepts with the native Enter, with the same
accept and world evidence as `TITLEFLOW_NEWGAME=1` (`newgame_accept`, `newgame_same_instance`, `newgame_lock_seen`,
`newgame_world`, ...). It then must log `TITLEFLOW the host started a New Game: the guests' Continue/Load is held (nonce N) so
they start New Game too` (`host_newgame_logged`); the guest's status shows `directive=start_newgame#N(`
(`guest_hears_newgame`) and its log `TITLEFLOW host started synchronized New Game (nonce N difficulty D); Continue/Load
gated: start New Game too (or ready, or the host cancels)` (`guest_newgame_line`, `guest_newgame_nonce_matches`) while it has
accepted nothing (`guest_not_started_by_host`). A guest pad Continue is refused with `... slot 15 255: synchronized New Game
is active` and the guest stays on the title (`guest_continue_refused_newgame`, `refusal_newgame_is_continue_slot`,
`refusal_newgame_reason`, `guest_not_in_world_after_newgame_refusal`, `guest_still_on_title_after_newgame_refusal`). The guest
then walks its own native panels (a second staged walk, prefix `guest_newgame`) and accepts with its native Enter, with its
own `guest_newgame_accept` / `guest_newgame_world` evidence; `no_mod_started_newgame` (no `TITLEFLOW direct dispatched` in
either log) and both observations disarmed close the run.

`TITLEFLOW_NEWGAME=1` is the opt-in native New Game observation mode: both copies arm `titleflow observe on`, then s0
walks the game's own New Game panels through `pad.script` **one input at a time**, reading the actual UI state (page,
focused row and text, open dialog) after every input and sending the next only when the screen is the next stage of the
static panel path: title row -> "start a new game?" dialog -> its OK -> difficulty list -> difficulty accept -> the
difficulty's confirm OK -> text-size list -> text-size accept. That is five ENTERs after the DOWN (the row and four
more); the four-press run did not observe native accept. The order is the partner's `NgtTitleStep` and OpenStrand's pinned
`0x327B4A0/0x327A370/0x327B0D0/0x3279DA0/0x3279DD0` path. `TITLEFLOW_NEWGAME_ROW` selects the row; a dialog focused on
Cancel/No is moved with `TITLEFLOW_NEWGAME_DIALOG_KEY` (default LEFT, bounded by `TITLEFLOW_NEWGAME_DIALOG_TRIES`). An
unknown stage or dialog focus fails closed before the next input, and `newgame_last_observation`/`newgame_last_status`
keep the last screen and status on a timeout. It requires `ng_accept=1 ng_start_type=1` on s0 with `ng_accept_this`
equal to the title instance read before the press and `ng_same_instance=1`, the input lock the accept takes
(`ng_lock_seen=1`, latched by the mod's opt-in observation callback while the title is up so it is still reported
after the world starts), then `ng_world=1 ng_flow_ms=...` when the flow end starts the world; the guest presses nothing,
must report `ng_accept=0` and stays on the title; both disarm. `TITLEFLOW_NEWGAME_PREFLIGHT=1` reads the read-only
adapter line at the text-size panel and requires the documented pre-accept state: start type `-1` (the pinned
constructor/page-init sentinel), a Normal/coordinated difficulty byte, nonzero cue and fade-callback pointers, and a
known-clear input lock. The separate `ng_lock_seen` latch is historical evidence and is not treated as a started flow.
The row and panel order are static RE only (not run live); the default and lab scenarios never call the lab `titleflow
newgame`/`ready` verbs. `TITLEFLOW_NEWGAME_DIRECT=1` is the unready single-host control (only the host's last Enter is
replaced; the guest stays on the title). `TITLEFLOW_NEWGAME_PAIRED=1` (never together with `..._DIRECT`) is the
paired acceptance: both copies walk to their own text-size panel at the same difficulty byte, the host leader directs
`titleflow newgame DIFF`, the unready guest's first `titleflow direct N` is refused `local_not_ready` without
spending its one-shot proof, the guest readies explicitly for that nonce, and each copy then spends one bounded
`titleflow direct N` (a second same-nonce call is refused). Each copy's own status must report its accept instance,
start type, input lock and world. After both calls, the shared observed first-run driver (`titleflow_ui.py`) leaves
one key on each pinned screen it reads, re-sending it a bounded number of times while the same pinned page is still
observed (a key the game did not take is not a stuck page): Screen Brightness row (page 14) -> its Confirm panel ->
birthday month "1|1" -> birthday day "1|1" -> "Is this your birthday?" -> the DOOMS text (page 11). No first-run
page opens a common dialog (`dialog=none` throughout); the focused Confirm is a panel, so ENTER is the only later
input. The exit the game actually shows is its opening cutscene (`UI state: cutscene flags=Cutscene+Movie ...
world=1`, the intro with the "Rope"/"Stick" subtitle), not a gameplay UI, so the run proves that state on both copies
and records which read was observed in `newgame_paired_reached_state_sN` (`gameplay` or `cutscene`). A screen that
is not pinned stops the walk before the next input and is reported with its UI line and reason.
The final title-panel input is the lab call. Automatic and release dispatch stay off.
The pure reader/classifier is
`tools/dskit/kit/titleflow_ui.py`. Tests: `tests/test_titleflow_smoke.py` checks the `--dry` plan (default, the lab
releases, `TITLEFLOW_NEWGAME_TOGETHER=1`, `TITLEFLOW_NEWGAME=1` with the stage list, and the paired plan), the reader, and
runs the scenarios in `tests/bsmoke_fake.py` (the fake reacts to the host's pad Continue with the release lines and to the
host's native New Game with the guest's directive and refusal), with mutants for the title state, the detour install, the
flow-on line, a stale title_flow key in the config, the owner, the refusal (its reason and slot), the host release line and
nonce, the guest's synchronized load, the world entry on either copy, the guest's Continue not refused (or refused for the
wrong reason) during the host's New Game, a New Game started by the mod, the server rules, a failed standard ending, an unknown New Game stage (no further input), an
unknown dialog focus, and the New Game accept, instance, input lock and world evidence; the paired mutants are a
mismatched panel difficulty, an unready guest that dispatches anyway, a guest that never readies and a slot without its
world.

## Named-save startup, logo skip and room wake: titleboot

Separate B9/B10 acceptance for `auto_load`, `skip_logos` and `roomwake`
([title-flow.md](../../../docs/reference/features/title-flow.md)), independent of synchronized New Game and
`titleflow_smoke.py`: both copies write no `title_flow*` or `story_shared` key (the mod's default, as in a solo game or
a group of own stories) and `auto_continue` off; `title_flow_default_off_s0/s1` check that neither log says
`TITLEFLOW on:` or installs the Continue/Load gate.

Both disposable copies receive the same two-checkpoint baseline (`TITLEBOOT_BASELINE`, default
`full --only autosave6,manualsave0`), where `autosave6` (type 4, slot 6, `(-439.58, 264.16, 136.52)`) is newer than
`manualsave0` (type 1, slot 0, `(1052.25, 410.97, 143.63)`). Copy 0 configures `auto_load="1 0"` with `skip_logos` on;
copy 1 configures `auto_load="4 6"` with `skip_logos` off (the apply-off control).

- **Named-save startup (`named_save`)**: verifies on both copies that `auto_load` logs its exact pinned
  `ESaveGameType` and slot without `ignored`, logs native acceptance (`TITLE auto_load: asked the game to load the
  save`), reaches `UI state: gameplay ... world=1`, and lands at the checkpoint's pinned process-read coordinates
  (`puppet.cargo muleat 1`) far from the other checkpoint's place.
- **Boot-logo skip (`logo_skip`)** requires the native skip receipt on copy 0 and its absence on the apply-off copy.
  The startup traces record the splash page on either copy, since the page can appear briefly before its first update.
- **Private-room wake (`room_wake`)**: reuses `bosses_smoke.py`'s normal terminal room-entry pad staging on copy 1
  (`autosave6`) to reach settled `PrivateRoom+StayPrivateRoom` twice, then runs read-only `puppet.cargo roomexit_state`.
  That read now includes the exact wake record: the same `0x2c57350` lookup `0x33ca730` uses (id hash `M+0x572e28`
  first, construction list `M+0x56a260` only on a miss), the returned object's own id, the record's `+0xa8` wake bit,
  and the private-room flow mode 1 record (`*(GF+0x10)+8`) with its `+0x14` active bit. `roomwake ID` requires a
  pinned `TITLEBOOT_ROOM_ID` matching the live `P+0xfeb0` facility, the exact record found with a readable wake bit,
  and a call that can change something:
  either the bit is clear or mode 1 is inactive. An already-awake bit plus an active mode is the settled room's normal
  state; `0x3411c30` returns at once there, so the call would be idempotent. The smoke records that exact missing
  prerequisite (the correct live state is before the room mode starts; an area change is still needed, B3), makes no
  write, and ends skipped. When allowed, it requires `ROOM roomwake ID: called` and a real side effect: wake bit
  0 -> 1, mode 1 inactive -> active, leaving the room with a flow/listener transition, or settled open-world gameplay.
  Unchanged already-awake state is never accepted as a wake.

Switches: `TITLEBOOT_PARTS` (`named_save,logo_skip,room_wake`), `TITLEBOOT_BASELINE`, `TITLEBOOT_SAVE_S0`,
`TITLEBOOT_SAVE_S1`, `TITLEBOOT_SAVE_CHECK`, `TITLEBOOT_ROOM_ID`, `TITLEBOOT_ROOM_ENTRY`, `TITLEBOOT_ROOM_SUB`,
`TITLEBOOT_WAITUI`, `TITLEBOOT_SKIP_TRIES`, `TITLEBOOT_WORLD_SECONDS`, `TITLEBOOT_ROOM_SECONDS`,
`TITLEBOOT_WAKE_SECONDS`, `TITLEBOOT_PLACE_RADIUS_M`, `TITLEBOOT_PLACE_HEIGHT_M`. Test: `tests/test_titleboot_smoke.py`
(the `--dry` plan, registration, config-key guard, pure parsers/judges, fake two-copy scenarios and mutants).

## Order gate: ordergate

B8 acceptance for the order gate and the wide lock ([order-gate.md](../../../docs/reference/features/order-gate.md)). It
uses the C1 checkpoint and order key: `story-20-order14-split` (copy 1 from its `-s1` save) and the
`story-22-order14-friends-done` server world. The shared story order under way is native mission 120 (`0x78`), display
order 14, at Port Knot City. Both copies run `order_gate`, `share_story_cases`, `case_ledger`, `group_orders` and
`cutscene_follow`; the server is the friends preset with `cargo=on`.

The default run (`ORDERGATE_APPLY=on`) reuses the titleflow recipe for the load refusal: both copies stop on the title
(`auto_continue` off, `auto_load` empty) with `title_flow_apply`; the host sends `titleflow gate`, the guest's ordinary
Continue is pressed through `pad.script` and refused (`TITLEFLOW refused title load slot 15 255 ...`), the host sends
`titleflow allow continue`, and both copies enter the world with their own saves. In the world, the holder rule makes one
copy log `ORDERGATE claimed order 120` and the other `ORDERGATE order 120 is held by NAME: this game follows`; the
follower's `GET /coop/events` view is checked for the claim event when it answers. Expiration stops the holder by its
recorded identity only (`ds.py stop`); after the 40 s claim lease (`ClaimKeepSeconds`) the follower logs
`ORDERGATE claimed order 120` itself. `ORDERGATE_RELEASE=giveup` instead gives the order up from the holder through the
game's own fail request (`puppet.cargo order <mission+2e9>`): the holder logs `ORDERGATE let go of order 120` and the
follower claims at once. The order table is read with the read-only `ordertimers_read.py`.

The wide lock is tested in a dedicated mode (`ORDERGATE_MODE=wide`) rather than on the C1 checkpoint (which has no
followed-cutscene trigger). `ORDERGATE_MODE=wide` defaults to `story-25-order15-done` (Order 15 done, mission 130 not
started) on a friends server with `story_save=on`, `cargo=on` and `cutscene_skip=players` (`ORDERGATE_CUTSCENE_RULE`,
never `each`), and reuses `story-recipes.json`'s `order16` recipe through `storysteps.py`:

- **Preflight guard (read-only):** both copies report `ORDERGATE on`, `CUTFOLLOW on`, `puppet.cargo ordergate status`
  (checking `installed=1|0` and configured `wide_s`), `ordertimers_read.py` (baseline category 0/1 story orders) and
  `objectives.py --json` (`ldfp_00120_start=1`, `ldfp_00120_success=1`, `ldfp_00130_demo_finished_Cs02s03300=0`,
  `ldfn_00130_demo_playing_Cs02s03300_trigger_once=0`). A missing baseline exits 2 before launch; a precondition mismatch
  stops before staging and records a guarded skip naming the exact checkpoint state needed.
- **Follower staging and wide-lock lifecycle:** the `order16` recipe holds the follower at the DP 107 arrival to stream
  scenes, places the follower 27 m outside the trigger volume and walks the leader into `cs02_s03300`. The smoke checks
  that the follower's own `trigger_once` stays 0, `CUTFOLLOW` starts `cs02_s03300` on the follower and ends it through
  the one exact local completion fact (`ldfp_00130_demo_finished_Cs02s03300`, GUID
  `def01188-4317-4648-aef4-4b0d10d6bc07`, read only from the FactDatabase): a false sample before the local follow
  starts, then a true in the same area and with the same GUID, while the follower's UI still says
  `Cutscene+BossBattle`. It checks the leader never opens a wide lock, and the follower logs
  `ORDERGATE wide lock opened for <N> s after followed cutscene ...` and `ORDERGATE wide lock closed (...)`.
- **Native story-order call (`ORDERGATE_APPLY=on` vs `off`):** with apply on, a native `0x1433B80A0`/`0x1433B82D0`
  story-order call inside the window must log `ORDERGATE refused start|success of order M: the wide lock after a
  followed cutscene`, increment `wide_refused` in `ordergate status`, and leave the order unchanged while locked; a
  story-order transition slipping past the lock fails the run. With apply off, detours are absent (`installed=0`), zero
  refusals may appear, the same exact completion fact must open the wide-lock state (`detours off` in the line), and
  native order-table transitions prove unblocked passage (the explicit apply-off control). When zero native story-order
  calls fire during the wide window, the smoke never fakes a call or uses `Bypass`: it records full read-only
  diagnostics and ends with `outcome: skipped` naming the exact checkpoint state needed.

In default `lease` mode, `ORDERGATE_APPLY=off` launches the C1 copies with `order_gate` on and `order_gate_apply` off.
Both must log `ORDERGATE on: story order claims are said and counted (the detours are off: order_gate_apply)`, claims
are still said and counted, and no refusal line can exist because no detour is installed.

Switches: `ORDERGATE_MODE` (`lease`/`wide`), `ORDERGATE_APPLY` (`on`/`off`), `ORDERGATE_RELEASE` (`expiry`/`giveup`),
`ORDERGATE_RECIPE` (default `order16`), `ORDERGATE_CUTSCENE_RULE` (`players`/`all`/`majority`/`host`),
`ORDERGATE_LEADER_SLOT` (`0`/`1`), `ORDERGATE_WIDE_SKIP` (`1`/`0`), `ORDERGATE_WIDE_OBSERVE_S`,
`ORDERGATE_EXPECT_NATIVE_MISSION`, `ORDERGATE_MISSION`, `ORDERGATE_DISPLAY`, `ORDERGATE_BASELINE`, `ORDERGATE_WORLD`,
`ORDERGATE_PER_SLOT`, `ORDERGATE_WIDE_S`, `ORDERGATE_TITLE_WAIT_S`, `ORDERGATE_WORLD_WAIT_S`, `ORDERGATE_CLAIM_WAIT_S`,
`ORDERGATE_EXPIRY_WAIT_S`. Test: `tests/test_ordergate_smoke.py` (the `--dry` plans, parsers, fake two-copy lease and
wide scenarios and mutants).

### Watching checks (`ORDERGATE_MODE=wide ORDERGATE_WATCH=fade|move|room`)

The same checkpoint and recipe, with `cutscene_watch` `near`; backlog units `cutwatch-fade`, `cutwatch-move`, `cutwatch-room`. Switches:
`ORDERGATE_WATCH_METRES` (`cutscene_watch_metres`, default the mod's 120), `ORDERGATE_FADE_HOLD` (seconds, default 12),
`ORDERGATE_MOVE_AT` (`x,y,z`). Test: `tests/test_cutwatch_smoke.py`.

- **`fade`** (no cutscene): on the follower `puppet.cargo cutwatch fade`, then `cutwatch fade hold N`, which makes the player view read as down
  for N s so the fade in must wait. Passes when the `MOVEFADE state` lines reach black (1 or 2) and the last one is `0 (none)`, a
  `FadeInScreen` line follows, no `NOT faded in` or `unavailable` line appears and, with the hold, the `still black ... waits` line is there and
  the fade in comes after the hold. Disproved by a state that stays 2, a missing `FadeInScreen`, or `MOVEFADE unavailable` (a pin differs).
- **`move`**: the follower waits at `ORDERGATE_MOVE_AT` (default Capital Knot City's delivery base from `data/story/places.txt`, area 100, height the game's own, 3.6 km from the trigger) instead of 27 m, with `cutscene_watch_metres` 0 (no limit). Passes on
  `CUTFOLLOW Sam is moved to the cutscene`, then `MOVEFADE cover ... (a friend's cutscene)`, the states back to `0 (none)`, and `the cutscene ...
  began here`. When the follower started by its play fact instead (the scene was loaded there) the run is a skip that says so: move it farther.
- **`room`**: the follower enters its private room, then the leader walks into the trigger. Passes on `CUTWATCH move guard on: this game is in
  its private room` with no `Sam is moved`, no `MOVEFADE cover` and no cutscene begun in the follower. Leaving the room is not driven (the lab's
  direct exit crashed the game); the 10 s after it is covered by `mod/cutwatch_test.cpp`.

## Setting match: settingmatch

B10 acceptance for the group's difficulty match and a bounded subtitle observe-only capture
([setting-match.md](../../../docs/reference/features/setting-match.md), [subtitle-relay.md](../../../docs/reference/features/subtitle-relay.md)).
By default both copies load one test save normally (`auto_continue`) on one loopback server with friends rules,
`setting_match` and `subtitle_relay` on, `subtitle_relay_apply` off. The default run drives no menu and needs two saves
whose native difficulty already differs; it never falls back to a memory write or a guessed pad sequence. Two guarded
routes are opt-in and cold-only:

- `SETTINGMATCH_STAGE=newgame` boots both copies to the title (`auto_continue` off, `auto_load` empty) and walks the
  game's own New Game panels one observed input at a time (`titleflow_ui.py`): title row -> start dialog -> difficulty
  list -> difficulty confirm -> text-size -> native accept. The focused difficulty option must be exactly the target
  label; the default targets are Normal (2) on s0 and Hard (3) on s1 (`SETTINGMATCH_NEWGAME_TARGET_S0`/`_S1`). Moves are
  bounded and re-observed, an unpinned axis is retried once on the other axis with the same exact-label rule, and the
  target must be focused once more immediately before the accept. After the accept the same shared observed driver as
  the titleflow paired smoke leaves one key on each pinned first-run screen: Screen Brightness -> its Confirm ->
  birthday month/day "1|1" -> "Is this your birthday?" -> the DOOMS text, then the opening cutscene. A key that
  produced no change while the same pinned page is still observed is re-sent a bounded number of times inside the
  step budget: the first setup page can be drawn before the game takes the native accept's input, and the live
  native-accept run dropped exactly that first DOWN. The positive world read is gameplay (world=1, no
  Setup/SystemPause) or that cutscene, recorded in `stage_newgame_reached_state_sN`. `settingmatch_read.py` must then
  read the profile difficulty the native accept wrote, equal to the label and from the profile source; the normal
  different-value warning and token-authenticated event checks run on those actual values. Any unpinned layout,
  unmoved or wrapping list,
  missing text-size panel, unpinned first-run screen or mismatched read is a documented skip with the observed UI lines
  and exact reason.
  Its default baseline is `ep1`; the run does not require `both_shown`.
- `SETTINGMATCH_STAGE=ui` changes one disposable copy through the game's own exact `System` -> `Options` ->
  `Game Settings` -> `Game Difficulty` labels and a safe confirm, then re-reads both copies; every missing label,
  dialog or profile readback is a documented skip. This route is not yet live-verified to change the real profile
  difficulty; a run that cannot do so records a skip, never a pass.

The native difficulty is read from each process by `settingmatch_read.py`, read-only, through the same two paths the
mod uses: the forced override at `[0x147BF83C0]+0x614/+0x615`, else the profile byte table at `[0x147BE6A48]+0x300`
and byte 6 (an out-of-range byte reads as 2, as the mod does). The run reports the value and its source for each copy.

- `SETTINGMATCH_MODE=auto` (default) runs **different** when the reads differ and **same** when they are equal.
  `different` and `same` pin the mode; a run whose reads cannot satisfy it ends as a documented skip naming the exact
  missing proof.
- **different**: each log must contain `SETTINGS setting 1 differs in the group (here N): NAME=M (a warning only:
  nobody is refused)` naming the other copy and its value, with `N` the copy's own value. Each `GET /coop/events`
  answer (the copy's own notice token) must carry the other player's fresh `setting` event: kind `setting`, key 1,
  the other value, that player's party and display name, `own` false, age within `SETTINGMATCH_FRESH_S`.
- **same**: both games still relay their `setting` events and each receives the other's fresh event, but neither log
  may contain a `SETTINGS ... differs` line for `SETTINGMATCH_SAME_WAIT_S`.
- **No gameplay mutation by the feature**: the difficulty and its whole read source (`forced`/`profile` raw fields) are
  read again after the observation and must be identical; no `SETTINGS` refusal may exist; both games stay alive; the
  standard ending compares the real saves and verifies both copies. The feature itself only reads memory and posts
  events.

The default baseline is `ep3-28h` (equal difficulty, both copies side by side so `both_shown` is required). A different-value run needs two saves whose
native difficulty differs: `SETTINGMATCH_SAVE='NAME --per-slot'` and, when known, `SETTINGMATCH_DIFFICULTY_S0`/
`SETTINGMATCH_DIFFICULTY_S1` pin the expected values; a mismatch skips instead of writing anything. The opt-in New Game
route defaults to `ep1` and does not require `both_shown`; its targets are pinned with
`SETTINGMATCH_NEWGAME_TARGET_S0`/`_S1` (they must differ).

The subtitle stage (`SETTINGMATCH_SUBTITLE=observe`, default; `off` omits it) waits `SETTINGMATCH_SUBTITLE_WAIT_S` for
any native cutscene or talk the loaded save plays. With apply off, the receiver logs
`SUBRELAY would show (subtitle_relay_apply is off): TEXT` and no `SUBRELAY NAME shown: TEXT`; the report keeps the
server's `subtitle` show events, the would-show lines, the shown lines and the exact gap (captured native lines minus
replayed lines, zero). No native subtitle is captured: the item skips with that exact proof. The stage drives no story
path, opens no room and records no movie fact.

Switches: `SETTINGMATCH_MODE` (`auto`/`different`/`same`), `SETTINGMATCH_SAVE`, `SETTINGMATCH_DIFFICULTY_S0`,
`SETTINGMATCH_DIFFICULTY_S1`, `SETTINGMATCH_SUBTITLE` (`observe`/`off`), `SETTINGMATCH_STAGE` (`off`/`ui`/`newgame`),
`SETTINGMATCH_STAGE_SLOT`, `SETTINGMATCH_STAGE_ROUTE` (`cuff`/`pause`), `SETTINGMATCH_STAGE_HORIZONTAL`
(`keyboard`/`dpad`), `SETTINGMATCH_STAGE_TARGET`, `SETTINGMATCH_STAGE_STEP_S`, `SETTINGMATCH_STAGE_SCAN_MAX`,
`SETTINGMATCH_NEWGAME_TARGET_S0`/`_S1`, `SETTINGMATCH_WORLD_WAIT_S`, `SETTINGMATCH_READ_WAIT_S`,
`SETTINGMATCH_WARN_WAIT_S`, `SETTINGMATCH_SAME_WAIT_S`, `SETTINGMATCH_SUBTITLE_WAIT_S`, `SETTINGMATCH_FRESH_S`.
Tests: `tests/test_settingmatch_smoke.py` (the default `--dry` plan, parsers, read-only difficulty decoder, the fake
two-copy run and mutants) and `tests/test_settingmatch_ui.py` (the guarded UI/New Game plans, fake walks and
fail-closed mutants).

## Native garage: garagenative

The one-copy native-garage acceptance (F5). It is cold and disposable: one copy, `s0`, on `ep3-28h`, with no server,
and it never runs on a warm session. Its recipe is `kit/garage_native.py`; the before/after receipts are
`kit/garage_accept.py`'s read-only parking-manager and census reads.

```sh
dskit smoke garagenative example --dry       # game-free plan
dskit smoke garagenative TAG                 # discovery: records the Vehicle rows, ends as a documented skip
GARAGE_NATIVE_STORE_LABEL='<row>' GARAGE_NATIVE_RETRIEVE_LABEL='<row>' dskit smoke garagenative TAG
```

The first live run has no pinned Vehicle row labels. With no `GARAGE_NATIVE_STORE_LABEL` the smoke walks to the
confirmed Lake Knot terminal stance, opens the terminal's exact `Garage` row and the `Vehicle` sub-page, and scrolls a
bounded number of rows without pressing ENTER. The focused rows (their exact shown text) are written to
`discovery.vehicle_rows` in the report, the two stages are recorded as `live.skip`, and `live_verified` stays false.
Read those rows and rerun with the exact store row, and with the retrieve row once the vehicle is stored. The optional
`GARAGE_NATIVE_STORE_CONFIRM` and `GARAGE_NATIVE_RETRIEVE_CONFIRM` name a confirmation dialog by its exact name, focus
id or whole text node; an unmatched dialog is cancelled with ESC, never confirmed.

A labeled run stores then retrieves and passes only when both `store_pass` and `retrieve_pass` hold and
`acceptance_pass` names the same exact truck in both receipts; a residual garage state, an unreadable capture or a
missing census is a skip or unknown, never a pass. The native store export `0x2d6eea0` is evidence only and is never
called. The ending is the standard one: stop by identity, restore `mod.json`, compare the real saves (a warning only),
verify `s0` and put it back on `ep1`. Tests: `tests/test_garagenative_smoke.py` (the `--dry` plan and a fake live
driving discovery, store/retrieve pass and both failures) plus `tests/test_garage_native.py` for the recipe itself.

## Backlog smokes and the live-proof backlog

Fifteen smokes cover live-test features that had none, all on `group_live.Live` (two copies, `ep3-28h`; `BACKLOG_SMOKES` in
`feature_smoke.py`; each docstring lists its unconfirmed assumptions): `groupscan`, `groupfootpaths`, `groupvoidouts`,
`grouptogether`, `travel` (server `identity=keys`, `travel=everyone` and `travel_cases=1000`; tickets as player keys), `buildsocial`, `playermap`
(with stand-ins, `PLAYERMAP_CROWD`), `playerhud`, `playerstats`, `routepub`, `serverrules` and `dashboard` (owner key in a
private folder), `bugmarks` (`diag_report.py --align`), `playerkeys` (`identity=keys`; it cannot make the game ask to sign
in again) and `crowd` (many players: two copies plus stand-ins). Tests: `tests/test_bsmoke_{A..E}.py` run each smoke script
in `tests/bsmoke_fake.py`'s fake game and server (a passing world and mutants that must fail) and check `--dry`.

Features with no smoke here need other machines, fresh installations or a player build: other homes, linked servers over
a real network, setup, rename and move, copying saves and the crash recorder.

`kit/backlog.json` maps each feature of the mod repository's `docs/status/features.toml` whose `next` is `live-test` to the
smokes and probes that prove it; `dskit backlog TAG` runs them in one unattended batch.

```sh
dskit backlog --dry                    # the plan and the estimated time; no session, no game, no lock, no build
dskit backlog --list [--only REGEX]    # the mapping, one feature a line
dskit backlog check [--features FILE]  # backlog.json against dskit's SMOKE table and the mod's features.toml
dskit backlog [--only REGEX] [--no-deploy] TAG   # the batch: build once, deploy once, then the units
```

- **The map** (per feature id in `backlog.json`): `smokes` (units: a `dskit smoke` name, `probe:NAME`, or a key of the
  file's `units`, a smoke with environment or arguments, for example `jobs-arena` is `JOBS_PARTS=arena dskit smoke jobs`),
  `why`, `setup`, `two_pcs`, `proxy`, `related` and `missing`. `smokes: []` means no regression proves the feature and
  `missing` names what to write. For a feature that has smokes, `missing` says what they still do not cover: a pass means the
  mapped smokes passed, not that the whole `test` text of the feature was done. `related` lists smokes of a prerequisite
  (shown, never run). `two_pcs: true` means the open check needs different homes, real internet, linked servers on two
  PCs, a fresh PC or three or more real games; such features are `NOT RUN` in a batch on one PC. `proxy: true` marks a
  one-PC stand-in whose pass is not the two-PC proof. A new live-test feature needs an entry (`backlog check` and the kit
  test refuse a gap, or an entry whose feature is no live-test one any more); a new smoke goes into `smokes` of the features
  it proves.
- **The run**: the distinct units of the selected features, each once (a unit two features share runs once), one after
  another, as `dskit smoke NAME TAG-UNIT` or `dskit probe NAME TAG-UNIT` (`TAG` at most 10 characters). `dskit backlog` builds
  first, takes the live lock once for the whole batch (a unit's own `dskit` call finds `DSKIT_LOCKED`), deploys once
  (`TAG-dep`), then runs the units; `--no-deploy` skips the deploy. One failing, crashing, refused (exit 2) or busy (exit 3)
  unit never stops the batch. A unit that hangs is killed (its process group) at its limit (smoke 4500 s, matrix 8400 s).
  SIGTERM or Ctrl-C writes the report so far and leaves the rest `NOT RUN`. A failed deploy leaves every unit `NOT RUN`. A tag
  is used once (an existing `backlog-TAG.json` refuses the run).
- **The report**: `<evidence>/backlog-TAG.json` and `.md`, rewritten after every unit. Per feature: PASS (every unit
  passed; the note says what is not covered), FAIL (a unit failed or crashed) or NOT RUN (no smoke, two PCs needed, a unit
  refused or busy, the batch stopped) with the reason. Per unit: status, seconds, command, exit code, its smoke report
  (`smoke-TAG-UNIT-NAME.json`) and the output log `backlog-TAG-UNIT.log`. Exit 0 only when every selected feature is PASS, 1
  for any FAIL or NOT RUN, 2 when refused before anything ran, 130 when interrupted.
- **`--dry`** prints the units in order with the estimated seconds and where the number comes from (the `seconds` of the
  newest report of that smoke in the evidence, or an earlier backlog run, else a default: 900 s one copy, 1500 s two
  copies, 2400 s the matrix), the features `NOT RUN` and why, and the total.
- **Tests**: `tests/test_backlog.py` (fake dskit, fake smokes: failures, crash, hang, busy, refusal, deploy failure,
  interrupt, the map against dskit and `features.toml`) with mutants (every exit passes, one passing unit passes a feature,
  stop at the first failure, reports only at the end, no timeout, no dedup, two-PC features run anyway).
