# Server rules and policy

How to configure an OpenStrand server's (`openstrand-server`) presets, policy settings, player choices, review queue,
withdrawal behaviour, player keys, kick/ban controls and object selection. For server hosts.

Exact HTTP calls, wire signatures and implementation invariants are in
[Server API and relay reference](../reference/server-api.md).

- [Core rule](#core-rule)
- [Presets and settings](#presets-and-settings)
- [Player choices](#player-choices)
- [Reviewing uploads](#reviewing-uploads)
- [Withdrawal and remnants](#withdrawal-and-remnants)
- [Removing a player's objects](#removing-a-players-objects)
- [Player keys](#player-keys)
- [Kick and ban](#kick-and-ban)
- [Which objects a game receives](#which-objects-a-game-receives)
- [Jobs](#jobs)
- [Shared story checkpoint](#shared-story-checkpoint)
- [Limits and gaps](#limits-and-gaps)

## Core rule

A player's save is their own. The server cannot stop anyone from building in their own world; it only decides what it
shares with other players. When a policy rule blocks sharing (`build` or `limit`), the server still answers the game's
upload normally and holds the object for its builder instead of returning an error. Only the hard cap of 4000 stored
objects per player refuses an upload (`403`).

Every object on a server falls into one of three categories for a player:

1. The player's own object built on this server.
2. Another player's object built on this server.
3. An imported object from a linked server (read-only here; this server can only drop it).

Every object stores its builder's player ID and display name at build time.

## Presets and settings

Set a preset when creating a new world, override individual settings at startup, or edit a stopped world file:

```sh
openstrand-server --port 8089 --data world.json [--policy friends|solo|public] [--policy-set KEY=VALUE]...
openstrand-server policy --data world.json [--preset friends|solo|public] [--set KEY=VALUE]...
```

- `--policy` sets the preset for a new world (default `friends`). An existing world file keeps its saved preset; if
  `--policy` names another, the server logs that it kept the saved one.
- `--policy-set` applies a single setting on every start and saves it to the world file.
- `openstrand-server policy` prints all settings (showing preset defaults where a setting differs). With `--preset` it resets
  all settings to that preset (creating the world file if missing); with `--set` it changes individual settings. Run
  offline commands only while no server has `world.json` open.
- A running server's policy can also be changed through the owner API (`POST .../coop/owner/policy`) or the launcher's
  **Server owner** window. A changed setting applies to uploads from then on; nothing stored changes its state.

| Setting | Allowed values | `friends` | `solo` | `public` |
|---|---|---|---|---|
| `join` | `invite`, `open` | `invite` | `invite` | `open` |
| `build` | `everyone`, `members`, `nobody` | `everyone` | `everyone` | `members` |
| `accept_offers` | `auto`, `review`, `never` | `auto` | `auto` | `review` |
| `limit` | `0..4000` (`0` = none) | `0` | `0` | `200` |
| `withdrawal` | `stay`, `go` | `go` | `go` | `stay` |
| `players` | `1..65536` | `65536` | `1` | `65536` |
| `player_rate` | `0..10000` requests/s (`0` = off) | `20` | `20` | `20` |
| `player_burst` | `1..100000` requests | `200` | `200` | `200` |
| `new_accounts` | `0..65536` (`0` = off) | `10` | `10` | `10` |
| `account_window` | `1..604800` s | `86400` | `86400` | `86400` |
| `story_save` | `off`, `on` | `on` | `off` | `off` |
| `group_story` | `off`, `owner`, `members`, `everyone` | `everyone` | `off` | `off` |
| `story_start` | `players`, `host_first`, `host_always`, `mine`, `ask` | `players` | `players` | `players` |
| `offer_builds` | `yes`, `no`, `ask` | `yes` | `yes` | `yes` |
| `offer_old` | `yes`, `no` | `no` | `no` | `no` |
| `order` | `newest`, `liked` | `newest` | `newest` | `liked` |
| `per_builder` | `0..1000` (`0` = none) | `0` | `0` | `3` |
| `spread` | `0..1000` m (`0` = off) | `20` | `20` | `20` |
| `identity` | `none`, `keys` | `none` | `none` | `keys` |
| `near_cap` | `0..1024` (`0` = no cap) | `32` | `32` | `16` |
| `challenges` | `everyone`, `members`, `owner`, `nobody` | `everyone` | `everyone` | `members` |
| `import` | `everyone`, `members`, `owner`, `nobody` | `everyone` | `everyone` | `members` |
| `import_cost` | `free`, `materials` | `free` | `free` | `free` |
| `chat` | `on`, `quick`, `off` | `on` | `off` | `quick` |
| `map` | `on`, `off` | `on` | `off` | `off` |
| `world` | `save`, `server` | `save` | `save` | `server` |
| `cargo` | `on`, `off` | `on` | `off` | `on` |
| `world_cargo` | `on`, `off` | `on` | `on` | `on` |
| `mule_restock_minutes` | minutes, 0 to 43200 (30 days), 0 = immediate next round | `120` | `120` | `120` |
| `case_absent_seconds` | seconds, 0 to 2592000 (30 days), 0 = forever | `600` | `600` | `600` |
| `joiner_cargo` | `ask`, `host`, `order`, `merge` | `ask` | `ask` | `ask` |
| `joiner_cargo_fallback` | `host`, `order` | `host` | `host` | `host` |
| `joiner_cargo_gear` | `keep`, `aside` | `keep` | `keep` | `keep` |
| `cargo_undo` | `on`, `off` | `on` | `off` | `off` |
| `joiner_cargo_timeout_seconds` | `10..600` s | `120` | `120` | `120` |
| `enemies` | `on`, `off` | `on` | `off` | `on` |
| `lockers` | `on`, `off` | `on` | `off` | `on` |
| `free_build` | `off`, `on` | `off` | `off` | `off` |
| `powers` | `jobs`, `on` | `jobs` | `jobs` | `jobs` |
| `together` | `on`, `off` | `on` | `off` | `on` |
| `test_mode` | `off`, `on` | `off` | `off` | `off` |
| `footpaths` | `everyone`, `members`, `nobody` | `everyone` | `nobody` | `members` |
| `footpath_days` | `0..365` (`0` = never) | `30` | `30` | `14` |
| `stats` | `everyone`, `own` | `everyone` | `own` | `own` |
| `rankings` | `on`, `off` | `off` | `off` | `off` |
| `dashboard` | `owner`, `players`, `off` | `owner` | `owner` | `owner` |
| `characters` | `all`, `recommended`, `sam`, or a comma list of character keys (`sam,porter,fragile_suit`) | `all` | `all` | `all` |
| `voice` | `off`, `on` | `off` | `off` | `off` |
| `travel` | `nobody`, `everyone`, `friends` | `nobody` | `nobody` | `nobody` |
| `travel_cases` | `0..1000` | `0` | `0` | `0` |
| `travel_cooldown` | `10..3600` s | `60` | `60` | `60` |
| `board` | `on`, `off` | `on` | `off` | `on` |
| `contracts` | `on`, `off` | `on` | `on` | `on` |
| `jobs` | `everyone`, `members`, `owner`, `nobody` | `everyone` | `everyone` | `members` |
| `job_actions` | `message`, `weather`, `enemies`, `boss` | `boss` | `boss` | `enemies` |
| `job_saves` | `on`, `off` | `off` | `off` | `off` |
| `job_fallback` | `on`, `off` | `off` | `off` | `off` |
| `job_board` | `on`, `off` | `on` | `on` | `on` |
| `open_play` | `off`, `on` | `off` | `off` | `off` |
| `job_events` | `0..120` min (`0` = never) | `20` | `20` | `20` |
| `homes` | `0..20` (`0` = nothing stays, no hub either) | `1` | `1` | `1` |
| `ready_world` | `on`, `off` | `on` | `on` | `on` |
| `passers` | `0..12` (`0` = nobody walks, no path is kept) | `4` | `4` | `4` |
| `hostile` | `off`, `on` | `off` | `off` | `off` |
| `friendly_fire` | `off`, `on` | `off` | `off` | `off` |
| `hostile_damage` | `job`, `stamina`, `full` | `job` | `job` | `job` |
| `hostile_hit_cap` | `1..1000` | `100` | `100` | `100` |
| `hostile_budget` | `1..10000` | `450` | `450` | `450` |
| `hostile_round_blood` | `0..1000` | `0` | `0` | `0` |

### Setting descriptions

- **`join`**: recorded and displayed only (invitations are not enforced separately from the group key).
- **`build`**: whose uploads are shared. `members` restricts sharing to players marked with `member=yes`. Non-members'
  uploads (and everyone's under `nobody`) are stored and **held** for their builder, never handed to others.
- **`accept_offers`**: what happens to an upload its builder chooses to share: `auto` shares immediately, `review`
  queues it for the owner, `never` keeps it for its builder.
- **`limit`**: soft per-player cap on shared plus waiting objects. Kept objects, held objects and remnants do not count
  toward `limit`. Uploads above `limit` are held. The hard cap of 4000 total stored objects per player returns `403`.
- **`withdrawal`**: `stay` turns withdrawn shared objects into ownerless remnants; `go` deletes them for everyone.
- **`players`**: total accounts the world ever accepts. Once reached, new accounts are refused at sign-in (`403`) while
  existing accounts still sign in. `remove-player` does not free an account slot. Concurrent play is capped separately
  by `--relay-players` (up to 1024). The `solo` preset sets `players=1` as a personal archive.
- **`player_rate`**, **`player_burst`**: HTTP requests per second and burst per player account, shared across its
  addresses, launcher calls, sign-in tickets, game sessions and mod tokens. Excess requests receive `429`.
- **`new_accounts`**, **`account_window`**: each address may create at most 10 accounts per 86400 s by default.
  The window starts with its first new account. Existing accounts still sign in; all HTTP account-creation paths
  count toward the same cap. Excess requests receive `429`. Counters reset on restart; settings are saved with the
  world. Loopback is exempt from these limits unless `--limit-loopback` is set. `--no-ip-limits` disables only the
  older address gate; set `player_rate=0` or `new_accounts=0` to disable the corresponding account limit.
- **`offer_builds`**, **`offer_old`**: defaults for players who have not set their own choices.
- **`order`**, **`per_builder`**, **`spread`**: control which objects in an area a game receives when more exist than
  the game requested ([Which objects a game receives](#which-objects-a-game-receives)).
- **`identity`**: `none` trusts anyone holding the group key to act as any player; `keys` requires Ed25519 player keys
  ([Player keys](#player-keys)).
- **`near_cap`**: maximum nearby players shown to each broadcast player on the relay unless overridden by
  `--broadcast-near`.
- **`challenges`**: who may publish route challenges ([route challenges](../reference/features/route-challenges.md)).
- **`import`**, **`import_cost`**: who may import a [collection](../reference/features/collections.md) (`owner` requires a call signed by
  the owner key), and whether imported structures record carried materials (`materials`; nothing is deducted yet).
- **`chat`**: `on`: in-game text chat (`Y`) and the quick chat (hold **X**). `quick` (the `public` preset): only the eight ready lines of the quick
  chat, which everyone reads in their own language and nobody has to watch over. `off`: neither. The main server has `on` (`deploy/vps/install.sh`): read [Safety](../players/safety.md) before you open yours to strangers.
- **`map`**: shows all players on the map and shares map markers (`pins`). Off in `public` so strangers cannot track
  each other across the world.
- **`world`**: `server` (the `public` preset) hides structures from the player's own save while playing on this server
  (without altering the save) so everyone sees only the server's structures; `save` adds the server's structures to
  those in the save.
- **`cargo`**: shares cargo set down (the case ledger, `case_ledger`), vehicles left for others (`parked_vehicles`), orders taken
  together (`group_orders`), hand-overs and vehicle loads (`group_handover`, `group_load`), lost cargo and wasted
  cargo.
- **`case_absent_seconds`** (default `600`): seconds without a porter's relay presence or ledger hello before their
  ledger cases return to ground at their last known place. `0` keeps them carried forever. Applies to
  [`/coop/cases`](../reference/server-api.md#case-ledger-coopcases).
- **`joiner_cargo`** (default `ask`): what the first start of a player from the host's save does with the host's cargo
  copy that comes with that save (see [joiner cargo](../design/joiner-cargo.md) and
  [the feature](../reference/features/joiner-cargo.md)). `host` leaves the copy (the behaviour before this rule). `order`
  keeps order cargo and gear and puts every other carried or stored item aside. `merge` puts aside only the items that
  match, by item and condition, what the ledger holds for another player. `ask` shows the player a question in the game
  and does what they choose; a player's launcher key `joiner_cargo` can answer it for them in advance. Put-aside items are
  written to a per-account stash on the server before the game deletes them, and the player takes them back with the
  restore command. Only a start the launcher marks as taken from the host's save counts, once per account and host save.
- **`joiner_cargo_fallback`** (default `host`): what happens when `ask` cannot be answered (the time runs out). `order`
  acts as the `order` rule.
- **`joiner_cargo_gear`** (default `keep`): `keep` never puts worn weapons and equipment aside; `aside` allows it for
  `order`, `merge` and an answer of the player.
- **`cargo_undo`** (default `on` between friends, `off` on a public server): whoever used up, recycled, broke or lost a thing can have it back within a
  week, once. Among strangers this would be a way to copy cargo.
- **`joiner_cargo_timeout_seconds`** (default `120`, `10..600`): how long the question stays open.
- **`enemies`**: shares MULE downs, camp alarms, BT gazers, rain, boss replays, voidout craters and MULE positions.
- **`lockers`**: shares facility and postbox shared-locker deposits through the game's mission calls.
- **`free_build`**: instructs joining launchers to disable the game's structure-placement restrictions.
- **`powers`**: huge leaps, jets, wings and giant wheels. `jobs`: only in the jobs that have them. `on`: everyone who joins
  can leap far and glide, and can change any vehicle into such a machine, everywhere outside a run; a run has only what
  its job gives, so boards stay fair.
- **`story_cases`**: Story cargo. `players` uses each player's own sharing setting; `off` stops
  story-case sharing for everyone; `on` makes every player with `group_orders` enabled share without a local
  `share_story_cases` setting. Players share by default (`share_story_cases` follows `group_orders` and the case ledger). A mod without `group_orders` cannot start sharing and logs that once.
- **`story_finish`**: `players` uses each player's own finish style; `each` keeps independent
  finishing; `together` waits for everyone with that order under way at their own destinations, then tells each player to
  hand in. Alone, or after the others leave, each player can finish independently.
  The game's own confirm remains available, including an early Min 1 finish. `host` is not offered by the launcher until it is ready (lab and tests only); it hands in as `each` does;
  after the host finishes, friends are offered the covered save at their next start. Taking it keeps their present saves in history;
  independent finishing stays available. `one`: a story order one player hands in is finished for everyone who has it, also for those who come back later
  ([one hand-in](../reference/features/one-hand-in.md)); orders with scenes of their own are handed in by each player. See [Host continuation](../reference/features/group-orders.md#finishing-through-the-story-host).
- **`story_lead`**: Whether one player leads each main or sub story order ([order gate](../reference/features/order-gate.md)).
  `players` uses each player's own setting (default in every preset and play style: `each`); `each` refuses nobody: every
  player starts and finishes their own orders, and the group is told who is on which; `one` lets the first player on an
  order lead it, the others' games leave its start and finish to them and take the outcome from the group, and repeat their
  own finish if they leave. The mod reads changes while playing.
- **`story_early_finish`**: Story cargo. `players` uses each player's own setting; `allow` lets everyone hand in a shared
  story order with cases missing, as the game allows; `ask` needs the agreement of every player who has the order under
  way (they hold F10 for 1 s; 60 s to answer); `all` needs every case. Partial deliveries stay possible, and a player
  who is alone in the order is never held back. See [Finishing
  early](../reference/features/group-orders.md#finishing-early).
  All three story rules default to `players` in every preset. The mod reads changes while playing; one
  lost answer keeps the last good one for up to 60 s, then `players` applies, as with an older server. Each player still
  finishes their own story at the terminal ([shared story cases](../reference/features/group-orders.md#shared-story-cases)).
  `story_take_cases`, `story_last_case` and `story_delivered_cargo` were removed in v0.3.5 with the pre-ledger story cargo
  transport: a `world.json` that still has them loads and drops them, and setting them is refused as unknown.
- **`cutscene_skip`**: How the players who are in the same cutscene skip it
  ([cutscene vote](../reference/features/cutscene-vote.md)). `players` uses each player's own setting (default in every
  preset); `each` makes everyone skip for themselves, with no vote; `majority` skips for all when more than half of the
  players in the cutscene vote to skip; `all` needs every one of them; `host` lets the host decide (a majority decides
  when the host is not in it). A player who holds skip for 3 s always skips alone. The mod reads changes while
  playing; one lost answer keeps the last good one for up to 60 s, then `players` applies.
- **`cutscene_watch`**: Whether a friend's story cutscene starts in the players' games and brings them to it
  ([cutscene follow](../reference/features/cutscene-follow.md#watching-together)). `players` uses each player's own
  setting (default in every preset); `off` starts nobody's cutscene and moves nobody (the server refuses and hides the
  plans); `near` brings only the players within their distance setting (120 m by default) and leaves the others
  playing; `anywhere` brings everyone in the same area. The mod reads changes while playing; one lost answer keeps the
  last good one for up to 60 s, then `players` applies.
- **`play_style`**: whose group settings count. `players` (default in every preset) leaves each player their own; `story`,
  `together`, `own` or `everything` gives everyone who joins with the launcher that style for the session, and
  `+key=value` parts (as `together+group_bosses=1`) change single settings in it. Only the settings a group must agree on
  travel: quick chat, gestures, the player list, watching, how others look, keys and distances stay each player's. The
  joiner's launcher reads it before it starts the game and never saves it. The launcher of a host sets it at each start
  from **Group settings** unless **When I host, everyone who joins uses my choices** is off. The server keeps and hands
  out the text (380 characters at most); it does not act on it. The rules `story_*` and `cutscene_skip` above are read by
  running games and win over it.
- **`together`**: enables co-op delivery credits and likes for nearby helpers.
- **`test_mode`**: instructs joining launchers to enable test mode (material crates on **U**, full stamina and blood)
  for every player on the server. The policy text reads: *"Test mode: unlimited materials (U), stamina and blood for
  everyone here. For testing: the game does not play as it should."* Set with `--policy-set test_mode=on`,
  `openstrand-server policy --set test_mode=on`, or the **Server owner** window.
- **`footpaths`**, **`footpath_days`**: whose walked footpaths are shared and how many days before a walk fades.
- **`stats`**: `everyone` shows top-five server leaderboards; `own` returns only the asking player's own totals.
- **`rankings`**: enables the game's Director's Cut ranking leaderboards (races, firing range, ranking orders). Off by
  default in all presets due to an unresolved live game crash in the game's gateway JSON reader; enable explicitly with
  `--policy-set rankings=on` only for testing.
- **`dashboard`**: controls access to the live web dashboard (`owner`, `players` or `off`).
- **`characters`**: which characters players may appear as to the others
  ([character choice](../design/character-choice.md#39-settings)). `all` (default in every preset) allows every
  character that is offered; `recommended` only the recommended ones; `sam` leaves everybody as Sam; a comma list of
  character keys (`sam,porter,fragile_suit`) allows exactly those. Sam is always allowed. Keys are lower case and
  trimmed, duplicates collapse, and an unknown key is refused by name. The server stores the rule in this canonical
  form. A player picks their own character in the launcher (**My character**); a pick the rule does not allow, or one
  that is not offered yet, is shown as Sam. The launcher writes the rule into `mod.json` as `characters` unless it is
  `all`. The server does not look at what players pick: the rule reaches the games through the policy.
- **`voice`**: enables proximity voice chat on the relay (off in every preset).
- **`travel`**, **`travel_cases`**, **`travel_cooldown`**: controls fast travel to another player (`nobody`, `everyone`
  or mutual `friends`), maximum carried cases and per-player cooldown. Requires `identity=keys`.
- **`board`**: enables the read-only shared delivery board.
- **`contracts`**: `on` prioritizes a player's strand contracts in structure curation, shared lockers and lost cargo;
  `off` retains saved contracts but applies no priority.
- **`jobs`**: who may publish [jobs](../reference/features/jobs.md) (`owner`: the owner key, by a signed call or its
  job token). A job the owner removes stays removed; its author cannot show it again with a new version. Removed jobs
  do not count against the job limits ([server API](../reference/server-api.md#jobs-coopjob)).
- **`job_actions`**: the highest action tier a job may use: `message` (messages, markers), `weather` (timefall),
  `enemies` (MULE traps), `boss` (boss traps). A job above it is refused at publish and at the start of a run.
- **`job_saves`**: whether a job may use actions that change a player's save (the `catcher` action's crater).
- **`job_fallback`**: whether a job may use the private-room Boss Battle replay as a stand-in for a boss trap (`arena`,
  temporary).
- **`job_board`**: whether job boards and ranks are shown.
- **`hostile`**: whether a job may run as a hostile race with stamina shoves and, if the job allows it, battery
  drain. Both need each player's opt-in ([hostile mode](../reference/features/jobs.md#hostile-mode)). How hard
  players can hurt each other beyond that is `hostile_damage`.
- **`hostile_damage`**: `job` (default): what the job says. In a [shoot-out](../players/strandbox.md#shoot-outs) a round that hits costs blood, and whoever chooses
  the job is told so before joining; in every other hostile race a hit costs stamina at most. `stamina`: no blood, whatever a job says; shoot-outs
  cannot be played here. `full`: gunfire costs blood in every hostile race; the shove still costs stamina. Cargo is never damaged by players.
  Players see the level in the launcher before they join a hostile race and opt in to exactly that level: when you change it, players who
  opted in under another are asked again and their hostile mode stays off until they do.
- **`hostile_hit_cap`**, **`hostile_budget`**: where players can shoot each other, the most blood one hit takes, and the most all hits
  together take from one player in a second. A player has 1,000 with nothing worn.
- **`hostile_round_blood`**: where players can shoot each other, the blood each round that hits takes, whatever the weapon. `0`, the default: what its
  weapon takes (a rifle 50, a handgun 90, each pellet of a shotgun 28). Within `hostile_hit_cap` and `hostile_budget`.
- **`friendly_fire`**: whether friends may use hostile actions on each other. A job with explicit `pvp` rules
  keeps friends protected even when this server rule is on.

## Player choices

Each player keeps two standing choices per server (`offer_builds` and `offer_old`). A player sets them through the
launcher (`POST .../coop/choices`), or the host sets them offline:

```sh
openstrand-server player-set --data world.json --player ID [offer_builds=yes|no|ask|default] [offer_old=yes|no|default] [member=yes|no]
openstrand-server offer      --data world.json --player ID (--object ID | --all) [--no]
```

- **`offer_builds`**: `yes` shares new builds (subject to `accept_offers`), `no` keeps them private to the builder,
  `ask` holds each build until the player answers with `offer` (or `offer --no` to keep it private).
- **`offer_old`**: standing `yes` or `no` (default `no`) telling the player's mod (`offer_strand`) whether it may
  upload structures already in the save. The server reports the effective value in `GET .../coop/notices`; it cannot
  distinguish old structures from new ones and enforces the normal policy on every upload.
- **`default`**: clears the player's override so the server's default applies.

Objects that are **kept**, **held**, or **waiting** are returned only to their builder (never listed to others, never
fetchable by ID by others, never liked by others, never exported across an OpenStrand link).

A **held** object was blocked by server policy (`build` or `limit`), not by player choice. It remains held until the
policy permits it (the player becomes a member, `limit` rises, or a withdrawal frees room). Once permitted, the builder
can share it with `offer` (subject to `accept_offers`) or the owner can accept it with `review --accept` (unless the
builder set `ask` and has not answered). `offer --no` converts a held object into a private kept object.

## Reviewing uploads

```sh
openstrand-server review --data world.json [--accept ID | --reject ID | --accept-player ID]
```

- With no action flag, prints all waiting and held objects and who must act (`builder` or `owner`).
- `--accept ID` shares an object waiting for owner review.
- `--reject ID` keeps the object private for its builder (it is not deleted).
- `--accept-player ID` accepts all of that player's objects waiting for the owner, plus any held objects the policy now
  permits.

The owner cannot accept an object still waiting for its builder's `ask` answer. When both `offer_builds=ask` and
`accept_offers=review` apply, the builder's `yes` moves the object into the owner's review queue.

## Withdrawal and remnants

```sh
openstrand-server withdraw --data world.json --player ID (--object ID | --all)
```

A player can withdraw only their own objects built on this server (never imports):

- Under **`withdrawal=stay`** (default in `public`), a withdrawn shared object becomes a **remnant**. It keeps its
  builder's name from build time, stays visible to other players and linked servers, belongs to no account (`403` on
  updates or deletes, including from its original builder), accumulates likes without adding to anyone's like history,
  is not handed back to its original builder, and does not count toward their `limit`.
- Under **`withdrawal=go`** (`friends` and `solo`), the object is deleted for everyone.
- Under either setting, objects that were never shared (kept, held or waiting) are deleted.
- Withdrawing everything (`--all`) also removes the player's auto-paver contributions (and highway likes), lost cargo
  missions, wasted cargo and footpaths, under both `stay` and `go`.

## Removing a player's objects

```sh
openstrand-server players       --data world.json
openstrand-server remove-player --data world.json --player ID
```

- `players` lists every local player (ID, name, counts of shared/waiting/kept/remnant/imported objects, member flag,
  choices) followed by builders known only from linked servers (`Name · Home`).
- `remove-player` deletes everything belonging to that builder: local objects in any state, remnants, imports from that
  builder (leaving other builders from the same linked server untouched), like history for those objects, auto-paver
  contributions and highway likes, lost cargo missions (returning any cargo they were delivering to `Available`),
  wasted cargo, shared-locker deposits and their likes (keeping what they took), footpaths, strand contracts (both
  theirs and contracts naming them), and ranking records.

`remove-player` keeps the account slot and does not stop the player from signing in or building again. Use `ban` to
block access. An imported builder's objects reappear on the next link pull unless excluded by the link filter.

## Player keys

Under `identity=keys` (default in `public`), each player is identified by an Ed25519 key pair generated once by the
launcher (`player.key` beside `launcher.ini`). The secret half never leaves the player's PC; the public half forms the
account `ed25519-<64 hex digits>`. There are no passwords and no accounts to register.

- **No Steam IDs.** The server never stores or returns Steam IDs, and the players' games send it none: neither the game's Steam
  ticket nor the Steam IDs of a player's friends (`redirect/steam_private.h`, since v0.8.1).
- **Launcher display names.** The launcher sends the player's chosen name in `POST .../coop/ticket`; the server
  ignores the Steam `display_name` sent by the game so strangers do not see each other's Steam names. Without a
  launcher name, the player appears as `Porter`.
- **Signed launcher calls.** Every `/coop/*` launcher call except `GET .../coop/policy` is signed with the player's
  key (and acts only for that signer).
- **Short-lived passes.** Before launching the game, the launcher fetches a sign-in ticket (`POST .../coop/ticket`), a
  relay token (`POST .../coop/relay-token`) and a notice token (`POST .../coop/notice-token`). Sign-ins by `/k/NAME` or
  Steam ticket are refused (`403`), and the relay rejects the group key.
- **Owner key.** `--owner KEY` binds server administration (`/coop/owner/*`) to that key under every policy.

Under `identity=none` (`friends` and `solo`), anyone holding the group prefix can sign in or call the launcher API as
any player. Use `identity=none` only with trusted friends.

**What `identity=keys` does not protect:**

- HTTP and UDP traffic are unencrypted. An eavesdropper on the network path can read traffic and reuse a captured
  sign-in ticket, game session token (sessions do not expire) or relay token within its lifetime.
- Anyone who copies `player.key` from a player's PC controls that identity.
- HTTP rate limits apply per IPv4 address and per player account. New accounts are capped per address and time
  window. Many new keys from distributed addresses can still fill the nonce table and the world's `players` limit.
- Linked servers are trusted for the objects and players they report.

## Kick and ban

The server owner can kick or ban a player on a running server (`POST .../coop/owner/kick`, `POST .../coop/owner/ban`)
or ban offline:

```sh
openstrand-server player-set --data world.json --player ID banned=yes|no
```

- **Kick** immediately revokes the player's game session, sign-in ticket, relay token, notice token and browser
  dashboard token, and removes them from the relay on the next tick (`LEAVE` to nearby players under `identity=keys`).
  The player can reconnect by launching again.
- **Ban** performs a kick and refuses all future sign-ins, tickets, relay tokens, notice tokens and launcher API calls
  except `GET .../coop/policy` (`403`). Banned players' lost cargo, wasted cargo, footpaths, locker deposits, stats and
  rankings are excluded from other players' results. Bans persist in `world.json`.

A ban follows the account key (or account name/Steam ID under `identity=none`, where the relay cannot identify the
player). Under `identity=keys`, a banned player who still has the group invite can generate a new `player.key` and
rejoin as a new player; rotate the group key (`--prefix` and `--relay-key`) to lock them out.

## Which objects a game receives

When a game loads an area, it calls `findQpidObjects` with a requested count per structure kind (`o.ct`). The server
never returns more than requested per kind and never returns unrequested kinds. It never returns the asker's own
objects or kept, held or waiting objects, with two exceptions for their owner, both told as built by their collection
builder: what they imported from a collection, in any state, and, under `world=server`, their own builds, including those
kept or held for them.

Eligible objects (local shared objects, remnants and linked-server imports) are chosen in this order:

0. **Strand contracts** (when `contracts=on`): objects by builders the player has a strand contract with (plus IDs the
   game passes in `u`), previously handed ones first, then best first.
1. **Previously handed objects** in this area that are still shared, in their previous order, so structures stay stable
   between sessions. They count toward `per_builder` and skip the `spread` check.
2. **Remaining objects, best first:**
   - `order=newest` (`friends`, `solo`): most recently updated first.
   - `order=liked` (`public`): builders on the player's friend list (`.../coop/friends`) first, then most likes, then
     newest. Ties break by object ID.
3. **Filters applied while filling:**
   - Skip builders who already have `per_builder` objects of that kind in this answer (`0` = no cap).
   - Skip objects within `spread` metres (straight line, at `l / 10^exp`) of an object of the same kind already chosen
     (`0` = off). Objects without coordinates are never skipped. Skipped objects are not reconsidered even if fewer
     than the requested count remain.

The server remembers up to 1000 handed objects per area and up to 128 areas per player (evicting the least recently
queried area) in `world.json` (`picks`). World files created before `spread` became 20 m retain `spread=8`; update them
with `openstrand-server policy --data world.json --set spread=20`.

## Jobs

[Jobs](../players/jobs.md): a server stores the jobs players publish (in the world file, under
`"jobs"`), referees their runs and keeps the boards. The settings are in [Presets and settings](#presets-and-settings).

**What players need.** A player's game runs jobs in one of three cases:

- The player queues a community job in the launcher's **Jobs** tab for the next group launch. The launcher checks
  the job against the server's current rules before launch and takes a run-only job token: the game reports its
  runs but cannot publish ([Launcher Jobs tab](../players/jobs.md#launcher-jobs-tab)).
- Test mode is on (the `test_mode` rule turns it on for everyone on the server, with Strandbox and the debug menu).
- The player turns on the launcher setting **Publish jobs from Strandbox on group servers (opt-in)**. The launcher
  then takes a job token from the server before the game starts; the token lets the game publish, open jobs by id,
  like and report runs.

Without a token, a game's runs are not reported to the server.

**Action tiers.** `job_actions` sets the highest tier a job may use here. Each tier also allows the actions of the
tiers above it in the table.

| Tier | Actions | Presets that allow it |
|---|---|---|
| `message` | Messages, HUD markers, the run's own success, failure and stage changes | All |
| `weather` | Timefall | All |
| `enemies` | MULE traps, camp alarms, MULEs sent to a place | All (`public` stops here) |
| `boss` | Boss traps (catcher, octopus, quad) | `friends`, `solo` |

Off in every preset:

- `job_saves`: actions that change a player's save (the `catcher` action, which leaves a crater or a cleared area).
- `job_fallback`: the private-room Boss Battle replay as a stand-in for a boss trap (`arena`).
- The launcher's publishing setting, on each player's PC.

A job above these settings is refused when it is published and when a run starts (`403`, with the reason).

**Who may publish.** `jobs`: `everyone`, `members` (players marked `member=yes`), `owner` (calls signed by the owner
key) or `nobody`. One publish a minute per player.

**Refereeing.** The server replays every finished run's track, checks it against its own clock and, under
`identity=keys`, against the player's places on the relay. A run that passes all three is `verified`; a run without
relay places (`identity=none`, or the player not on the relay) is `track-only`; a run that fails a check is refused
and never on a board. Under the `public` preset race boards show only verified runs. Details:
[Server API](../reference/server-api.md#jobs-coopjob).

**Boards.** `job_board=off` hides boards and ranks. Each board keeps each player's best time per job and its rules;
ten rows are shown.

**Limits.** 500 jobs a world, 50 a player, 20 versions a job, 64 KB a version, 200 checkpoints and 64 triggers a job.
The world file keeps the last 1000 finished runs.

**Removing a job.** Its author, or the owner with a call signed by the owner key, can remove a job
(`POST .../coop/job-remove`); it leaves the list, and its boards and runs stay readable to their players. The
**Server owner** window has no jobs page. The live dashboard lists the jobs, read only
([administration](administration.md#live-web-dashboard)).

Jobs are not carried over an [OpenStrand link](openstrand-link.md).

## Shared story checkpoint

`story_save` defaults to `on` in Friends because its invite preset already trusts players to build and share
automatically. Public and Solo archive default to `off`. Only the owner's signed key may publish or remove a
checkpoint. Any player of the group may read it, with the group's key and, under `identity=keys`, their signature; where `build` is not
`everyone`, only marked members and the owner. Banned players are refused.
Switching the rule off refuses uploads and downloads and keeps the stored checkpoints. Removal remains available.

`group_story` says whose story save the server keeps after a finished order, so that whoever was away can catch up
([the group's story save](../design/group-story-save.md), in development). It works only with `story_save=on`. The server compares which orders
are finished and never reads the save. A story save carries its player's platform account id, so everybody who may start from the
group's save could read it there.

The server keeps the newest checkpoint and the previous two beside the world file. Each checkpoint is at most
16 MiB. An interrupted upload leaves the previous complete checkpoint available. Transfers use the server's normal
request limits and share its disk budget. No public listing, dashboard entry, save bytes or title appears in traces
or logs. The server never parses or trusts save contents; the receiving launcher validates them.

`story_start` defaults to `players`, which lets each player's launcher choose. The shared-story launcher default is
`host_first`: use the host's checkpoint the first time, then continue the player's progress. `host_always` uses the
host's latest checkpoint each time, `mine` continues the player's checkpoint, and `ask` asks the player each time.
The portable client exposes these rules for the launcher flow; it does not itself install a checkpoint or start a game.

The checkpoint names the host's Steam account id inside its encrypted block. The receiving launcher replaces that
id for the receiver when installing the checkpoint. A save is shared with the group's players; do not treat its
encryption as anonymity from them.

## Limits and gaps

- Under `identity=none`, policy rules guard against accidents, not deliberate impersonation.
- `join` is recorded and displayed only.
- `offer_old` is enforced by the mod (`offer_strand`), not the server.
- `remove-player` does not prevent a player from signing in and building again; combine with `ban`.
- Choosing objects by distance from the player is not built because `findQpidObjects` does not carry the player's
  position.
- Unknown until verified live: whether a game removes a structure from its own world if an upload receives `403` (hard
  cap), and how a game reacts when a previously handed object disappears from subsequent `findQpidObjects` answers.

## World cargo

`world_cargo=on` shares map-placed and generated cargo through the ledger when `cargo=on`; it defaults to on.
`world_cargo=off` leaves those items, and the loot MULEs carry, per game while ordinary ledger cargo stays shared. Map cargo that was delivered
or used up remains retired in `world.json`. The server keeps at most 5000 live generated, map and MULE cases for one claimer (further claims of their are refused),
20000 retired map ids (the oldest are forgotten), 20000 ended generated and MULE cases (apart from delivered story units) and
20000 MULE round counters (a new MULE is refused beyond that); each limit is logged once when it is first reached. The server
page still warns above 20000 live world cases.

The signed owner API accepts `POST /coop/owner/reset-world-cargo` with `{"area":N}` (area 0–65535).
It un-retires ended map items in that area; it leaves live cases with their holders. Games learn the reset on their
next full feed. The game's own save may still remember a collected item.
