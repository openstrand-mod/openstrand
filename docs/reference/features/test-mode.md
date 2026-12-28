# Test mode

Material crates and full gauges for alpha testers. Engineering reference. Paths are relative to the repository root; a
file name without a folder is in `mod/`. The server side: [Presets and
settings](../../hosting/server-rules.md#presets-and-settings). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: `test_mode` (off by default).

A sandbox for alpha testers: material crates on a key; blood, stamina and the porter's battery kept full, each switched in the game with F3. The config's one nested object:

```json
"test_mode":{"materials":85,"stamina":true,"blood":true,"battery":true}
```

| Switch | Default (when `test_mode` is there) | What it does |
|---|---|---|
| `materials` | 85 (U) | the virtual-key code that drops a set of material crates; 0: none. |
| `stamina`, `blood` | true | the gauge kept at its maximum. These three are where the game starts: F3 changes them for the session |
| `battery` | true | the porter's own battery kept at its maximum; a vehicle's is not (below) |

- **`materials`**: Refused: the mod's own keys (F1, F2, Tab, B, L, `passenger_key`), the mouse buttons,
  Escape, Enter, Shift, Ctrl and Alt. Requires `puppet_probe` (the game's cargo calls)

`test_mode` absent: off. Present, even `{}`: on, with every switch at its default. Requires the game provider and
`game_thread`. Unknown or repeated switches, strings and anything nested deeper are refused. The launcher writes
`"test_mode":{}` from the group server's rules ([Server policy](../../hosting/server-rules.md), `test_mode`) or, for solo games, from the player's Settings box "Test mode (alpha)" (`launcher/README.md`).

**Materials.** One press asks the game for one crate of each material it has a hash for, with
`CreateBaggage(hash, transform)` on the game thread, as the lab command `puppet.cargo` does: a row across the porter's
back, two metres behind them, 1.2 m apart, half a metre up, upright (`testmode.h` `places`). At most one set every 5 s,
and at most 20 of this player's crates on the ground: a crate counts from its request until 10 s pass without its
record showing up, and then while a record of its item lies in the world within 2 m of where it was last seen (one
record counts for one crate). A crate picked up (carried, location 2), used or gone stops counting. What lies there
is never removed to make room: the press is refused ("20 of your crates are on the ground already", also in the info
log). Of the six materials only resins has a known hash for this build (`game_offsets.md`, "Test mode: material
crates"); the log names the ones left out. In group play the crates are put down by this
porter like any other cargo, so they reach the others too.

**Blood, stamina and battery.** Ten times a second each switched-on gauge is set to its maximum when it is below it and
both read as sane floats (finite, maximum 0 < m <= 10^6, value >= 0): blood S+0xc0 of S+0xc4 and stamina S+0x110 of S+0x104
in the status component S = *(entity + 0x54e0), and the battery D+0x4810 of D+0x4814 in the component D = *(entity +
0x54c8) (`game_offsets.md`, "Blood, stamina and battery"). A stamina refill also raises its ceiling S+0x108 and a battery
refill clears D+0x47f8, as the game's own recoveries do. Only for the entity that is this porter
(`testmode::statusComponent`).

The mod writes the real values of blood, stamina and battery, not the status block at player + 0x2b0, which only
holds copies the game rewrites every frame.

**F3: the switches in the game.** F3 asks on a [question card](overlay.md#questions) (the game's common dialogue where the overlay cannot draw) with the three switches and what each is set to.
**Switch** changes the marked one, **Next** marks the next, **Close** or the back button leaves; the dialogue comes back after
each answer with the new state (`debugmenu.h`, `dialog.h`). It opens only with `test_mode` on (a group server's rule), in
the world, outside game events and when no other menu or dialogue is up. The choice lasts until the game closes. The
world goes on running while it is open. `mod_status` `test_mode` has `keep` (what is kept now), `battery_writes` and
`menu` (`ready`, `open`, `opens`, `switches`, `selected`). Live 2026-11-19: opened, every button and Esc.

**F7: the debug menu** (`debugmenu.h` `Panel`, `commands.h`; the full description and the inventory are in
[debug-menu.md](../debug-menu.md)). With config `debug_menu` (off by default; needs the game provider and
`game_thread`) or test mode, F7 (pad: both sticks) opens a list of categories (players and stand-ins, movement, cargo,
vehicles, enemies, bosses, structures, world, group features, server, diagnostics) and their actions on the common
telop, with a status line and a log. An action is a command for one of the mod's command files, posted to the shared
command path that every command handler now reads before its file (`Runtime::takeCommand`), so it runs the same code a
test driver's file does; a switch (test mode's gauges); or one of the mod's keys pressed after the menu closes. What the
mod cannot do yet (spawning MULEs, BTs, vehicles, cargo by kind, a chosen boss, time and weather) is listed and refused
with its reason. Most commands need `puppet_probe`; without it they say "off here". `puppet.menu` (lab) drives it;
`mod_status` has `debug_menu`. Tests: `debugmenu_test.cpp` (five mutants, the gate's among them) and
`test_testmode.py` `panel` in the fake world. Live once (2026-11-22); what failed there and is fixed is in the doc.

**The gate** (`testmode::refusal`) for every write and every set: the game thread (the feature ticks only from the
game-thread callback), the porter readable, no game event (cutscene, private room, the cargo menu's hand-back), their
state known, and neither down nor caught by BTs (`vitals.h`). The log says when it stops and starts again
(`TESTMODE gauges not kept: a game event runs`, `TESTMODE gauges kept full`).

**What it tells.** The mod log: `TESTMODE on: materials on U (no crate known yet for ...), stamina on, blood on,
battery: not kept full (...)`, `TESTMODE materials dropped: N crates, M of yours on the ground`, `TESTMODE materials
refused: <why>`. The info log (the same queue as the session notices, without needing `notices`): once, in the world,
"Test mode is on: unlimited stamina and blood; U drops material crates."; for each set "Test mode: materials dropped.".
`mod_status` has `test_mode` (`sets`, `crates`, `refused`, `on_ground`, `blood_writes`, `stamina_writes`, `gauges`).

**Left out** (cheap ones that are not known yet, or would need new writes): a vehicle's battery (the vehicle
resource's `+0x130` is the capacity setting, not the charge; the riding vehicle's current charge field is not known:
`game_offsets.md`, "Test mode"), cargo damage (record `+0x30` holds two floats that may be durability, unconfirmed), equipment wear,
timefall, weight and balance, build restrictions.

**Tests.** `testmode_test.cpp` (in `make -C mod game-thread-test`): where a set goes, one set every 5 s, the cap of 20
(a partial set at the cap, nothing at 20, a picked-up crate and one never made stop counting, one record for one
crate, another item or a far crate not their), the refill rule, the gate (each closed: nothing written), only this
porter's block, only the switched-on gauges; mutants `TESTMODE_SHARED_RECORD`, `TESTMODE_FORGET`, `TESTMODE_RATE`,
`TESTMODE_CAP`, `TESTMODE_ABOVE`, `TESTMODE_THREAD`, `TESTMODE_EVENT`, `TESTMODE_DEAD`, `TESTMODE_OWNER`. `unit.cpp`:
the config (defaults, every refused key, malformed objects, the requirements); mutants `CONFIG_TEST_KEYS`,
`CONFIG_TEST_DEFAULTS`, `CONFIG_TEST_NEEDS`. `test_testmode.py` (the fake world, `fake.so`): the gauges written on the
game thread, not in a game event, not while down or caught, again after; nothing without `test_mode`; the info-log
line once; U through the virtual pad asks for a set behind the porter, a second press within 5 s for nothing, one
after 5 s for a set, told each time; a crate taken stops counting. Its mutant builds `fake-testmode-event.so` and
`fake-testmode-rate.so` must fail.

## Live checklist

One test copy, `ep3-28h` baseline, a config with `game_thread`, `puppet_probe`, `virtual_pad` and `"test_mode":{}`:

1. In the world: the info log shows "Test mode is on: ..." once; the mod log has `TESTMODE on` and `TESTMODE gauges
   kept full`.
2. Sprint 20 s: read S+0x110 / S+0x104 from the process each second (the stamina gauge stays at its maximum; the HUD's
   stamina bar should not fall). Jump from about 12 m: blood stays full. Open the cargo menu, sit down to rest, enter a
   private room: `TESTMODE gauges not kept: a game event runs` while it lasts, nothing written (watch S+0xc0).
3. Let BTs catch the porter, or fall to death: `not kept` with the reason; after the respawn, `kept full` again.
4. `pad.script` `tap U`: a resins crate two metres behind them (`list 5 <stamp>` to `puppet.cargo` logs a record `item=0x782598d` there with
   state `0x107`); the info log says "Test mode: materials dropped."; a second tap within 5 s: `refused: one set every
   5 s`. Pick the crate up (E) and walk: `on_ground` in the status goes down.
5. The other five hashes: put a crate of each material from a terminal's storage on the ground (or find one), stand
   beside it and send `list 3 <stamp>` to `puppet.cargo`; note `item=0x...` per material (the largest crate size each),
   enter them in `testmode.cpp` `Materials` and `game_offsets.md`, "Test mode: material crates", rebuild, and repeat step
   4 (every hash must give that material's crate; a hash the game does not know is silently ignored).
6. Ride a vehicle: its charge is not touched (only the porter's own battery is).
