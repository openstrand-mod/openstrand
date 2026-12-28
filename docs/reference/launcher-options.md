# Launcher options

An audit of every option of OpenStrand: the keys of `mod.json`, the server rules and the launcher's own settings. It says what each one does, who it is for, whether the launcher shows it and where, whether it works in the game, and who must have it turned on. For contributors who add an option or change the launcher, and for maintainers who decide what players may change. The text players read is in `launcher/options_text.cpp`; `launcher/options_text_test.cpp` fails when a control or a `launcher.ini` key has no explanation.

- [Reading the tables](#reading-the-tables)
- [Summary](#summary)
- [Launcher controls and settings](#launcher-controls-and-settings)
- [Server rules](#server-rules)
- [Mod configuration keys](#mod-configuration-keys)
- [The four lists](#the-four-lists), with [what the launcher leaves out](#what-the-launcher-leaves-out)
- [Findings](#findings)

## Reading the tables

| Column | Meaning |
|---|---|
| Audience | Player (changes how the player's own game behaves), host (runs or administers a server), developer (lab, research or test) |
| In the launcher | A control (page and name), automatic (the launcher writes the key without a control of its own, from a server rule or because group play needs it), file only (`launcher.ini`, no control), or not exposed |
| Status | In the tables of mod keys: the status of the feature in [STATUS.md](../../STATUS.md) (Supported, Experimental, In development, Planned, with the date of its latest live check), which tracks verification for developers. "not tracked" means the key has no row of its own |
| Label | In the tables of launcher controls: the tag the player sees on the control and in its help line. "none" for a finished feature. "New — please test" for a story co-op feature that is built and not yet tried live with players (the testing focus of the release). "In development — not ready for testing" for a mode that is still being built (Strandbox, jobs, challenges, public servers, voice, fights, MULE options and similar). "Unfinished: ..." for a feature with a part that is not wired or a known fault, with what is missing |
| Who must have it | me (only this player's game), everyone (every player of the group, or the options do not fit together), host (the server's owner decides) |

The launcher shows every option that is built, each with its status tag (owner decision, 2026-12-04: it must be clear what is legacy, what is new and to be tested, and what is not ready). The options and their tags are in `launcher/options_text.cpp`; the check `options-text-test` fails when an option has no status. Verification detail is in [STATUS.md](../../STATUS.md). A key the mod does not act on is not offered (see [What the launcher leaves out](#what-the-launcher-leaves-out)).

The default of every option is the one in [configuration.md](configuration.md) and the launcher. A launcher that was never started (no `player_id`, no `story_finish` in `launcher.ini`) begins with the recommended play style instead (`launcher/advice.*`); saved choices are never changed. The launcher writes a key only in the sessions it applies to: group keys only in group play.

## Summary

| Group | Count |
|---|---|
| Launcher controls with an explanation | 161 |
| `launcher.ini` keys with an explanation | 89 |
| Mod configuration keys listed | 133 |
| Keys with a control of their own | 57 |
| Keys the launcher writes automatically | 44 |
| Developer, lab and research keys (never exposed) | 26 |
| Old key names kept in group play (not exposed) | 6 |
| Server rules | 50 |

Keys added to the launcher with this audit: 11 controls (the Group settings page: split story cargo and its two choices, the quick chat wheel, watching deliveries, story bosses together, MULEs in the same place, offering and joining fights, and the two distances for far characters). Added afterwards: 23 controls (the 19 built features that had none, the route, job board and shove keys, and the time within which players entering a cutscene vote together).

## Launcher controls and settings

Every row is a control of the launcher window or a key of `launcher.ini`, or both. The columns "applies" and "who" are the ones the player reads in the help line. The label column is the tag of the option (see [Reading the tables](#reading-the-tables)); a check box or radio button shows it in its own caption, and every control shows it in its help line.

### Play

| Option | Key | What it does | Applies | Who | Label |
|---|---|---|---|---|---|
| Your name | `name` | The name the other players see with your character. | next game start | me | none |
| Host a game |  | Start a game for friends to join on a group server: a shared story or each our own story. | now | me | none |
| Join a friend |  | Join a game a friend hosts with their group invite (`DSG-...`) code or link. | now | me | none |
| Play solo |  | Start the game with OpenStrand but nobody else. The Strandbox works too: F6 builds and tries jobs; publishing one needs a server. | now | me | none |
| The normal game |  | Start the game as it is, with your own saves and its own online service, and only the comfort switches you turn on. Nothing of co-op is in it. | now | me | none |
| No camera swing at BTs |  | When BTs are near, the picture stays where you look; the scanner still points at them. It turns on the game's own option for it. The same switch as in Group settings. | next game start | me | New — please test |
| No tip cards |  | The big cards with tips on the right of the picture stay away, all but a few the game always shows. You find every tip in the cuff links. The same switch as in Group settings. | next game start | me | New — please test |
| Pages after a delivery go by themselves |  | The score, the likes and the grade after a delivery run through without a key. You still get all of it. The same switch as in Group settings. | next game start | me | New — please test |
| Loading screens close by themselves |  | A loading screen that is done goes away without a key. The same switch as in Group settings. | next game start | me | New — please test |
| Skip scenes the game repeats |  | Scenes the game shows again and again, as handing in an order, the private room and the lift, are skipped by themselves; new ones play. The same switch as in Group settings. | next game start | me | New — please test |
| Skip every cutscene |  | Every cutscene that can be skipped is skipped by itself, the story too. The same switch as in Group settings. | next game start | me | New — please test |
| Fewer labels on loaded cargo |  | On your vehicles and carriers one package of each kind keeps its name and light, the rest have none. Cargo on the ground is marked as before. The same switch as in Group settings. | next game start | me | New — please test |
| No labels on loaded cargo |  | Packages on your vehicles and carriers have no name and no light. Cargo on the ground is marked as before, and so is the vehicle. The same switch as in Group settings. | next game start | me | New — please test |
| Public servers |  | The servers of the list, with their players and how quickly they answered. Select one and use the main button. | when clicked | me | In development — not ready for testing |
| Invite or address |  | Where to join. Paste a friend's group invite (`DSG-...`) code or an OpenStrand link. An old `DS-` invite, an address or empty text gives "paste a group invite (DSG-)". | when clicked | me | none |
| Main button |  | Does what the chosen mode says: hosts, joins, starts solo play or joins the selected public server. | when clicked | me | none |
| List address | `directory` | The address of the list of public servers. No list is built in: paste the address of one you trust. Only the request for the list is sent. | now | me | In development — not ready for testing |
| Refresh |  | Asks the list for its servers again and measures how quickly each one answers. | when clicked | me | In development — not ready for testing |
| Region |  | Shows only the servers of one region. The best-server button chooses among them. | now | me | In development — not ready for testing |
| Join the best server |  | Asks the list for the least busy server of your region and joins it. | when clicked | me | In development — not ready for testing |
| Public servers |  | The servers of the list, with their players and how quickly they answered. Select one and use the main button. | when clicked | me | In development — not ready for testing |
| Mute |  | Stops sending your voice to the others until you click it again. You still hear them. | now | me | In development — not ready for testing |
| Deafen |  | Stops playing the others' voices and your own until you click it again. | now | me | In development — not ready for testing |
| Stop voice |  | Turns proximity voice off for this game. Choose a voice mode in Settings to use it again. | now | me | In development — not ready for testing |
| My strand on this server |  | Opens your choices on this group server: what of your builds you share, which of your friends you see and who sees you. | when clicked | me | In development — not ready for testing |
| Server owner |  | Opens the controls of the server you host: its players, what waits for your review and its rules. | when clicked | host | In development — not ready for testing |
| Invite code |  | The code friends paste under Join a friend to join you. Anyone who has it can join, so share it only with people you want. | now | host | none |
| Copy invite |  | Copies your invite code so you can send it to your friends. | when clicked | me | none |
| Shared story | `host_story` | This PC runs the group server and everyone plays the same story. A friend who joins starts from your newest save the first time (with no save of yours on the server yet, a New Game together, they join the group's new story empty), then continues their own. Your newest save is kept on the server. | only as host | host | none |
| More to play | `host_world` | Your server has quests for three sides, world events every 20 minutes, homes that stay and a place to meet, for everyone who joins ([The world that is ready](../hosting/ready-world.md)). In the game F11 opens the list. It goes with a shared story as well as with your own. Off: only the story and what you build. | only as host | host | none |
| Each our own story |  | This PC runs the group server and everyone plays their own story with their own saves. Players who are near each other see each other. | only as host | host | none |
| Change playthrough |  | Opens the list of your playthroughs. A playthrough is one story with its own saves. You can switch, start a new one, rename, remove, or undo the last host save. | when clicked | me | none |

### Saves

| Option | Key | What it does | Applies | Who | Label |
|---|---|---|---|---|---|
| Open co-op save folder |  | Shows the folder where your co-op saves are kept. Co-op play never writes to your ordinary saves. | when clicked | me | none |
| Back up co-op saves |  | Copies your co-op saves into a backup folder, so you can go back to them. | when clicked | me | none |
| Copy my saves into co-op |  | Copies your ordinary saves into the co-op folder as a starting point. The ordinary saves stay as they are. | when clicked | me | New — please test |
| Test saves |  | Saves made for testing: a new game, or a game far along. They are used only for co-op play. | when clicked | me | none |
| Use this test save |  | Puts the selected test save in your co-op folder. The save you had there is kept in a backup folder. | when clicked | me | none |
| Get test saves |  | Opens the page in your browser where the test saves can be downloaded. Nothing is installed until you choose a save. | when clicked | me | none |

### Challenges

| Option | Key | What it does | Applies | Who | Label |
|---|---|---|---|---|---|
| Recorded routes |  | The routes you recorded in the game with K, newest first. Select one to give it rules. | when clicked | me | In development — not ready for testing |
| Challenge name |  | The name other players see for this challenge. | when clicked | me | In development — not ready for testing |
| Corridor |  | How wide the allowed path around the route is, in metres. Leaving it for too long fails the run. | when clicked | me | In development — not ready for testing |
| Start zone |  | The size of the circle around the start, in metres. The clock starts when you leave it into the corridor. | when clicked | me | In development — not ready for testing |
| Finish zone |  | The size of the circle around the finish, in metres. Reaching it ends the run. | when clicked | me | In development — not ready for testing |
| Grace |  | How many seconds you may stay outside the corridor before the run fails. | when clicked | me | In development — not ready for testing |
| Time limit |  | The minutes a run may take. 0 means no limit. | when clicked | me | In development — not ready for testing |
| Cases to carry |  | The fewest cases you must carry during the run. 0 means no rule. | when clicked | me | In development — not ready for testing |
| No vehicles |  | Forbids bikes, trucks and riding along on another player's vehicle during the run. | when clicked | me | In development — not ready for testing |
| Copy string |  | Copies the challenge as a line of text that you can send to anyone, who can then paste it to run it. | when clicked | me | In development — not ready for testing |
| Run it next game |  | Makes this challenge the one your next game runs. | next game start | me | In development — not ready for testing |
| Publish on the group server |  | Puts the challenge on your group server for its players to run, if the server's rules allow it. | when clicked | me | In development — not ready for testing |
| Paste a challenge |  | Where you paste the text of a challenge someone sent you. | when clicked | me | In development — not ready for testing |
| Server's challenges |  | The challenges published on your group server. Select one to run it. | when clicked | me | In development — not ready for testing |
| Refresh the server's challenges |  | Asks your group server for its challenges again. | when clicked | me | In development — not ready for testing |
| Run this challenge next game |  | Makes the challenge you pasted or selected the one your next game runs. | next game start | me | In development — not ready for testing |
| Run no challenge |  | Your next game runs no challenge. | next game start | me | In development — not ready for testing |
| Your runs |  | Your finished runs. A run of a challenge from the server can be sent to its board. | when clicked | me | In development — not ready for testing |
| Send to server |  | Sends the selected run to the board of its challenge on the group server. | when clicked | me | In development — not ready for testing |

### Playthroughs window

Opened by **Change...** on **Play**.

| Option | Key | What it does | Applies | Who | Label |
|---|---|---|---|---|---|
| Playthroughs |  | Your stories, each with its own saves: its kind, the place and play time of its newest save, and when you last played it. Select one to read about it. | when clicked | me | none |
| About this playthrough |  | What the selected playthrough is, its newest save, what it starts from on a server, and how many earlier save sets are kept in its history. | when clicked | me | none |
| When you join its server |  | For a story that belongs to a group server: which save it starts from. A server can decide this for all its players, and then the host decides. | next game start | me | none |
| Name |  | The name for a new playthrough, or the new name for the selected one. Only you see it. | when clicked | me | none |
| New playthrough |  | Makes an empty playthrough with the name you typed. Your other playthroughs keep their saves. Use this playthrough then starts a new story in it. | when clicked | me | none |
| Rename |  | Gives the selected playthrough the name you typed. Its saves are not touched. | when clicked | me | none |
| Use this playthrough |  | Makes the selected playthrough the one you play. The one you leave keeps its saves, and nothing is deleted. Not while the game runs. | when clicked | me | none |
| Undo last host save |  | Puts back the save that the last host save replaced in the selected playthrough. The save that is there now goes to its history. | when clicked | me | none |
| Remove (to the trash) |  | Moves the selected playthrough with its saves to the trash folder. Nothing is deleted, and the one you are playing cannot be removed. | when clicked | me | none |
| Close |  | Closes this window. Everything you did here is already done and saved. | when clicked | me | none |

### Jobs

| Option | Key | What it does | Applies | Who | Label |
|---|---|---|---|---|---|
| Sort jobs |  | Chooses the order of the job list. | now | me | none |
| Filter jobs |  | Shows only the jobs of one kind. | now | me | none |
| Refresh |  | Asks your server for its jobs again. | when clicked | me | none |
| Jobs |  | The jobs on your server. Choose one to see what it is about. | when clicked | me | none |
| Job details |  | What the selected job does and which rules of your server it needs. | when clicked | me | none |
| Paste a job |  | Where you paste a job's link or its text. | when clicked | me | none |
| Look at it |  | A link opens the job on the main server. A text shows what the job is about; the server's rules still decide whether it may run. | when clicked | me | none |
| Copy a job |  | Copies the selected job as a line of text that you can send to anyone. | when clicked | me | none |
| Like |  | Gives the selected job a like. | when clicked | me | none |
| Unlike |  | Takes your like back from the selected job. | when clicked | me | none |
| How to play it |  | Chooses how the job is played: together, as a race or as a hostile race where runners may shove each other. | when clicked | me | none |
| Begin my next game with it |  | Your next game on this server begins with this job, if its rules allow it. | next game start | me | none |
| Begin without it |  | Takes the chosen job away. Your next game starts without it. | next game start | me | none |
| Ideas for your own |  | Opens a page with jobs to build in the game, step by step. | when clicked | me | none |

### Settings

| Option | Key | What it does | Applies | Who | Label |
|---|---|---|---|---|---|
| Game folder | `game` | The folder of the game that OpenStrand starts. With Steam it must be the folder Steam has registered; the Epic Games Store copy works from its own folder. | next launcher start | me | none |
| Other players shown | `others_drawn` | How many of the nearest other players are drawn as full characters, from 0 to 32. More cost frame rate. The rest show on the map. | next game start | me | none |
| Game port | `port` | The network port a game you host uses, with the next one; a group server you host uses the port 100 higher. Change it only if another program needs the default. | next game start | me | none |
| Build other players' structures | `build_received` | Builds the structures the server hands your game at once, even where the game's own spacing and area checks would stop them. One may overlap something in your world. | next game start | me | none |
| Show every setting (Settings page) | (none: `show_all_settings`) | The same switch as on Group settings. Here it shows the settings few players need: the game port, publishing jobs, the rules of a new world and invite links. | now | me | none |
| Publish jobs from Strandbox | `publish_jobs` | Lets your game publish jobs to the group server and report runs. The start fails if the server refuses. | next game start | me | In development — not ready for testing |
| Open my router's port | `port_mapping` | While you host, asks your router to forward the port so friends outside your home can join. The router is asked to close it again when you stop. | only as host | host | In development — not ready for testing |
| Rules of a new group world | `group_policy` | Which rules a new group world starts with: friends share everything, a solo archive keeps one player, public asks for members and review. A world that exists keeps its rules. | only as host | host | none |
| Proximity voice | `voice_mode` | Talk to players near you in the game. Push to talk sends while you hold the key; voice activation sends when you speak. The server must allow it. | next game start | me | In development — not ready for testing |
| Push-to-talk key | `voice_ptt` | The key you hold to talk when the mode is push to talk. | next game start | me | In development — not ready for testing |
| Voice volume | `voice_volume` | How loud the other players' voices are, in percent. | now | me | In development — not ready for testing |
| Microphone | `voice_input` | The microphone that your voice is taken from. | next game start | me | In development — not ready for testing |
| Playback device | `voice_output` | The speakers or headset the other players' voices play on. | next game start | me | In development — not ready for testing |
| Open invite links here |  | Makes links that start with openstrand:// open in this launcher, for your Windows user only. | when clicked | me | none |

### Group settings

| Option | Key | What it does | Applies | Who | Label |
|---|---|---|---|---|---|
| Story with friends |  | Recommended. Friends who play the story together, with every new co-op feature on: cases of a shared order are one set, cargo is handed over and loaded, finishing early needs agreement, cutscenes are voted on. | next game start | everyone in the group | none |
| Stay together |  | For a group that does everything side by side: every case is needed and everyone votes. One player who is away holds up the others. | next game start | everyone in the group | New — please test |
| Own pace |  | Sets the group settings so that you see each other and play your own stories side by side, nobody waits for anybody and the new co-op features are off. | next game start | me | none |
| Use the recommended settings |  | Puts every group setting back to the recommended style. Your keys and distances stay as they are. | when clicked | me | none |
| Everyone uses my choices | `style_for_all` | When you host a group server, everyone who joins uses your group settings for that session. Quick chat, gestures, the player list and keys stay theirs. Their saved settings are not changed. | only as host | host | none |
| More to play was turned on | `world_was_set` | Remembers that this launcher turned on more to play on your server, so that turning it off can take it back. | only as host | host | none |
| Style set on the server | `style_was_set` | Remembers that this launcher set the play style of your server, so that turning it off can take it back. | only as host | host | none |
| Show every setting | `show_all_settings` | Shows each group setting with what your present choice means, and on Settings the ones few players need. Off shows only the style. | now | me | none |
| Finish story orders | `story_finish` | Finish alone, or meet at your destinations first. Needs Split story cargo. The host may have set this. | next game start | everyone in the group | New — please test |
| Leading story orders | `story_lead` | Each player starts and finishes their own story orders, or one player leads each main or sub order and the others leave it to them and take their result. The host may have set this. | next game start | everyone in the group | New — please test |
| Finishing early | `story_early_finish` | Handing in a story order with cases missing: as the game allows, only when every friend with the order agrees (hold F10), or only with every case. Needs Split story cargo. The host may have set this. | next game start | everyone in the group | New — please test |
| Questions as dialogs | `story_dialogs` | When a friend asks to finish a story order early, the question opens as a dialog of the game's own (Agree, Decline, Later); your own question shows who agreed, with a way to withdraw it. Needs Finishing early to ask. | next game start | me | New — please test |
| Watching a friend's cutscene | `cutscene_watch` | A friend's cutscene starts for you and moves you there: never, near (120 m) or anywhere. Automatic is near in a shared story, never in your own. Private rooms and short cutscenes never move you. The host may have set this. | next game start | everyone in the group | New — please test |
| Distance of near | `cutscene_watch_metres` | How many metres from a friend's cutscene you still count as near, from 0 (no limit) to 100000. The default is 120. | next game start | everyone in the group | New — please test |
| Shortest cutscene that moves you | `cutscene_short_seconds` | Cutscenes shorter than this many seconds, from 0 (any length) to 600, never move you; they may still start where you are. The default is 15. | next game start | everyone in the group | New — please test |
| Skipping cutscenes | `cutscene_skip` | Players in the same cutscene vote to skip it, or each skips alone. Holding F10 for 3 seconds always skips it for you alone. The host may have set this. | next game start | everyone in the group | New — please test |
| Waiting for votes | `cutscene_vote_seconds` | How many seconds, from 10 to 120, you wait for the others to vote before you can skip alone. Does nothing while everyone skips alone. | next game start | everyone in the group | New — please test |
| Players in a cutscene together | `cutscene_window_seconds` | How many seconds apart, from 10 to 600, players can enter the same cutscene and still vote together. Does nothing while everyone skips alone. | next game start | everyone in the group | New — please test |
| Quick chat wheel | `quick_chat` | Hold X in the game to pick one of eight fixed lines to say to the group. Needs text chat on the server. | next game start | me | New — please test |
| Watch other players' deliveries | `spectate` | Watch a player near you make a delivery through their view, from the player list (hold O). Needs Player list and other players shown. | next game start | me | New — please test |
| Story bosses together | `group_bosses` | Players near each other fight a story boss together, with one health bar for all of them. | next game start | everyone in the group | New — please test |
| Fights together | `group_fights` | A fight with catchers in your game is offered to the players near you, who may join as visitors, and your game joins the fights they offer. One box writes the mod keys `host_fights` and `join_fights` with the same value. | next game start | everyone in the group | New — please test |
| MULEs and BTs react to every Sam | `group_enemy_authority` | The MULEs and Homo Demens of a camp go for the player they would fight, in whichever game, and hits count for everyone. BTs go for whoever they hear, and you see it. Needs the server to share enemies and other players shown. | next game start | everyone in the group | New — please test |
| Simple characters beyond | `body_detail_metres` | Beyond this distance, in metres, other players' characters cast no shadow and have no cloth. 0 never simplifies. This saves frame rate. | next game start | me | none |
| Hidden characters beyond | `body_hide_metres` | Beyond this distance, in metres, other players' characters are hidden and shown as markers. 0 never hides. This saves frame rate. | next game start | me | none |
| Help a caught player struggle free | `group_pull_free` | Press N next to a player caught by a BT to help them struggle free. Needs other players shown. | next game start | everyone in the group | New — please test |
| Carry a player who is down | `group_carry` | Press H next to a player who is down or caught to carry them, and again to set them down. Needs other players shown. H is also the hand-over key: it carries while a player near you is down or caught, and hands over otherwise. | next game start | everyone in the group | New — please test |
| Load cargo onto a friend's vehicle | `group_load` | Press the hand-over key next to another player's truck, bike or carrier to load the cargo you hold onto it. Needs other players shown and a server that keeps the cases. | next game start | everyone in the group | New — please test |
| Gestures | `gestures` | Keys 1 to 5 on the number pad make your character gesture, and the players near you see it. Group play only. | next game start | me | New — please test |
| Player list | `group_roster` | Hold O to list the players on the server with distance and state. [ and ] mark one and show where they are; the camera does not follow them. Needs other players shown. | next game start | me | New — please test |
| Share Odradek scans | `group_scan` | When you scan, the players near you are told what it found, as a message and marks. Needs other players shown. | next game start | everyone in the group | Unfinished: the game's own scan reveal is not shown for another player's scan |
| Share map pins | `group_markers` | The pins you put on your map show on the other players' maps with your name, and theirs on yours. The server's map rule must allow it. | next game start | everyone in the group | New — please test |
| Seated riders | `rider_pose` | A player who rides along on a truck or bike (J) sits in the seat and is set down beside it, instead of standing on it. Needs other players shown. | next game start | me | New — please test |
| Solid vehicles | `vehicle_push` | Other players' vehicles are solid: you cannot walk through them, and your own vehicle is moved out of theirs. Needs other players shown. | next game start | me | New — please test |
| Vehicles left for the others | `parked_vehicles` | A truck or bike you leave for 3 seconds is offered to the other players. The first to get in takes it. The server's cargo rule must allow it. | next game start | everyone in the group | New — please test |
| Share voidout craters | `group_voidouts` | A crater left by a voidout appears in the other players' games at the same place. Needs a group server that shares enemies. | next game start | everyone in the group | New — please test |
| Footpaths walked together | `group_footpaths` | Paths other players walked are asked for and handed to your game, the most walked first. The server's footpath rule must allow it. | next game start | everyone in the group | New — please test |
| Timefall wear in step | `group_wear` | A shared structure wears the same in every game: yours follows the builder's. Needs a group server that shares structures. | next game start | everyone in the group | New — please test |
| Ziplines across players | `group_ziplines` | The ziplines other players built join your network: broken links are repaired and levels are shared. Needs Build other players' structures in Settings. | next game start | everyone in the group | New — please test |
| Shared delivery board | `group_board` | Press P, then Next page, to see the other players' active orders with destination and cargo. The server's board rule must allow it. | next game start | everyone in the group | New — please test |
| Signals of players near | `group_signals` | Players near you who are down, caught or calling are told to you by name, with their blood and stamina. Needs other players shown. | next game start | everyone in the group | New — please test |
| Shouts | `group_shout` | A call from a player within 80 m is voiced on their body. Needs Signals of players near. | next game start | everyone in the group | New — please test |
| Blood for a player who is down | `group_rescue` | Press N next to a player who is down or caught to give them blood. Needs other players shown. | next game start | everyone in the group | New — please test |
| Lost cargo notices | `lost_cargo_notices` | You are told when another player delivers cargo you lost. Needs the server's notice key, which a current server gives. | next game start | everyone in the group | New — please test |
| Materials and repairs together | `group_materials` | The materials and repairs of a shared structure follow the structure, whoever pays. Needs a group server that shares structures. | next game start | everyone in the group | New — please test |
| Signs at once | `group_signs` | Signs other players put up stand in your game within seconds. Needs a group server that shares structures. | next game start | everyone in the group | New — please test |
| Mod status screen | `status_screen` | Press F5 in the game to see what OpenStrand is doing: the server, the features that run, and the ones that do not work and why. A short message also says when a feature stops working. Needs nothing else; works in every mode. | next game start | me | New — please test |
| Drawing over the game | `overlay` | The card on the title screen, the scoreboard of a match, the job finder and building from the air are drawn over the game's picture. Turn it off if the picture flickers or the game stops at the start. Needs nothing else; works in every mode. | next game start | me | New — please test |
| Group menu | `group_menu` | Tap F4 in the game: what waits for you, what you have and who has your things, what happened, and what can be taken back. Held, F4 shows the group panel. Needs Drawing over the game. Off: F4 only shows the panel. | next game start | me | New — please test |
| What happened while I was away | `group_menu_news` | When you come back, a card says once what your friends did with your cargo and how far the story got. Needs Group menu. Off: only the menu has it. | next game start | me | New — please test |
| Ruined story packages can be replaced | `replace_ruined_cargo` | When a package of a main order is ruined, the order goes on. Open any terminal and you get a new one, also for one you left behind. Bombs, people you carry and voidouts still end the order. Needs nothing else; works in every mode. | next game start | me | New — please test |
| People on the way | `people_on_way` | Porters and preppers walk the roads of a server, on paths that players walked. Your own way on foot is sent for it, without your name. Off: you meet none, and nothing of where you walk is sent. Needs a server that has them. | next game start | me | New — please test |
| Keep my own look in the host's save | `keep_own_look` | Your own glasses, cap, suit colour and worn hats are put back after the host's save loads, and a change at a locker is remembered. Hats the save lacks are not put on. Needs nothing else; works in every mode. | next game start | me | New — please test |
| Tell me when the group is further on | `story_catch_up` | When others finished orders while you were away, the launcher asks at the start whether you go on from there. Your own save is kept and can be put back. Needs a server that keeps the group's story save. | next game start | me | New — please test |
| Offer my story to the group | `story_offer` | After an order you finished, your save goes to the group's server, so whoever was away can go on from it. It holds your account number. Off: your saves stay on this PC. Needs a server that keeps the group's story save. | next game start | me | New — please test |
| No camera swing at BTs | `skip_bt_camera` | When BTs are near, the picture stays where you look; the scanner still points at them. It turns on the game's own option for it. For players who know the game. Needs nothing else; works in every mode and alone. | next game start | me | New — please test |
| No tip cards | `hide_tips` | The big cards with tips on the right of the picture stay away, all but a few the game always shows. You find every tip in the cuff links. It sets the game's own option for them. For players who know the game. Needs nothing else; works in every mode and alone. | next game start | me | New — please test |
| Pages after a delivery go by themselves | `skip_results` | The score, the likes and the grade after a delivery run through without a key. You still get all of it. For players who know the game. Needs nothing else; works in every mode and alone. | next game start | me | New — please test |
| Loading screens close by themselves | `skip_loading_wait` | A loading screen that is done goes away without a key. For players who do not read the tips. Needs nothing else; works in every mode and alone. | next game start | me | New — please test |
| Skip scenes the game repeats | `skip_known_scenes` | Scenes the game shows again and again, as handing in an order, the private room and the lift, are skipped by themselves; new ones play. In a group with a vote it votes for you. Needs nothing else; works in every mode and alone. | next game start | me | New — please test |
| Skip every cutscene | `skip_all_scenes` | Every cutscene that can be skipped is skipped by itself, the story too. In a group with a vote it votes for you. For players who have seen it all. Needs nothing else; works in every mode and alone. | next game start | me | New — please test |
| Fewer labels on loaded cargo | `few_cargo_labels` | On your vehicles and carriers one package of each kind keeps its name and light, the rest have none. Cargo on the ground is marked as before. For players who know the game. Needs nothing else; works in every mode and alone. | next game start | me | New — please test |
| No labels on loaded cargo | `no_cargo_labels` | Packages on your vehicles and carriers have no name and no light. Cargo on the ground is marked as before, and so is the vehicle. For players who know the game. Needs nothing else; works in every mode and alone. | next game start | me | New — please test |
| My character | `my_character` | Others see you as this character, and with See myself as my character on, so do you. A few characters that draw nothing outside their cutscene are not offered, and a server may allow only some. Sam, Fragile and Cliff (naked) are naked on purpose. | next game start | me | New — please test |
| Colour of Sam's suit | `suit_color` | All 17 colours of the private room, also those you have not earned yet. Your friends see it too. The group menu changes it while you play. A colour you then pick in the private room stays. A character other than Sam keeps its own clothes. | next game start | me | New — please test |
| My gear when I go on from another save | `story_take_gear` | When another player's save takes the place of yours: keep your own gear and lockers, get both, or play with what that save has. What you do not play with is kept; F9 in the game gives it to you. Needs a server that shares cargo and keeps the group's story save. | next game start | me | New — please test |
| Host's cargo in my game | `joiner_cargo` | First join of a shared story: your game holds a copy of the host's loose cargo. Ask shows a question in the game; Keep, Story cargo and gear only, or Put aside what the host carries answer it for you. Put aside items are kept safe on the server; F9 in the game gives them back. | next game start | me | New — please test |
| Show other players as their characters | `show_characters` | See the other players as the characters they chose. A player may pick a naked body on purpose (Sam, Fragile or Cliff, as in their cutscenes): that is not a fault. Off draws everyone as Sam, which is easier on a weak PC. | next game start | me | New — please test |
| See myself as my character | `self_character` | See yourself as the character you picked, not only the others. You are Sam again in the private room, while your clothes change, in loads and cutscenes. Off keeps your own Sam. | next game start | me | New — please test |
| Story orders on screen | `story_panel` | A strip under the order tracker says what a shared story order waits for. Hold F4 for the group panel: every case and who has it, the players, the rules, open questions. Group play only. | next game start | me | New — please test |
| Story cases on the map | `case_markers` | The cases of your shared story orders show where they lie on the ground, and the map marks each one. A friend carrying one is marked on their own marker. Group play only. | next game start | me | New — please test |
| Boss Battle replays together | `group_replays` | A Boss Battle replay you start also starts in the private rooms of players who chose this, and you fight one boss. Needs a group server that shares enemies, and Story bosses together for one shared boss. | next game start | everyone in the group | In development — not ready for testing |
| Key to record a route | `route_record_key` | The key that records a route in the game and starts a challenge at its start. K is the default. F2, J, F9 and the hand-over key cannot be used, and a key the mod already uses is warned about. | next game start | me | none |
| Key for the job board | `job_board_key` | A key that opens the job board in the game, besides the menu on F7. Off keeps F7 only. Needs jobs: queue one or turn on Publish jobs from Strandbox. | next game start | me | In development — not ready for testing |
| Key to hand cargo over | `handover_key` | The key that hands your cargo to the player next to you, takes what they offer and loads cargo onto a friend's vehicle. H is the default; it also carries a player who is down or caught, otherwise it hands over. J, F9 and the route key cannot be used. | next game start | me | New — please test |
| Key to shove in a hostile race | `hostile_key` | A key that shoves a nearby runner in a hostile race. Off leaves only the job's own shove. Needs a job queued as hostile. | next game start | me | In development — not ready for testing |
| Key for Strandbox | `strandbox_key` | A key that opens Strandbox, the job editor, in the game, besides the menu on F7. F6 is the default. Off keeps F7 only. Needs Publish jobs from Strandbox in Settings. | next game start | me | In development — not ready for testing |

### About

| Option | Key | What it does | Applies | Who | Label |
|---|---|---|---|---|---|
| How to play with friends |  | Shows step by step how to play with friends, for the one who hosts and the ones who join. F1 does the same. | when clicked | me | none |
| First time here? |  | The same guide, offered on the first page until you have a co-op save or close the note. | when clicked | me | none |
| Ask on Discord |  | Opens our Discord in your browser: ask when something does not work, or look for people to play with. | when clicked | me | none |
| Project and issue tracker |  | Opens the OpenStrand page in your browser, where you can report a problem. | when clicked | me | none |
| Send diagnostics |  | Saves a zip of logs for a bug report on your desktop. Nothing is uploaded. Look inside before you share it. | when clicked | me | none |
| Remove OpenStrand |  | Takes OpenStrand out of the game folder. Your co-op saves and settings stay. | when clicked | me | none |
| Check for updates |  | Asks the release page whether a newer version exists. Nothing about you is sent. | when clicked | me | In development — not ready for testing |
| Download and install |  | Downloads the newer version, checks it and installs it. | when clicked | me | In development — not ready for testing |
| Skip this version | `update_skipped` | Stops the launcher from offering this version again. A later one is still offered. | when clicked | me | In development — not ready for testing |
| Check once a day | `update_check` | Asks the release page for a newer version once a day. Nothing about you is sent. | next launcher start | me | In development — not ready for testing |
| Offer pre-releases | `update_prereleases` | Also offers release candidates, which are newer but less tested. | next launcher start | me | In development — not ready for testing |

### Keys of launcher.ini without a control

| Option | Key | What it does | Applies | Who | Label |
|---|---|---|---|---|---|
| Last mode | `choice` | Remembers whether you last chose to host, join, play solo or use a public server, so the launcher opens on it. | next launcher start | me | none |
| Chosen challenge | `challenge` | The challenge your next game runs. It is cleared with Run no challenge. | next game start | me | In development — not ready for testing |
| Queued job | `queued_job` | The job your next game on a group server starts. It is cleared once the game has started. | next game start | me | In development — not ready for testing |
| Server of the queued job | `queued_job_server` | The server the queued job was chosen on. The job starts only there. | next game start | me | In development — not ready for testing |
| Mode of the queued job | `queued_job_mode` | How the queued job is played: together, as a race or as a hostile race. | next game start | me | In development — not ready for testing |
| Damage you opted in to | `queued_job_damage` | For a queued hostile race: how hard runners can hurt each other, as the server's rule said when you queued it (stamina only, or full damage). A server that says another asks you again. | next game start | me | In development — not ready for testing |
| Group key | `group_secret` | A secret number that makes your group's invite the same every time. Do not change it, or your friends need a new invite. | only as host | host | none |
| Defaults upgraded | `defaults_version` | Remembers that this launcher turned the new co-op features on once, so it does not do it again. Do not change it. | next game start | me | none |
| Player number | `player_id` | A random number the launcher made once so servers can tell players apart. It says nothing about you. Do not change it. | next game start | me | none |
| Last update check | `update_last` | When the launcher last asked for a newer version. It decides when the daily check is due. | next launcher start | me | In development — not ready for testing |
| Log size limit | `max_log_mb` | The most disk space, in megabytes, that the launcher's and the game's logs may use. Only this file sets it. | next launcher start | me | none |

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
| `powers` | Huge leaps and vehicles that change, for everyone outside a run | Server owner (list and value) | host |
| `test_mode` | Test mode for everyone on the server | Server owner (list and value) | host |
| `footpaths`, `footpath_days` | Whose walked paths are shared and how long they last | Server owner (list and value) | host |
| `stats`, `dashboard` | Whose statistics players see; who reads the web dashboard | Server owner (list and value) | host |
| `characters` | Which characters players may appear as: all, recommended, sam or a list of keys | Server owner (list and value; group Other) | host |
| `rankings` | The game's own leaderboards; off in every preset because of a game crash in its gateway reader | Server owner (list and value); warns when set to on | host |
| `voice` | Proximity voice on the relay | Server owner (list and value) | host |
| `travel`, `travel_cases`, `travel_cooldown` | Fast travel to another player | Server owner (list and value) | host |
| `jobs`, `job_actions`, `job_saves`, `job_fallback`, `job_board` | Who publishes jobs and what jobs may do | Server owner (list and value) | host |
| `hostile`, `friendly_fire`, `hostile_damage`, `hostile_hit_cap`, `hostile_budget`, `hostile_round_blood` | Hostile mode, its protection of friends and how hard players can hurt each other | Server owner (list and value) | host |

Not in the launcher, and not meant to be: the server program's command-line options (`--relay-players`, `--broadcast-near`, `--limit-loopback`, `--no-ip-limits`, the owner key file, the linking options). The launcher starts its own server with the options it needs; a rented server is set up with `deploy/vps`.

## Mod configuration keys

Every key of [configuration.md](configuration.md) except the [retired keys](configuration.md#retired-keys) (accepted and ignored since 0.3.5) and `discovery_*_rva`, the eight research addresses of the discovery worker (developer; never exposed). The first two tables are player-facing, the last three developer-facing. "Status" is the status of the feature the key belongs to.

### Keys with a control of their own

| Key | Default | In the launcher | Status | Who must have it |
|---|---|---|---|---|
| `nickname` | required | Play: Your name | not tracked | me |
| `max_log_mb` | 200 | launcher.ini only (no control) | not tracked | me |
| `test_mode` | absent (off) | the server rule in group play; the launcher has no box (removed 2026-12-04) | Experimental 2026-11-19 | host |
| `route` | absent | Challenges: Run it next game | Experimental 2026-11-18 | me |
| `jobs` | false; true in test mode | Settings: Publish jobs from Strandbox | Experimental 2026-11-23 | me |
| `job` | absent | Jobs: Begin my next game with it | not tracked | me |
| `job_mode` | the job's first mode | Jobs: Begin my next game with it | not tracked | me |
| `strandbox` | false; true in test mode when `jobs` ... | Settings: Publish jobs from Strandbox | Experimental 2026-11-23 | me |
| `strandbox_key` | 117 (F6) with 'strandbox', else 0 | Group settings: Key for Strandbox (with Publish jobs from Strandbox) | In development | me |
| `lost_cargo_notices` | false | Group settings: its own box under New — please test | In development | everyone |
| `build_received` | false | Settings: Build other players' structures | Supported 2026-11-17 | me |
| `build_social` | false | Settings: Build other players' structures | In development | me |
| `quick_chat` | false | Group settings: Quick chat wheel | In development | me |
| `show_others` | 'everyone' | My strand on this server: Who I see (kept on the server) | not tracked | me |
| `others` | 0 | Settings: Other players shown | Supported 2026-11-18 | me |
| `body_detail_metres` | 30 | Group settings: Simplified / Hidden beyond (m) | not tracked | me |
| `body_hide_metres` | 0 | Group settings: Simplified / Hidden beyond (m) | not tracked | me |
| `spectate` | false | Group settings: Watch other players' deliveries | Experimental 2026-11-22 | me |
| `group_handover` | on (launcher) | written with the server\'s notice token and other players drawn; no setting | Experimental 2026-11-21 | everyone |
| `group_enemy_authority` | false (launcher: on) | Group settings: MULEs and BTs react to every Sam | Experimental 2026-12-02 | everyone |
| `group_bosses` | false | Group settings: Story bosses together | Experimental 2026-11-23 | everyone |
| `group_materials` | on (launcher) | Group settings: its own box under New — please test | In development | everyone |
| `group_signs` | on (launcher) | Group settings: its own box under New — please test | In development | everyone |
| `status_screen` | on (mod and launcher); written only when off | Group settings: its own box under New — please test | Experimental 2026-12-05 | me |
| `overlay` | on (mod and launcher); written only when off | Group settings: its own box under New — please test | Experimental 2026-12-22 | me |
| `group_menu`, `group_menu_news` | on (mod and launcher); written only when off | Group settings: their own boxes under New — please test | In development 2026-12-28 | me |
| `group_menu_key` | 0: a tap on `story_panel_key` | no control; set in the game's config | In development 2026-12-28 | me |
| `replace_ruined_cargo` | on (mod and launcher); written only when off | Group settings: its own box under New — please test | In development 2026-12-28 | me |
| `people_on_way` | on (mod and launcher); written only when off | Group settings: its own box under New — please test | In development 2026-12-27 | me |
| `keep_own_look` | on (mod and launcher); written only when off | Group settings: its own box under New — please test | Experimental 2026-12-13 | me |
| `story_catch_up` | on (launcher only, never in `mod.json`) | Group settings: its own box under New — please test | In development 2026-12-27 | me |
| `story_offer` | on (launcher only, never in `mod.json`) | Group settings: its own box under New — please test | In development 2026-12-27 | me |
| `skip_bt_camera` | false; written only when on | Group settings: its own box under I have played this before | Experimental 2026-12-23 | me |
| `hide_tips` | false; written only when on | Group settings: its own box under I have played this before | Experimental 2026-12-27 | me |
| `skip_results` | false; written only when on | Group settings: its own box under I have played this before | Experimental 2026-12-23 | me |
| `skip_loading_wait` | false; written only when on | Group settings: its own box under I have played this before | Experimental 2026-12-23 | me |
| `skip_known_scenes` | false; written only when on, as `skip_scenes: repeated` | Group settings: its own box under I have played this before | Experimental 2026-12-23 | me |
| `skip_all_scenes` | false; written only when on, as `skip_scenes: all` | Group settings: its own box under I have played this before | Experimental 2026-12-23 | me |
| `few_cargo_labels` | false; written only when on, as `cargo_labels: few` | Group settings: its own box under I have played this before | Experimental 2026-12-23 | me |
| `no_cargo_labels` | false; written only when on, as `cargo_labels: none` | Group settings: its own box under I have played this before | Experimental 2026-12-23 | me |
| `my_character` | sam (mod and launcher); written only for a character that is offered and allowed by the server's rule | Group settings: My character drop-down (Recommended, then All characters sorted by name; a character not offered or not allowed is grey with its reason) | not tracked | me |
| `suit_color` | game (game, or 0 to 16); written only when a colour is chosen | Group settings: Colour of Sam's suit drop-down | In development 2026-12-28 | me |
| `story_take_gear` | own (own, both or save; launcher only, never in `mod.json`) | Group settings: My gear when I go on from another save drop-down | In development 2026-12-27 | me |
| `joiner_cargo` | ask; written to the mod only for host, order or merge, in group play | Group settings: Host's cargo in my game drop-down | not tracked | me |
| `show_characters` | on (mod and launcher); written only when off | Group settings: its own box, under My character | not tracked | me |
| `self_character` | on (mod and launcher); written only when off | Group settings: its own box, under Show other players as their characters | not tracked | me |
| `characters` | all (mod); written only when the server's rule is not all | automatic: the launcher copies the server's rule from its policy answer when it joins or hosts | not tracked | host |
| `status_key` | 116 (F5) | no control; set in the game's config (0: no key) | Experimental 2026-12-05 | me |
| `story_panel` | on (launcher) | Group settings: its own box under New — please test | Experimental | me |
| `story_panel_key`, `story_card_terminal`, `story_card_cutscene` | 115 (F4), on, on | no control; set in the game's config | Experimental | me |
| `case_markers` | on (mod and launcher with `case_ledger`) | Group settings: its own box under New — please test | Experimental | me |
| `share_story_cases` | true with the notice token (the mod: on with the ledger and orders) | Always written in group play; the launcher has no switch for it (2026-12-04) | Experimental | everyone |
| `story_finish` | 'each' | Group settings: Finish story orders | In development | everyone |
| `story_lead` | 'each' | Group settings: Leading story orders | In development | everyone |
| `story_early_finish` | 'allow' | Group settings: Finish a story order early | In development | everyone |
| `story_dialogs` | on (the mod: on with the split story cargo) | launcher.ini only (no box): `story_dialogs=0` turns the dialogs off | Experimental | me |
| `cutscene_skip` | 'each' | Group settings: Skipping cutscenes | Experimental | everyone |
| `cutscene_watch` | 'auto' | Group settings: Watching a friend's cutscene | Experimental | everyone |
| `cutscene_watch_metres`, `cutscene_short_seconds` | 120, 15 | launcher.ini only (no box) | Experimental | everyone |
| `cutscene_vote_seconds` | 60 | Group settings: Waiting for votes | In development | everyone |
| `group_signals` | false | Group settings: its own box under New — please test | In development | everyone |
| `group_shout` | false | Group settings: its own box under New — please test | In development | everyone |
| `group_rescue` | false | Group settings: its own box under New — please test | In development | everyone |
| `host_fights` | true (group play, since 2026-12-16; written as false when turned off) | Group settings: Fights together (one box with `join_fights`; the launcher's own key is `group_fights`) | Experimental 2026-11-23 | everyone |
| `join_fights` | true (group play, since 2026-12-16; written as false when turned off) | Group settings: Fights together (the same box as `host_fights`) | Experimental 2026-11-23 | everyone |
| `route_record_key` | 75 (K) | Group settings: Key to record a route | not tracked | me |
| `job_board_key` | 0 (off) | Group settings: Key for the job board | Experimental 2026-11-23 | me |
| `hostile_key` | 0 (off) | Group settings: Key to shove in a hostile race | not tracked | me |
| `group_markers` | false | Group settings: Share map pins | In development | everyone |
| `rider_pose` | false | Group settings: Seated riders | In development | me |
| `vehicle_push` | false | Group settings: Solid vehicles | In development | me |
| `others_death_pose` | false | not written by the launcher (the game shows nothing; the box was removed 2026-12-04) | In development partly 2026-11-22 | me |
| `others_sound` | true | not written by the launcher (on by default; sends and receives, plays only with the apply key) | In development | everyone |
| `others_sound_apply` | on (launcher) | always on in a group (no control) | In development | everyone |
| `others_voice` | true | not written by the launcher (on by default; sends and receives, plays only with the apply key) | In development | everyone |
| `others_voice_apply` | on (launcher) | always on in a group (no control) | In development | everyone |
| `gestures` | false | Group settings: Gestures | In development | me |
| `group_load` | on (launcher) | Group settings: Load cargo onto a friend's vehicle | In development partly 2026-11-22 | everyone |
| `parked_vehicles` | false | Group settings: Vehicles left for the others | In development | everyone |
| `group_voidouts` | false | Group settings: Share voidout craters | In development | everyone |
| `group_replays` | false | Group settings: Boss Battle replays together | In development | everyone |
| `group_boss_replays` | false | automatic: written with `group_replays` (Group settings: Boss Battle replays together) while Story bosses together is on; its own box was merged into that one in v0.4.2 | In development | everyone |
| `group_footpaths` | false | Group settings: Footpaths walked together | In development | everyone |
| `group_wear` | false | Group settings: Timefall wear in step | In development | everyone |
| `group_ziplines` | false | Group settings: Ziplines across players | In development | everyone |
| `group_board` | false | Group settings: Shared delivery board | In development | everyone |
| `group_pull_free` | false | Group settings: Help a caught player struggle free | In development | everyone |
| `group_scan` | false | Group settings: Share Odradek scans | In development | everyone |
| `group_roster` | false | Group settings: Player list | In development | me |
| `group_carry` | false | Group settings: Carry a player who is down | In development | everyone |
| `cutscene_window_seconds` | 120 | Group settings: Players in a cutscene together | Experimental 2026-12-01 | everyone |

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
| `route_together` | false | on in group play | In development | everyone |
| `job_actions` | 'enemies'; 'boss' in test mode | written from the server rules (job_actions, job_saves, job_fallback, hostile) | not tracked | host |
| `job_saves` | false | written from the server rules (job_actions, job_saves, job_fallback, hostile) | not tracked | host |
| `job_arena_fallback` | false | written from the server rules (job_actions, job_saves, job_fallback, hostile) | not tracked | host |
| `job_token` | absent | taken from the server before each game when Publish jobs is on | not tracked | me |
| `hostile` | false (also in test mode) | written from the server rules (job_actions, job_saves, job_fallback, hostile) | Experimental 2026-11-23 | host |
| `hostile_damage` | stamina | written with `hostile`: the level the player queued the hostile race under | In development | me |
| `game_service` | absent | the launcher writes it when **Stay on the game's own online service** is on (Host a game, Join a friend; Steam) | In development | me |
| `online_server` | absent | the launcher writes it in group play | Supported 2026-11-18 | me |
| `strand_token` | absent | the launcher writes it in group play | not tracked | me |
| `strand_notices` | false | the launcher writes it in group play | Supported 2026-11-17 | me |
| `offer_strand` | false | on in group play; the server rule offer_old and My strand on this server decide | Supported 2026-11-17 | me |
| `server_world` | absent | written from the server rules world and free_build | Supported 2026-11-19 | host |
| `free_build` | false | written from the server rules world and free_build | not tracked | host |
| `powers` | false | written from the server rule powers | not tracked | host |
| `chat` | false | on with the notice token; the server rule chat decides | Supported 2026-11-19 | everyone |
| `player_map` | false | on with the notice token; the server rule map decides | Supported 2026-11-19 | me |
| `player_hud` | false | on with the notice token; the server rule map decides | Experimental 2026-11-20 | me |
| `travel` | false | on in group play; the server rule travel (off by default) decides | In development | host |
| `player_colours` | false | on in group play; the server assigns it; the launcher has no colour choice (removed 2026-12-04) | In development | me |
| `relay` | absent | the launcher writes it in group play | Supported 2026-11-18 | me |
| `relay_key` | absent | the launcher writes it in group play | not tracked | me |
| `relay_mode` | 'broadcast' | the launcher writes it in group play | not tracked | me |
| `others_gear` | false | on in group play | Supported 2026-11-18 | me |
| `others_carry` | 0 | on in group play | Supported 2026-11-18 | me |
| `others_vehicles` | false | on in group play | Supported 2026-11-20 | me |
| `others_carts` | false | on in group play | Supported 2026-11-20 | me |
| `share_world_cargo` | true with `case_ledger` (the mod; `false` keeps each game's own) | Always written in group play beside `case_ledger`; the launcher has no switch for it (2026-12-04) | New — please test | everyone |
| `case_ledger` | false (on in group play) | on with the notice token; the server rules cargo, enemies, together decide; replaced `group_cargo` (still accepted, ignored) | In development 2026-12-02 | everyone |
| `handover_key` | 72 (H) | Group settings: Key to hand cargo over (written with group_handover) | not tracked | me |
| `group_enemies` | false | on with the notice token (group_pings: always); the server rules cargo, enemies, together decide | Supported 2026-11-20 | everyone |
| `group_roads` | false | on with the notice token (group_pings: always); the server rules cargo, enemies, together decide | Supported 2026-11-20 | everyone |
| `group_orders` | false | on with the notice token (group_pings: always); the server rules cargo, enemies, together decide | In development | everyone |
| `group_together` | false | on with the notice token (group_pings: always); the server rules cargo, enemies, together decide | In development | everyone |
| `group_pings` | false | on with the notice token (group_pings: always); the server rules cargo, enemies, together decide | Experimental 2026-11-20 | everyone |

### Developer, lab and research keys

| Key | Default | In the launcher | Status | Who must have it |
|---|---|---|---|---|
| `presence_log_max_mib` | 8 | lab or research switch | not tracked | n/a |
| `self_tick` | false | lab or research switch | not tracked | n/a |
| `lab_godmode` | false | lab or research switch | Experimental 2026-11-25 | n/a |
| `mule_actor_pool` | 0 | lab or research switch | not tracked | n/a |
| `virtual_pad` | false | lab or research switch | not tracked | n/a |
| `auto_continue` | false | lab or research switch | not tracked | n/a |
| `record_animation` | false | lab or research switch | not tracked | n/a |
| `skeleton_log` | false | lab or research switch | not tracked | n/a |
| `skeleton_backend` | auto | lab or research switch | not tracked | n/a |
| `animpose_slots` | 128 | lab or research switch | not tracked | n/a |
| `character_force_ms` | 100 | lab or research switch | not tracked | n/a |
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
| `answer_guard` | true | research or comparison switch | not tracked | n/a |
| `route_guard` | true | research or comparison switch | not tracked | n/a |
| `game_service_stand_in` | absent | lab only, refused in a release build | not tracked | n/a |
| `group_boss_higgs` | as `group_bosses` | research readers with game addresses | Experimental 2026-11-23 | n/a |
| `group_boss_cliff` | as `group_bosses` | research readers with game addresses | Experimental 2026-11-23 | n/a |
| `group_boss_higgs_unit_rva` | 65190008 ('0x3e2b878') | research readers with game addresses | not tracked | n/a |
| `group_boss_cliff_unit_rva` | 65185968 ('0x3e2a8b0') | research readers with game addresses | not tracked | n/a |

### Old key names kept in group play

The keys of the two-player link were retired on 2026-12-07 ([Retired keys](configuration.md#retired-keys): accepted by the mod and ignored, never written by the launcher). These keep their old names and are used by group play. None has a control.

| Key | Default | In the launcher | Status | Who must have it |
|---|---|---|---|---|
| `slot` | required | the launcher always writes it; not an option | not tracked | n/a |
| `partner_tag` | false | written by the launcher in group play; not an option | Supported 2026-11-09 | n/a |
| `passenger_key` | 74 (J) | not written; the mod's default; not exposed | not tracked | n/a |
| `partner_poses` | true | not written; the mod's default; not exposed | Supported 2026-11-14 | n/a |
| `partner_animation` | true | not written; the mod's default; not exposed | Supported 2026-11-14 | n/a |
| `partner_skeleton` | true | not written; the mod's default; not exposed | In development | n/a |
| `partner_shout_voice` | 0 | not written; the mod's default; not exposed | not tracked | n/a |

## The four lists

### Exposed and fine

The controls of Play, Saves, Challenges, Jobs, About, and in Settings: **Your name**, **Game folder**, **Game port**, **Other players shown**, **Rules of a new group world**, **Build other players' structures**, **Publish jobs from Strandbox** and the voice controls. Each says in the help line what it does, to whom and when. Server rules are all in **Server owner**, each with the server's own explanation.

### Exposed but unclear (now explained, with open points)

- **New group-play features** (`new_group_features`) was dissolved on 2026-12-04. Cargo hand-over (`group_handover`, `handover_key`) and **Load cargo onto a friend's vehicle** are on in every group session that has the server's notice token and other players drawn. Materials and repairs and signs are on by default. Signals, shouts, blood rescue and lost-cargo notices are their own boxes under **New — please test** on Group settings, off by default. An old `new_group_features=1` is read once: those boxes start ticked; the key is never written again.
- **Test mode** has no control any more (removed 2026-12-04): in group play the server's rule decides, and the launcher never turns it on for a solo game. An old `test_mode` line in `launcher.ini` is ignored.
- **MULEs in the same place** (`group_enemy_positions`) was retired after 0.3.7: **MULEs and BTs react to every Sam** runs the same camp MULEs. An old `group_enemy_positions` line in `launcher.ini` is ignored and no longer saved or written into the config; the mod ignores the key in a config written by hand.
- **The two-player lobby** was retired on 2026-12-07: **Two players, direct connection (legacy)**, the lobby list, **Leave lobby**, **Ready**, **Start from the host's save**, **Find games on my network**, **Find friends on Tailscale**, **Invite only** and **Shared world** are gone. Their `launcher.ini` keys (`legacy_lobby`, `lan`, `tailscale`, `privacy`, `world`) are ignored and left in the file; `legacy_lobby=1` lands on group **Host a game**. An earlier `group` setting is read once.
- **Superseded options removed in v0.4.2** ([the audit](../design/launcher-options-audit.md)): **Fights carry on when a player leaves** (`fight_handoff`; the shared catchers' mirror already turns the hand-off on), **Story boss on demand** (merged into **Boss Battle replays together**, which writes `group_boss_replays` with the story bosses) **Show advanced settings** (merged into **Show every setting**, one switch with a box on Settings and on Group settings) and **Offer my fights** with **Join offered fights** (merged into **Fights together**, whose one box writes the mod keys `host_fights` and `join_fights` with the same value; the launcher's key is `group_fights`). Old `fight_handoff`, `group_boss_replays`, `show_advanced`, `host_fights` and `join_fights` lines in `launcher.ini` are ignored.
- **Your colour** and **Death animation of others** were removed (2026-12-04): the game draws neither. Old `your_colour` and `others_death_pose` lines are ignored; the launcher sends the automatic colour.
- **Share Odradek scans** is labelled Unfinished: the other players get a message and marks on their screen, not the game's own scan reveal ([Odradek scans in group play](features/odradek-scan.md)).
- **Public servers** has no list built in: the player pastes the address of a directory ([Public servers list](features/public-servers-list.md)); the help line says so.
- `max_log_mb` is read from `launcher.ini` and has no control; it is explained for people who edit the file.

### Not exposed, and should be (added)

Owner decision, 2026-12-01: the launcher is for testers to try everything built, so every built option has a control. Added since the first audit:

- The 19 features that were "not exposed yet", one check box each on Group settings, in four sections (**Helping each other**: `group_pull_free`, `group_carry`, `group_load`, `gestures`; **Seeing each other**: `group_roster`, `group_scan`, `group_markers`, `rider_pose`, `vehicle_push`; **The shared world**: `parked_vehicles`, `group_voidouts`, `group_footpaths`, `group_wear`, `group_ziplines`, `group_board`; **Fights and bosses**: `group_replays`, `group_boss_replays`, `fight_handoff`). All are off by default. The launcher writes a feature only where the mod's configuration accepts it: those that need the group server's notice token, other players shown, hand-over, received structures, story bosses or offered fights are left out of a session that lacks them, never refused. Each explanation names what it needs.
- The five key choices, **Key to record a route** (`route_record_key`, K by default, never off: the group's race start needs it), **Key to hand cargo over** (`handover_key`, H by default, never off), **Key for Strandbox** (`strandbox_key`, F6 by default; off is F7 only), **Key for the job board** (`job_board_key`, off by default) and **Key to shove in a hostile race** (`hostile_key`, off by default), as drop-down lists of letters, F4, F5, F6, F8, F11, F12, Insert, Delete, Home and End (no mouse button, modifier or Esc, which the mod does not read as a key press). A key the mod or the game already uses is named in a note under the lists, because both would react. The route key is not written when the mod would refuse it (F2, J, F9 and, with hand-over on, the hand-over key); the game then keeps K. The hand-over key is written only with hand-over on, and not when the mod would refuse it (J, F9, the route key, the keys the mod reserves such as N, B, L, P, X and Y, and U while test mode is on); the game then keeps H, and a hand-over key equal to the route key goes back to H. The Strandbox key is written with the publishing opt-in (0 for off); a note under the lists names a refused key, two choices on one key, and a key already used. The job board key is written only with jobs on, and the shove key only with hostile mode on.
- `cutscene_window_seconds`: **Players in a cutscene together** (10 to 600; the first audit missed it).
- Earlier: `share_story_cases`, `story_take_cases`, `story_finish`, `story_last_case`, `story_delivered_cargo`, `story_early_finish` (**Split story cargo**, a switch until 2026-12-04, now always on, and five choices; `story_early_finish` is `allow`, `ask` or `all`; `story_finish` is `each` or `together`, and `host` is hidden until it is ready; participation, waiting and the host's save in [Shared story cases](features/group-orders.md#shared-story-cases)), `cutscene_skip`, `cutscene_vote_seconds`, `quick_chat`, `spectate`, `group_bosses`, `host_fights`, `join_fights`, `group_enemy_positions`, `body_detail_metres`, `body_hide_metres`.

### Not exposed, and should be later

- None: the keys that were under **New group-play features** have a box each.

### What the launcher leaves out

A key the mod does not act on must not look as if it works, so it has no control:

| Key | Why it is left out |
|---|---|
| `cutscene_together` | The mod parses it and hands it to the cutscene vote, but nothing acts on it ([cutscene-vote.md](features/cutscene-vote.md)); the launcher never writes it |
| `fight_handoff` | `group_boss_mirror`, on by default, turns the hand-off on, so a box had no effect; the key matters only in a hand-written configuration with the mirror off (its box was removed in v0.4.2, [the audit](../design/launcher-options-audit.md)). An old `fight_handoff` line in `launcher.ini` is ignored |

### Must not be exposed

| What | Why |
|---|---|
| Lab and research switches (`self_tick`, `lab_godmode`, `mule_actor_pool`, `virtual_pad`, `auto_continue`, `record_animation`, `test_fast_timers`, `discovery*`, `presence_log_max_mib`) | They break or bypass the player build's protections or only serve a test; some are refused in release builds |
| `group_boss_higgs`, `group_boss_cliff` and their `*_unit_rva` addresses, `others_weapon`, `body_rep_guard`, `answer_guard`, `job_arena_bosses`, `job_arena_preload_metres`, `debug_menu`, `test_mode.*` | Research readers with game addresses, comparison switches and developer tools; a wrong value crashes or corrupts a game |
| The retired keys of the two-player link (`partner*` except the old names kept in group play, `share_*` except story cases) | Accepted by the mod and ignored since 2026-12-07; the launcher never writes them and offers none as an option |
| `provider`, `required`, `logging`, `discovery_sha256`, `game_thread`, `puppet_probe`, `server`, `session`, `player_id`, `relay*`, `online_server`, `strand_token` | The launcher's own plumbing: a wrong value is a broken or unsafe session, not a preference |
| The network policy (`enforce`) and every key that would let a game reach the publisher's service | Rule 3 of AGENTS.md: never weakened by a setting |

## Findings

- The launcher turns on `group_orders`, `group_together`, `player_colours` and `travel`, which STATUS lists as In development, in every group session with the notice token of the server, with no control (the server rules `cargo`, `together` and `travel` can still turn the sharing off). Defaults are unchanged here; the owner decides whether they move under **New group-play features**.
- `rankings=on` crashed a game in a live run. The **Server owner** window lets the owner set it; the server's sentence for the value now warns (2026-11-30).
- The popups (**My strand on this server**, **Who I see**, the join screen, **Server owner**, **Import a collection**) carry their own explanations in their text; the option-text check covers the launcher window only.

- **New features on by default (2026-12-04):** every option labelled New is on unless the player turns it off, the group play styles are **Story with friends**, **Stay together** and **Own pace** (**Everything new (for testers)** is removed), and the first start of this version turns on the new features an older `launcher.ini` had off, once (`defaults_version`), and lists them in a message. Options in development and the unfinished **Share Odradek scans** stay off.
- **Shared bosses and catcher fights on by default (2026-12-16, owner's decision):** **Fights together** (the offer and the join of catcher fights, one box since v0.4.2) is New and on in **Story with friends** and **Stay together** (off in **Own pace**); the mod's own defaults turn `group_bosses` (the human bosses with it), `host_fights` and `join_fights` on in group play, so the launcher writes each as `false` when the player turns it off. The box has a key of its own (`group_fights`), so an older file's `host_fights` and `join_fights` lines are ignored and the box starts on. A group that plays one shared story (`story_shared`) also gets the shared title flow by the mod's default ([title-flow.md](features/title-flow.md#the-default-player-flow-shared-story)).
