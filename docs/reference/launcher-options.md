# Launcher options

An audit of every option of OpenStrand: the keys of `mod.json`, the server rules and the launcher's own settings. It says what each one does, who it is for, whether the launcher shows it and where, whether it works in the game, and who must have it turned on. For contributors who add an option or change the launcher, and for maintainers who decide what players may change. The text players read is in `launcher/options_text.cpp`; `launcher/options_text_test.cpp` fails when a control or a `launcher.ini` key has no explanation.

- [Reading the tables](#reading-the-tables)
- [Summary](#summary)
- [Launcher controls and settings](#launcher-controls-and-settings)
- [Server rules](#server-rules)
- [Mod configuration keys](#mod-configuration-keys)
- [The four lists](#the-four-lists)
- [Findings](#findings)

## Reading the tables

| Column | Meaning |
|---|---|
| Audience | Player (changes how the player's own game behaves), host (runs or administers a server), developer (lab, research, test or frozen two-player experiment) |
| In the launcher | A control (page and name), automatic (the launcher writes the key without a control of its own, from a server rule or because group play needs it), file only (`launcher.ini`, no control), or not exposed |
| Status | The status of the feature in [STATUS.md](../../STATUS.md): Supported, Experimental, In development, Planned, with the date of its latest live check. "not tracked" means the key has no row of its own |
| Who must have it | me (only this player's game), everyone (every player of the group, or the options do not fit together), host (the server's owner decides) |

The default of every option is the one in [configuration.md](configuration.md) and the launcher; the Group settings page changes none. The launcher writes a key only in the sessions it applies to: group keys only in group play, two-player keys only in a lobby.

## Summary

| Group | Count |
|---|---|
| Launcher controls with an explanation | 119 |
| `launcher.ini` keys with an explanation | 49 |
| Mod configuration keys listed | 165 |
| Keys with a control of their own | 31 |
| Keys the launcher writes automatically | 44 |
| Player-facing keys not exposed yet | 22 |
| Developer, lab and research keys (never exposed) | 29 |
| Frozen two-player link keys (not exposed) | 39 |
| Server rules | 48 |

Keys added to the launcher with this audit: 11 controls (the Group settings page: split story cargo and its two choices, the quick chat wheel, watching deliveries, story bosses together, MULEs in the same place, offering and joining fights, and the two distances for far characters).

## Launcher controls and settings

Every row is a control of the launcher window or a key of `launcher.ini`, or both. The columns "applies" and "who" are the ones the player reads in the help line. Entries marked "In development" are labelled as not yet tried in a real game.

### Play

| Option | Key | What it does | Applies | Who | Status |
|---|---|---|---|---|---|
| Your name | `name` | The name the other players see with your character. | next game start | me | Supported or part of the normal setup |
| Host a game |  | Start a game for friends to join. Below, choose a shared story or each our own story on a group server, or the legacy two-player lobby. | now | me | Supported or part of the normal setup |
| Join a friend |  | Join a game a friend hosts, with their invite code or a host found on your network. | now | me | Supported or part of the normal setup |
| Play solo |  | Start the game with OpenStrand but nobody else. Nothing waits for another player. | now | me | Supported or part of the normal setup |
| Public servers |  | Pick a server from a public list, see how quickly each one answers and join it. | now | me | In development |
| Invite or address |  | Where to join. Paste a friend's invite code, an OpenStrand link, an address or a Tailscale name. | when clicked | me | Supported or part of the normal setup |
| Games found |  | The games found on your network or Tailscale. Select one, then use the main button to join it. | when clicked | me | Supported or part of the normal setup |
| Main button |  | Does what the chosen mode says: opens a lobby, joins, starts solo play or joins the selected public server. | when clicked | me | Supported or part of the normal setup |
| List address | `directory` | The address of the list of public servers. No list is built in: paste the address of one you trust. Only the request for the list is sent. | now | me | In development |
| Refresh |  | Asks the list for its servers again and measures how quickly each one answers. | when clicked | me | In development |
| Region |  | Shows only the servers of one region. The best-server button chooses among them. | now | me | In development |
| Join the best server |  | Asks the list for the least busy server of your region and joins it. | when clicked | me | In development |
| Public servers |  | The servers of the list, with their players and how quickly they answered. Select one and use the main button. | when clicked | me | In development |
| Mute |  | Stops sending your voice to the others until you click it again. You still hear them. | now | me | In development |
| Deafen |  | Stops playing the others' voices and your own until you click it again. | now | me | In development |
| Stop voice |  | Turns proximity voice off for this game. Choose a voice mode in Settings to use it again. | now | me | In development |
| My strand on this server |  | Opens your choices on this group server: what of your builds you share, which of your friends you see and who sees you. | when clicked | me | Supported or part of the normal setup |
| Server owner |  | Opens the controls of the server you host: its players, what waits for your review and its rules. | when clicked | host | Supported or part of the normal setup |
| Invite code |  | The code friends paste under Join a friend to join you. Anyone who has it can join, so share it only with people you want. | now | host | Supported or part of the normal setup |
| Copy invite |  | Copies your invite code so you can send it to your friends. | when clicked | me | Supported or part of the normal setup |
| Leave lobby |  | Closes the lobby, or leaves the one you joined, without starting the game. | when clicked | me | Supported or part of the normal setup |
| Ready |  | Tells the host you are ready to start. Click it again to take it back. | when clicked | me | Supported or part of the normal setup |
| Start from the host's save |  | Starts your game from the host's co-op save instead of your own. Your own co-op saves are kept in a backup folder. | next game start | me | Supported or part of the normal setup |
| Shared story | `host_story` | This PC runs the group server and everyone plays the same story. A friend who joins starts from your newest save the first time, then continues their own. Your newest save is kept on the server. | only as host | host | In development |
| Each our own story |  | This PC runs the group server and everyone plays their own story with their own saves. Players who are near each other see each other. | only as host | host | Experimental |
| Two players, direct connection (legacy) |  | The older way for two players: a lobby over a direct connection with no server. It works as before. Settings has the same choice. | only as host | host | Supported or part of the normal setup |
| Change playthrough |  | Opens the list of your playthroughs. A playthrough is one story with its own saves. You can switch, start a new one, rename, remove, or undo the last host save. | when clicked | me | In development |

### Saves

| Option | Key | What it does | Applies | Who | Status |
|---|---|---|---|---|---|
| Open co-op save folder |  | Shows the folder where your co-op saves are kept. Co-op play never writes to your ordinary saves. | when clicked | me | Supported or part of the normal setup |
| Back up co-op saves |  | Copies your co-op saves into a backup folder, so you can go back to them. | when clicked | me | Supported or part of the normal setup |
| Copy my Steam saves into co-op |  | Copies your ordinary saves into the co-op folder as a starting point. The ordinary saves stay as they are. | when clicked | me | In development |
| Test saves |  | Saves made for testing: a new game, or a game far along. They are used only for co-op play. | when clicked | me | Supported or part of the normal setup |
| Use this test save |  | Puts the selected test save in your co-op folder. The save you had there is kept in a backup folder. | when clicked | me | Supported or part of the normal setup |
| Get test saves |  | Opens the page in your browser where the test saves can be downloaded. Nothing is installed until you choose a save. | when clicked | me | Supported or part of the normal setup |

### Challenges

| Option | Key | What it does | Applies | Who | Status |
|---|---|---|---|---|---|
| Recorded routes |  | The routes you recorded in the game with K, newest first. Select one to give it rules. | when clicked | me | Experimental |
| Challenge name |  | The name other players see for this challenge. | when clicked | me | Experimental |
| Corridor |  | How wide the allowed path around the route is, in metres. Leaving it for too long fails the run. | when clicked | me | Experimental |
| Start zone |  | The size of the circle around the start, in metres. The clock starts when you leave it into the corridor. | when clicked | me | Experimental |
| Finish zone |  | The size of the circle around the finish, in metres. Reaching it ends the run. | when clicked | me | Experimental |
| Grace |  | How many seconds you may stay outside the corridor before the run fails. | when clicked | me | Experimental |
| Time limit |  | The minutes a run may take. 0 means no limit. | when clicked | me | Experimental |
| Cases to carry |  | The fewest cases you must carry during the run. 0 means no rule. | when clicked | me | Experimental |
| No vehicles |  | Forbids bikes, trucks and riding along on another player's vehicle during the run. | when clicked | me | Experimental |
| Copy string |  | Copies the challenge as a line of text that you can send to anyone, who can then paste it to run it. | when clicked | me | Experimental |
| Run it next game |  | Makes this challenge the one your next game runs. | next game start | me | Experimental |
| Publish on the group server |  | Puts the challenge on your group server for its players to run, if the server's rules allow it. | when clicked | me | Experimental |
| Paste a challenge |  | Where you paste the text of a challenge someone sent you. | when clicked | me | Experimental |
| Server's challenges |  | The challenges published on your group server. Select one to run it. | when clicked | me | Experimental |
| Refresh the server's challenges |  | Asks your group server for its challenges again. | when clicked | me | Experimental |
| Run this challenge next game |  | Makes the challenge you pasted or selected the one your next game runs. | next game start | me | Experimental |
| Run no challenge |  | Your next game runs no challenge. | next game start | me | Experimental |
| Your runs |  | Your finished runs. A run of a challenge from the server can be sent to its board. | when clicked | me | Experimental |
| Send to server |  | Sends the selected run to the board of its challenge on the group server. | when clicked | me | Experimental |

### Playthroughs window

Opened by **Change...** on **Play**.

| Option | Key | What it does | Applies | Who | Status |
|---|---|---|---|---|---|
| Playthroughs |  | Your stories, each with its own saves: its kind, the place and play time of its newest save, and when you last played it. Select one to read about it. | when clicked | me | In development |
| About this playthrough |  | What the selected playthrough is, its newest save, what it starts from on a server, and how many earlier save sets are kept in its history. | when clicked | me | In development |
| When you join its server |  | For a story that belongs to a group server: which save it starts from. A server can decide this for all its players, and then the host decides. | next game start | me | In development |
| Name |  | The name for a new playthrough, or the new name for the selected one. Only you see it. | when clicked | me | In development |
| New playthrough |  | Makes an empty playthrough with the name you typed. Your other playthroughs keep their saves. Use this playthrough then starts a new story in it. | when clicked | me | In development |
| Rename |  | Gives the selected playthrough the name you typed. Its saves are not touched. | when clicked | me | In development |
| Use this playthrough |  | Makes the selected playthrough the one you play. The one you leave keeps its saves, and nothing is deleted. Not while the game runs. | when clicked | me | In development |
| Undo last host save |  | Puts back the save that the last host save replaced in the selected playthrough. The save that is there now goes to its history. | when clicked | me | In development |
| Remove (to the trash) |  | Moves the selected playthrough with its saves to the trash folder. Nothing is deleted, and the one you are playing cannot be removed. | when clicked | me | In development |
| Close |  | Closes this window. Everything you did here is already done and saved. | when clicked | me | In development |

### Jobs

| Option | Key | What it does | Applies | Who | Status |
|---|---|---|---|---|---|
| Sort jobs |  | Chooses the order of the job list. | now | me | Experimental |
| Filter jobs |  | Shows only the jobs of one kind. | now | me | Experimental |
| Refresh jobs |  | Asks your group server for its jobs again. | when clicked | me | Experimental |
| Jobs |  | The jobs on your group server. Select one to read its details and rules. | when clicked | me | Experimental |
| Job details |  | What the selected job does and which rules of your server it needs. | when clicked | me | Experimental |
| Paste a job |  | Where you paste a job someone sent you. | when clicked | me | Experimental |
| Import a job |  | Reads the pasted job and shows what it does. The server's rules still decide whether it may run. | when clicked | me | Experimental |
| Copy a job |  | Copies the selected job as a line of text that you can send to anyone. | when clicked | me | Experimental |
| Like |  | Gives the selected job a like. | when clicked | me | Experimental |
| Unlike |  | Takes your like back from the selected job. | when clicked | me | Experimental |
| How to play it |  | Chooses how the job is played: together, as a race or as a hostile race where runners may shove each other. | when clicked | me | Experimental |
| Queue for next launch |  | Makes the selected job start with your next game on this server, if its rules allow it. | next game start | me | Experimental |
| Clear queue |  | Takes the queued job away. Your next game starts without it. | next game start | me | Experimental |

### Settings

| Option | Key | What it does | Applies | Who | Status |
|---|---|---|---|---|---|
| Game folder | `game` | The folder of the game that OpenStrand starts. With Steam it must be the folder Steam has registered. | next launcher start | me | Supported or part of the normal setup |
| Your colour | `your_colour` | The colour you ask the group server for. Automatic keeps the colour the server gave you. The game does not tint your character yet. | next game start | me | Supported or part of the normal setup |
| Other players shown | `others_drawn` | How many of the nearest other players are drawn as full characters, from 0 to 32. More cost frame rate. The rest show on the map. | next game start | me | Supported or part of the normal setup |
| Game port | `port` | The network port a game you host uses, with the next one. Change it only if another program needs the default. | next game start | me | Supported or part of the normal setup |
| Find games on my network | `lan` | Lets the launcher look for games on your own network, and lets players there find yours. Turn it off if you share the network with strangers. | now | me | Supported or part of the normal setup |
| Find friends on Tailscale | `tailscale` | Lets the launcher look for games among your Tailscale friends, and lets them find yours. | now | me | Supported or part of the normal setup |
| Invite only | `privacy` | When you host a two-player lobby, nobody can join from the list of games found. Friends need your invite code. | only as host | host | Supported or part of the normal setup |
| Shared world | `world` | In a two-player lobby, uses the game's own online layer through your own server, so you see each other's ladders and cairns. | only as host | host | Experimental |
| Two players, direct (legacy) | `legacy_lobby` | Host a game opens the older two-player lobby over a direct connection instead of running a group server. Leave it off to host a group server, which is the way to play now. | only as host | host | Supported or part of the normal setup |
| Build other players' structures | `build_received` | Builds the structures the server hands your game at once, even where the game's own spacing and area checks would stop them. One may overlap something in your world. | next game start | me | Supported or part of the normal setup |
| Test mode | `test_mode` | For testing: unlimited materials, stamina and blood in your solo and two-player games. The game does not play as it should. A server's rules decide for its games. | next game start | me | Experimental |
| New group-play features | `new_group_features` | Turns on signals, shouts, blood rescue, cargo hand-over, lost-cargo notices, structure materials and signs in group play. | next game start | me | In development |
| Publish jobs from Strandbox | `publish_jobs` | Lets your game publish jobs to the group server and report runs. The start fails if the server refuses. | next game start | me | Experimental |
| Open my router's port | `port_mapping` | While you host, asks your router to forward the port so friends outside your home can join. The router is asked to close it again when you stop. | only as host | host | In development |
| Rules of a new group world | `group_policy` | Which rules a new group world starts with: friends share everything, a solo archive keeps one player, public asks for members and review. A world that exists keeps its rules. | only as host | host | Supported or part of the normal setup |
| Proximity voice | `voice_mode` | Talk to players near you in the game. Push to talk sends while you hold the key; voice activation sends when you speak. The server must allow it. | next game start | me | In development |
| Push-to-talk key | `voice_ptt` | The key you hold to talk when the mode is push to talk. | next game start | me | In development |
| Voice volume | `voice_volume` | How loud the other players' voices are, in percent. | now | me | In development |
| Microphone | `voice_input` | The microphone that your voice is taken from. | next game start | me | In development |
| Playback device | `voice_output` | The speakers or headset the other players' voices play on. | next game start | me | In development |
| Open invite links here |  | Makes links that start with openstrand:// open in this launcher, for your Windows user only. | when clicked | me | Supported or part of the normal setup |

### Group settings

| Option | Key | What it does | Applies | Who | Status |
|---|---|---|---|---|---|
| Split story cargo | `share_story_cases` | Players with the same story order under way share its cases instead of each carrying all of them. Each still finishes at the terminal. | next game start | everyone in the group | Experimental |
| Cases when you take an order | `story_take_cases` | Keep all cases, or share fresh duplicates already held by the group. | next game start | everyone in the group | Experimental |
| Finish story orders | `story_finish` | Finish independently, or wait for everyone with the order at their own destinations before making missing cases there. The server may set the style. | next game start | everyone in the group | In development |
| Last case | `story_last_case` | Whether the last case of a story order waits while another player carries it, or comes back to you at once. | next game start | everyone in the group | Experimental |
| Cases others delivered | `story_delivered_cargo` | Whether a case you carry is taken from you when another player has already handed it in, or you keep it. | next game start | everyone in the group | Experimental |
| Skipping cutscenes | `cutscene_skip` | Whether the players in a cutscene vote to skip it: more than half, all, or the host decides. Hold F10 for 3 seconds to skip alone. Tried with two players in one order. The host may have set this. | next game start | everyone in the group | Experimental |
| Waiting for votes | `cutscene_vote_seconds` | How many seconds, from 10 to 120, you wait for the others to vote to skip a cutscene before you can skip it alone. | next game start | everyone in the group | In development |
| Quick chat wheel | `quick_chat` | Hold X in the game to pick one of eight fixed lines to say to the group. Needs text chat on the server. | next game start | me | In development |
| Watch other players' deliveries | `spectate` | Lets you watch a player near you make a delivery, through their view. | next game start | me | Experimental |
| Story bosses together | `group_bosses` | Players near each other fight a story boss together, with one health bar for all of them. | next game start | everyone in the group | Experimental |
| Offer my fights | `host_fights` | A fight with catchers in your game is offered to the players near you, who may join as visitors. | next game start | everyone in the group | Experimental |
| Join offered fights | `join_fights` | Your game joins a fight that a player near you offers, as a visitor. | next game start | everyone in the group | Experimental |
| MULEs in the same place | `group_enemy_positions` | The players near each other see the MULEs of a camp in the same places. Needs the server to share enemies. | next game start | everyone in the group | Experimental |
| Simple characters beyond | `body_detail_metres` | Beyond this distance, in metres, other players' characters cast no shadow and have no cloth. 0 never simplifies. This saves frame rate. | next game start | me | Supported or part of the normal setup |
| Hidden characters beyond | `body_hide_metres` | Beyond this distance, in metres, other players' characters are hidden and shown as markers. 0 never hides. This saves frame rate. | next game start | me | Supported or part of the normal setup |

### About

| Option | Key | What it does | Applies | Who | Status |
|---|---|---|---|---|---|
| Quick guide |  | Opens the short guide to the launcher. F1 does the same. | when clicked | me | Supported or part of the normal setup |
| Project and issue tracker |  | Opens the OpenStrand page in your browser, where you can report a problem. | when clicked | me | Supported or part of the normal setup |
| Send diagnostics |  | Saves a zip of logs for a bug report on your desktop. Nothing is uploaded. Look inside before you share it. | when clicked | me | Supported or part of the normal setup |
| Remove OpenStrand |  | Takes OpenStrand out of the game folder. Your co-op saves and settings stay. | when clicked | me | Supported or part of the normal setup |
| Check for updates |  | Asks the release page whether a newer version exists. Nothing about you is sent. | when clicked | me | In development |
| Download and install |  | Downloads the newer version, checks it and installs it. | when clicked | me | In development |
| Skip this version | `update_skipped` | Stops the launcher from offering this version again. A later one is still offered. | when clicked | me | In development |
| Check once a day | `update_check` | Asks the release page for a newer version once a day. Nothing about you is sent. | next launcher start | me | In development |
| Offer pre-releases | `update_prereleases` | Also offers release candidates, which are newer but less tested. | next launcher start | me | In development |

### Keys of launcher.ini without a control

| Option | Key | What it does | Applies | Who | Status |
|---|---|---|---|---|---|
| Last mode | `choice` | Remembers whether you last chose to host, join, play solo or use a public server, so the launcher opens on it. | next launcher start | me | Supported or part of the normal setup |
| Chosen challenge | `challenge` | The challenge your next game runs. It is cleared with Run no challenge. | next game start | me | Supported or part of the normal setup |
| Queued job | `queued_job` | The job your next game on a group server starts. It is cleared once the game has started. | next game start | me | Supported or part of the normal setup |
| Server of the queued job | `queued_job_server` | The server the queued job was chosen on. The job starts only there. | next game start | me | Supported or part of the normal setup |
| Mode of the queued job | `queued_job_mode` | How the queued job is played: together, as a race or as a hostile race. | next game start | me | Supported or part of the normal setup |
| Group key | `group_secret` | A secret number that makes your group's invite the same every time. Do not change it, or your friends need a new invite. | only as host | host | Supported or part of the normal setup |
| Player number | `player_id` | A random number the launcher made once so servers can tell players apart. It says nothing about you. Do not change it. | next game start | me | Supported or part of the normal setup |
| Last update check | `update_last` | When the launcher last asked for a newer version. It decides when the daily check is due. | next launcher start | me | In development |
| Log size limit | `max_log_mb` | The most disk space, in megabytes, that the launcher's and the game's logs may use. Only this file sets it. | next launcher start | me | Supported or part of the normal setup |

## Server rules

Host-facing. The launcher exposes all of them in **Server owner** (a list of the rules, each with the server's own sentence for its current value; the owner selects one and types a new value) and sets a preset for a new world in Settings (**Rules of a new group world**). A rule that is on the server and not in the launcher does not exist: the list is read from the server. Defaults are in [server-rules.md](../hosting/server-rules.md#presets-and-settings). Rules are not tracked as features of their own; each is verified through the feature it gates.

| Rule | What it does | In the launcher | Who |
|---|---|---|---|
| `join` | Recorded only: invitations are not enforced separately from the group key | Server owner (list and value) | host |
| `build` | Whose uploads are shared | Server owner (list and value) | host |
| `accept_offers` | Whether a share is automatic, reviewed or never | Server owner (list and value) | host |
| `limit` | Soft cap of shared plus waiting objects per player | Server owner (list and value) | host |
| `withdrawal` | What happens to an object its builder takes back | Server owner (list and value) | host |
| `players` | Accounts the world ever accepts | Server owner (list and value) | host |
| `player_rate`, `player_burst`, `new_accounts`, `account_window` | Request rate and new-account limits | Server owner (list and value) | host |
| `offer_builds`, `offer_old` | Defaults for each player's own two choices (My strand on this server) | Server owner (list and value) | host |
| `order`, `per_builder`, `spread` | Which objects a game is handed when more exist than it asked for | Server owner (list and value) | host |
| `identity` | Whether players are known by their keys | Server owner (list and value) | host |
| `near_cap` | Most nearby players shown to each player | Server owner (list and value) | host |
| `challenges`, `import`, `import_cost` | Who may publish route challenges and import collections, and the import cost | Server owner (list and value) | host |
| `chat`, `map` | Text chat; all players on the map | Server owner (list and value) | host |
| `world` | Server world or the save's world plus the server's | Server owner (list and value) | host |
| `cargo`, `enemies`, `lockers`, `together`, `board`, `contracts` | What group play shares: cargo, enemies, lockers, deliveries together, the delivery board, contracts | Server owner (list and value) | host |
| `free_build` | Structures can stand anywhere | Server owner (list and value) | host |
| `test_mode` | Test mode for everyone on the server | Server owner (list and value) | host |
| `footpaths`, `footpath_days` | Whose walked paths are shared and how long they last | Server owner (list and value) | host |
| `stats`, `dashboard` | Whose statistics players see; who reads the web dashboard | Server owner (list and value) | host |
| `rankings` | The game's own leaderboards; off in every preset because of a game crash in its gateway reader | Server owner (list and value); warns when set to on | host |
| `voice` | Proximity voice on the relay | Server owner (list and value) | host |
| `travel`, `travel_cases`, `travel_cooldown` | Fast travel to another player | Server owner (list and value) | host |
| `jobs`, `job_actions`, `job_saves`, `job_fallback`, `job_board` | Who publishes jobs and what jobs may do | Server owner (list and value) | host |
| `hostile`, `friendly_fire` | Hostile mode and its protection of friends | Server owner (list and value) | host |

Not in the launcher, and not meant to be: the server program's command-line options (`--relay-players`, `--broadcast-near`, `--limit-loopback`, `--no-ip-limits`, the owner key file, the linking options). The launcher starts its own server with the options it needs; a rented server is set up with `deploy/vps`.

## Mod configuration keys

Every key of [configuration.md](configuration.md) except `discovery_*_rva`, the eight research addresses of the discovery worker (developer; never exposed). The first three tables are player-facing, the last two developer-facing. "Status" is the status of the feature the key belongs to.

### Keys with a control of their own

| Key | Default | In the launcher | Status | Who must have it |
|---|---|---|---|---|
| `nickname` | required | Play: Your name | not tracked | me |
| `max_log_mb` | 200 | launcher.ini only (no control) | not tracked | me |
| `test_mode` | absent (off) | Settings: Test mode (alone and two-player); the server rule in group play | Experimental 2026-11-19 | host |
| `route` | absent | Challenges: Run it next game | Experimental 2026-11-18 | me |
| `jobs` | false; true in test mode | Settings: Publish jobs from Strandbox | Experimental 2026-11-23 | me |
| `job` | absent | Jobs: Queue for next launch | not tracked | me |
| `job_mode` | the job's first mode | Jobs: Queue for next launch | not tracked | me |
| `strandbox` | false; true in test mode when `jobs` ... | Settings: Publish jobs from Strandbox | Experimental 2026-11-23 | me |
| `strandbox_key` | 117 (F6) with 'strandbox', else 0 | Settings: Publish jobs from Strandbox | In development | me |
| `lost_cargo_notices` | false | Settings: New group-play features | In development | everyone |
| `build_received` | false | Settings: Build other players' structures | Supported 2026-11-17 | me |
| `build_social` | false | Settings: Build other players' structures | In development | me |
| `quick_chat` | false | Group settings: Quick chat wheel | In development | me |
| `show_others` | 'everyone' | My strand on this server: Who I see (kept on the server) | not tracked | me |
| `others` | 0 | Settings: Other players shown | Supported 2026-11-18 | me |
| `body_detail_metres` | 30 | Group settings: Simplified / Hidden beyond (m) | not tracked | me |
| `body_hide_metres` | 0 | Group settings: Simplified / Hidden beyond (m) | not tracked | me |
| `spectate` | false | Group settings: Watch other players' deliveries | Experimental 2026-11-22 | me |
| `group_handover` | false | Settings: New group-play features | Experimental 2026-11-21 | everyone |
| `group_enemy_positions` | false | Group settings: MULEs in the same place | Experimental 2026-11-22 | everyone |
| `group_bosses` | false | Group settings: Story bosses together | Experimental 2026-11-23 | everyone |
| `group_materials` | false | Settings: New group-play features | In development | everyone |
| `group_signs` | false | Settings: New group-play features | In development | everyone |
| `share_story_cases` | false | Group settings: Split story cargo and its four choices | Experimental | everyone |
| `story_take_cases` | 'keep' | Group settings: Cases when you take an order | not tracked | everyone |
| `story_finish` | 'each' | Group settings: Finish story orders | In development | everyone |
| `story_last_case` | 'delivered' | Group settings: Split story cargo and its four choices | not tracked | everyone |
| `story_delivered_cargo` | 'remove' | Group settings: Split story cargo and its four choices | not tracked | everyone |
| `cutscene_skip` | 'each' | Group settings: Skipping cutscenes | Experimental | everyone |
| `cutscene_vote_seconds` | 60 | Group settings: Waiting for votes | In development | everyone |
| `group_signals` | false | Settings: New group-play features | In development | everyone |
| `group_shout` | false | Settings: New group-play features | In development | everyone |
| `group_rescue` | false | Settings: New group-play features | In development | everyone |
| `host_fights` | false | Group settings: Offer my fights | Experimental 2026-11-23 | everyone |
| `join_fights` | false | Group settings: Join fights others offer | Experimental 2026-11-23 | everyone |

### Keys the launcher writes automatically

| Key | Default | In the launcher | Status | Who must have it |
|---|---|---|---|---|
| `server` | absent | the launcher writes it (server address, group number, player number) | not tracked | n/a |
| `session` | required | the launcher writes it (server address, group number, player number) | not tracked | n/a |
| `player_id` | absent | the launcher writes it (server address, group number, player number) | not tracked | n/a |
| `provider` | required | the launcher always writes it; not an option | not tracked | n/a |
| `required` | false | the launcher always writes it; not an option | not tracked | n/a |
| `logging` | true | the launcher always writes it; not an option | not tracked | n/a |
| `discovery_sha256` | required with provider `game` or `dis... | the launcher always writes it; not an option | not tracked | n/a |
| `game_thread` | false | the launcher always writes it; not an option | not tracked | n/a |
| `puppet_probe` | false | the launcher always writes it; not an option | not tracked | n/a |
| `help_page` | false | always on in group play (hold F1, P) | Supported 2026-11-19 | me |
| `server_info` | false | always on in group play (hold F1, P) | Supported 2026-11-19 | me |
| `player_stats` | false | on with the notice token; the server rule decides whose | In development | me |
| `notices` | false | on in two-player play, off solo | Supported 2026-11-10 | me |
| `route_together` | false | on in group play | In development | everyone |
| `job_actions` | 'enemies'; 'boss' in test mode | written from the server rules (job_actions, job_saves, job_fallback, hostile) | not tracked | host |
| `job_saves` | false | written from the server rules (job_actions, job_saves, job_fallback, hostile) | not tracked | host |
| `job_arena_fallback` | false | written from the server rules (job_actions, job_saves, job_fallback, hostile) | not tracked | host |
| `job_token` | absent | taken from the server before each game when Publish jobs is on | not tracked | me |
| `hostile` | false (also in test mode) | written from the server rules (job_actions, job_saves, job_fallback, hostile) | Experimental 2026-11-23 | host |
| `online_server` | absent | the launcher writes it in group play | Supported 2026-11-18 | me |
| `strand_token` | absent | the launcher writes it in group play | not tracked | me |
| `strand_notices` | false | the launcher writes it in group play | Supported 2026-11-17 | me |
| `offer_strand` | false | on in group play; the server rule offer_old and My strand on this server decide | Supported 2026-11-17 | me |
| `server_world` | absent | written from the server rules world and free_build | Supported 2026-11-19 | host |
| `free_build` | false | written from the server rules world and free_build | not tracked | host |
| `chat` | false | on with the notice token; the server rule chat decides | Supported 2026-11-19 | everyone |
| `player_map` | false | on with the notice token; the server rule map decides | Supported 2026-11-19 | me |
| `player_hud` | false | on with the notice token; the server rule map decides | Experimental 2026-11-20 | me |
| `travel` | false | on in group play; the server rule travel (off by default) decides | In development | host |
| `player_colours` | false | on in group play; Settings: Your colour chooses | In development | me |
| `relay` | absent | the launcher writes it in group play | Supported 2026-11-18 | me |
| `relay_key` | absent | the launcher writes it in group play | not tracked | me |
| `relay_mode` | 'pairs' | the launcher writes it in group play | not tracked | me |
| `others_gear` | false | on in group play | Supported 2026-11-18 | me |
| `others_carry` | 0 | on in group play | Supported 2026-11-18 | me |
| `others_vehicles` | false | on in group play | Supported 2026-11-20 | me |
| `others_carts` | false | on in group play | Supported 2026-11-20 | me |
| `group_cargo` | false | on with the notice token (group_pings: always); the server rules cargo, enemies, together decide | Supported 2026-11-20 | everyone |
| `handover_key` | 72 (H) | written as H with group_handover | not tracked | me |
| `group_enemies` | false | on with the notice token (group_pings: always); the server rules cargo, enemies, together decide | Supported 2026-11-20 | everyone |
| `group_roads` | false | on with the notice token (group_pings: always); the server rules cargo, enemies, together decide | Supported 2026-11-20 | everyone |
| `group_orders` | false | on with the notice token (group_pings: always); the server rules cargo, enemies, together decide | In development | everyone |
| `group_together` | false | on with the notice token (group_pings: always); the server rules cargo, enemies, together decide | In development | everyone |
| `group_pings` | false | on with the notice token (group_pings: always); the server rules cargo, enemies, together decide | Experimental 2026-11-20 | everyone |

### Player-facing keys not exposed yet

| Key | Default | In the launcher | Status | Who must have it |
|---|---|---|---|---|
| `route_record_key` | 75 (K) | key choice: no key picker yet | not tracked | me |
| `job_board_key` | 0 (off) | key choice: no key picker yet | Experimental 2026-11-23 | me |
| `hostile_key` | 0 (off) | key choice: no key picker yet | not tracked | me |
| `group_markers` | false | In development | In development | everyone |
| `rider_pose` | false | In development | In development | me |
| `vehicle_push` | false | In development | In development | me |
| `others_death_pose` | false | In development | In development partly 2026-11-22 | me |
| `gestures` | false | In development | In development | me |
| `group_load` | false | In development | In development partly 2026-11-22 | everyone |
| `parked_vehicles` | false | In development | In development | everyone |
| `group_voidouts` | false | In development | In development | everyone |
| `group_replays` | false | In development | In development | everyone |
| `group_boss_replays` | false | In development | In development | everyone |
| `group_footpaths` | false | In development | In development | everyone |
| `group_wear` | false | In development | In development | everyone |
| `group_ziplines` | false | In development | In development | everyone |
| `group_board` | false | In development | In development | everyone |
| `group_pull_free` | false | In development | In development | everyone |
| `group_scan` | false | In development | In development | everyone |
| `group_roster` | false | In development | In development | everyone |
| `group_carry` | false | In development | In development | everyone |
| `fight_handoff` | false | In development | In development | everyone |

### Developer, lab and research keys

| Key | Default | In the launcher | Status | Who must have it |
|---|---|---|---|---|
| `presence_log_max_mib` | 8 | lab or research switch | not tracked | n/a |
| `self_tick` | false | lab or research switch | not tracked | n/a |
| `lab_godmode` | false | lab or research switch | Experimental 2026-11-25 | n/a |
| `mule_actor_pool` | 0 | lab or research switch | not tracked | n/a |
| `virtual_pad` | false | lab or research switch | not tracked | n/a |
| `auto_continue` | false | lab or research switch | not tracked | n/a |
| `impairment` | false | lab or research switch | not tracked | n/a |
| `link` | 'none' | lab or research switch | not tracked | n/a |
| `fault` | 'none' | lab or research switch | not tracked | n/a |
| `record_animation` | false | lab or research switch | not tracked | n/a |
| `test_fast_timers` | false | lab or research switch | In development | n/a |
| `discovery` | false | lab or research switch | not tracked | n/a |
| `discovery_hz` | 10 | lab or research switch | not tracked | n/a |
| `discovery_max_mib` | 32 | lab or research switch | not tracked | n/a |
| `discovery_animation_slots` | 0 | lab or research switch | not tracked | n/a |
| `debug_menu` | false | test mode opens it; for developers | Experimental 2026-11-23 | n/a |
| `test_mode.materials` | 85 (U) | details of test mode; defaults only | Experimental 2026-11-19 | n/a |
| `test_mode.stamina` | true | details of test mode; defaults only | Experimental 2026-11-19 | n/a |
| `test_mode.blood` | true | details of test mode; defaults only | Experimental 2026-11-19 | n/a |
| `test_mode.battery` | true | details of test mode; defaults only | Experimental 2026-11-19 | n/a |
| `job_arena_bosses` | false; true in test mode | Strandbox boss arenas; test mode turns them on | Experimental partly 2026-11-24 | n/a |
| `job_arena_preload_metres` | 500 | Strandbox boss arenas; test mode turns them on | not tracked | n/a |
| `others_weapon` | "" | research or comparison switch | not tracked | n/a |
| `body_rep_guard` | true | research or comparison switch | not tracked | n/a |
| `body_update_link` | 'true' only without 'body_rep_guard' | research or comparison switch | not tracked | n/a |
| `group_boss_higgs` | false | research readers with game addresses | Experimental 2026-11-23 | n/a |
| `group_boss_cliff` | false | research readers with game addresses | Experimental 2026-11-23 | n/a |
| `group_boss_higgs_unit_rva` | 65190008 ('0x3e2b878') | research readers with game addresses | not tracked | n/a |
| `group_boss_cliff_unit_rva` | 65185968 ('0x3e2a8b0') | research readers with game addresses | not tracked | n/a |

### Frozen two-player link keys

| Key | Default | In the launcher | Status | Who must have it |
|---|---|---|---|---|
| `udp_port` | slot ports | set by the launcher for the two-player lobby; never typed | not tracked | n/a |
| `peer_udp_port` | slot ports | set by the launcher for the two-player lobby; never typed | not tracked | n/a |
| `slot` | required | set by the launcher for the two-player lobby; never typed | not tracked | n/a |
| `peer` | absent | set by the launcher for the two-player lobby; never typed | not tracked | n/a |
| `peer_slot` | required with 'peer' | set by the launcher for the two-player lobby; never typed | not tracked | n/a |
| `role` | 'none' | set by the launcher for the two-player lobby; never typed | not tracked | n/a |
| `bind` | the route's local address | set by the launcher for the two-player lobby; never typed | not tracked | n/a |
| `partner` | 'off' | written by the launcher for a two-player lobby; not an option | not tracked | n/a |
| `partner_marker` | false | written by the launcher for a two-player lobby; not an option | Supported 2026-11-08 | n/a |
| `partner_vehicle` | false | written by the launcher for a two-player lobby; not an option | Supported 2026-11-14 | n/a |
| `passenger_key` | 74 (J) | two-player link experiment (frozen); not exposed | not tracked | n/a |
| `partner_cart` | false | written by the launcher for a two-player lobby; not an option | Supported 2026-11-14 | n/a |
| `partner_gear` | false | written by the launcher for a two-player lobby; not an option | Supported 2026-11-08 | n/a |
| `carry_visual` | false | written by the launcher for a two-player lobby; not an option | Supported 2026-11-13 | n/a |
| `partner_tag` | false | written by the launcher for a two-player lobby; not an option | Supported 2026-11-09 | n/a |
| `partner_likes` | false | two-player link experiment (frozen); not exposed | Experimental 2026-11-09 | n/a |
| `partner_poses` | true | two-player link experiment (frozen); not exposed | Supported 2026-11-14 | n/a |
| `partner_animation` | true | two-player link experiment (frozen); not exposed | Supported 2026-11-14 | n/a |
| `partner_shout` | false | two-player link experiment (frozen); not exposed | Experimental partly 2026-11-15 | n/a |
| `partner_shout_voice` | 0 | two-player link experiment (frozen); not exposed | not tracked | n/a |
| `partner_scan` | 'off' | two-player link experiment (frozen); not exposed | Experimental partly 2026-11-15 | n/a |
| `partner_vitals` | false | two-player link experiment (frozen); not exposed | Experimental partly 2026-11-15 | n/a |
| `share_enemies` | false | written by the launcher for a two-player lobby; not an option | Supported 2026-11-12 | n/a |
| `share_enemy_positions` | false | two-player link experiment (frozen); not exposed | Experimental 2026-11-16 | n/a |
| `enemy_position_pull` | false | two-player link experiment (frozen); not exposed | not tracked | n/a |
| `enemy_position_goal` | false | two-player link experiment (frozen); not exposed | not tracked | n/a |
| `share_orders` | false | written by the launcher for a two-player lobby; not an option | Supported 2026-11-12 | n/a |
| `share_order_units` | false | written by the launcher for a two-player lobby; not an option | Supported 2026-11-12 | n/a |
| `share_order_load` | false | two-player link experiment (frozen); not exposed | Experimental 2026-11-15 | n/a |
| `share_rewards` | false | two-player link experiment (frozen); not exposed | Experimental 2026-11-16 | n/a |
| `share_roads` | false | written by the launcher for a two-player lobby; not an option | Supported 2026-11-13 | n/a |
| `share_saved_structures` | false | written by the launcher for a two-player lobby; not an option | Supported 2026-11-14 | n/a |
| `share_story_orders` | false | two-player link experiment (frozen); not exposed | not tracked | n/a |
| `story_resync` | 'off' | two-player link experiment (frozen); not exposed | Experimental 2026-11-15 | n/a |
| `story_key` | 120 (F9) | two-player link experiment (frozen); not exposed | not tracked | n/a |
| `share_environment` | 'off' | written by the launcher for a two-player lobby; not an option | Supported 2026-11-12 | n/a |
| `join_at_host` | false | two-player link experiment (frozen); not exposed | Experimental undated | n/a |
| `join_move` | 'log' | two-player link experiment (frozen); not exposed | not tracked | n/a |
| `progress_mismatch` | 'warn' | two-player link experiment (frozen); not exposed | not tracked | n/a |

## The four lists

### Exposed and fine

The controls of Play, Saves, Challenges, Jobs, About, and in Settings: **Your name**, **Game folder**, **Find games on my network**, **Find friends on Tailscale**, **Invite only**, **Game port**, **Other players shown**, **Your colour**, **Rules of a new group world**, **Build other players' structures**, **Publish jobs from Strandbox** and the voice controls. Each says in the help line what it does, to whom and when. Server rules are all in **Server owner**, each with the server's own explanation.

### Exposed but unclear (now explained, with open points)

- **New group-play features** switches on seven keys at once (signals, shouts, rescue, hand-over, lost-cargo notices, materials, signs). The help line lists them. They are In development; the setting stays one switch because they were designed together.
- **Test mode (alpha)** applies to solo and two-player games only; in group play the server rule decides. The help line says so.
- **Two players, direct (legacy)** replaced the **Group server** check box: Host a game runs a group server unless it is ticked, and an earlier `group` setting is read once. **Shared world** runs the game's online layer between two players. The help lines say which is which.
- **Your colour** has no visible effect yet (the game does not tint the character); the help line says so.
- **Proximity voice**, **Open my router's port**, **Public servers** and the update controls are In development, so their help lines say "not yet tried in a real game".
- `max_log_mb` is read from `launcher.ini` and has no control; it is explained for people who edit the file.
- `quick_chat` had a key in `launcher.ini` and no control; it now has one on Group settings.

### Not exposed, and should be (added)

- `story_finish`: **Finish story orders**, `each` by default or `together`. In development. The server may set the
  style. See [Shared story cases](features/group-orders.md#shared-story-cases) for participation, waiting and recovery.
- `share_story_cases`, `story_take_cases`, `story_finish`, `story_last_case`, `story_delivered_cargo`: **Split story cargo** and four choices. Off by default. Experimental: tried with two and three players in orders 1 and 5; the three choices with two players in order 5. Everyone in the group must agree.
- `cutscene_skip`, `cutscene_vote_seconds`: **Skipping cutscenes** (Experimental: tried with two players in one order) and **Waiting for votes** (In development). The mod's `cutscene_together` is not offered: it is not wired in the mod yet, and the launcher does not write it.
- `quick_chat`: **Quick chat wheel**. In development.
- `spectate`, `group_bosses`, `host_fights`, `join_fights`, `group_enemy_positions`: Experimental; one checkbox each; the labels say which need everyone.
- `body_detail_metres`, `body_hide_metres`: two distances for far characters; the mod's defaults (30 m and never).

### Not exposed, and should be later

- The 22 player-facing keys In development or without a key picker (table above, "not exposed yet"): each moves to Group settings when its feature is Experimental or Supported (its row in [features.toml](../status/features.toml) says when).
- Key choices (`handover_key`, `route_record_key`, `strandbox_key`, `job_board_key`, `hostile_key`, `passenger_key`): need a key picker control; the defaults stay.
- A per-feature switch for the keys under **New group-play features**, once each is verified.

### Must not be exposed

| What | Why |
|---|---|
| Lab and research switches (`self_tick`, `lab_godmode`, `mule_actor_pool`, `virtual_pad`, `auto_continue`, `impairment`, `link`, `fault`, `record_animation`, `test_fast_timers`, `discovery*`, `presence_log_max_mib`) | They break or bypass the player build's protections or only serve a test; some are refused in release builds |
| `group_boss_higgs`, `group_boss_cliff` and their `*_unit_rva` addresses, `others_weapon`, `body_rep_guard`, `body_update_link`, `job_arena_bosses`, `job_arena_preload_metres`, `debug_menu`, `test_mode.*` | Research readers with game addresses, comparison switches and developer tools; a wrong value crashes or corrupts a game |
| The two-player link keys (`partner*`, `share_*` except story cases, `story_resync`, `story_key`, `join_at_host`, `join_move`, `progress_mismatch`, `enemy_position_*`, `passenger_key`) | Frozen experiments of the two-player link; the product direction is group play on a server. The launcher writes the working ones for a lobby and offers none as an option |
| `provider`, `required`, `logging`, `discovery_sha256`, `game_thread`, `puppet_probe`, `server`, `session`, `player_id`, `relay*`, `online_server`, `strand_token` | The launcher's own plumbing: a wrong value is a broken or unsafe session, not a preference |
| The network policy (`enforce`) and every key that would let a game reach the publisher's service | Rule 3 of AGENTS.md: never weakened by a setting |

## Findings

- The launcher turns on `group_orders`, `group_together`, `player_colours` and `travel`, which STATUS lists as In development, in every group session with the notice token of the server, with no control (the server rules `cargo`, `together` and `travel` can still turn the sharing off). Defaults are unchanged here; the owner decides whether they move under **New group-play features**.
- `rankings=on` crashed a game in a live run. The **Server owner** window lets the owner set it; the server's sentence for the value now warns (2026-11-30).
- The popups (**My strand on this server**, **Who I see**, the join screen, **Server owner**, **Import a collection**) carry their own explanations in their text; the option-text check covers the launcher window only.
