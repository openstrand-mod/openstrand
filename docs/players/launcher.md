# Using the launcher

How to use the OpenStrand launcher (`openstrand.exe`) to join or host a
group server, manage your structures and settings, run route challenges and jobs, and send bug reports. For players and testers.
New here? [Your first time](first-time.md) is the short way, step by step.
For saves and test saves, see [test-saves.md](test-saves.md). For proximity voice chat, see [voice.md](voice.md).

- [First launch and keyboard controls](#first-launch-and-keyboard-controls)
- [Using a controller](#using-a-controller)
- [Joining a group server](#joining-a-group-server)
- [Joining a public server](#joining-a-public-server)
- [Managing your strand and who you see](#managing-your-strand-and-who-you-see)
- [Hosting a group server](#hosting-a-group-server)
- [Staying on the game's own online service](#staying-on-the-games-own-online-service)
- [Solo play](#solo-play)
- [The normal game](#the-normal-game)
- [Playthroughs](#playthroughs)
- [Challenges and collections](#challenges-and-collections)
- [Jobs](#jobs)
- [Settings](#settings)
- [Group settings](#group-settings)
- [What an option does](#what-an-option-does)
- [Installing, updating and removing the mod](#installing-updating-and-removing-the-mod)
- [Bug reports and other programs](#bug-reports-and-other-programs)

## First launch and keyboard controls

1. Start **OpenStrand** from the desktop shortcut or `openstrand.exe`.
2. **Play** asks what you want to do: **Host a game**, **Join a friend**, **Play online**, **Play solo** or **The normal game**. Set your player name there
   first (up to 32 letters of any language; about 10 in Chinese, Japanese or Korean, 16 in Russian; no quotation mark or backslash). Use a nickname; it appears over your character.
3. In **Settings**, confirm the copy of DEATH STRANDING DIRECTOR'S CUT you play is selected (Steam, Epic Games Store or Xbox app). The game and co-op data
   folders may have any name, including letters outside English (a Windows user name like `José` or `Müller`, a
   library in `D:\Spiele\Ä`).

Each choice opens a step with only what it needs; **Back** returns to the first screen. There are four tabs: **Play**, **Saves**, **Settings**
(**Game and launcher**, **Group settings**) and **More** (**About and help**, **Challenges**, **Jobs**).

Keyboard shortcuts in the launcher: **Enter** confirms the focused button, **Esc** returns to the first screen, and **F1** shows how to play with friends, step by step.

## Using a controller

Every page and popup works with a game controller (XInput: an Xbox pad, or a pad Steam presents as one). The launcher
reads the pad only while its own window is in front.

| Pad | Does |
|---|---|
| D-pad or left stick | Moves the focus (a frame shows where it is); on a list, changes the selection; on a drop-down, Left and Right change the value |
| **A** | Presses the focused button or box; opens a drop-down; opens the on-screen keyboard on a text field |
| **B** | Back to the first screen of **Play**; closes a popup or message box |
| **LB**, **RB** | Previous and next page |
| **Start** | Goes to **Play**; there it opens your last choice, and in its step presses the main button |

On the list of other servers every control works with the pad: the address (on-screen keyboard), **Refresh**, the region
drop-down, the quick join button, the list (Up and Down move through the rows, **A** joins the selected server) and
**Join selected server**.

The on-screen keyboard has **Paste**, so an invite copied elsewhere does not need typing. On it, **X** erases, **Y**
types a space, **LB** is Shift, **Start** is Done and **B** cancels.

On the Steam Deck use the desktop mode, where Steam's keyboard (Steam + X) also types into any field.
Details: [Controller navigation](../reference/features/launcher-controller.md).

## Joining a group server

In group play, every player plays their own co-op save and sees nearby players through one OpenStrand server. There is
no lobby or Ready step.

1. In **Play**, choose **Join a friend**.
2. Paste the `DSG-...` group invite (a code, a web join link or an `openstrand://` link; a copied invite is
   offered from the clipboard) and choose **Join**.
3. **Your friend's game is ready** says whose story you play and what happens to your saves. **Join** again starts the game.

**All the rules, and what I share...** in that window shows the server's rules and your items there, with two choices for this server. You also see them
first on a public server and on one that anyone may join:

- **Share what I build here:** **Yes** (shared under the server's rules), **No** (kept as your personal archive on
  that server) or **Ask me** (waits until you offer it).
- **Let this server take my older strand:** **Yes** (uploads structures already in your save one by one while you
  play) or **No** (only new builds while connected go to this server).

**Join with these choices** starts the game. The launcher remembers your choices per server. When the server keeps the host's story save, the launcher may
offer it before the game starts, as the next section describes.

On servers with player keys (the Public preset), your launcher signs in with `player.key` in
`%LOCALAPPDATA%\OpenStrand\`. Keep `player.key` private and back it up separately if you play on public servers
(**Back up** does not copy it); deleting it starts you as a new player there. Each sign-in ticket lasts 30 minutes
until the game signs in, so always start the game from the launcher.

### Starting from the host's save

A host who chose **Shared story** keeps their newest save on the server, and the server's rules
(`story_save`, `story_start`) say whether a joining player may start from it. The first time you join such a server:

- The launcher makes a playthrough of its own for that server, named after the server (with the first letters of its id
  when it has no name or that name is already used), so your own story is not touched.
- Your game starts from the host's newest save in it. A progress window shows the percent and a **Cancel** button;
  nothing of yours changes until the whole save has arrived and been checked.
- Next time you join, you continue your own save in that playthrough.

You can change this for each server in **Change...** under **When you join its server**: the host's save the first time
and then your own (the default), the host's save every time, your own save always, or ask each time. A server's host can
set this for all its players; the choice is then the host's, and the window says so.

A server's id is whatever it says. If a server names a playthrough you have but its invite is not the one you joined with,
the launcher asks first (**Start a new one** is the default, or **Use that playthrough**) and takes nothing into the old
one until you choose. A new invite from the same host gets a new playthrough this way.

When the host's save and yours cannot simply be told apart, or yours is further ahead, the launcher asks first and shows
both saves (place, play time, date). **Use my own save** is always there, and **Cancel** does not start the game. A save
the host's replaces is kept in that playthrough's history: **Change...**, **Undo last host save** puts it back.

### Catching up with the group

In development. One of you is away and the others finish orders: the server keeps the story save of whoever finished them, and at your next start
the launcher asks whether you go on from there. It names who finished which orders. This works for the host too.

- **Catch up** takes that save. Likes, porter grade and finished side orders are then those of the player it came from.
- **Not this time** starts your own save. You are asked again next time.
- Your own save goes to the playthrough's history first: **Change...**, **Undo last host save** puts it back.
- When two of you finished different orders apart from each other, the story has split. Whoever runs the server chooses which way it goes on: at their next start, or under **Server owner**, **Group's story**.
  There they can also go back to one of the two saves from before. Everyone else is asked at their next start, and nobody's own save is lost.

Two switches under **Group settings** are yours alone: **Tell me when the group is further on** (off: you are never asked) and **Offer my story to the
group** (off: your saves stay on your PC). The server's rule is [`group_story`](../hosting/server-rules.md).

## Joining a public server

**Play online** joins the main OpenStrand server: no invite, and the matches and deliveries everyone made. In
the game press **F11** ([Something to play](../reference/features/job-finder.md)). The first time, the launcher shows the server's rules and your two choices.
The front page also shows the **job of the day** and who does it best today: click it, and the game starts with that job waiting for you.

**Which save do you play with?**

- **Ready-made: everything unlocked.** The whole map is open and you have all the gear from the first minute. It gives away how the story ends. The
  launcher fetches it once (2 MB) and keeps it as a playthrough of its own, **Online: everything unlocked**. When you stop, your own story is active again.
  To begin it afresh, remove that playthrough under **Change...** (**Host a game** or **Play solo**) and choose **Play online** again.
- **My own save.** Your co-op story, from where you left it. If you have none, your ordinary save is copied first. Without any save the game starts a new
  story, and its first hours are played alone.

Whoever has no co-op story yet starts with the ready-made one unless they choose otherwise. What stays where:

| Kept by the server | Kept in the save you play with |
|---|---|
| Your porter level, side and crew, your points and best runs, the jobs you published, your home and what else you built for others | Where you are, your gear and cargo, your progress in the story |

Your ordinary save is never changed, and what you do online never goes back into it. What there is to do there: [The world online](online-world.md).

**What are you here for?** decides how the game receives you; you can change it before every start:

| Choice | F11 opens on | Asked along by others |
|---|---|---|
| **Jobs and matches** | What is being played now, else everything | Yes |
| **Deliver in peace** | Deliveries and races | No |
| **Meet people** | Who is here | Yes |
| **Build** | As the first; the game tells you the key of [Strandbox](strandbox.md) first | Yes |

Other people's servers: tick **Choose another server from a list**. You play there with your own story.

**Public servers** lists servers that opted in to a server directory, with the launcher's own ping to each. The
launcher has no directory address built in: you need one from a directory operator.

1. In **Play**, choose **Play online** and tick **Choose another server from a list**.
2. Enter the directory address (`https://HOST`) and choose **Refresh**. The launcher remembers it (`directory` in
   `launcher.ini`).
3. The list shows each server's name, region, players and capacity, rules preset, version and ping, nearest first.
   A server that did not answer the ping is listed last and cannot be joined, nor can a full one.
4. Select a server and choose **Join selected server**. The steps after that are those of
   [Joining a group server](#joining-a-group-server).

To skip the choosing, pick a **Region** (it starts on the region of the nearest server) and choose **Join the best
server in this region**: the directory names the least full server there that runs your version of OpenStrand, the
launcher pings it and joins it like a listed one, or says why it cannot (nothing has a free place, the server did not
answer). Both need a list: choose **Refresh** first.

The list is read when you choose **Refresh**, so players and ping are as of then. The directory's entries are reported
by the servers themselves: read a server's rules before joining. Details:
[Public servers list](../reference/features/public-servers-list.md).

## Managing your strand and who you see

After hosting or joining a group server, **Play** shows **My strand on this server** for the server you last used in
this launcher session:

- **Offer selected** / **Offer all:** sends what waits for your answer on (shared, or to the owner's review). What the
  rules hold is shared only once they allow it; otherwise the server says why and nothing changes.
- **Withdraw selected** / **Withdraw all:** asks first, then removes structures from sharing according to the server's
  withdrawal rule (a remnant nobody owns, or removed for everyone). The server never touches your save.
- **My choices for this server:** changes your sharing choices for that server.
- **Who I see:** chooses which nearby players the relay shows you (everyone up to the server cap, friends first, then
  the nearest; friends only; nobody, while the others still see you; or the game's setting) and manages your friend list
  on that server using each friend's 16-character short key (shown in the same window). Friends require a server with
  player keys.
- **Refresh:** reloads your list from the server.

Structures brought in across an OpenStrand link from another server are not listed here.

## Hosting a group server

1. In **Play**, choose **Host a game** and answer one question:
   - **Shared story** (the default in a new launcher): everyone plays the same story. Your newest save is kept on the server, and a friend who joins
     starts from it the first time and then continues their own.
   - **Each our own story:** everyone plays their own story with their own saves.

   **More to play** below adds quests, world events, homes and a place to meet to either of them, for everyone who joins
   ([The world that is ready](../hosting/ready-world.md)).

   **Friends can join through Steam** is on by default: friends in other homes who have the Steam version need nothing but the invite. For anyone else read
   [Playing with friends who are not in your home](friends-elsewhere.md).
2. **Copy invite** copies the `DSG-...` group invite. Send it to your friends.
3. Choose **Start the shared story** or **Start the game**. When you have played the game before and have no co-op save yet, **Where does your story
   start?** asks whether to go on with a copy of your ordinary save (**Bring my own progress**) or to begin a new story. The launcher starts `openstrand-server.exe` on port 49100 (by default, TCP and UDP)
   and launches your game. Allow `openstrand-server.exe` through Windows Firewall when Windows prompts. The server stops
   automatically 6 hours after the last player leaves.

The rules of a new world are the ones for friends (everything shared). To choose others first, tick **Show every setting** in **Settings** and open **Rules
of a new group world**: **Friends**, **Solo archive** (one player) or **Public** (members' builds only, owner review, 200-object limit per player,
withdrawn objects stay as remnants, player keys). To get a new invite key, delete the `group_secret` line in `launcher.ini`.

With **Shared story**, the launcher sends your newest save to the server when the game starts, at most every two minutes
while you play and after the game exits, using your owner key. **Play** says in a line whether the server has your
newest save. Nothing is sent when the server's rule `story_save` is off (**Server owner**, **Rules**; the line says so
once), and a host with no save yet is told that there is nothing to share. A failed send is retried quietly.
What the server keeps: [Shared story save](../hosting/server-rules.md#shared-story-checkpoint).

After hosting, **Play** shows **Server owner** beside **My strand on this server** (only on the PC that holds the
server's owner key):

- **Players:** view players, short keys and counts; choose **Make member**, **Not a member**, **Accept all of player**,
  **Reject all of player** or **Remove all of player...** (removes that player's structures and remnants without
  banning their account). **Ban, or lift it...** keeps a player out until you choose it again.
- **Reports:** what players told you with **Del** in **F11**: about whom or which job, how many say so, and the last lines of a player whose words were reported. **Ban this player...**, **Hide this job...** (off your
  server's list for good) or **Dealt with**.
- **Waiting for you, or held by the rules:** select rows and choose **Accept selected** or **Reject selected** (rows
  still waiting for their builder's answer are skipped).
- **Rules:** select a rule, enter a new value and choose **Set selected rule**, or pick a preset and choose **Use this
  preset**. Changes apply to new uploads. Choose **Refresh** to update the window.

## Staying on the game's own online service

New, for Steam. In co-op your game normally talks only to your group's server, so strangers' bridges, signs and likes are not there. With
**Stay on the game's own online service while we play** (on **Host a game** and **Join a friend**) they are: your game signs in with your own account, as without
the mod, and your friends are there as well.

- **It is your own choice.** Each of you decides for themselves. You see what friends build only if they have it on too, and they see yours.
- **You play a save of its own.** The first time the launcher copies your ordinary saves (it only reads them) into a playthrough kept for this. Your other co-op stories stay as they are, and a start without
  the switch goes back to the one you played before. The host's save is never taken.
- **What you build goes out once,** from your game. Friends get a copy in their game, which is never uploaded.
- **Off while it is on:** the Strandbox and matches, cargo and materials shared with friends, parked vehicles, signs and voidouts shared through the group's server, and entries in the game's leaderboards.
- **Not on the main server,** nor where a server's rules turn test mode on. The launcher says so instead of starting without it.

Playing online with any modification may be against the terms of the game or its service, and it is your account. The launcher says this once, before you turn it on. How it works and exactly what is sent:
[online co-op](../design/online-coop.md).

## Solo play

**Play solo** starts the game with isolated co-op saves and nobody else. Ordinary Steam launches outside the
launcher keep OpenStrand off and use your ordinary saves. The [Strandbox](strandbox.md) works alone too: **F6** builds jobs, tries
them and saves them on your PC. To publish one, open it again on a server.

The two-player lobby (a direct connection between two PCs, with `DS-` invites and discovery on your network or
Tailscale) was retired on 2026-12-07. To play with a friend, use a group server: **Host a game** or **Join a friend**
with a `DSG-...` invite. Pasting an old `DS-` invite, an address or empty text gives "paste a group invite (DSG-)".

## The normal game

**The normal game** starts the game as Steam, Epic or the Xbox app does: with your own saves, not the co-op ones, and with the game's own
online service, so other players' bridges, signs and likes are there as always. Nothing of co-op is in it: no other players, no server,
no Strandbox, no keys of OpenStrand. What it adds is only the switches you turn on on that page, for players who know the game: no camera
swing at BTs, the pages after a delivery, loading screens and cutscenes go by themselves, fewer or no labels on loaded cargo. They are the
same switches as **I have played this before** in the Group settings, so a change here is a change there.

They press keys you could press, set an option the game has or leave a picture out, and change nothing another player sees. Even so, playing
online with any modification may be against the terms of the game or its service; the launcher says so once, before the first such start. To
play with nothing of OpenStrand, start the game from its store as always.

If the switches could not be turned on, for example after an update of the game, the game runs all the same, without them, and the launcher says why.

## Playthroughs

A playthrough is one story with its own saves. Exactly one is active: the game starts with its saves.
Switching moves whole save folders; nothing is deleted or overwritten, and nothing changes while the game runs. A save the
launcher replaces (for example by the host's save) is kept in that playthrough's history and can be put back.

**Play** shows which one is active: `Playing: My co-op story - Capital Knot City, 28:51:39` (name, place and play time of
the newest save). **Change...** opens the **Playthroughs** window:

| Part | What it does |
|---|---|
| The list | Each playthrough with its kind (own story or shared story for one server), the place and play time of its newest save and when you last played it |
| **Use this playthrough** | Makes it the one you play. The one you leave keeps its saves |
| **New playthrough** | Makes an empty playthrough with the name you typed; the game starts a new story in it |
| **Rename** | Gives it the name you typed |
| **Remove (to the trash)** | Moves it and its saves to `playthroughs\trash` in the OpenStrand data folder; nothing is deleted. The active one cannot be removed |
| **Undo last host save** | Puts back the save the host's save replaced; the save that is there now goes to the history |
| **When you join its server** | For a shared playthrough: the host's save the first time, every time, your own always, or ask |

The window shows the history count and why a button is off (the game is running). When the playthrough list cannot be read,
the window says so and changes nothing, and the launcher does not start the game. After the game closes, the launcher
reads the saves again and updates the line. Reference: [Playthroughs](../reference/launcher.md#playthroughs).

## Challenges and collections

- **Challenges tab:** edit rules on routes you recorded in the game (**K**), copy or paste `DSR1-` strings, pick a
  challenge with **Run it next game** or **Run no challenge**, view the last group server's challenge boards, and send
  finished runs with **Send to server**. Details: [Route challenges](route-challenges.md).
- **Collections (in My strand on this server):**
  - **Make a collection of selected** or **Collect near me** (radius 1–2000 m, default 100 m; requires the game running
    and having moved within 10 minutes) copies a `DSK1-...` string to the clipboard and saves a `.dsk` file in
    `%LOCALAPPDATA%\OpenStrand\collections\`.
  - **Import a collection...:** paste a `DSK1-` string or choose **Load .dsk file...**, pick **Here** or **Original
    place**, and choose **Import**. Details: [Collections](collections.md).

## Jobs

The **Jobs** tab lists the group server's community jobs, with mode filters, rules and traps. Select one to copy its
`DSJ1-` string, like or unlike it, or queue it for the next group launch. You can also import a pasted string.
Queuing loads the job after launch; start the run in the game. It needs no publishing opt-in.
See [Jobs](jobs.md#launcher-jobs-tab) for the queue and server policy rules.

## Settings

Settings save immediately when changed. Tick **Show every setting** for the ones few players need (ports, jobs, the rules of a new world, invite links). It is one switch with the box of the same name on **Group settings**.

Every option carries a tag, in its caption and in its help line: **New — please test** (a story co-op feature that is built and not yet tried live
with players), **In development — not ready for testing**
(Strandbox, jobs, challenges, public servers, voice, fights and similar), **Unfinished** (a part is missing; the tag says what),
and no tag for a finished feature.

- **Rules of a new group world:** the preset for a new world a group server starts.
- **Build other players' structures when they arrive (group servers):** on by default (`build_received`). Bridges and
  rain shelters the server hands your game are built at once; otherwise the game holds another player's bridge back
  until you are 1 km away and takes received rain shelters down. They skip the game's spacing and area checks, so one
  may overlap something in your world or stand where the game keeps other players' structures out; the server only
  keeps the objects of one kind in one answer 20 m apart. With it on, those structures also show their builder's name
  and likes. Turn it off to keep the game's own rules.
- **Publish jobs from Strandbox on group servers (opt-in):** off by default (`publish_jobs`). Takes a job token from
  the group server before the game starts, so your game can publish jobs, open them by id and report runs
  ([Strandbox](strandbox.md#requirements)). A server that refuses or does not support it stops the start.
- **Voice chat:** see [voice.md](voice.md).
- **Register invite links (`openstrand://`):** registers the protocol handler for the current Windows user
  only (`openstrand.exe --register-protocol`).

## Group settings

The **Group settings** page asks one question: how do you want to play together? It applies in group play from the next game
start, and it never touches your keys or distances. When you host, everyone who joins uses your choices for that session
(**When I host, everyone who joins uses my choices**, on by default); when you join a friend, theirs apply. Nobody's saved
settings change, and quick chat, gestures, the player list and keys stay each player's own. With the box off, friends should
choose the same style.

| Style | For | What it means | Keep in mind |
|---|---|---|---|
| **Story with friends** (recommended) | 2 to 4 friends at about the same place in the story, every new co-op feature on | Friends with the same story order share its cases through the server: each case is in one porter's hands at a time, whoever takes it has it, and the others' copies go. Each of you finishes your own order. You can hand cargo to a friend next to you (**H**) and load it onto their vehicle. Finishing early needs agreement (hold **F10**). More than half vote to skip a cutscene. Players near each other meet the same MULEs | A case a friend carries stays theirs: finish early only with their agreement, or wait; if they leave, their cases go back to the ground where they were after about ten minutes (the server owner can change this). |
| **Stay together** | A group that always plays at the same time | Missing cases appear when everyone with the order is at the destination, an order needs every case, and everyone votes to skip. Hand-over and loading as in Story with friends | One player who is away or idle holds up the others |
| **Own pace** | Friends who each play their own story side by side | You see each other and each other's structures, and nobody waits; a shared order still shares its cases. The new co-op features are off (switch on any you want under **Show every setting**) | Your stories drift apart |

Every new co-op feature (the ones labelled New) is on by default, and so is **Story with friends**. The first time this
version starts, a launcher you used before turns on the new features its settings file had off, and says which in a message
(not on **Own pace**, which stays as it is); after that your choices are kept. If they are not one of the
styles, the page lists what differs from the recommended style, and **Use the recommended settings** takes it. Choosing a style
over your own mix asks first. The owner of a server can set the story and cutscene rules for everyone there.

**Show every setting** opens the settings one by one. Values are marked "(recommended)", and the line under each setting says
what your present choice means, and for a box that is off also what turning it on would do. A choice marked "everyone" works
between players who both turn it on. Settings that cannot act are hidden (the vote times while everyone skips alone), and one that cannot work in a session is left out of it without an error. The
tag of each option is described under Settings above. A key that the game or OpenStrand
already uses is named under the key lists.

**I have played this before** is on the same page, for players who know the game. Each switch is yours alone, off until you want it, and works in every mode and alone:

| Switch | What it does |
|---|---|
| **No camera swing at BTs** | When BTs are near, the picture stays where you look |
| **No tip cards** | The big cards with tips on the right of the picture stay away, all but a few the game always shows. You find every tip in the cuff links |
| **Pages after a delivery go by themselves** | The score, the likes and the grade run through without a key. You still get all of it |
| **Loading screens close by themselves** | A loading screen that is done does not wait for Resume Game |
| **Skip scenes the game repeats** | Scenes you see again and again are skipped, new ones play |
| **Skip every cutscene** | Every scene that can be skipped is skipped, the story too. In a group with a vote it votes for you |
| **Fewer labels on loaded cargo** | On your vehicles and carriers one package of each kind keeps its name and light, the rest have none |
| **No labels on loaded cargo** | Packages on your vehicles and carriers have no name and no light. Cargo on the ground is marked as before |

| Choice | What it does | Who | Label |
|---|---|---|---|
| **Finish story orders** | Finish alone, or meet at your destinations first. The host may have set this. | everyone | New — please test |
| **Finishing early** | Handing in a story order with cases missing: as the game allows, only when every friend with the order agrees (hold F10), or only with every case. The host may have set this. | everyone | New — please test |
| **Skipping cutscenes** | Players in the same cutscene vote to skip it, or each skips alone. Holding F10 for 3 seconds always skips it for you alone. The host may have set this. | everyone | New — please test |
| **Waiting for votes** | How many seconds, from 10 to 120, you wait for the others to vote before you can skip alone. Does nothing while everyone skips alone. | everyone | New — please test |
| **Players in a cutscene together** | How many seconds apart, from 10 to 600, players can enter the same cutscene and still vote together. Does nothing while everyone skips alone. | everyone | New — please test |
| **Quick chat wheel** | Hold X in the game to pick one of eight fixed lines to say to the group. Needs text chat on the server. | you | New — please test |
| **Watch other players' deliveries** | Watch a player near you make a delivery through their view, from the player list (hold O). Needs Player list and other players shown. | you | New — please test |
| **Story bosses together** | Players near each other fight a story boss together, with one health bar for all of them. | everyone | New — please test |
| **Fights together** | A fight with catchers in your game is offered to the players near you, who may join as visitors, and your game joins the fights they offer. | everyone | New — please test |
| **Simple characters beyond** | Beyond this distance, in metres, other players' characters cast no shadow and have no cloth. 0 never simplifies. This saves frame rate. | you | none |
| **Hidden characters beyond** | Beyond this distance, in metres, other players' characters are hidden and shown as markers. 0 never hides. This saves frame rate. | you | none |
| **Help a caught player struggle free** | Press N next to a player caught by a BT to help them struggle free. Needs other players shown. | everyone | New — please test |
| **Carry a player who is down** | Press H next to a player who is down or caught to carry them, and again to set them down. Needs other players shown. H is also the hand-over key: it carries while a player near you is down or caught, and hands over otherwise. | everyone | New — please test |
| **Load cargo onto a friend's vehicle** | Press the hand-over key next to another player's truck, bike or carrier to load the cargo you hold onto it. Needs other players shown and a server that keeps the cases. | everyone | New — please test |
| **Gestures** | Keys 1 to 5 on the number pad make your character gesture, and the players near you see it. Group play only. | you | New — please test |
| **Player list** | Hold O to list the players on the server with distance and state. [ and ] mark one and show where they are; the camera does not follow them. Needs other players shown. | you | New — please test |
| **Share Odradek scans** | When you scan, the players near you are told what it found, as a message and marks. Needs other players shown. | everyone | Unfinished: the game's own scan reveal is not shown for another player's scan |
| **Share map pins** | The pins you put on your map show on the other players' maps with your name, and theirs on yours. The server's map rule must allow it. | everyone | New — please test |
| **Seated riders** | A player who rides along on a truck or bike (J) sits in the seat and is set down beside it, instead of standing on it. Needs other players shown. | you | New — please test |
| **Solid vehicles** | Other players' vehicles are solid: you cannot walk through them, and your own vehicle is moved out of theirs. Needs other players shown. | you | New — please test |
| **Vehicles left for the others** | A truck or bike you leave for 3 seconds is offered to the other players. The first to get in takes it. The server's cargo rule must allow it. | everyone | New — please test |
| **Share voidout craters** | A crater left by a voidout appears in the other players' games at the same place. Needs a group server that shares enemies. | everyone | New — please test |
| **Footpaths walked together** | Paths other players walked are asked for and handed to your game, the most walked first. The server's footpath rule must allow it. | everyone | New — please test |
| **Timefall wear in step** | A shared structure wears the same in every game: yours follows the builder's. Needs a group server that shares structures. | everyone | New — please test |
| **Ziplines across players** | The ziplines other players built join your network: broken links are repaired and levels are shared. Needs Build other players' structures in Settings. | everyone | New — please test |
| **Shared delivery board** | Press P, then Next page, to see the other players' active orders with destination and cargo. The server's board rule must allow it. | everyone | New — please test |
| **Signals of players near** | Players near you who are down, caught or calling are told to you by name, with their blood and stamina. Needs other players shown. | everyone | New — please test |
| **Shouts** | A call from a player within 80 m is voiced on their body. Needs Signals of players near. | everyone | New — please test |
| **Blood for a player who is down** | Press N next to a player who is down or caught to give them blood. Needs other players shown. | everyone | New — please test |
| **Lost cargo notices** | You are told when another player delivers cargo you lost. Needs the server's notice key, which a current server gives. | everyone | New — please test |
| **Materials and repairs together** | The materials and repairs of a shared structure follow the structure, whoever pays. Needs a group server that shares structures. | everyone | New — please test |
| **Signs at once** | Signs other players put up stand in your game within seconds. Needs a group server that shares structures. | everyone | New — please test |
| **Boss Battle replays together** | A Boss Battle replay you start also starts in the private rooms of players who chose this, and you fight one boss. Needs a group server that shares enemies, and Story bosses together for one shared boss. | everyone | In development — not ready for testing |
| **Key to record a route** | The key that records a route in the game and starts a challenge at its start. K is the default. F2, J, F9 and the hand-over key cannot be used, and a key the mod already uses is warned about. | you | none |
| **Key for the job board** | A key that opens the job board in the game, besides the menu on F7. Off keeps F7 only. Needs jobs: queue one or turn on Publish jobs from Strandbox. | you | In development — not ready for testing |
| **Key to hand cargo over** | The key that hands your cargo to the player next to you, takes what they offer and loads cargo onto a friend's vehicle. H is the default; it also carries a player who is down or caught, otherwise it hands over. J, F9 and the route key cannot be used. | you | New — please test |
| **Key to shove in a hostile race** | A key that shoves a nearby runner in a hostile race. Off leaves only the job's own shove. Needs a job queued as hostile. | you | In development — not ready for testing |
| **Key for Strandbox** | A key that opens Strandbox, the job editor, in the game, besides the menu on F7. F6 is the default. Off keeps F7 only. Needs Publish jobs from Strandbox in Settings. | you | In development — not ready for testing |

A choice that needs something the server does not give (a
notice token, other players drawn) is left out of the game's config without an error.

## What an option does

A strip at the bottom of the window explains the option under the mouse while the mouse moves over it, and otherwise the option
that has the focus, so the keyboard and the controller show it too. The same text appears as a tooltip. Each text says what the
option does, who it affects, when it applies and, for a feature that is not complete, "Unfinished" and what is missing. The full
list with its audience and labels is [launcher-options.md](../reference/launcher-options.md).

## Installing, updating and removing the mod

When started from an extracted release zip (`coop-mod.json`, `avrt.dll` and `redirect-data\mod\mod.dll` beside
`openstrand.exe`), the launcher offers to install, update or repair OpenStrand into your Steam game folder
and `%LOCALAPPDATA%\OpenStrand\`. It never replaces another mod's `avrt.dll`, or one changed since it was
installed.

The launcher also checks once a day for a newer release and asks before downloading it (**More**, **About and help** → **Check for
updates**; the daily check can be switched off there): [Update and repair](install.md#update-and-repair).

To remove OpenStrand from the game folder while keeping your co-op saves and settings, open **More**, **About and help** and choose
**Remove OpenStrand from the game**, or run `OpenStrand-Setup.exe` and choose **Remove OpenStrand**.

## Bug reports and other programs

- **Send diagnostics:** press **F2** in the game when an issue occurs, then open **More**, **About and help** → **Send diagnostics** (or
  run `openstrand.exe --diagnostics-zip`). This saves a redacted diagnostics zip on your Desktop and highlights
  it in Explorer. Nothing is uploaded automatically; inspect it before sharing. After a game crash, **Play** shows the
  same button in a notice with **Dismiss**; the zip includes the game's crash report (`error.txt`).
- **Allowing a required third-party DLL (`extra-modules.txt`):** OpenStrand blocks unknown DLL load requests cleanly
  and logs the exact path in a `MODULE_REFUSE` line of the proxy audit log. If you need an input method, screen reader
  or overlay to load into the game, create `extra-modules.txt` in `%LOCALAPPDATA%\OpenStrand\` with one full
  ASCII path to each `.dll` per line (`#` for comments, no folders or wildcards). Listed DLLs remain
  subject to the network policy.
  Files of other Steam apps in the game's Steam library (or Steam's own folder) load without being listed.
  After a crash, the crash notice names the DLLs the game asked for and OpenStrand refused, so a tool that put its
  own `dxgi.dll` (or similar) in the game folder and then failed when its other file was refused can be found.
- **"Steam starts Death Stranding from ..., not from the game folder chosen in Settings":** Steam starts the copy its
  library lists (the `appmanifest` in that library's `steamapps` folder), so a different folder would start without
  OpenStrand. Choose the folder the message names in Settings and install OpenStrand there.
