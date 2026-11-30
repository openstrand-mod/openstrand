# Using the launcher

How to use the OpenStrand launcher (`openstrand.exe`) to join or host a
group server, manage your structures and settings, run route challenges and jobs, and send bug reports. For players and testers.
For saves and test saves, see [test-saves.md](test-saves.md). For proximity voice chat, see [voice.md](voice.md).

- [First launch and keyboard controls](#first-launch-and-keyboard-controls)
- [Using a controller](#using-a-controller)
- [Joining a group server](#joining-a-group-server)
- [Joining a public server](#joining-a-public-server)
- [Managing your strand and who you see](#managing-your-strand-and-who-you-see)
- [Hosting a group server](#hosting-a-group-server)
- [Two-player lobby and solo play](#two-player-lobby-and-solo-play)
- [Playthroughs](#playthroughs)
- [Challenges and collections](#challenges-and-collections)
- [Jobs](#jobs)
- [Settings](#settings)
- [Group settings](#group-settings)
- [What an option does](#what-an-option-does)
- [Installing, updating and removing the mod](#installing-updating-and-removing-the-mod)
- [Bug reports, firewall and other programs](#bug-reports-firewall-and-other-programs)

## First launch and keyboard controls

1. Start **OpenStrand** from the desktop shortcut or `openstrand.exe`.
2. In **Play**, set your player name (1–32 printable ASCII characters). Use a nickname; it appears over your character.
3. In **Settings**, confirm the Steam copy of DEATH STRANDING DIRECTOR'S CUT is selected. The game and co-op data
   folders may have any name, including letters outside English (a Windows user name like `José` or `Müller`, a
   library in `D:\Spiele\Ä`).

Keyboard shortcuts in the launcher: **Enter** confirms the focused button, **Esc** returns to **Play** (asking before
leaving a lobby), and **F1** opens the quick guide.

## Using a controller

Every page and popup works with a game controller (XInput: an Xbox pad, or a pad Steam presents as one). The launcher
reads the pad only while its own window is in front.

| Pad | Does |
|---|---|
| D-pad or left stick | Moves the focus (a frame shows where it is); on a list, changes the selection; on a drop-down, Left and Right change the value |
| **A** | Presses the focused button or box; opens a drop-down; opens the on-screen keyboard on a text field |
| **B** | Back to **Play**; closes a popup or message box; **Play** itself is left alone |
| **LB**, **RB** | Previous and next page |
| **Start** | Goes to **Play**; on **Play**, presses the main button (Open lobby, Host, Join or Play solo) |

On **Public servers** every control works with the pad: the address (on-screen keyboard), **Refresh**, the region
drop-down, the quick join button, the list (Up and Down move through the rows, **A** joins the selected server) and
**Join selected server**.

The on-screen keyboard has **Paste**, so an invite copied elsewhere does not need typing. On it, **X** erases, **Y**
types a space, **LB** is Shift, **Start** is Done and **B** cancels.

The Steam Deck is untested: use the Deck's desktop mode, where Steam's keyboard (Steam + X) also types into any field.
Details: [Controller navigation](../reference/features/launcher-controller.md).

## Joining a group server

In group play, every player plays their own co-op save and sees nearby players through one OpenStrand server. There is
no lobby or Ready step.

1. In **Play**, choose **Join a friend**.
2. Paste the `DSG-...` group invite (a code, a web join link or an `openstrand://` link; a copied invite is
   offered from the clipboard) and choose **Join group**.
3. Review the server's rules and your existing items there, then set your two choices for this server:
   - **Share what I build here:** **Yes** (shared under the server's rules), **No** (kept as your personal archive on
     that server) or **Ask me** (waits until you offer it).
   - **Let this server take my older strand:** **Yes** (uploads structures already in your save one by one while you
     play) or **No** (only new builds while connected go to this server).
4. Choose **Join with these choices**. The launcher remembers your choices per server.
5. When the server keeps the host's story save, the launcher may offer it before the game starts, as the next section
   describes. Then it starts the game through Steam.

On servers with player keys (the Public preset), your launcher signs in with `player.key` in
`%LOCALAPPDATA%\OpenStrand\`. Keep `player.key` private and back it up separately if you play on public servers
(**Back up** does not copy it); deleting it starts you as a new player there. Each sign-in ticket lasts 30 minutes
until the game signs in, so always start the game from the launcher.

### Starting from the host's save

In development. A host who chose **Shared story** keeps their newest save on the server, and the server's rules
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

## Joining a public server

**Public servers** lists servers that opted in to a server directory, with the launcher's own ping to each. The
launcher has no directory address built in: you need one from a directory operator.

1. In **Play**, choose **Public servers**.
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

1. In **Settings**, choose **Rules of a new group world**: **Friends** (everything shared), **Solo archive** (one
   player) or **Public** (members' builds only, owner review, 200-object limit per player, withdrawn objects stay as
   remnants, player keys). **Host a game** runs a group server unless **Two players, direct (legacy)** is ticked.
2. In **Play**, choose **Host a game** and answer one question:
   - **Shared story:** everyone plays the same story. Your newest save is kept on the server, and a friend who joins
     starts from it the first time and then continues their own. In development.
   - **Each our own story:** everyone plays their own story with their own saves.

   Copy the `DSG-...` group invite shown there for your players. Delete the `group_secret` line in `launcher.ini` if you
   want to generate a new invite key.
3. Choose **Host the shared story and play** or **Host and play**. The launcher starts `openstrand-server.exe` on port 49100 (by default, TCP and UDP)
   and launches your game. Allow `openstrand-server.exe` through Windows Firewall when Windows prompts. The server stops
   automatically 6 hours after the last player leaves.

With **Shared story**, the launcher sends your newest save to the server when the game starts, at most every two minutes
while you play and after the game exits, using your owner key. **Play** says in a line whether the server has your
newest save. Nothing is sent when the server's rule `story_save` is off (**Server owner**, **Rules**; the line says so
once), and a host with no save yet is told that there is nothing to share. A failed send is retried quietly.
What the server keeps: [Shared story save](../hosting/server-rules.md#shared-story-checkpoint).

After hosting, **Play** shows **Server owner** beside **My strand on this server** (only on the PC that holds the
server's owner key):

- **Players:** view players, short keys and counts; choose **Make member**, **Not a member**, **Accept all of player**,
  **Reject all of player** or **Remove all of player...** (removes that player's structures and remnants without
  banning their account).
- **Waiting for you, or held by the rules:** select rows and choose **Accept selected** or **Reject selected** (rows
  still waiting for their builder's answer are skipped).
- **Rules:** select a rule, enter a new value and choose **Set selected rule**, or pick a preset and choose **Use this
  preset**. Changes apply to new uploads. Choose **Refresh** to update the window.

## Two-player lobby and solo play

Two-player lobbies connect two PCs directly (legacy mode) and share your IP address with the other player; use a group
server when playing with people you do not know. To use one, choose **Two players, direct connection (legacy)** under
**Host a game**, or tick **Two players, direct (legacy)** in **Settings**. **Host a game** runs a group server for
everyone otherwise, also on a launcher that opened the lobby before; **Play** says so once.

- **Host a game** → **Open lobby:** copy the `DS-...` invite, wait for your partner to join and click **Ready**, then
  click **Start game**.
- **Join a friend:** pick a discovered LAN or Tailscale host or paste a `DS-...` invite, link, IPv4 address or
  hostname, then click **Ready**.
  - **Start from the host's save** (on by default): downloads the host's newest co-op checkpoint, backs up your prior
    co-op saves to `backups\before-join-<time>`, and re-signs the host's checkpoint for your Steam account. Untick to
    keep your own co-op save.
- **Play solo:** starts the game with isolated co-op saves and nobody else. Ordinary Steam launches outside the
  launcher keep OpenStrand off and use your ordinary saves.

## Playthroughs

In development. A playthrough is one story with its own saves. Exactly one is active: the game starts with its saves.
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

Settings save immediately when changed:

- **Two players, direct (legacy):** off by default. When on, **Host a game** opens the older two-player lobby instead of
  running a group server (`legacy_lobby`).
- **Rules of a new group world:** the preset for a new world a group server starts.
- **Build other players' structures when they arrive (group servers):** on by default (`build_received`). Bridges and
  rain shelters the server hands your game are built at once; otherwise the game holds another player's bridge back
  until you are 1 km away and takes received rain shelters down. They skip the game's spacing and area checks, so one
  may overlap something in your world or stand where the game keeps other players' structures out; the server only
  keeps the objects of one kind in one answer 20 m apart. With it on, those structures also show their builder's name
  and likes. Turn it off to keep the game's own rules.
- **New group-play features (not yet tested in a real game):** off by default (`new_group_features`). Enables in-game
  signals, shouts, blood rescue (**N**), cargo handover (**H**), lost-cargo notices, structure materials and signs for
  your own game in group play.
- **Test mode (alpha):** off by default (`test_mode`). Applies to your solo and two-player games only; in group play,
  the server's rules decide whether test mode is on.
- **Publish jobs from Strandbox on group servers (opt-in):** off by default (`publish_jobs`). Takes a job token from
  the group server before the game starts, so your game can publish jobs, open them by id and report runs
  ([Strandbox](strandbox.md#requirements)). A server that refuses or does not support it stops the start.
- **Your colour:** choose a palette colour or leave on Automatic for group servers (`your_colour`; join again after
  changing; in-game tinting is not drawn yet).
- **Shared world:** off by default; starts an OpenStrand server for a legacy two-player lobby.
- **Voice chat:** see [voice.md](voice.md).
- **Register invite links (`openstrand://`):** registers the protocol handler for the current Windows user
  only (`openstrand.exe --register-protocol`).

## Group settings

The **Group settings** page holds choices that apply to group servers only, from the next game start. A choice marked
"everyone" works only when every player of the group turns it on.

| Choice | What it does | Who | Status |
|---|---|---|---|
| **Split story cargo** | The players of a group that have the same story order under way share its cases instead of each carrying all of them. Each player still finishes at the terminal. Off by default | everyone | Experimental |
| **Last case** | The last case of a story order waits while another player carries it, or comes back to you at once | everyone | Experimental |
| **Cases others delivered** | A case you carry is taken from your load when another player has handed it in, or you keep it | everyone | Experimental |
| **Quick chat wheel** | Hold **X** to say one of eight fixed lines | you | In development |
| **Watch other players' deliveries** | Watch a player near you make a delivery | you | Experimental |
| **Story bosses together** | Players near each other fight a story boss with one health bar | everyone | Experimental |
| **MULEs in the same place** | The players near each other see a camp's MULEs in the same places | everyone | Experimental |
| **Offer my fights**, **Join fights others offer** | Fights with catchers are offered to the players near you, and you join the ones offered | everyone | Experimental |
| **Simplified beyond**, **Hidden beyond** | Far characters of other players lose shadow and cloth, or are hidden, beyond a distance in metres (0 means never) | you | not tracked |

Everything is off, or at the game's own value, until you change it. A choice that needs something the server does not give (a
notice token, other players drawn) is left out of the game's config without an error.

## What an option does

A strip at the bottom of the window explains the option under the mouse while the mouse moves over it, and otherwise the option
that has the focus, so the keyboard and the controller show it too. The same text appears as a tooltip. Each text says what the
option does, who it affects, when it applies and, where true, that it is Experimental or In development. The full list with its
audience and status is [launcher-options.md](../reference/launcher-options.md).

## Installing, updating and removing the mod

When started from an extracted release zip (`coop-mod.json`, `avrt.dll` and `redirect-data\mod\mod.dll` beside
`openstrand.exe`), the launcher offers to install, update or repair OpenStrand into your Steam game folder
and `%LOCALAPPDATA%\OpenStrand\`. It never replaces another mod's `avrt.dll`, or one changed since it was
installed.

The launcher also checks once a day for a newer release and asks before downloading it (**About** → **Check for
updates**; the daily check can be switched off there): [Update and repair](install.md#update-and-repair).

To remove OpenStrand from the game folder while keeping your co-op saves and settings, open **About** and choose
**Remove OpenStrand from the game**, or run `OpenStrand-Setup.exe` and choose **Uninstall**.

## Bug reports, firewall and other programs

- **Send diagnostics:** press **F2** in the game when an issue occurs, then open **About** → **Send diagnostics** (or
  run `openstrand.exe --diagnostics-zip`). This saves a redacted diagnostics zip on your Desktop and highlights
  it in Explorer. Nothing is uploaded automatically; inspect it before sharing.
- **Windows Firewall status:** the launcher reads your `ds.exe` firewall rules automatically (without administrator
  rights) and reports in the lobby and diagnostics whether two-player UDP traffic is allowed, blocked or has no rule
  yet (`openstrand.exe --firewall-status`).
- **Allowing a required third-party DLL (`extra-modules.txt`):** OpenStrand blocks unknown DLL load requests cleanly
  and logs the exact path in a `MODULE_REFUSE` line of the proxy audit log. If you need an input method, screen reader
  or overlay to load into the game, create `extra-modules.txt` in `%LOCALAPPDATA%\OpenStrand\` with one full
  ASCII path to each `.dll` per line (`#` for comments, no folders or wildcards). Listed DLLs remain
  subject to the network policy.
