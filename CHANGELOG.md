# Changelog

User-visible changes in each OpenStrand release, newest first. For players and server hosts. Feature-by-feature
verification status is in [STATUS.md](STATUS.md).

## v0.12.0 (2026-12-29, alpha)

- **Fewer options in the launcher.** Helping each other, fights with the story bosses, signals with shouts, skipping cutscenes and the labels on loaded cargo are one control each. A choice you made in an older version is taken over.
- **Gone from the launcher:** the Challenges page (jobs take its place), the list of other public servers, test saves (still on the command line), and settings that were unfinished or that nobody needed to change. Also gone: the key to record a route (off unless set by hand). **Open my router's port** is only on **Host a game**. **Play online** and **Join a friend** stay as they were.
- **Friends join through Steam.** Everyone has the game on Steam? Then your friends come in from any home: no router to set, no Tailscale, nothing to install. Send the invite as always. The box **Friends can join through Steam** on **Host a game** is
  ticked from the start; the invite then names your Steam account, and Steam shows you as playing while you host. Friends with the Epic or Xbox version need an address in the invite, as before.
- **An invite says how far it reaches.** The invite of **Host a game** holds the addresses of your PC, and a home address works only inside your home. The launcher now says so under the invite, opens your router's port as soon as you tick the box,
  and shows the steps for friends in other homes (**How friends elsewhere can join**). A join that cannot work says why, where it used to blame the firewall.
- **Your router has to be set by hand?** Friends can paste your internet address behind the invite.
- New guide: [Playing with friends who are not in your home](docs/players/friends-elsewhere.md), with your router or Tailscale.
- **Catch up with your group.** You were away and your friends finished orders? At your next start the launcher tells you who finished which, and you can go on from there. This works for the host too. Your own save is kept, and **Playthroughs**, **Undo last host save** brings it back. With **Not this time** nothing changes.
- **The host's PC is off? Play on.** When the server of your group does not answer, the launcher offers to go on alone in the group's story. The orders you finish go to the group as soon as the server is back, and everyone can catch up with you.
- **When a story splits.** Two of you finished different orders apart from each other? Whoever runs the server chooses at the start which save the group goes on from. **Server owner**, **Group's story** shows the saves the server keeps, and goes back to an earlier one when something went wrong.
- **Your gear stays yours.** When you go on from a friend's save, or from the host's, you keep what you carried and what lies in your private lockers. What the friend had instead is put aside. **Group settings**, **My gear when I go on from another save** has two other ways: both, or the gear of that save.
- **The group menu.** Tap **F4** (on a controller both sticks): one menu for everything your group shares. **While you were away** says what friends and MULEs did with your cargo. **Cargo** lists your things by place, with friends who carry them, and shows you the way.
  **Story** has the orders under way, who has the cases, and the open questions. Before you fetch something, go along with the group or go back to your own save, it says what will happen. Press **F4**; it is not held any more. **P** and **O** open it on **Players** (friends near and far, the way to them, travel, watching, deliveries under way, the server's rules and statistics) and **F5** on **Mod status**.
- **The mod draws its own screens.** Questions (keyboard, mouse or controller), the story lines at the top left, the hand-in and vote cards, the chat with a box to type in, the keys page on **F1** and the line while you watch a friend are cards over the game. The Esc that ends a chat line no longer opens the pause menu. Where the mod cannot draw, the game's own text shows them as before.
- **You stay your character in the cargo menu and at terminals.** Whoever plays as Higgs, Fragile or anybody else saw Sam there. The figure of the cargo menu is your character now, with the load on its back, and it no longer turns into Sam at a terminal.
- **A ruined story package is not the end.** When a package of a main order was ruined, the game ended and you loaded your last save. The order goes on now: walk on, hand in the rest, and open any terminal for a new package, also for one you
  left behind. Bombs, people you carry and voidouts still end the order. Switch it off with **Ruined story packages can be replaced**.
- **Choose the colour of Sam's suit.** All 17 colours of the private room, gold and silver too, from the start of the story. **Group settings**, **Colour of Sam's suit**, or in the group menu while you play. Your friends see it. Sam's other clothes are under **My character**.
- **Friends stay themselves when you close a menu.** After the pause menu or the cargo menu a friend's character stood there as Sam, or without a backpack, for some seconds.
- **Cargo sits in the backpack.** On a character the load was one wide block with the empty pack's frame around it. It now lies under its cover and straps, as on Sam, for you and on your friends.
- **One pair of boots.** Sam's boots were drawn over your character's own.
- **Friends who play as a character are solid, too.** You could walk right through Higgs or Fragile and only their backpack held you up. Now their body stops you, as a friend's Sam does.
- **Standby does not cut you off any more.** After a quarter of an hour of sleep (the PC, a Steam Deck) or without internet the map, the chat and the orders of the group stayed away until you started the game again. They go on
  by themselves now, for up to twelve hours. This needs the new version on the server.
- **No more "You are not logged in to Steam" when you play together.** With Steam in offline mode, or when Steam did not answer, the game showed this message again and again, and the group's
  structures and likes were missing. A group's server does not need that sign-in, so the game no longer asks Steam for it there.
- **First time here?** The launcher shows step by step how to play with friends: on its first page until you have a co-op save, and with **F1**. The same with more detail: [Your first time](docs/players/first-time.md).
- **Where does your story start?** You have played before and host or play solo for the first time: the launcher asks whether to bring your own progress along. Until now it began a new story without a word.
- **Joining is one short window.** It says whose story you play and that your own saves are not touched. The server's rules and what you share are one click behind it.
- **Ask on Discord** is a button in the launcher, under **More**, **About and help**.
- **Mistakes can be undone.** Something you used up, recycled, broke or lost can wait for you once more, within a week, and what you fetched by mistake can be put back. Whoever runs a server decides whether that is allowed: **Taking used cargo back**; it is off on servers that are open to everybody.
- **What happened while you were away** also comes up as a card, once, after the start.
- **Settings in the game.** The page **Settings** of the group menu has the launcher's switches; most count from the next start on, the comfort ones at once.
- **No case under the terminal any more.** When a friend has handed in a shared order, your cases wait for you around the terminal. One of them could lie where the cargo lift opens and slide under its hatch, out of your reach. They now lie on free floor.
- **No tip cards.** The big cards with tips on the right of the picture can stay away: **Settings**, **Group settings**, **I have played this before**, or under **The normal game**. You find every tip in the cuff links.
- **No waiting at the terminal.** When a friend hands in a shared order, you can hand it in right away. Until now you had to wait until all of their scenes were over, the private room too.
- **The lines about your shared order are easier to read.** They are a card of their own at the top left, and say what is still to be picked up. A case on a friend's back is no longer called missing, nor "still to pick up" when the friend is far away. After a load they no longer cover the game's list of orders. When a friend has handed everything in, they say that your cases wait at the destination. Order 38 counts nine cases, as at the terminal, and not ten: the thing that turns up in your private locker is no case. Everybody has one and gets rid of it themselves; until now the first of you to take it out took it away from the others.
- **The card at the terminal is out of the way.** What friends have delivered and what is still missing is shown where you hand in, not on top of the other pages, and it is shorter. It shows only where the order is handed in, and stays away when nobody else has the order. When a friend has handed the order in, it tells you that your own cases lie there to be picked up first.
- **Keys you expect.** The middle mouse button pings, as **B** does, and **Enter** opens the chat, as **Y** does. The key to hold for voice is **Caps Lock** unless you chose one: **T**, the one before, also turned the game's camera.
- **Your own co-op keys.** **Settings**, **Group settings**, **Show and change the co-op keys**: every key of the mod on one page, each to be put elsewhere. The page warns you when the game uses the same key. All texts in the game then name your key.
- **Joining asks less.** The question about cargo that came along with a friend's save is shorter, says that nothing is lost, and does not come up over a pair of spare boots any more.
- **Your own invite is not offered to you.** Whoever had copied the invite for a friend and went back to the launcher was asked to join it.
- When the host starts the game again, friends no longer read that they were signed in twice. They are back after some seconds.
- New players are called as on Steam, not "Porter". The name is still yours to choose.
- Japanese text has the size of the others and no longer runs into its neighbours.
- **More of the game speaks your language.** The questions of the game's own boxes, as the one about cargo you took over with a save, and the lines of shoot-outs and of the crate match ("Ann knocked you out.") stayed English in every language.
- The lines about a shared order, the card at the terminal, the vote to skip a scene and the questions about finishing early are in your language, too.
- After a cutscene no more old lines about who was watching it, and the vote to skip is shown once, not twice.
- A friend's subtitle no longer stays on your screen for good when you open the map or the pause menu while it is up. You see it once, not once per friend, only when the friend is near you, and never on top of a talk of your own.
- The line for handing cargo to a friend is in your language now, and says "1 case" instead of "1 cases".
- When players stand in one spot, their names are above each other instead of on top of each other. No name stands on the game's own order text any more.
- A server no longer refuses the story number of a finished save, over and over.
- **Smoother on slow computers.** Below 20 frames a second, flying, jets, ropes, moving platforms and other things the mod moves stood still most of the time. They now move in every frame.

## v0.11.1 (2026-12-27, alpha)

Plays together with v0.11.0.

- **Jobs have their ground to themselves again.** The meeting place of the main server stands where many of the ready jobs are played, and its containers, lamps and people stood in the middle of them. A home or a hub on the ground of your job is gone for you while you have the job, and back afterwards.
- **You look at the place you came to.** Going to a home, the hub or the start of a job, the camera looked back at Sam the first time in a game.
- **Playing a job wakes Sam up.** Whoever rested or fell asleep over the list stayed on the ground.
- The card on the title screen no longer speaks of your own story when you play with the ready-made save.

## v0.11.0 (2026-12-27, alpha)

Everyone in a group needs this version, and a server of your own has to be updated too.

### New: a world to come back to

- **Play online with everything unlocked.** The launcher offers a ready-made save with the whole map, every road and all the gear, fetched once and checked. Your own story is put away meanwhile and is back afterwards. Or play with your own save, as before.
- **What did you come for?** Say it in the launcher, and the game opens on that: people, matches, building, or deliveries in peace.
- **Your porter level.** Jobs, matches, deliveries, building, walking and likes give points, whatever save you play. Levels, titles and medals stay for good, on the server; the level stands behind everybody's name. **F11**, **Porters**.
- **One goal for everybody.** Each week all porters of a server work for so many points together. When it is reached, everyone who helped gets 50 points, and there is a medal for it. **F11**, **Porters**, shows how far you are.
- **World events.** At a time everybody knows a job begins for all who signed up: **F11** shows it first, you are taken there, and it starts by itself. The more of you, the more enemies come and the tougher the bosses.
- **A home that stays.** Build it in the Strandbox and take **Let it stay here**: buildings, scenery, lamps, signs, portals and people stand on the server for everybody, also while you are away. A portal that stands alone leads to the hub, and one in the hub to somebody's home. **F11**, **Homes**, takes you to anybody's.
- **A place to meet.** A server can have a hub, made by its owner or by whoever hosts: people who know what goes on and open the list for you, boards with the next event and the porters of the week. **Begin with**, **A place to meet**, has one ready.
- **Hold F11 for the list.** One press still does the next thing: join whoever asks, go to the start. Held for half a second it opens the list of what there is to play every time.
- **People on the way.** Porters, crew and preppers walk on paths that players walked before. They greet you, have something to say and know what goes on. Ask whether you can take something along, and they hand you a small crate for somebody who waits further on. A path is sent without your name; a server's rule says how many people there are. Whoever wants neither turns **People on the way** off in the launcher, under Group settings.
- **A side to play for.** Bridges, the MULEs or The Drowned, under **F11**, **Porters**: jobs, matches and world events count for your side, its own kind of work twice, and your rank stands on your name tag. Some jobs are only for one side.
- **Side against side.** A match can be fought by the sides themselves: everyone plays for the one they are on, and winning counts twice. **Begin with** has one ready with three bases and four zones, and **Teams**, **The sides of the server**, in the rules makes one of any match. With a time limit it can be a world event.
- **Land to hold.** The country around every city and prepper belongs to the side that did most there in the last seven days. You are told when you come into it, and **F11** says who holds what.
- **Crews.** Begin one with a name, or join one, under **F11**, **Crews**. Its mark stands before your name for everybody, you ask others along from **Who is here**, and what each of you does counts for all of you every week. Who leads it decides whether anybody may join or has to ask.
- **Your crew builds with you.** Open your home to them on its card, and everyone in your crew can change it. The card says who did last, and one press brings back what you had.
- **Quest lines.** A job can open after another one: **Comes after**, in the rules of a job. Once you have finished the first, the play key offers you the next.
- **A server that is never empty.** Nine quests for the three sides, world events and a place to meet come with every server that has something to play for everyone. Whoever runs it can change them, take single ones away, or turn it all off (**The world that is ready**, in the owner's rules).
- **People tell the news.** What stands on a board of the hub, like `[next event]`, also works in what somebody says.
- **More to play, for your friends too.** One switch under **Host a game** gives your own server all of this, beside the story.
- For your own jobs: **Whoever is nearest** under **Who meets them**, for an enemy that comes to one of you alone.
- **A boss is everybody's.** In a job you do together, a boss comes in each of your games, at the same place and with one life. Before, one without a setting stood in one game only, and if that player died nobody could finish the job. In a race it still comes to whoever met it.
- For your own jobs: **More with more players** on any enemy. A job that has it can become a world event.

### New: on one rope

- **Tied together**, in the rules of a job: everyone is on one rope. Whoever falls hangs from the others and climbs back up; whoever walks off is pulled back. If all of you fall, you all fall.
- **Shared pain**, in the rules of a job too: when one of you is hurt, all of you are. It never kills anybody.
- New ready job: **On one rope**, an obstacle course thirty metres up.

### New: a load of your own

- **Everyone begins with** crates, in the rules of a job: up to 20 of a kind on every back as it starts, for each to bring. That makes a race with the same load for all, or a convoy in which nobody may lose theirs. What does not fit on a back lies beside it, a crate that breaks lies at the start again, and all of them are gone with the job.
- New ready jobs: **Delivery race**, **Eggshells**.
- **Handle with care**, in the rules of a job: a crate counts only when enough of what is in it arrives unharmed. When too few good ones are left, the job is over.

### New: BTs for all of you

- **A BT goes for whoever it hears**, in whichever game: it is in the same place for everybody, and who holds their breath is not heard. Before, each of you had BTs of their own that knew nobody else.
- **You see a friend being caught**: the hands and the tar round them, the way they are dragged, and where it ends. Before, they struggled with nothing.
- Both come with **MULEs and BTs react to every Sam** in the launcher, which is on.

### New in the Strandbox

- **Guards look where you turn them.** MULEs, Demens and soldiers who hold a post have **Facing** in their settings, and an arrow on the ground shows it. So do guns, tanks and planes, which pointed the wrong way before when a job turned them.

### New: undisturbed

- With **Undisturbed** in the rules of a job, the MULEs and others who live out there take no notice of whoever plays it, and their scan poles do not give anybody away: a race may lead straight through a camp. The enemies you place notice everybody as before, and so do BTs.

### Fixed

- A crate of a job that you carried while the game saved stayed in your save, and was yours after the job. No save has any of a job's crates now. Load a save in the middle of a job, and its crates come again.
- A crate of a job more than 300 m from whoever had started it was there only once they came nearer. Now it is there as soon as any of you is near it, and once for all of you.
- Of a job's crates each counts once, whoever brings it: two of you with the same crate bring one, and one counts too when you set it down in the zone or drive it there on a truck or a floating carrier.
- A crate of a job that a MULE had taken could be gone for good when that MULE's group was beaten in another player's game. It lies where the MULE was now.
- What is in a crate could be as good as new again after it was damaged on the ground. The damage stays now, in every player's game.
- The finder shows somebody who builds and waits for others before the job of the day.
- A checkpoint nobody named is **Checkpoint 1** while you play, as it is while you build. It was "CP 1" there, in every language.
- The settings of a line on [Strandbox's pages](docs/players/strandbox.md#pages) never showed: you changed them blind. They show now, and so does a job somebody gave a name with a `<` in it.

## v0.10.0 (2026-12-26, alpha)

Everyone in a group needs this version, and a server of your own has to be updated too.

### New: other ways to get about

- **Portals.** Two rings that belong together: in at the one, out at the other, as fast as you went in, on foot, in the air or at the wheel. **Leads to** links them otherwise: one way only, or three in a ring. [How to build with them](docs/players/strandbox.md).
- **Strands to swing on.** The jump key once more in the air, held: a strand holds on to what you look at and pulls you there, or to what hangs over your way, and you swing. A small ring shows where it would hold.
- **Shoving.** In a job that has it everybody can throw whoever stands before them. It hurts nobody.
- New ready jobs: **The short way**, **On a strand**, **Off the island**.

### New: catching each other

- **They catch each other**, among the rules of a job for whoever plays against the others: one at a time, or it spreads. Every second in which one is free is a point. With a head start, and as **hide and seek**: no names, and whoever seeks waits in the dark.
- New ready jobs: **Catch me**, **Hide and seek**.

### New: scenery along a route

- **Any piece goes along a route you draw**: once, there and back, or round and round, alone, several as one, or each by itself like the cars of a train. On the ground it goes over the land between the points.
- **Only with somebody near**: it goes on while one of you is beside it and stands while an enemy is. **Has to get there** makes it a goal of the job.
- **Ferry**, **Train** and **Freighter in the sky** on the shelf **Moving**. The freighter can be walked about on.
- New ready jobs: **Big Blue**, **The sky freighter**.

### Fixed

- **On a server the trikes and trucks of a job vanished the moment they appeared**, in every version since v0.5.0. They stay now, and one you got off is not handed to everybody else on the server.
- A trike or a truck of a job that was in your save when you left came back with it and stood about for good. It is taken away once its job is over.
- **In v0.9.0 the lamps of a job stayed dark**, all of those in Night delivery among them. Only what had been given a colour shone, and a lamp then from the middle of its post. They all shine again, from where their light is.
- **The crates of a job stayed lying about after it**, for everybody on the server, and while you played your friends saw one only once whoever had started the job had come up to it, in every version since v0.5.0. They are there for all of you from the beginning now, for nobody else, and gone when the last of you is out.
- A crate that a friend had carried before you did not count for whoever had started the job. It does now.
- **Whoever joined a job that was already going brought its crates a second time**, for everybody in it, and with them the enemies that come only once, from the game of whoever started it. So it was in every version since v0.6.0. There is one of each now, however many join later.
- A trigger for lost cargo (**Cases below**) went off as the job began, for everybody who carried less than that anyway. It waits until somebody had so much now.
- What hangs on the very thing a job ends with (a message, a song or a camera once somebody is home or the last checkpoint is reached) was left out now and then, for one player and not for another. It always comes now, before the end.
- Leaps drove the BB to autotoxemia: a single landing upset it for forty seconds. A flight leaves it calm now.
- The far parts of a ready job longer than a few hundred metres floated or sank where the ground was not loaded yet.
- After a loading screen that keeps the world (back to Sam from far away while building, a long jump) the MULEs of a job stayed in the game's memory, and the log grew by two lines a frame.
- Whoever stood on a piece that ran into a hillside was left in the ground.
- **Nobody could jump from a platform that moved**, and whoever came down on one hung half a metre over it. Both work now.
- When a job ends, its scenery stays for the last look at you, and whoever stands on a piece high up comes down unhurt. Before, you fell, died, and were set down up there again.
- Back from trying your own job you are where you were before it, not wherever the job left you.
- Whoever is brought back to a checkpoint or to a friend has gone through no portal on the way.
- In a talk with somebody who sits against a wall the camera showed their back.
- **A server took no result from whoever had got a penalty** for going down, for being caught by BTs or for putting the cargo down, in every version so far. It takes it now, with the penalty.
- **A server turned the best away in some matches**: where beaten enemies, a giant's knock-outs or those of the one who is the boss give points, it held a high score for impossible. It knows all that gives points now.
- At the end of a match your screen could show a point less for somebody else than theirs did. Everybody reads the same result now.
- After a match F11 first offered to join that same match, as if it still went on, or the job of the day, and only then **Play again**. A match is off the list the moment its last player is through.
- While you build, a short press of a key or of the mouse was lost at times, most of all in the first seconds of the first flight. Each one counts now, and that first flight stutters less.
- Sam fell asleep while you built for a few minutes, and a job you tried then began with him asleep. He stays on his feet now.
- On a hillside a part of a ready job could end up inside the hill, where nobody gets at it. Each part stands on the land now.
- A ready job with platforms or gates in the air ran into the mountain when you looked up a slope, and any ready job ran into a building beside you. It turns to where it has room now, as you can see before you place it, and tells you when there is little room for it.
- Whoever fell or turned round in a job lost sight of the way. When the next place to reach is out of the picture, an arrow at its edge points there, with its name and how far it is.
- The outline of a piece of scenery you have chosen follows the land. Before, it lay flat and went into every slope.
- When you came back to building from a job you had tried, the catalogue flashed up over the screen once more.
- **F6 on a trike or at the wheel** opened an old menu, which took the very key you get off with; so did the end of a try of your own job. Now one line says to get off, and you are back to building by yourself once you have.
- In the middle of a match F6 let you leave Sam and look from the air where the others were. In a job with others it shows that job now, to go on with it or to leave it.
- **Flames stuck on the screen.** A job that ended, or was left, while your jets were burning left their flames standing still in the picture for as long as a card was shown.
- **Trikes and trucks in the building view** stand on the ground, and lean with it on a hillside. They hung half a metre in the air there.

## v0.9.0 (2026-12-25, alpha)

Everyone in a group needs this version, and a server of your own has to be updated too.

### New: night

- **The light of a job.** Dawn and evening with a low sun and long shadows, a blue night, pitch dark, the red of an alarm, frost, gloom. Choose one for the whole job, or let it change at an area or a checkpoint. While you build, you see it.
  Until now the world was always in daylight. [How to use it](docs/players/strandbox.md#the-light). Seen live.
- **Lamps shine.** Street lamps, floodlights and tubes from the scenery light what stands near them, in the colour you choose, and so does any other piece from within: a ruin with red windows, a container that glows. Seen live.
- **Night delivery** is a new ready job: pitch dark, one crate, a lamp every so often, and BTs between them.

### New: scenery that moves

- **Any piece of the scenery can move.** Platforms and lifts that carry you, gates and drawbridges, carousels, beams that sweep round and throw whoever is in their way. All the time, or when somebody walks into an area, reaches a checkpoint or has beaten a group of enemies.
  [How to build with it](docs/players/strandbox.md#scenery-that-moves).
- **Obstacle course** is a new ready job, and the shelf **Moving** has the parts for your own.
- **Whoever falls is back at the last checkpoint**, unhurt, in a job that says so. An area can send people back as well.

### New: shoot-outs

- **Players shoot each other, in a match that says so.** Two sides, a base for each, weapons that lie there for everyone, cover in between. A knock-out is worth 20 points and costs nothing: you play on in your base a few seconds later.
  [How to build one](docs/players/strandbox.md#shoot-outs); a whole one stands under **Begin with**. Seen live with two copies of the game.
- **Nobody is shot who has not agreed to it.** A shoot-out is announced as one before you join, it needs **Hostile mode** in the rules of the server, and outside of it nobody can hurt you.

### New: steal the crate

- **Every side has a crate in its base, and the others want it.** Walk up to theirs, carry it home over your head while everybody sees where you are, and do not lose yours meanwhile. Whoever is knocked out drops it.
  **Steal the crate** is a new ready job, and **Crates to steal** in the rules adds it to any match with teams. [How it goes](docs/players/strandbox.md#crates-to-steal).
- **A base protects only its own side.** Whoever is in the base of the others can be hit there.

### New: people in your jobs

- **Somebody to talk to.** Preppers, porters, doctors, soldiers and the people of the story stand, sit, lean or wave where you put them, turn their head to whoever comes near and call out to them. You write what they say, and up to three answers. With enemies close by they duck, and near a BT they hold a hand over their mouth.
  [How to use them](docs/players/strandbox.md#people).
- **The answer decides.** Enemies, gates, the light, a song or the end of the job can follow from having heard somebody out, or from one answer.
- **A favour** is a new ready job: somebody sits by a broken truck and needs help, and there are two ways to do it.

### New: things to pick up

- **Crystals to collect,** in six colours, low or 200 m up. All of them together in a convoy, the most of them in a match, everybody their own in a race. A gate can open or enemies can come once you have those of one colour.
- **Whoever takes one of the others is stronger for a while:** big leaps, fast feet, a shield, blood, three times as large, or a surprise. They come back after a while. [How to use them](docs/players/strandbox.md#things-to-pick-up).
- **Crystal rush** and **Treasure hunt** are new ready jobs.

### New: statues

- **Figures of the people of the story and of the BTs, at any size,** from a toy to a tower of 100 m. Chiral crystals, helmets, boots, bombs, a helicopter, a mannequin and a house of blue light too: 73 pieces on the new shelf **Statues**. **Size** in their settings; nothing touches them, you walk through.

### New: signs

- **Your own words in the world.** A name over a gate, "This way" at a fork, the rules where a match begins: letters of light, a dark board, or an arrow that runs the way it points. Six colours, up to three lines, letters from the height of a hand to ten metres.
  [How to use them](docs/players/strandbox.md#signs). In six of the ready jobs you find some.

### New: people who walk

- **They stroll about, walk a route you draw, or come along with you.** On their own feet, up and down the hill, with a rest where you want one. While you build you see where one goes.
- **Bring them home.** Whoever talked to them leads the way, and the job can be done only once they are there. Turn round to tell them to wait, or to come on. Drive up to them and they ride along, in the cab, on the back of the truck or behind you on a trike.
- **Guides.** Somebody you send along a route can wait when you fall behind and hurry when you do, and anybody can carry a light, which at night is the one thing to follow.
- **Something can happen once they are there:** a message, a gate, enemies, the end of the job. [How to use them](docs/players/strandbox.md#people-who-walk).
- **Bring them home** and **Follow the light** are new ready jobs.

### New: cameras in your jobs

- **Scenes like in a film.** Place a camera where you fly, and for some seconds everybody sees what you saw: the camp before one goes in, a gate that opens far away, the boss as it comes. With words under the picture, seven ways to move, three lenses, and several one after the other.
  [How to use them](docs/players/strandbox.md#cameras).
- **An opening for your job.** Cameras that nothing is linked with are shown to whoever comes to its start for the first time.

## v0.8.1 (2026-12-25, alpha)

### Privacy

- **Your Steam session ticket stays on your PC.** When the game signed in to an OpenStrand server it sent its Steam session ticket along, unencrypted, to the main server and to friends' servers. The ticket is no password and nobody can
  sign in to Steam with it, but it did not belong there. It is not sent any more. A friend's server still gets your Steam id, by which it knows you.
- **The main server is no longer told who your Steam friends are.** The game asked it for them by their Steam ids. It never answered or stored them.
- **[Is OpenStrand safe?](docs/players/safety.md) now says what of your Steam account goes where.** It left out the ticket and the friends' ids, and said that servers never show your Steam id to other players. On a friend's
  server the others' games can read it.

## v0.8.0 (2026-12-25, alpha)

Everyone in a group needs this version, and a server of your own has to be updated too. Every entry was seen in the running game on one PC; the ones with more than one player only where it says so.

### New: the wild things

Jobs where the usual rules of the world do not hold: [how to build them](docs/players/strandbox.md#the-wild-things). Ready ones stand in the catalogue under **Begin with**.

- **Leaps.** In a job that has them, hold the jump button, look where you want to go and let go: you leap up to a kilometre, bound on as you land, leap again in the air or glide. No fall hurts.
- **Vehicles that fly.** Jets that push a truck up to 1,600 km/h, wings that fold out, a cushion of air, wheels up to eight times as large, and one truck that changes between them at a press (**M**).
- **The long train.** Up to twenty floating wagons behind a truck. Too fast into a bend, and the last ones are gone.
- **Forces.** Launch pads, a cannon you climb into and aim with your look, wells that hold you, repulsors, updrafts, winds, low and high gravity.
- **Sky races.** Checkpoints can stand in the air and are flown through.
- **Ride the monsters.** Climb on the whale, the titan, the lion or the octopus (**J**), lead it, and strike with it: the titan throws rocks where you look, the whale dives and bursts out of the tar. Friends sit behind you. Or one player **is** the monster.
- **The floor is tar.** The game's own sea of tar covers all bare ground, rises, or comes after you from the start. The last one standing wins.
- **One giant against all.** Whoever starts it is up to eight times as large, with a view and steps to match, and treads on the others. Or everyone is tiny.
- **On your own server:** the rule `powers=on` gives everyone leaps and changing vehicles everywhere outside a job.

### New: arms and gear for everyone

- **Weapons and equipment in your jobs.** Launchers, rifles, handguns, grenades, the bola gun, blood bags, skeletons, ladders and carriers lie where you put them, loaded, and every player finds their own, whether or not they have unlocked it.
  **How many** sets up to eight around the place, **Comes back after** puts another there when one was taken. When the job is over all of it is gone again, off your back and out of your hands too.
  [More about it](docs/players/strandbox.md#arms-and-gear). Seen live with two copies of the game.
- **The ready jobs use them.** The boss, the waves, the ambush, the heist and **One of you is the titan** begin with what you need for them.

### Better

- **Larger jobs open again.** A job of more than about thirty things that you had built or saved could not be opened after the game was started anew, and then Strandbox and the jobs stood still until the next start. Nothing was lost: the files are still there, and they open now.
- **A ready job starts at once.** Choose its card under **Begin with** and press **Ctrl** and **Enter** (Start on a controller): it begins where you look, and you are in it. What you had open is saved first.
- **The launcher says when a start went wrong:** the store has not started the game, the game started too late, or it runs without OpenStrand, and what to do about it.
- **Jobs start lighter.** A job loads only the enemies it has, not all there are: 0.1 GB instead of 1.4 GB in the one measured.
- **How a race ended reads better.** Whoever did not reach the end "did not finish" instead of "gave up", and places are said in your language too.
- **How other jobs ended is told too:** who was the last one standing and how long everybody lasted, and whether the monster was brought down.

### Fixed

- **Under a roof** building took the roof for the ground, in every version since v0.5.0. A job whose start stood under one did not begin ("the start of the job did not load"), Sam stood still for twenty seconds after each flight, and ready jobs, rows and the rings of a job stood on top
  of the roof. The gate of a distribution center is such a place. Going to a player or a job under a roof sets you down on the floor at once too.
- After a job the old line about it no longer comes back over the game's own gauges once its card is gone.
- Braking hard in a truck or on a trike no longer interrupts what the others see of it: for as long as the brake was held, how it is driven was not sent to them.
- A round from another player's game that yours has no data for is left out. A changed game could stop yours with an error that way.
- In rare cases the game could close by itself right after its start with OpenStrand: when a sound began in the very moment the mod took hold of the game's sounds.

## v0.7.0 (2026-12-24, alpha)

Everyone in a group needs this version, and a server of your own has to be updated too. Checked with game-free tests; seen live only where an entry says so.

### New

- **In your own language:** German, French, Spanish, Brazilian Portuguese, Russian, Japanese, Korean and Simplified Chinese beside English. The launcher and Setup speak the language of Windows; building, F11, matches, messages and the
  mod's pages in the game the one the game is set to. The globe at the lower left of the launcher chooses another. The things of the game have the names its own version in your language gives them. These are first translations, not yet read by players who speak
  them: [corrections](docs/contributing/translating.md) are welcome and need no tools. Seen live in German, Chinese and Russian.
- **Names and jobs in your own letters.** Your name, the names and texts of jobs, collections and searches take letters of any language; until now only plain English ones. **Ctrl** and **V** pastes in every text field in the game,
  for letters its keyboard does not write. The search while building and in F11 finds a thing by its name in your language and in English. Everyone in the group needs this version for it.
- **Quick chat in everyone's language, and with strangers too.** Hold **X** and say "Wait for me": each player reads it in the language of their own game. **Hello** and **Follow me** are new among the eight, and they stand around you on a wheel instead of in a list. It works on servers without a text chat now (rule
  `chat=quick`); on the main server you can also type (**Y**). Seen live.
- **Who is here, and go to them (F11).** Everyone else on the server, how far away and what they do; one press sets you down beside them, and **Go back** brings you back. Needs a server of this version with the rule `travel`; the
  main server will have it. Seen live with two copies of the game.
- **Somebody has come.** While you play on a server that is open to everyone, the message feed says when another player arrives. Seen live.
- **Silence or report somebody.** In F11 under **Who is here**, **Del** (**X** on a controller) on a player: leave out their chat, quick chat, calls, pings and invitations, in your game only; or tell the owner of the server what they
  write or how they play. **Del** on a job reports the job. Whoever hosts reads the reports in the launcher under **Server owner**, and can ban a player or take a job off the list there. Needs a server of this version. Seen live.
- **The three best porters of the week** wear their place on their name tag, for everyone on the server. Not seen live.
- **A row in two clicks.** Place one thing, hold **Ctrl** and click where its row ends (on a controller: hold **Y**): a fence, a wall or a street of ruins stands there end to end, checkpoints, enemies or cargo evenly between the two ends. **In a row** in the settings changes how
  many. Seen live.
- **Send trouble to the others.** In a race or a match, enemies and bosses can come to every runner but the one who set them off (**Who meets them**: **Only the others**). Get to a checkpoint first, and the MULEs wait for the rest. Seen live.
- **Enemies that find you.** While you build from the air, **It comes** in an enemy's settings also takes a time after the start, the moment BTs catch someone, or someone going down; **Where it comes** puts it around whoever brings it, or
  30 to 200 m ahead on their way, wherever that is. An ambush after five minutes, or a catcher that rises where the BTs had you. Seen live.
- **Rings go behind you.** The rings, walls of light, lines and best-run lights of a job were drawn over Sam. They now stop at his outline, his cargo's and other people's, while you build and while you play. Behind a hill, a rock or a house they are faint.
- **They come for you.** MULEs, Homo Demens and soldiers in your jobs can be set to come for whoever plays, on foot, from wherever they are (**What it does**: **Comes for you**). Seen live.
- **Welcome.** A small card says what there is to do and ticks it off, on your first visits only: on a server that is open to everyone who is here, say something, play a job, build one (seen live); in a group that plays the
  story the co-op keys, who carries what, say something, point somewhere out (not seen live).
- **An earlier version again.** A job you published more than once can go back to the version before: **P**, **Version 2 again**. What is open is saved first. Seen live.
- **First steps.** Whoever has not built before sees five things to try on the first flights with **F6**, ticked off as they are done, and then never again. Seen live.
- **Try only these.** While you build from the air, choose one group of enemies or several and press **Ctrl** and **Enter**: only they come, at once, and the rest of the job may be unfinished. Seen live.
- **Larger words over the game.** **+** and **-** while you build, for everything the mod draws over the picture; kept for next time. Seen live.
- **A link to a job says its name,** and the page it opens speaks nine languages.
- **The job of the day in the launcher.** The **Play online** card shows it and who does it best today; one click starts the game with that job waiting for you.
- **What is new,** told once after an update in the launcher, and any time under **More**.
- **Each other's porter profiles.** The game's own pages about another porter (grades, likes, distance, medals) are filled for the players of your server; they were empty. Needs a server of this version. Not seen live.
- **A message, rain or a wave every so many seconds.** A job's trigger that comes after a time can come again and again.

### Changed

- **The launcher's Jobs page** (**More**) is written for players: what a job is about and who is in the way, a link or a text somebody sent you in one field, **Begin my next game with it**, and a page of ideas for your own.
- **The launcher's Saves page** says in three lines what a player needs to know: co-op saves are kept apart, and your ordinary ones are never changed.
- **Flying and turning go by where the keys are.** On a French keyboard you fly with Z Q S D, on a German one Y and X turn a thing; the hints name the letters of yours. Not seen live.
- **A clear view while you build from the air.** The game's own display is out of the way and back with Sam; chat and other messages appear under the job's card meanwhile. Only the keys that matter now are shown, and **H** shows
  all of them. Seen live.
- **The main server's own invitations wait** until two players have been here together for three minutes. The first two players were asked while their games were still loading.

### Fixed

- **Going to another area during a job no longer freezes the game.** Whoever travelled that far while a job ran stood in front of a still picture without Sam, for good, and could only close the game. It was so in every version with jobs until now. Seen live before and after
  with two copies of the game.
- **What a job brings when BTs catch you, or when you go down, waits until you are up again,** enemies and timefall alike. It came while they still had you, or was refused because you were down.
- **Building from the air is in your language to the end:** the shelf of everything in a job, what was just set off, the short answers at the top, and the names and messages offered with the arrow keys were still English.
- **Enemies on a drawn route no longer turn back halfway.** Whoever had more than about 30 m to walk to the next point was sent back to the first one after half a minute.
- **Typing in F11 no longer does anything else.** Letters of the search also pinged, opened the quick chat or handed over cargo.
- **The questions before you join a server are there again.** Since v0.6.0 the launcher showed the answers for "Share what I build here" and "Let this server take my older strand" without the questions above them; the note while the
  host's save is fetched and a heading in **Who I see** were missing too.
- **Setup no longer keeps the unpacked files of every version it ever installed** (about 57 MB each, in `%LOCALAPPDATA%\OpenStrand\setup`): the last two stay.
- **A game that signs in to its server again is let in.** Back at the title screen, or after a lost connection, a player was refused until a new start from the launcher, once more than two minutes had passed since the first sign-in.
  Found on the main server. Needs a server of this version.

## v0.6.1 (2026-12-23, alpha)

Plays together with v0.6.0. For the new switch everyone who uses it and the server need v0.6.1. Checked with game-free tests; seen live only where an entry says so.

### New

- **Stay on the game's own online service while you play with friends.** A switch under **Host a game** and **Join a friend** (Steam, off until you turn it on): your game signs in to its own online service with your account,
  strangers' structures and signs are there as always, what you build goes there once, and friends who have it on too get a copy in their game. You play a copy of your ordinary save, kept for this alone. The Strandbox, shared cargo
  and materials and leaderboard entries are off for you while it is on. Seen with two game copies and a stand-in for that service, and signed in to the real one with one account; two accounts at once are for you to try.

### Changed

- **The main server invites everyone to one of its jobs or matches every 20 minutes,** when at least two are on and nobody else asks.

### Fixed

- **A server with leaderboards on (`rankings=on`) was asked for the season several times a second by every game.** Its dates were in the wrong unit, so the season always looked over. Off is the default. Needs a server of this version.
  Seen live.
- **A broken order route in a save no longer crashes the results screen** at every try. Found and solved by Stranded Together (v1.0.19); OpenStrand mends such a save too.
- **"Not started" and "Not joined" in the launcher are no longer green.**

## v0.6.0 (2026-12-23, alpha)

Everyone in a group needs this version, and a server has to be updated with it. Checked with game-free tests; seen live only where an entry says so.

### New

- **Strandbox: build a job together, live.** **Save and share**, then **Build it together**: others on the server find it there or with **F11** and build along. Everyone sees what the
  others place, what they have chosen and where they look from. Undo takes back only what you did yourself. Needs a server of this version. Seen live.
- **Race the best run.** The best run of a job runs beside you as a light with its player's name, and at each checkpoint you hear how far ahead or behind you are. Beat it and yours
  is the one the others race. Needs a server of this version.
- **You see a job before you play it.** At the start of a job you have not played yet the camera flies along it once, past its checkpoints to the end and back. Any key ends it.
- **The job of the day.** Where players find each other, F11 has one job that is everyone's for the day, with who did it best today.
- **Porters of the week.** F11 has a ranking that begins anew every Monday: points for jobs done, matches won, best runs held and for jobs of yours that others play. Needs a server of this version.
- **A race starts with three, two, one,** and the checkpoint after the next one is shown too, with an arrow to it.
- **A run has its own card.** Clock, best time, what to do next and how far, your place and the checkpoints at the top of the screen, instead of a caption over the game's gauges.
- **I have played this before.** Switches for players who know the game, each off until you want it, in every mode and alone: no camera swing when BTs are near, the pages after a
  delivery go by themselves, loading screens close by themselves, scenes are skipped, the repeated ones or all, and the packages on a loaded truck have fewer labels or none. Seen live.
- **Play solo starts without the three notices** that the game could not log in to its server: alone it does not try any more. On a group's server the login stays, it is how the game meets the group.
- **Strandbox alone.** **Play solo** has the Strandbox too: build, try and save jobs with **F6** without any server. The title screen names the keys that do something.
- **The normal game.** A fifth way to start in the launcher: the game as it is, with your own saves and its own online service, and only the switches of **I have played this before** that you turn on. Nothing of
  co-op is in it: a small library of its own with these switches and no way to open a connection takes the place of the mod.
- **Strandbox: Surprise me.** One more thing to begin with: another whole job every time, a delivery, a race, a match, a boss or waves, with its places, enemies, weather and song. Play it
  as it is or change it.
- **Strandbox: everything in this job on one shelf,** with what brings it and how far it is; take a card and you are there.
- **Strandbox: set things out.** Choose three things or more, and put them in a circle, a line or rows, as far apart as you like.
- **Strandbox: the game's own scenery.** More than 3,000 pieces on five new shelves: ruined buildings, the tents of MULE camps, fences, trenches, wrecked cars, roads, cliffs, trees, bones. The
  piece in your hand stands there before you place it, and one press shows the next of its kind. They are solid, can be turned, raised and tilted, and are there for everyone who plays the job; enemies walk around them. Seen live.
- **Strandbox: a fence from one piece.** **In a row** sets copies of a piece end to end, up to 60, each on its own ground.
- **Strandbox: Last stand and Surprise me send their MULEs to you.** They used to wait where they appeared. A test run now ends when its draft is closed or another one is opened, and the next one starts.
- **Strandbox: whole scenes in one press.** A MULE camp, a dead street, a container yard, a roadblock, a trench, a bombed square. The ready-made jobs and **Surprise me** stand in such places now, and the
  map of a job in F11 shows them.
- **Strandbox: the game's own songs.** A shelf with all 44 of them; stay on one to hear it. Put a song down as a zone, at a checkpoint or at the start of the job, and it plays
  for whoever gets there, with its name on the screen. Seen live.
- **Strandbox: what you place is there at once.** Enemies stand there asleep while you build, cargo and vehicles too, and go along when you change them. Bosses, BTs and guns come only when it is
  played. **Show it as it will be** in the job's rules turns it off. Seen live.
- **Strandbox: only one of several comes.** Choose two to eight groups of enemies and turn on **Only one of these comes**: another each time the job is played. Seen live.
- **A new launcher.** One drawn window: a large **Play online** card, host, join and solo beside it, large switches and cards everywhere, questions
  inside the window, and a screen of its own while you play. `--classic`, a screen reader or high contrast keep the plain controls.
- **A new Setup.** It finds your Steam, Epic and Xbox copies, installs with one button, updates every copy at once, and shows when it is done.
- **You see a match in the world.** Capture zones glow in the colour of who holds them, and the next checkpoint stands under a light. Seen live.
- **Your own things in the Strandbox.** Choose several things at once, join them, and keep a camp or an arena under a name to put down in any job.
  Four more whole jobs to begin with: a team battle, a last stand, a heist and a way through the BTs. Your own things seen live.
- **A server can start things by itself.** With the server rule `job_events` it invites everyone to one of its jobs or matches every so many minutes. Off unless the host turns it on. Seen live.
- **After a job, F11 asks what next:** play it again with everyone, say you liked it, or go back.
- **Strandbox: play from where you look** (Ctrl and Enter), and F6 ends a test at once. **Unhurt while you try it** keeps you alive in a test. Seen live.
- **Strandbox: see the whole job from above** (M, or the right stick pressed), and go through it thing by thing (PgUp, PgDn). Seen live.
- **Strandbox with a controller only.** Both sticks pressed open it. Names and messages can be chosen from ready ones that fit the job. Seen live.
- **Join a match or a convoy that is already going on.** F11 lists it under **Right now** as **Under way**, with how many are in it. You get the running clock, the score and the
  enemies already set off, and the smaller side in a team match. Needs a server of this version. Seen live.
- **Change a job from F11.** After you took a job from the list, **Change it** opens it in the Strandbox: your own for its next version, someone else's as a copy of your own.
  Seen live.
- **While you build, the rules say how many armed enemies the game can hold at once.**
- **A wish to play is over when it is over.** Whoever closed a job or began it still asked others for up to 45 seconds; they came to an empty start. Seen live.
- **Someone who drops a job is no longer counted as still in it.** The others could wait for them for ever.
- **F11 shows a job from above before you play it:** the start, the way, zones, cover and enemies on a small map. Seen live.
- **Try a job with others before you publish it.** Everyone on the server is asked, joins with one key, and you are back at building afterwards. Seen live.
- **Strandbox: two more goals.** Enemies can be set to **have to be beaten**, and a job can ask to **stay alive for** some minutes. The screen says what is left. Seen live.
- **Strandbox: one thing after another.** Choose enemies, point at others and press **C** (Y): those come once the first are beaten. What is linked with several
  places or groups can wait until all of them have happened, or come when half or one of those before it is beaten, and **Comes after** adds seconds. Seen live.
- **While you try a job, it tells you what was set off and why,** for example "3 MULE, in 10 s: the others are beaten". Seen live.
- **In a convoy, who arrives later meets the enemies too.** Who was more than 300 m away when a group was set off never got it. Seen live.
- **Enemies whose area or checkpoint you delete come by themselves again.** They never came at all.
- **Strandbox: groups stand as you say:** in a circle, side by side, in rows or scattered, and each one's place is drawn. **Spread** now counts for MULEs,
  Demens, soldiers and guns; it was ignored for them. Seen live.
- **Saved jobs can be deleted** from their shelf; they stay in the folder `jobs/deleted`. Seen live.

### Fixed

- **Several players hurting one BT at the same time all count.** Only the largest blow did. Needs a server of this version (Stranded Together fixed the same).
- **A cargo menu could crash the game of someone who follows another player's MULEs.** The mod could refuse a piece the menu was putting back. Found by comparing with Stranded Together
  v1.0.16; not seen in OpenStrand.
- **A lost package next to an open cargo menu stays shared.** The game gives it an order of its own then, and it could end up with both players (Stranded Together v1.0.18).

## v0.5.1 (2026-12-23, alpha)

Only the game's side changes: a server from v0.5.0 works with it.

### Fixed

- **You can publish what you built from the air.** In v0.5.0 the only way to publish, save or open a job was the debug menu, which players on
  the main server do not have. Now **P** opens **Save and share**: publish, save, copy as text, open copied text, a new job, and your saved jobs.
  With a controller it is the catalogue's last shelf. A job without a name is asked for one first. Seen live with two game copies: built,
  named and published by one, found by the other.
- **A race stays a race when you open it again.** A saved or copied race or match opened as a convoy, and **Enter** in the building view played it as one.
- **Keys do one thing while you build from the air.** Letters like **K**, **H** and **P** also did what they do on foot, such as recording a route.
- **The game says that you can build.** After joining, a line names the key for finding something to play, then the one for building (**F6**). Both are on the **F1** page.
- **What the server answered is shown while you build,** also when it refuses the job.

## v0.5.0 (2026-12-23, alpha)

The group's server has to be updated together with the game. Checked with game-free tests; live where an
entry says so, on two game copies on one PC.

### New

- **Play online: the main server, without an invite.** A card in the launcher joins it and shows how many are playing. Your own story and save.
- **F11 finds something to play.** The server's matches, deliveries and fights in one list, with who made them and who leads. Pick one and
  everyone on the server is asked; joining takes one key and takes you to the start. Seen live with two game copies.
- **Links to jobs.** Publishing a job on the main server copies a link. It opens the launcher and the job waits for you in the game.
- **Building jobs from the air** in the Strandbox: fly, look, place. Enemies, bosses, structures, cargo, vehicles, weather, zones and traps, tried at once.
- **Points matches,** for everyone alone or in two to four teams: hold zones, reach checkpoints, beat enemies. The server keeps a ladder.
- **The title screen says what to do.** A card beside the game's menu says whose game this is, what Continue and New Game do now and who
  else is there; a guest reads that they wait for the host. **Drawing over the game** in the launcher's settings turns it off. Seen live.
- **Points matches have a scoreboard,** with your own side first, the clock and whether you hold the zone, and the end says who won. A knocked-out
  player plays on from the start after 8 seconds (or what the match says) instead of about two minutes in the Seam. Seen live.
- **A launcher that asks one thing at a time.** It opens on "What do you want to do?" with four cards: Host a game, Join a friend, Play online,
  Play solo. Each opens a step with only what it needs. Four tabs instead of seven: Settings holds Group settings, More holds About
  and help, Challenges and Jobs. The play styles say in one line what they are; the long lists come with Show every setting.
- **A cleared BT area is cleared for everyone in the shared story.** When one player's catcher fight ends with the area cleared, the
  others get it too, also a player who arrives within five minutes. Not yet seen live.

### Fixed

- **A player's name shows while their name is still on its way,** comes back some seconds after a pause menu or a load kept it away,
  and shows over a player seen as another character without a Sam body.
- **A visitor's hits hurt the BT Titan.** They were taken by the visitor's copy and went nowhere. Each hit now goes through the owner's
  game once, with the game's own damage. Seen live.
- **A Higgs fight with several phases carries on in a visitor's game:** his phase follows the owner's, and the last hit ends him for
  everyone. Not yet seen live; the one-phase replay fight is.
- **A visitor's hit on Higgs is no longer lost.** His game sometimes threw a hit away; it is noticed and sent once more. Seen live: four replay
  fights of four, the retry needed in two.
- **Visitors can finish a catcher that has almost no life left.** Only the player whose game ran the fight could. Not yet seen live.
- **Another player's truck is steered by what its driver did at that moment,** not by newer input on an older position. On a slow link it
  was up to a metre further off.
- **A passenger's seat follows the vehicle as it is drawn** when that vehicle is only shown and not simulated in your game.

### Known issues

- No longer listed: "MULEs do not always carry stolen cargo all the way home". With lost cargo as bait a MULE took it by itself and it reached
  the post in three runs of three. The earlier tests used materials, which a camp's radar does not count.
- Another player's truck can still jump by some metres on your screen when its driver sets off. None was seen while riding in it.
- Some of a visitor's hits on Cliff are still lost, also after one retry. He can be beaten together (seen live once).
- The titan's own tar wave and his tentacle grabs are each player's own.
- A player's own Sam was once found without suit, boots and backpack. The cause is unknown; the log now records when it happens
  (`OWNWEAR`).
## v0.4.5 (2026-12-22, alpha)

One fix for joining a friend's story. Checked with the tests of the changed parts and live on two game copies (Steam). A server from v0.4.4
works with it.

### Fixed

- **A guest who chooses Continue before the host no longer gets a black screen.** The title faded out before the load was refused and stayed
  black until the host continued; when the host started a new game or picked another save, the guest was stuck there. The menu now
  stays, and the guest still loads in when the host continues. Not on the Xbox app yet.

## v0.4.4 (2026-12-22, alpha)

Other players, your own character and anyone riding in a vehicle now move in every frame your game draws instead of about
16 times a second; passengers sit in their seat on the driver's screen; a truck takes more than one passenger; and a crash on
a broken online answer is guarded. Checked with the full game-free test suite and live runs on two game copies, not yet in
a tester's game. The group's server has to be updated together with the game.

### New

- **More than one passenger:** a truck takes one in the cab and six standing on its roof, a bike two behind the driver. Each
  rider takes the first free place; nobody is refused. Seen live with two passengers.

### Changed

- **A case set down in the cargo menu reaches the other players at once,** while the menu is still open.
- **A passenger in a truck's cab wears no pack and no spare shoes there,** on every screen.

### Fixed

- **Playing as another character is smooth on your own screen.** The character jerked while Sam's own backpack and boots floated along
  behind it; the character, its gear and its cargo now move in every frame, and Sam's own gear stays hidden.
- **Other players are smooth on your screen, as Sam or as another character.** They moved about 16 times a second; now they, their
  gear and their cargo move in every frame your game draws.
- **Players in a vehicle sit in their seat on your screen and move with it.** A passenger rode 5 to 7 m behind the truck and a driver
  sat in front of his own; both moved about 16 times a second.
- **Playing as another character, you no longer slide away when you stand still.** The copy of your own gear that the character
  wears pushed you; it no longer has a collision of its own.
- **A truck's passenger sits in the cab** instead of standing out through its roof, also in the Xbox app's copy.
- **The driver's truck no longer hardly moves** with a passenger aboard.
- **Getting off inside a garage no longer leaves the passenger on its roof.**
- **A passenger who was resting gets up before boarding** instead of keeping that pose inside the vehicle.
- **A broken online answer no longer crashes the game while it loads.** An answer the game's reader would crash on is
  ignored instead, and the request ends the game's own way.

### Known issues

- Riders were checked live in a truck on fairly flat ground: a bike's riders and steep ground are not seen live yet.
- MULEs do not always carry stolen cargo all the way home.
- These changes were checked with game-free tests and live runs on our two game copies, not yet in a tester's game.

## v0.4.3 (2026-12-20, alpha)

The Xbox app (PC Game Pass) copy of the game, experimental; two faults that could stop a friend's story after an order;
other players' Sams no longer drawn undressed; and the rest of the Epic copy's features. Checked with game-free tests and
live runs on two game copies, not yet in a tester's game. The group's server has to be updated together with the game.

### New

- **The Xbox app (PC Game Pass) copy of the game, experimental** (package 1.4.1961.0). It is another compile of the game than
  Steam's and Epic's, encrypted on disk: the mod names it by its loaded code and reads it through a map onto the Steam
  build, with the Xbox build's own bytes checked wherever they differ. Setup and the launcher find the copy, install into
  it and start it through the Xbox app; the launcher finds the Xbox account's saves; and the network protection lets the Xbox
  copy reach Xbox Live's hosts (`xboxlive.com`) and nothing else new. Seen live together with a Steam copy: the group
  (names, cargo claims), the shared catcher fight with its hand-over, story orders and their cutscenes, MULE camps, BTs and
  timefall, the hand prompt, group travel, vehicles (parked ones too), shared cargo, building, ziplines, the strand server, and
  the shared story's title screen.
- **A feature whose game code does not match your copy switches itself off** with a message and the rest of the mod runs;
  before, one mismatch kept the whole mod off.

### Changed

- **War shells show once:** your own game's launchers hold their fire while another player's game runs them
  (`war_shells_freeze`, on with `war_shells_draw`).

### Fixed

- **A catcher fight lost too much of the catcher's health when it was handed to a nearer player:** the damage done
  before the hand-over was taken off a second time. The catcher now keeps the health it had.
- **A player who finished a story order after a friend could lose the story behind it:** the cutscenes after the order did
  not play and the next order did not begin, because the friend's "already played" marks had been copied into that
  player's game too early. A game now takes such a mark only once its own story is past that order. Seen with
  order 10.
- **A player could be left standing without controls after a friend handed in a story order:** the friend's cutscenes were
  started in their game while their own order was still open, and the story had nothing to go on to afterwards. Story scenes
  that run on into the next ones now wait for each player's own hand-in. All other shared cutscenes are still watched together.
- **A refused travel to another player says why:** too close to a structure, another region, not on foot or over the
  cargo rule, or a late answer from the server. Before, one message named all of them.
- **A case MULEs stole comes back to the same place in every game:** another game's own MULE no longer keeps a second
  copy, and a case left on the MULEs' truck goes home when no porter is at the truck.
- **A player who joins a shared story for the first time while the host has no save yet** starts the New Game together
  with the host instead of in a playthrough of their own.
- **Another player's Sam could be drawn undressed:** the body now waits for the player's suit, and one dressed too early is
  dressed again.
- **Deadman had no visible hands:** his black gloves lay against his black jacket. His arms now stand out from it.
- **The pack no longer sits beside your own character** after a clothes change, and a porter suit's colour no longer shows on
  the hood alone.
- **A beaten Cliff or Higgs is beaten in the visitor's game too;** before, the visitor's game could start the fight over.
- **Stolen cases go home to the MULE post** and come back to whoever takes them there.
- **The Epic copy:** Help struggle free and the double's construction request work; a held-back achievement no longer
  freezes the game; a rain shelter is no longer built again and again.
- **On a server without player keys the host leads the title screen and the cutscene vote,** as on one with keys.
- **The diagnostics report names the game build of an Epic or Xbox copy** instead of calling it unsupported.

### Known issues

- Not yet seen live on the Xbox copy: joining a shared story through the launcher with the host's save, the body guard,
  achievements reaching Xbox Live in co-op, and the Xbox player's own truck and structures on a Steam player's screen.
- Some story scenes that run on into the next ones (25 of 98) are no longer watched together when one player hands in the order
  first: each player gets them at their own hand-in.
- MULEs do not always carry stolen cargo all the way home.
- The titan fight's tar and hunters are each player's own, and the finish of a Higgs fight with several phases has not been seen
  in a visitor's game yet.

## v0.4.2 (2026-12-17, alpha)

Story bosses shared between every game near them and on by default, the shared story starting together from the title
screen, your own gear on your character, the tester-reported visual bugs (the BB outside the pod, missing name tags),
fewer launcher settings, and the Epic Games Store copy of the game. Checked with game-free tests and live runs on two
game copies, not yet in a tester's game.

### New

- **Story bosses and catcher fights together are on by default.** In group play the mod turns on story bosses together
  (`group_bosses`, with Higgs and Cliff) and fights with visitors (`host_fights`, `join_fights`) by itself; the
  launcher's new **Fights together** box is on in Story with friends and Stay together and off in Own pace, and a box
  you untick is written as off. The Order 16 catcher is one catcher in every game near it: a visitor's hits reach it
  and its defeat counts in every game.
- **The shared story starts together from the title.** A group that plays one shared story gets the title flow by
  default: a guest's Continue or Load waits while the host is on the title; when the host presses Continue, the guests'
  games load too; when the host starts a New Game, the guests' Continue/Load is held for five minutes so they start New
  Game too. Solo games and groups of own stories are unchanged; `title_flow: false` turns it off.
- **Your own gear on your character** (`self_character`): your backpack, cargo cases, pouches and BB pod now sit on the
  character you see yourself as, fitted the way other players see them; your real gear is hidden while the character
  stands in and shows again the moment it stops (loads, cutscenes, the private room, clothes changes). A clothes change
  in the field keeps the character view and rebuilds the gear.
- **Other players' war shells are drawn in your game:** in the wars, a shell fired by a launcher another player's game
  runs flies across your screen with its own trail and whistle and bursts with its own explosion, and never hurts you
  (`war_shells_draw`, on with `war_shells`). Each game still fires its own launchers too until a launcher freeze exists.
- **The Epic Games Store copy of the game** (build 4027081.179, the same build as Steam's) is supported. The launcher
  finds it, installs into it and starts it; the mod reads the Epic executable through a map onto the Steam build, so
  every check of the game's code works on both; the Steam-only guards switch off with a message and the achievements
  guard holds Epic's achievements and stats the same way; the launcher uses the Epic account's save folder (`epic_<id>`)
  for your saves, shared story saves, test saves and playthroughs; and the network protection lets an Epic copy reach
  Epic's own sign-in host (`api.epicgames.dev`) and nothing else new. Seen live: an Epic copy joined a Steam host's
  group, and each player saw the other with their name and the hand-over prompt.

### Changed

- **Fewer launcher settings.** **Offer my fights** and **Join offered fights** are one box, **Fights together**, which
  turns offering and joining catcher fights on or off together (an older `launcher.ini` that had either turned off
  starts with the box on). "Fights carry on when a player leaves" is gone (the hand-off is always on with story bosses
  together). "Story boss on demand" is part of **Boss Battle replays together**. "Show advanced settings" and "Show
  every setting" are one setting. Story bosses together turns on the Higgs and Cliff fights through `group_bosses`
  alone; the launcher no longer writes separate keys for them. The F9 key warning now names what F9 does today (gives
  back put-aside cargo).
- **Finish story orders** offers only **each** and **together**. "The host hands in" is hidden until it is built
  properly (the guests will move onto the host's finished save during the session); a `launcher.ini` that still says
  `story_finish=host` reads as **each**.

### Fixed

- **The BB floated outside the pod** on other players' Sams and on characters with their own attachment points (Sam in
  casual clothes, the child): it now sits in the pod.
- **Other players' names went missing near dropped cases:** the game shows only three names at once, and players now
  come before case labels. A name refused while a menu or load was open comes back as soon as the player is shown
  again, and names appear over players shown as characters even with character looks off.
- **A character body that failed its checks** is tried again after the next area load instead of never (idea:
  Stranded Together v1.0.9).
- Live-checked: the rain hood from the game's own rain, the exoskeleton tint, the child body's gear, the body, carrier
  and gear coming back after the private room's load.
- Diagnostics: the log says which body variant other players' Sams were dressed from and warns for a changing, naked or
  skeleton-only variant.

### Known issues

- After a clothes change the pack can sit beside your own character for a few seconds.
- After leaving the private room a character body's cuff was once missing and the baby sat a little off (seen twice,
  not understood yet).
- A porter suit's colour shows only on the hood of a character body.
- War shells appear twice: your own game's launchers still fire as well as the shared shells.
- The baggage gate's post rule never applied in a live run.
- BT-area catcher fights are on by default, but only the Order 16 catcher is proven live.
- On the Epic copy, **Help struggle free** (the rescue pull) and the double's construction request switch themselves
  off: their code differs in the Epic build and is not mapped yet. An Epic player on another PC, Epic hosting and a
  shared story save between a Steam and an Epic account are not tested yet.

## v0.4.1 (2026-12-16, alpha)

Fixes for problems two testers hit on v0.4.0 when one hosted and the other joined, the rest of character choice
(gear, looks and seeing yourself as your character), and seven features that write into the game (story, subtitles,
MULEs, corpses, cargo, war shells), now proven live and on. The fixes were checked with game-free tests and the
regular live regressions, not yet in a tester's game.

### New

- **Characters wear your gear** (character choice stage 7, `character_gear`, on): a player drawn as a character carries
  their backpack with its cases, the pouches, hip racks, the BB pod with the baby and the cuff on that body, on the
  other players' screens, as on Sam. The pieces hang on the character's joints where Sam's helpers sit, move with it,
  and move over to the next body when the pick changes or after a cutscene. Seen live on Die-Hardman and Fragile.
- **Characters wear your looks** (stage 8, `character_looks`, on): a body in a porter suit takes your suit colour; the
  exoskeleton you wear (speed, all-terrain, power, support) and, on a porter suit, your raised rain hood are drawn on
  the body; Sam's cap and glasses are hidden on a body whose own head is covered; and a player drawn as a character
  now has a name tag, at that body's head height. Seen live on Fragile, Die-Hardman and Deadman.
- **See yourself as your character** (stage 9, `self_character`, on; launcher: Me, "See myself as my character"): with
  a character other than Sam picked, your own Sam is drawn as that character too, wearing Sam's gear. You see plain
  Sam in the private room, while your clothes change, in loads, cutscenes and a game over, with a short pause before
  the character comes back. If the body ever pushes Sam it is taken away and you stay Sam. The cargo menu still shows
  Sam. Seen live walking, running, riding a bike, in the private room (from the terminal, with its cutscene and load)
  and with the camera against a wall (the body steps aside so you never look out through its head).
- **Story facts are set in your game** (`story_facts_apply`, now on with `story_facts`): a story fact a friend's game
  changes is set once in yours with the game's own setter. A checkpoint made afterwards keeps it and loads cleanly
  with the writes switched off. Facts the game itself does not save are not kept, as in the game.
- **Friends' subtitles in your game** (`subtitle_relay_apply`, now on with `subtitle_relay`): a line another player's
  Sam says shows once in your own subtitle bar under their name and goes when theirs does. A line whose end never
  arrives is taken down after 15 s, old lines are not shown, and a line your own game plays is never shown twice.
- **The title-screen Continue/Load gate** (`title_flow_apply`) now comes on with `title_flow`: while the host holds
  it, a guest's Continue waits on the title screen and loads the save when the host releases it. `title_flow` itself
  stays off by default.
- **MULE hits through the game's own damage path** (`group_enemy_native_damage`, on with the MULEs' authority): a hit
  another player lands on a MULE your game runs now goes through the game's own damage path when the record queue
  cannot take it, instead of being dropped (the other player's body has no actor id in your game). It counts once and
  fills the tie gauge.
- **Carried-off corpses disappear everywhere** (`group_corpse_apply`, on): when another player carries off or disposes
  of a MULE corpse, your copy is hidden; it shows again if they put it down, and stays hidden once it is gone.
- **No cargo lost into a MULE another game runs** (`group_baggage_gate_apply`, on): your game refuses to move cargo into
  a MULE it only follows for another player, so nothing disappears when that player's game reloads. The gate is now
  per MULE: MULEs your game runs still steal and deliver, also in a camp shared with another player (as first built,
  it would have stopped every take in a shared camp).
- **War shells shared** (`war_shells`, on with the shot sync): in the war areas the shells of the launchers your game
  runs are sent to the other players. The other players' games do not draw them yet.

### Fixed

- **"Steam is registered to another game folder" when the game is in another Steam library** (for example a
  `SteamLibrary` folder on another drive): the launcher read Steam's folder from one registry entry, which some
  libraries do not have or which keeps an old folder after a move. Steam's folder is now the one its library lists
  (`appmanifest`), the registry entry is asked only without one, and a Steam that names no folder no longer stops the
  start. When the folders really differ, the message names Steam's folder. It no longer suggests a test-copy switch:
  a game started that way can start without OpenStrand.
- **The host was told "The server does not know this group's key"** after the launcher's settings were made again (a
  new invite): an older group server of the same install still held the port with the old key. The host's launcher now
  stops its own older server once, starts one with the current key and asks again; something else on that port is
  named as such.
- **A friend joining again was refused with "A set of saves is already stored where the active one has to go"**: a
  stored copy of those saves from before blocked the switch. It is now moved whole to `playthroughs\kept\` and the
  join goes on; nothing is deleted.
- **Crash while showing another player's gear colours (`others_gearlooks_apply`):** a game could crash when another
  player's gear piece was a different model from the copy drawn for it (a tester's crash, 2026-12-15). A colour or level
  meant for a part of their piece that the drawn copy does not have is now left out (and logged once) instead of being
  passed to the game. Checked with game-free tests only.
- **The game crashed at the start with a frame limiter or overlay installed as another Steam app:** such a tool's
  `dxgi.dll` in the game folder loads its other file from its own Steam app folder, OpenStrand refused it, and the tool
  brought the game down. Files inside another Steam app's folder (`steamapps\common\<app>\`) of the game's Steam
  library or Steam's own now load like the game's.
- **A crash inside the game's own crash handler** (the stack ran out): the handler looked a function up through
  OpenStrand's hook that had just faulted. The hook now passes such a call straight through.
- **"Cannot replace launcher configuration"** when another program (an antivirus, a sync tool) held the file for a
  moment: the launcher waits and tries again, and if it still fails it names the file and the system's reason.

- **Launcher: the note under "Host's cargo in my game" shared its window id with the Quick chat box** on the Group page,
  so the launcher could find the note where it meant the box. The note has its own id now.

### Changed

- **The crash notice names the DLLs the game was refused** before it crashed, and how to allow one (`extra-modules.txt`).
- **Diagnostics:** when another porter's carrier cannot be read, the log says which check failed, once per run of
  failures.

## v0.4.0 (2026-12-14, alpha)

Most of this release brings in work from the partner mod [Stranded Together](https://github.com/TrollTaylor/stranded-together),
ported with its author's permission and adapted to OpenStrand: any number of players, our own server, one owner chosen
for each shared thing, and their fixed rules turned into settings. What was taken is listed in [CREDITS.md](CREDITS.md).
Most of it was checked in two or three game copies on one PC only; each item says how far it got.

### Added

- **My character (`my_character`, `show_characters`, `characters`; New — please test):** in the launcher's Group settings,
  **My character** lets others see you as one of 80 characters from the game's cutscenes: Fragile, Die-Hardman, Deadman,
  Heartman, Mama, Higgs, Cliff, Bridges staff, preppers, soldiers and more. **Recommended** comes first (Porter, Fragile in
  a porter suit), then all characters (experimental). You still see yourself as Sam. It is off by default: everyone is Sam
  unless they pick. **Show other players as their characters** (on) can be turned off to see everyone as Sam. A server
  owner's rule `characters` (`all`, `recommended`, `sam` or a list) limits what may be chosen on that server. The body is
  the game's own cutscene actor, posed every frame from the other player's whole skeleton (77 joints) and fitted to the
  character's proportions. At most 8 character bodies show at once within 80 m, and at most 4 different characters
  (`character_bodies`, `character_kinds`, `character_metres`). Bodies are removed during cutscenes and come back after.
  Checked in two game copies on one PC: all 84 bodies spawned, passed their checks and were posed, with no crash (+0 to
  77 MB each), and a walking player shown as Fragile was posed live (469 poses written, 0 refused). Not checked: how each
  character looks body by body, and no human two-PC play. Gear (backpack, BB) is not on character bodies yet.
  ([doc](docs/design/character-choice.md))
- **Other players' whole skeleton (`partner_skeleton`, on; New — please test):** every other player's body, Sam or
  character, now shows their exact pose joint for joint, through one hook on the game's model animation. Not run live.
  ([doc](docs/reference/features/others.md#other-players-skeletons))
- **Story bosses together: one boss for everyone (Experimental; `group_bosses`, on in group play; New — please test):**
  Cliff and Higgs, and the catchers of the Boss Battle fights, are now one boss. One game runs the boss (the player
  nearest to it); in every other game the boss follows it, in the same place, frozen to the owner's moves, with the
  owner's health. A friend's hit on their copy goes to the owner's boss through the game's own hit path, so the damage,
  stagger and credit rules of the game run. With two or more players the owner's damage is scaled down by the number
  of players (`group_boss_scale`: two players take 1/1.5 of it, three take 1/2, never below a tenth), so a group does
  not melt a boss. A friend whose hit would end a catcher finishes it for real. A friend's hit cannot take Cliff or
  Higgs below 1 life (`group_boss_hits_lethal`, off); the owner's own hit ends it. Story cutscenes of a boss fight are
  followed by the whole group. Checked live with Cliff, Higgs and the first catcher (Boss Battle replays); the real defeat
  in a friend's game, a real weapon's hit, the titan and the whale are not yet checked.
  ([doc](docs/reference/features/story-bosses.md))
- **Story cutscenes started together (`cutscene_follow`, on; `cutscene_watch`; Experimental; New — please test):** when one
  player's story cutscene begins, it starts in the games of the friends who are in the same area, and the game's own
  screen fade covers the move to the scene. Three new rules in the launcher (**Watching a friend's cutscene**):
  `cutscene_watch` is `near` (within `cutscene_watch_metres`, default 120 m; a friend further away is told in one line what
  started and where), `anywhere` or `off`, and the default `auto` is near in a shared story and off when everyone plays
  their own story; `cutscene_short_seconds` (default 15) keeps cutscenes shorter than that from moving anyone; and nobody
  is moved while they, or the friend who started it, are in a private room. If a move drops Sam through the ground or
  the cutscene never begins, he is put back and told. Radio calls, BB flashbacks, deaths, the private room and Knot
  Space are never followed. The server's rule `cutscene_watch` can set it for everyone. `cutscene_state` (on) reads
  which cutscene each player is in. Not yet checked: a spot inside a wall, and ground that has not loaded.
  ([doc](docs/reference/features/cutscene-follow.md))
- **Story orders: who starts and finishes them (`story_lead`, `order_gate`; Experimental; New — please test):** with
  `story_lead` `each` (the default in every play style) everyone starts and finishes their own orders, and the group is told who
  is on which; with `one`, the first player on a main or sub story order leads it, the others' games leave its start and
  finish to them and take their result, and repeat their own finish if they leave. After a followed cutscene every story
  order waits 30 seconds (`order_gate_wide_s`) so no game runs ahead. The server's rule `story_lead` can set it for
  everyone; the launcher has **Leading story orders**. The detours that hold others back (`order_gate_apply`) are on in group
  play; claims and the hand-over of an order passed in a live check, the refusals of a start or finish have not been seen yet. ([doc](docs/reference/features/order-gate.md))
- **Hiding an order follows the group (`order_hide`, `order_hide_apply`, on in group play; Experimental):** hiding or
  showing a sub order on the cuff's list does the same for the group, in a shared story only. In a story of everyone's
  own, and in the Own pace play style, nothing is said or changed. ([doc](docs/reference/features/order-hide.md))
- **Timed orders kept in step (`story_timers`, on; In development):** the countdown of an order done together follows the
  player who leads it; a follower's timer is never ahead of it. Needs the server rule `cargo`.
  ([doc](docs/reference/features/order-timers.md))
- **Story facts kept in step (`story_facts`, on; `story_facts_apply`, off; In development):** 158 story facts (scene
  conditions, order states, earlier-demo flags and the story's progress number) are said to the server and counted
  for the group. Putting the group's facts into your game stays off until a live run proves it.
  ([doc](docs/reference/features/story-facts.md))
- **Enemies that behave like one world (Experimental; `group_enemy_authority`, on in group play; New — please test):**
  - **Human enemies in several games.** The camp MULE that another game runs is a puppet in yours: frozen with the game's own
    hold, placed and posed where its game has it (`group_enemy_puppets`, on). A camp changes hands as a whole, held for
    15 seconds after a hand-over, and not to a player who is merely nearer while a member is in caution or alert
    (`group_enemy_camp_gate`, on).
  - **Hits and ties.** A hit on a puppet goes to the game that runs the MULE; a bola or rope tie fills its tie gauge there
    (`group_enemy_restrain`, on in group play). Hits applied through the game's own damage path
    (`group_enemy_native_damage`) are off.
  - **Enemies notice any player.** MULEs and Homo Demens see, aim at and chase every player's body, not only the
    game's own porter (`group_enemy_perceive`, `group_enemy_perceive_apply`, on in group play).
  - **Thrown items.** A grenade or multi-rod a player throws is shown thrown in every game (`throw_send`,
    `throw_props_apply`, on in group play). The war sections' shells (`war_shells`) are off.
  ([doc](docs/reference/features/enemies.md))
- **The same enemy health on every screen (`group_enemy_vitals`, `group_gazer_health`, on; In development):** a MULE
  run by another game shows its game's health and stamina, and a gazer another player hurt loses the same share of life
  in your game. ([doc](docs/reference/features/enemies.md#the-same-mule-health-on-every-screen-group_enemy_vitals))
- **Other players' gunfire seen everywhere (`shot_sync`, on; Experimental):** the tracer, muzzle flash and impacts of a
  friend's rifle show in every game near, from their drawn body. A replayed round is harmless to your world; it reaches your
  Sam only in a hostile race at full damage. Checked live in a hostile race: rounds were re-aimed onto the other player's drawn body (29 re-aimed, 7 landed, costing stamina at the default level). ([doc](docs/reference/features/shot-sync.md))
- **Hostile mode: how hard players can hurt each other (server rule `hostile_damage`; Experimental):** `stamina` (the default)
  keeps hostile races to the shove and stamina, as promised; `full` lets gunfire, punches and kicks between opted-in
  runners cost blood, within `hostile_hit_cap` (100) per hit and `hostile_budget` (150) a second. The launcher shows the
  level before a player queues a hostile race, and opted-in players are asked again when it changes. A round is turned
  toward a player's body by at most `hostile_aim_degrees` (default 45, 1 to 90). The server rule `hostile_round_blood`
  (default 0) adds blood for a landed round; checked live: with the rule on, a landed round took blood from 1000 to 850 through the game's own setter and the game kept it.
  ([doc](docs/reference/features/jobs.md#damage-levels))
- **How other players look and sound (Experimental; on in group play):**
  - **Suit and gear.** Another player's suit colour, exos variation, cap and glasses show on their body (`others_looks`),
    and so do their gear's colours and the light of their BB's pod (`others_gearlooks`, `others_gearlooks_apply`). The weapons and tools they hold are in their hands (`others_held`, `others_held_apply`).
  - **Solid bodies.** You cannot walk through another player, or climb onto them (`others_collision`). 
  - **Footsteps and voice.** You hear their footsteps and gear and their voice lines from their body (`others_sound`,
    `others_voice` and their `_apply` keys; the game plays its own sounds, nothing is sent as audio).
  ([doc](docs/reference/features/others.md), [sound](docs/reference/features/sound-sync.md))
- **Other players' vehicles driven for real (`vehicle_drive`, `vehicle_drive_apply`; Experimental; on with Vehicles left for the others):**
  a truck or bike a friend drives is a real vehicle in your game (real wheels and physics), not a sliding model. Press **J**
  next to it, or use the game's own **Use Vehicle** prompt, to ride as a passenger (`ride_camera`: your camera follows the
  vehicle; `save_guard`: no save is written while a passenger is at the seat).
  ([doc](docs/reference/features/vehicle-drive.md), [vehicles](docs/reference/features/vehicles.md))
- **Your own look in the host's save (`keep_own_look`, New — please test):** your glasses, cap, suit colour and worn
  head items are remembered, and put back once after a start from another player's save. A change at a locker is remembered.
  The launcher has **Keep my own look in the host's save**. ([doc](docs/reference/features/own-look.md))
- **Achievements stay yours (`achievement_guard`, on; In development):** Steam achievements and stats unlock in co-op as
  in the unmodded game. They are held back, and reported to the game as done, while a test tool is in use (test mode, the
  debug panel, a Strandbox draft) and for the session after a spawn, lab command or god mode, and in test copies.
  ([doc](docs/reference/features/achievements.md))
- **Joining with a copy of the host's cargo (`joiner_cargo`, `ask` by default; New — please test):** a player who joins a shared
  story with a save copied from the host is asked once, in the game's own dialog, what to do with the host's cargo they carry:
  **Story cargo only** (keep order cargo and gear, put the rest aside), **Remove copies of the host's cargo** (put aside only
  what the group's cargo list already has for another player), or **Keep it**. Nothing is removed before the answer. What is put aside is kept on the server first and comes back with F9
  (`joiner_restore_key`). Gear is always kept (`joiner_cargo_gear`). With no answer in 120 s the server's
  `joiner_cargo_fallback` applies (`host`: keep it). The launcher's Group settings have **Host's cargo in my game**, and a
  server owner's rule `joiner_cargo` can set it for everyone. Checked live in two game copies on one PC: asked once, 10 items
  put aside and freed in the game, nothing asked again after a restart, F9 gave them back, the host unchanged.
  ([doc](docs/reference/features/joiner-cargo.md))
- **Cargo a MULE steals is followed (`case_ledger`):** when a MULE picks up shared cargo, the group's cargo list says the
  MULE has it, and no other game shows a copy; if it carries it to its post, the list says that post. Seen live with the
  game's own MULEs (theft in 3 of 5 runs, delivery to the post once). Taking it back from the post has not been seen in one
  run yet.
- **Cargo lost in a voidout:** if a voidout deletes a crate someone was carrying, it now counts as lost cargo for the group
  instead of disappearing (within 60 s and the crater's reach). Checked live that a crater alone loses nothing and a death
  makes no copies; a real voidout from a catcher was not run.
- **Launcher: crash notice.** After the game crashes, **Play** shows a notice once per crash with **Send diagnostics** (a zip on
  your desktop with the game's own crash report; nothing is uploaded) and **Dismiss**.
- **Plain connection help:** when a server refuses you (full, your player number already signed in from
  another game, a different version) the game says so in words, and after 60 seconds of connecting the launcher shows a
  short checklist. The game log has a `NET stats` line every 10 seconds. ([doc](docs/reference/features/link-stats.md))
- **Steam sign-in guard (`login_ticket_guard`, on; In development):** a second game on the same Steam account (a laptop,
  two copies on one PC) can no longer leave your game stuck on "connecting". ([doc](docs/reference/features/login-ticket-guard.md))
- **Built, but off in group play until a live run proves them:** `story_facts_apply` (the group's facts written into your game),
  `subtitle_relay_apply` (friends' cutscene subtitles shown in your game; `subtitle_relay`, on, only sends yours),
  `title_flow_apply` (a synchronized New Game and Continue/Load at the title; `title_flow`), `group_enemy_native_damage`,
  `group_corpse_apply` (a corpse another game carried off is hidden in yours; `group_corpses`, on, shares it),
  `group_baggage_gate_apply` (no cargo moves into a MULE post held for another game), and `war_shells`.
  `setting_match` (on) warns in the log when a friend plays another difficulty.
- **For developers and server hosts (lab commands, not in normal play):** delivering an order's cargo in the game that owns it
  with no terminal (`deliver`, order 14 completed in a test), a veto on the cargo menu's move (`shelfmove`), the game's area
  change (`areachange`), a catcher event feed (`catch_feed`, capture only), and mission steps said to the server
  (`story_steps`, a record only). ([delivery](docs/reference/features/group-cargo.md))

### Changed

- **Launcher backups:** **Back up** keeps the newest 5 backups it made and removes older ones. A backup is written to a
  `.partial` folder and marked when it is whole, so a failed copy never looks finished; folders it did not make are left alone.
- **Dialogs of OpenStrand no longer open the pause menu:** the Esc, Enter or Space that closes one (the early-finish
  question, for example) is kept from the game's own controls until it is released.
- **MULEs in the same place (`group_enemy_positions`) is retired:** MULEs react to every Sam now runs the same camp MULEs. An
  old line in `launcher.ini` or a config is ignored.
- **Servers:** the world file is written to a temporary file, checked and renamed, so a crash cannot lose it. The server
  rules page lists `story_lead`, `cutscene_watch` and the four `hostile_` rules.

### Fixed

- **Another player's BB sat outside its pod** on their drawn body; it now sits in the pod with their porter (checked live: within 0.03 m at three angles).
- A passenger is set down beside the vehicle on firm ground, not on a rock's edge, and a stale passenger state no longer
  raises a fault in the game.
- **Taking cargo back from storage was refused as too far:** only cargo on the ground is checked for distance now, so cargo
  on a MULE post, your vehicle or your shelf can be taken from anywhere it is shown. A refused take is asked again after
  15 s, 30 s, 1 minute and then at most every 5 minutes, and you are told once, instead of every 15 seconds forever.
- **Another player's MULEs moving their copy of a crate** no longer counts as that player taking it: the take is only
  reported when their porter is within 15 m. One line in the log says so.
- A removed duplicate of an order's cargo can no longer cancel the running order: the mod notices when a delete takes the
  order out of progress and stops deleting its other pieces.

### Removed

- **The two-player lobby and link (legacy), retired on 2026-12-07.** The launcher's lobby rows, **Ready**, **Leave lobby**,
  **Start from the host's save**, **Find games on my network**, **Find friends on Tailscale**, **Invite only**, **Shared
  world** and the **Legacy** status are gone; **Host a game** and **Join** use a group server and a group invite. The
  link's config keys (`peer`, `role`, `partner_*`, `share_*` and the rest) are accepted and ignored, so an old config
  still loads. Save slots and group play are unchanged.

## v0.3.7 (2026-12-06, alpha)

### Added

- **Mod status screen (`status_screen`, F5; New — please test):** what OpenStrand is doing in this game. The first
  page has the build, the server (kind of address and ping), players online and near, the play mode and the number of
  problems; then every feature that is asked for but not working, with why and what still works; then the features that
  run, grouped as in the launcher, each with what it is doing now. **F5** turns the page, **Esc** closes it; it is a
  play-time screen (hidden in cutscenes, loading and the pause menu). When a feature stops working, a short notice says so
  once: "OpenStrand: … not working fully - F5 for details". `status_key` changes the key.
  ([doc](docs/reference/features/status-screen.md))
- **Story cases on the map (`case_markers`, on with the case ledger; New — please test):** a case of a shared story order
  lying on the ground within 300 m gets a HUD marker ("Case 2 . dropped by NAME"), a friend's marker says which cases they
  carry, and the map has a pin per case. ([doc](docs/reference/features/story-case-markers.md))
- **Map-placed cargo is one item for the group (New — please test):** the first porter to take it claims it for the
  group; every other copy is removed, also after loading or returning to an area. Set down, another porter can take
  it. Delivered or used up, it stays retired. On with `share_world_cargo` and `case_ledger`; the server rules
  `cargo` and `world_cargo` (default on) must be on. A cached creation veto keeps known claimed items from appearing again.
- **MULE cargo (New — please test):** taking a MULE's back cargo or knock-out item spends its loot round for the whole
  group. Other copies stay empty until the server's restock time (`mule_restock_minutes`, default 120 minutes).
  An untouched MULE carries the same item for the group: the game that runs the MULE reports its round's item and
  amount, and the other games swap their own roll for it once per round. Stolen ledger cases stay with the MULE until
  its authority reports the drop or shelf. On with `share_world_cargo`
  and `case_ledger` in group play.
- **MULE posts and lockers are shared holders (New — please test):** a world item sitting in a MULE post or camp locker
  keeps its own case (map, generated or MULE) and is claimed like any take when a porter picks it up. A case that lands
  in a post is a `shelf` case held by the post's construction id and slot, the same in every game, instead of a
  per-game carrier id. On with `share_world_cargo` and `case_ledger` in group play.

- **Lost cargo the game generates is one item for the group (`share_world_cargo`, New — please test):** the loose lost
  cargo lying in the open world (the prologue's, and any lost cargo the game makes itself) is now shared through the case
  ledger. Untouched it is in every game; the first porter to pick it up has it, and every other game's copy of it goes
  and stays gone; set down, it is cargo the others can take. On with the ledger in group play;
  `"share_world_cargo":false` in the game's config keeps each game's own. The server rules `cargo` and `world_cargo` must be on.
- **Story orders on screen (`story_panel`, on in group play; New - please test):** a short strip under the game's order
  tracker says what a shared story order waits for (cases by holder, who is missing, a question with its countdown),
  and holding **F4** shows the group panel: every case and who has it, the players on the order, the rules, open
  questions with who answered and the time left, and what you can do, with your own confirm button where the terminal
  applies. Drawn with the game's own text; hidden during cutscenes, loading and the pause menu. `story_panel_key`
  changes the key.
  Two cards come with it: at the terminal's menu a hand-in card (what is on your back, what friends delivered, what is
  missing and where, the group's rule, and what Confirm will do), and during a group cutscene vote a card with the count,
  who voted, the time left and the keys. ([doc](docs/reference/features/story-panel.md))
- **Group story state (for display builders and server hosts):** one document of what the group's story co-op is doing
  now (who is on which order and who is ready, what is waiting and on whom, open early-finish questions and cutscene
  votes with their countdowns, and what you can do next), in the mod's status and at the server's
  `GET .../coop/story-state` for whoever may read the dashboard. `tools/story_state.py` records a server's documents
  and replays them for building a display without a game. The order strip and group panel above show it in the game.
  ([design](docs/design/group-story-state.md))

- **Early finish asks in dialogs of the game's own (`story_dialogs`, on by default in group play):** when a friend asks to
  finish a story order early, a dialog says who, how many cases are not delivered and the seconds left, with Agree,
  Decline and Later (a tap of F10 brings it back; holding F10 still agrees). The one who asked sees "Waiting for your
  friends: 1 of 2 agreed" with Withdraw and Keep waiting instead of an unexplained return to the terminal's menu.
  **Decline** is new: one friend's no ends the question at once, and withdrawing closes the friends' dialogs. Needs a
  server of this version for the no; an older server or mod does not see declines.

### Changed

- Story and group-decision messages wait through cutscenes and loading, appear before ordinary notices, and stay
  queued until shown. Consecutive identical messages share one line with a repeat count.

### Fixed

- The private room no longer stays black or frozen after a story hand-in. Cargo a terminal hands out (ladders and
  climbing anchors) was shared under the case's name instead of its item, and a game asked to make cargo no item has
  never finishes making it; the room waited for that for good. Such cargo is now shared by its item, and the mod checks
  every item with the game before it asks for cargo (a refusal shows on the status screen).
- Cargo you carry is no longer dropped at your feet right after loading. When the server's first answers came in the
  same moment, the case ledger did not yet know whose game it was and put the carried cases on the ground, so they were
  never delivered with the order.
- Arriving at a place where friends already handed in their cases now shows their delivered copies, so your order
  there can complete. Changes made far away are read again after a long trip.

## v0.3.6 (2026-12-05, alpha)

### Fixed

- Other players no longer vanish while your pause menu is open (or while you switch to another window and the game
  pauses): their bodies, gear and tags stay, frozen, and nothing is rebuilt afterwards; you also stay in view for them,
  where you used to disappear for about two seconds. Cutscenes, loading screens and other real events still hide them.
- Loading the same save again (for example after dying) no longer makes shared cargo vanish: the case ledger missed a
  reload of the same save and reported the cargo gone, which ended the case for the whole group. The game's loading screen
  now marks every load.

## v0.3.5 (2026-12-04, alpha)

### Added

- **Hand-over action HUD:** with `group_handover`, the game's action HUD shows what **H** does next (hand cargo over, take
  back an offer, take cargo offered), on keyboard and mouse; `handover_prompt`, on by default with `group_handover`.

### Changed

- **Every new co-op feature is on by default:** the features labelled **New — please test** (story bosses together,
  carrying and freeing a player, signals, shouts, rescue, loading cargo, ziplines, craters, vehicles, map pins, gestures,
  quick chat, the player list and the rest) are on in group play unless you turn one off; where a server's rule forbids
  one, the server decides. **Story with friends** is exactly that, **Everything new (for testers)** is gone, and **Own
  pace** is the lighter style without the new features. The first start of this version turns on the new features an
  older `launcher.ini` had off (once, recorded as `defaults_version`) and tells you which; after that your choices are
  kept, except for a player on **Own pace**, which stays a way to play with the lighter set. **Split story cargo** has no
  switch any more: with the case ledger the cases are shared in every style (`share_story_cases` stays a mod key for a
  hand-written config). Story bosses together also turns on the human bosses (Higgs and Cliff). **MULEs in the same place** and **MULEs react to every Sam**
  (the multi-Sam enemy AI, with shared enemies) are New and on by default. Modes in development stay off.
- **The status page and the task list are grouped by how far a feature is:** **New — please test** (story co-op, this
  release's testing focus, most important first), **Working**, **In development — not ready for testing** (Strandbox, jobs,
  challenges and routes, hostile mode, convoys, boss replays, public servers, voice) and **Legacy (kept, not developed)**
  (the two-player lobby). Entries of the removed experiments are gone from both; [STATUS.md](STATUS.md) ends with what
  0.3.5 removed.
- **Case ledger, as the one cargo path:** the take is the claim. A porter standing beside a crate keeps nothing from
  another who walks up; the record their pick-up takes is watched every frame and the ledger runs the frame it reaches their
  back. Two porters going for one crate: one gets it, the other's copy is removed with a notice (live on two PCs,
  2026-12-03). When cases change, the relay sends a poke (signal kind 80) to shown players within 50 m, so their games
  read the ledger at once. The server rule `case_absent_seconds` (default 600) puts the cases of a porter who has been away
  that long back on the ground. Finishing a story order early reads the units others delivered from the ledger.
- **Cargo and story cargo go through the case ledger in group play, with no setting to turn on.** The server's case ledger
  (one real object per case; [design](docs/design/case-ledger.md)) is now the one way cargo set down, picked up, handed over
  and story cargo are shared. `"case_ledger":false` in the game's config switches the ledger off: then no cargo or story
  cargo is shared and each game keeps its own. Split story cargo (`share_story_cases`) follows the orders taken together by
  default; the launcher's box still opts out. `story_finish` and `story_early_finish` still apply. Vehicle loads
  (`group_load`), parked vehicles, lockers and lost-cargo notices are as before.
- **Launcher: every option says how far it is.** Each control carries a tag in its caption and its help line: **New — please
  test** (story co-op features built and not yet tried live), **Legacy** (the two-player lobby), **In development — not ready
  for testing** (Strandbox, jobs, challenges, public servers, voice, fights, MULE options), **Unfinished** (with what is
  missing), and none for a finished feature. The shared-story controls are finished (released in 0.3.0).
- **Launcher: the two-player lobby is grouped as legacy.** On Play, **Two players, direct connection (legacy)** sits under
  **Legacy: two-player lobby**, and the list of found games is named for it. In Settings, **Find games on my network**,
  **Find friends on Tailscale**, **Invite only** and **Shared world** sit under **Legacy: two-player lobby**. The duplicate
  Settings box for the lobby is gone (the `legacy_lobby` key is read as before).
- **Launcher: cargo hand-over and loading onto a vehicle are on in group play** (Story with friends and Stay together include
  them), because the case ledger's give runs in the hand-over path. The setting **New group-play features** is gone: materials
  and signs are on by default, and signals, shouts, blood rescue and lost-cargo notices have a box each under **New — please
  test** on Group settings, off by default. An old `new_group_features=1` carries over once. **H** carries a player who is down
  or caught, and hands over cargo otherwise.
- **Send diagnostics:** the zip goes to Downloads or the co-op data folder when the Desktop takes no file; a failure
  shows the real reason and the text report to send instead; the launcher's log records it. The zip adds the game's
  graphics settings, the launcher's version and whether it ran as administrator.

### Removed

- **Launcher:** the **Test mode** box (the server owner's rule decides test mode in group play; the launcher never turns it
  on for a solo or two-player game), **Your colour** and **Death animation of others** (the game draws neither), and the
  duplicate **Two players, direct (legacy)** box in Settings. Their old lines in `launcher.ini` are ignored.
- **The crate sharing `group_cargo` and the server's `/coop/cargo`** (replaced by the case ledger). The mod accepts and
  ignores `group_cargo` in an older config; an older world file's `cargo` section is ignored. Lost cargo that is already
  lying in the world as a ledger case is not handed a second time, as it was for crates. The cargo statistics count the
  ledger's put-downs and takes.
- **The story cargo choices `story_take_cases`, `story_last_case` and `story_delivered_cargo`**, the server rules of the
  same names and the pre-ledger story cargo transport they belonged to (case holds, hand-ins as unit events, the recovery
  file `story-cases-*.json`). The mod accepts and ignores the three keys in an older config, and an older world file that
  has the rules still loads. `story_finish`, `story_early_finish` and the readiness announcements stay.

Abandoned experiments. Group play on a server is the way to play; the two-player direct lobby stays. An older config
that still carries a removed key loads: the key is accepted and ignored.

- **Story catch-up inside a session:** `story_resync`, `story_key` (F9) and `share_story_orders`. Saved checkpoints,
  the launcher's hand-over of the host's newest checkpoint and story cargo are unchanged.
- **`share_order_load`** (one shared load per order) and **`share_rewards`** (connection levels rising together).
- **MULE position sync in the two-player lobby:** `share_enemy_positions`, `enemy_position_pull`,
  `enemy_position_goal`. Group play's MULEs in the same place (`group_enemy_positions`) is unchanged.
- **Session progress check and join at the host:** `join_at_host`, `join_move` and `progress_mismatch` (the handshake
  now always only warns).
- **`body_update_link`** (bodies joined to the porter's update group; it cost about half the frame rate).
- **The relay's pairs mode.** Broadcast is the only mode. `relay_mode` is accepted only with `"broadcast"`; `"pairs"` is
  refused with a message that says it was removed. The server no longer answers version 1 players, and coop-swarm's
  `--mode pairs` (with `--session`, `--only` and `--role`) is gone.

### Fixed

- **Live build:** a climbing anchor built from another player's record gets its rope line (a tester's game crashed
  climbing down a rope of no length). A structure the game is taking down no longer counts as standing, so an anchor with
  nothing under its point is no longer built again every 2 to 3 seconds.
- **Floating carriers** drawn for other players are made as the game's own records, stay as they are while a menu is
  open, and a player whose body is hidden for a moment keeps them for up to 30 s (a cargo menu or detach beside one
  crashed the game).
- **Launcher:** a `launcher.ini` from an older install (a player number, no saved group choice) no longer turns split story
  cargo off. Only an explicit off is written; the case ledger stays on.
- The proxy refused a DLL the game or a driver asked for with a doubled backslash in its path, as the Intel driver asks
  for `igxess2.dll` with XeSS on. Whether this was the cause of a tester's crash with XeSS on an Arc B580 is unknown.

## v0.3.0 (2026-12-01, alpha)

Changes since `v0.2.3`. Release notes: [docs/releases/v0.3.0.md](docs/releases/v0.3.0.md).

### Added

- **Shared story:** the host's newest story save is kept on the group server (rules `story_save`, `story_start`); a
  friend starts from it the first time and continues their own; history and undo. **Playthroughs** keep each story's
  saves apart ([record](docs/VERIFICATION.md#shared-story-cases)).
- **Split story cargo** (rules `story_cases`, `story_take_cases`, `story_delivered_cargo`, `story_last_case`,
  `story_finish`, `story_early_finish`): the cases of a main or sub order shared between players; each player finishes
  their own order ([record](docs/VERIFICATION.md#shared-story-cases)).
- **Cutscenes together** with a vote to skip (rule `cutscene_skip`)
  ([record](docs/VERIFICATION.md#cutscenes-together)).
- **Launcher:** play styles with recommendations and consequences; the host's style for everyone who joins (rule
  `play_style`); every built feature has a control and an explanation; a new look with per-monitor scaling; a clearer
  **Server owner** window; pickers for five keys.
- A server without a name takes its host's (`--default-name`).
- Three test saves in Episode 2: before Order No. 4, Order No. 5 taken, and Order No. 5 completed.

### Changed

- **Host a game** runs a group server for everyone; the two-player lobby is the legacy choice. A launcher that was never
  started hosts the **Shared story** with **Story with friends**; one that was used keeps its choices.

### Fixed

- Two-player link: the partner's stand-in body was shown at the moment an event ended and ran this porter's cargo display,
  and the host's game crashed (a tester's report, Order No. 4). It now waits for settled play and never runs that display.
  The crash did not happen again in three runs of the old code; the cause is read from the crash record.
- Carried order cargo, and equipment from a terminal, was drawn on the other player as plain medium cases: it is named by
  its item now, not by the case's own name hash.
- Group play: the other players' bodies stay when Photo Mode opens (found by a test; not yet tried in the game).
- The game faulted as it closed: the proxy's hook data was destroyed while other modules still used the hooks
  ([record](docs/VERIFICATION.md#shared-story-cases)).
- A player first seen through the launcher had the first player's colour and a placeholder name.
- Invites leave out adapters that only the host's PC reaches.
- Launcher: scrolling no longer flickers; the wheel never changes a closed drop-down; a network scan no longer replaces
  the reason a join failed; the play time shown belongs to the save beside it.

## v0.2.3 (2026-11-30, alpha)

Changes since `v0.2.2`. Release notes: [docs/releases/v0.2.3.md](docs/releases/v0.2.3.md).

### Fixed

- **Group play crashed as the private room after Order No. 1 ended**: the v0.2.2 fix did not cover the other players'
  bodies ([record](docs/VERIFICATION.md#the-first-story-orders-with-three-games)).
- **Every game near crashed at the end of Order No. 2's delivery**: the other players' bodies kept an outfit the story
  had replaced. Bodies (and the partner's in the two-player link) leave while a cutscene or game event is on and are
  made again about 5 s after it ([record](docs/VERIFICATION.md#the-first-story-orders-with-three-games)).
- **Black screen after Order No. 2's delivery** with the other players' gear shown: a backpack copy replaced the
  player's own backpack in the game's records
  ([record](docs/VERIFICATION.md#the-first-story-orders-with-three-games)).
- Boots, gear, floating carriers and shared enemies use no game object that a load or an event has replaced; a busy
  command file no longer ends the game (game-free tests).

### Added

- Four test saves in Episode 1: Order No. 2, the start of Order No. 3, after its cremation, and Order No. 3 completed.

### In development (not yet tried in the game)

- Non-English Windows user names and game folders; OBS, Streamlabs, RivaTuner and Medal overlays allowed; server ports
  1024 to 65435; several arbitrary limits removed.

### Known issues

- Other players' bodies disappear for a few seconds around cutscenes and terminal visits.
- The BB on another player's body floats outside its pod.

## v0.2.2 (2026-11-30, alpha)

Changes since `v0.2.1`. Release notes: [docs/releases/v0.2.2.md](docs/releases/v0.2.2.md).

### Fixed

- **Crash after the lift at the end of the first mission** (a tester's report on v0.2.1): the body shown for the other
  player was made while the game's stand-in wore the private room's clothes, and the game crashed building its face
  once those were freed. No body is made during a cutscene or game event now, only after about 3 s of play. The
  reported crash was reproduced in the game on v0.2.1 and the same route ran cleanly on this version
  ([record](docs/VERIFICATION.md#a-partner-body-made-during-a-game-event)).
- **The other player's body shows feet**: each body the mod makes gets a copy of the porter's boots
  ([record](docs/VERIFICATION.md#boots-on-made-bodies)).

### In development (not yet tried in the game)

- Launcher: update check, Public servers list, controller navigation, router port mapping (off by default).
- Server: server directory, several servers per region, rate limits per player key.
- Jobs: a web job editor on the dashboard's map; more Strandbox job options; route challenge results from test mode
  marked and kept apart.
- Enemies shared between players: puppets animated from the copy that runs the enemy's AI (opt-in, research).

### Known issues

- The Medal clips app is refused at start; close it before starting the game.

## v0.2.1 (2026-11-28, alpha)

Changes since `v0.2.0`. Release notes: [docs/releases/v0.2.1.md](docs/releases/v0.2.1.md).

### Fixed

- **Crash on Resume Game after the first mission's delivery**
  ([#10](https://github.com/openstrand-mod/openstrand/issues/10)): on a new game, the body shown for another player was
  made before the game had dressed anyone, removed and made again within a second, and the game crashed in its
  Odradek. Each world now waits for its own porter to be dressed, no body is made while nothing is dressed to copy
  from, and a removed body's successor waits about 5 s. Seen in the game for a reload with two players; not yet
  replayed at the end of the first mission ([record](docs/VERIFICATION.md#a-partner-body-that-cannot-be-dressed)).

### Known issues

- The other player's body shows no feet (the boots are not copied yet).
- The Medal clips app is refused at start; close it before starting the game.

## v0.2.0 (2026-11-28, alpha)

Changes since `v0.1.0-alpha.1` (2026-11-18). A release `v0.1.1-alpha.1` was prepared (release notes and live checks)
but never tagged or published; its changes are listed here with everything after it. Release notes:
[docs/releases/v0.2.0.md](docs/releases/v0.2.0.md). Status terms as in [STATUS.md](STATUS.md); features In development
are not yet verified in the real game.

### Renamed to OpenStrand (In development)

Death Stranding Co-op is now OpenStrand. None of this has run on Windows or in the game yet.

- **New names:** `OpenStrand-Setup.exe`, the launcher `openstrand.exe`, the server `openstrand-server` and its
  administration program `openstrand-admin`, the data folder `%LOCALAPPDATA%\OpenStrand`, the release zip
  `openstrand-<version>.zip` and `openstrand://` invite links. Old `deathstranding-coop://` links still open the
  launcher. Invites (`DSG-...`) and group keys stay valid.
- **Existing installs move by themselves:** the launcher moves an old data folder on its first start. It never deletes
  or overwrites a file and refuses while the game or an old program runs. **Update** in Setup removes the old launcher
  and server and moves the desktop shortcut, invite link keys and firewall rules to the new names.
- **Rented servers:** the `deploy/vps` install takes over a `coop-world` install and keeps its world, keys and invite.
- Details and the table of names: [Renamed from Death Stranding Co-op](docs/players/install.md#renamed-from-death-stranding-co-op).
- The repository moves to `github.com/openstrand-mod/openstrand`.

### Live shared world, prepared as v0.1.1-alpha.1

Not published as a release. Each feature is governed by server rules shown in the launcher before joining.

- **Shared world:** live structure build and dismantle, server-only world mode (`world`), dropped cargo (`cargo`), free
  build (`free_build`), shared structure upgrades and full road paver contributions.
- **Communication and interface:** text chat (**Y**), other players on the map, the server page (**P**), the keys page
  (hold **F1**), test mode's switches on **F3** (blood, stamina and the porter's battery now kept full), pings (**B**),
  likes (**L**) and HUD markers for far players.
- **Other players:** gear, carried cargo, vehicles and floating carriers, riding along (**J**) and towing carriers
  (**J**).
- **Enemies and orders:** shared MULEs, alerted camps, destroyed gazers and timefall (`enemies`); orders taken
  together; crowd scaling (15 bodies drawn by default, 0 to 32 in Settings); server capacity of 65536 accounts and
  1024 concurrent players.
- **Fixed:** graphics settings reset on every launch; overlays and capture tools (such as Discord) closing the game;
  floating Odradek arms when players arrive or leave view.

### Since then

- **Jobs (Experimental):** pieces of play started at will, run alone, as a convoy or as a race, from a `DSJ1-` string,
  a `.dsjob.json` file or the server's store; the server referees finished runs (verified or track-only) and keeps
  boards; convoy finishers share the board place and a like. New server rules `jobs`, `job_actions`, `job_saves` and
  `job_fallback` (both off in every preset) and `job_board` ([players](docs/players/jobs.md),
  [hosts](docs/hosting/server-rules.md#jobs)). The in-game job board lists community and story jobs, with load,
  start, board and like actions. Story jobs include standard orders and six Boss Battle replays.
- **Launcher Jobs tab (Experimental):** browse community jobs, filter by mode, like or unlike, copy or import
  `DSJ1-` strings, and queue a job for the next group launch. The launcher checks the server's rules before launch;
  the mod loads the queued job once ([Jobs](docs/players/jobs.md#launcher-jobs-tab)).
- **Hostile mode (Experimental):** opt-in races with a stamina shove and battery drain, a job's own allowed actions,
  and per-run scores in the result and on the job board. Both actions take 40 % of the gauge's maximum, leave at
  least 20 %, and share a cooldown and victim immunity. Cargo knock-off is Planned
  ([hostile races](docs/players/jobs.md#hostile-races)).
- **Strandbox (Experimental):** the in-game job editor (**F6**; **F7** in test mode): record a line, place the start,
  checkpoints and areas, add traps, messages and timefall, set rules, dry run, save, copy and publish
  ([Strandbox](docs/players/strandbox.md)). New launcher setting **Publish jobs from Strandbox on group servers
  (opt-in)**, off by default.
- **Traps in the open world (Experimental):** a job's catcher boss traps (any catcher, octopus, quad; inside a loaded
  BT area) and MULE traps (1 to 8 MULEs), cleaned up when their stage or run ends. BT, Higgs and Cliff traps are
  Planned. In a convoy a trap reaches every member within 300 m: MULEs in each member's game, the catcher
  fight shared through fights with visitors. When a visit ends without a clear, the mod sends the shown fight
  back and removes its new cleared area.
- **Titan and whale traps (In development):** a job's boss trap can now be the titan or the whale: the boss's arena
  is loaded around the player ahead of the trap (`job_arena_preload_metres`, 500 m) and the boss fights at the trap's
  place, with no replay and no private room. The titan's path is laid from the trap towards the player when the fight starts, so it comes for the player
  instead of walking off towards the arena's own place or standing beside a path that passes them. Beaten when its life runs out; sent away and the arena given back when
  the stage or run ends, after a Game Over (only once the world after it has settled; a titan that won is sent away in
  its Game Over already, before the load, and its body taken out of the world: left to the load it crashed the game; lab titans the same) and on abandon. Config `job_arena_bosses` (on in test mode). In a convoy the
  fight stays in the game of the member who set it off. Strandbox offers both bosses
  ([Jobs](docs/players/jobs.md)).
- **Several bosses at once (In development):** a job may set off a titan and a whale together (also from one
  trigger); each is beaten by its own fight, and a trap's defeat is done once every boss it set off is beaten. The
  first boss's arena stays loaded until every boss fight has ended. Lab commands for testers of the mod: `multiboss`,
  keyed `catcherat` / `catcherfar`, `catcherat_end 2 ID` and `7 ID`, `arenaload BOSS template pool N` (which now
  also gives the unit N entity slots, so a second titan gets a body and fights).
- **Story bosses together (Experimental):** the six Boss Battle bosses (two BT catchers, the whale, the titan, Higgs,
  Cliff) fought by players in the same fight with one shared life (`group_bosses`, `group_boss_higgs`,
  `group_boss_cliff`, off by default). Boss Battle replays together (`group_replays`) and a story BT boss on demand
  (`group_boss_replays`): In development.
- **Debug menu, F7 (Experimental):** in test mode or with `debug_menu`: teleports, rain, catchers, MULEs, blood,
  stamina, battery, material crates, and drivable trucks and trikes.
- **Group play, Experimental:** handing cargo to another player (**H**), watching another player, Photo Mode with
  other players shown, MULEs in the same place in every game.
- **Group play, In development:** loading cargo onto another player's vehicle, quick chat (hold **X**), proximity voice
  chat (rule `voice`), signals and shouts, gestures (**NumPad 1-5**), shared Odradek scans, the player list (hold
  **O**), carrying a downed player, giving blood (**N**), helping a caught player struggle free, travelling to another
  player (rules `travel`, `travel_cases`, `travel_cooldown`), other players' death animation, a seated rider and solid
  vehicles, one colour per player, several visitors and hand-off in fights, voidout craters.
- **Shared world, In development:** builder names and likes on received structures, signs, lost and wasted cargo,
  shared lockers (rule `lockers`), vehicles left for others, materials and repairs, timefall wear, zipline networks,
  footpaths (rules `footpaths`, `footpath_days`), strand contracts (rule `contracts`), shared map markers.
- **Orders and boards, In development:** deliveries made together (rule `together`), a shared delivery board (rule
  `board`), player statistics and server leaderboards (rule `stats`), route challenges started together, and the
  game's ranking leaderboards (rule `rankings`, off in every preset).
- **Hosting, In development:** the live web dashboard (rule `dashboard`), world events across an OpenStrand link.
- **Launcher:** the setting **New group-play features** (off by default) turns on the group-play features not yet
  verified in the real game.
- **Fixed: test saves the game called corrupted.** The launcher and the test save builder encrypted the last few bytes
  of some saves with the wrong part of the key when they signed a save for another Steam account. In the 0.1.0-alpha.1
  test saves, 36 of the 63 checkpoints of **Complete: 100% save set** (including the one **Continue** loads) were
  damaged that way, and the game said "Save data is corrupted, and cannot be loaded." Copies of them in your co-op
  saves, including one a host sent you, were damaged too. Signing is fixed. At each start, with the game closed, the
  launcher repairs exactly those checkpoints, keeps the damaged files in `backups\before-save-repair-<time>` and says
  how many it repaired; using the set from the 0.1.0-alpha.1 zip installs them repaired. Other saves are never
  changed ([Co-op saves and test saves](docs/players/test-saves.md#test-saves-the-game-called-corrupted)).
- **Documentation:** the project is named OpenStrand; a style standard ([docs/STYLE.md](docs/STYLE.md)) and a
  glossary; STATUS.md has one row per feature with its evidence in [docs/VERIFICATION.md](docs/VERIFICATION.md);
  guides moved into `docs/players/`, `docs/hosting/`, `docs/contributing/` and `docs/reference/`; STATUS.md is
  organised by part, with the entity grid and the story grid ([docs/status/](docs/status/README.md)) and the open
  work in [docs/TASKS.md](docs/TASKS.md).
- **Community:** [CONTRIBUTING.md](CONTRIBUTING.md), a [Code of Conduct](CODE_OF_CONDUCT.md), a
  [security policy](SECURITY.md), issue forms (Test result, bug, feature request), a CI workflow kept for later (off
  for now), and a [Discord](https://discord.gg/cXVDf3dfSt) for questions and test invites.
- **For contributors:** a compiler launcher with an object cache (`tools/objcache.py`) in the mod, proxy, server and
  launcher Makefiles: sources compile side by side, objects are reused across rebuilds and checkouts, and a mutant
  build recompiles only the sources that mention its macro. Test-only fast timers (`test_fast_timers`,
  `--test-fast-timers`, refused in release builds), test-only hot reload of the mod, and a swarm test of many players
  using the group features (`make -C world swarm-test`).

## v0.1.0-alpha.1 (2026-11-18, closed alpha)

First closed alpha release for outside testers, published as Death Stranding Co-op; the names below are those of that
release. Full notes:
[docs/releases/v0.1.0-alpha.1.md](docs/releases/v0.1.0-alpha.1.md).

- Single-file Setup installer (`DeathStrandingCoop-Setup.exe`) with build verification, atomic receipt-tracked
  install/update/repair/uninstall, portable zip package and optional signed test-save packs.
- Windows launcher (**Play**, **Saves**, **Settings**, **About**), OpenStrand server (`coop-world`), player proxy
  (`avrt.dll`) and mod (`mod.dll`) with the publisher's online service blocked and separate co-op saves.
- Group play over the relay, private strand server with player keys, **F2** bug marks and redacted diagnostics zip
  export, test mode material drops (**U**), and early route challenges (`DSR1`) and collections (`DSK1`).
