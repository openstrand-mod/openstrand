# A feature off when the game's functions do not match

Engineering reference. When a feature's game functions or pins do not match the running game build, the mod switches
that feature off with a warning and keeps running. This holds on every build the mod runs on (Steam, Epic, Xbox) and on
a game update the mod has not seen yet. The aim is that every feature is ported so none is off; this is the safety net
for the day a build changes under the mod. Code: `mod/featureoff.h`, `Runtime::startPart` and `Runtime::partOff`
(`mod/mod_runtime_network.cpp`), `Runtime::stopFeature` (`mod/mod_runtime_tick.cpp`).

## What refuses the whole mod (the core)

Only what nothing else can work without. `mod_init` still fails for these, and a launcher or proxy that requires the
mod still ends the game:

| Core part | Why nothing works without it |
|---|---|
| `discovery`: the executable's code hash and the six start-up signatures (`discovery.cpp`, `openSampler`) | Every read of the game (the porter's pose, the frame) is placed by them; an unknown build is not read at all |
| `dispatch`: the game-thread callback sites (`dispatch::validateSites`) | Every game call of every feature runs on the game thread through it |
| `presence`: the pose reader and the presence log | Every other player sees this porter from it |

Errors that are not about the build also still refuse, as before: a config the mod cannot read, a log it cannot create,
a challenge or job in the config that cannot be loaded, the relay socket.

## What goes off instead

The start-up builds the game calls in parts (`featureoff.h` `parts()`). A part whose code pins refuse (`codepins.h`:
"has no place in this game build", "differs from the pinned build", a signature that differs) is off:

- its calls stay empty (every user checks them), and the tick rows that use only it are skipped (`rows`);
- the features it serves (`keys`) and every feature declared under them on the status screen (the registry's parents in
  `modstatus.cpp`) are reported unavailable with the reason, when the player asked for them;
- the log says `FEATURE <name> off: <why>` once per name (`FEATURE others_bodies off: needs puppet` for a feature that
  follows a part); the line also goes to the player's diagnostic log;
- the status document lists them as `features_off` (name, why, what it follows), next to `health`.

| Part | Its calls | Features that go off |
|---|---|---|
| `puppet` | actor resource, create, place, remove | others_bodies (and others_gear under it); the lab puppet probe |
| `double` | the resident double's calls | others_bodies; tick rows cullQuiet, tickBodies, tickCarry, tickHeld |
| `cargo_create`, `cargo_give`, `cargo_delete` | the cargo calls | case_ledger (order_cargo, case_markers, share_world_cargo, world_cargo_veto, mule_cargo), group_handover (group_load) |
| `construct`, `part_toggle`, `unconstruct` | structure and body-part calls | lab lines only; a received structure is not cleared first |
| `game_event` | the game event read | none (the event flag is read the other way) |
| `continue` | continue-last-save | auto_continue (the "auto continue" tick row) |
| `body` | the own-body probe | lab only (tickBody) |
| `gear` | gear copies | others_gear |

Other players' bodies need both `puppet` and `double`; without either, no body is made.

Features that build their game calls later, on their first tick, already turned themselves off with a reason on the
status screen (`health.refuse` at their sites: chat, map, roster, fights, bosses...). A feature that throws during a tick
is stopped alone (`runFeature`); when its exception is a pin refusal it is now said as `FEATURE <name> off: <why>` and
reported as off for this build, not as an error.

## Group play

A player whose feature is off does not break the others. Presence (the core) still goes out, so the others see that
player as usual; what the feature would have sent is never sent, and what it would have received is ignored. For
example: with `others_bodies` off, that player does not see the others' characters, while they still see that player;
with `case_ledger` off, that player's cases are not shared and the server simply hears nothing from that game about them;
a vote such as a cutscene skip times out for that player as for one who does not vote. The server and the relay are not
told which features are off (the player's status screen and diagnostics are where it shows).

## Tests

- `make -C mod featureoff-test`: game-free (the core is only the core, pin refusals told from other errors, a part's
  dependents follow it, once per name, the Problems page shows it) and 3 mutants.
- `make -C mod feature-off-test`: the real mod in the fake world with `MOD_TEST_MISMATCH` naming the parts that refuse
  (`puppet,gear`: off with their features, the mod and its later features run; `double`: its tick rows are skipped, the
  puppet probe stays on; `dispatch`: the core still refuses), and 3 mutant builds.
